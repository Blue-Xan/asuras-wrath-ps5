// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "game_library.h"
#include "game_settings.h"
#include "shell/start_screen.h"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace asura {

struct InstallActions {
  std::function<void()> game;
  std::function<void(const AddOn&)> add_on;
  std::function<void(const std::filesystem::path&)> delete_source;
  std::function<bool()> busy;
  std::function<recomp::shell::Item()> app_item;
};

std::vector<recomp::shell::Tab> MakeMenuTabs(GameLibrary& library, SettingsStore& settings,
                                             InstallActions install);
std::string ClockText();

}  // namespace asura
