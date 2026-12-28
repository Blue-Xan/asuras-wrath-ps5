// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "canvas.h"
#include "press_tracker.h"
#include "start_screen.h"

#include <functional>
#include <vector>

#include <rex/ui/imgui_dialog.h>

namespace recomp::shell {

class QuickMenu final : public rex::ui::ImGuiDialog {
 public:
  struct Hooks {
    std::function<Pad()> read_pad;
    std::function<void()> closed;
  };

  QuickMenu(rex::ui::ImGuiDrawer* drawer, Canvas canvas, std::vector<Setting> settings,
            Hooks hooks);

 protected:
  void OnDraw(ImGuiIO& io) override;
  void OnClose() override;

 private:
  void DrawRow(const Setting& setting, float y, bool selected) const;
  void DrawFooter() const;

  Canvas canvas_;
  std::vector<Setting> settings_;
  Hooks hooks_;
  PressTracker presses_;
  size_t selected_ = 0;
  float shown_ = 0;
  bool closing_ = false;
};

}  // namespace recomp::shell
