// SPDX-License-Identifier: GPL-3.0-only
#include "common/content_paths.h"
#include "credits.h"
#include "install_client.h"
#include "menu_tabs.h"
#include "save_backup.h"

#include <algorithm>
#include <array>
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

std::string InstallRoom(uintmax_t bytes) {
  constexpr uintmax_t spare = 2ull << 30;
  return "Allow about " + FormatBytes(double(bytes + spare)) + " of free space.";
}

std::string SaveRoom(const std::filesystem::path& user, bool restore) {
  namespace fs = std::filesystem;
  std::error_code error;
  fs::path save;
  if (restore) {
    save = user / "save_backup/SAVEDATA.DAT";
  } else {
    for (fs::directory_iterator it(user, error), end; !error && it != end; it.increment(error)) {
      const auto candidate = it->path() / kTitleFolder / kSavedGameFolder / "SAVEDATA.DAT";
      std::error_code ignored;
      if (fs::is_directory(candidate, ignored)) {
        save = candidate;
        break;
      }
    }
  }
  if (save.empty())
    return "Needs space for one extra copy.";
  uintmax_t bytes = 0;
  for (fs::recursive_directory_iterator it(save, error), end; !error && it != end; it.increment(error)) {
    if (it->is_regular_file(error))
      bytes += it->file_size(error);
    if (error)
      break;
  }
  if (error || !bytes)
    return "Needs space for one extra copy.";
  if (bytes < 1000000)
    return "Needs less than 1 MB for one copy.";
  return "Needs about " + FormatBytes(double(bytes)) + " for one copy.";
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

Item GameItem(GameLibrary& library, const InstallActions& install, uintmax_t& queued) {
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
    // The World release installs 6.51 GB before add-ons.
    queued = 6510000000ull;
    item.action_label = "Install";
    item.action = install.game;
    return item;
  }
  item.state = "Not found";
  item.room = "Allow 8.7 GB for the game, plus space for add-ons.";
  item.help = "Copy your disc image (.iso) to\n" + library.folders().install.string() +
              "\nThe World release is needed. Any file name will do. Add-ons copied there too are "
              "installed with it.";
  if (!search.problem.empty())
    item.help += "\n\n" + search.problem;
  return item;
}

Item AddOnItem(GameLibrary& library, const AddOn& add_on, const InstallActions& install,
               uintmax_t& queued) {
  Item item{.label = add_on.name, .help = add_on.description};
  const auto package = library.FindPackage(add_on);
  if (library.HasAddOn(add_on)) {
    item.state = "Installed";
    item.highlighted = true;
    OfferToDelete(item, package, install);
  } else if (package.empty()) {
    item.state = "Not found";
    item.help += "\n\nCopy its package file to\n" + library.folders().install.string();
  } else if (!library.HasGame()) {
    item.state = "Install the game first";
    if (queued) {
      std::error_code error;
      const auto bytes = std::filesystem::file_size(package, error);
      if (!error)
        queued += bytes;
    }
  } else if (install.busy()) {
    item.state = "Wait for the current install";
  } else {
    item.state = "Ready to install";
    std::error_code error;
    const auto bytes = std::filesystem::file_size(package, error);
    if (!error)
      item.room = InstallRoom(bytes);
    item.action_label = "Install";
    item.action = [install, &add_on] { install.add_on(add_on); };
  }
  return item;
}

std::vector<Item> ContentItems(GameLibrary& library, const InstallActions& install) {
  uintmax_t queued = 0;
  std::vector<Item> items{GameItem(library, install, queued)};
  for (const AddOn& add_on : AddOns()) {
    items.push_back(AddOnItem(library, add_on, install, queued));
    if (&add_on == &AddOns().front())
      items.back().heading = "Add-ons";
  }
  if (queued)
    items.front().room = InstallRoom(queued);
  if (install.pack_item && library.HasGame()) {
    auto pack = install.pack_item();
    if (!pack.label.empty()) {
      pack.heading = "Pack";
      if (install.remove_item) {
        if (auto remove = install.remove_item(); remove && remove->action)
          pack.secondary = {remove->label, remove->confirmation, std::move(remove->action)};
      }
      items.push_back(std::move(pack));
    }
  }
  items.push_back(install.app_item());
  return items;
}

struct SaveNotice {
  using Clock = std::chrono::steady_clock;
  std::string message;
  Clock::time_point until{};

  void Show(bool success, const char* done, const char* failed) {
    message = success ? done : failed;
    until = Clock::now() + std::chrono::seconds(success ? 3 : 7);
  }

  std::string Text() const { return Clock::now() < until ? "\n\n" + message : ""; }
};

struct SaveNotices {
  SaveNotice backup;
  SaveNotice restore;
};

std::vector<Item> SaveItems(const std::filesystem::path& user,
                            const std::shared_ptr<SaveNotices>& outcome) {
  const SaveBackup backup(user);
  const auto saved = backup.SavedAt(), backed_up = backup.BackedUpAt();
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
         .help = "Keeps a copy of your save. A new backup replaces the last one." +
                 outcome->backup.Text(),
         .room = SaveRoom(user, false),
         .action_label = "Back up",
         .action = [backup, outcome] {
           outcome->restore = {};
           outcome->backup.Show(backup.BackUp(), "Backed up.",
                                "The backup could not be written. Is the storage full?");
         }});
  }
  if (backed_up) {
    items.push_back({.label = "Restore",
                     .state = "From " + FormatFileTime(*backed_up),
                     .help = "Puts the backup in place of your current save." +
                             outcome->restore.Text(),
                     .room = SaveRoom(user, true),
                     .action_label = "Restore",
                     .confirmation = "Replace your current save with this backup? Your progress "
                                     "since then is lost.",
                     .action = [backup, outcome] {
                       outcome->backup = {};
                       outcome->restore.Show(backup.Restore(), "Restored.",
                                             "The backup could not be restored. Your "
                                             "current save was kept.");
                     }});
  }
  return items;
}

}  // namespace

std::vector<recomp::shell::Setting> GroupSettings(std::vector<recomp::shell::Setting> entries) {
  using recomp::shell::Setting;
  constexpr std::array groups = {"Picture", "Speed", "Controller", "Game", "App"};
  std::array<std::vector<Setting>, groups.size()> rows;
  size_t section = 0;
  for (Setting& setting : entries) {
    const auto heading = std::find(groups.begin(), groups.end(), setting.heading);
    if (heading != groups.end())
      section = size_t(heading - groups.begin());
    size_t group = section;
    const auto& label = setting.label;
    if (label == "Frame rate" || label == "Frame rate counter" || label == "Motion blur" ||
        label == "Speed blur" || label == "Depth of field")
      group = 1;
    if (label == "Sharp interface" || label == "HD textures")
      group = 0;

    if (label == "Resolution") {
      for (auto& choice : setting.choices) {
        if (choice.label == "4K")
          choice.help = "Full 4K gives the sharpest detail and draws nine times as many pixels as 720p.";
        else if (choice.label == "1440p")
          choice.help = "Enlarging 1440p to 4K softens fine detail and leaves more time for busy fights.";
        else if (choice.label == "1080p")
          choice.help = "Enlarging 1080p to 4K gives a softer picture with less work per frame.";
        else if (choice.label == "720p")
          choice.help = "The original 720p picture looks soft on a 4K screen and draws fastest.";
      }
    } else if (label == "Frame rate") {
      for (auto& choice : setting.choices) {
        if (choice.label == "120 fps") {
          choice.restart = true;
          choice.help = "For up to 120 fps, set 120 Hz to Automatic and reopen the app. "
                        "Busy fights may run slower. VRR helps. A 60 Hz 4K TV may get a smaller picture.";
        } else if (choice.label == "60 fps") {
          choice.help = "Motion and controls feel smoother with twice as many frames as the original.";
        } else if (choice.label == "30 fps") {
          choice.help = "The original pace gives the console more time to draw each frame.";
        }
      }
    } else if (label == "Frame rate counter") {
      setting.help = "Shows frames per second at the top right with little extra work.";
    } else if (label == "Upscaling") {
      setting.help = "Below 4K, Simple is quickest and FSR 1 keeps edges crisp. At 4K this has no effect.";
    } else if (label == "Sharpness") {
      setting.help = "Sharpens an enlarged picture without drawing more pixels, but High can make faces harsh.";
    } else if (label == "Anti-aliasing") {
      setting.help = "The original MSAA smooths edges. Adding FXAA takes an extra pass and softens detail.";
    } else if (label == "Texture filtering") {
      setting.help = "Higher levels sample more of the texture to keep distant floors and walls sharp.";
    } else if (label == "Motion blur") {
      setting.help = "Blends fast movement like the original at the cost of a blur pass.";
    } else if (label == "Speed blur") {
      setting.help = "Adds streaks during dives and charges, with extra work during those moves.";
    } else if (label == "Depth of field") {
      setting.help = "Blurring objects outside the focus of the shot takes extra work.";
    }
    setting.heading.clear();
    rows[group].push_back(std::move(setting));
  }
  entries.clear();
  for (size_t i = 0; i < groups.size(); ++i) {
    if (rows[i].empty())
      continue;
    rows[i].front().heading = groups[i];
    for (auto& row : rows[i])
      entries.push_back(std::move(row));
  }
  return entries;
}

std::vector<Tab> MakeMenuTabs(GameLibrary& library, SettingsStore& settings,
                              InstallActions install) {
  const auto user = library.folders().user;
  const auto outcome = std::make_shared<SaveNotices>();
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
       .items = RefreshedTwiceASecond([user, outcome] { return SaveItems(user, outcome); })});
  tabs.push_back({.kind = Tab::Kind::kSettings,
                  .title_picture = "settings",
                  .background = "bg_settings",
                  .settings = GroupSettings(settings.MenuEntries())});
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
