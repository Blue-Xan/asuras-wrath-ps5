// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace recomp {

class File {
 public:
  File() = default;
  File(File&& other) noexcept : descriptor_(std::exchange(other.descriptor_, -1)) {}
  File& operator=(File&& other) noexcept;
  ~File();

  static File OpenForReading(const std::filesystem::path& path);
  static File Create(const std::filesystem::path& path);
  static File OpenForAppending(const std::filesystem::path& path);

  bool is_open() const { return descriptor_ >= 0; }
  bool ReadAt(uint64_t offset, void* data, size_t size) const;
  bool Write(const void* data, size_t size);
  bool Flush();
  uint64_t Size() const;
  bool Close();

 private:
  explicit File(int descriptor) : descriptor_(descriptor) {}

  int descriptor_ = -1;
};

std::vector<uint8_t> ReadWholeFile(const std::filesystem::path& path);
bool FlushPath(const std::filesystem::path& path);
// Stands in for remove_all, copy_file and hard links, which can report success on the PS5 without
// doing anything: openat, unlinkat and link return their error code there instead of -1.
bool RemoveTree(const std::filesystem::path& path);
bool CopyTree(const std::filesystem::path& from, const std::filesystem::path& to);
enum class Durability { kFlushed, kBestEffort };
bool ReplaceFile(const std::filesystem::path& path, const void* data, size_t size,
                 Durability durability = Durability::kFlushed);

}  // namespace recomp
