// SPDX-License-Identifier: GPL-3.0-only
#include "zip_archive.h"

#include <algorithm>
#include <cstring>
#include <set>
#include <string_view>

#include <zlib.h>

namespace recomp::update {
namespace {

constexpr uint32_t kEndMagic = 0x06054B50, kEntryMagic = 0x02014B50, kHeaderMagic = 0x04034B50;
constexpr size_t kEndSize = 22, kEntrySize = 46, kHeaderSize = 30;
constexpr size_t kLongestComment = 0xFFFF;
constexpr uint64_t kLargestDirectory = 16u << 20;
constexpr uint32_t kZip64 = 0xFFFFFFFF;
constexpr uint16_t kStored = 0, kDeflated = 8, kEncrypted = 1;

uint16_t Get16(const uint8_t* bytes) {
  return uint16_t(bytes[0] | bytes[1] << 8);
}

uint32_t Get32(const uint8_t* bytes) {
  return uint32_t(Get16(bytes)) | uint32_t(Get16(bytes + 2)) << 16;
}

bool IsSafePath(std::string_view path) {
  if (path.empty() || path.find_first_of(std::string_view("\\:\0", 3)) != std::string_view::npos)
    return false;
  while (true) {
    const size_t slash = path.find('/');
    const std::string_view part = path.substr(0, slash);
    if (part.empty() || part == "." || part == "..")
      return false;
    if (slash == std::string_view::npos)
      return true;
    path.remove_prefix(slash + 1);
  }
}

class Inflater {
 public:
  Inflater() { ready_ = inflateInit2(&stream_, -MAX_WBITS) == Z_OK; }
  ~Inflater() { inflateEnd(&stream_); }
  Inflater(const Inflater&) = delete;
  Inflater& operator=(const Inflater&) = delete;

  bool ready() const { return ready_; }
  z_stream& stream() { return stream_; }

 private:
  z_stream stream_{};
  bool ready_ = false;
};

}  // namespace

bool ZipArchive::Open(const std::filesystem::path& path) {
  file_ = File::OpenForReading(path);
  const uint64_t size = file_.is_open() ? file_.Size() : 0;
  if (size < kEndSize)
    return false;
  std::vector<uint8_t> tail(size_t(std::min<uint64_t>(size, kEndSize + kLongestComment)));
  if (!file_.ReadAt(size - tail.size(), tail.data(), tail.size()))
    return false;
  size_t end = tail.size() - kEndSize;
  while (Get32(&tail[end]) != kEndMagic) {
    if (end-- == 0)
      return false;
  }
  const size_t count = Get16(&tail[end + 10]);
  const uint64_t directory_size = Get32(&tail[end + 12]);
  const uint64_t directory_offset = Get32(&tail[end + 16]);
  if (directory_size > kLargestDirectory || directory_offset + directory_size > size)
    return false;
  std::vector<uint8_t> directory(static_cast<size_t>(directory_size));
  if (!file_.ReadAt(directory_offset, directory.data(), directory.size()))
    return false;

  entries_.clear();
  std::set<std::string> paths;
  size_t at = 0;
  for (size_t i = 0; i < count; ++i) {
    if (at + kEntrySize > directory.size() || Get32(&directory[at]) != kEntryMagic)
      return false;
    const uint8_t* entry = &directory[at];
    const size_t name_size = Get16(entry + 28);
    const size_t next = at + kEntrySize + name_size + Get16(entry + 30) + Get16(entry + 32);
    if (next > directory.size())
      return false;
    const uint16_t method = Get16(entry + 10);
    ZipEntry found{
        .path = std::string(reinterpret_cast<const char*>(entry + kEntrySize), name_size),
        .size = Get32(entry + 24),
        .packed_size = Get32(entry + 20),
        .header_offset = Get32(entry + 42),
        .checksum = Get32(entry + 16),
        .compressed = method == kDeflated};
    at = next;
    if (found.path.ends_with('/'))
      continue;
    if (!IsSafePath(found.path) || !paths.insert(found.path).second ||
        (method != kStored && method != kDeflated) || (Get16(entry + 8) & kEncrypted) != 0 ||
        found.size == kZip64 || found.packed_size == kZip64 || found.header_offset == kZip64 ||
        (!found.compressed && found.size != found.packed_size)) {
      return false;
    }
    entries_.push_back(std::move(found));
  }
  return !entries_.empty();
}

bool ZipArchive::Unpack(const ZipEntry& entry, std::vector<uint8_t>& buffer,
                        const Sink& sink) const {
  uint8_t header[kHeaderSize];
  if (!file_.ReadAt(entry.header_offset, header, sizeof header) || Get32(header) != kHeaderMagic)
    return false;
  uint64_t offset = entry.header_offset + kHeaderSize + Get16(header + 26) + Get16(header + 28);
  uint64_t packed_left = entry.packed_size, size_left = entry.size;
  uLong checksum = crc32(0, nullptr, 0);
  const auto deliver = [&](const uint8_t* data, size_t size) {
    if (size > size_left)
      return false;
    checksum = crc32(checksum, data, uInt(size));
    size_left -= size;
    return size == 0 || sink(data, size);
  };

  const size_t half = buffer.size() / 2;
  uint8_t* const packed = buffer.data();
  uint8_t* const plain = buffer.data() + half;
  Inflater inflater;
  if (!inflater.ready())
    return false;
  z_stream& stream = inflater.stream();
  bool finished = false;
  while (packed_left > 0 && !finished) {
    const size_t count = size_t(std::min<uint64_t>(packed_left, half));
    if (!file_.ReadAt(offset, packed, count))
      return false;
    offset += count;
    packed_left -= count;
    if (!entry.compressed) {
      if (!deliver(packed, count))
        return false;
      continue;
    }
    stream.next_in = packed;
    stream.avail_in = uInt(count);
    do {
      stream.next_out = plain;
      stream.avail_out = uInt(half);
      const int result = inflate(&stream, Z_NO_FLUSH);
      if (result != Z_OK && result != Z_STREAM_END && result != Z_BUF_ERROR)
        return false;
      if (!deliver(plain, half - stream.avail_out))
        return false;
      finished = result == Z_STREAM_END;
    } while (!finished && stream.avail_out == 0);
  }
  return size_left == 0 && packed_left == 0 && finished == entry.compressed &&
         uint32_t(checksum) == entry.checksum;
}

}  // namespace recomp::update
