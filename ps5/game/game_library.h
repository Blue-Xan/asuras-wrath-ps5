// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace asura {

struct GameFolders {
  std::filesystem::path install;
  std::filesystem::path game;
  std::filesystem::path user;
  std::filesystem::path cache;

  std::filesystem::path executable() const { return game / "default.xex"; }
};

struct AddOn {
  const char* package;
  const char* name;
  const char* description;
};
const std::vector<AddOn>& AddOns();

struct InstallSource {
  std::filesystem::path path;
  std::string name;
  uint64_t size = 0;
  const AddOn* add_on = nullptr;
};

class GameLibrary {
 public:
  explicit GameLibrary(GameFolders folders) : folders_(std::move(folders)) {}

  const GameFolders& folders() const { return folders_; }
  bool HasGame() const;

  bool HasTitleUpdate() const;
  bool HasAddOn(const AddOn& add_on) const;
  struct DiscImageSearch {
    std::filesystem::path usable;
    std::string problem;
  };
  DiscImageSearch FindDiscImage();
  std::filesystem::path FindPackage(const AddOn& add_on);

  std::vector<InstallSource> ReadyToInstall();
  bool IsInstalled(const InstallSource& source) const;

 private:
  struct FileCheck {
    uintmax_t size = 0;
    std::filesystem::file_time_type modified{};
    bool disc_image = false;
    std::string problem;
    std::string package;
  };
  const FileCheck& Check(const std::filesystem::directory_entry& file);

  GameFolders folders_;
  std::map<std::filesystem::path, FileCheck> checked_files_;
};

}  // namespace asura
