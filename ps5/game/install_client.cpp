// SPDX-License-Identifier: GPL-3.0-only
#include "common/file_io.h"
#include "common/install_protocol.h"
#include "install_client.h"

#include <cstdio>
#include <vector>

#include <rex/logging.h>

namespace asura {
namespace fs = std::filesystem;
namespace protocol = recomp::install;
using recomp::shell::InstallStatus;

namespace {

constexpr auto kRunningPollInterval = std::chrono::milliseconds(120);
constexpr auto kIdlePollInterval = std::chrono::milliseconds(600);
constexpr const char* kStorageFull =
    "The console's storage is full. The PS5 keeps about 86 GB of its storage for itself. Delete "
    "something you don't need and try again.";
constexpr auto kLongestPollGap = std::chrono::seconds(5);
constexpr auto kHelperStartTimeout = std::chrono::seconds(20);
constexpr auto kHeartbeatTimeout = std::chrono::seconds(30);

std::string NewJobId() {
  return std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
}

std::string TimeLeft(double seconds) {
  const int whole = int(seconds) + 1;
  if (whole > 90)
    return std::to_string((whole + 30) / 60) + " minutes left";
  return std::to_string(whole) + (whole == 1 ? " second left" : " seconds left");
}

bool IsActive(const std::string& state) {
  return state == protocol::state::kCopying || state == protocol::state::kFinishing;
}

}  // namespace

std::string FormatBytes(double bytes) {
  char text[32];
  if (bytes >= 1e9) {
    std::snprintf(text, sizeof text, "%.2f GB", bytes / 1e9);
  } else {
    std::snprintf(text, sizeof text, "%.0f MB", bytes / 1e6);
  }
  return text;
}

InstallClient::InstallClient(GameLibrary& library, fs::path reference, StartHelper start_helper)
    : library_(library), reference_(std::move(reference)), start_helper_(std::move(start_helper)) {
  FollowRunningHelper();
}

void InstallClient::InstallEverything() {
  if (running_)
    return;
  const auto sources = library_.ReadyToInstall();
  waiting_.assign(sources.begin(), sources.end());
  batch_size_ = waiting_.size();
  problems_.clear();
  StartNext();
}

void InstallClient::InstallAddOn(const AddOn& add_on) {
  if (running_)
    return;
  const fs::path package = library_.FindPackage(add_on);
  std::error_code error;
  const uintmax_t size = fs::file_size(package, error);
  if (error)
    return;
  waiting_ = {{package, add_on.name, size, &add_on}};
  batch_size_ = 1;
  problems_.clear();
  StartNext();
}

void InstallClient::StartNext() {
  if (waiting_.empty())
    return;
  installing_ = waiting_.front();
  waiting_.pop_front();
  std::string title = "Installing " + installing_->name;
  if (batch_size_ > 1) {
    title += " (" + std::to_string(batch_size_ - waiting_.size()) + " of " +
             std::to_string(batch_size_) + ")";
  }
  if (installing_->add_on) {
    return Start({{protocol::job::kTitle, title},
                  {protocol::job::kPackage, installing_->path.string()},
                  {protocol::job::kUserFolder, library_.folders().user.string()}});
  }
  const fs::path reference = File("reference.txt");
  const std::vector<uint8_t> list = recomp::ReadWholeFile(reference_);
  if (!recomp::ReplaceFile(reference, list.data(), list.size()))
    return Fail(kStorageFull);
  Start({{protocol::job::kTitle, title},
         {protocol::job::kDiscImage, installing_->path.string()},
         {protocol::job::kReference, reference.string()},
         {protocol::job::kGameFolder, library_.folders().game.string()}});
}

void InstallClient::DeleteSources(const std::vector<fs::path>& sources) {
  if (running_ || sources.empty())
    return;
  recomp::KeyValues job{{protocol::job::kTitle, "Deleting"},
                        {protocol::job::kDeleteCount, std::to_string(sources.size())}};
  for (size_t i = 0; i < sources.size(); ++i)
    job[protocol::job::kDeletePrefix + std::to_string(i)] = sources[i].string();
  installing_.reset();
  problems_.clear();
  Start(std::move(job));
}

void InstallClient::RunTask(recomp::KeyValues job, std::string stop_question, TaskDone done) {
  if (running_)
    return;
  installing_.reset();
  problems_.clear();
  task_done_ = std::move(done);
  stop_question_ = std::move(stop_question);
  Start(std::move(job));
}

std::vector<InstallSource> InstallClient::TakeFinishedSources() {
  return running_ ? std::vector<InstallSource>{} : std::exchange(finished_, {});
}

void InstallClient::Start(recomp::KeyValues job) {
  job_id_ = NewJobId();
  job[protocol::job::kId] = job_id_;
  if (!recomp::WriteKeyValues(File(protocol::kJobFile), job)) {
    return Fail(kStorageFull);
  }
  shown_ = {.state = InstallStatus::State::kRunning,
            .title = recomp::TextValue(job, protocol::job::kTitle),
            .progress = "Starting"};
  running_ = true;
  last_heartbeat_.clear();
  last_heartbeat_at_ = Clock::now();
  helper_started_ = std::async(std::launch::async, start_helper_);
}

void InstallClient::Cancel() {
  recomp::WriteKeyValues(File(protocol::kCancelFile), {{protocol::job::kId, job_id_}},
                         recomp::Durability::kBestEffort);
}

void InstallClient::Fail(const std::string& problem) {
  waiting_.clear();
  FinishSource(problem);
}

void InstallClient::FinishSource(const std::string& problem) {
  running_ = false;
  shown_ = {};
  stop_question_.clear();
  if (task_done_) {
    if (!problem.empty())
      REXLOG_ERROR("helper: {}", problem);
    ShowLibraryState();
    return std::exchange(task_done_, nullptr)(problem);
  }
  if (!problem.empty()) {
    REXLOG_ERROR("install: {}", problem);
    const std::string name = installing_ && batch_size_ > 1 ? installing_->name + ": " : "";
    problems_ += (problems_.empty() ? "" : "\n") + name + problem;
    if (installing_ && !installing_->add_on)
      waiting_.clear();
  } else if (installing_) {
    finished_.push_back(*installing_);
  }
  installing_.reset();
  if (!waiting_.empty())
    return StartNext();
  shown_.problem = problems_;
  ShowLibraryState();
}

void InstallClient::FollowRunningHelper() {
  const recomp::KeyValues status = recomp::ReadKeyValues(File(protocol::kStatusFile));
  if (!IsActive(recomp::TextValue(status, protocol::status::kState)))
    return;
  std::error_code error;
  const auto written = fs::last_write_time(File(protocol::kStatusFile), error);
  if (error || fs::file_time_type::clock::now() - written > kHeartbeatTimeout)
    return;
  job_id_ = recomp::TextValue(status, protocol::status::kId);
  const auto job = recomp::ReadKeyValues(File(protocol::kJobFile));
  if (recomp::TextValue(job, protocol::job::kId) == job_id_ &&
      recomp::TextValue(job, protocol::job::kTask) == "install_textures")
    stop_question_ = "Stop here? You can resume later.";
  running_ = true;
  last_heartbeat_at_ = Clock::now();
  shown_.state = InstallStatus::State::kRunning;
  ShowProgress(status);
}

InstallStatus InstallClient::Status() {
  const auto now = Clock::now();
  const auto interval = running_ ? kRunningPollInterval : kIdlePollInterval;
  if (now - last_poll_ > interval) {
    const bool resumed_from_rest = now - last_poll_ > kLongestPollGap;
    if (resumed_from_rest)
      last_heartbeat_at_ = now;
    last_poll_ = now;
    if (running_)
      Poll(now);
    if (!running_)
      ShowLibraryState();
  }
  return shown_;
}

void InstallClient::Poll(Clock::time_point now) {
  const recomp::KeyValues status = recomp::ReadKeyValues(File(protocol::kStatusFile));
  const bool ours = recomp::TextValue(status, protocol::status::kId) == job_id_;
  const std::string heartbeat = recomp::TextValue(status, protocol::status::kHeartbeat);
  if (ours && heartbeat != last_heartbeat_) {
    last_heartbeat_ = heartbeat;
    last_heartbeat_at_ = now;
  }

  const bool answered = !last_heartbeat_.empty();
  const bool refused =
      helper_started_.valid() &&
      helper_started_.wait_for(std::chrono::seconds(0)) == std::future_status::ready &&
      !helper_started_.get();
  if (refused || now - last_heartbeat_at_ > (answered ? kHeartbeatTimeout : kHelperStartTimeout)) {
    Cancel();
    return Fail(answered ? kHelperStopped
                         : "The install helper did not start. Is an ELF loader running on the "
                           "console (port 9021)? A firmware newer than 14.42 needs an "
                           "updated helper.");
  }
  if (!ours)
    return;

  const std::string state = recomp::TextValue(status, protocol::status::kState);
  if (IsActive(state))
    return ShowProgress(status);
  if (state == protocol::state::kFailed) {
    return FinishSource(recomp::TextValue(status, protocol::status::kProblem));
  }
  REXLOG_INFO("install: {}, {} at {}/s", state,
              FormatBytes(double(recomp::NumberValue(status, protocol::status::kBytesDone))),
              FormatBytes(double(recomp::NumberValue(status, protocol::status::kBytesPerSecond))));
  if (state != protocol::state::kDone) {
    waiting_.clear();
    installing_.reset();
  }
  FinishSource("");
}

void InstallClient::ShowProgress(const recomp::KeyValues& status) {
  constexpr double kSlowestMeaningfulSpeed = 1e6;
  const double done = double(recomp::NumberValue(status, protocol::status::kBytesDone));
  const double total = double(recomp::NumberValue(status, protocol::status::kBytesTotal));
  const double speed = double(recomp::NumberValue(status, protocol::status::kBytesPerSecond));
  shown_.title = recomp::TextValue(status, protocol::status::kTitle);
  shown_.fraction = total > 0 ? done / total : 0;
  shown_.stop_question = stop_question_;
  shown_.can_stop =
      recomp::TextValue(status, protocol::status::kState) != protocol::state::kFinishing;
  if (!shown_.can_stop) {
    shown_.progress = "Finishing";
    return;
  }
  if (total <= 0) {
    shown_.can_stop = stop_question_.empty() && !task_done_;
    shown_.progress.clear();
    return;
  }
  shown_.progress = FormatBytes(done) + " of " + FormatBytes(total);
  if (speed > kSlowestMeaningfulSpeed || (speed > 0 && shown_.title == "Downloading 4K textures")) {
    const auto rate = speed < 1e6 ? std::to_string(int(speed / 1000 + .5)) + " KB" : FormatBytes(speed);
    shown_.progress += ", " + rate + "/s, " + TimeLeft((total - done) / speed);
  }
}

void InstallClient::ShowLibraryState() {
  using State = InstallStatus::State;
  if (library_.HasGame()) {
    shown_.state = State::kInstalled;
    shown_.message.clear();
    return;
  }
  const auto search = library_.FindDiscImage();
  if (!search.usable.empty()) {
    shown_.state = shown_.problem.empty() ? State::kReady : State::kFailed;
    shown_.message = "Your disc image was found.";
  } else {
    shown_.state = State::kNothingFound;
    shown_.message = search.problem.empty()
                         ? "Copy your disc image (.iso) to " + library_.folders().install.string() +
                               " to install the game."
                         : search.problem;
  }
}

}  // namespace asura
