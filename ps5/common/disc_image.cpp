// SPDX-License-Identifier: GPL-3.0-only
#include "disc_image.h"

#include <algorithm>
#include <cstring>
#include <string_view>

namespace recomp {
namespace {

constexpr uint64_t kSectorSize = 2048;
constexpr uint64_t kPartitionOffsets[] = {0, 0x2080000, 0xFD90000, 0x18300000};
constexpr std::string_view kMagic = "MICROSOFT*XBOX*MEDIA";
constexpr uint64_t kDescriptorSector = 32;
constexpr size_t kRootSectorAt = 20;
constexpr size_t kRootSizeAt = 24;
constexpr size_t kDescriptorSize = 28;

constexpr size_t kEntryLeftAt = 0;
constexpr size_t kEntryRightAt = 2;
constexpr size_t kEntrySectorAt = 4;
constexpr size_t kEntrySizeAt = 8;
constexpr size_t kEntryAttributesAt = 12;
constexpr size_t kEntryNameLengthAt = 13;
constexpr size_t kEntryNameAt = 14;
constexpr uint8_t kDirectoryAttribute = 0x10;
constexpr uint16_t kUnusedEntry = 0xFFFF;

constexpr int kDeepestFolder = 16;
constexpr uint32_t kLargestFolderTable = 16u << 20;
constexpr size_t kMostFiles = 100000;

uint16_t Le16(const uint8_t* bytes) {
  return uint16_t(bytes[0] | bytes[1] << 8);
}

uint32_t Le32(const uint8_t* bytes) {
  return uint32_t(Le16(bytes)) | uint32_t(Le16(bytes + 2)) << 16;
}

bool SafeName(const std::string& name) {
  return !name.empty() && name != "." && name != ".." &&
         name.find_first_of(std::string_view("/\\\0", 3)) == std::string::npos;
}

bool SameIgnoringCase(const std::string& a, const std::string& b) {
  return a.size() == b.size() && strcasecmp(a.c_str(), b.c_str()) == 0;
}

}  // namespace

bool DiscImage::Open(const std::filesystem::path& path, std::string* problem) {
  file_ = File::OpenForReading(path);
  if (!file_.is_open()) {
    *problem = "The disc image can't be opened.";
    return false;
  }
  for (const uint64_t partition : kPartitionOffsets) {
    uint8_t descriptor[kDescriptorSize];
    if (!Read(partition + kDescriptorSector * kSectorSize, descriptor, sizeof descriptor) ||
        std::memcmp(descriptor, kMagic.data(), kMagic.size()) != 0) {
      continue;
    }
    partition_ = partition;
    if (!ReadFolder(Le32(descriptor + kRootSectorAt), Le32(descriptor + kRootSizeAt), "", 0)) {
      *problem = "The disc image is damaged, or still being copied.";
      return false;
    }
    if (!IsComplete()) {
      *problem = "The disc image is incomplete, or still being copied.";
      return false;
    }
    return true;
  }
  *problem = "This file is not an Xbox 360 disc image.";
  return false;
}

bool DiscImage::ReadFolder(uint32_t sector, uint32_t size, const std::string& path, int depth) {
  if (size == 0)
    return true;
  if (depth > kDeepestFolder || size > kLargestFolderTable)
    return false;
  if (!visited_folders_.insert(sector).second)
    return false;
  std::vector<uint8_t> table(size);
  if (!Read(partition_ + sector * kSectorSize, table.data(), size))
    return false;

  std::vector<bool> visited(size / 4 + 1);
  std::vector<uint32_t> pending{0};
  while (!pending.empty()) {
    const uint32_t at = pending.back();
    pending.pop_back();
    if (at + kEntryNameAt > size || visited[at / 4])
      continue;
    visited[at / 4] = true;
    const uint8_t* entry = &table[at];
    if (Le16(entry + kEntryLeftAt) == kUnusedEntry)
      continue;

    const size_t name_length = entry[kEntryNameLengthAt];
    if (at + kEntryNameAt + name_length > size || files_.size() >= kMostFiles)
      return false;
    const std::string name(reinterpret_cast<const char*>(entry + kEntryNameAt), name_length);
    if (!SafeName(name))
      return false;

    for (const uint16_t child : {Le16(entry + kEntryLeftAt), Le16(entry + kEntryRightAt)}) {
      if (child != 0)
        pending.push_back(uint32_t(child) * 4);
    }
    const uint32_t entry_sector = Le32(entry + kEntrySectorAt);
    const uint32_t entry_size = Le32(entry + kEntrySizeAt);
    if (entry[kEntryAttributesAt] & kDirectoryAttribute) {
      if (!ReadFolder(entry_sector, entry_size, path + name + "/", depth + 1))
        return false;
    } else {
      files_.push_back({path + name, partition_ + entry_sector * kSectorSize, entry_size});
    }
  }
  return true;
}

bool DiscImage::IsComplete() const {
  const uint64_t size = file_.Size();
  return std::all_of(files_.begin(), files_.end(),
                     [size](const DiscFile& file) { return file.offset + file.size <= size; });
}

const DiscFile* DiscImage::Find(const std::string& path) const {
  for (const DiscFile& file : files_) {
    if (SameIgnoringCase(file.path, path))
      return &file;
  }
  return nullptr;
}

}  // namespace recomp
