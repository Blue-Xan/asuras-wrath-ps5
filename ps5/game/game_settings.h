// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "shell/start_screen.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace asura {

enum class Upscaler { kBilinear = 0, kFsr1 = 4, kSnapdragonGsr = 5, kNvidiaImageScaling = 6 };
enum class AntiAliasing { kOff, kMsaa, kMsaaAndFxaa };
enum class ButtonPictures { kPlayStation, kXbox360 };
enum class Language { kEnglish = 1, kJapanese, kGerman, kFrench, kSpanish, kItalian };

struct GameSettings {
  double render_scale = 1;
  int frame_rate = 30;
  Upscaler upscaler = Upscaler::kBilinear;
  double sharpness = 0;
  AntiAliasing anti_aliasing = AntiAliasing::kMsaa;
  bool show_frame_rate = false;
  int anisotropy = 0;
  bool sharp_interface = true;
  bool motion_blur = true;
  bool speed_blur = true;
  bool depth_of_field = true;
  ButtonPictures button_pictures = ButtonPictures::kPlayStation;
  bool vibration = true;
  bool direct_sticks = false;
  Language language = Language::kEnglish;
  bool skip_logos = false;
  bool cutscene_bars = true;
  bool check_for_updates = true;
};

class SettingsStore {
 public:
  explicit SettingsStore(std::filesystem::path file);

  GameSettings Current() const;
  std::vector<recomp::shell::Setting> MenuEntries();
  std::string Summary() const;
  void OnChange(std::function<void(const GameSettings&)> callback) {
    changed_ = std::move(callback);
  }

 private:
  int Chosen(const std::string& key) const;
  void Choose(const std::string& key, int choice);

  std::filesystem::path file_;
  std::map<std::string, int> choices_;
  std::function<void(const GameSettings&)> changed_;
};

}  // namespace asura
