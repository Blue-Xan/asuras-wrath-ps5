// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#pragma once

#include "game_library.h"
#include "game_overlay.h"
#include "game_settings.h"
#include "start_menu.h"

#include <atomic>
#include <memory>

#include <rex/runtime.h>
#include <rex/system/interfaces/graphics.h>
#include <rex/system/xthread.h>
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context_sdl.h>

namespace asura {

class TitleApp {
 public:
  TitleApp();

  [[noreturn]] void Run();

 private:
  static void InitializeLogging();
  void InitializeGraphics();
  void OpenStartMenu();
  void StartGame();
  void UseSettings(const GameSettings& settings);
  void OpenSettingsInGame();
  void SetUpRuntime();
  void LoadExecutable();
  void WatchGame();
  void EndGame();

  GameLibrary library_;
  SettingsStore settings_;
  std::unique_ptr<rex::ui::SDLWindowedAppContext> app_context_;
  std::unique_ptr<rex::system::IGraphicsSystem> graphics_;
  std::unique_ptr<rex::ui::Window> window_;
  StartMenu menu_;
  std::unique_ptr<GameOverlay> overlay_;
  std::unique_ptr<rex::Runtime> runtime_;
  rex::system::object_ref<rex::system::XThread> main_thread_;
  std::atomic<bool> game_ended_{false};
};

}  // namespace asura
