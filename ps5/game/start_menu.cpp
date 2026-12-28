// SPDX-License-Identifier: GPL-3.0-only
#include "controller.h"
#include "menu_tabs.h"
#include "payload_loader.h"
#include "shell/start_screen.h"
#include "start_menu.h"

#include <filesystem>

#include <rex/logging.h>

namespace asura {
namespace {

constexpr const char* kThemeFolder = "/app0/themes/asura";
constexpr const char* kUpscalerWeights = "/app0/models/realesr-animevideov3-x3.bin";
constexpr const char* kInstallHelper = "/app0/payloads/recomp-installer.elf";
constexpr const char* kReferenceList = "/app0/assets/game_check/reference.txt";
constexpr int kDrawerZOrder = 64;

bool StartInstallHelper() {
  return SendToElfLoader(kInstallHelper);
}

}  // namespace

StartMenu::StartMenu(GameLibrary& library, SettingsStore& settings)
    : library_(library),
      settings_(settings),
      installer_(library, kReferenceList, &StartInstallHelper),
      assistant_(library, installer_) {}

bool StartMenu::Open(rex::ui::Window* window, rex::ui::Presenter* presenter,
                     std::unique_ptr<rex::ui::ImmediateDrawer> immediate_drawer,
                     float pixels_per_unit, Events events) {
  recomp::shell::Theme theme;
  std::string error;
  if (!immediate_drawer || !theme.Load(kThemeFolder, &error)) {
    REXLOG_ERROR("start screen: {}", immediate_drawer ? error : "no drawer");
    return false;
  }
  immediate_drawer_ = std::move(immediate_drawer);
  immediate_drawer_->SetPresenter(presenter);
  recomp::shell::Fonts fonts;
  imgui_drawer_ = std::make_unique<rex::ui::ImGuiDrawer>(
      window, kDrawerZOrder,
      [&](ImFontAtlas* atlas) { fonts = recomp::shell::AddFonts(atlas, theme, pixels_per_unit); });
  imgui_drawer_->SetPresenterAndImmediateDrawer(presenter, immediate_drawer_.get());
  gallery_ = std::make_unique<GalleryArt>(library_, kUpscalerWeights);

  recomp::shell::Hooks hooks;
  hooks.read_pad = &ReadMenuPad;
  hooks.install_status = [this] {
    const auto status = installer_.Status();
    gallery_->SetPaused(installer_.busy());
    return status;
  };
  hooks.start_install = [this] { installer_.InstallEverything(); };
  hooks.cancel_install = [this] { installer_.Cancel(); };
  hooks.leaving = [this] { gallery_->Stop(); };
  hooks.play = std::move(events.play);
  hooks.quit = std::move(events.quit);
  hooks.play_note = [this] {
    return settings_.Summary() + "\nIn the game, L1 + R1 + touch pad opens the settings";
  };
  hooks.play_problem = [this] { return PlayProblem(); };
  hooks.clock = &ClockText;
  hooks.next_picture = [this] { return gallery_->Next(); };
  hooks.next_question = [this] { return assistant_.NextQuestion(); };

  auto tabs = MakeMenuTabs(
      library_, settings_,
      {.game = [this] { installer_.InstallEverything(); },
       .add_on = [this](const AddOn& add_on) { installer_.InstallAddOn(add_on); },
       .delete_source =
           [this](const std::filesystem::path& source) { installer_.DeleteSources({source}); },
       .busy = [this] { return installer_.busy(); }});
  new recomp::shell::StartScreen(
      imgui_drawer_.get(), recomp::shell::Canvas(std::move(theme), fonts, immediate_drawer_.get()),
      std::move(tabs), std::move(hooks));
  return true;
}

std::string StartMenu::PlayProblem() const {
  if (library_.HasTitleUpdate()) {
    return "Remove default.xexp from " + library_.folders().game.string() +
           ". This version runs the game without its title update.";
  }
  return {};
}

void StartMenu::Close() {
  gallery_.reset();
  if (imgui_drawer_)
    imgui_drawer_->SetPresenterAndImmediateDrawer(nullptr, nullptr);
  imgui_drawer_.reset();
  if (immediate_drawer_)
    immediate_drawer_->SetPresenter(nullptr);
  immediate_drawer_.reset();
}

}  // namespace asura
