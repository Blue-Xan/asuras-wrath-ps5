// SPDX-License-Identifier: GPL-3.0-only
#include "common/disc_image.h"
#include "common/install_protocol.h"
#include "common/sha1.h"
#include "installers.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <unordered_map>

namespace asura::install {
namespace {

using namespace recomp;
using namespace recomp::install;

constexpr const char* kWrongGame =
    "This disc image is not the World release of the game, or parts of it are missing.";

struct ExpectedFile {
  std::string sha1;
  uint64_t size = 0;
};
using ExpectedFiles = std::unordered_map<std::string, ExpectedFile>;

std::string LowerCase(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char letter) { return char(std::tolower(letter)); });
  return text;
}

ExpectedFiles ReadReference(const std::filesystem::path& path) {
  constexpr size_t kSha1Length = 40;
  ExpectedFiles files;
  std::ifstream in(path);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    const size_t size_at = line.find(' ');
    if (line.starts_with('#') || size_at != kSha1Length)
      continue;
    const size_t path_at = line.find(' ', size_at + 1);
    if (path_at == std::string::npos)
      continue;
    files[LowerCase(line.substr(path_at + 1))] = {
        line.substr(0, kSha1Length), std::strtoull(line.c_str() + size_at, nullptr, 10)};
  }
  return files;
}

bool CopyChecked(InstallJob& job, const DiscImage& disc, const DiscFile& source,
                 const ExpectedFile& expected, File& file, std::vector<uint8_t>& buffer) {
  Sha1 sha1;
  for (uint64_t done = 0; done < source.size && !job.stopped();) {
    const size_t count = size_t(std::min<uint64_t>(buffer.size(), source.size - done));
    if (!disc.Read(source.offset + done, buffer.data(), count)) {
      job.Fail("The disc image can't be read. Copy it to the console again.");
      return false;
    }
    if (!file.Write(buffer.data(), count))
      return false;
    sha1.Update(buffer.data(), count);
    done += count;
    job.AddDone(count);
  }
  if (!job.stopped() && ToHex(sha1.Finish()) != expected.sha1) {
    job.Fail("The disc image is damaged: " + source.path +
             " is not as it should be. Copy the image to the console again.");
    return false;
  }
  return true;
}

}  // namespace

void InstallGame(InstallJob& job) {
  const std::filesystem::path target = job.Path(job::kGameFolder);
  if (!target.is_absolute() || !target.has_filename()) {
    return job.Fail("The install could not be started. Try again.");
  }
  const ExpectedFiles expected = ReadReference(job.Path(job::kReference));
  if (expected.empty())
    return job.Fail("The list of the game's files can't be read.");

  DiscImage disc;
  std::string problem;
  if (!disc.Open(job.Path(job::kDiscImage), &problem))
    return job.Fail(problem);

  std::vector<CopyTask> tasks;
  for (const DiscFile& file : disc.files()) {
    const auto found = expected.find(LowerCase(file.path));
    if (found == expected.end())
      continue;
    const ExpectedFile& reference = found->second;
    if (reference.size != file.size)
      return job.Fail(kWrongGame);
    tasks.push_back(
        {file.path, file.size, [&](InstallJob& current, File& out, std::vector<uint8_t>& buffer) {
           return CopyChecked(current, disc, file, reference, out, buffer);
         }});
  }
  if (tasks.size() != expected.size())
    return job.Fail(kWrongGame);

  std::filesystem::path staged = target, retired = target;
  staged += ".part";
  retired += ".old";
  if (CopyFiles(job, staged, std::move(tasks)))
    ReplaceFolder(job, staged, target, retired);
}

}  // namespace asura::install
