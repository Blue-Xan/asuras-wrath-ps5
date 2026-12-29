// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "common/key_value_file.h"
#include "game_library.h"
#include "shell/start_screen.h"

#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <vector>

namespace asura {

inline constexpr char kHelperStopped[] = "The install helper stopped answering. Try again.";

class InstallClient {
 public:
  using StartHelper = std::function<bool()>;

  InstallClient(GameLibrary& library, std::filesystem::path reference, StartHelper start_helper);

  void InstallEverything();
  void InstallAddOn(const AddOn& add_on);
  void Cancel();
  recomp::shell::InstallStatus Status();
  bool busy() const { return running_; }
  std::vector<InstallSource> TakeFinishedSources();
  void DeleteSources(const std::vector<std::filesystem::path>& sources);

  using TaskDone = std::function<void(const std::string& problem)>;
  void RunTask(recomp::KeyValues job, std::string stop_question, TaskDone done);
  bool helper_answered() const { return running_ && !last_heartbeat_.empty(); }

 private:
  using Clock = std::chrono::steady_clock;

  std::filesystem::path File(const char* name) const { return library_.folders().install / name; }
  void Start(recomp::KeyValues job);
  void StartNext();
  void Fail(const std::string& problem);
  void FinishSource(const std::string& problem);
  void FollowRunningHelper();
  void Poll(Clock::time_point now);
  void ShowProgress(const recomp::KeyValues& status);
  void ShowLibraryState();

  GameLibrary& library_;
  std::filesystem::path reference_;
  StartHelper start_helper_;
  recomp::shell::InstallStatus shown_;
  std::string job_id_;
  std::deque<InstallSource> waiting_;
  std::optional<InstallSource> installing_;
  std::vector<InstallSource> finished_;
  size_t batch_size_ = 0;
  std::string problems_;
  std::future<bool> helper_started_;
  std::string last_heartbeat_;
  TaskDone task_done_;
  std::string stop_question_;
  bool running_ = false;
  Clock::time_point last_poll_ = Clock::now();
  Clock::time_point last_heartbeat_at_{};
};

std::string FormatBytes(double bytes);

}  // namespace asura
