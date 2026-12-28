// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cmath>

namespace recomp::shell {

inline float Clamp01(float value) {
  return std::clamp(value, 0.0f, 1.0f);
}

inline float SmoothStep(float value) {
  value = Clamp01(value);
  return value * value * (3 - 2 * value);
}

inline float Approach(float from, float to, float speed, float dt) {
  return to + (from - to) * std::exp(-speed * dt);
}

}  // namespace recomp::shell
