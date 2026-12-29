// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "common/file_io.h"
#include "common/key_value_file.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <system_error>
#include <vector>

namespace recomp::install {

class InstallJob {
 public:
  explicit InstallJob(std::filesystem::path folder);

  bool valid() const { return !id_.empty(); }
  bool reported() const;
  const std::filesystem::path& folder() const { return folder_; }
  std::string Value(const char* key) const { return TextValue(values_, key); }
  std::filesystem::path Path(const char* key) const { return Value(key); }

  void Run(const std::function<void(InstallJob&)>& install);

  bool stopped() const { return failed_ || cancelled_; }
  bool succeeded() const { return !stopped(); }
  void Fail(const std::string& problem);
  void StartStage(const std::string& title, uint64_t bytes);
  void SetTotal(uint64_t bytes) { bytes_total_ = bytes; }
  void SetDone(uint64_t bytes) { bytes_done_ = bytes; }
  void AddDone(uint64_t bytes) { bytes_done_ += bytes; }
  // Counts as progress, but not for the speed: from an earlier, stopped job.
  void AddSaved(uint64_t bytes) {
    bytes_saved_ += bytes;
    bytes_done_ += bytes;
  }
  void Rename(const std::string& title);
  bool BeginFinishing();

 private:
  void ReportUntilFinished();
  bool CancelRequested() const;
  const char* StateName() const;
  std::string Problem();
  std::string Title();

  std::filesystem::path folder_;
  KeyValues values_;
  std::string id_;
  std::atomic<uint64_t> bytes_done_{0};
  std::atomic<uint64_t> bytes_saved_{0};
  std::atomic<uint64_t> bytes_total_{0};
  std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
  std::atomic<double> copy_seconds_{0};
  std::atomic<bool> finishing_{false};
  std::atomic<bool> finished_{false};
  std::atomic<bool> failed_{false};
  std::atomic<bool> cancelled_{false};
  std::mutex mutex_;
  std::string problem_;
  std::string title_;
};

struct CopyTask {
  std::string path;
  uint64_t size = 0;
  std::function<bool(InstallJob&, File&, std::vector<uint8_t>& buffer)> write;
};

void RemoveFolder(const std::filesystem::path& folder);
bool HasFreeSpace(InstallJob& job, const std::filesystem::path& folder, uint64_t bytes);
void RenameWhenFree(const std::filesystem::path& from, const std::filesystem::path& to,
                    std::error_code& error);
bool CopyFiles(InstallJob& job, const std::filesystem::path& folder, std::vector<CopyTask> tasks);
bool ReplaceFolder(InstallJob& job, const std::filesystem::path& staged,
                   const std::filesystem::path& target, const std::filesystem::path& retired);

}  // namespace recomp::install
