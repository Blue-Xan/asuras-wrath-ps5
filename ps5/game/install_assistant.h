// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "game_library.h"
#include "install_client.h"
#include "shell/start_screen.h"

#include <chrono>
#include <optional>
#include <vector>

namespace asura {

class InstallAssistant {
 public:
  InstallAssistant(GameLibrary& library, InstallClient& installer)
      : library_(library), installer_(installer) {}

  std::optional<recomp::shell::Question> NextQuestion();

 private:
  std::optional<recomp::shell::Question> AskToCleanUp(std::vector<InstallSource> sources);
  std::optional<recomp::shell::Question> OfferNewAddOns();

  GameLibrary& library_;
  InstallClient& installer_;
  bool add_ons_offered_ = false;
  std::chrono::steady_clock::time_point next_search_{};
};

}  // namespace asura
