// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "game/install_client.h"

namespace asura {

class TexturePacks {
 public:
  TexturePacks(GameLibrary& library, InstallClient& installer)
      : library_(library), installer_(installer) {}

  std::optional<recomp::shell::Question> NextQuestion();
  recomp::shell::Item MenuItem();
  std::optional<recomp::shell::Item> RemoveItem();
  bool busy() const { return active_ && installer_.busy(); }
  void Cancel();
  recomp::shell::InstallStatus Status();

 private:
  void Refresh();
  void Ask();
  void Start(bool usb, bool remove);
  bool Continue(const std::string& problem, bool usb);
  void Remember();
  GameLibrary& library_;
  InstallClient& installer_;
  int restarts_ = 0;
  bool stop_ = false;
  std::chrono::steady_clock::time_point started_{};
  bool active_ = false, game_ = false, present_ = false, pending_ = false;
  std::string version_, address_, digest_, scopes_, installed_, offer_, previous_, asked_;
  std::string size_;
  std::chrono::steady_clock::time_point refresh_{};
  std::optional<recomp::shell::Question> question_;
};

}  // namespace asura
