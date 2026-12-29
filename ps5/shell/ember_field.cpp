// SPDX-License-Identifier: GPL-3.0-only
#include "easing.h"
#include "ember_field.h"
#include "layout.h"
#include "theme.h"

#include <algorithm>
#include <cmath>

namespace recomp::shell {
namespace {

constexpr float kEmberCount = 46;
constexpr float kFadeInSeconds = 0.8f;
constexpr float kFadeOutSeconds = 1.6f;
constexpr float kReadingColumnEnd = 620;
constexpr float kReadingColumnAlpha = 0.5f;
constexpr float kSway = 14;
constexpr ImU32 kCoreColor = IM_COL32(255, 246, 214, 230);

}  // namespace

EmberField::EmberField(float density, ImU32 color) : color_(color) {
  embers_.resize(size_t(kEmberCount * density));
  for (Ember& ember : embers_)
    ember = Spawn(Random() * 6);
}

float EmberField::Random() {
  random_state_ ^= random_state_ << 13;
  random_state_ ^= random_state_ >> 17;
  random_state_ ^= random_state_ << 5;
  return float(random_state_ & 0xFFFFFF) / float(0x1000000);
}

EmberField::Ember EmberField::Spawn(float age) {
  Ember ember;
  ember.x = Random() * (layout::kScreenWidth + 120) - 160;
  ember.y = 420 + Random() * 360;
  ember.velocity_x = 26 + Random() * 70;
  ember.velocity_y = -24 - Random() * 74;
  ember.size = 0.9f + Random() * Random() * 4.2f;
  ember.angle = Random() * 6.28f;
  ember.spin = (Random() - 0.5f) * 4;
  ember.lifetime = 4 + Random() * 6;
  ember.age = age;
  return ember;
}

float EmberField::Draw(ImDrawList* list, float dt, float width, float cut) {
  float light = 0;
  for (Ember& ember : embers_) {
    ember.age += dt;
    ember.x += (ember.velocity_x + kSway * std::sin(ember.angle * 2)) * dt;
    ember.y += ember.velocity_y * dt;
    ember.angle += ember.spin * dt;
    if (ember.age > ember.lifetime || ember.y < -20 || ember.x > layout::kScreenWidth + 20) {
      ember = Spawn(0);
    }

    float alpha = SmoothStep(ember.age / kFadeInSeconds) *
                  SmoothStep((ember.lifetime - ember.age) / kFadeOutSeconds);
    const float edge = width + cut * (0.5f - ember.y / layout::kScreenHeight);
    light = std::max(light, alpha * Clamp01(1 - std::abs(ember.x - edge) / 14));
    if (ember.x < kReadingColumnEnd)
      alpha *= kReadingColumnAlpha;

    const float cosine = std::cos(ember.angle), sine = std::sin(ember.angle);
    const auto diamond = [&](float length, float width, ImU32 color) {
      const auto corner = [&](float along, float across) {
        return ImVec2(ember.x + along * cosine - across * sine,
                      ember.y + along * sine + across * cosine);
      };
      list->AddQuadFilled(corner(-length, 0), corner(0, -width), corner(length, 0),
                          corner(0, width), WithAlpha(color, alpha));
    };
    const float length = ember.size * 1.9f, width = ember.size * 0.62f;
    diamond(length, width, WithAlpha(color_, 0.9f));
    diamond(length / 2, width / 2, kCoreColor);
  }
  return light;
}

}  // namespace recomp::shell
