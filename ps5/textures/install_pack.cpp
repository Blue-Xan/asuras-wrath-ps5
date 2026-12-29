// SPDX-License-Identifier: GPL-3.0-only
#include "transfer.h"

#include "common/content_paths.h"
#include "common/install_protocol.h"

#include <algorithm>
#include <charconv>
#include <cstdio>

namespace recomp::textures {
namespace {

constexpr char kOwner[] = "BlueXan texture installer 1\n";
constexpr auto kConflict = "Another texture pack is present. Move it before installing this one.";
constexpr uint64_t kRoom = 64u << 20;
using Names = std::set<std::string>;

bool Exists(const fs::path& path) {
  std::error_code error;
  return fs::exists(path, error) || error;
}

bool Save(const fs::path& path, const std::string& data) {
  if (!ReplaceFile(path, data.data(), data.size()) || !FlushPath(path.parent_path()))
    return false;
  const auto file = File::OpenForReading(path);
  std::string check(data.size(), '\0');
  return file.is_open() && file.Size() == data.size() &&
         file.ReadAt(0, check.data(), check.size()) && check == data;
}

bool Directory(const fs::path& path) {
  std::error_code error;
  fs::create_directories(path, error);
  return !error && fs::symlink_status(path, error).type() == fs::file_type::directory && !error;
}

bool Erase(const fs::path& path) {
  std::error_code error;
  const auto type = fs::symlink_status(path, error).type();
  return type == fs::file_type::not_found ||
         (!error && type == fs::file_type::regular && RemoveTree(path));
}

bool ReadSmall(const fs::path& path, std::string& text) {
  const auto in = File::OpenForReading(path);
  if (!in.is_open() || in.Size() > (16u << 20))
    return false;
  text.resize(in.Size());
  return in.ReadAt(0, text.data(), text.size());
}

uint64_t Round(uint64_t n) {
  return (n + 4095) & ~uint64_t(4095);
}

struct Storage {
  explicit Storage(InstallJob& job) : root(job.folder().parent_path() / "textures"),
                                      state(root / ".bluexan"), temp(state / "parts") {}
  fs::path root, state, temp;
  Names owned, desired;
  std::map<std::string, Names> receipts;
  std::map<std::string, std::string> planned;
  std::vector<Range> work;
  uint64_t growth = 0, network = 0;
  std::array<std::string, 2> index;

  bool Open(bool create) {
    if (!create && !Exists(state))
      return false;
    if (!Directory(root) || !Directory(state))
      return false;
    const auto owner = state / "owner";
    if (!Exists(owner)) {
      std::error_code ec;
      if (create && !Erase(state / "owner.part"))
        return false;
      if (!create || !fs::is_empty(state, ec) || ec || !Save(owner, kOwner))
        return false;
    }
    std::string text;
    if (!ReadSmall(owner, text) || text != kOwner || !Directory(temp))
      return false;
    for (const auto* name : {"interface", "films"})
      if ((create || Exists(root / name)) && !Directory(root / name))
        return false;
    if (!Exists(state / "owned"))
      return true;
    if (!ReadSmall(state / "owned", text))
      return false;
    std::istringstream rows(text);
    for (std::string row; std::getline(rows, row);) {
      const auto pos = row.find(' ');
      if (pos == row.npos || !FileName(row.substr(0, pos)) || !Hex(row.substr(pos + 1), 64))
        return false;
      const auto path = row.substr(0, pos);
      owned.insert(path);
      receipts[path].insert(row.substr(pos + 1));
    }
    return true;
  }

  bool Record(const Names& names, bool final = false) const {
    std::string data;
    for (const auto& name : names) {
      if (!final && receipts.contains(name))
        for (const auto& digest : receipts.at(name))
          data += name + " " + digest + "\n";
      if (planned.contains(name))
        data += name + " " + planned.at(name) + "\n";
    }
    return Save(state / "owned", data);
  }

  bool CleanParts() const {
    std::set<fs::path> keep;
    for (const auto& range : work)
      keep.insert(range.path);
    std::error_code error;
    for (fs::directory_iterator i(temp, error); !error && i != fs::directory_iterator();
         i.increment(error)) {
      const auto path = i->path();
      const auto name = path.filename().string();
      const bool part = name.size() > 70 && Hex(name.substr(0, 64), 64) && name.ends_with(".part");
      const bool ready = name.size() >= 26 && Hex(name.substr(0, 16), 16) &&
                         (name.substr(16) == ".tex.ready" || name.substr(16) == ".tex.ready.part");
      if ((part || ready) && !keep.contains(path) && !Erase(path))
        return false;
    }
    return !error;
  }

  // Keep ownership across power loss, including the rename before a receipt.
  bool Prune(InstallJob& job) const {
    for (const auto& name : owned) {
      if (desired.contains(name) || !Exists(root / name))
        continue;
      const auto digest = FileDigest(root / name, job);
      if (digest.empty())
        return false;
      if (receipts.contains(name) && receipts.at(name).contains(digest) && !Erase(root / name))
        return false;
    }
    return FlushPath(root) && (!Exists(root / "interface") || FlushPath(root / "interface")) &&
           (!Exists(root / "films") || FlushPath(root / "films"));
  }

  bool Plan(const List& list, InstallJob& job) {
    job.StartStage("Checking installed textures", 1);
    uint64_t total = 0;
    for (const auto& part : list.parts)
      for (const auto& e : part.entries)
        total += e.bytes;
    job.SetTotal(total);
    for (const auto& part : list.parts) {
      for (size_t i = 0; i < part.entries.size(); ++i) {
        if (job.stopped())
          return false;
        const auto& e = part.entries[i];
        const auto dest = root / e.name;
        const auto old = File::OpenForReading(dest);
        const uint64_t size = old.is_open() ? old.Size() : 0;
        const auto current = old.is_open() ? FileDigest(dest, job) : std::string{};
        const bool same = size == e.bytes && current == e.digest;
        if (job.stopped())
          return false;
        job.AddDone(e.bytes);
        if (!owned.contains(e.name) || (old.is_open() && !receipts[e.name].contains(current))) {
          if (same)
            continue;  // A matching manual file stays with its owner.
          const bool broken = owned.contains(e.name) && DamagedTexture(dest, job);
          if (!broken && (Exists(dest) || Exists(dest.string() + ".part")))
            return false;
        }
        desired.insert(e.name);
        planned[e.name] = e.digest;
        if (same)
          continue;
        growth += Round(e.bytes) - std::min(Round(e.bytes), Round(size));
        network += e.stored;
        if (!work.empty() && work.back().part == &part && work.back().limit == e.offset &&
            work.back().end == i) {
          work.back().end = i + 1;
          work.back().limit += e.stored;
        } else {
          work.push_back({&part, i, i + 1, e.offset, e.offset + e.stored, {}});
        }
        auto& overlap = work.back().overlap;
        overlap = std::max(overlap, std::min(Round(e.bytes), Round(size)));
      }
    }
    index = list.index;
    for (int i = 0; i < 2; ++i) {
      const std::string name = i ? "interface/index.txt" : "index.txt";
      const auto path = root / name;
      if (!owned.contains(name) || (Exists(path) && !receipts[name].contains(FileDigest(path, job)))) {
        if (Exists(path)) {
          std::string current;
          if (!ReadSmall(path, current) || current != index[i])
            return false;
          continue;
        }
        if (Exists(path.string() + ".part"))
          return false;
      }
      if (!index[i].empty()) {
        desired.insert(name);
        planned[name] = Digest(index[i].data(), index[i].size());
      }
      growth += Round(index[i].size());
    }
    for (auto& range : work) {
      range.path = temp / (range.part->digest + "-" + std::to_string(range.start) + "-" +
                           std::to_string(range.limit) + ".part");
      // A previous run may have stopped while unpacking a completed range.
      if (!range.start || Exists(range.path))
        continue;
      std::error_code error;
      for (fs::directory_iterator it(temp, error); !error && it != fs::directory_iterator();
           it.increment(error)) {
        const auto name = it->path().filename().string();
        const auto suffix = "-" + std::to_string(range.limit) + ".part";
        if (!name.starts_with(range.part->digest + "-") || !name.ends_with(suffix) ||
            name.size() <= 65 + suffix.size())
          continue;
        uint64_t start;
        const auto end = name.data() + name.size() - suffix.size();
        const auto parsed = std::from_chars(name.data() + 65, end, start);
        if (parsed.ec == std::errc{} && parsed.ptr == end && start < range.start &&
            File::OpenForReading(it->path()).Size() == range.limit - start) {
          network += range.start - start;
          range.start = start;
          range.path = it->path();
          break;
        }
      }
    }
    return true;
  }

  bool Room(int parallel, size_t& slots, InstallJob& job) {
    // Finish recovered downloads before allocating space for another part.
    std::stable_partition(work.begin(), work.end(), [](const auto& r) { return Exists(r.path); });
    std::vector<uint64_t> sizes;
    std::set<fs::path> paths;
    bool shared = false;
    for (const auto& range : work) {
      if (!paths.insert(range.path).second)
        shared = true;
      const auto partial = File::OpenForReading(range.path);
      const uint64_t saved = partial.is_open() && partial.Size() <= range.size() ? partial.Size() : 0;
      if (range.part->pieces.empty()) {
        sizes.push_back(Round(range.size() - saved) + range.overlap);
      } else {
        // The downloaded film itself becomes the final file.
        const uint64_t overlap = std::min(saved, range.overlap);
        growth -= saved - overlap;
        sizes.push_back(range.overlap - overlap);
      }
    }
    std::sort(sizes.rbegin(), sizes.rend());
    // Growth already includes each new texture. A replacement briefly
    // coexists with its old file until the atomic rename.
    const uint64_t need = growth + kRoom + (sizes.empty() ? 0 : sizes.front());
    std::error_code error;
    auto room = fs::space(root, error);
    if (error || !room.capacity || room.available > room.capacity) {
      job.Fail("The available storage could not be checked.");
      return false;
    }
#ifdef __FreeBSD__
    // The PS5 counts this as free, but refuses to write into it.
    constexpr uint64_t kKeptBySystem = 86'000'000'000;
    room.available -= std::min<uint64_t>(room.available, kKeptBySystem);
#endif
    if (room.available < need) {
      char message[144];
      std::snprintf(message, sizeof message, "Free %.2f GB more space to install 4K textures.",
                    double((need - room.available + 9'999'999) / 10'000'000) / 100);
      job.Fail(message);
      return false;
    }
    // Count the part being unpacked too. Keep the existing temporary space limit.
    slots = 1;
    if (!shared && !sizes.empty()) {
      uint64_t reserved = sizes[0];
      const uint64_t limit = std::min<uint64_t>(2ull << 30, room.available - growth - kRoom);
      while (slots < sizes.size() && slots <= size_t(parallel) && reserved + sizes[slots] <= limit)
        reserved += sizes[slots++];
    }
    return true;
  }

  bool Commit(InstallJob& job, const std::string& offer) {
    for (int i = 0; i < 2; ++i) {
      const std::string name = i ? "interface/index.txt" : "index.txt";
      if (desired.contains(name) && !Save(root / name, index[i]))
        return false;
    }
    return Prune(job) && Record(desired, true) && Save(state / "installed", "offer=" + offer + "\n") &&
           Erase(state / "pending") && FlushPath(state);
  }
};

bool Installed(InstallJob& job, Names& wanted) {
  const auto game = job.Path(install::job::kGameFolder);
  const auto user = job.Path(install::job::kUserFolder);
  const auto exe = File::OpenForReading(game / "default.xex");
  if (!exe.is_open() || exe.Size() != 19644416)
    return false;
  std::istringstream scopes(job.Value("textures_scopes"));
  for (std::string scope; scopes >> scope;) {
    if (!Scope(scope) || !wanted.insert(scope).second)
      return false;
    if (scope == "base")
      continue;
    std::error_code error;
    if (!fs::is_directory(asura::AddOnPath(user, scope), error) || error ||
        !fs::is_regular_file(asura::AddOnHeaderPath(user, scope), error) || error)
      return false;
  }
  return wanted.contains("base");
}

}  // namespace

void Install(InstallJob& job) {
  Names wanted;
  if (!Installed(job, wanted))
    return job.Fail("Install the game and check the selected add-ons first.");
  job.StartStage("Checking the texture list", 1);
  Location source;
  std::string text;
  if (!source.ReadList(job, text) || job.stopped())
    return;
  const auto digest = Digest(text.data(), text.size());
  const auto marker = text.rfind("\nend ");
  if (marker == text.npos || marker + 70 != text.size() || text.back() != '\n' ||
      Digest(text.data(), marker + 1) != text.substr(marker + 5, 64) ||
      (Hex(job.Value("textures_sha256"), 64) && digest != job.Value("textures_sha256")))
    return job.Fail("The texture list is damaged or out of date.");
  text.resize(marker + 1);
  List list;
  if (!ParseList(text, wanted, list) ||
      (source.usb.empty() && list.version != job.Value("textures_version")))
    return job.Fail("This texture list is incomplete or from a different version.");
  std::string{}.swap(text);
  Storage disk(job);
  if (!disk.Open(true) || !disk.Plan(list, job)) {
    if (!job.stopped())
      job.Fail(kConflict);
    return;
  }
  const auto offer = digest + " " + job.Value("textures_scopes");
  if (!disk.CleanParts())
    return job.Fail(kStorage);
  const int parallel = source.usb.empty() ? list.parallel : 1;
  size_t slots;
  if (!disk.Room(parallel, slots, job) || job.stopped())
    return;
  disk.owned.insert(disk.desired.begin(), disk.desired.end());
  if (!Save(disk.state / "pending", offer) || !disk.Record(disk.owned))
    return job.Fail(kStorage);

  job.StartStage(source.usb.empty() ? "Downloading 4K textures" : "Installing 4K textures from USB",
                 disk.network);
  InstallRanges(source, disk.work, disk.root, parallel, slots, job);
  if (job.BeginFinishing() && !disk.Commit(job, offer))
    job.Fail(kStorage);
}

void Remove(InstallJob& job) {
  Storage disk(job);
  if (!disk.Open(false))
    return job.Fail("Could not find an installed texture pack to remove.");
  job.StartStage("Removing 4K textures", 1);
  if (!job.BeginFinishing())
    return;
  if (!disk.CleanParts() || !disk.Prune(job))
    return job.Fail(kStorage);
  for (auto name : {"installed", "pending", "owned"}) {
    const auto path = disk.state / name;
    if (!Erase(path) || !Erase(path.string() + ".part"))
      return job.Fail(kStorage);
  }
  if (!FlushPath(disk.state))
    job.Fail(kStorage);
}

}  // namespace recomp::textures
