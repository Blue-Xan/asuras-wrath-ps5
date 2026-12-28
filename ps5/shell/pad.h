// SPDX-License-Identifier: GPL-3.0-only
#pragma once

namespace recomp::shell {

struct Pad {
  bool up = false;
  bool down = false;
  bool left = false;
  bool right = false;
  bool accept = false;
  bool back = false;
  bool reset = false;
  bool previous_tab = false;
  bool next_tab = false;
};

}  // namespace recomp::shell
