// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "installers.h"
#include "update/updates.h"
#include "textures/install_pack.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <exception>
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

// A helper that dies cannot answer the game any more. It leaves the reason.
int g_reason = -1;

void Leave(const char* text) {
  if (g_reason >= 0 && write(g_reason, text, std::char_traits<char>::length(text)) > 0)
    fsync(g_reason);
}

void OnSignal(int number) {
  char text[] = "signal 00\n";
  text[7] = char('0' + number / 10 % 10);
  text[8] = char('0' + number % 10);
  Leave(text);
  signal(number, SIG_DFL);
  raise(number);
}

void OnTerminate() {
  try {
    if (const auto problem = std::current_exception())
      std::rethrow_exception(problem);
  } catch (const std::exception& problem) {
    Leave(problem.what());
    Leave("\n");
  } catch (...) {
    Leave("unknown exception\n");
  }
  std::abort();
}

void ReportCrashes(const std::filesystem::path& file) {
  g_reason = open(file.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0666);
  std::set_terminate(OnTerminate);
  for (const int number : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT})
    signal(number, OnSignal);
  signal(SIGPIPE, SIG_IGN);
}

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
  ReportCrashes(folder / "helper_error");
  const std::string wanted = job.Value(job::kTask);
  if (wanted == "install_textures") {
    job.Run(recomp::textures::Install);
  } else if (wanted == "remove_textures") {
    job.Run(recomp::textures::Remove);
  } else if (wanted == task::kDownloadUpdate) {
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
