// SPDX-License-Identifier: GPL-3.0-only
#include "common/sha1.h"
#include "stfs_package.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <string_view>

namespace recomp::install {
namespace {

constexpr size_t kHeaderSizeAt = 0x340;
constexpr size_t kContentTypeAt = 0x344;
constexpr size_t kTitleIdAt = 0x360;
constexpr size_t kVolumeDescriptorAt = 0x379;
constexpr size_t kDisplayNameAt = 0x411;
constexpr size_t kDisplayNameEnd = 0x511;
constexpr uint32_t kMarketplaceContent = 2;

constexpr size_t kTableBlockCountAt = kVolumeDescriptorAt + 3;
constexpr size_t kTableFirstBlockAt = kVolumeDescriptorAt + 5;

constexpr size_t kEntrySize = 0x40;
constexpr size_t kEntryNameLength = 0x28;
constexpr size_t kEntryFlagsAt = 0x28;
constexpr size_t kEntryFirstBlockAt = 0x2F;
constexpr size_t kEntryParentAt = 0x32;
constexpr size_t kEntryFileSizeAt = 0x34;
constexpr uint8_t kNameLengthMask = 0x3F;
constexpr uint8_t kDirectoryFlag = 0x80;
constexpr int kRootFolder = -1;

constexpr uint32_t kBlocksPerTable = 0xAA;
constexpr uint32_t kBlocksPerSecondLevel = kBlocksPerTable * kBlocksPerTable;
constexpr size_t kHashEntrySize = 0x18;
constexpr size_t kHashEntryNextAt = 0x15;

uint32_t Be32(const uint8_t* bytes) {
  return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3];
}

uint32_t Be24(const uint8_t* bytes) {
  return uint32_t(bytes[0]) << 16 | uint32_t(bytes[1]) << 8 | bytes[2];
}

uint32_t Le24(const uint8_t* bytes) {
  return bytes[0] | uint32_t(bytes[1]) << 8 | uint32_t(bytes[2]) << 16;
}

bool SafeName(const std::string& name) {
  return !name.empty() && name != "." && name != ".." &&
         name.find_first_of(std::string_view("/\\\0", 3)) == std::string::npos;
}

}  // namespace

bool StfsPackage::Open(const std::filesystem::path& path, uint32_t title_id, std::string* problem) {
  std::vector<uint8_t> header(kDisplayNameEnd);
  file_ = File::OpenForReading(path);
  if (!file_.is_open() || !file_.ReadAt(0, header.data(), header.size()) ||
      (std::memcmp(header.data(), "LIVE", 4) != 0 && std::memcmp(header.data(), "PIRS", 4) != 0)) {
    *problem = "This is not an Xbox 360 add-on package.";
    return false;
  }
  if (Be32(&header[kContentTypeAt]) != kMarketplaceContent ||
      Be32(&header[kTitleIdAt]) != title_id) {
    *problem = "This package is not an add-on for this game.";
    return false;
  }
  for (size_t at = kDisplayNameAt; at + 1 < kDisplayNameEnd; at += 2) {
    const char16_t letter = char16_t(header[at] << 8 | header[at + 1]);
    if (letter == 0)
      break;
    display_name_ += letter;
  }
  first_hash_table_ =
      (uint64_t(Be32(&header[kHeaderSizeAt])) + kBlockSize - 1) & ~uint64_t(kBlockSize - 1);
  const uint32_t table_blocks =
      header[kTableBlockCountAt] | uint32_t(header[kTableBlockCountAt + 1]) << 8;
  if (!ReadFileTable(Le24(&header[kTableFirstBlockAt]), table_blocks)) {
    *problem = "The add-on package is damaged. Copy it to the console again.";
    return false;
  }
  return true;
}

bool StfsPackage::ReadFileTable(uint32_t first_block, uint32_t block_count) {
  std::vector<Entry> entries;
  std::vector<uint8_t> data(kBlockSize);
  std::set<uint32_t> visited;
  uint32_t block = first_block;
  for (uint32_t i = 0; i < block_count; ++i) {
    if (!visited.insert(block).second || !ReadBlock(block, data.data()))
      return false;
    for (size_t at = 0; at < kBlockSize; at += kEntrySize) {
      if (!ReadEntry(&data[at], entries))
        return false;
    }
    if (!NextBlock(block, &block))
      return false;
  }
  return !files_.empty();
}

bool StfsPackage::ReadEntry(const uint8_t* bytes, std::vector<Entry>& entries) {
  const size_t name_length = bytes[kEntryFlagsAt] & kNameLengthMask;
  if (name_length == 0) {
    entries.emplace_back();
    return true;
  }
  const std::string name(reinterpret_cast<const char*>(bytes),
                         std::min(name_length, kEntryNameLength));
  if (!SafeName(name))
    return false;

  std::string path = name;
  const int parent = int16_t(bytes[kEntryParentAt] << 8 | bytes[kEntryParentAt + 1]);
  if (parent != kRootFolder) {
    if (parent < 0 || size_t(parent) >= entries.size() ||
        entries[size_t(parent)].kind != Entry::Kind::kDirectory) {
      return false;
    }
    path = entries[size_t(parent)].path + "/" + name;
  }
  if (std::any_of(entries.begin(), entries.end(),
                  [&](const Entry& entry) { return entry.path == path; })) {
    return false;
  }

  const bool directory = bytes[kEntryFlagsAt] & kDirectoryFlag;
  entries.push_back({directory ? Entry::Kind::kDirectory : Entry::Kind::kFile, path});
  if (!directory) {
    files_.push_back({path, Le24(bytes + kEntryFirstBlockAt), Be32(bytes + kEntryFileSizeAt)});
  }
  return true;
}

bool StfsPackage::ReadBlock(uint32_t block, uint8_t* data) {
  const uint8_t* entry = HashEntry(block);
  if (!entry || !file_.ReadAt(BlockOffset(block), data, kBlockSize))
    return false;
  Sha1 sha1;
  sha1.Update(data, kBlockSize);
  const Sha1Digest digest = sha1.Finish();
  return std::equal(digest.begin(), digest.end(), entry);
}

bool StfsPackage::NextBlock(uint32_t block, uint32_t* next) {
  const uint8_t* entry = HashEntry(block);
  if (!entry)
    return false;
  *next = Be24(entry + kHashEntryNextAt);
  return true;
}

uint64_t StfsPackage::BlockOffset(uint32_t block) const {
  uint64_t position = uint64_t(block) + block / kBlocksPerTable + 1;
  if (block >= kBlocksPerTable)
    position += block / kBlocksPerSecondLevel + 1;
  if (block >= kBlocksPerSecondLevel)
    position += 1;
  return first_hash_table_ + position * kBlockSize;
}

const uint8_t* StfsPackage::HashEntry(uint32_t block) {
  const uint32_t table_index = block / kBlocksPerTable;
  std::lock_guard lock(hash_tables_mutex_);
  auto found = hash_tables_.find(table_index);
  if (found == hash_tables_.end()) {
    std::vector<uint8_t> table(kBlockSize);
    const uint64_t offset = BlockOffset(table_index * kBlocksPerTable) - kBlockSize;
    if (!file_.ReadAt(offset, table.data(), table.size()))
      return nullptr;
    found = hash_tables_.emplace(table_index, std::move(table)).first;
  }
  return &found->second[block % kBlocksPerTable * kHashEntrySize];
}

}  // namespace recomp::install
