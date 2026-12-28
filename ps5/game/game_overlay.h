// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "shell/canvas.h"
#include "shell/start_screen.h"
#include "shell/theme.h"

#include <functional>
#include <memory>
#include <vector>

#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>
#include <rex/ui/window.h>

namespace asura::ui {
class FpsCounterDialog;
}

namespace asura {

class GameOverlay {
 public:
  GameOverlay(rex::ui::Window* window, rex::ui::Presenter* presenter,
              std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer);
  ~GameOverlay();

  void ShowFrameRate(bool shown);
  void OpenSettings(std::vector<recomp::shell::Setting> settings, std::function<void()> closed);

 private:
  std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer_;
  recomp::shell::Theme theme_;
  recomp::shell::Fonts fonts_;
  ImFont* counter_font_ = nullptr;
  std::unique_ptr<rex::ui::ImGuiDrawer> imgui_drawer_;
  std::unique_ptr<ui::FpsCounterDialog> counter_;
};

}  // namespace asura
