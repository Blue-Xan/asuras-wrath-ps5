// SPDX-License-Identifier: GPL-3.0-only
#include "notification.h"

#include <cstdio>

#ifdef __PROSPERO__
namespace {

struct NotificationRequest {
  char header[45];
  char message[3075];
};

}  // namespace

extern "C" int sceKernelSendNotificationRequest(int device, void* request, size_t size,
                                                int blocking);
#endif

namespace recomp::update {

void Notify(const std::string& message) {
#ifdef __PROSPERO__
  static NotificationRequest request;
  std::snprintf(request.message, sizeof request.message, "%s", message.c_str());
  sceKernelSendNotificationRequest(0, &request, sizeof request, 0);
#else
  std::printf("%s\n", message.c_str());
#endif
}

}  // namespace recomp::update
