// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "installers.h"

#include <string>
#include <system_error>

namespace asura::install {
namespace fs = std::filesystem;

void DeleteSources(recomp::install::InstallJob& job) {
  namespace keys = recomp::install::job;
  std::string kept;
  const int count = std::atoi(job.Value(keys::kDeleteCount).c_str());
  for (int i = 0; i < count; ++i) {
    const fs::path source = job.Path((keys::kDeletePrefix + std::to_string(i)).c_str());
    const fs::path within = source.lexically_relative(job.folder());
    std::error_code error;
    const bool ours = source.is_absolute() && source == source.lexically_normal() &&
                      !within.empty() && *within.begin() != ".." && *within.begin() != ".";
    if (!ours || !fs::is_regular_file(fs::symlink_status(source, error)) ||
        !fs::remove(source, error) || error) {
      kept += "\n" + source.filename().string();
    }
  }
  if (!kept.empty())
    job.Fail("These files could not be deleted:" + kept);
}

}  // namespace asura::install
