// SPDX-License-Identifier: GPL-3.0-only
#include "file_io.h"

#include <cerrno>
#include <fstream>
#include <iterator>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace recomp {

File& File::operator=(File&& other) noexcept {
  if (this != &other) {
    Close();
    descriptor_ = std::exchange(other.descriptor_, -1);
  }
  return *this;
}

File::~File() {
  Close();
}

File File::OpenForReading(const std::filesystem::path& path) {
  return File(open(path.c_str(), O_RDONLY));
}

File File::Create(const std::filesystem::path& path) {
  return File(open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666));
}

bool File::ReadAt(uint64_t offset, void* data, size_t size) const {
  auto* bytes = static_cast<uint8_t*>(data);
  while (size > 0) {
    const ssize_t count = pread(descriptor_, bytes, size, off_t(offset));
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0)
      return false;
    bytes += count;
    offset += uint64_t(count);
    size -= size_t(count);
  }
  return true;
}

bool File::Write(const void* data, size_t size) {
  auto* bytes = static_cast<const uint8_t*>(data);
  while (size > 0) {
    const ssize_t count = write(descriptor_, bytes, size);
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0)
      return false;
    bytes += count;
    size -= size_t(count);
  }
  return true;
}

bool File::Flush() {
  return fsync(descriptor_) == 0;
}

uint64_t File::Size() const {
  struct stat info{};
  return fstat(descriptor_, &info) == 0 ? uint64_t(info.st_size) : 0;
}

bool File::Close() {
  if (descriptor_ < 0)
    return true;
  return close(std::exchange(descriptor_, -1)) == 0;
}

std::vector<uint8_t> ReadWholeFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

bool FlushPath(const std::filesystem::path& path) {
  File file = File::OpenForReading(path);
  return file.is_open() && file.Flush();
}

bool ReplaceFile(const std::filesystem::path& path, const void* data, size_t size,
                 Durability durability) {
  std::filesystem::path temporary = path;
  temporary += ".part";
  File file = File::Create(temporary);
  if (!file.is_open())
    return false;
  const bool written =
      file.Write(data, size) && (durability == Durability::kBestEffort || file.Flush());
  std::error_code error;
  if (!file.Close() || !written) {
    std::filesystem::remove(temporary, error);
    return false;
  }
  std::filesystem::rename(temporary, path, error);
  return !error;
}

}  // namespace recomp
