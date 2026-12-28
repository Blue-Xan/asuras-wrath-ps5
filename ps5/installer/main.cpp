// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "installers.h"
#include "update/updates.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace {

using namespace recomp::install;

class InstallLock {
 public:
  explicit InstallLock(const std::filesystem::path& path)
      : descriptor_(open(path.c_str(), O_RDWR | O_CREAT, 0666)) {}
  ~InstallLock() {
    if (descriptor_ >= 0)
      close(descriptor_);
  }

  bool Acquire(std::chrono::seconds patience) const {
    const auto deadline = std::chrono::steady_clock::now() + patience;
    while (flock(descriptor_, LOCK_EX | LOCK_NB) != 0) {
      if (std::chrono::steady_clock::now() > deadline)
        return false;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return true;
  }

 private:
  int descriptor_;
};

}  // namespace

int main(int argc, char** argv) {
  const std::filesystem::path folder = argc > 1 ? argv[1] : RECOMP_JOB_FOLDER;
  recomp::update::AnswerUpdateRequest(folder);
  const InstallLock lock(folder / kLockFile);
  if (!lock.Acquire(std::chrono::seconds(8)))
    return 1;
  InstallJob job(folder);
  if (!job.valid() || job.reported())
    return 1;
  const std::string wanted = job.Value(job::kTask);
  if (wanted == task::kDownloadUpdate) {
    job.Run(recomp::update::DownloadUpdate);
  } else if (wanted == task::kApplyUpdate) {
    job.Run(recomp::update::ApplyUpdate);
  } else if (wanted == task::kRemoveUpdate) {
    job.Run(recomp::update::RemoveUpdate);
  } else if (!job.Value(job::kDeleteCount).empty()) {
    job.Run(asura::install::DeleteSources);
  } else if (!job.Value(job::kPackage).empty()) {
    job.Run(asura::install::InstallAddOn);
  } else {
    job.Run(asura::install::InstallGame);
  }
  return job.succeeded() ? 0 : 1;
}
