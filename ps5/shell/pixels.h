// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

namespace recomp::shell {

struct Pixels {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> rgba;

  bool empty() const { return rgba.empty(); }
};

}  // namespace recomp::shell
