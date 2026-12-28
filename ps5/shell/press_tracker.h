// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "pad.h"

namespace recomp::shell {

class PressTracker {
 public:
  explicit PressTracker(const Pad& held) : held_(held) {}

  const Pad& held() const { return held_; }
  Pad Update(const Pad& now, float dt);

 private:
  Pad held_;
  float seconds_held_ = 0;
};

}  // namespace recomp::shell
