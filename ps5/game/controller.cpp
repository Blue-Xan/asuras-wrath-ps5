// SPDX-License-Identifier: GPL-3.0-only
#include "controller.h"
#include "ps5_pad_input.h"

namespace asura {

recomp::shell::Pad ReadMenuPad() {
  using namespace rex::input;
  constexpr int kStickThreshold = 18000;
  static Ps5PadInputDriver driver;
  static const bool connected = driver.Setup() == X_STATUS_SUCCESS;
  X_INPUT_STATE state{};
  if (!connected || driver.GetDeviceState(Ps5PadInputDriver::kDevice, &state) != X_ERROR_SUCCESS) {
    return {};
  }
  const uint16_t buttons = state.gamepad.buttons;
  const int x = int16_t(state.gamepad.thumb_lx), y = int16_t(state.gamepad.thumb_ly);
  return {.up = (buttons & X_INPUT_GAMEPAD_DPAD_UP) != 0 || y > kStickThreshold,
          .down = (buttons & X_INPUT_GAMEPAD_DPAD_DOWN) != 0 || y < -kStickThreshold,
          .left = (buttons & X_INPUT_GAMEPAD_DPAD_LEFT) != 0 || x < -kStickThreshold,
          .right = (buttons & X_INPUT_GAMEPAD_DPAD_RIGHT) != 0 || x > kStickThreshold,
          .accept = (buttons & X_INPUT_GAMEPAD_A) != 0,
          .back = (buttons & X_INPUT_GAMEPAD_B) != 0,
          .reset = (buttons & X_INPUT_GAMEPAD_X) != 0,
          .previous_tab = (buttons & X_INPUT_GAMEPAD_LEFT_SHOULDER) != 0,
          .next_tab = (buttons & X_INPUT_GAMEPAD_RIGHT_SHOULDER) != 0};
}

}  // namespace asura
