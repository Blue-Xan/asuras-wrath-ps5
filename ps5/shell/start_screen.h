// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "canvas.h"
#include "ember_field.h"
#include "pixels.h"
#include "press_tracker.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

namespace recomp::shell {

struct Choice {
  std::string label;
  std::string help;
};

struct Setting {
  std::string heading;
  std::string label;
  std::vector<Choice> choices;
  int chosen = 0;
  int recommended = 0;
  std::string help;
  bool live = false;
  std::function<void(int)> on_change;
};

void ChangeSetting(Setting& setting, const Pad& pressed);

struct Item {
  std::string heading;
  std::string label;
  std::string state;
  std::string help;
  bool highlighted = false;
  std::string action_label;
  std::string confirmation;
  std::function<void()> action;
};

struct Credit {
  std::string name;
  std::string contribution;

  bool is_heading() const { return contribution.empty(); }
};

struct InstallStatus {
  enum class State { kNothingFound, kReady, kRunning, kFailed, kInstalled };
  State state = State::kNothingFound;
  double fraction = 0;
  std::string title;
  std::string progress;
  std::string message;
  std::string problem;
  std::string stop_question;
  bool can_stop = true;
};

struct Tab {
  enum class Kind { kHome, kItems, kSettings, kCredits };
  Kind kind = Kind::kHome;
  std::string title_picture;
  std::string background;
  std::function<std::vector<Item>()> items;
  std::vector<Setting> settings;
  std::vector<Credit> credits;
};

struct NamedPicture {
  std::string name;
  Pixels pixels;
};

struct QuestionOption {
  std::string label;
  std::string detail;
  bool ticked = false;
};

struct Question {
  std::string title;
  std::string text;
  std::string accept_label;
  std::string decline_label;
  std::vector<QuestionOption> options;
  std::function<void(const std::vector<bool>& ticked)> on_accept;
  std::function<void()> on_decline;
};

struct Hooks {
  std::function<Pad()> read_pad;
  std::function<InstallStatus()> install_status;
  std::function<void()> start_install;
  std::function<void()> cancel_install;
  std::function<void()> leaving;
  std::function<void()> play;
  std::function<void()> quit;
  std::function<std::string()> play_note;
  std::function<std::string()> play_problem;
  std::function<std::string()> clock;
  std::function<std::optional<NamedPicture>()> next_picture;
  std::function<std::optional<Question>()> next_question;
};

class StartScreen final : public rex::ui::ImGuiDialog {
 public:
  StartScreen(rex::ui::ImGuiDrawer* drawer, Canvas canvas, std::vector<Tab> tabs, Hooks hooks);

 protected:
  void OnDraw(ImGuiIO& io) override;
  void OnClose() override;

 private:
  struct Hint {
    Button button;
    std::string label;
  };
  using Hints = std::vector<Hint>;

  Pad ReadPresses(float dt);
  void GoToTab(size_t index);
  void MoveSelection(int count, const Pad& pressed);

  void DrawBackground(float dt);
  void DrawHeader(const Pad& pressed, float dt);
  void DrawFooter(const Hints& hints);
  void DrawFadeToGame(float dt);
  Hints DrawQuestion(const Pad& pressed, float dt);
  Hints AnswerQuestion(const Pad& pressed);
  void DrawQuestionOption(const QuestionOption& option, ImVec2 position, float width, bool selected,
                          float alpha);

  Hints DrawHome(const InstallStatus& install, const Pad& pressed);
  Hints DrawInstallProgress(const InstallStatus& install, const Pad& pressed);
  Hints DrawItems(const Tab& tab, const InstallStatus& install, const Pad& pressed);
  Hints DrawSettings(Tab& tab, const Pad& pressed, float dt);
  Hints DrawCredits(const Tab& tab, const Pad& pressed, float dt);

  void DrawSettingValue(const Setting& setting, float y, bool selected);
  void DrawRowLabel(const std::string& label, float y, bool selected);
  void DrawProgressBar(ImVec2 position, float width, const InstallStatus& install);
  void DrawMarker(float x, float y, float height);
  void DrawHelp(const std::string& title, const std::string& text);

  Canvas canvas_;
  EmberField embers_;
  std::vector<Tab> tabs_;
  Hooks hooks_;

  size_t tab_ = 0;
  size_t previous_tab_ = 0;
  float seconds_on_tab_ = 0;
  int selected_ = 0;
  std::optional<float> marker_y_;
  std::optional<ImVec2> underline_;
  float scroll_ = 0;
  float credits_pause_ = 0;

  float time_ = 0;
  float next_play_check_ = 0;
  std::string play_problem_;
  float shown_fraction_ = 0;
  bool confirming_ = false;
  std::optional<Question> question_;
  float question_seconds_ = 0;
  int question_row_ = 0;
  PressTracker presses_;
  bool leaving_for_game_ = false;
  bool closed_ = false;
  float fade_ = 0;
};

}  // namespace recomp::shell
