// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "common/file_io.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace recomp::update {

struct ZipEntry {
  std::string path;
  uint64_t size = 0;
  uint64_t packed_size = 0;
  uint64_t header_offset = 0;
  uint32_t checksum = 0;
  bool compressed = false;
};

class ZipArchive {
 public:
  using Sink = std::function<bool(const uint8_t* data, size_t size)>;

  bool Open(const std::filesystem::path& path);
  const std::vector<ZipEntry>& entries() const { return entries_; }
  bool Unpack(const ZipEntry& entry, std::vector<uint8_t>& buffer, const Sink& sink) const;

 private:
  File file_;
  std::vector<ZipEntry> entries_;
};

}  // namespace recomp::update
