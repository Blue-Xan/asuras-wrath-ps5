// SPDX-License-Identifier: GPL-3.0-only
#include "press_tracker.h"

#include <initializer_list>

namespace recomp::shell {

Pad PressTracker::Update(const Pad& now, float dt) {
  constexpr float kRepeatDelaySeconds = 0.35f, kRepeatIntervalSeconds = 0.08f;
  const Pad before = held_;
  held_ = now;
  Pad pressed;
  for (bool Pad::* button : {&Pad::up, &Pad::down, &Pad::left, &Pad::right, &Pad::accept,
                             &Pad::back, &Pad::reset, &Pad::previous_tab, &Pad::next_tab}) {
    pressed.*button = now.*button && !(before.*button);
  }
  if ((now.up && before.up) || (now.down && before.down)) {
    seconds_held_ += dt;
    if (seconds_held_ > kRepeatDelaySeconds) {
      seconds_held_ -= kRepeatIntervalSeconds;
      (now.up ? pressed.up : pressed.down) = true;
    }
  } else {
    seconds_held_ = 0;
  }
  return pressed;
}

}  // namespace recomp::shell
