// SPDX-License-Identifier: GPL-3.0-only
#include "texture_packs.h"

#include "common/install_protocol.h"

#include <utility>

namespace asura {
namespace {
namespace protocol = recomp::install;
namespace fs = std::filesystem;
using recomp::ReadKeyValues;
using recomp::TextValue;
using recomp::shell::Item;
using recomp::shell::Question;

const fs::path kState = "/data/asura/textures/.bluexan";

}  // namespace

void TexturePacks::Refresh() {
  if (installer_.busy()) {
    refresh_ = {};  // Count the last add-on as soon as the batch finishes.
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now < refresh_ || active_)
    return;
  refresh_ = now + std::chrono::seconds(1);
  game_ = library_.HasGame();
  if (!game_)
    return;
  const auto folder = library_.folders().install;
  auto feed = ReadKeyValues(folder / protocol::kUpdateOfferFile);
  const auto remembered = ReadKeyValues(kState.parent_path() / "bluexan.prompt");
  std::error_code ec;
  pending_ = fs::exists(kState / "pending", ec);
  if (pending_ && (feed.empty() || !TextValue(feed, protocol::status::kProblem).empty()))
    feed = remembered;
  address_ = TextValue(feed, "textures_address");
  version_ = TextValue(feed, "textures_version");
  digest_ = TextValue(feed, "textures_sha256");
  if (!address_.starts_with("https://") || version_.empty() || digest_.size() != 64 ||
      digest_.find_first_not_of("0123456789abcdef") != digest_.npos)
    address_.clear();
  auto download = recomp::NumberValue(feed, "textures_download_base");
  auto space = recomp::NumberValue(feed, "textures_space_base");
  scopes_ = "base";
  for (const auto& addon : AddOns())
    if (library_.HasAddOn(addon)) {
      scopes_ += " " + std::string(addon.package);
      download += recomp::NumberValue(feed, "textures_download_" + std::string(addon.package));
      space += recomp::NumberValue(feed, "textures_space_" + std::string(addon.package));
    }
  size_.clear();
  if (!address_.empty() && download && space)
    size_ = "Full download " + FormatBytes(double(download)) + ". Allow " +
            FormatBytes(double(space) + 2.42e9) + " of free space besides the 86 GB the PS5 keeps for itself. Updates may need less.\n\n";
  offer_ = address_.empty() ? "" : digest_ + " " + scopes_;
  previous_ = TextValue(remembered, "offer");
  installed_ = TextValue(ReadKeyValues(kState / "installed"), "offer");
  present_ = pending_ || !installed_.empty() || fs::exists(kState / "owned", ec);
}

void TexturePacks::Remember() {
  asked_ = offer_;
  if (offer_.empty())
    return;
  std::error_code ec;
  fs::create_directories(kState.parent_path(), ec);
  if (!ec)
    recomp::WriteKeyValues(kState.parent_path() / "bluexan.prompt",
                           {{"offer", offer_}, {"textures_address", address_},
                            {"textures_version", version_}, {"textures_sha256", digest_}});
}

void TexturePacks::Ask() {
  if (!game_ || installer_.busy())
    return;
  const bool usb = address_.empty();
  Question q{.title = usb ? "Install 4K textures from USB?" : "Download 4K textures?",
             .text = size_ + "Includes the game and your installed add-ons. You can stop and resume later." +
                     (usb ? "\n\nPut the pack in BlueXan/textures on the drive." : ""),
             .accept_label = usb ? "Install" : "Start", .decline_label = "Not now"};
  if (!usb)
    q.options.push_back({"Use USB instead", "Put the pack in BlueXan/textures on the drive."});
  q.on_accept = [this, usb](const auto& choices) {
    Remember();
    restarts_ = 0;
    stop_ = false;
    Start(usb || (!choices.empty() && choices.front()), false);
  };
  q.on_decline = [this] { Remember(); };
  question_ = std::move(q);
}

std::optional<Question> TexturePacks::NextQuestion() {
  Refresh();
  if (installer_.busy())
    return std::nullopt;
  if (!question_ && game_ && !offer_.empty() && asked_ != offer_ && previous_ != offer_ &&
      (installed_ != offer_ || pending_))
    Ask();
  return std::exchange(question_, std::nullopt);
}

Item TexturePacks::MenuItem() {
  Refresh();
  if (!game_)
    return {};
  Item item{.label = "4K textures"};
  item.state = pending_ ? "Paused" : !installed_.empty() ? "Installed" : "Not installed";
  item.help = size_ + "Use the online pack or a USB drive. Verified files are kept when you resume.";
  if (!installer_.busy()) {
    item.action_label = pending_ ? "Resume" : address_.empty() ? "Use USB" :
                        installed_.empty() ? "Download" : installed_ == offer_ ? "Verify" : "Update";
    item.action = [this] { Ask(); };
  }
  return item;
}

std::optional<Item> TexturePacks::RemoveItem() {
  Refresh();
  if (!game_ || !present_)
    return std::nullopt;
  Item item{.label = "Remove 4K textures"};
  item.help = "Remove the installed pack and unfinished downloads. Your game and saves stay in place.";
  if (!installer_.busy()) {
    item.action_label = "Remove";
    item.confirmation = "Remove the 4K textures and any paused downloads?";
    item.action = [this] { Start(false, true); };
  }
  return item;
}

void TexturePacks::Start(bool usb, bool remove) {
  if (installer_.busy() || !library_.HasGame())
    return;
  const auto& folders = library_.folders();
  const auto title = remove ? "Removing 4K textures" :
                     usb ? "Installing 4K textures from USB" : "Downloading 4K textures";
  recomp::KeyValues job{{protocol::job::kTask, remove ? "remove_textures" : "install_textures"},
                         {protocol::job::kTitle, title},
                         {protocol::job::kGameFolder, folders.game.string()},
                         {protocol::job::kUserFolder, folders.user.string()},
                         {"textures_usb", usb ? "1" : "0"}, {"textures_address", address_},
                         {"textures_sha256", digest_}, {"textures_version", version_},
                         {"textures_scopes", scopes_}};
  active_ = true;
  started_ = std::chrono::steady_clock::now();
  installer_.RunTask(std::move(job), remove ? "" : "Stop here? You can resume later.",
                     [this, usb, remove](const std::string& problem) {
    active_ = false;
    refresh_ = {};
    if (!remove && Continue(problem, usb))
      return;
    const auto status = ReadKeyValues(library_.folders().install / protocol::kStatusFile);
    const bool stopped = TextValue(status, protocol::status::kState) == protocol::state::kCancelled;
    const std::string title = !problem.empty() ? "4K textures need attention" : stopped ?
        "4K textures paused" : remove ? "4K textures removed" : "4K textures ready";
    question_ = Question{.title = title, .text = stopped && problem.empty() ?
        "Continue from Content when ready." : problem, .accept_label = "OK"};
  });
}

// Verified textures are kept, so a helper that died can go on where it was.
bool TexturePacks::Continue(const std::string& problem, bool usb) {
  constexpr int kMostRestarts = 10;
  const auto lasted = std::chrono::steady_clock::now() - started_;
  if (stop_ || problem != kHelperStopped || lasted < std::chrono::seconds(60) || restarts_ == kMostRestarts)
    return false;
  ++restarts_;
  Start(usb, false);
  return true;
}

void TexturePacks::Cancel() {
  stop_ = true;
  if (busy())
    installer_.Cancel();
}

recomp::shell::InstallStatus TexturePacks::Status() {
  return installer_.Status();
}

}  // namespace asura
