// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace recomp::update {

class TlsStream {
 public:
  enum class Status { kOk, kClosed, kStopped, kFailed, kNotTrusted };

  explicit TlsStream(std::function<bool()> stopped);
  ~TlsStream();

  Status Connect(const std::string& host, const std::string& port);
  Status Write(const std::string& text);
  Status Read(uint8_t* data, size_t capacity, size_t* received);

 private:
  struct Session;

  Status OpenSocket(const std::string& host, const std::string& port);
  Status WaitFor(short events);
  template <typename Operation>
  Status Repeat(const Operation& operation, int* result);

  std::function<bool()> stopped_;
  std::unique_ptr<Session> session_;
  int socket_ = -1;
};

}  // namespace recomp::update
