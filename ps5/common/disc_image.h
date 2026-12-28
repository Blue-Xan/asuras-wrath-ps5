// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "file_io.h"

#include <cstdint>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace recomp {

struct DiscFile {
  std::string path;
  uint64_t offset = 0;
  uint32_t size = 0;
};

class DiscImage {
 public:
  bool Open(const std::filesystem::path& path, std::string* problem);
  bool Read(uint64_t offset, void* data, size_t size) const {
    return file_.ReadAt(offset, data, size);
  }
  const DiscFile* Find(const std::string& path) const;
  const std::vector<DiscFile>& files() const { return files_; }

 private:
  bool IsComplete() const;
  bool ReadFolder(uint32_t sector, uint32_t size, const std::string& path, int depth);

  File file_;
  uint64_t partition_ = 0;
  std::set<uint32_t> visited_folders_;
  std::vector<DiscFile> files_;
};

}  // namespace recomp
