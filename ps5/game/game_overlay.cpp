// SPDX-License-Identifier: GPL-3.0-only
#include "controller.h"
#include "engine_settings.h"
#include "game_overlay.h"
#include "menu_tabs.h"
#include "shell/layout.h"
#include "shell/quick_menu.h"
#include "ui/fps_counter.h"

#include <string>
#include <utility>

#include <rex/logging.h>

namespace asura {
namespace {

constexpr const char* kThemeFolder = "/app0/themes/asura";
constexpr float kCounterSize = 18;
constexpr int kDrawerZOrder = 64;
constexpr int kTopRight = 1;

}  // namespace

GameOverlay::GameOverlay(rex::ui::Window* window, rex::ui::Presenter* presenter,
                         std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer)
    : immediate_drawer_(std::move(immediate_drawer)) {
  std::string error;
  if (!theme_.Load(kThemeFolder, &error))
    REXLOG_ERROR("in-game settings: {}", error);
  theme_.pictures.clear();
  immediate_drawer_->SetPresenter(presenter);
  const float scale = float(DisplayHeight()) / recomp::shell::layout::kScreenHeight;
  imgui_drawer_ =
      std::make_unique<rex::ui::ImGuiDrawer>(window, kDrawerZOrder, [&](ImFontAtlas* atlas) {
        fonts_ = recomp::shell::AddFonts(atlas, theme_, scale);
        counter_font_ = atlas->AddFontFromFileTTF((theme_.folder / theme_.bold_font).c_str(),
                                                  kCounterSize * scale);
      });
  imgui_drawer_->SetPresenterAndImmediateDrawer(presenter, immediate_drawer_.get());
  ui::SetFpsCorner(kTopRight);
}

GameOverlay::~GameOverlay() = default;

void GameOverlay::ShowFrameRate(bool shown) {
  if (shown == bool(counter_))
    return;
  counter_ =
      shown ? std::make_unique<ui::FpsCounterDialog>(imgui_drawer_.get(), counter_font_) : nullptr;
}

void GameOverlay::OpenSettings(std::vector<recomp::shell::Setting> settings,
                               std::function<void()> closed) {
  new recomp::shell::QuickMenu(
      imgui_drawer_.get(), recomp::shell::Canvas(theme_, fonts_, immediate_drawer_.get()),
      GroupSettings(std::move(settings)), {.read_pad = &ReadMenuPad, .closed = std::move(closed)});
}

}  // namespace asura
