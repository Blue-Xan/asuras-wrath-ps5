// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "layout.h"
#include "quick_menu.h"

#include <algorithm>
#include <utility>

namespace recomp::shell {
namespace {

using namespace layout;

constexpr float kPanelWidth = 584;

}  // namespace

QuickMenu::QuickMenu(rex::ui::ImGuiDrawer* drawer, Canvas canvas, std::vector<Setting> settings,
                     Hooks hooks)
    : ImGuiDialog(drawer),
      canvas_(std::move(canvas)),
      settings_(std::move(settings)),
      hooks_(std::move(hooks)),
      presses_(hooks_.read_pad()) {
  page_.editing = true;
}

void QuickMenu::OnDraw(ImGuiIO& io) {
  constexpr float kSlideSeconds = 0.18f, kLongestFrameSeconds = 0.05f;
  const float dt = std::min(io.DeltaTime, kLongestFrameSeconds);
  shown_ = std::clamp(shown_ + (closing_ ? -dt : dt) / kSlideSeconds, 0.0f, 1.0f);
  if (closing_ && shown_ <= 0)
    return Close();

  const Pad pressed = presses_.Update(hooks_.read_pad(), dt);
  if (!closing_) {
    closing_ = pressed.back;
    if (!closing_)
      page_.Move(settings_, pressed, true);
  }

  ImDrawList* list = ImGui::GetBackgroundDrawList();
  canvas_.BeginFrame(list, dt);
  const int first_vertex = list->VtxBuffer.Size;
  canvas_.Pane(kPanelWidth, 0.94f);
  page_.Draw(canvas_, settings_, true, true);
  const Theme& theme = canvas_.theme();
  canvas_.Text(canvas_.text_font(), 20, ImVec2(54, 614), theme.quiet,
               "The game keeps running while this is open.");
  float x = 54;
  for (const auto& [button, label] : {std::pair{Button::kCross, "Change"},
                                      std::pair{Button::kSquare, "Recommended"},
                                      std::pair{Button::kCircle, "Back to game"}}) {
    x += canvas_.ButtonIcon(button, x, 663) + 7;
    canvas_.Text(canvas_.text_font(), 20, ImVec2(x, 651), theme.ink, label);
    x += Canvas::Measure(canvas_.text_font(), 20, label).x + 20;
  }
  if (shown_ < 1) {
    const float offset = (1 - SmoothStep(shown_)) * (kPanelWidth + std::abs(theme.cut) / 2);
    for (int i = first_vertex; i < list->VtxBuffer.Size; ++i)
      list->VtxBuffer[i].pos.x -= offset;
  }
}

void QuickMenu::OnClose() {
  hooks_.closed();
}

}  // namespace recomp::shell
