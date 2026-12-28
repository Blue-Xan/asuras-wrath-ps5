// SPDX-License-Identifier: GPL-3.0-only
#include "common/install_protocol.h"
#include "common/version.h"
#include "https_client.h"
#include "title_folder.h"
#include "updates.h"
#include "zip_archive.h"

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <utility>

#include <mbedtls/sha256.h>

namespace recomp::update {
namespace fs = std::filesystem;
namespace keys = install::update;
using install::InstallJob;
namespace {

constexpr const char* kDamaged = "The download is damaged. Try again.";
constexpr const char* kStorageFull =
    "The update could not be saved. Is the console's storage full? The PS5 keeps about 80 GB of "
    "its storage for itself.";

class Sha256 {
 public:
  Sha256() {
    mbedtls_sha256_init(&context_);
    mbedtls_sha256_starts(&context_, 0);
  }
  ~Sha256() { mbedtls_sha256_free(&context_); }
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;

  void Restart() { mbedtls_sha256_starts(&context_, 0); }
  void Add(const uint8_t* data, size_t size) { mbedtls_sha256_update(&context_, data, size); }
  std::string Finish() {
    constexpr const char* kDigits = "0123456789abcdef";
    uint8_t digest[32];
    mbedtls_sha256_finish(&context_, digest);
    std::string text;
    for (const uint8_t byte : digest) {
      text += kDigits[byte >> 4];
      text += kDigits[byte & 15];
    }
    return text;
  }

 private:
  mbedtls_sha256_context context_;
};

class Download {
 public:
  Download(InstallJob& job, fs::path path, uint64_t size)
      : job_(job), path_(std::move(path)), size_(size) {}

  bool Run(const std::string& address, const std::string& sha256);

 private:
  bool Restart();
  bool Receive(const uint8_t* data, size_t bytes);
  void PauseBeforeRetry() const;

  InstallJob& job_;
  fs::path path_;
  uint64_t size_;
  File file_;
  Sha256 sha256_;
  uint64_t done_ = 0;
};

bool Download::Restart() {
  file_ = File::Create(path_);
  sha256_.Restart();
  done_ = 0;
  job_.SetDone(0);
  if (!file_.is_open())
    job_.Fail(kStorageFull);
  return file_.is_open();
}

bool Download::Receive(const uint8_t* data, size_t bytes) {
  if (bytes > size_ - done_) {
    job_.Fail(kDamaged);
    return false;
  }
  if (!file_.Write(data, bytes)) {
    job_.Fail(kStorageFull);
    return false;
  }
  sha256_.Add(data, bytes);
  done_ += bytes;
  job_.AddDone(bytes);
  return true;
}

void Download::PauseBeforeRetry() const {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
  while (!job_.stopped() && std::chrono::steady_clock::now() < end)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
}

bool Download::Run(const std::string& address, const std::string& sha256) {
  constexpr int kMostFailuresInARow = 10;
  if (!Restart())
    return false;
  for (int failures = 0; done_ < size_ && !job_.stopped();) {
    const uint64_t before = done_;
    Transfer transfer;
    transfer.address = address;
    transfer.first_byte = done_;
    transfer.stopped = [this] { return job_.stopped(); };
    transfer.begin = [this](const Response& response) {
      return response.first_byte == done_ || Restart();
    };
    transfer.receive = [this](const uint8_t* data, size_t size) { return Receive(data, size); };
    const Outcome outcome = Fetch(transfer);
    if (outcome == Outcome::kNotTrusted) {
      job_.Fail("GitHub's certificate was not accepted. Check the console's date and time.");
    } else if (outcome == Outcome::kRefused) {
      job_.Fail("GitHub did not offer the update. Try again later.");
    }
    if (job_.stopped() || done_ == size_)
      break;
    failures = done_ > before ? 1 : failures + 1;
    if (failures >= kMostFailuresInARow)
      job_.Fail("The connection was lost. Check the console's internet connection and try again.");
    PauseBeforeRetry();
  }
  const bool saved = file_.Close();
  if (job_.stopped())
    return false;
  if (!saved)
    job_.Fail(kStorageFull);
  else if (sha256_.Finish() != sha256)
    job_.Fail(kDamaged);
  return !job_.stopped();
}

std::string InsideTopFolder(const std::string& path) {
  const size_t slash = path.find('/');
  return slash == std::string::npos ? std::string() : path.substr(slash + 1);
}

std::string TitleId(const fs::path& title) {
  constexpr const char* kKey = "\"titleId\"";
  const std::vector<uint8_t> bytes = ReadWholeFile(title / "sce_sys/param.json");
  const std::string text(bytes.begin(), bytes.end());
  const size_t key = text.find(kKey);
  const size_t begin = key == std::string::npos ? key : text.find('"', text.find(':', key));
  const size_t end = begin == std::string::npos ? begin : text.find('"', begin + 1);
  return end == std::string::npos ? std::string() : text.substr(begin + 1, end - begin - 1);
}

bool Unpack(InstallJob& job, const fs::path& archive, const fs::path& folder,
            const fs::path& file_list) {
  ZipArchive zip;
  if (!zip.Open(archive)) {
    job.Fail(kDamaged);
    return false;
  }
  const std::string top =
      zip.entries().front().path.substr(0, zip.entries().front().path.find('/') + 1);
  std::vector<install::CopyTask> tasks;
  std::string names;
  uint64_t total = 0;
  for (const ZipEntry& entry : zip.entries()) {
    const std::string name = InsideTopFolder(entry.path);
    if (name.empty() || !entry.path.starts_with(top)) {
      job.Fail(kDamaged);
      return false;
    }
    names += name + '\n';
    total += entry.size;
    tasks.push_back(
        {name, entry.size, [&](InstallJob& current, File& out, std::vector<uint8_t>& buffer) {
           bool written = true;
           const bool whole = zip.Unpack(entry, buffer, [&](const uint8_t* data, size_t size) {
             written = out.Write(data, size);
             current.AddDone(size);
             return written && !current.stopped();
           });
           if (!whole && written && !current.stopped())
             current.Fail(kDamaged);
           return whole;
         }});
  }
  job.StartStage("Unpacking version " + ReadableVersion(job.Value(keys::kVersion)), total);
  if (!install::CopyFiles(job, folder, std::move(tasks)))
    return false;
  const char* const needed[] = {"eboot.bin", "sce_sys/param.json", "payloads/recomp-installer.elf"};
  std::error_code error;
  for (const char* name : needed) {
    if (!fs::is_regular_file(folder / name, error)) {
      job.Fail(kDamaged);
      return false;
    }
  }
  if (!ReplaceFile(file_list, names.data(), names.size())) {
    job.Fail(kStorageFull);
    return false;
  }
  return true;
}

}  // namespace

fs::path UpdateFolder(const InstallJob& job) {
  return job.folder().parent_path() / keys::kFolder;
}

void DownloadUpdate(InstallJob& job) {
  const fs::path title = FindTitleFolder(job.Value(install::job::kTitleMarker));
  if (title.empty()) {
    return job.Fail(
        "This version can't be updated from inside, because the folder it runs from was not "
        "found. Download the new version from GitHub and copy it over this one.");
  }
  const fs::path folder = UpdateFolder(job);
  if (TextValue(ReadKeyValues(folder / keys::kStageFile), keys::kStage) == keys::kApplying)
    return job.Fail("An earlier update has to be finished first. Close and open the game.");
  const std::string version = job.Value(keys::kVersion);
  const uint64_t size = std::strtoull(job.Value(keys::kSize).c_str(), nullptr, 10);
  std::error_code error;
  install::RemoveFolder(folder);
  fs::create_directories(folder, error);
  job.StartStage("Downloading version " + ReadableVersion(version), size);
  if (!IsVersion(version) || size == 0)
    job.Fail("The update could not be started. Try again.");

  const fs::path archive = folder / "download.zip";
  const bool ready =
      !job.stopped() && install::HasFreeSpace(job, folder, size) &&
      Download(job, archive, size).Run(job.Value(keys::kAddress), job.Value(keys::kSha256)) &&
      Unpack(job, archive, folder / "new", folder / "files");
  fs::remove(archive, error);
  if (ready && TitleId(folder / "new") != TitleId(title)) {
    job.Fail(
        "This copy has another title ID, so it can't be updated from inside. Update it the way "
        "you installed it.");
  }
  if (ready && !job.stopped() &&
      !WriteKeyValues(folder / keys::kStageFile,
                      {{keys::kStage, keys::kReady}, {keys::kVersion, version}})) {
    job.Fail(kStorageFull);
  }
  if (job.stopped())
    install::RemoveFolder(folder);
}

void RemoveUpdate(InstallJob& job) {
  const fs::path folder = UpdateFolder(job);
  std::error_code error;
  install::RemoveFolder(folder);
  if (fs::exists(folder, error))
    job.Fail("The files of the old version could not be deleted.");
}

}  // namespace recomp::update
