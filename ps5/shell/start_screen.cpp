// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "layout.h"
#include "start_screen.h"

#include <algorithm>
#include <cmath>

namespace recomp::shell {
namespace {

using namespace layout;

constexpr float kQuestionWidth = 866;
constexpr float kTabFadeSeconds = 0.21f;
constexpr float kGameFadeSeconds = 0.24f;
constexpr float kLongestFrameSeconds = 0.1f;
constexpr float kPlayCheckSeconds = 0.5f;
constexpr const char* kBackdrop = "backdrop";

}  // namespace

StartScreen::StartScreen(rex::ui::ImGuiDrawer* drawer, Canvas canvas, std::vector<Tab> tabs,
                         Hooks hooks)
    : ImGuiDialog(drawer),
      canvas_(std::move(canvas)),
      embers_(canvas_.theme().embers, canvas_.theme().accent),
      tabs_(std::move(tabs)),
      hooks_(std::move(hooks)),
      presses_(hooks_.read_pad()) {}

Pad StartScreen::ReadPresses(float dt) {
  const Pad pressed = presses_.Update(hooks_.read_pad(), dt);
  return leaving_for_game_ ? Pad{} : pressed;
}

void StartScreen::GoToTab(size_t index) {
  if (index == tab_)
    return;
  painting_ = 0;
  tab_ = index;
  seconds_on_tab_ = 0;
  page_ = false;
  settings_ = {};
  selected_ = 0;
  scroll_ = 0;
  credits_stopped_ = false;
  marker_y_.reset();
}

void StartScreen::MoveSelection(int count, const Pad& pressed) {
  if (count <= 0)
    return;
  const int step = int(pressed.down) - int(pressed.up);
  selected_ = (std::min(selected_, count - 1) + step + count) % count;
}

Pad StartScreen::Navigate(Pad pressed, bool installing) {
  const int jump = int(pressed.next_tab) - int(pressed.previous_tab);
  const int step = int(pressed.down) - int(pressed.up);
  const int count = int(tabs_.size());
  if (jump || (!page_ && step)) {
    GoToTab((int(tab_) + (jump ? jump : step) + count) % count);
    return {};
  }
  if (!page_) {
    if (installing && tab_ == 0)
      return pressed;
    if (pressed.back) {
      if (tab_ != 0)
        GoToTab(0);
      else
        hooks_.quit();
    } else if (pressed.accept || pressed.right) {
      page_ = true;
      settings_.editing = false;
    }
    return {};
  }
  if (pressed.back || pressed.left) {
    page_ = false;
    return {};
  }
  return pressed;
}

void StartScreen::DrawBackground(float dt, const InstallStatus& install) {
  const Theme& theme = canvas_.theme();
  ImDrawList* list = canvas_.list();
  seconds_on_tab_ += dt;
  const size_t picture = painting_ ? painting_ : tab_;
  if (shown_art_ != picture) {
    last_art_ = shown_art_;
    shown_art_ = picture;
    art_seconds_ = 0;
  }
  art_seconds_ += dt;
  const float arrived = SmoothStep(art_seconds_ / kTabFadeSeconds);
  const float target = page_ ? 1.0f : 0.0f;
  page_focus_ += std::clamp(target - page_focus_, -dt / 0.15f, dt / 0.15f);
  const float width = question_ ? kQuestionWidth : kPaneWidth;
  const auto layers = [&](bool glass) {
    const auto draw = [&](const std::string& name, float alpha) {
      if (glass)
        canvas_.GlassImage(name, width, alpha);
      else
        canvas_.FullScreenImage(name, alpha);
    };
    draw(kBackdrop, 1);
    const auto& current = tabs_[shown_art_].background;
    if (arrived < 1 && last_art_ != shown_art_)
      draw(tabs_[last_art_].background, canvas_.HasPicture(current) ? 1 : 1 - arrived);
    draw(current, last_art_ == shown_art_ ? 1 : arrived);
  };
  list->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, IM_COL32_BLACK);
  layers(false);
  if (comparison_ && !question_ && tab_ == 0)
    canvas_.DrawComparison(tabs_[shown_art_].background);
  const float light = embers_.Draw(list, dt, width, theme.cut);
  if (question_) {
    layers(true);
    canvas_.Pane(width, 0.22f, light);
    return;
  }
  if (tabs_[tab_].kind == Tab::Kind::kHome) {
    // Keep the painting clear above the action.
    const ImU32 shade = WithAlpha(theme.shade, 0.82f);
    const ImU32 clear = WithAlpha(theme.shade, 0);
    const bool reading = install.state == InstallStatus::State::kRunning ||
                         !install.problem.empty() || !play_problem_.empty();
    const float top = reading ? 420 : 456;
    const float fade = reading ? 220 : 144;
    const float reach = reading ? kScreenWidth : 850;
    list->AddRectFilledMultiColor(ImVec2(0, top - fade), ImVec2(reach, top),
                                  clear, clear, shade, shade);
    list->AddRectFilled(ImVec2(0, top), ImVec2(reach, kScreenHeight), shade);
    if (!reading) {
      list->AddRectFilledMultiColor(ImVec2(reach, top - fade), ImVec2(kScreenWidth, top),
                                    clear, clear, clear, shade);
      list->AddRectFilledMultiColor(ImVec2(reach, top), ImVec2(kScreenWidth, kScreenHeight),
                                    shade, clear, clear, shade);
    }
  } else if (tabs_[tab_].kind == Tab::Kind::kSettings) {
    list->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize, WithAlpha(theme.shade, 0.85f));
  } else {
    // Shade the columns and leave light in the painting beyond them.
    const ImU32 dim = WithAlpha(theme.shade, 0.76f);
    const ImU32 open = WithAlpha(theme.shade, 0.22f);
    const ImU32 right = WithAlpha(theme.shade, 0.73f);
    list->AddRectFilledMultiColor(ImVec2(kPaneWidth - 55, 0), ImVec2(kLeft, kScreenHeight),
                                  open, dim, dim, open);
    list->AddRectFilledMultiColor(ImVec2(kLeft, 0), ImVec2(kRight, kScreenHeight),
                                  dim, right, right, dim);
    list->AddRectFilledMultiColor(ImVec2(kRight, 0), ImVec2(kScreenWidth, kScreenHeight),
                                  right, open, open, right);
  }
  layers(true);
  canvas_.Pane(kPaneWidth, 0.38f * SmoothStep(page_focus_), light);
}

void StartScreen::DrawPane() {
  const Theme& theme = canvas_.theme();
  const float focus = SmoothStep(page_focus_);
  const float logo = canvas_.PictureAspect("logo");
  if (logo > 0)
    canvas_.Image("logo", ImVec2(51, 49), ImVec2(254, 254 / logo), 1 - 0.32f * focus);
  for (size_t i = 0; i < tabs_.size(); ++i) {
    const bool chosen = i == tab_;
    const float y = 192 + float(i) * 74;
    if (chosen) {
      const float sweep = SmoothStep(seconds_on_tab_ / 0.19f);
      canvas_.RevealedImage("stroke", ImVec2(-12, y - 10), ImVec2(310, 63), sweep,
                            0.80f - 0.60f * focus);
    }
    const std::string& word = tabs_[i].title_picture;
    const float alpha = chosen ? 1 - 0.22f * focus : 0.86f - 0.23f * focus;
    canvas_.Image(word, ImVec2(65, y), ImVec2(43 * canvas_.PictureAspect(word), 43), alpha);
  }
  canvas_.ButtonIcon(Button::kL1, 61, 583);
  canvas_.ButtonIcon(Button::kR1, 103, 583);
  canvas_.Text(canvas_.text_font(), 21, ImVec2(150, 570), theme.quiet, "Sections");
  canvas_.TintedImage("maker", ImVec2(61, 631), ImVec2(23, 23), theme.ink);
  canvas_.Text(canvas_.bold_font(), 21, ImVec2(94, 630), theme.ink, theme.brand);
  const float x = 104 + Canvas::Measure(canvas_.bold_font(), 21, theme.brand).x;
  canvas_.Text(canvas_.text_font(), 21, ImVec2(x, 630), theme.quiet, hooks_.version);
  canvas_.Text(canvas_.text_font(), 20, ImVec2(61, 660), theme.quiet, hooks_.clock());
}

void StartScreen::DrawFooter(const Hints& hints, float x) {
  for (const auto& hint : hints) {
    x += canvas_.ButtonIcon(hint.button, x, kFooterLine + 11) + 9;
    canvas_.Text(canvas_.text_font(), 21, ImVec2(x, kFooterLine), canvas_.theme().ink, hint.label);
    x += Canvas::Measure(canvas_.text_font(), 21, hint.label).x + 30;
  }
}

void StartScreen::Ask(Question question, float delay) {
  question_ = std::move(question);
  question_delay_ = delay;
  question_seconds_ = 0;
  question_row_ = 0;
  question_scroll_ = 0;
}

StartScreen::Hints StartScreen::DrawQuestion(const Pad& pressed, float dt) {
  constexpr float width = 700, size = 22, step = 51;
  question_seconds_ += dt;
  const auto& theme = canvas_.theme();
  const float shown = SmoothStep(question_seconds_ / 0.18f);
  const float x = 68 - 10 * (1 - shown);
  const auto& q = *question_;
  const float title_size = q.prominent ? 50 : 34;
  const float title = Canvas::Measure(canvas_.bold_font(), title_size, q.title, width).y;
  const float body = Canvas::Measure(canvas_.text_font(), size, q.text, width).y;
  const float options = step * float(q.options.size());
  const float top = std::max(54.0f, (620 - title - body - options) / 2);
  const float start = top + title + 24;
  const float bottom = 622 - options;
  if (q.options.empty())
    question_scroll_ = std::clamp(question_scroll_ + 3 * size * (int(pressed.down) - int(pressed.up)),
                                  0.0f, std::max(0.0f, start + body - bottom));
  canvas_.Text(canvas_.bold_font(), title_size, ImVec2(x, top), WithAlpha(theme.ink, shown),
               q.title, width);
  canvas_.list()->PushClipRect(ImVec2(0, start), ImVec2(kQuestionWidth, bottom), true);
  canvas_.Text(canvas_.text_font(), size, ImVec2(x, start - question_scroll_),
               WithAlpha(theme.quiet, shown), q.text, width);
  canvas_.list()->PopClipRect();
  float y = q.prominent ? bottom : std::min(bottom, start + body + 28);
  for (size_t i = 0; i < q.options.size(); ++i) {
    DrawQuestionOption(q.options[i], ImVec2(x, y), width, int(i) == question_row_, shown);
    y += step;
  }
  return AnswerQuestion(pressed);
}

void StartScreen::DrawQuestionOption(const QuestionOption& option, ImVec2 position, float width,
                                     bool selected, float alpha) {
  constexpr float kBox = 24, kTextSize = 26, kLabelLeft = 42, kInset = 5;
  const Theme& theme = canvas_.theme();
  if (question_->prominent) {
    selected = false;
    constexpr float size = 20;
    canvas_.Text(canvas_.text_font(), size, ImVec2(position.x + 38, position.y + 1),
                 WithAlpha(option.ticked ? theme.accent : theme.quiet, alpha),
                 option.label + "    " + option.detail, width - 38);
  }
  const ImU32 ink = WithAlpha(selected ? theme.ink : theme.quiet, alpha);
  ImDrawList* list = canvas_.list();
  if (selected)
    canvas_.Image("slash", ImVec2(position.x - 23, position.y - 3), ImVec2(11, 36), alpha);
  const ImVec2 box(position.x, position.y + 3);
  list->AddRect(box, ImVec2(box.x + kBox, box.y + kBox), ink, 0, 0, 1.5f);
  if (option.ticked) {
    list->AddRectFilled(ImVec2(box.x + kInset, box.y + kInset),
                        ImVec2(box.x + kBox - kInset, box.y + kBox - kInset),
                        WithAlpha(theme.accent, alpha));
  }
  if (question_->prominent)
    return;
  canvas_.Text(selected ? canvas_.bold_font() : canvas_.text_font(), kTextSize,
               ImVec2(position.x + kLabelLeft, position.y), ink, option.label);
  const float detail = Canvas::Measure(canvas_.text_font(), kTextSize, option.detail).x;
  canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(position.x + width - detail, position.y), ink,
               option.detail);
}

StartScreen::Hints StartScreen::AnswerQuestion(const Pad& pressed) {
  std::vector<QuestionOption>& options = question_->options;
  const bool listed = !options.empty();
  Hints hints;
  const bool primary = question_->prominent || !listed;
  if (listed && !primary)
    hints.push_back({Button::kCross, options[size_t(question_row_)].ticked ? "Untick" : "Tick"});
  hints.push_back({primary ? Button::kCross : Button::kSquare, question_->accept_label});
  if (!question_->decline_label.empty())
    hints.push_back({Button::kCircle, question_->decline_label});
  if (listed && primary)
    hints.push_back({Button::kSquare, options[size_t(question_row_)].ticked ? "Untick" : "Tick"});
  if (question_seconds_ < question_delay_)
    return hints;

  if (listed) {
    const int count = int(options.size());
    question_row_ = (question_row_ + int(pressed.down) - int(pressed.up) + count) % count;
    if (primary ? pressed.reset : pressed.accept)
      options[size_t(question_row_)].ticked = !options[size_t(question_row_)].ticked;
  }
  const bool accepted = primary ? pressed.accept : pressed.reset;
  if (accepted || pressed.back) {
    stopping_ = false;
    const Question answered = *std::exchange(question_, std::nullopt);
    std::vector<bool> ticked;
    for (const QuestionOption& option : answered.options)
      ticked.push_back(option.ticked);
    if (accepted && !pressed.back && answered.on_accept)
      answered.on_accept(ticked);
    if (pressed.back && answered.on_decline)
      answered.on_decline();
  }
  return hints;
}

void StartScreen::DrawFadeToGame(float dt) {
  if (!leaving_for_game_)
    return;
  fade_ += dt / kGameFadeSeconds;
  canvas_.list()->AddRectFilled(ImVec2(0, 0), ImGui::GetIO().DisplaySize,
                                IM_COL32(0, 0, 0, int(SmoothStep(fade_) * 255)));
}

void StartScreen::OnDraw(ImGuiIO& io) {
  if (closed_)
    return;
  if (fade_ >= 1) {
    closed_ = true;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), io.DisplaySize, IM_COL32_BLACK);
    Close();
    return;
  }
  const float dt = std::min(io.DeltaTime, kLongestFrameSeconds);
  time_ += dt;
  if (auto picture = hooks_.next_picture())
    canvas_.AddPicture(picture->name, picture->pixels);
  const InstallStatus install = hooks_.install_status();
  const bool installing = install.state == InstallStatus::State::kRunning;
  shown_fraction_ = installing ? Approach(shown_fraction_, float(install.fraction), 22, dt) : 0;
  if (install.compare && installing && !comparison_)
    GoToTab(0);
  comparison_ = install.compare && installing;
  if (time_ >= next_play_check_) {
    next_play_check_ = time_ + kPlayCheckSeconds;
    play_problem_ = hooks_.play_problem();
  }
  const Pad pad = ReadPresses(dt);
  if (stopping_ && (!installing || !install.can_stop)) {
    question_.reset();
    stopping_ = false;
  }
  if (install.problem.empty())
    reported_problem_.clear();
  if (!question_ && !leaving_for_game_) {
    if (!install.problem.empty() && install.problem != reported_problem_) {
      reported_problem_ = install.problem;
      Ask({.title = "Could not finish", .text = install.problem, .accept_label = "OK"});
    } else if (auto question = hooks_.next_question()) {
      Ask(std::move(*question));
    }
  }
  if (installing && tab_ == 0)
    page_ = false;
  const Pad pressed = question_ ? Pad{} : Navigate(pad, installing);
  if (!comparison_ || tab_ != 0) {
    painting_ = 0;
    painting_seconds_ = 0;
  } else if (!question_) {
    painting_seconds_ += dt;
  }
  if (comparison_ && tab_ == 0 && !question_ && (painting_seconds_ > 15 || pressed.reset)) {
    painting_seconds_ = 0;
    for (size_t i = 1; i < tabs_.size(); ++i) {
      const size_t next = (painting_ + i) % tabs_.size();
      if (canvas_.HasPicture(tabs_[next].background)) {
        painting_ = next;
        break;
      }
    }
  }

  canvas_.BeginFrame(ImGui::GetBackgroundDrawList(), dt);
  DrawBackground(dt, install);
  if (question_) {
    DrawFooter(DrawQuestion(pad, dt), 68);
    return;
  }
  DrawPane();

  Tab& tab = tabs_[tab_];
  Hints hints;
  auto* list = canvas_.list();
  const int page_start = list->VtxBuffer.Size;
  switch (tab.kind) {
    case Tab::Kind::kHome:
      hints = DrawHome(install, pressed);
      break;
    case Tab::Kind::kItems:
      hints = DrawItems(tab, install, pressed);
      break;
    case Tab::Kind::kSettings:
      hints = DrawSettings(tab, pressed);
      break;
    case Tab::Kind::kCredits:
      hints = DrawCredits(tab, pressed, dt);
      break;
  }
  if (tab.kind != Tab::Kind::kHome) {
    const float step = 1 - SmoothStep(page_focus_);
    const float dim = tab.kind == Tab::Kind::kSettings ? 0.26f : 0.14f;
    for (int i = page_start; i < list->VtxBuffer.Size; ++i) {
      auto& vertex = list->VtxBuffer[i];
      vertex.pos.x += 9 * step;
      vertex.col = WithAlpha(vertex.col, 1 - dim * step);
    }
  }
  if (!page_) {
    if (tab.kind == Tab::Kind::kHome && !installing)
      hints = {{Button::kCross, "Open"}, {Button::kCircle, "Close"}};
    else if (tab.kind != Tab::Kind::kHome)
      hints = {{Button::kCross, "Open"}, {Button::kCircle, "Home"}};
  } else {
    hints.push_back({Button::kCircle, "Back"});
  }
  if (comparison_ && tab_ != 0 && !question_) {
    const int percent = int(Clamp01(float(install.fraction)) * 100);
    canvas_.Text(canvas_.bold_font(), 19, ImVec2(61, 537), canvas_.theme().accent,
                 canvas_.theme().result + "  " + std::to_string(percent) + "%");
  }
  DrawFooter(hints, kLeft);
  DrawFadeToGame(dt);
}

void StartScreen::OnClose() {
  if (leaving_for_game_)
    hooks_.play();
}

}  // namespace recomp::shell
