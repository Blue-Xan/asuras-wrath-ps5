// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "layout.h"
#include "quick_menu.h"

#include <algorithm>
#include <utility>

namespace recomp::shell {
namespace {

using namespace layout;

constexpr float kPanelWidth = 470, kPanelLeft = kScreenWidth - kPanelWidth;
constexpr float kTextLeft = kPanelLeft + 40, kTextRight = kScreenWidth - 40;
constexpr float kTitleY = 34, kFirstRow = 82, kRowHeight = 26, kHeadingGap = 26, kRowText = 16;
constexpr float kHelpY = 548, kHintsY = 672;

}  // namespace

QuickMenu::QuickMenu(rex::ui::ImGuiDrawer* drawer, Canvas canvas, std::vector<Setting> settings,
                     Hooks hooks)
    : ImGuiDialog(drawer),
      canvas_(std::move(canvas)),
      settings_(std::move(settings)),
      hooks_(std::move(hooks)),
      presses_(hooks_.read_pad()) {
  std::stable_partition(settings_.begin(), settings_.end(),
                        [](const Setting& setting) { return setting.live; });
}

void QuickMenu::OnDraw(ImGuiIO& io) {
  constexpr float kSlideSeconds = 0.18f, kLongestFrameSeconds = 0.05f;
  const float dt = std::min(io.DeltaTime, kLongestFrameSeconds);
  shown_ = std::clamp(shown_ + (closing_ ? -dt : dt) / kSlideSeconds, 0.0f, 1.0f);
  if (closing_ && shown_ <= 0)
    return Close();

  const Pad pressed = presses_.Update(hooks_.read_pad(), dt);
  if (!closing_) {
    const size_t count = settings_.size();
    selected_ = (selected_ + count + size_t(pressed.down) - size_t(pressed.up)) % count;
    ChangeSetting(settings_[selected_], pressed);
    closing_ = pressed.back;
  }

  const Theme& theme = canvas_.theme();
  ImDrawList* list = ImGui::GetBackgroundDrawList();
  canvas_.BeginFrame(list, dt);
  const int first_vertex = list->VtxBuffer.Size;
  list->AddRectFilled(ImVec2(kPanelLeft, 0), ImVec2(kScreenWidth, kScreenHeight),
                      WithAlpha(theme.shade, 0.90f));
  list->AddRectFilled(ImVec2(kPanelLeft, 0), ImVec2(kPanelLeft + 3, kScreenHeight), theme.accent);
  canvas_.Text(canvas_.bold_font(), 25, ImVec2(kTextLeft, kTitleY), theme.ink, "Settings");
  float y = kFirstRow;
  for (size_t i = 0; i < settings_.size(); ++i) {
    if (!settings_[i].live && (i == 0 || settings_[i - 1].live)) {
      y += 10;
      canvas_.Text(canvas_.bold_font(), 15, ImVec2(kTextLeft, y), theme.accent,
                   "From the next start of the game");
      y += kHeadingGap;
    }
    DrawRow(settings_[i], y, i == selected_);
    y += kRowHeight - (settings_[i].live ? 0 : 2);
  }
  DrawFooter();
  const float offset = (1 - SmoothStep(shown_)) * kPanelWidth;
  for (int i = first_vertex; i < list->VtxBuffer.Size; ++i)
    list->VtxBuffer[i].pos.x += offset;
}

void QuickMenu::DrawRow(const Setting& setting, float y, bool selected) const {
  constexpr float kArrowWidth = 8, kArrowHalfHeight = 5, kArrowGap = 12;
  const Theme& theme = canvas_.theme();
  ImFont* font = selected ? canvas_.bold_font() : canvas_.text_font();
  const std::string& value = setting.choices[size_t(setting.chosen)].label;
  canvas_.Text(font, kRowText, ImVec2(kTextLeft, y), selected ? theme.ink : theme.quiet,
               setting.label);
  const float right = kTextRight - kArrowWidth - kArrowGap;
  const float left = right - Canvas::Measure(font, kRowText, value).x;
  canvas_.Text(font, kRowText, ImVec2(left, y), selected ? theme.accent : theme.quiet, value);
  if (!selected)
    return;
  const auto arrow = [&](float tip, float base, bool enabled) {
    const float middle = y + 11;
    canvas_.list()->AddTriangleFilled(ImVec2(tip, middle), ImVec2(base, middle - kArrowHalfHeight),
                                      ImVec2(base, middle + kArrowHalfHeight),
                                      WithAlpha(theme.heat, enabled ? 1 : 0.25f));
  };
  arrow(left - kArrowGap - kArrowWidth, left - kArrowGap, setting.chosen > 0);
  arrow(kTextRight, kTextRight - kArrowWidth, setting.chosen + 1 < int(setting.choices.size()));
}

void QuickMenu::DrawFooter() const {
  const Theme& theme = canvas_.theme();
  const Setting& setting = settings_[selected_];
  const std::string& chosen = setting.choices[size_t(setting.chosen)].help;
  canvas_.list()->AddRectFilled(ImVec2(kTextLeft, kHelpY - 12), ImVec2(kTextRight, kHelpY - 11),
                                WithAlpha(theme.ink, 0.3f));
  canvas_.Text(canvas_.text_font(), 14, ImVec2(kTextLeft, kHelpY), theme.ink,
               chosen.empty() ? setting.help : chosen, kTextRight - kTextLeft);
  canvas_.Text(canvas_.text_font(), 13, ImVec2(kTextLeft, kHintsY - 24), theme.quiet,
               "The game keeps running. Pause it first in a fight.");
  float x = kTextLeft;
  for (const auto& [button, label] : {std::pair{Button::kSquare, "Recommended"},
                                      std::pair{Button::kCircle, "Back to the game"}}) {
    canvas_.ButtonIcon(button, x, kHintsY + 10);
    canvas_.Text(canvas_.text_font(), 14, ImVec2(x + 28, kHintsY), theme.ink, label);
    x += 150;
  }
}

void QuickMenu::OnClose() {
  hooks_.closed();
}

}  // namespace recomp::shell
