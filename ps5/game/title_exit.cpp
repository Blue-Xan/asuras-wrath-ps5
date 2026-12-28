// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "title_exit.h"
#include "title_log.h"

#include <chrono>
#include <cstdio>
#include <thread>

#include <unistd.h>

#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xfile.h>

namespace {

struct NotificationRequest {
  char header[45];
  char message[3075];
};

}  // namespace

extern "C" int sceSystemServiceLoadExec(const char* path, char* const argv[]);
extern "C" int sceKernelSendNotificationRequest(int device, void* request, size_t size,
                                                int blocking);

namespace asura {
namespace {

bool IsSaving(rex::system::KernelState* kernel) {
  constexpr uint32_t kGenericWrite = 0x40000000, kGenericAll = 0x10000000;
  constexpr uint32_t kWriteData = 0x2, kAppendData = 0x4;
  constexpr uint32_t kAnyWrite = kGenericWrite | kGenericAll | kWriteData | kAppendData;
  for (const auto& file : kernel->object_table()->GetObjectsByType<rex::system::XFile>()) {
    if (file && (file->file_access() & kAnyWrite) != 0 &&
        file->device()->mount_path().starts_with("\\Device\\Content\\")) {
      return true;
    }
  }
  return false;
}

}  // namespace

void WaitForSaves(rex::system::KernelState* kernel) {
  constexpr auto kLongestWait = std::chrono::seconds(10);
  const auto deadline = std::chrono::steady_clock::now() + kLongestWait;
  while (IsSaving(kernel) && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

void LeaveTitle(const char* reason) {
  constexpr auto kTimeForSystemToEndTitle = std::chrono::seconds(15);
  title_log::Line("leaving: %s", reason);
  rex::FlushLogging();
  const int result = sceSystemServiceLoadExec("exit", nullptr);
  if (result == 0)
    std::this_thread::sleep_for(kTimeForSystemToEndTitle);
  title_log::Line("the system did not end the title (0x%08X)", unsigned(result));
  _exit(1);
}

void LeaveTitleWithNotice(const char* reason, const char* notice) {
  static NotificationRequest request;
  std::snprintf(request.message, sizeof(request.message), "%s", notice);
  sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
  LeaveTitle(reason);
}

}  // namespace asura
