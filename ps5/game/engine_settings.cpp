// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "engine_settings.h"
#include "game/bink_native.h"
#include "game/button_prompts.h"
#include "game/camera.h"
#include "game/cutscene_bars.h"
#include "game/frame_rate.h"
#include "game/game_files.h"
#include "game/game_state.h"
#include "game/graphics_effects.h"
#include "game/matinee_curves.h"
#include "game/skip_intro.h"
#include "mantra_renderer/render_scale.h"
#include "mantra_renderer/texture_replacement_file.h"
#include "platform/platform.h"
#include "ps5_pad_input.h"

#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>

REXCVAR_DECLARE(int32_t, ps5_display_height);

namespace rex::ui::vulkan {
double Ps5DisplayRate();
}

namespace asura {
namespace {

constexpr const char* kShaderCache = "/app0/shaders/mantra_shaders.mshc";
constexpr const char* kTexturePack = "/data/asura/textures";
constexpr const char* kInterfacePack = "/data/asura/textures/interface";
constexpr int kOriginalHeight = 720;
constexpr const char* kNoDisplayDeclaration = "/app0/keep-60-hz";

void SetEngineOption(std::string_view name, std::string_view value) {
  if (!rex::cvar::SetFlagByName(name, value))
    REXLOG_WARN("unknown engine setting: {}", name);
}

void SetEnvironmentDefault(const char* name, const std::string& value) {
  if (!std::getenv(name))
    platform::SetEnv(name, value.c_str());
}

uint32_t EffectsOff(const GameSettings& settings) {
  uint32_t off = 0;
  for (size_t i = 0; i < game::kGraphicsEffectCount; ++i) {
    const std::string_view key = game::kGraphicsEffects[i].key;
    if ((key == "motion_blur" && !settings.motion_blur) ||
        (key == "radial_blur" && !settings.speed_blur) ||
        (key == "depth_of_field" && !settings.depth_of_field)) {
      off |= 1u << i;
    }
  }
  return off;
}

}  // namespace

int DisplayHeight() {
  return REXCVAR_GET(ps5_display_height);
}

void ApplyConsoleDefaults(const GameSettings& settings) {
  const bool wants_120 = settings.frame_rate > 60;
  SetEngineOption("ps5_display_refresh", wants_120 ? "120" : "60");
  if (!wants_120)
    setenv("PS5_VIDEOOUT_PARAM_JSON", kNoDisplayDeclaration, 1);
  SetEngineOption("ps5_display_height", "2160");
  SetEngineOption("video_driver", "offscreen");
  SetEngineOption("hid_mappings_file", "");
  SetEngineOption("vulkan_require_vertex_pipeline_stores_and_atomics", "false");
  SetEngineOption("vulkan_require_geometry_shader", "false");
  SetEngineOption("vulkan_require_fill_mode_non_solid", "false");
  SetEngineOption("vulkan_allow_present_mode_immediate", "false");
  SetEngineOption("vulkan_allow_present_mode_mailbox", "false");
  SetEngineOption("present_letterbox", "true");
  SetEngineOption("video_mode_refresh_rate", "240");
  SetEngineOption("headless", "true");
  SetEnvironmentDefault("MANTRA_PIPELINE_SAFETY", "0");
  SetEnvironmentDefault("MANTRA_FIXED16_FLOAT", "1");
  SetEnvironmentDefault("MANTRA_SHADER_CACHE", kShaderCache);

  constexpr int kOriginalPercent = 100;
  game::SetNativeBink(true);
  game::SetMatineeSmoothing(true);
  game::SetCameraFov(kOriginalPercent);
  game::SetCameraShake(kOriginalPercent);
  const uint32_t height = uint32_t(DisplayHeight());
  mantra_set_window_size(height * 16 / 9, height);
  mantra_set_presentation(0, 0, 16.0 / 9.0);
}

void ApplyWhilePlaying(const GameSettings& settings) {
  mantra_set_render_scale(settings.render_scale);
  mantra_set_upscaler(int(settings.upscaler), settings.sharpness);
  game::SetFrameRateCap(settings.frame_rate);
  Ps5PadInputDriver::SetVibrationEnabled(settings.vibration);
}

void ApplyBeforeStart(const GameSettings& settings) {
  ApplyWhilePlaying(settings);
  mantra_set_fxaa(settings.anti_aliasing == AntiAliasing::kMsaaAndFxaa);
  if (settings.anti_aliasing == AntiAliasing::kOff)
    SetEnvironmentDefault("MANTRA_MSAA", "0");
  if (settings.anisotropy > 0) {
    SetEnvironmentDefault("MANTRA_ANISOTROPY", std::to_string(settings.anisotropy));
  }
  game::SetDisplayRate(rex::ui::vulkan::Ps5DisplayRate());
  game::SetCutsceneBarsRemoved(!settings.cutscene_bars);
  mantra_set_texture_replacements(kTexturePack);
  mantra_set_interface_replacements(settings.sharp_interface ? kInterfacePack : nullptr);
  rex::cvar::SetFlagByName("user_language", std::to_string(int(settings.language)));
  REXLOG_INFO("draws {}p, shows {}p, at most {} frames per second",
              int(kOriginalHeight * settings.render_scale), DisplayHeight(), settings.frame_rate);
}

void ReplaceGameFiles(rex::Runtime* runtime, const GameSettings& settings) {
  if (settings.skip_logos)
    game::SkipIntroMovies(runtime);
  game::GraphicsOptions options;
  options.effects_off = EffectsOff(settings);
  options.quality[game::kShadowQuality] = game::kQualityUltra;
  if (settings.direct_sticks)
    options.stick_deadzone[0] = options.stick_deadzone[1] = 0;
  game::ApplyGraphicsEffects(runtime, options, uint32_t(settings.language));
  if (settings.button_pictures == ButtonPictures::kPlayStation) {
    game::ApplyButtonPrompts(runtime, game::kButtonsPs3);
  }
  game::FixGameToc(runtime);
  game::WatchMapLoads(runtime);
}

}  // namespace asura
