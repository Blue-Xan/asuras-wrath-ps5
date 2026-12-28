// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <filesystem>
#include <optional>

namespace asura {

class SaveBackup {
 public:
  explicit SaveBackup(std::filesystem::path user_folder);

  using Time = std::filesystem::file_time_type;
  std::optional<Time> SavedAt() const;
  std::optional<Time> BackedUpAt() const;

  bool BackUp() const;
  bool Restore() const;

 private:
  std::filesystem::path CurrentSave() const;
  std::filesystem::path RestoreTarget() const;

  std::filesystem::path user_folder_;
  std::filesystem::path folder_;
};

}  // namespace asura
