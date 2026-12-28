// SPDX-License-Identifier: GPL-3.0-only
#include "common/add_on_package.h"
#include "common/content_paths.h"
#include "common/disc_image.h"
#include "game_library.h"

#include <algorithm>
#include <functional>

#include <strings.h>

namespace asura {
namespace fs = std::filesystem;
namespace {

constexpr uint64_t kWorldReleaseExecutableSize = 19644416;
constexpr int kSearchDepth = 4;

void ForEachFile(const fs::path& folder,
                 const std::function<bool(const fs::directory_entry&)>& visit) {
  std::error_code error;
  for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end;
       it.increment(error)) {
    if (it.depth() >= kSearchDepth)
      it.disable_recursion_pending();
    std::error_code ignored;
    if (it->is_regular_file(ignored) && !visit(*it))
      return;
  }
}

}  // namespace

const std::vector<AddOn>& AddOns() {
  static const std::vector<AddOn> add_ons = {
      {"981ED33639F0A6275BA34BDD2E3D276C16F94A6D43", "Lost Episode 1",
       "At Last, Someone Angrier Than Me. Asura meets Ryu."},
      {"F56F8734F04D89EAB07E9003A7F48DE046DA57B743", "Lost Episode 2",
       "The Strongest vs. The Angriest. Asura meets Akuma."},
      {"8A6811EC2255FE171FAF9E4372B23B1B0581E4CA43", "Episode 11.5",
       "An extra episode between Episodes 11 and 12."},
      {"E2AFB00ED67E4B55C63F8DA33C0F8783F88E29B843", "Episode 15.5",
       "An extra episode between Episodes 15 and 16."},
      {"78E95E38A274CA2033EB0517828152A3038C11C943", "Part IV: Nirvana",
       "Episodes 19 to 22, with the true ending."},
  };
  return add_ons;
}

bool GameLibrary::HasGame() const {
  std::error_code error;
  return fs::file_size(folders_.executable(), error) == kWorldReleaseExecutableSize && !error;
}

bool GameLibrary::HasTitleUpdate() const {
  std::error_code error;
  return fs::exists(folders_.game / "default.xexp", error);
}

bool GameLibrary::HasAddOn(const AddOn& add_on) const {
  std::error_code error;
  return fs::is_directory(AddOnPath(folders_.user, add_on.package), error) &&
         fs::is_regular_file(AddOnHeaderPath(folders_.user, add_on.package), error);
}

fs::path GameLibrary::FindPackage(const AddOn& add_on) {
  fs::path package;
  ForEachFile(folders_.install, [&](const fs::directory_entry& file) {
    if (Check(file).package == add_on.package)
      package = file.path();
    return package.empty();
  });
  return package;
}

GameLibrary::DiscImageSearch GameLibrary::FindDiscImage() {
  DiscImageSearch search;
  ForEachFile(folders_.install, [&](const fs::directory_entry& file) {
    const FileCheck& check = Check(file);
    if (check.disc_image && check.problem.empty()) {
      search = {file.path(), ""};
      return false;
    }
    if (!check.problem.empty())
      search.problem = file.path().filename().string() + ": " + check.problem;
    return true;
  });
  return search;
}

std::vector<InstallSource> GameLibrary::ReadyToInstall() {
  std::vector<InstallSource> sources;
  const auto add = [&](const fs::path& path, const char* name, const AddOn* add_on) {
    std::error_code error;
    const uintmax_t size = path.empty() ? 0 : fs::file_size(path, error);
    if (!path.empty() && !error)
      sources.push_back({path, name, size, add_on});
  };
  if (!HasGame())
    add(FindDiscImage().usable, "Asura's Wrath", nullptr);
  if (!HasGame() && sources.empty())
    return sources;
  for (const AddOn& add_on : AddOns()) {
    if (!HasAddOn(add_on))
      add(FindPackage(add_on), add_on.name, &add_on);
  }
  return sources;
}

bool GameLibrary::IsInstalled(const InstallSource& source) const {
  return source.add_on ? HasAddOn(*source.add_on) : HasGame();
}

const GameLibrary::FileCheck& GameLibrary::Check(const fs::directory_entry& file) {
  constexpr uintmax_t kSmallestSource = 1u << 20;
  std::error_code error;
  const uintmax_t size = file.file_size(error);
  const auto modified = file.last_write_time(error);
  const auto [known, added] = checked_files_.try_emplace(file.path());
  FileCheck& check = known->second;
  if (!added && check.size == size && check.modified == modified)
    return check;
  check = {.size = size, .modified = modified};
  const bool named_iso = strcasecmp(file.path().extension().c_str(), ".iso") == 0;
  if (size >= kSmallestSource)
    check.package = recomp::AddOnPackageName(file.path(), kTitleId);
  if (!check.package.empty() || (size < kSmallestSource && !named_iso))
    return check;

  recomp::DiscImage disc;
  std::string problem;
  check.disc_image = disc.Open(file.path(), &problem);
  if (!check.disc_image) {
    check.problem = named_iso ? problem : "";
    return check;
  }
  const recomp::DiscFile* executable = disc.Find("default.xex");
  if (!executable || executable->size != kWorldReleaseExecutableSize)
    check.problem = "This is not the World release of Asura's Wrath.";
  return check;
}

}  // namespace asura
