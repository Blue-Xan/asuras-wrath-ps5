// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "gallery_art.h"
#include "game_library.h"
#include "game_settings.h"
#include "install_assistant.h"
#include "install_client.h"
#include "textures/texture_packs.h"
#include "updater.h"

#include <functional>
#include <memory>
#include <string>

#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>

namespace asura {

class StartMenu {
 public:
  struct Events {
    std::function<void()> play;
    std::function<void()> quit;
  };

  StartMenu(GameLibrary& library, SettingsStore& settings);

  bool Open(rex::ui::Window* window, rex::ui::Presenter* presenter,
            std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer, float pixels_per_unit,
            Events events);
  void Close();

 private:
  std::string PlayProblem() const;

  GameLibrary& library_;
  SettingsStore& settings_;
  InstallClient installer_;
  InstallAssistant assistant_;
  Updater updater_;
  TexturePacks packs_;
  std::function<void()> quit_;
  std::unique_ptr<GalleryArt> gallery_;
  std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer_;
  std::unique_ptr<rex::ui::ImGuiDrawer> imgui_drawer_;
};

}  // namespace asura
