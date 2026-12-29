// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "common/content_paths.h"
#include "common/display_request.h"
#include "crash_reporter.h"
#include "debug/fault_report.h"
#include "engine_settings.h"
#include "game/frame_rate.h"
#include "game/scaleform_layout.h"
#include "generated/default/asurawrath_init.h"
#include "platform/platform.h"
#include "ps5_audio.h"
#include "ps5_pad_input.h"
#include "shell/layout.h"
#include "title_app.h"
#include "title_exit.h"
#include "title_log.h"

#include <filesystem>
#include <thread>

#include <rex/cvar.h>
#include <rex/input/device_assignment.h>
#include <rex/input/input_system.h>
#include <rex/input/nop/nop_input_driver.h>
#include <rex/kernel/init.h>
#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/graphics_provider.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>

#ifdef ASURA_DEVELOPER_BUILD
#include "developer_tools.h"
#include "game/game_state.h"
#include "mantra_renderer/texture_replacement_file.h"

#include <algorithm>
#include <mutex>
#endif

extern "C" {
int sceSystemServiceHideSplashScreen(void);
rex::system::IGraphicsSystem* rex_gpu_create(uint32_t abi_version,
                                             const rex::system::GpuCreateInfo* info);
void mantra_set_device_lost_handler(void (*handler)(const char*));
}

namespace asura {
namespace {

constexpr const char* kDataFolder = "/data/asura";

#ifdef ASURA_DEVELOPER_BUILD
std::mutex texture_mutex;
game::GameState texture_scene;
mantra::TextureFrame peak;
bool tracking = false, finished = false;

void LogTextureScene() {
  if (!tracking) return;
  constexpr double mib = 1048576.0;
  title_log::Line("Texture peaks place %d stage %d: need %.1f MiB, given %.1f MiB, "
                  "denied %.1f MiB, reduced %u pictures, guest %.1f MiB, staging %.1f MiB",
                  int(texture_scene.place), texture_scene.stage, peak.need / mib,
                  peak.given / mib, peak.denied / mib, peak.reduced, peak.guest / mib,
                  peak.staging / mib);
  peak = {};
}

void RecordTextureFrame(const mantra::TextureFrame& frame) {
  const auto scene = game::CurrentGameState();
  std::lock_guard lock(texture_mutex);
  if (finished) return;
  if (!tracking || scene.changes != texture_scene.changes) {
    LogTextureScene();
    texture_scene = scene;
    tracking = true;
  }
  peak.need = std::max(peak.need, frame.need);
  peak.given = std::max(peak.given, frame.given);
  peak.denied = std::max(peak.denied, frame.denied);
  peak.reduced = std::max(peak.reduced, frame.reduced);
  peak.guest = std::max(peak.guest, frame.guest);
  peak.staging = std::max(peak.staging, frame.staging);
}
#endif

GameFolders Folders() {
  const std::filesystem::path root = kDataFolder;
  return {root / "install", root / "game", platform::FilesDir(), platform::CacheDir()};
}

void OnDeviceLost(const char* message) {
  title_log::Line("GPU device lost: %s", message ? message : "");
  if (auto* runtime = rex::Runtime::instance(); runtime && runtime->kernel_state()) {
    WaitForSaves(runtime->kernel_state());
  }
  LeaveTitleWithNotice("the GPU device was lost",
                       "Asura's Wrath stopped: the graphics driver failed. Please report it with "
                       "/data/asura/asura.log.");
}

std::unique_ptr<rex::system::IInputSystem> CreateInput(std::function<void()> open_menu) {
  auto input = std::make_unique<rex::input::InputSystem>(nullptr);
  auto pad = std::make_unique<Ps5PadInputDriver>();
  if (pad->Setup() == X_STATUS_SUCCESS) {
    pad->ServeGame(std::move(open_menu));
    input->AddDriver(std::move(pad));
  } else {
    input->AddDriver(std::make_unique<rex::input::nop::NopInputDriver>(nullptr, 0));
  }
  input->SetDeviceAssignment(std::make_unique<rex::input::SharedAssignment>());
  return input;
}

void RequestDisplay(const GameSettings& settings) {
  constexpr int kStandardRate = 60;
  if (!recomp::RequestHighRefresh("/app0/sce_sys/param.json", settings.frame_rate > kStandardRate))
    REXLOG_WARN("the console could not be asked for another refresh rate");
}

}  // namespace

TitleApp::TitleApp()
    : library_(Folders()),
      settings_(std::filesystem::path(kDataFolder) / "settings.ini"),
      menu_(library_, settings_) {
  InitializeLogging();
  std::error_code error;
  std::filesystem::create_directories(library_.folders().install, error);
  std::filesystem::create_directories(library_.folders().cache, error);
  if (!std::filesystem::is_directory(library_.folders().cache, error)) {
    LeaveTitleWithNotice("the data folder can't be created",
                         "Asura's Wrath can't use /data/asura. Your homebrew enabler has to give "
                         "games access to /data.");
  }
  ApplyConsoleDefaults(settings_.Current());
  RequestDisplay(settings_.Current());
  settings_.OnChange([this](const GameSettings& settings) { UseSettings(settings); });
  rex::cvar::FinalizeInit();
}

void TitleApp::InitializeLogging() {
  char program[] = "asura_wrath";
  char* arguments[] = {program, nullptr};
  rex::cvar::Init(1, arguments);
  rex::InitLoggingEarly();
  rex::LogConfig config;
  config.log_to_console = false;
  config.default_level = spdlog::level::info;
  config.extra_sinks.push_back(title_log::MakeSink());
  rex::InitLogging(config);
  title_log::RedirectStandardError();
}

void TitleApp::Run() {
  InitializeGraphics();
  sceSystemServiceHideSplashScreen();
  OpenStartMenu();
  app_context_->RunMainMessageLoop();
  if (!runtime_)
    LeaveTitle("closed from the start screen");
  WaitForSaves(runtime_->kernel_state());
  game::StopFrameRateHook();
#ifdef ASURA_DEVELOPER_BUILD
  {
    std::lock_guard lock(texture_mutex);
    finished = true;
    LogTextureScene();
  }
#endif
  LeaveTitle("the game ended");
}

void TitleApp::InitializeGraphics() {
  app_context_ = std::make_unique<rex::ui::SDLWindowedAppContext>();
  if (!app_context_->Initialize())
    LeaveTitle("no SDL application context");

  rex::system::GpuCreateInfo info;
  info.struct_size = sizeof info;
  info.backend = "vulkan";
  graphics_.reset(rex_gpu_create(rex::system::kGpuPluginAbiVersion, &info));
  if (!graphics_)
    LeaveTitleWithNotice(
        "the renderer could not be created",
        "Asura's Wrath could not start its graphics. Please report it with /data/asura/asura.log.");
  mantra_set_device_lost_handler(&OnDeviceLost);
  if (XFAILED(graphics_->SetupPresentation(app_context_.get())) || !graphics_->presenter()) {
    LeaveTitleWithNotice(
        "the Vulkan device could not be set up",
        "Asura's Wrath could not start its graphics. Please report it with /data/asura/asura.log.");
  }
  REXLOG_INFO("Vulkan device ready");

  window_ = rex::ui::Window::Create(*app_context_, "asura_wrath");
  if (!window_ || !window_->Open())
    LeaveTitleWithNotice(
        "the display could not be opened",
        "Asura's Wrath could not start its graphics. Please report it with /data/asura/asura.log.");
  window_->SetPresenter(graphics_->presenter());
}

void TitleApp::OpenStartMenu() {
  const auto play = [this] {
    app_context_->CallInUIThreadDeferred([this] {
      menu_.Close();
      StartGame();
    });
  };
  const auto quit = [this] { app_context_->RequestDeferredQuit(); };
  if (!menu_.Open(window_.get(), graphics_->presenter(),
                  graphics_->provider()->CreateImmediateDrawer(),
                  float(DisplayHeight()) / recomp::shell::layout::kScreenHeight, {play, quit})) {
    LeaveTitle("the start screen could not be opened");
  }
  REXLOG_INFO("start screen open");
}

void TitleApp::StartGame() {
  GameSettings settings = settings_.Current();
#ifdef ASURA_DEVELOPER_BUILD
  mantra::SetTextureReporter(&RecordTextureFrame);
  if (developer::Flag("ASURA_ORIGINAL_SETTINGS"))
    settings = GameSettings{};
#endif
  ApplyBeforeStart(settings);
  overlay_ = std::make_unique<GameOverlay>(window_.get(), graphics_->presenter(),
                                           graphics_->provider()->CreateImmediateDrawer());
  overlay_->ShowFrameRate(settings.show_frame_rate);
  SetUpRuntime();
  LoadExecutable();

  crash_reporter::ReportUnhandledGuestFaults();
  debug::InstallFaultReport(runtime_.get());
  ReplaceGameFiles(runtime_.get(), settings);
  main_thread_ = runtime_->PrepareModuleLaunch();
  if (!main_thread_)
    LeaveTitle("the game's main thread could not be created");
  runtime_->graphics_system()->InitializeShaderStorage(library_.folders().cache, kTitleId, true);
  game::StartFrameRateHook(runtime_.get());
  game::SetScaleformMemory(runtime_->memory());
  REXLOG_INFO("starting the game");
  main_thread_->Resume();
  WatchGame();
}

void TitleApp::UseSettings(const GameSettings& settings) {
  RequestDisplay(settings);
  if (!overlay_)
    return;
  ApplyWhilePlaying(settings);
  overlay_->ShowFrameRate(settings.show_frame_rate);
}

void TitleApp::OpenSettingsInGame() {
  REXLOG_INFO("settings opened in the game");
  overlay_->OpenSettings(settings_.MenuEntries(), &Ps5PadInputDriver::ReturnToGame);
}

void TitleApp::SetUpRuntime() {
  const GameFolders& folders = library_.folders();
  runtime_ = std::make_unique<rex::Runtime>(folders.game, folders.user, std::filesystem::path(),
                                            folders.cache, std::filesystem::path());
  runtime_->set_app_context(app_context_.get());
  runtime_->set_display_window(window_.get());

  rex::RuntimeConfig config;
  config.graphics = std::move(graphics_);
  config.audio_factory = REX_AUDIO_BACKEND(Ps5AudioSystem);
  config.input_factory = [this](bool) {
    return CreateInput(
        [this] { app_context_->CallInUIThreadDeferred([this] { OpenSettingsInGame(); }); });
  };
  config.kernel_init = rex::kernel::InitializeKernel;
  rex::PPCImageInfo image = PPCImageConfig;
  if (const auto status = runtime_->Setup(image, std::move(config)); XFAILED(status)) {
    REXLOG_ERROR("Runtime::Setup: {:08X}", uint32_t(status));
    LeaveTitle("the runtime did not start");
  }
  if (image.register_modules)
    image.register_modules(runtime_->kernel_state());
  if (runtime_->input_system()) {
    static_cast<rex::input::InputSystem*>(runtime_->input_system())->AttachWindow(window_.get());
  }
  REXLOG_INFO("runtime ready");
}

void TitleApp::LoadExecutable() {
  if (const auto status = runtime_->LoadXexImage("game:\\default.xex"); XFAILED(status)) {
    REXLOG_ERROR("LoadXexImage: {:08X}", uint32_t(status));
    LeaveTitle("default.xex could not be loaded");
  }
  if (const uint32_t title_id = runtime_->kernel_state()->title_id(); title_id != kTitleId) {
    REXLOG_ERROR("default.xex has title id {:08X}", title_id);
    LeaveTitle("this is not Asura's Wrath");
  }
  REXLOG_INFO("default.xex loaded");
}

void TitleApp::WatchGame() {
  std::thread([this] {
    main_thread_->Wait(0, 0, 0, nullptr);
    EndGame();
  }).detach();
#ifdef ASURA_DEVELOPER_BUILD
  std::thread([this] {
    developer::MonitorGame(runtime_->kernel_state(), game_ended_, [this] { EndGame(); });
  }).detach();
#endif
}

void TitleApp::EndGame() {
  if (!game_ended_.exchange(true))
    app_context_->RequestDeferredQuit();
}

}  // namespace asura
