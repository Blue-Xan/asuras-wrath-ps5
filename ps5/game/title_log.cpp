// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "title_log.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <mutex>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <spdlog/sinks/base_sink.h>

#ifdef ASURA_DEVELOPER_BUILD
#include "developer_tools.h"
#endif

namespace asura::title_log {
namespace {

constexpr const char* kFolder = "/data/asura";
constexpr const char* kLogFile = "/data/asura/asura.log";
constexpr const char* kPreviousLogFile = "/data/asura/asura.prev.log";

int g_file = -1;
int g_viewer = -1;

class Sink final : public spdlog::sinks::base_sink<std::mutex> {
 protected:
  void sink_it_(const spdlog::details::log_msg& message) override {
    spdlog::memory_buf_t text;
    formatter_->format(message, text);
    Write(text.data(), text.size());
  }
  void flush_() override {}
};

}  // namespace

void Open() {
  mkdir(kFolder, 0777);
  rename(kLogFile, kPreviousLogFile);
  g_file = open(kLogFile, O_WRONLY | O_CREAT | O_TRUNC, 0666);
#ifdef ASURA_DEVELOPER_BUILD
  g_viewer = developer::WaitForLogViewer();
#endif
}

void Write(const char* text, size_t size) {
  for (const int output : {g_file, g_viewer}) {
    if (output >= 0)
      (void)!write(output, text, size);
  }
}

void Line(const char* format, ...) {
  char text[512];
  va_list arguments;
  va_start(arguments, format);
  const int length = std::vsnprintf(text, sizeof text - 1, format, arguments);
  va_end(arguments);
  if (length < 0)
    return;
  const size_t size = std::min(size_t(length), sizeof text - 2);
  text[size] = '\n';
  Write(text, size + 1);
}

void RedirectStandardError() {
  FILE* stream = fdopen(g_viewer >= 0 ? g_viewer : g_file, "w");
  if (!stream)
    return;
  setvbuf(stream, nullptr, _IOLBF, 0);
  stderr = stream;
}

std::shared_ptr<spdlog::sinks::sink> MakeSink() {
  return std::make_shared<Sink>();
}

}  // namespace asura::title_log
