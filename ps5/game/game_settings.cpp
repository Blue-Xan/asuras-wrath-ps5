// SPDX-License-Identifier: GPL-3.0-only
#include "common/key_value_file.h"
#include "game_settings.h"

#include <algorithm>
#include <functional>
#include <string_view>

#include <rex/logging.h>

namespace asura {
namespace {

template <typename T>
struct Value {
  const char* label;
  T value;
  const char* help = "";
};

struct Option {
  std::string key;
  std::string heading;
  std::string label;
  std::string help;
  int recommended = 0;
  std::vector<recomp::shell::Choice> choices;
  std::function<void(GameSettings&, int)> apply;
};

template <typename T>
Option MakeOption(const char* key, const char* label, T GameSettings::* field,
                  std::vector<Value<T>> values, int recommended, const char* help = "",
                  const char* heading = "") {
  Option option{key, heading, label, help, recommended, {}, {}};
  for (const Value<T>& value : values)
    option.choices.push_back({value.label, value.help});
  option.apply = [field, values = std::move(values)](GameSettings& settings, int choice) {
    settings.*field = values[size_t(choice)].value;
  };
  return option;
}

const std::vector<Option>& Options() {
  using S = GameSettings;
  static const std::vector<Option> options = {
      MakeOption<double>(
          "resolution", "Resolution", &S::render_scale,
          {{"720p", 1.0, "The resolution of the Xbox 360 game, enlarged to 4K."},
           {"1080p", 1.5, "Drawn at 1080p, then enlarged to 4K. Light on the console."},
           {"1440p", 2.0, "Drawn at 1440p, then enlarged to 4K."},
           {"4K", 3.0,
            "Drawn at full 4K. The sharpest picture, and nine times the pixels of the original."}},
          3, "", "Picture"),
      MakeOption<int>(
          "frame_rate", "Frame rate", &S::frame_rate,
          {{"30 fps", 30, "As the original."},
           {"60 fps", 60, "Everything moves more smoothly and answers your buttons faster."},
           {"120 fps", 120,
            "Up to 120. Busy fights run lower, so a TV with variable refresh (VRR) suits it best. "
            "Needs the console's 120 Hz output set to Automatic. Close and open the game after "
            "choosing it. If your TV takes 4K only at 60 Hz, the console sends it a smaller "
            "picture."}},
          1, ""),
      MakeOption<bool>("show_frame_rate", "Frame rate counter", &S::show_frame_rate,
                       {{"Off", false}, {"On", true}}, 0,
                       "Shows the frames per second in the top right corner during the game."),
      MakeOption<Upscaler>("upscaler", "Upscaling", &S::upscaler,
                           {{"Simple", Upscaler::kBilinear},
                            {"FSR 1", Upscaler::kFsr1},
                            {"Snapdragon GSR", Upscaler::kSnapdragonGsr},
                            {"NVIDIA Image Scaling", Upscaler::kNvidiaImageScaling}},
                           1,
                           "How a picture drawn below 4K is enlarged. FSR 1 keeps edges crisp. It "
                           "changes nothing at 4K."),
      MakeOption<double>("sharpness", "Sharpness", &S::sharpness,
                         {{"Off", 0.0}, {"Low", 0.3}, {"Medium", 0.55}, {"High", 0.85}}, 2,
                         "Extra crispness after enlarging. High can look harsh on faces."),
      MakeOption<AntiAliasing>("anti_aliasing", "Anti-aliasing", &S::anti_aliasing,
                               {{"Off", AntiAliasing::kOff},
                                {"MSAA", AntiAliasing::kMsaa},
                                {"MSAA and FXAA", AntiAliasing::kMsaaAndFxaa}},
                               1,
                               "Smooths jagged edges. MSAA is what the original uses. FXAA smooths "
                               "a little more, and softens the picture slightly."),
      MakeOption<int>("texture_filtering", "Texture filtering", &S::anisotropy,
                      {{"Original", 0}, {"4x", 4}, {"8x", 8}, {"16x", 16}}, 3,
                      "How sharp the ground and walls stay when seen at an angle."),
      MakeOption<bool>(
          "sharp_interface", "Sharp interface", &S::sharp_interface,
          {{"Off", false, "Use the original menus, letters and button pictures."},
           {"On", true,
            "Use menus, lettering and prompts from the installed 4K textures. "
            "This takes effect the next time you start the game."}},
          1),
      MakeOption<bool>("motion_blur", "Motion blur", &S::motion_blur,
                       {{"Off", false}, {"On", true}}, 1,
                       "Smears fast movement, as the original does."),
      MakeOption<bool>("speed_blur", "Speed blur", &S::speed_blur, {{"Off", false}, {"On", true}},
                       1, "Streaks from the middle of the picture during dives and charges."),
      MakeOption<bool>("depth_of_field", "Depth of field", &S::depth_of_field,
                       {{"Off", false}, {"On", true}}, 1,
                       "Blurs what is behind or in front of the action."),
      MakeOption<ButtonPictures>(
          "button_pictures", "Button pictures", &S::button_pictures,
          {{"PlayStation", ButtonPictures::kPlayStation}, {"Xbox 360", ButtonPictures::kXbox360}},
          0, "The buttons the game shows, in fights and menus.", "Controller"),
      MakeOption<bool>("vibration", "Vibration", &S::vibration, {{"Off", false}, {"On", true}}, 1,
                       "The controller shakes with blows and explosions."),
      MakeOption<bool>("direct_sticks", "Stick response", &S::direct_sticks,
                       {{"Original", false}, {"Direct", true}}, 1,
                       "The original ignores the first third of a stick's movement. Direct answers "
                       "a small push too."),
      MakeOption<Language>(
          "language", "Language", &S::language,
          {{"English", Language::kEnglish},
           {"Japanese", Language::kJapanese},
           {"German", Language::kGerman},
           {"French", Language::kFrench},
           {"Spanish", Language::kSpanish},
           {"Italian", Language::kItalian}},
          0,
          "The language of the game's text and menus. Voices can be changed in the "
          "game's own options.",
          "Game"),
      MakeOption<bool>("skip_logos", "Skip logos", &S::skip_logos, {{"Off", false}, {"On", true}},
                       1, "Goes straight to the title screen when the game starts."),
      MakeOption<bool>(
          "cutscene_bars", "Cutscene bars", &S::cutscene_bars,
          {{"Original", true}, {"Removed", false}}, 0,
          "Black bars above and below some cutscenes. Without them you see more of the "
          "picture, sometimes more than was meant to be seen."),
      MakeOption<bool>("check_for_updates", "Look for updates", &S::check_for_updates,
                       {{"When I ask", false}, {"At start", true}}, 1,
                       "Asks GitHub for the newest version of this app. Nothing is downloaded "
                       "before you agree. You can also check under Content. A copy from "
                       "RecompStore is updated by the store instead.",
                       "App"),
  };
  return options;
}

bool ChangesWhilePlaying(std::string_view key) {
  constexpr std::string_view kKeys[] = {"resolution", "frame_rate", "show_frame_rate",
                                        "upscaler",   "sharpness",  "vibration"};
  return std::find(std::begin(kKeys), std::end(kKeys), key) != std::end(kKeys);
}

const Option* FindOption(const std::string& key) {
  const auto& options = Options();
  const auto found = std::find_if(options.begin(), options.end(),
                                  [&](const Option& option) { return option.key == key; });
  return found == options.end() ? nullptr : &*found;
}

}  // namespace

SettingsStore::SettingsStore(std::filesystem::path file) : file_(std::move(file)) {
  const recomp::KeyValues saved = recomp::ReadKeyValues(file_);
  for (const Option& option : Options()) {
    if (!saved.contains(option.key))
      continue;
    const uint64_t last = option.choices.size() - 1;
    choices_[option.key] = int(std::min(recomp::NumberValue(saved, option.key), last));
  }
}

int SettingsStore::Chosen(const std::string& key) const {
  if (const auto found = choices_.find(key); found != choices_.end())
    return found->second;
  const Option* option = FindOption(key);
  return option ? option->recommended : 0;
}

void SettingsStore::Choose(const std::string& key, int choice) {
  choices_[key] = choice;
  recomp::KeyValues values;
  for (const auto& [name, chosen] : choices_)
    values[name] = std::to_string(chosen);
  if (!recomp::WriteKeyValues(file_, values))
    REXLOG_WARN("settings could not be saved");
  if (changed_)
    changed_(Current());
}

GameSettings SettingsStore::Current() const {
  GameSettings settings;
  for (const Option& option : Options())
    option.apply(settings, Chosen(option.key));
  return settings;
}

std::vector<recomp::shell::Setting> SettingsStore::MenuEntries() {
  std::vector<recomp::shell::Setting> entries;
  for (const Option& option : Options()) {
    entries.push_back({.heading = option.heading,
                       .label = option.label,
                       .choices = option.choices,
                       .chosen = Chosen(option.key),
                       .recommended = option.recommended,
                       .help = option.help,
                       .live = ChangesWhilePlaying(option.key),
                       .on_change = [this, key = option.key](int choice) { Choose(key, choice); }});
  }
  return entries;
}

std::string SettingsStore::Summary() const {
  const auto label = [this](const char* key) {
    return FindOption(key)->choices[size_t(Chosen(key))].label;
  };
  return label("resolution") + ", " + label("frame_rate");
}

}  // namespace asura
