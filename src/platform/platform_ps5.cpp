// SPDX-License-Identifier: GPL-3.0-only
#include "mantra_renderer/render_scale.h"
#include "mantra_renderer/texture_replacement_file.h"
#include "mantra_renderer/texture_swap.h"
#include "platform.h"

#include <time.h>

#include <cstdlib>
#include <cstring>

#include <sys/types.h>
#include <unistd.h>

extern "C" uint64_t mantra_guest_swap_count(void);
extern "C" void mantra_set_trace_capture(int enabled);
extern "C" void mantra_set_device_lost_handler(void (*handler)(const char*));
extern "C" int mantra_log_fault_context(void);

namespace asura::platform {
namespace {
constexpr const char* kFilesDir = "/data/asura/user";
constexpr const char* kTitleExecutable = "/app0/eboot.bin";

struct LinkedSymbol {
  const char* name;
  void* address;
};

template <typename F>
void* Address(F* function) {
  return reinterpret_cast<void*>(function);
}

const LinkedSymbol kMantraSymbols[] = {
    {"mantra_guest_swap_count", Address(&mantra_guest_swap_count)},
    {"mantra_set_trace_capture", Address(&mantra_set_trace_capture)},
    {"mantra_set_device_lost_handler", Address(&mantra_set_device_lost_handler)},
    {"mantra_log_fault_context", Address(&mantra_log_fault_context)},
    {"mantra_set_render_scale", Address(&mantra_set_render_scale)},
    {"mantra_set_render_scale_xy", Address(&mantra_set_render_scale_xy)},
    {"mantra_set_upscaler", Address(&mantra_set_upscaler)},
    {"mantra_set_window_size", Address(&mantra_set_window_size)},
    {"mantra_frame_enlarges", Address(&mantra_frame_enlarges)},
    {"mantra_frame_enlarges_xy", Address(&mantra_frame_enlarges_xy)},
    {"mantra_set_integer_scaling", Address(&mantra_set_integer_scaling)},
    {"mantra_set_fxaa", Address(&mantra_set_fxaa)},
    {"mantra_set_widescreen", Address(&mantra_set_widescreen)},
    {"mantra_set_movie_sides", Address(&mantra_set_movie_sides)},
    {"mantra_show_framed", Address(&mantra_show_framed)},
    {"mantra_set_movie", Address(&mantra_set_movie)},
    {"mantra_set_presentation", Address(&mantra_set_presentation)},
    {"mantra_set_texture_swaps", Address(&mantra_set_texture_swaps)},
    {"mantra_enable_texture_swaps", Address(&mantra_enable_texture_swaps)},
    {"mantra_set_texture_replacements", Address(&mantra_set_texture_replacements)},
    {"mantra_set_interface_replacements", Address(&mantra_set_interface_replacements)},
};

}  // namespace

const char* TargetName() {
  return "PS5";
}

std::filesystem::path FilesDir() {
  if (const char* dir = std::getenv(kDataDirVariable); dir && *dir)
    return dir;
  return DefaultFilesDir();
}

std::filesystem::path DefaultFilesDir() {
  return kFilesDir;
}

std::filesystem::path CacheDir() {
  return FilesDir() / "cache";
}

std::filesystem::path LegacyCacheDir() {
  return {};
}

std::filesystem::path ExePath() {
  return kTitleExecutable;
}

std::filesystem::path LauncherDir() {
  return FilesDir();
}

std::vector<std::string> ExeArgs() {
  return {"asura_wrath"};
}

bool CanStartSelf() {
  return false;
}

void ReplaceProcess(const std::filesystem::path&, const std::vector<std::string>&) {}

void SetEnv(const char* name, const char* value) {
  if (value) {
    setenv(name, value, 1);
  } else {
    unsetenv(name);
  }
}

bool OpenPath(const std::string&) {
  return false;
}

bool IsWritable(const std::filesystem::path& dir) {
  return access(dir.c_str(), W_OK) == 0;
}

bool LinkFile(const std::filesystem::path& target, const std::filesystem::path& link,
              std::string* error) {
  std::error_code ec;
  std::filesystem::copy_file(target, link, std::filesystem::copy_options::overwrite_existing, ec);
  if (ec && error)
    *error = ec.message();
  return !ec;
}

void* LoadedLibrarySymbol(const char* library, const char* symbol) {
  if (!library || !symbol || std::strcmp(library, "rexgpu-mantra") != 0)
    return nullptr;
  for (const LinkedSymbol& entry : kMantraSymbols) {
    if (std::strcmp(entry.name, symbol) == 0)
      return entry.address;
  }
  return nullptr;
}

void LowerThreadPriority() {}
void LowerProcessPriority() {}

bool HostReadable(const void*, size_t) {
  return true;
}

bool CopyText(const std::string&, std::string* why) {
  if (why)
    *why = "no clipboard";
  return false;
}

uint64_t ThreadCpuNs() {
  timespec ts{};
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts) != 0)
    return 0;
  return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

std::vector<ThreadSample> SampleThreads() {
  return {};
}

uint64_t AvailableMemoryBytes() {
  return 0;
}

int ProcessId() {
  return int(getpid());
}

bool ProcessAlive(int pid) {
  return pid > 0 && pid == ProcessId();
}

SystemSummary GetSystemSummary() {
  SystemSummary s;
  s.os = "PlayStation 5";
  s.cpu = "AMD Zen 2";
  return s;
}

Process::~Process() = default;

bool Process::Start(const std::filesystem::path&, const std::vector<std::string>&, bool,
                    std::string* error) {
  if (error)
    *error = "a PS5 title cannot start other programs";
  return false;
}

long Process::Read(char*, size_t) {
  return 0;
}
void Process::Terminate() {}
void Process::Kill() {}
std::optional<ExitStatus> Process::TryWait() {
  return std::nullopt;
}
ExitStatus Process::Wait() {
  return {};
}

}  // namespace asura::platform
