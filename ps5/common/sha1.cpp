// SPDX-License-Identifier: GPL-3.0-only
#include "sha1.h"

#include <algorithm>
#include <bit>
#include <cstring>

namespace recomp {

void Sha1::Update(const void* data, size_t size) {
  auto* bytes = static_cast<const uint8_t*>(data);
  total_ += size;
  if (buffered_ > 0) {
    const size_t count = std::min(size, kBlockSize - buffered_);
    std::memcpy(&buffer_[buffered_], bytes, count);
    buffered_ += count;
    bytes += count;
    size -= count;
    if (buffered_ < kBlockSize)
      return;
    ProcessBlock(buffer_.data());
    buffered_ = 0;
  }
  for (; size >= kBlockSize; bytes += kBlockSize, size -= kBlockSize)
    ProcessBlock(bytes);
  if (size > 0)
    std::memcpy(buffer_.data(), bytes, size);
  buffered_ = size;
}

Sha1Digest Sha1::Finish() {
  constexpr size_t kLengthSize = 8;
  const uint64_t bits = total_ * 8;
  std::array<uint8_t, kBlockSize + kLengthSize> padding{0x80};
  const size_t zeros_end = buffered_ < kBlockSize - kLengthSize ? kBlockSize - kLengthSize
                                                                : 2 * kBlockSize - kLengthSize;
  const size_t length_at = zeros_end - buffered_;
  for (size_t i = 0; i < kLengthSize; ++i) {
    padding[length_at + i] = uint8_t(bits >> (56 - 8 * i));
  }
  Update(padding.data(), length_at + kLengthSize);

  Sha1Digest digest;
  for (size_t i = 0; i < digest.size(); ++i) {
    digest[i] = uint8_t(state_[i / 4] >> (24 - 8 * (i % 4)));
  }
  return digest;
}

void Sha1::ProcessBlock(const uint8_t* block) {
  std::array<uint32_t, 80> words;
  for (size_t i = 0; i < 16; ++i) {
    words[i] = uint32_t(block[4 * i]) << 24 | uint32_t(block[4 * i + 1]) << 16 |
               uint32_t(block[4 * i + 2]) << 8 | block[4 * i + 3];
  }
  for (size_t i = 16; i < words.size(); ++i) {
    words[i] = std::rotl(words[i - 3] ^ words[i - 8] ^ words[i - 14] ^ words[i - 16], 1);
  }

  auto [a, b, c, d, e] = state_;
  const auto step = [&](uint32_t mixed, uint32_t constant, uint32_t word) {
    const uint32_t next = std::rotl(a, 5) + mixed + e + constant + word;
    e = d;
    d = c;
    c = std::rotl(b, 30);
    b = a;
    a = next;
  };
  for (size_t i = 0; i < 20; ++i)
    step((b & c) | (~b & d), 0x5A827999, words[i]);
  for (size_t i = 20; i < 40; ++i)
    step(b ^ c ^ d, 0x6ED9EBA1, words[i]);
  for (size_t i = 40; i < 60; ++i)
    step((b & c) | (b & d) | (c & d), 0x8F1BBCDC, words[i]);
  for (size_t i = 60; i < 80; ++i)
    step(b ^ c ^ d, 0xCA62C1D6, words[i]);

  state_[0] += a;
  state_[1] += b;
  state_[2] += c;
  state_[3] += d;
  state_[4] += e;
}

std::string ToHex(const Sha1Digest& digest) {
  constexpr const char* kDigits = "0123456789abcdef";
  std::string text;
  for (const uint8_t byte : digest) {
    text += kDigits[byte >> 4];
    text += kDigits[byte & 0xF];
  }
  return text;
}

}  // namespace recomp
