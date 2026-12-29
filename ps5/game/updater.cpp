// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "common/version.h"
#include "updater.h"

#include <utility>

#include <unistd.h>

#include <rex/logging.h>

namespace asura {
namespace fs = std::filesystem;
namespace protocol = recomp::install;
namespace keys = recomp::install::update;
using recomp::IsNewerVersion;
using recomp::ReadableVersion;
using recomp::TextValue;
using recomp::shell::Item;
using recomp::shell::Question;

namespace {

constexpr const char* kDeclinedFile = "declined_update";
constexpr const char* kKeptText = "Your game, add-ons, settings and save stay as they are.";

std::string NewId() {
  return std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
}

std::string Notes(const recomp::KeyValues& offer) {
  constexpr int kMostNotes = 8;
  std::string notes;
  for (int i = 0; i < kMostNotes; ++i) {
    const std::string note = TextValue(offer, keys::kNotePrefix + std::to_string(i));
    if (!note.empty())
      notes += "\n- " + note;
  }
  return notes.empty() ? notes : "New in this version:" + notes + "\n\n";
}

}  // namespace

Updater::Updater(InstallClient& installer, Surroundings surroundings)
    : installer_(installer), around_(std::move(surroundings)) {}

fs::path Updater::UpdateFolder() const {
  return around_.install.parent_path() / keys::kFolder;
}

std::string Updater::OfferedVersion() const {
  return TextValue(offer_, keys::kVersion);
}

void Updater::Check() {
  if (state_ == State::kChecking)
    return;
  state_ = State::kChecking;
  problem_.clear();
  offer_.clear();
  check_id_ = NewId();
  check_started_ = Clock::now();
  const recomp::KeyValues request{{protocol::job::kId, check_id_}, {keys::kFeed, around_.feed}};
  if (!recomp::WriteKeyValues(File(protocol::kUpdateRequestFile), request,
                              recomp::Durability::kBestEffort)) {
    return EndCheck("The console's storage is full.");
  }
  helper_started_ = std::async(std::launch::async, around_.start_helper);
}

void Updater::EndCheck(const std::string& problem) {
  std::error_code error;
  fs::remove(File(protocol::kUpdateRequestFile), error);
  problem_ = problem;
  if (!problem.empty()) {
    REXLOG_WARN("update check: {}", problem);
    state_ = State::kUnknown;
    return;
  }
  // The texture offer uses this feed even when the store updates the app.
  if (around_.updated_by_store) {
    state_ = State::kUpToDate;
    return;
  }
  const bool newer = IsNewerVersion(OfferedVersion(), around_.version);
  REXLOG_INFO("update check: this is {}, newest is {}", around_.version, OfferedVersion());
  state_ = newer ? State::kAvailable : State::kUpToDate;
  const std::string declined =
      TextValue(recomp::ReadKeyValues(File(kDeclinedFile)), keys::kVersion);
  if (newer && OfferedVersion() != declined)
    OfferUpdate();
}

void Updater::FollowCheck() {
  constexpr auto kLongestWait = std::chrono::seconds(45);
  constexpr const char* kNoHelper =
      "The install helper did not start. Is an ELF loader running on the console (port 9021)?";
  if (helper_started_.valid() &&
      helper_started_.wait_for(std::chrono::seconds(0)) == std::future_status::ready &&
      !helper_started_.get()) {
    return EndCheck(kNoHelper);
  }
  recomp::KeyValues answer = recomp::ReadKeyValues(File(protocol::kUpdateOfferFile));
  if (TextValue(answer, protocol::job::kId) == check_id_) {
    offer_ = std::move(answer);
    return EndCheck(TextValue(offer_, protocol::status::kProblem));
  }
  if (Clock::now() - check_started_ > kLongestWait)
    EndCheck(kNoHelper);
}

void Updater::OfferUpdate() {
  const std::string version = OfferedVersion();
  const double size = double(recomp::NumberValue(offer_, keys::kSize));
  question_ =
      Question{.title = "Version " + ReadableVersion(version) + " is available",
               .text = Notes(offer_) + "You have " + ReadableVersion(around_.version) +
                       ". The update is " + FormatBytes(size) + ". " + kKeptText,
               .accept_label = "Update",
               .decline_label = "Not now",
               .on_accept = [this](const auto&) { Download(); },
               .on_decline =
                   [this, version] {
                     recomp::WriteKeyValues(File(kDeclinedFile), {{keys::kVersion, version}},
                                            recomp::Durability::kBestEffort);
                   }};
}

void Updater::Report(const std::string& title, const std::string& text) {
  question_ = Question{.title = title, .text = text, .accept_label = "OK"};
}

bool Updater::MarkTitleFolder() {
  marker_ = NewId();
  if (recomp::ReplaceFile(around_.title / keys::kMarkerFile, marker_.data(), marker_.size()))
    return true;
  Report("This copy can't update itself",
         "The app is not allowed to change the folder it runs from. Download the new version from "
         "GitHub and copy it over this one.");
  return false;
}

void Updater::RunTask(const char* task, const std::string& title, recomp::KeyValues job,
                      std::function<void()> done) {
  job[protocol::job::kTask] = task;
  job[protocol::job::kTitle] = title;
  job[protocol::job::kTitleMarker] = marker_;
  installer_.RunTask(std::move(job), "Stop the update? You keep the version you have.",
                     [this, done = std::move(done)](const std::string& problem) {
                       closing_ = false;
                       looked_for_earlier_update_ = !problem.empty();
                       if (!problem.empty())
                         return Report("The update did not work", problem);
                       done();
                     });
}

void Updater::Download() {
  if (installer_.busy() || !MarkTitleFolder())
    return;
  RunTask(protocol::task::kDownloadUpdate,
          "Downloading version " + ReadableVersion(OfferedVersion()),
          {{keys::kVersion, OfferedVersion()},
           {keys::kAddress, TextValue(offer_, keys::kAddress)},
           {keys::kSize, TextValue(offer_, keys::kSize)},
           {keys::kSha256, TextValue(offer_, keys::kSha256)}},
          [] {});
}

void Updater::Apply() {
  if (installer_.busy() || !MarkTitleFolder())
    return;
  RunTask(protocol::task::kApplyUpdate, "Closing to install the update",
          {{protocol::job::kTitleProcess, std::to_string(getpid())},
           {protocol::job::kHighRefresh, around_.high_refresh() ? "1" : "0"}},
          [] {});
  closing_ = true;
}

void Updater::RemoveFiles(const std::string& finished_version) {
  installer_.RunTask({{protocol::job::kTask, protocol::task::kRemoveUpdate},
                      {protocol::job::kTitle, "Cleaning up"}},
                     "", [this, finished_version](const std::string& problem) {
                       if (finished_version.empty())
                         return;
                       Report("Version " + ReadableVersion(finished_version) + " is installed",
                              problem.empty()
                                  ? "The old version has been deleted."
                                  : "The old version is still on the console. It will be deleted "
                                    "the next time you open the game.");
                     });
}

void Updater::AskToInstall(const std::string& version, bool interrupted) {
  question_ = Question{
      .title = interrupted ? "An update was interrupted"
                           : "Version " + ReadableVersion(version) + " is ready",
      .text =
          "The game closes to install it. That takes a few seconds, and a message tells you "
          "when you can start it again.",
      .accept_label = "Close and install",
      .decline_label = "Later",
      .on_accept = [this](const auto&) { Apply(); }};
}

void Updater::ContinueEarlierUpdate() {
  looked_for_earlier_update_ = true;
  std::error_code error;
  if (!fs::exists(UpdateFolder(), error))
    return;
  const recomp::KeyValues found = recomp::ReadKeyValues(UpdateFolder() / keys::kStageFile);
  const std::string stage = TextValue(found, keys::kStage);
  const std::string version = TextValue(found, keys::kVersion);
  const bool newer = IsNewerVersion(version, around_.version);
  if (stage == keys::kApplying && (newer || version == around_.version))
    return AskToInstall(version, true);
  if (stage == keys::kReady && newer && !around_.updated_by_store)
    return AskToInstall(version, false);
  if (stage == keys::kApplied && newer) {
    return Report("Restart the console",
                  "Version " + ReadableVersion(version) +
                      " is in place, but the console still started the old one.");
  }
  RemoveFiles(stage == keys::kApplied ? version : "");
}

std::optional<Question> Updater::NextQuestion() {
  constexpr auto kLookInterval = std::chrono::milliseconds(250);
  const auto now = Clock::now();
  if (now >= next_look_) {
    next_look_ = now + kLookInterval;
    if (state_ == State::kChecking)
      FollowCheck();
  }
  if (closing_ && installer_.helper_answered()) {
    closing_ = false;
    around_.close_app();
  }
  if (installer_.busy())
    return std::nullopt;
  if (!question_ && !looked_for_earlier_update_)
    ContinueEarlierUpdate();
  return std::exchange(question_, std::nullopt);
}

Item Updater::MenuItem() {
  Item item{.heading = "App", .label = "Version " + ReadableVersion(around_.version)};
  item.help = "The port itself, not the game.";
  if (around_.updated_by_store) {
    item.state = "From RecompStore";
    item.help +=
        "\n\nRecompStore installed this copy and updates it too. Open the store to look "
        "for a new version.";
    return item;
  }
  switch (state_) {
    case State::kNotChecked:
      break;
    case State::kChecking:
      item.state = "Checking for updates";
      return item;
    case State::kUpToDate:
      item.state = "Up to date";
      item.highlighted = true;
      break;
    case State::kAvailable:
      item.state = ReadableVersion(OfferedVersion()) + " is available";
      item.help = Notes(offer_) + kKeptText;
      if (!installer_.busy()) {
        item.action_label = "Update";
        item.action = [this] { Download(); };
      }
      return item;
    case State::kUnknown:
      item.state = "Could not check";
      item.help = problem_;
      break;
  }
  item.action_label = "Check for updates";
  item.action = [this] {
    std::error_code error;
    fs::remove(File(kDeclinedFile), error);
    Check();
  };
  return item;
}

}  // namespace asura
