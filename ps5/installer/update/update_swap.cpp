// SPDX-License-Identifier: GPL-3.0-only
#include "common/display_request.h"
#include "common/install_protocol.h"
#include "common/version.h"
#include "notification.h"
#include "title_folder.h"
#include "updates.h"

#include <signal.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <fstream>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace recomp::update {
namespace fs = std::filesystem;
namespace keys = install::update;
using install::InstallJob;
namespace {

constexpr const char* kExecutable = "eboot.bin";
constexpr const char* kSystemFolder = "sce_sys";

bool WaitForTitleToClose(int process) {
  constexpr auto kLongestWait = std::chrono::seconds(60);
  constexpr auto kTimeToUnmount = std::chrono::seconds(1);
  const auto deadline = std::chrono::steady_clock::now() + kLongestWait;
  while (kill(process, 0) == 0 || errno != ESRCH) {
    if (std::chrono::steady_clock::now() > deadline)
      return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  std::this_thread::sleep_for(kTimeToUnmount);
  return true;
}

bool Move(const fs::path& from, const fs::path& to) {
  std::error_code error;
  fs::create_directories(to.parent_path(), error);
  install::RenameWhenFree(from, to, error);
  if (!error)
    return true;
  return error == std::errc::cross_device_link && CopyTree(from, to) && RemoveTree(from);
}

bool KeepCopy(const fs::path& from, const fs::path& to) {
  std::error_code error;
  fs::create_directories(to.parent_path(), error);
  return CopyTree(from, to);
}

std::vector<fs::path> FilesIn(const fs::path& folder) {
  std::vector<fs::path> files;
  std::error_code error;
  fs::recursive_directory_iterator entries(folder, error);
  for (; !error && entries != fs::recursive_directory_iterator(); entries.increment(error)) {
    if (entries->is_regular_file(error))
      files.push_back(entries->path().lexically_relative(folder));
  }
  return files;
}

class Swap {
 public:
  Swap(fs::path update, fs::path title)
      : new_(update / "new"),
        previous_(update / "previous"),
        list_(update / "files"),
        title_(std::move(title)) {}

  bool Run() const { return PutNewFilesInPlace() && RetireOldFiles(); }
  bool Undo() const;

 private:
  bool PutNewFilesInPlace() const;
  bool RetireOldFiles() const;

  fs::path new_;
  fs::path previous_;
  fs::path list_;
  fs::path title_;
};

bool Swap::PutNewFilesInPlace() const {
  std::vector<fs::path> files = FilesIn(new_);
  std::stable_partition(files.begin(), files.end(),
                        [](const fs::path& file) { return file != kExecutable; });
  std::error_code error;
  for (const fs::path& file : files) {
    if (fs::exists(title_ / file, error) && !KeepCopy(title_ / file, previous_ / file))
      return false;
    if (!Move(new_ / file, title_ / file))
      return false;
  }
  return true;
}

bool Swap::RetireOldFiles() const {
  std::set<fs::path> wanted, folders;
  std::ifstream list(list_);
  for (std::string line; std::getline(list, line);) {
    const fs::path file = line;
    wanted.insert(file);
    if (file.has_parent_path() && *file.begin() != kSystemFolder)
      folders.insert(*file.begin());
  }
  if (wanted.empty())
    return false;
  for (const fs::path& folder : folders) {
    for (const fs::path& name : FilesIn(title_ / folder)) {
      const fs::path file = folder / name;
      if (!wanted.contains(file) && !Move(title_ / file, previous_ / file))
        return false;
    }
  }
  return true;
}

bool Swap::Undo() const {
  bool restored = true;
  for (const fs::path& file : FilesIn(previous_))
    restored = Move(previous_ / file, title_ / file) && restored;
  return restored;
}

void FlushFolders(const fs::path& folder) {
  std::error_code error;
  fs::recursive_directory_iterator entries(folder, error);
  for (; !error && entries != fs::recursive_directory_iterator(); entries.increment(error)) {
    if (entries->is_directory(error))
      FlushPath(entries->path());
  }
  FlushPath(folder);
}

}  // namespace

void ApplyUpdate(InstallJob& job) {
  const fs::path update = UpdateFolder(job);
  const fs::path title = FindTitleFolder(job.Value(install::job::kTitleMarker));
  KeyValues stage = ReadKeyValues(update / keys::kStageFile);
  const std::string state = TextValue(stage, keys::kStage);
  const std::string version = ReadableVersion(TextValue(stage, keys::kVersion));
  const int process = std::atoi(job.Value(install::job::kTitleProcess).c_str());
  if (title.empty() || process <= 0 || (state != keys::kReady && state != keys::kApplying))
    return job.Fail("The update could not be started. Download it again.");
  if (!WaitForTitleToClose(process)) {
    Notify("The update was not installed because the game did not close.");
    return job.Fail("The game did not close.");
  }

  RequestHighRefresh(update / "new" / kSystemFolder / "param.json",
                     job.Value(install::job::kHighRefresh) == "1");
  stage[keys::kStage] = keys::kApplying;
  const Swap swap(update, title);
  if (!WriteKeyValues(update / keys::kStageFile, stage) || !swap.Run()) {
    if (swap.Undo()) {
      install::RemoveFolder(update);
      Notify("The update could not be put in place. You still have the version you had.");
    } else {
      Notify("The update failed. Copy the new version from GitHub over the old one.");
    }
    return job.Fail("The update could not be put in place.");
  }
  std::error_code error;
  fs::remove(title / keys::kMarkerFile, error);
  FlushFolders(title);
  stage[keys::kStage] = keys::kApplied;
  WriteKeyValues(update / keys::kStageFile, stage);
  Notify("Version " + version + " is installed. You can start the game again.");
}

}  // namespace recomp::update
