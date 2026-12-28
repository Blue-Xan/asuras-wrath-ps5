// SPDX-License-Identifier: GPL-3.0-only
#include "common/file_io.h"
#include "crash_reporter.h"
#include "profiler.h"

#include <signal.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <thread>
#include <vector>

#include <pthread.h>

#include <rex/system/kernel_state.h>
#include <rex/system/util/object_table.h>
#include <rex/system/xthread.h>

extern "C" int pthread_getthreadid_np(void);
extern "C" uint64_t mantra_guest_swap_count(void);

namespace asura::profiler {
namespace {

using recomp::File;

constexpr int kSignal = SIGXFSZ;
constexpr auto kInterval = std::chrono::milliseconds(20);
constexpr size_t kCallers = 28;
constexpr uint32_t kMostSamples = 1u << 13;
constexpr uint64_t kLargestFile = 256u << 20;

struct Sample {
  uint32_t thread = 0;
  uint32_t frame = 0;
  uint64_t address = 0;
  uint64_t callers[kCallers] = {};
};

std::vector<Sample> samples(kMostSamples);
std::atomic<uint32_t> sample_count{0};

void OnSample(int, siginfo_t*, void* context) {
  const uint32_t index = sample_count.fetch_add(1, std::memory_order_relaxed);
  if (index >= kMostSamples)
    return;
  Sample& sample = samples[index];
  sample.thread = uint32_t(pthread_getthreadid_np());
  sample.frame = uint32_t(mantra_guest_swap_count());
  sample.address = crash_reporter::InterruptedCode(context, sample.callers, kCallers);
}

bool WriteSamples(File& file) {
  std::this_thread::sleep_for(kInterval);
  const uint32_t count = std::min(sample_count.load(), kMostSamples);
  const bool written = file.Write(samples.data(), count * sizeof(Sample));
  std::fill_n(samples.begin(), count, Sample{});
  sample_count = 0;
  return written && file.Flush();
}

}  // namespace

void Record(rex::system::KernelState* kernel, const std::filesystem::path& path,
            const std::atomic<bool>& stop) {
  struct sigaction action{};
  action.sa_sigaction = OnSample;
  action.sa_flags = SA_SIGINFO | SA_RESTART;
  sigemptyset(&action.sa_mask);
  sigaction(kSignal, &action, nullptr);

  File file = File::Create(path);
  const uint64_t anchor = reinterpret_cast<uint64_t>(&Record);
  bool usable = file.is_open() && file.Write(&anchor, sizeof anchor);
  while (usable && !stop && file.Size() < kLargestFile) {
    const auto threads = kernel->object_table()->GetObjectsByType<rex::system::XThread>();
    while (!stop && sample_count + threads.size() < kMostSamples) {
      for (const auto& thread : threads) {
        if (thread && thread->is_running() && thread->thread())
          pthread_kill(reinterpret_cast<pthread_t>(thread->thread()->native_handle()), kSignal);
      }
      std::this_thread::sleep_for(kInterval);
    }
    usable = WriteSamples(file);
  }
}

}  // namespace asura::profiler
