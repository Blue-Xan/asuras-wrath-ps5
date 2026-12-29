// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "install_pack.h"
#include "pack_list.h"

namespace recomp::textures {

using install::InstallJob;
namespace fs = std::filesystem;

constexpr auto kDamaged = "The texture data did not match the list. Try again.";
constexpr auto kStorage =
    "Could not save the textures. The PS5 keeps about 86 GB of its storage for itself. Free some "
    "space, then resume from Content.";

struct Location {
  std::string address;
  fs::path usb;

  bool ReadList(InstallJob& job, std::string& text);
};

struct Range {
  const Part* part;
  size_t first, end;
  uint64_t start, limit;
  fs::path path;
  uint64_t overlap = 0;

  uint64_t size() const { return limit - start; }
  bool whole() const { return !start && limit == part->bytes; }
};

std::string Digest(const void* data, size_t length);
std::string FileDigest(const fs::path& path, InstallJob& job, uint64_t start = 0, uint64_t length = 0);
// True after a power cut left an empty, blank or partly written texture.
bool DamagedTexture(const fs::path& path, InstallJob& job);
void InstallRanges(const Location& source, const std::vector<Range>& work, const fs::path& folder,
                   int parallel, size_t slots, InstallJob& job);

}  // namespace recomp::textures
