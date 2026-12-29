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

constexpr float kMarkerSpeed = 24;

}  // namespace

StartScreen::Hints StartScreen::DrawHome(const InstallStatus& install, const Pad& pressed) {
  using State = InstallStatus::State;
  if (install.state == State::kRunning)
    return DrawInstallProgress(install, pressed);
  const Theme& theme = canvas_.theme();
  const bool installed = install.state == State::kInstalled;
  const bool available = installed ? play_problem_.empty() : install.state != State::kNothingFound;
  const std::string action = installed ? "play" : "install";
  std::string note = install.problem.empty() ? install.message : install.problem;
  if (installed)
    note = available ? hooks_.play_note() : play_problem_;
  if (installed && !install.problem.empty())
    note += "\n" + install.problem;
  const float height = 99;
  const float wrap = kRight - kLeft;
  const float extra = std::max(0.0f, Canvas::Measure(canvas_.text_font(), 21, note, wrap).y - 42);
  const float y = 439 - extra;
  if (page_ && available)
    canvas_.Image("slash", ImVec2(kLeft - 35, y), ImVec2(25, height));
  canvas_.Image(action, ImVec2(kLeft - 5, y), ImVec2(height * canvas_.PictureAspect(action), height),
                available ? 0.77f + 0.23f * SmoothStep(page_focus_) : 0.55f);
  canvas_.Text(canvas_.text_font(), 21, ImVec2(kLeft, y + height + 7), theme.ink, note, wrap);
  if (installed && available)
    canvas_.Text(canvas_.text_font(), 21, ImVec2(kLeft, 579), theme.quiet, hooks_.play_hint);

  if (pressed.accept && installed && available) {
    leaving_for_game_ = true;
    hooks_.leaving();
  }
  if (pressed.accept && available && !installed)
    hooks_.start_install();
  if (!available)
    return {};
  if (installed)
    return {{Button::kCross, "Play"}};
  return {{Button::kCross, install.state == State::kFailed ? "Try again" : "Install"}};
}

StartScreen::Hints StartScreen::DrawInstallProgress(const InstallStatus& install,
                                                    const Pad& pressed) {
  constexpr const char* kStopInstalling =
      "Stop installing? The files copied so far are removed. Your own copy stays.";
  if (install.can_stop && pressed.back) {
    stopping_ = true;
    Ask({.title = "Stop now?",
         .text = install.stop_question.empty() ? kStopInstalling : install.stop_question,
         .accept_label = "Stop",
         .decline_label = "Keep going",
         .on_accept = [this](const auto&) { hooks_.cancel_install(); }}, 0.15f);
  }
  DrawProgressBar(ImVec2(kLeft, 425), 715, install);
  Hints hints;
  if (install.compare && std::any_of(tabs_.begin(), tabs_.end(), [this](const Tab& tab) {
        return &tab != &tabs_[painting_] && canvas_.HasPicture(tab.background);
      }))
    hints.push_back({Button::kSquare, "Next painting"});
  if (install.can_stop)
    hints.push_back({Button::kCircle, "Stop"});
  return hints;
}

StartScreen::Hints StartScreen::DrawItems(const Tab& tab, const InstallStatus& install,
                                          const Pad& pressed) {
  const std::vector<Item> items = tab.items();
  if (items.empty())
    return {};
  MoveSelection(int(items.size()), pressed);
  const auto& theme = canvas_.theme();
  const bool grouped = !items.front().heading.empty();
  const float x = grouped ? kLeft + 134 : kLeft;
  const float step = grouped ? 59 : 82;
  float y = grouped ? 44 : kPageTop;
  for (size_t i = 0; i < items.size(); ++i) {
    const Item& item = items[i];
    const bool active = page_ && int(i) == selected_;
    if (!item.heading.empty())
      canvas_.Text(canvas_.bold_font(), 21, ImVec2(kLeft, y + 4), theme.accent, item.heading);
    if (active)
      DrawMarker(x - 22, y - 2, 36);
    canvas_.Text(active ? canvas_.bold_font() : canvas_.text_font(), 27, ImVec2(x, y),
                 active ? theme.ink : theme.quiet, item.label);
    const float right = kRight - Canvas::Measure(canvas_.text_font(), 26, item.state).x;
    canvas_.Text(canvas_.text_font(), 26, ImVec2(right, y + 1),
                 item.highlighted ? theme.accent : theme.ink, item.state);
    y += step;
  }

  if (install.state == InstallStatus::State::kRunning && grouped) {
    DrawProgressBar(ImVec2(kLeft, 514), kRight - kLeft, install);
    return {};
  }
  const Item& item = items[size_t(selected_)];
  Hints hints;
  constexpr float width = kRight - kLeft;
  const float help = grouped ? y + 3 : 382;
  const float end = item.room.empty() ? 632 : 598;
  const bool more = Canvas::Measure(canvas_.text_font(), 22, item.help, width).y > end - help;
  canvas_.list()->PushClipRect(ImVec2(kLeft - 2, help), ImVec2(kRight + 2, end), true);
  canvas_.Text(canvas_.text_font(), 22, ImVec2(kLeft, help), theme.ink, item.help, width);
  canvas_.list()->PopClipRect();
  canvas_.Text(canvas_.bold_font(), 21, ImVec2(kLeft, end + 5), theme.accent, item.room, width);
  if (more && !item.secondary.run) {
    hints.push_back({Button::kSquare, "Details"});
    if (pressed.reset) {
      Ask({.title = item.label, .text = item.help, .accept_label = "OK"}, 0.15f);
      return hints;
    }
  }
  if (item.action)
    hints.push_back({Button::kCross, item.action_label});
  if (item.secondary.run)
    hints.push_back({Button::kSquare, item.secondary.label});
  const bool second = pressed.reset && item.secondary.run;
  const auto& action = second ? item.secondary.run : item.action;
  if (action && (second || pressed.accept)) {
    const auto& label = second ? item.secondary.label : item.action_label;
    const auto& confirm = second ? item.secondary.confirmation : item.confirmation;
    if (confirm.empty()) {
      action();
    } else {
      Ask({.title = label + "?", .text = confirm,
           .accept_label = label, .decline_label = "Cancel",
           .on_accept = [action](const auto&) { action(); }}, 0.15f);
    }
  }
  return hints;
}

namespace {

struct Group {
  size_t first;
  size_t count;
};

std::vector<Group> Groups(const std::vector<Setting>& settings) {
  std::vector<Group> groups;
  for (size_t i = 0; i < settings.size(); ++i) {
    if (i == 0 || !settings[i].heading.empty())
      groups.push_back({i, 0});
    ++groups.back().count;
  }
  return groups;
}

void DrawChoices(Canvas& canvas, const Setting& setting, float x, float y, float width, bool quick) {
  const auto& theme = canvas.theme();
  const auto& current = setting.choices[size_t(setting.chosen)];
  const float size = quick ? 19 : 24;
  float at = x;
  for (const auto& choice : setting.choices) {
    const bool chosen = &choice == &current;
    ImFont* font = chosen ? canvas.bold_font() : canvas.text_font();
    const float length = Canvas::Measure(font, size, choice.label).x;
    if (at + length > x + width) {
      y += size + 11;
      at = x;
    }
    canvas.Text(font, size, ImVec2(at, y), chosen ? theme.accent : theme.quiet, choice.label);
    if (chosen) {
      canvas.list()->AddRectFilled(ImVec2(at, y + size + 3), ImVec2(at + length, y + size + 5),
                                   theme.accent);
    }
    at += length + (quick ? 16 : 28);
  }
  canvas.Text(canvas.text_font(), quick ? 19 : 21, ImVec2(x, y + size + (quick ? 19 : 27)),
              theme.ink, current.help.empty() ? setting.help : current.help, width);
}

}  // namespace

void SettingPage::Move(std::vector<Setting>& settings, const Pad& pressed, bool quick) {
  const auto groups = Groups(settings);
  if (groups.empty())
    return;
  const int step = int(pressed.down) - int(pressed.up);
  const int jump = int(pressed.next_tab) - int(pressed.previous_tab);
  if (!editing || (quick && jump)) {
    group = size_t((int(group) + (quick ? jump : step) + int(groups.size())) % int(groups.size()));
    row = 0;
    editing = quick || pressed.right || pressed.accept;
    return;
  }
  if (!quick && pressed.up && row == 0) {
    editing = false;
    return;
  }
  const int count = int(groups[group].count);
  row = size_t((int(row) + step + count) % count);
  auto& setting = settings[groups[group].first + row];
  if (!setting.choices.empty())
    ChangeSetting(setting, pressed);
}

void SettingPage::Draw(Canvas& canvas, const std::vector<Setting>& settings, bool quick,
                       bool focused) const {
  const auto groups = Groups(settings);
  if (groups.empty())
    return;
  const auto& theme = canvas.theme();
  const auto [first, count] = groups[group];
  const float left = quick ? 54 : kLeft;
  const float right = quick ? 518 : kRight;
  const float x = quick ? left : 657;
  const float top = quick ? 110 : kPageTop;
  const auto restart = [](const Setting& setting) {
    return !setting.live || (!setting.choices.empty() && setting.choices[size_t(setting.chosen)].restart);
  };
  const auto begin = settings.begin() + first;
  const float notes = 19 * float(std::count_if(begin, begin + count, restart));
  const float step = std::min(quick ? 55.0f : 64.0f, ((quick ? 331.0f : 380.0f) - notes) / float(count));
  if (quick) {
    canvas.ButtonIcon(Button::kL1, left, 61);
    canvas.ButtonIcon(Button::kR1, left + 46, 61);
    canvas.Text(canvas.bold_font(), 32, ImVec2(left + 103, 40), theme.ink, settings[first].heading);
  } else {
    for (size_t i = 0; i < groups.size(); ++i) {
      const bool chosen = group == i;
      const float y = top + float(i) * 64;
      const auto& name = settings[groups[i].first].heading;
      canvas.Text(chosen ? canvas.bold_font() : canvas.text_font(), 28, ImVec2(left, y),
                  chosen ? theme.accent : theme.quiet, name);
      if (chosen && focused && !editing)
        canvas.Image("slash", ImVec2(left - 23, y - 2), ImVec2(12, 39));
    }
  }
  float next = top;
  for (size_t i = 0; i < count; ++i) {
    const auto& setting = settings[first + i];
    if (setting.choices.empty())
      continue;
    const auto& choice = setting.choices[size_t(setting.chosen)];
    const bool active = focused && editing && i == row;
    ImFont* font = active ? canvas.bold_font() : canvas.text_font();
    const float y = next;
    next += step + (restart(setting) ? 19 : 0);
    constexpr float size = 26;
    const float width = Canvas::Measure(font, size, choice.label).x;
    const ImU32 text = active ? theme.ink : theme.quiet;
    canvas.Text(font, size, ImVec2(x, y), text, setting.label);
    canvas.Text(font, size, ImVec2(right - width, y), active ? theme.accent : text, choice.label);
    if (restart(setting))
      canvas.Text(canvas.text_font(), 19, ImVec2(x, y + size + 1), theme.quiet, "Needs a restart");
    if (active && quick) {
      canvas.list()->AddLine(ImVec2(x - 17, y + 26), ImVec2(x - 12, y + 2), theme.accent, 3);
    } else if (active) {
      canvas.Image("slash", ImVec2(x - 21, y - 3), ImVec2(11, 36));
    }
  }
  if (focused && editing && !settings[first + row].choices.empty())
    DrawChoices(canvas, settings[first + row], left, quick ? 448 : 486, right - left, quick);
}

StartScreen::Hints StartScreen::DrawSettings(Tab& tab, const Pad& pressed) {
  if (tab.settings.empty())
    return {};
  if (page_)
    settings_.Move(tab.settings, pressed, false);
  settings_.Draw(canvas_, tab.settings, false, page_);
  if (!settings_.editing)
    return {{Button::kCross, "Choose group"}};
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

StartScreen::Hints StartScreen::DrawCredits(const Tab& tab, const Pad& pressed, float dt) {
  constexpr float column = 717, names = column - kLeft - 28, descriptions = kRight - column;
  constexpr float top = 52, bottom = kFooterLine - 26;
  constexpr float drift = 15, manual = 365;
  const auto& theme = canvas_.theme();
  std::vector<float> rows;
  float height = 0;
  for (const auto& credit : tab.credits) {
    if (credit.is_heading() && !rows.empty())
      height += 33;
    rows.push_back(height);
    if (credit.is_heading()) {
      height += Canvas::Measure(canvas_.bold_font(), 28, credit.name, kRight - kLeft).y + 24;
    } else {
      const float name = Canvas::Measure(canvas_.bold_font(), 23, credit.name, names).y;
      const float role = Canvas::Measure(canvas_.text_font(), 21, credit.contribution, descriptions).y;
      height += std::max(name, role) + 20;
    }
  }
  const Pad held = presses_.held();
  if (page_ && (held.up || held.down)) {
    credits_stopped_ = true;
    scroll_ += (int(held.down) - int(held.up)) * manual * dt;
  } else if (page_) {
    if (pressed.accept)
      credits_stopped_ = !credits_stopped_;
    if (!credits_stopped_)
      scroll_ += drift * dt;
  }
  const float limit = std::max(0.0f, height - (bottom - kPageTop));
  scroll_ = std::clamp(scroll_, 0.0f, limit);
  canvas_.list()->PushClipRect(ImVec2(kLeft - 2, top), ImVec2(kRight + 2, bottom), true);
  for (size_t i = 0; i < tab.credits.size(); ++i) {
    const auto& credit = tab.credits[i];
    const float y = kPageTop + rows[i] - scroll_;
    if (y >= bottom)
      break;
    if (i + 1 < rows.size() && kPageTop + rows[i + 1] - scroll_ < top)
      continue;
    if (credit.is_heading()) {
      canvas_.Text(canvas_.bold_font(), 28, ImVec2(kLeft, y), theme.accent, credit.name,
                   kRight - kLeft);
    } else {
      canvas_.Text(canvas_.bold_font(), 23, ImVec2(kLeft, y), theme.ink, credit.name, names);
      canvas_.Text(canvas_.text_font(), 21, ImVec2(column, y + 1), theme.quiet, credit.contribution,
                   descriptions);
    }
  }
  canvas_.list()->PopClipRect();
  return {{Button::kCross, credits_stopped_ ? "Resume" : "Pause"}};
}

void StartScreen::DrawMarker(float x, float y, float height) {
  marker_y_ = Approach(marker_y_.value_or(y), y, kMarkerSpeed, ImGui::GetIO().DeltaTime);
  canvas_.Image("slash", ImVec2(x - height * 0.06f, *marker_y_ - height * 0.06f),
                ImVec2(height * 0.32f, height * 1.12f));
}

void StartScreen::DrawProgressBar(ImVec2 position, float width, const InstallStatus& install) {
  constexpr float kTextSize = 26, kBarHeight = 45, kBarY = 40, kDetailY = 94;
  const Theme& theme = canvas_.theme();
  char percent[8];
  std::snprintf(percent, sizeof percent, "%d%%", int(Clamp01(float(install.fraction)) * 100));
  const float percent_width = Canvas::Measure(canvas_.bold_font(), kTextSize, percent).x;
  canvas_.Text(canvas_.bold_font(), kTextSize, position, theme.ink, install.title);
  canvas_.Text(canvas_.bold_font(), kTextSize,
               ImVec2(position.x + width - percent_width, position.y), theme.accent, percent);
  const ImVec2 bar(position.x - 6, position.y + kBarY), size(width + 12, kBarHeight);
  canvas_.Image("gauge", bar, size, 0.92f);
  canvas_.RevealedImage("gauge_fill", bar, size, shown_fraction_);
  canvas_.Text(canvas_.text_font(), 20, ImVec2(position.x, position.y + kDetailY), theme.quiet,
               install.progress);
}

}  // namespace recomp::shell
