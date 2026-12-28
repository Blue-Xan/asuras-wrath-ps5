// SPDX-License-Identifier: GPL-3.0-only
#include "common/file_io.h"
#include "payload_loader.h"

#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <rex/logging.h>

namespace asura {
namespace {

constexpr uint16_t kElfLoaderPort = 9021;
constexpr time_t kSendTimeoutSeconds = 4;

bool SendAll(int loader_socket, const std::vector<uint8_t>& data) {
  for (size_t sent = 0; sent < data.size();) {
    const ssize_t count = send(loader_socket, &data[sent], data.size() - sent, 0);
    if (count <= 0)
      return false;
    sent += size_t(count);
  }
  return true;
}

}  // namespace

bool SendToElfLoader(const std::filesystem::path& payload) {
  const std::vector<uint8_t> elf = recomp::ReadWholeFile(payload);
  if (elf.empty()) {
    REXLOG_ERROR("{} is missing", payload.string());
    return false;
  }
  const int loader_socket = socket(AF_INET, SOCK_STREAM, 0);
  if (loader_socket < 0)
    return false;
  const timeval send_timeout{kSendTimeoutSeconds, 0};
  setsockopt(loader_socket, SOL_SOCKET, SO_SNDTIMEO, &send_timeout, sizeof send_timeout);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(kElfLoaderPort);
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const bool accepted =
      connect(loader_socket, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 &&
      SendAll(loader_socket, elf);
  close(loader_socket);
  if (!accepted)
    REXLOG_ERROR("the ELF loader on port {} did not take the helper", kElfLoaderPort);
  return accepted;
}

}  // namespace asura
