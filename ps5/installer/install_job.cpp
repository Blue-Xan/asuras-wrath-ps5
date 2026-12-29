// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "install_job.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <optional>
#include <set>
#include <thread>
#include <utility>

namespace recomp::install {
namespace fs = std::filesystem;
namespace {

using Clock = std::chrono::steady_clock;

constexpr int kLargeFileWorkers = 3;
constexpr int kSmallFileWorkers = 3;
constexpr size_t kBufferSize = 4u << 20;
constexpr uint64_t kSpareSpace = 2ull << 30;
constexpr auto kReportInterval = std::chrono::milliseconds(200);
constexpr const char* kWriteProblem =
    "The console's storage is full, or a file could not be written. The PS5 keeps about 86 GB of "
    "its storage for itself. Delete something you don't need and try again.";

class SpeedMeter {
 public:
  uint64_t Update(uint64_t bytes_done) {
    constexpr auto kWindow = std::chrono::seconds(4);
    const auto now = Clock::now();
    if (!samples_.empty() && bytes_done < samples_.back().second)
      samples_.clear();
    samples_.emplace_back(now, bytes_done);
    while (samples_.size() > 2 && now - samples_.front().first > kWindow)
      samples_.pop_front();
    const std::chrono::duration<double> elapsed = now - samples_.front().first;
    if (elapsed < kReportInterval)
      return 0;
    return uint64_t(double(bytes_done - samples_.front().second) / elapsed.count());
  }

 private:
  std::deque<std::pair<Clock::time_point, uint64_t>> samples_;
};

class TaskRange {
 public:
  explicit TaskRange(size_t count) : end_(count) {}

  std::optional<size_t> TakeFirst() {
    std::lock_guard lock(mutex_);
    return begin_ < end_ ? std::optional(begin_++) : std::nullopt;
  }
  std::optional<size_t> TakeLast() {
    std::lock_guard lock(mutex_);
    return begin_ < end_ ? std::optional(--end_) : std::nullopt;
  }

 private:
  std::mutex mutex_;
  size_t begin_ = 0;
  size_t end_;
};

template <typename Function>
void RunLargestAndSmallest(InstallJob& job, size_t count, const Function& function) {
  TaskRange range(count);
  const auto work = [&](std::optional<size_t> (TaskRange::*take)()) {
    while (!job.stopped()) {
      const std::optional<size_t> index = (range.*take)();
      if (!index)
        return;
      function(*index);
    }
  };
  std::vector<std::thread> workers;
  for (int i = 0; i < kLargeFileWorkers; ++i)
    workers.emplace_back(work, &TaskRange::TakeFirst);
  for (int i = 0; i < kSmallFileWorkers; ++i)
    workers.emplace_back(work, &TaskRange::TakeLast);
  for (std::thread& worker : workers)
    worker.join();
}

}  // namespace

bool HasFreeSpace(InstallJob& job, const fs::path& folder, uint64_t bytes) {
  std::error_code error;
  const auto space = fs::space(folder, error);
  if (error || space.available >= bytes + kSpareSpace)
    return true;
  char text[120];
  std::snprintf(text, sizeof text, "Not enough free space: %.1f GB is needed.",
                double(bytes + kSpareSpace) / 1e9);
  job.Fail(text);
  return false;
}

InstallJob::InstallJob(fs::path folder)
    : folder_(std::move(folder)),
      values_(ReadKeyValues(folder_ / kJobFile)),
      id_(TextValue(values_, job::kId)),
      title_(TextValue(values_, job::kTitle)) {}

bool InstallJob::reported() const {
  return TextValue(ReadKeyValues(folder_ / kStatusFile), status::kId) == id_;
}

void InstallJob::StartStage(const std::string& title, uint64_t bytes) {
  std::lock_guard lock(mutex_);
  title_ = title;
  bytes_done_ = 0;
  bytes_saved_ = 0;
  bytes_total_ = bytes;
  started_ = Clock::now();
}

void InstallJob::Run(const std::function<void(InstallJob&)>& install) {
  std::thread reporter([this] { ReportUntilFinished(); });
  install(*this);
  finished_ = true;
  reporter.join();
}

void InstallJob::Fail(const std::string& problem) {
  std::lock_guard lock(mutex_);
  if (problem_.empty())
    problem_ = problem;
  failed_ = true;
}

void InstallJob::Rename(const std::string& title) {
  std::lock_guard lock(mutex_);
  title_ = title;
}

bool InstallJob::BeginFinishing() {
  copy_seconds_ = std::chrono::duration<double>(Clock::now() - started_).count();
  finishing_ = true;
  return !stopped();
}

std::string InstallJob::Problem() {
  std::lock_guard lock(mutex_);
  return problem_;
}

std::string InstallJob::Title() {
  std::lock_guard lock(mutex_);
  return title_;
}

bool InstallJob::CancelRequested() const {
  return TextValue(ReadKeyValues(folder_ / kCancelFile), job::kId) == id_;
}

const char* InstallJob::StateName() const {
  if (!finished_)
    return finishing_ ? state::kFinishing : state::kCopying;
  if (failed_)
    return state::kFailed;
  return cancelled_ ? state::kCancelled : state::kDone;
}

void InstallJob::ReportUntilFinished() {
  SpeedMeter speed;
  auto last_try = Clock::time_point::max();
  for (uint64_t heartbeat = 1;; ++heartbeat) {
    const bool last_report = finished_;
    if (last_report && last_try == Clock::time_point::max()) {
      last_try = Clock::now() + std::chrono::seconds(10);
    } else if (last_report) {
      std::this_thread::sleep_for(kReportInterval);
    }
    const uint64_t saved = bytes_saved_, done = std::max(saved, bytes_done_.load());
    uint64_t bytes_per_second = speed.Update(done - saved);
    if (finishing_)
      bytes_per_second = uint64_t(double(done - saved) / copy_seconds_);
    const bool written =
        WriteKeyValues(folder_ / kStatusFile,
                       {{status::kId, id_},
                        {status::kTitle, Title()},
                        {status::kState, StateName()},
                        {status::kHeartbeat, std::to_string(heartbeat)},
                        {status::kBytesDone, std::to_string(done)},
                        {status::kBytesTotal, std::to_string(bytes_total_.load())},
                        {status::kBytesPerSecond, std::to_string(bytes_per_second)},
                        {status::kProblem, Problem()}},
                       Durability::kBestEffort);
    if (last_report && (written || Clock::now() > last_try))
      return;
    if (last_report)
      continue;
    if (!finishing_ && CancelRequested())
      cancelled_ = true;
    std::this_thread::sleep_for(kReportInterval);
  }
}

void RemoveFolder(const fs::path& folder) {
  constexpr auto kLongestWait = std::chrono::seconds(10);
  constexpr auto kPause = std::chrono::milliseconds(100);
  const auto deadline = Clock::now() + kLongestWait;
  while (!RemoveTree(folder) && Clock::now() < deadline)
    std::this_thread::sleep_for(kPause);
}

bool CopyFiles(InstallJob& job, const fs::path& folder, std::vector<CopyTask> tasks) {
  std::error_code error;
  RemoveFolder(folder);
  uint64_t total = 0;
  for (const CopyTask& task : tasks)
    total += task.size;
  if (!HasFreeSpace(job, folder.parent_path(), total))
    return false;
  job.SetTotal(total);

  std::set<fs::path> folders{folder};
  for (const CopyTask& task : tasks)
    folders.insert((folder / task.path).parent_path());
  for (const fs::path& path : folders)
    fs::create_directories(path, error);

  std::sort(tasks.begin(), tasks.end(),
            [](const CopyTask& a, const CopyTask& b) { return a.size > b.size; });
  RunLargestAndSmallest(job, tasks.size(), [&](size_t index) {
    thread_local std::vector<uint8_t> buffer(kBufferSize);
    const CopyTask& task = tasks[index];
    File file = File::Create(folder / task.path);
    const bool written = file.is_open() && task.write(job, file, buffer);
    if ((!written || !file.Close()) && !job.stopped())
      job.Fail(kWriteProblem);
  });

  if (job.stopped() || !job.BeginFinishing()) {
    RemoveFolder(folder);
    return false;
  }
  RunLargestAndSmallest(job, tasks.size(), [&](size_t index) {
    if (!FlushPath(folder / tasks[index].path))
      job.Fail(kWriteProblem);
  });
  for (const fs::path& path : folders)
    FlushPath(path);
  if (job.stopped())
    RemoveFolder(folder);
  return !job.stopped();
}

void RenameWhenFree(const fs::path& from, const fs::path& to, std::error_code& error) {
  constexpr auto kLongestWait = std::chrono::seconds(20);
  constexpr auto kPause = std::chrono::milliseconds(100);
  const auto deadline = std::chrono::steady_clock::now() + kLongestWait;
  fs::rename(from, to, error);
  while (error == std::errc::device_or_resource_busy &&
         std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(kPause);
    fs::rename(from, to, error);
  }
}

bool ReplaceFolder(InstallJob& job, const fs::path& staged, const fs::path& target,
                   const fs::path& retired) {
  std::error_code error;
  RemoveFolder(retired);
  const bool had_target = fs::exists(target, error);
  if (had_target)
    RenameWhenFree(target, retired, error);
  if (!error)
    RenameWhenFree(staged, target, error);
  if (error) {
    std::error_code ignored;
    if (had_target && !fs::exists(target, ignored))
      RenameWhenFree(retired, target, ignored);
    RemoveFolder(staged);
    job.Fail("The finished copy could not be put in place: " + error.message());
    return false;
  }
  FlushPath(target.parent_path());
  RemoveFolder(retired);
  return true;
}

}  // namespace recomp::install
