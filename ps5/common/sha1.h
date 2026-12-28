// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace recomp {

using Sha1Digest = std::array<uint8_t, 20>;

class Sha1 {
 public:
  void Update(const void* data, size_t size);
  Sha1Digest Finish();

 private:
  static constexpr size_t kBlockSize = 64;

  void ProcessBlock(const uint8_t* block);

  std::array<uint32_t, 5> state_{0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  std::array<uint8_t, kBlockSize> buffer_{};
  size_t buffered_ = 0;
  uint64_t total_ = 0;
};

std::string ToHex(const Sha1Digest& digest);

}  // namespace recomp
