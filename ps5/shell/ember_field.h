// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

#include <imgui.h>

namespace recomp::shell {

class EmberField {
 public:
  EmberField(float density, ImU32 color);

  float Draw(ImDrawList* list, float dt, float width, float cut);

 private:
  struct Ember {
    float x;
    float y;
    float velocity_x;
    float velocity_y;
    float size;
    float angle;
    float spin;
    float lifetime;
    float age;
  };

  float Random();
  Ember Spawn(float age);

  ImU32 color_;
  uint32_t random_state_ = 0x2545F491;
  std::vector<Ember> embers_;
};

}  // namespace recomp::shell
