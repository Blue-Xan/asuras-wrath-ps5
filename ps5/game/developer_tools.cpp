// SPDX-License-Identifier: GPL-3.0-only
// From holdmysocks/mcla-recomp (GPL-3.0), modified
#include "crash_reporter.h"
#include "developer_tools.h"
#include "platform/platform.h"
#include "profiler.h"
#include "title_log.h"

#include <signal.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>

#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xthread.h>
#include <rex/thread.h>

extern "C" uint64_t mantra_guest_swap_count(void);
namespace rex::arch {
uint64_t Ps5FaultCount();
}
namespace rex::ui::vulkan {
uint64_t Ps5PresentCount();
}

namespace asura::developer {
namespace {

constexpr uint16_t kLogPort = 9099;
constexpr int kViewerTimeoutMs = 90 * 1000;
constexpr int kDumpSignal = SIGXCPU;
constexpr int kStatsIntervalSeconds = 5;
constexpr int kDumpSeconds[] = {10, 15};

using Counters = std::array<uint64_t, 4>;

Counters ReadCounters() {
  return {mantra_guest_swap_count(), rex::ui::vulkan::Ps5PresentCount(),
          rex::memory::Ps5ProtectCallCount(), rex::arch::Ps5FaultCount()};
}

void LogRates(int second, const Counters& before, const Counters& now) {
  const auto rate = [&](size_t i) { return double(now[i] - before[i]) / kStatsIntervalSeconds; };
  title_log::Line(
      "STATS %d s: %.1f game frames/s, %.1f presents/s, %.0f protection changes/s, "
      "%.0f faults/s",
      second, rate(0), rate(1), rate(2), rate(3));
}

void OnDumpSignal(int, siginfo_t*, void* context) {
  crash_reporter::WriteThreadState(context);
}

void DumpThreads(rex::system::KernelState* kernel) {
  struct sigaction action{};
  action.sa_sigaction = OnDumpSignal;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  sigemptyset(&action.sa_mask);
  sigaction(kDumpSignal, &action, nullptr);
  title_log::Line("THREAD DUMP");
  for (const auto& thread : kernel->object_table()->GetObjectsByType<rex::system::XThread>()) {
    if (!thread || !thread->thread())
      continue;
    title_log::Line(" thread '%s' id %u", thread->name().c_str(), unsigned(thread->thread_id()));
    pthread_kill(reinterpret_cast<pthread_t>(thread->thread()->native_handle()), kDumpSignal);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }
  title_log::Line("THREAD DUMP ends");
}

int Number(const char* name) {
  const char* value = std::getenv(name);
  return value ? std::atoi(value) : 0;
}

}  // namespace

int WaitForLogViewer() {
  const int listener = socket(AF_INET, SOCK_STREAM, 0);
  if (listener < 0)
    return -1;
  const int enable = 1;
  setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &enable, sizeof enable);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(kLogPort);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  int viewer = -1;
  pollfd waiting{listener, POLLIN, 0};
  if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0 &&
      listen(listener, 1) == 0 && poll(&waiting, 1, kViewerTimeoutMs) > 0) {
    viewer = accept(listener, nullptr, nullptr);
  }
  close(listener);
  if (viewer >= 0)
    setsockopt(viewer, IPPROTO_TCP, TCP_NODELAY, &enable, sizeof enable);
  return viewer;
}

void EnableFrameCaptures(const std::filesystem::path& folder) {
  std::error_code error;
  std::filesystem::create_directories(folder, error);
  platform::SetEnv("MANTRA_TRACE_DIR", folder.c_str());
  platform::SetEnv("MANTRA_TRACE_TRIGGER", (folder / "trigger").c_str());
  platform::SetEnv("MANTRA_TRACE_CAPTURE", "1");
  platform::SetEnv("MANTRA_GPU_PROFILE", "pass");
}

void ReadEnvironmentFile(const std::filesystem::path& file) {
  std::ifstream in(file);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const size_t equals = line.find('=');
    if (equals == std::string::npos || line[0] == '#')
      continue;
    const std::string name = line.substr(0, equals), value = line.substr(equals + 1);
    if (!name.starts_with("ASURA_") && !name.starts_with("MANTRA_"))
      continue;
    platform::SetEnv(name.c_str(), value.c_str());
    title_log::Line("env.txt: %s=%s", name.c_str(), value.c_str());
  }
}

bool Flag(const char* name) {
  return Number(name) != 0;
}

void MonitorGame(rex::system::KernelState* kernel, const std::atomic<bool>& game_ended,
                 std::function<void()> stop_game) {
  const int run_seconds = Number("ASURA_RUN_SECONDS");
  std::jthread recorder;
  if (Flag("ASURA_PROFILE")) {
    recorder = std::jthread(
        [&] { profiler::Record(kernel, "/data/asura/captures/profile.bin", game_ended); });
  }
  Counters before = ReadCounters();
  for (int second = 1; !game_ended; ++second) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    if (second % kStatsIntervalSeconds == 0) {
      const Counters now = ReadCounters();
      LogRates(second, before, now);
      before = now;
    }
    if (std::find(std::begin(kDumpSeconds), std::end(kDumpSeconds), second) !=
        std::end(kDumpSeconds)) {
      DumpThreads(kernel);
    }
    if (run_seconds > 0 && second >= run_seconds)
      return stop_game();
  }
}

}  // namespace asura::developer
