// SPDX-License-Identifier: GPL-3.0-only
#include "common/content_paths.h"
#include "common/file_io.h"
#include "save_backup.h"

#include <fstream>
#include <string>

#include <rex/logging.h>

namespace asura {
namespace fs = std::filesystem;
namespace {

constexpr const char* kSaveName = "SAVEDATA.DAT";
constexpr const char* kOriginName = "origin.txt";

std::optional<fs::file_time_type> LastWrite(const fs::path& save) {
  std::optional<fs::file_time_type> latest;
  std::error_code error;
  for (fs::recursive_directory_iterator it(save, error), end; !error && it != end;
       it.increment(error)) {
    std::error_code ignored;
    if (!it->is_regular_file(ignored))
      continue;
    const auto time = it->last_write_time(ignored);
    if (!ignored && (!latest || time > *latest))
      latest = time;
  }
  return latest;
}

bool ReplaceSave(const fs::path& from, const fs::path& to, const fs::path& scratch) {
  const fs::path incoming = scratch / "incoming", outgoing = scratch / "outgoing";
  if (!recomp::RemoveTree(incoming) || !recomp::RemoveTree(outgoing) ||
      !recomp::CopyTree(from, incoming)) {
    REXLOG_ERROR("the save could not be copied to {}", incoming.string());
    recomp::RemoveTree(incoming);
    return false;
  }
  std::error_code error;
  fs::create_directories(to.parent_path(), error);
  const bool had_target = fs::exists(to, error);
  error.clear();
  if (had_target)
    fs::rename(to, outgoing, error);
  if (!error)
    fs::rename(incoming, to, error);
  if (error) {
    REXLOG_ERROR("the save could not be put at {}: {}", to.string(), error.message());
    std::error_code ignored;
    if (had_target && !fs::exists(to, ignored))
      fs::rename(outgoing, to, ignored);
    return false;
  }
  recomp::FlushPath(to.parent_path());
  recomp::RemoveTree(outgoing);
  return true;
}

}  // namespace

SaveBackup::SaveBackup(fs::path user_folder)
    : user_folder_(std::move(user_folder)), folder_(user_folder_ / "save_backup") {}

fs::path SaveBackup::CurrentSave() const {
  std::error_code error;
  for (fs::directory_iterator it(user_folder_, error), end; !error && it != end;
       it.increment(error)) {
    const fs::path save = it->path() / kTitleFolder / kSavedGameFolder / kSaveName;
    std::error_code ignored;
    if (fs::is_directory(save, ignored))
      return save;
  }
  return {};
}

fs::path SaveBackup::RestoreTarget() const {
  std::ifstream in(folder_ / kOriginName);
  std::string origin;
  std::getline(in, origin);
  return origin.empty() ? CurrentSave() : user_folder_ / origin;
}

std::optional<SaveBackup::Time> SaveBackup::SavedAt() const {
  return LastWrite(CurrentSave());
}

std::optional<SaveBackup::Time> SaveBackup::BackedUpAt() const {
  return LastWrite(folder_ / kSaveName);
}

bool SaveBackup::BackUp() const {
  const fs::path save = CurrentSave();
  if (save.empty())
    return false;
  std::error_code error;
  fs::create_directories(folder_, error);
  const std::string origin = save.lexically_relative(user_folder_).string();
  return !error && ReplaceSave(save, folder_ / kSaveName, folder_) &&
         recomp::ReplaceFile(folder_ / kOriginName, origin.data(), origin.size());
}

bool SaveBackup::Restore() const {
  const fs::path target = RestoreTarget();
  return !target.empty() && ReplaceSave(folder_ / kSaveName, target, folder_);
}

}  // namespace asura
