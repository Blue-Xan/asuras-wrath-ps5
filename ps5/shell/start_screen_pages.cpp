// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "layout.h"
#include "start_screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace recomp::shell {
namespace {

using namespace layout;

constexpr float kHeadingSize = 15;
constexpr float kMarkerSpeed = 24;
constexpr float kScrollSpeed = 16;

}  // namespace

StartScreen::Hints StartScreen::DrawHome(const InstallStatus& install, const Pad& pressed) {
  using State = InstallStatus::State;
  constexpr float kLogoWidth = 470, kActionY = 392, kActionHeight = 62, kNoteWrap = 400;
  const float logo_aspect = canvas_.PictureAspect("logo");
  if (logo_aspect > 0) {
    canvas_.Image("logo", ImVec2(kLeft - 14, 118), ImVec2(kLogoWidth, kLogoWidth / logo_aspect));
  }
  if (install.state == State::kRunning)
    return DrawInstallProgress(install, pressed);
  confirming_ = false;

  const Theme& theme = canvas_.theme();

  const bool installed = install.state == State::kInstalled;
  const bool available = installed ? play_problem_.empty() : install.state != State::kNothingFound;
  const std::string action = installed ? "play" : "install";
  DrawMarker(kLeft - 10, kActionY - 4, 72);
  canvas_.Image(action, ImVec2(kLeft + 26, kActionY),
                ImVec2(kActionHeight * canvas_.PictureAspect(action), kActionHeight),
                available ? 1 : 0.45f);
  std::string note = install.problem.empty() ? install.message : install.problem;
  if (installed)
    note = available ? hooks_.play_note() : play_problem_;
  canvas_.Text(canvas_.text_font(), 17, ImVec2(kLeft + 30, kActionY + 78),
               installed && available ? theme.quiet : theme.ink, note, kNoteWrap);

  if (pressed.accept && installed && available) {
    leaving_for_game_ = true;
    hooks_.leaving();
  }
  if (pressed.accept && available && !installed)
    hooks_.start_install();
  if (pressed.back)
    hooks_.quit();

  Hints hints;
  if (installed && available) {
    hints.push_back({Button::kCross, "Play"});
  } else if (available) {
    hints.push_back({Button::kCross, install.state == State::kFailed ? "Try again" : "Install"});
  }
  hints.push_back({Button::kCircle, "Close"});
  return hints;
}

StartScreen::Hints StartScreen::DrawInstallProgress(const InstallStatus& install,
                                                    const Pad& pressed) {
  constexpr float kBarY = 400, kBarWidth = 470, kQuestionY = 504, kQuestionWrap = 440;
  constexpr const char* kStopInstalling =
      "Stop installing? The files copied so far are removed. Your own copy stays.";
  confirming_ = install.can_stop && confirming_ != pressed.back;
  if (confirming_ && pressed.accept) {
    confirming_ = false;
    hooks_.cancel_install();
  }
  DrawProgressBar(ImVec2(kLeft, kBarY), kBarWidth, install);
  if (!install.can_stop)
    return {};
  if (!confirming_)
    return {{Button::kCircle, "Stop"}};
  canvas_.Text(canvas_.text_font(), 17, ImVec2(kLeft, kQuestionY), canvas_.theme().ink,
               install.stop_question.empty() ? kStopInstalling : install.stop_question,
               kQuestionWrap);
  return {{Button::kCross, "Stop"}, {Button::kCircle, "Keep going"}};
}

StartScreen::Hints StartScreen::DrawItems(const Tab& tab, const InstallStatus& install,
                                          const Pad& pressed) {
  constexpr float kRowHeight = 40, kHeadingHeight = 30, kSectionGap = 16;
  constexpr float kProgressY = 552, kProgressWidth = 640;
  const std::vector<Item> items = tab.items();
  if (items.empty())
    return {};
  MoveSelection(int(items.size()), pressed);

  const Theme& theme = canvas_.theme();
  float y = kPageTop;
  for (size_t i = 0; i < items.size(); ++i) {
    const Item& item = items[i];
    if (!item.heading.empty()) {
      if (i > 0)
        y += kSectionGap;
      canvas_.Text(canvas_.bold_font(), kHeadingSize, ImVec2(kLeft, y), theme.accent, item.heading);
      y += kHeadingHeight;
    }
    DrawRowLabel(item.label, y, int(i) == selected_);
    canvas_.Text(canvas_.text_font(), 17, ImVec2(kValueColumn + 80, y + 2),
                 item.highlighted ? theme.accent : theme.quiet, item.state);
    y += kRowHeight;
  }
  if (install.state == InstallStatus::State::kRunning) {
    DrawProgressBar(ImVec2(kLeft, kProgressY), kProgressWidth, install);
  } else if (!install.problem.empty()) {
    canvas_.Text(canvas_.text_font(), 17, ImVec2(kLeft, kProgressY), theme.ink, install.problem,
                 kProgressWidth);
  }

  const Item& item = items[size_t(selected_)];
  if (!item.action) {
    confirming_ = false;
    DrawHelp(item.label, item.help);
    return {};
  }
  if (pressed.accept) {
    const bool confirmed = item.confirmation.empty() || confirming_;
    confirming_ = !confirmed;
    if (confirmed)
      item.action();
  }
  DrawHelp(item.label, confirming_ ? item.confirmation : item.help);
  return {{Button::kCross, item.action_label}};
}

StartScreen::Hints StartScreen::DrawSettings(Tab& tab, const Pad& pressed, float dt) {
  constexpr float kRowHeight = 37, kFirstHeading = 30, kNextHeading = 46, kViewHeight = 496;
  if (tab.settings.empty())
    return {};
  MoveSelection(int(tab.settings.size()), pressed);
  ChangeSetting(tab.settings[size_t(selected_)], pressed);

  std::vector<float> row_y;
  float height = 0;
  for (const Setting& setting : tab.settings) {
    if (!setting.heading.empty())
      height += row_y.empty() ? kFirstHeading : kNextHeading;
    row_y.push_back(height);
    height += kRowHeight;
  }
  const float furthest = std::max(0.0f, height - kViewHeight);
  const float wanted = row_y[size_t(selected_)] - kViewHeight * 0.55f;
  scroll_ = Approach(scroll_, std::clamp(wanted, 0.0f, furthest), kScrollSpeed, dt);

  canvas_.list()->PushClipRect(ImVec2(0, kHeaderLine + 8),
                               ImVec2(kHelpColumn - 30, kFooterLine - 14), true);
  for (size_t i = 0; i < tab.settings.size(); ++i) {
    const Setting& setting = tab.settings[i];
    const float y = kPageTop + row_y[i] - scroll_;
    if (!setting.heading.empty()) {
      canvas_.Text(canvas_.bold_font(), kHeadingSize, ImVec2(kLeft, y - 29), canvas_.theme().accent,
                   setting.heading);
    }
    const bool selected = int(i) == selected_;
    DrawRowLabel(setting.label, y, selected);
    DrawSettingValue(setting, y, selected);
  }
  canvas_.list()->PopClipRect();

  const Setting& setting = tab.settings[size_t(selected_)];
  const std::string& choice_help = setting.choices[size_t(setting.chosen)].help;
  DrawHelp(setting.label, choice_help.empty() ? setting.help : choice_help);
  return {{Button::kCross, "Change"}, {Button::kSquare, "Recommended"}};
}

void ChangeSetting(Setting& setting, const Pad& pressed) {
  const int count = int(setting.choices.size());
  int chosen = std::clamp(setting.chosen + int(pressed.right) - int(pressed.left), 0, count - 1);
  if (pressed.accept)
    chosen = (setting.chosen + 1) % count;
  if (pressed.reset)
    chosen = setting.recommended;
  if (chosen == setting.chosen)
    return;
  setting.chosen = chosen;
  setting.on_change(chosen);
}

void StartScreen::DrawSettingValue(const Setting& setting, float y, bool selected) {
  constexpr float kTextSize = 18, kArrowWidth = 9, kArrowHalfHeight = 6;
  const Theme& theme = canvas_.theme();
  const std::string& value = setting.choices[size_t(setting.chosen)].label;
  canvas_.Text(selected ? canvas_.bold_font() : canvas_.text_font(), kTextSize,
               ImVec2(kValueColumn + 22, y + 1), selected ? theme.accent : theme.quiet, value);
  if (!selected)
    return;

  const auto arrow = [&](float tip, float base, bool enabled) {
    const float middle = y + 12;
    const ImVec2 upper(base, middle - kArrowHalfHeight), lower(base, middle + kArrowHalfHeight);
    canvas_.list()->AddTriangleFilled(ImVec2(tip, middle), upper, lower,
                                      WithAlpha(theme.heat, enabled ? 1 : 0.25f));
  };
  const float end = kValueColumn + 34 + Canvas::Measure(canvas_.bold_font(), kTextSize, value).x;
  arrow(kValueColumn, kValueColumn + kArrowWidth, setting.chosen > 0);
  arrow(end + kArrowWidth, end, setting.chosen + 1 < int(setting.choices.size()));
}

StartScreen::Hints StartScreen::DrawCredits(const Tab& tab, const Pad& pressed, float dt) {
  constexpr float kContributionColumn = 400, kWrap = 600, kTextSize = 17;
  constexpr float kTop = kHeaderLine + 8, kBottom = kFooterLine - 10;
  constexpr float kRollSpeed = 24, kStickSpeed = 420, kPauseSeconds = 3;

  std::vector<float> row_y;
  float height = 0;
  for (const Credit& credit : tab.credits) {
    if (credit.is_heading() && !row_y.empty())
      height += 34;
    row_y.push_back(height);
    const float text_height =
        Canvas::Measure(canvas_.text_font(), kTextSize, credit.contribution, kWrap).y;
    height += credit.is_heading() ? 40 : std::max(33.0f, text_height + 13);
  }

  if (presses_.held().up || presses_.held().down) {
    scroll_ += (presses_.held().down ? kStickSpeed : -kStickSpeed) * dt;
    credits_pause_ = 0;
  } else {
    credits_pause_ += dt;
    if (credits_pause_ > kPauseSeconds)
      scroll_ += kRollSpeed * dt;
  }
  scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, height - (kBottom - kPageTop) + 30));

  const Theme& theme = canvas_.theme();
  canvas_.list()->PushClipRect(ImVec2(0, kTop), ImVec2(kScreenWidth, kBottom), true);
  for (size_t i = 0; i < tab.credits.size(); ++i) {
    const Credit& credit = tab.credits[i];
    const float y = kPageTop + row_y[i] - scroll_;
    if (y < kTop - 80 || y > kBottom)
      continue;
    const float alpha = SmoothStep((y - kTop + 6) / 34) * SmoothStep((kBottom - 8 - y) / 44);
    if (credit.is_heading()) {
      canvas_.Text(canvas_.bold_font(), 24, ImVec2(kLeft, y), WithAlpha(theme.accent, alpha),
                   credit.name);
    } else {
      canvas_.Text(canvas_.bold_font(), 19, ImVec2(kLeft, y), WithAlpha(theme.ink, alpha),
                   credit.name);
      canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(kContributionColumn, y + 2),
                   WithAlpha(theme.quiet, alpha), credit.contribution, kWrap);
    }
  }
  canvas_.list()->PopClipRect();
  return {};
}

void StartScreen::DrawRowLabel(const std::string& label, float y, bool selected) {
  const ImU32 ink = canvas_.theme().ink;
  if (selected) {
    DrawMarker(kLeft - 20, y - 2, 32);
    canvas_.Text(canvas_.bold_font(), 20, ImVec2(kLeft + 4, y), ink, label);
  } else {
    canvas_.Text(canvas_.text_font(), 18, ImVec2(kLeft, y + 1), WithAlpha(ink, 0.80f), label);
  }
}

void StartScreen::DrawMarker(float x, float y, float height) {
  marker_y_ = Approach(marker_y_.value_or(y), y, kMarkerSpeed, ImGui::GetIO().DeltaTime);
  canvas_.Image("slash", ImVec2(x - height * 0.06f, *marker_y_ - height * 0.06f),
                ImVec2(height * 0.32f, height * 1.12f));
}

void StartScreen::DrawProgressBar(ImVec2 position, float width, const InstallStatus& install) {
  constexpr float kTextSize = 17, kBarHeight = 34, kBarY = 25, kDetailY = 65;
  const Theme& theme = canvas_.theme();
  char percent[8];
  std::snprintf(percent, sizeof percent, "%d%%", int(Clamp01(float(install.fraction)) * 100));
  const float percent_width = Canvas::Measure(canvas_.bold_font(), kTextSize, percent).x;
  canvas_.Text(canvas_.bold_font(), kTextSize, position, theme.ink, install.title);
  canvas_.Text(canvas_.bold_font(), kTextSize,
               ImVec2(position.x + width - percent_width, position.y), theme.accent, percent);
  const ImVec2 bar(position.x - 6, position.y + kBarY), size(width + 12, kBarHeight);
  canvas_.Image("gauge", bar, size, 0.92f);
  canvas_.RevealedImage("gauge_fill", bar, size, shown_fraction_, time_);
  canvas_.Text(canvas_.text_font(), 15, ImVec2(position.x, position.y + kDetailY), theme.quiet,
               install.progress);
}

void StartScreen::DrawHelp(const std::string& title, const std::string& text) {
  if (text.empty())
    return;
  constexpr float kTitleSize = 18, kTextSize = 16, kWidth = kRight - kHelpColumn;
  const Theme& theme = canvas_.theme();
  canvas_.list()->AddRectFilled(ImVec2(kHelpColumn - 22, kPageTop + 4),
                                ImVec2(kHelpColumn - 21, 560), WithAlpha(theme.ink, 0.28f));
  canvas_.Text(canvas_.bold_font(), kTitleSize, ImVec2(kHelpColumn, kPageTop + 2), theme.accent,
               title, kWidth);
  const float title_height = Canvas::Measure(canvas_.bold_font(), kTitleSize, title, kWidth).y;
  canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(kHelpColumn, kPageTop + 12 + title_height),
               theme.ink, text, kWidth);
}

}  // namespace recomp::shell
