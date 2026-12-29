// SPDX-License-Identifier: GPL-3.0-only
#include "app_version.h"
#include "controller.h"
#include "menu_tabs.h"
#include "payload_loader.h"
#include "shell/start_screen.h"
#include "start_menu.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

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

bool IsUpdatedByRecompStore() {
  std::error_code error;
  return std::filesystem::exists("/app0/recompstore-install.json", error) ||
         std::filesystem::exists("/data/recompstore/installed/PPSA43817.txt", error);
}

std::string UpdateFeed() {
#ifdef ASURA_DEVELOPER_BUILD
  if (const char* feed = std::getenv("ASURA_UPDATE_FEED"))
    return feed;
#endif
  return kUpdateFeed;
}

}  // namespace

StartMenu::StartMenu(GameLibrary& library, SettingsStore& settings)
    : library_(library),
      settings_(settings),
      installer_(library, kReferenceList, &StartInstallHelper),
      assistant_(library, installer_),
      updater_(installer_, {.version = kAppVersion,
                            .feed = UpdateFeed(),
                            .updated_by_store = IsUpdatedByRecompStore(),
                            .title = "/app0",
                            .install = library.folders().install,
                            .start_helper = &StartInstallHelper,
                            .high_refresh = [this] { return settings_.Current().frame_rate > 60; },
                            .close_app = [this] { quit_(); }}),
      packs_(library, installer_) {}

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
  hooks.version = std::string("v") + kAppVersion;
  hooks.play_hint = "In game, press L1 + R1 + touch pad for settings";
  hooks.read_pad = &ReadMenuPad;
  hooks.install_status = [this] {
    const bool pack = packs_.busy();
    auto status = pack ? packs_.Status() : installer_.Status();
    status.compare = pack && status.title != "Removing 4K textures";
    gallery_->SetPaused(installer_.busy() && !status.compare);
    return status;
  };
  hooks.start_install = [this] { installer_.InstallEverything(); };
  hooks.cancel_install = [this] {
    if (packs_.busy())
      packs_.Cancel();
    else
      installer_.Cancel();
  };
  hooks.leaving = [this] { gallery_->Stop(); };
  hooks.play = std::move(events.play);
  quit_ = events.quit;
  hooks.quit = std::move(events.quit);
  hooks.play_note = [this] { return settings_.Summary(); };
  hooks.play_problem = [this] { return PlayProblem(); };
  hooks.clock = &ClockText;
  hooks.next_picture = [this] { return gallery_->Next(); };
  hooks.next_question = [this] {
    auto question = assistant_.NextQuestion();
    if (!question)
      question = updater_.NextQuestion();
    if (!question)
      question = packs_.NextQuestion();
    if (question && question->title == "Download 4K textures?") {
      question->prominent = true;
      question->accept_label = "Yes";
      question->text = "Sharper characters, scenery, menus and text.\n\n" + question->text;
    }
    return question;
  };
  if (settings_.Current().check_for_updates)
    updater_.Check();

  auto tabs = MakeMenuTabs(
      library_, settings_,
      {.game = [this] { installer_.InstallEverything(); },
       .add_on = [this](const AddOn& add_on) { installer_.InstallAddOn(add_on); },
       .delete_source =
           [this](const std::filesystem::path& source) { installer_.DeleteSources({source}); },
       .busy = [this] { return installer_.busy(); },
       .app_item = [this] { return updater_.MenuItem(); },
       .pack_item = [this] { return packs_.MenuItem(); },
       .remove_item = [this] { return packs_.RemoveItem(); }});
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
