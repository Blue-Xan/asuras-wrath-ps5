// SPDX-License-Identifier: GPL-3.0-only
#include "file_io.h"

#include <algorithm>
#include <cerrno>
#include <fstream>
#include <iterator>
#include <string>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <dirent.h>

namespace recomp {
namespace {

std::vector<std::string> NamesIn(const std::filesystem::path& folder) {
  std::vector<std::string> names;
  if (DIR* stream = opendir(folder.c_str())) {
    while (const dirent* entry = readdir(stream)) {
      const std::string name = entry->d_name;
      if (name != "." && name != "..")
        names.push_back(name);
    }
    closedir(stream);
  }
  return names;
}

bool CopyFileDurably(const std::filesystem::path& from, const std::filesystem::path& to) {
  constexpr uint64_t kPieceSize = 4u << 20;
  std::filesystem::path partial = to;
  partial += ".part";
  const File source = File::OpenForReading(from);
  File copy = File::Create(partial);
  if (!source.is_open() || !copy.is_open())
    return false;
  const uint64_t size = source.Size();
  std::vector<uint8_t> piece(size_t(std::min(size, kPieceSize)));
  bool copied = true;
  for (uint64_t done = 0; copied && done < size;) {
    const size_t count = size_t(std::min<uint64_t>(size - done, piece.size()));
    copied = source.ReadAt(done, piece.data(), count) && copy.Write(piece.data(), count);
    done += count;
  }
  copied = copied && copy.Flush();
  std::error_code error;
  if (copy.Close() && copied)
    std::filesystem::rename(partial, to, error);
  if (!copied || error) {
    std::filesystem::remove(partial, error);
    return false;
  }
  const File finished = File::OpenForReading(to);
  return finished.is_open() && finished.Size() == size;
}

}  // namespace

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

File File::OpenForAppending(const std::filesystem::path& path) {
  return File(open(path.c_str(), O_WRONLY | O_APPEND | O_NOFOLLOW));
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

bool RemoveTree(const std::filesystem::path& path) {
  const int descriptor = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW);
  if (descriptor < 0) {
    if (errno == ENOENT)
      return true;
    return unlink(path.c_str()) == 0 || errno == ENOENT;
  }
  close(descriptor);
  bool removed = true;
  for (const std::string& name : NamesIn(path))
    removed = RemoveTree(path / name) && removed;
  return rmdir(path.c_str()) == 0 && removed;
}

bool CopyTree(const std::filesystem::path& from, const std::filesystem::path& to) {
  std::error_code error;
  if (std::filesystem::is_directory(from, error)) {
    std::filesystem::create_directories(to, error);
    bool copied = std::filesystem::is_directory(to, error);
    for (const std::string& name : NamesIn(from))
      copied = copied && CopyTree(from / name, to / name);
    return copied && FlushPath(to);
  }
  return CopyFileDurably(from, to);
}

// A full drive refuses new files, but a small file can still change its contents.
static bool Overwrite(const std::filesystem::path& path, const void* data, size_t size) {
  const int descriptor = open(path.c_str(), O_WRONLY | O_NOFOLLOW);
  if (descriptor < 0)
    return false;
  const bool written = pwrite(descriptor, data, size, 0) == ssize_t(size) &&
                       ftruncate(descriptor, off_t(size)) == 0;
  return close(descriptor) == 0 && written;
}

bool ReplaceFile(const std::filesystem::path& path, const void* data, size_t size,
                 Durability durability) {
  const bool overwrite = durability == Durability::kBestEffort;
  std::filesystem::path temporary = path;
  temporary += ".part";
  File file = File::Create(temporary);
  if (!file.is_open())
    return overwrite && Overwrite(path, data, size);
  const bool written =
      file.Write(data, size) && (durability == Durability::kBestEffort || file.Flush());
  std::error_code error;
  if (!file.Close() || !written) {
    std::filesystem::remove(temporary, error);
    return overwrite && Overwrite(path, data, size);
  }
  std::filesystem::rename(temporary, path, error);
  return !error;
}

}  // namespace recomp
