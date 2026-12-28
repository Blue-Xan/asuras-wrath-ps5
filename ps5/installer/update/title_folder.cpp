// SPDX-License-Identifier: GPL-3.0-only
#include "common/file_io.h"
#include "common/install_protocol.h"
#include "title_folder.h"

#include <cstdlib>
#include <memory>
#include <vector>

#include <sys/param.h>
#ifdef __FreeBSD__
#include <sys/mount.h>
#endif

namespace recomp::update {
namespace fs = std::filesystem;
namespace {

std::vector<fs::path> UsualParents() {
#ifdef RECOMP_TITLE_PARENT
  return {RECOMP_TITLE_PARENT};
#else
  std::vector<fs::path> drives = {"/data", "/mnt/ext0", "/mnt/ext1"};
  for (int i = 0; i < 8; ++i)
    drives.push_back("/mnt/usb" + std::to_string(i));
  std::vector<fs::path> parents;
  for (const fs::path& drive : drives) {
    parents.push_back(drive / "homebrew");
    parents.push_back(drive / "etaHEN/games");
    parents.push_back(drive / "games");
  }
  return parents;
#endif
}

std::vector<fs::path> MountedFolders() {
  std::vector<fs::path> folders;
#ifdef __FreeBSD__
  struct statfs* mounts = nullptr;
  const int count = getmntinfo(&mounts, MNT_WAIT);
  const std::unique_ptr<struct statfs, void (*)(void*)> owner(mounts, std::free);
  for (int i = 0; i < count; ++i) {
    if (mounts[i].f_mntfromname[0] == '/')
      folders.emplace_back(mounts[i].f_mntfromname);
  }
#endif
  return folders;
}

bool HasMarker(const fs::path& folder, const std::string& marker) {
  const std::vector<uint8_t> found = ReadWholeFile(folder / install::update::kMarkerFile);
  return std::string(found.begin(), found.end()) == marker;
}

}  // namespace

fs::path FindTitleFolder(const std::string& marker) {
  if (marker.empty())
    return {};
  std::error_code error;
  for (const fs::path& parent : UsualParents()) {
    fs::directory_iterator folders(parent, error);
    for (; !error && folders != fs::directory_iterator(); folders.increment(error)) {
      if (HasMarker(folders->path(), marker))
        return folders->path();
    }
  }
  for (const fs::path& folder : MountedFolders()) {
    if (HasMarker(folder, marker))
      return folder;
  }
  return {};
}

}  // namespace recomp::update
