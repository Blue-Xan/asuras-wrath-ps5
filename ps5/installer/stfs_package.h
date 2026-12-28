// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "common/file_io.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace recomp::install {

struct PackageFile {
  std::string path;
  uint32_t first_block = 0;
  uint32_t size = 0;
};

class StfsPackage {
 public:
  static constexpr uint32_t kBlockSize = 0x1000;

  bool Open(const std::filesystem::path& path, uint32_t title_id, std::string* problem);
  bool ReadBlock(uint32_t block, uint8_t* data);
  bool NextBlock(uint32_t block, uint32_t* next);

  const std::vector<PackageFile>& files() const { return files_; }
  const std::u16string& display_name() const { return display_name_; }

 private:
  struct Entry {
    enum class Kind { kUnused, kFile, kDirectory };
    Kind kind = Kind::kUnused;
    std::string path;
  };

  bool ReadFileTable(uint32_t first_block, uint32_t block_count);
  bool ReadEntry(const uint8_t* bytes, std::vector<Entry>& entries);
  const uint8_t* HashEntry(uint32_t block);
  uint64_t BlockOffset(uint32_t block) const;

  File file_;
  uint64_t first_hash_table_ = 0;
  std::u16string display_name_;
  std::vector<PackageFile> files_;
  std::mutex hash_tables_mutex_;
  std::map<uint32_t, std::vector<uint8_t>> hash_tables_;
};

}  // namespace recomp::install
