// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "layout.h"
#include "start_screen.h"

#include <algorithm>
#include <cmath>

namespace recomp::shell {
namespace {

using namespace layout;

constexpr float kTabFadeSeconds = 0.45f;
constexpr float kGameFadeSeconds = 0.8f;
constexpr float kLongestFrameSeconds = 0.1f;
constexpr float kPlayCheckSeconds = 0.5f;
constexpr float kSettledSeconds = 60;
constexpr const char* kBackdrop = "backdrop";

float SlowZoom(float seconds) {
  return 1.0f + 0.045f * (1 - std::exp(-seconds / 14.0f));
}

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
  previous_tab_ = tab_;
  tab_ = index;
  seconds_on_tab_ = 0;
  selected_ = 0;
  scroll_ = 0;
  credits_pause_ = 0;
  confirming_ = false;
  marker_y_.reset();
}

void StartScreen::MoveSelection(int count, const Pad& pressed) {
  if (count <= 0)
    return;
  const int step = int(pressed.down) - int(pressed.up);
  if (step != 0)
    confirming_ = false;
  selected_ = (std::min(selected_, count - 1) + step + count) % count;
}

void StartScreen::DrawBackground(float dt) {
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  ImDrawList* list = canvas_.list();
  const ImU32 shade = canvas_.theme().shade;
  seconds_on_tab_ += dt;
  const float arrived = SmoothStep(seconds_on_tab_ / kTabFadeSeconds);

  list->AddRectFilled(ImVec2(0, 0), size, IM_COL32_BLACK);
  canvas_.FullScreenImage(kBackdrop, SlowZoom(time_), 1);
  const std::string& background = tabs_[tab_].background;
  if (arrived < 1) {
    const float leaving = canvas_.HasPicture(background) ? 1.0f : 1 - arrived;
    canvas_.FullScreenImage(tabs_[previous_tab_].background, SlowZoom(kSettledSeconds), leaving);
  }
  canvas_.FullScreenImage(background, SlowZoom(seconds_on_tab_), arrived);

  const auto reading_shade = [this](size_t tab) {
    return tabs_[tab].kind == Tab::Kind::kHome ? 0.0f : 1.0f;
  };
  const float reading = std::lerp(reading_shade(previous_tab_), reading_shade(tab_), arrived);
  const ImU32 clear = WithAlpha(shade, 0);
  const ImU32 left = WithAlpha(shade, 0.55f + 0.27f * reading);
  const ImU32 half = WithAlpha(shade, 0.40f + 0.22f * reading);
  const float middle = 300 + 230 * reading, end = 640 + 210 * reading;
  list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(middle, size.y), left, half, half, left);
  list->AddRectFilledMultiColor(ImVec2(middle, 0), ImVec2(end, size.y), half, clear, clear, half);
  if (reading > 0) {
    constexpr float kSideStart = 800, kSideFull = 900;
    const ImU32 side = WithAlpha(shade, 0.66f * reading);
    list->AddRectFilledMultiColor(ImVec2(kSideStart, 0), ImVec2(kSideFull, size.y), clear, side,
                                  side, clear);
    list->AddRectFilled(ImVec2(kSideFull, 0), size, side);
  }
  constexpr float kEdgeHeight = 130;
  const ImU32 edge = WithAlpha(shade, 0.80f);
  list->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, kEdgeHeight), edge, edge, clear,
                                clear);
  list->AddRectFilledMultiColor(ImVec2(0, size.y - kEdgeHeight), size, clear, clear, edge, edge);
}

void StartScreen::DrawHeader(const Pad& pressed, float dt) {
  constexpr float kCenterY = 62, kTitleY = 49, kTitleHeight = 25, kTitleGap = 34;
  constexpr float kUnderlineSpeed = 18, kLineFadeStart = 900;
  const int step = int(pressed.next_tab) - int(pressed.previous_tab);
  GoToTab(size_t(std::clamp(int(tab_) + step, 0, int(tabs_.size()) - 1)));

  float x = kLeft;
  x += canvas_.ButtonIcon(Button::kL1, x, kCenterY) + 26;
  for (size_t i = 0; i < tabs_.size(); ++i) {
    const std::string& title = tabs_[i].title_picture;
    const float width = kTitleHeight * canvas_.PictureAspect(title);
    canvas_.Image(title, ImVec2(x, kTitleY), ImVec2(width, kTitleHeight), i == tab_ ? 1 : 0.62f);
    if (i == tab_) {
      if (!underline_)
        underline_ = ImVec2(x, width);
      underline_->x = Approach(underline_->x, x, kUnderlineSpeed, dt);
      underline_->y = Approach(underline_->y, width, kUnderlineSpeed, dt);
    }
    x += width + kTitleGap;
  }
  canvas_.ButtonIcon(Button::kR1, x - 8, kCenterY);

  ImDrawList* list = canvas_.list();
  const ImU32 line = WithAlpha(canvas_.theme().ink, 0.34f);
  const ImU32 clear = WithAlpha(canvas_.theme().ink, 0);
  list->AddRectFilled(ImVec2(kLeft, kHeaderLine), ImVec2(kLineFadeStart, kHeaderLine + 1), line);
  list->AddRectFilledMultiColor(ImVec2(kLineFadeStart, kHeaderLine),
                                ImVec2(kRight, kHeaderLine + 1), line, clear, clear, line);
  canvas_.Image("stroke", ImVec2(underline_->x - 6, kHeaderLine - 7),
                ImVec2(underline_->y + 16, 13));

  if (tabs_[tab_].kind == Tab::Kind::kHome) {
    constexpr float kHeight = 46;
    const float width = kHeight * canvas_.PictureAspect("maker");
    canvas_.TintedImage("maker", ImVec2(kRight - width, 28), ImVec2(width, kHeight),
                        canvas_.theme().ink);
  } else {
    constexpr float kHeight = 62;
    const float width = kHeight * canvas_.PictureAspect("logo");
    canvas_.Image("logo", ImVec2(kRight - width, 24), ImVec2(width, kHeight));
  }
}

void StartScreen::DrawFooter(const Hints& hints) {
  constexpr float kTextSize = 15, kTextY = kFooterLine + 14, kIconY = kFooterLine + 24;
  constexpr float kIconWidth = 30, kHintGap = 26;
  const Theme& theme = canvas_.theme();
  canvas_.list()->AddRectFilled(ImVec2(kLeft, kFooterLine), ImVec2(kRight, kFooterLine + 1),
                                WithAlpha(theme.ink, 0.34f));
  canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(kLeft, kTextY), theme.quiet, hooks_.clock());
  float x = kRight;
  for (auto hint = hints.rbegin(); hint != hints.rend(); ++hint) {
    x -= Canvas::Measure(canvas_.text_font(), kTextSize, hint->label).x;
    canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(x, kTextY), theme.ink, hint->label);
    x -= kIconWidth;
    canvas_.ButtonIcon(hint->button, x, kIconY);
    x -= kHintGap;
  }
}

StartScreen::Hints StartScreen::DrawQuestion(const Pad& pressed, float dt) {
  constexpr float kFadeSeconds = 0.2f;
  constexpr float kWidth = 640, kPadding = 40, kTitleSize = 27, kTextSize = 18, kGap = 18;
  constexpr float kRowHeight = 34;
  question_seconds_ += dt;
  const Theme& theme = canvas_.theme();
  const float shown = SmoothStep(question_seconds_ / kFadeSeconds);
  const float inner_width = kWidth - 2 * kPadding;
  const ImVec2 title =
      Canvas::Measure(canvas_.bold_font(), kTitleSize, question_->title, inner_width);
  const ImVec2 text = Canvas::Measure(canvas_.text_font(), kTextSize, question_->text, inner_width);
  const float rows = float(question_->options.size()) * kRowHeight;
  const float height = 2 * kPadding + title.y + kGap + text.y + (rows > 0 ? kGap + rows : 0.0f);
  const ImVec2 corner((kScreenWidth - kWidth) / 2, (kScreenHeight - height) / 2);

  ImDrawList* list = canvas_.list();
  list->AddRectFilled(ImVec2(0, 0), ImVec2(kScreenWidth, kFooterLine),
                      WithAlpha(theme.shade, 0.62f * shown));
  list->AddRectFilled(corner, ImVec2(corner.x + kWidth, corner.y + height),
                      WithAlpha(theme.shade, 0.94f * shown));
  list->AddRectFilled(corner, ImVec2(corner.x + 4, corner.y + height),
                      WithAlpha(theme.accent, shown));
  const float x = corner.x + kPadding;
  float y = corner.y + kPadding;
  canvas_.Text(canvas_.bold_font(), kTitleSize, ImVec2(x, y), WithAlpha(theme.ink, shown),
               question_->title, inner_width);
  y += title.y + kGap;
  canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(x, y), WithAlpha(theme.ink, 0.86f * shown),
               question_->text, inner_width);
  y += text.y + kGap;
  for (size_t i = 0; i < question_->options.size(); ++i) {
    DrawQuestionOption(question_->options[i], ImVec2(x, y), inner_width, int(i) == question_row_,
                       shown);
    y += kRowHeight;
  }
  return AnswerQuestion(pressed);
}

void StartScreen::DrawQuestionOption(const QuestionOption& option, ImVec2 position, float width,
                                     bool selected, float alpha) {
  constexpr float kBox = 18, kTextSize = 18, kLabelLeft = 34, kInset = 4;
  const Theme& theme = canvas_.theme();
  const ImU32 ink = WithAlpha(selected ? theme.ink : theme.quiet, alpha);
  ImDrawList* list = canvas_.list();
  const ImVec2 box(position.x, position.y + 3);
  list->AddRect(box, ImVec2(box.x + kBox, box.y + kBox), ink, 0, 0, 1.5f);
  if (option.ticked) {
    list->AddRectFilled(ImVec2(box.x + kInset, box.y + kInset),
                        ImVec2(box.x + kBox - kInset, box.y + kBox - kInset),
                        WithAlpha(theme.accent, alpha));
  }
  canvas_.Text(selected ? canvas_.bold_font() : canvas_.text_font(), kTextSize,
               ImVec2(position.x + kLabelLeft, position.y), ink, option.label);
  const float detail = Canvas::Measure(canvas_.text_font(), kTextSize, option.detail).x;
  canvas_.Text(canvas_.text_font(), kTextSize, ImVec2(position.x + width - detail, position.y), ink,
               option.detail);
}

StartScreen::Hints StartScreen::AnswerQuestion(const Pad& pressed) {
  constexpr float kSecondsBeforeAnswer = 0.6f;
  std::vector<QuestionOption>& options = question_->options;
  const bool listed = !options.empty();
  Hints hints;
  if (listed)
    hints.push_back({Button::kCross, options[size_t(question_row_)].ticked ? "Untick" : "Tick"});
  hints.push_back({listed ? Button::kSquare : Button::kCross, question_->accept_label});
  if (!question_->decline_label.empty())
    hints.push_back({Button::kCircle, question_->decline_label});
  if (question_seconds_ < kSecondsBeforeAnswer)
    return hints;

  if (listed) {
    const int count = int(options.size());
    question_row_ = (question_row_ + int(pressed.down) - int(pressed.up) + count) % count;
    if (pressed.accept)
      options[size_t(question_row_)].ticked = !options[size_t(question_row_)].ticked;
  }
  const bool accepted = listed ? pressed.reset : pressed.accept;
  if (accepted || pressed.back) {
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
  shown_fraction_ = installing ? Approach(shown_fraction_, float(install.fraction), 4, dt) : 0;
  if (time_ >= next_play_check_) {
    next_play_check_ = time_ + kPlayCheckSeconds;
    play_problem_ = hooks_.play_problem();
  }
  const Pad pad = ReadPresses(dt);
  if (!question_ && !leaving_for_game_) {
    question_ = hooks_.next_question();
    question_seconds_ = 0;
    question_row_ = 0;
  }
  const Pad pressed = question_ ? Pad{} : pad;

  canvas_.BeginFrame(ImGui::GetBackgroundDrawList(), dt);
  DrawBackground(dt);
  embers_.Draw(canvas_.list(), dt);
  DrawHeader(pressed, dt);

  Tab& tab = tabs_[tab_];
  Hints hints;
  switch (tab.kind) {
    case Tab::Kind::kHome:
      hints = DrawHome(install, pressed);
      break;
    case Tab::Kind::kItems:
      hints = DrawItems(tab, install, pressed);
      break;
    case Tab::Kind::kSettings:
      hints = DrawSettings(tab, pressed, dt);
      break;
    case Tab::Kind::kCredits:
      hints = DrawCredits(tab, pressed, dt);
      break;
  }
  if (tab.kind != Tab::Kind::kHome) {
    hints.push_back({Button::kCircle, confirming_ ? "Cancel" : "Back"});
    if (pressed.back && !std::exchange(confirming_, false))
      GoToTab(0);
  }
  if (question_)
    hints = DrawQuestion(pad, dt);
  DrawFooter(hints);
  DrawFadeToGame(dt);
}

void StartScreen::OnClose() {
  if (leaving_for_game_)
    hooks_.play();
}

}  // namespace recomp::shell
