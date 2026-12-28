// SPDX-License-Identifier: GPL-3.0-only
#include "credits.h"
#include "menu_tabs.h"
#include "save_backup.h"

#include <chrono>
#include <ctime>
#include <memory>
#include <optional>

namespace asura {
namespace {

using recomp::shell::Item;
using recomp::shell::Tab;
using ItemSource = std::function<std::vector<Item>()>;

std::string FormatTime(std::time_t time, const char* format) {
  std::tm local{};
  localtime_r(&time, &local);
  char text[48];
  std::strftime(text, sizeof text, format, &local);
  return text;
}

std::string FormatFileTime(SaveBackup::Time time) {
  const auto age = SaveBackup::Time::clock::now() - time;
  const auto system_time = std::chrono::system_clock::now() -
                           std::chrono::duration_cast<std::chrono::system_clock::duration>(age);
  return FormatTime(std::chrono::system_clock::to_time_t(system_time), "%d %b %Y, %I:%M %p");
}

ItemSource RefreshedTwiceASecond(ItemSource source) {
  struct Cache {
    std::vector<Item> items;
    std::chrono::steady_clock::time_point refreshed{};
  };
  return [source = std::move(source), cache = std::make_shared<Cache>()] {
    const auto now = std::chrono::steady_clock::now();
    if (now - cache->refreshed > std::chrono::milliseconds(500)) {
      cache->items = source();
      cache->refreshed = now;
    }
    return cache->items;
  };
}

void OfferToDelete(Item& item, const std::filesystem::path& source, const InstallActions& install) {
  if (source.empty() || install.busy())
    return;
  const std::string file = source.filename().string();
  item.help += "\n\n" + file + " is still in the install folder. It is not needed to play.";
  item.action_label = "Delete the file";
  item.confirmation = file +
                      " will be deleted. This can't be undone. The game and add-ons you "
                      "installed stay installed.";
  item.action = [install, source] { install.delete_source(source); };
}

Item GameItem(GameLibrary& library, const InstallActions& install) {
  Item item{.heading = "Game", .label = "Asura's Wrath"};
  if (library.HasGame()) {
    item.state = "Installed";
    item.highlighted = true;
    item.help = "Every file was checked when it was installed.";
    OfferToDelete(item, library.FindDiscImage().usable, install);
    return item;
  }
  const auto search = library.FindDiscImage();
  if (!search.usable.empty()) {
    item.state = install.busy() ? "Installing" : "Ready to install";
    item.help = "From " + search.usable.filename().string() +
                ".\n\nEvery file is checked while it is copied.";
    if (install.busy())
      return item;
    item.action_label = "Install";
    item.action = install.game;
    return item;
  }
  item.state = "Not found";
  item.help = "Copy your disc image (.iso) to\n" + library.folders().install.string() +
              "\nThe World release is needed. Any file name will do. Add-ons copied there too are "
              "installed with it.";
  if (!search.problem.empty())
    item.help += "\n\n" + search.problem;
  return item;
}

Item AddOnItem(GameLibrary& library, const AddOn& add_on, const InstallActions& install) {
  Item item{.label = add_on.name, .help = add_on.description};
  if (library.HasAddOn(add_on)) {
    item.state = "Installed";
    item.highlighted = true;
    OfferToDelete(item, library.FindPackage(add_on), install);
  } else if (library.FindPackage(add_on).empty()) {
    item.state = "Not found";
    item.help += "\n\nCopy its package file to\n" + library.folders().install.string();
  } else if (!library.HasGame()) {
    item.state = "Install the game first";
  } else if (install.busy()) {
    item.state = "Wait for the current install";
  } else {
    item.state = "Ready to install";
    item.action_label = "Install";
    item.action = [install, &add_on] { install.add_on(add_on); };
  }
  return item;
}

std::vector<Item> ContentItems(GameLibrary& library, const InstallActions& install) {
  std::vector<Item> items{GameItem(library, install)};
  for (const AddOn& add_on : AddOns()) {
    items.push_back(AddOnItem(library, add_on, install));
    if (&add_on == &AddOns().front())
      items.back().heading = "Add-ons";
  }
  items.push_back(install.app_item());
  return items;
}

std::vector<Item> SaveItems(const SaveBackup& backup, const std::shared_ptr<std::string>& outcome) {
  const auto saved = backup.SavedAt(), backed_up = backup.BackedUpAt();
  const std::string suffix = outcome->empty() ? "" : "\n\n" + *outcome;
  std::vector<Item> items;
  items.push_back({.label = "Your save",
                   .state = saved ? FormatFileTime(*saved) : "None yet",
                   .help = saved ? "When the game last saved."
                                 : "The game makes its save the first time you play.",
                   .highlighted = saved.has_value()});
  if (saved) {
    items.push_back(
        {.label = "Back up",
         .state = backed_up ? FormatFileTime(*backed_up) : "No backup",
         .help = "Keeps a copy of your save. A new backup replaces the last one." + suffix,
         .action_label = "Back up",
         .action = [backup, outcome] {
           *outcome = backup.BackUp() ? "Backed up."
                                      : "The backup could not be written. Is the storage full?";
         }});
  }
  if (backed_up) {
    items.push_back({.label = "Restore",
                     .state = "From " + FormatFileTime(*backed_up),
                     .help = "Puts the backup in place of your current save." + suffix,
                     .action_label = "Restore",
                     .confirmation = "Replace your current save with this backup? Your progress "
                                     "since then is lost.",
                     .action = [backup, outcome] {
                       *outcome = backup.Restore() ? "Restored."
                                                   : "The backup could not be restored. Your "
                                                     "current save was kept.";
                     }});
  }
  return items;
}

}  // namespace

std::vector<Tab> MakeMenuTabs(GameLibrary& library, SettingsStore& settings,
                              InstallActions install) {
  const SaveBackup backup(library.folders().user);
  const auto outcome = std::make_shared<std::string>();
  std::vector<Tab> tabs;
  tabs.push_back({.kind = Tab::Kind::kHome, .title_picture = "home", .background = "bg_home"});
  tabs.push_back({.kind = Tab::Kind::kItems,
                  .title_picture = "content",
                  .background = "bg_content",
                  .items = RefreshedTwiceASecond([&library, install = std::move(install)] {
                    return ContentItems(library, install);
                  })});
  tabs.push_back(
      {.kind = Tab::Kind::kItems,
       .title_picture = "saves",
       .background = "bg_saves",
       .items = RefreshedTwiceASecond([backup, outcome] { return SaveItems(backup, outcome); })});
  tabs.push_back({.kind = Tab::Kind::kSettings,
                  .title_picture = "settings",
                  .background = "bg_settings",
                  .settings = settings.MenuEntries()});
  tabs.push_back({.kind = Tab::Kind::kCredits,
                  .title_picture = "credits",
                  .background = "bg_credits",
                  .credits = Credits()});
  return tabs;
}

std::string ClockText() {
  return FormatTime(std::time(nullptr), "%a %d %b   %I:%M %p");
}

}  // namespace asura
