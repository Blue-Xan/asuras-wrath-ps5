// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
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
  uint64_t end_byte = 0;  // Exclusive, or zero for the rest of the file.
};

enum class Outcome { kComplete, kStopped, kRefused, kInterrupted, kNotTrusted };

Outcome Fetch(const Transfer& transfer);

// Reads ranges of one file one after another over the same connection.
class RangeReader {
 public:
  RangeReader(std::string address, std::function<bool()> stopped);
  ~RangeReader();

  // Refused also means that the server does not serve ranges. After any other
  // outcome than complete, the same range can be asked for again.
  Outcome Read(uint64_t first_byte, uint64_t end_byte,
               const std::function<bool(const uint8_t* data, size_t size)>& receive);

 private:
  struct State;
  std::unique_ptr<State> state_;
};

}  // namespace recomp::update
