// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace recomp::update {

struct Response {
  int status = 0;
  uint64_t first_byte = 0;
};

struct Transfer {
  std::string address;
  uint64_t first_byte = 0;
  std::function<bool(const Response&)> begin;
  std::function<bool(const uint8_t* data, size_t size)> receive;
  std::function<bool()> stopped;
};

enum class Outcome { kComplete, kStopped, kRefused, kInterrupted, kNotTrusted };

Outcome Fetch(const Transfer& transfer);

}  // namespace recomp::update
