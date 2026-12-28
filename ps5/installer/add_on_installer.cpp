// SPDX-License-Identifier: GPL-3.0-only
#include "common/add_on_package.h"
#include "common/content_paths.h"
#include "common/install_protocol.h"
#include "installers.h"
#include "stfs_package.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>

namespace asura::install {
namespace {

using namespace recomp;
using namespace recomp::install;

constexpr size_t kPackageNameLength = 42;
constexpr const char* kDamaged = "The add-on package is damaged. Copy it to the console again.";

bool CopyChecked(InstallJob& job, StfsPackage& package, const PackageFile& source, File& file,
                 std::vector<uint8_t>& buffer) {
  constexpr size_t kBlockSize = StfsPackage::kBlockSize;
  uint32_t block = source.first_block;
  for (uint64_t done = 0; done < source.size && !job.stopped();) {
    size_t filled = 0;
    while (filled + kBlockSize <= buffer.size() && done + filled < source.size) {
      if (!package.ReadBlock(block, &buffer[filled]) || !package.NextBlock(block, &block)) {
        job.Fail(kDamaged);
        return false;
      }
      filled += kBlockSize;
    }
    const size_t count = size_t(std::min<uint64_t>(filled, source.size - done));
    if (!file.Write(buffer.data(), count))
      return false;
    done += count;
    job.AddDone(count);
  }
  return true;
}

class ContentHeader {
 public:
  ContentHeader(const std::string& package, const std::u16string& display_name) {
    constexpr size_t kDisplayNameAt = 0x008, kLongestDisplayName = 127;
    constexpr size_t kPackageNameAt = 0x108, kTitleIdAt = 0x140, kLicenseAt = 0x148;
    constexpr uint32_t kDevice = 1, kMarketplaceContent = 2, kAllLicenses = 0xFFFFFFFF;
    Put32(0, kDevice);
    Put32(4, kMarketplaceContent);
    for (size_t i = 0; i < std::min(display_name.size(), kLongestDisplayName); ++i) {
      bytes_[kDisplayNameAt + 2 * i] = uint8_t(display_name[i] >> 8);
      bytes_[kDisplayNameAt + 2 * i + 1] = uint8_t(display_name[i]);
    }
    std::memcpy(&bytes_[kPackageNameAt], package.data(), kPackageNameLength);
    Put32(kTitleIdAt, kTitleId);
    Put32(kLicenseAt, kAllLicenses);
  }

  bool Save(const std::filesystem::path& path) const {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    return ReplaceFile(path, bytes_.data(), bytes_.size());
  }

 private:
  void Put32(size_t at, uint32_t value) {
    for (size_t i = 0; i < 4; ++i)
      bytes_[at + i] = uint8_t(value >> (24 - 8 * i));
  }

  std::array<uint8_t, 0x14C> bytes_{};
};

}  // namespace

void InstallAddOn(InstallJob& job) {
  const std::filesystem::path source = job.Path(job::kPackage), user = job.Path(job::kUserFolder);
  const std::string name = AddOnPackageName(source, kTitleId);
  if (!user.is_absolute())
    return job.Fail("The install could not be started. Try again.");
  if (name.empty())
    return job.Fail("This file is not an add-on for this game.");

  StfsPackage package;
  std::string problem;
  if (!package.Open(source, kTitleId, &problem))
    return job.Fail(problem);

  std::vector<CopyTask> tasks;
  for (const PackageFile& file : package.files()) {
    tasks.push_back(
        {file.path, file.size, [&](InstallJob& current, File& out, std::vector<uint8_t>& buffer) {
           return CopyChecked(current, package, file, out, buffer);
         }});
  }

  const std::filesystem::path staging = user / "add_on_staging";
  const std::filesystem::path target = AddOnPath(user, name);
  std::error_code error;
  std::filesystem::create_directories(staging, error);
  std::filesystem::create_directories(target.parent_path(), error);
  if (CopyFiles(job, staging / name, std::move(tasks))) {
    if (!ContentHeader(name, package.display_name()).Save(AddOnHeaderPath(user, name))) {
      job.Fail("The console could not finish writing a file. Is its storage full?");
    } else {
      ReplaceFolder(job, staging / name, target, staging / (name + ".old"));
    }
  }
  RemoveFolder(staging);
}

}  // namespace asura::install
