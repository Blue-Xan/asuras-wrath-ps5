// SPDX-License-Identifier: GPL-3.0-only
#include "add_on_package.h"
#include "file_io.h"

#include <array>
#include <cstring>

namespace recomp {
namespace {

constexpr size_t kContentIdAt = 0x32C, kContentIdSize = 20;
constexpr size_t kContentTypeAt = 0x344, kTitleIdAt = 0x360;
constexpr uint32_t kMarketplaceContent = 2;

uint32_t Be32(const uint8_t* bytes) {
  return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3];
}

void AppendHex(std::string& text, uint8_t byte) {
  constexpr const char* kDigits = "0123456789ABCDEF";
  text += kDigits[byte >> 4];
  text += kDigits[byte & 0xF];
}

}  // namespace

std::string AddOnPackageName(const std::filesystem::path& file, uint32_t title_id) {
  std::array<uint8_t, kTitleIdAt + sizeof(uint32_t)> header{};
  const File package = File::OpenForReading(file);
  if (!package.is_open() || !package.ReadAt(0, header.data(), header.size()))
    return {};
  if (std::memcmp(header.data(), "LIVE", 4) != 0 && std::memcmp(header.data(), "PIRS", 4) != 0)
    return {};
  if (Be32(&header[kContentTypeAt]) != kMarketplaceContent || Be32(&header[kTitleIdAt]) != title_id)
    return {};
  std::string name;
  for (size_t i = 0; i < kContentIdSize; ++i)
    AppendHex(name, header[kContentIdAt + i]);
  AppendHex(name, uint8_t(title_id >> 24));
  return name;
}

}  // namespace recomp
