// SPDX-License-Identifier: GPL-3.0-only
#include "input/pad_remap.h"
#include "platform/platform.h"
#include "ui/game_assets.h"

namespace asura::ui {

std::filesystem::path GameCacheRoot() {
  return platform::CacheDir();
}

}  // namespace asura::ui

namespace asura::input {

void PressTouchControl(int) {}

}  // namespace asura::input
