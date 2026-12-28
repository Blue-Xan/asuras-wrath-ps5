// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "common/key_value_file.h"
#include "install_client.h"
#include "shell/start_screen.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <string>

namespace asura {

class Updater {
 public:
  struct Surroundings {
    std::string version;
    std::string feed;
    bool updated_by_store = false;
    std::filesystem::path title;
    std::filesystem::path install;
    std::function<bool()> start_helper;
    std::function<bool()> high_refresh;
    std::function<void()> close_app;
  };

  Updater(InstallClient& installer, Surroundings surroundings);

  void Check();
  std::optional<recomp::shell::Question> NextQuestion();
  recomp::shell::Item MenuItem();

 private:
  using Clock = std::chrono::steady_clock;
  enum class State { kNotChecked, kChecking, kUpToDate, kAvailable, kUnknown };

  std::filesystem::path File(const char* name) const { return around_.install / name; }
  std::filesystem::path UpdateFolder() const;
  std::string OfferedVersion() const;
  void FollowCheck();
  void EndCheck(const std::string& problem);
  void ContinueEarlierUpdate();
  void Download();
  void Apply();
  void RemoveFiles(const std::string& finished_version);
  void AskToInstall(const std::string& version, bool interrupted);
  void Report(const std::string& title, const std::string& text);
  void OfferUpdate();
  bool MarkTitleFolder();
  void RunTask(const char* task, const std::string& title, recomp::KeyValues job,
               std::function<void()> done);

  InstallClient& installer_;
  Surroundings around_;
  State state_ = State::kNotChecked;
  recomp::KeyValues offer_;
  std::string problem_;
  std::string check_id_;
  std::string marker_;
  std::future<bool> helper_started_;
  Clock::time_point check_started_{};
  Clock::time_point next_look_{};
  bool looked_for_earlier_update_ = false;
  bool closing_ = false;
  std::optional<recomp::shell::Question> question_;
};

}  // namespace asura
