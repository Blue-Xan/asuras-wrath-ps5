// SPDX-License-Identifier: GPL-3.0-only
#include "transfer.h"

#include "installer/update/https_client.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

#include <mbedtls/sha256.h>
#define XXH_INLINE_ALL
#include <xxhash.h>
#include <zlib.h>
#include <zstd.h>

namespace recomp::textures {
namespace {

using update::Outcome;
using update::Response;
using update::Transfer;
constexpr size_t kListLimit = 16u << 20;
constexpr size_t kPiece = 1u << 20;
constexpr uint64_t kBlock = 2u << 20;
constexpr uint64_t kBlocksAhead = 20;
constexpr int kConnections = 16;

class Hash {
 public:
  Hash() {
    mbedtls_sha256_init(&ctx_);
    good_ = mbedtls_sha256_starts(&ctx_, 0) == 0;
  }
  ~Hash() { mbedtls_sha256_free(&ctx_); }
  Hash(const Hash&) = delete;
  Hash& operator=(const Hash&) = delete;

  void Add(const void* data, size_t n) {
    if (good_)
      good_ = mbedtls_sha256_update(&ctx_, static_cast<const uint8_t*>(data), n) == 0;
  }

  std::string Finish() {
    uint8_t digest[32];
    if (!good_ || mbedtls_sha256_finish(&ctx_, digest))
      return {};
    static constexpr char kHex[] = "0123456789abcdef";
    std::string result;
    for (uint8_t b : digest) {
      result += kHex[b >> 4];
      result += kHex[b & 15];
    }
    return result;
  }

 private:
  mbedtls_sha256_context ctx_;
  bool good_ = false;
};

constexpr size_t kChunk = 32u << 20;

// Mode 6 stores eight seven-bit endpoints, two p-bits and 63 index bits.
// Rebuild one complete block at a time, including the anchor and both p-bits.
bool RestoreFrame(ZSTD_DCtx* context, uint8_t* data, size_t stored, uint8_t* planes, size_t size) {
  if (!size || size % 16 || size > kChunk || !stored || stored >= size ||
      ZSTD_getFrameContentSize(data, stored) != size ||
      ZSTD_findFrameCompressedSize(data, stored) != stored ||
      ZSTD_decompressDCtx(context, planes, size, data, stored) != size)
    return false;
  const size_t n = size / 16;
  uint32_t red = 0, green = 0, blue = 0, invalid = 0;
  for (size_t i = 0; i < n; ++i) {
    const auto* p = planes + i;
    invalid |= p[0] | p[n] | p[2*n] | p[3*n] | p[4*n] | p[5*n] | p[7*n];
    red += p[0];
    green += p[2*n];
    blue += p[4*n];
    const uint32_t other = green + p[3*n];
    const uint32_t alpha = p[6*n];
    const auto field = [](uint32_t value) { return uint64_t(value & 127); };
    const uint64_t word = 64 | (field(red + green) << 7) | (field(red + p[n] + other) << 14) |
                          (field(green) << 21) | (field(other) << 28) |
                          (field(blue + green) << 35) | (field(blue + p[5*n] + other) << 42) |
                          (field(alpha) << 49) | (field(alpha + p[7*n]) << 56) |
                          (uint64_t(alpha & 128) << 56);
    std::memcpy(data + i*16, &word, sizeof word);
    std::memcpy(data + i*16 + 8, planes + 8*n + i*8, 8);
  }
  return !(invalid & 128);
}

// Also check dimensions and the declared BC7 chain before publishing.
bool Texture(const Entry& e, const uint8_t* header, uint64_t body) {
  uint32_t h[8];
  uint64_t key, hash;
  std::memcpy(h, header, sizeof h);
  std::memcpy(&key, header + 32, sizeof key);
  std::memcpy(&hash, header + 40, sizeof hash);
  if (h[0] != 0x58455441 || h[1] != 2 || !h[2] || !h[3] || h[4] < 2 || h[4] > 256 ||
      h[2] > 16384 / h[4] || h[3] > 16384 / h[4] || !h[5] ||
      h[5] > uint32_t(std::bit_width(std::max(h[2], h[3]) * h[4])) ||
      h[6] != e.bytes - 48 || body != hash)
    return false;
  char name[21];
  std::snprintf(name, sizeof name, "%016llx.tex", static_cast<unsigned long long>(key));
  uint64_t length = 0;
  for (uint32_t i = 0; i < h[5]; ++i) {
    const auto blocks = [&](uint32_t n) { return (std::max(1u, (n * h[4]) >> i) + 3) / 4; };
    length += blocks(h[2]) * blocks(h[3]) * 16;
  }
  return e.name.ends_with(name) && length == h[6];
}

bool NotAvailable(InstallJob& job, Outcome result) {
  if (result == Outcome::kNotTrusted)
    job.Fail("The download certificate was not accepted. Check the console clock.");
  else if (result == Outcome::kRefused)
    job.Fail("The texture host refused the request. Check for updates and try again.");
  return job.stopped();
}

}  // namespace

std::string Digest(const void* data, size_t n) {
  Hash hash;
  hash.Add(data, n);
  return hash.Finish();
}

std::string FileDigest(const fs::path& path, InstallJob& job, uint64_t start, uint64_t length) {
  auto file = File::OpenForReading(path);
  const uint64_t size = file.Size();
  if (!file.is_open() || size >= 2000000000ull || start > size || length > size - start)
    return {};
  Hash hash;
  if (!length)
    length = size - start;
  std::vector<uint8_t> buf(std::min<uint64_t>(length, kPiece));
  for (uint64_t pos = 0; pos < length;) {
    const size_t n = std::min<uint64_t>(length - pos, buf.size());
    if (job.stopped() || !file.ReadAt(start + pos, buf.data(), n))
      return {};
    hash.Add(buf.data(), n);
    pos += n;
  }
  return hash.Finish();
}

bool Location::ReadList(InstallJob& job, std::string& text) {
  if (job.Value("textures_usb") == "1") {
    for (int i = 0; i < 8; ++i) {
      usb = fs::path("/mnt/usb" + std::to_string(i)) / "BlueXan/textures";
      const auto file = File::OpenForReading(usb / "list.txt");
      if (!file.is_open())
        continue;
      if (file.Size() && file.Size() <= kListLimit) {
        text.resize(size_t(file.Size()));
        if (file.ReadAt(0, text.data(), text.size()))
          return true;
      }
    }
    job.Fail("Could not read BlueXan/textures/list.txt on a USB drive.");
    return false;
  }
  const auto url = job.Value("textures_address");
  const auto slash = url.find_last_of('/', url.find('?'));
  if (!url.starts_with("https://") || slash == url.npos || slash < 9 ||
      !Hex(job.Value("textures_sha256"), 64)) {
    job.Fail("Check for updates to get the texture address.");
    return false;
  }
  address = url.substr(0, slash + 1);
  Transfer transfer;
  transfer.address = url;
  transfer.begin = [](const Response& r) { return r.status == 200; };
  transfer.stopped = [&] { return job.stopped(); };
  transfer.receive = [&](const uint8_t* data, size_t n) {
    if (n > kListLimit - text.size())
      return false;
    text.append(reinterpret_cast<const char*>(data), n);
    return !job.stopped();
  };
  const auto result = Fetch(transfer);
  if (NotAvailable(job, result))
    return false;
  if (result != Outcome::kComplete || Digest(text.data(), text.size()) != job.Value("textures_sha256")) {
    job.Fail("Could not verify the texture list. Check for updates and try again.");
    return false;
  }
  return true;
}

namespace {

// The title of the job while parts arrive, and while there is only unpacking.
class Activity {
 public:
  explicit Activity(const Location& source, InstallJob& job)
      : job_(source.usb.empty() ? &job : nullptr) {
    if (job_ && ++g_receiving == 1)
      job_->Rename("Downloading 4K textures");
  }
  ~Activity() {
    if (job_ && --g_receiving == 0)
      job_->Rename("Unpacking 4K textures");
  }

 private:
  static inline std::atomic<int> g_receiving{0};
  InstallJob* job_;
};

// The system may refuse a thread. The ones that run share the work.
template <typename Work>
bool StartThread(std::vector<std::thread>& threads, const Work& work) {
  try {
    threads.emplace_back(work);
    return true;
  } catch (const std::system_error&) {
    return false;
  }
}

// A server on another continent gives one connection only a few MB/s. Blocks
// arrive over several connections and are handed on in order, so the saved
// file always ends where the next download has to begin.
Outcome FetchInOrder(const std::string& address, uint64_t first, uint64_t end, InstallJob& job,
                     const std::function<bool(const uint8_t* data, size_t size)>& receive) {
  const uint64_t count = (end - first + kBlock - 1) / kBlock;
  std::mutex mutex;
  std::condition_variable changed;
  std::map<uint64_t, std::vector<uint8_t>> ready;
  uint64_t next = 0, wanted = 0;
  Outcome problem = Outcome::kComplete;
  std::atomic<bool> over{false};
  const auto stopped = [&] { return over || job.stopped(); };
  const auto wait = [&](std::unique_lock<std::mutex>& lock, const auto& condition) {
    while (!stopped() && !condition())
      changed.wait_for(lock, std::chrono::milliseconds(200));
    return !stopped();
  };
  const auto connection = [&] {
    update::RangeReader reader(address, stopped);
    while (true) {
      uint64_t block;
      {
        std::unique_lock lock(mutex);
        if (!wait(lock, [&] { return next == count || next < wanted + kBlocksAhead; }) ||
            next == count) {
          return;
        }
        block = next++;
      }
      const uint64_t from = first + block * kBlock, to = std::min(end, from + kBlock);
      std::vector<uint8_t> data;
      Outcome outcome = Outcome::kInterrupted;
      for (int tries = 0; tries < 4 && outcome == Outcome::kInterrupted && !stopped(); ++tries) {
        data.clear();
        data.reserve(size_t(to - from));
        outcome = reader.Read(from, to, [&](const uint8_t* bytes, size_t n) {
          data.insert(data.end(), bytes, bytes + n);
          return true;
        });
      }
      std::lock_guard lock(mutex);
      if (outcome == Outcome::kComplete && data.size() == to - from) {
        ready.emplace(block, std::move(data));
      } else {
        if (problem == Outcome::kComplete)
          problem = outcome == Outcome::kComplete ? Outcome::kInterrupted : outcome;
        over = true;
      }
      changed.notify_all();
    }
  };
  std::vector<std::thread> connections;
  for (uint64_t i = 0; i < std::min<uint64_t>(kConnections, count); ++i)
    if (!StartThread(connections, connection))
      break;
  if (connections.empty())
    return Outcome::kRefused;
  while (wanted < count) {
    std::vector<uint8_t> data;
    {
      std::unique_lock lock(mutex);
      if (!wait(lock, [&] { return ready.contains(wanted); }) && !ready.contains(wanted))
        break;
      data = std::move(ready.extract(wanted).mapped());
      ++wanted;
    }
    changed.notify_all();
    if (job.stopped() || !receive(data.data(), data.size()))
      break;
  }
  over = true;
  changed.notify_all();
  for (auto& thread : connections)
    thread.join();
  if (job.stopped())
    return Outcome::kStopped;
  return wanted == count ? Outcome::kComplete
                         : problem == Outcome::kComplete ? Outcome::kInterrupted : problem;
}

bool Receive(const Location& source, const Range& range, InstallJob& job, bool& damaged,
             uint64_t prefix = 0) {
  const Activity activity(source, job);
  const auto name = range.part->digest + ".bxp";
  const uint64_t length = range.size();
  uint64_t done = 0;
  {
    const auto saved = File::OpenForReading(range.path);
    if (saved.is_open() && saved.Size() >= prefix)
      done = std::min(length, saved.Size() - prefix);
  }
  job.AddSaved(done);
  const auto checked = [&] {
    damaged = range.whole() && FileDigest(range.path, job, prefix, length) != range.part->digest;
    return !damaged && !job.stopped();
  };
  if (done == length)
    return checked();
  File file = (prefix || done) ? File::OpenForAppending(range.path) : File::Create(range.path);
  if (!file.is_open() || file.Size() != prefix + done || !FlushPath(range.path.parent_path())) {
    job.Fail(kStorage);
    return false;
  }
  uint64_t flushed = done, skip = 0;
  const auto receive = [&](const uint8_t* data, size_t n) {
    if (job.stopped())
      return false;
    const size_t discard = std::min<uint64_t>(n, skip);
    skip -= discard;
    n -= discard;
    data += discard;
    if (!n)
      return true;
    if (n > length - done) {
      job.Fail(kDamaged);
      return false;
    }
    if (!file.Write(data, n)) {
      job.Fail(kStorage);
      return false;
    }
    done += n;
    job.AddDone(n);
    if (done - flushed >= (8u << 20)) {
      if (!file.Flush()) {
        job.Fail(kStorage);
        return false;
      }
      flushed = done;
    }
    return true;
  };
  if (!source.usb.empty()) {
    auto in = File::OpenForReading(source.usb / name);
    std::vector<uint8_t> data(kPiece);
    if (!in.is_open() || in.Size() != range.part->bytes)
      job.Fail("A USB part is missing or the wrong size.");
    while (done < length && !job.stopped()) {
      const auto n = size_t(std::min<uint64_t>(length - done, data.size()));
      if (!in.ReadAt(range.start + done, data.data(), n))
        job.Fail("USB read interrupted. Reconnect the drive and resume.");
      else if (!receive(data.data(), n))
        break;
    }
  } else {
    uint64_t best = done;
    bool several = true;
    for (int failures = 0; !job.stopped() && done < length;) {
      Transfer transfer;
      transfer.address = source.address + name;
      transfer.first_byte = range.start + done;
      transfer.end_byte = range.limit < range.part->bytes ? range.limit : 0;
      transfer.stopped = [&] { return job.stopped(); };
      transfer.begin = [&](const Response& response) {
        if (response.status == 200 && !range.whole()) {
          job.Fail("This server does not support partial updates. Use USB or another host.");
          return false;
        }
        // Some hosts ignore Range. Keep the verified earlier film pieces.
        skip = response.status == 200 ? done : 0;
        return !job.stopped() && response.first_byte + skip == range.start + done;
      };
      transfer.receive = receive;
      Outcome result = Outcome::kRefused;
      if (several && length - done > 4 * kBlock) {
        skip = 0;
        result = FetchInOrder(transfer.address, transfer.first_byte, range.start + length, job,
                              receive);
        // Some hosts limit connections or ignore ranges. One connection always works.
        several = result != Outcome::kRefused;
      }
      if (result == Outcome::kRefused && !job.stopped())
        result = Fetch(transfer);
      if (NotAvailable(job, result) || done == length)
        break;
      failures = done > best ? 0 : failures + 1;
      best = std::max(best, done);
      if (failures >= 5)
        job.Fail("Connection interrupted. Resume from Content.");
      for (int i = 0; i < 10 && !job.stopped(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
  }
  const bool flushed_ok = file.Flush();
  const bool durable = file.Close() && flushed_ok;
  if (job.stopped()) {
    if (!prefix && !done)
      RemoveTree(range.path);
    return false;
  }
  if (!durable || done != length || !FlushPath(range.path.parent_path())) {
    job.Fail(kStorage);
    return false;
  }
  return checked();
}

bool FilmHeader(const fs::path& path, uint64_t length) {
  const auto file = File::OpenForReading(path);
  uint32_t h[8];
  if (!file.is_open() || file.Size() != length || !file.ReadAt(0, h, sizeof h) ||
      std::memcmp(h, "BXA1", 4) || !h[1] || h[1] > 1000000 || !h[3] || !h[4] ||
      h[5] != 3840 || h[6] != 2160)
    return false;
  std::vector<uint32_t> index(h[1] * 2);
  const auto bytes = uInt(index.size() * sizeof(uint32_t));
  const auto crc = crc32(0, reinterpret_cast<const Bytef*>(h), 28);
  if (!file.ReadAt(sizeof h, index.data(), bytes) ||
      crc32(crc, reinterpret_cast<const Bytef*>(index.data()), bytes) != h[7])
    return false;
  uint64_t total = sizeof h + bytes;
  for (size_t i = 0; i < index.size(); i += 2) {
    if (!index[i] || index[i] > (8u << 20))
      return false;
    total += index[i];
  }
  return total == length;
}

// The staged file has been read back. A rename keeps its contents.
bool Publish(const fs::path& staging, const fs::path& target, InstallJob& job) {
  if (job.stopped())
    return false;
  const uint64_t size = File::OpenForReading(staging).Size();
  std::error_code error, gone;
  fs::rename(staging, target, error);
  if (error || !FlushPath(target.parent_path()) || !FlushPath(staging.parent_path()) ||
      fs::exists(staging, gone) || File::OpenForReading(target).Size() != size) {
    if (!job.stopped())
      job.Fail(kStorage);
    return false;
  }
  return true;
}

bool ReceiveFilm(const Location& source, const Range& range, InstallJob& job, bool& damaged,
                 uint64_t& credited) {
  credited = 0;
  for (const auto& piece : range.part->pieces) {
    if (job.stopped())
      return false;
    const Part part{piece.digest, piece.bytes, {}, {}};
    const Range slice{&part, 0, 0, 0, piece.bytes, range.path};
    const uint64_t offset = credited;
    credited += piece.bytes;
    if (!Receive(source, slice, job, damaged, offset))
      return false;
  }
  return true;
}

// Stream large files. Release both buffers before returning the allowance.
class Decoder {
 public:
  static size_t Capacity(const Entry& e) {
    return e.zstd ? std::max<size_t>(48, std::min<uint64_t>(kChunk, e.bytes - 48)) : kPiece;
  }

  bool Write(const File& part, uint64_t offset, const Entry& e, const fs::path& path,
             InstallJob& job) {
    File out = File::Create(path);
    if (!out.is_open())
      return StorageError(job);
    uint64_t remaining = e.stored, written = 0;
    Hash sha;
    XXH3_state_t body{};
    XXH3_64bits_reset(&body);
    uint8_t header[48];
    const auto read = [&](void* data, size_t n) {
      if (n > remaining || job.stopped())
        return false;
      if (!part.ReadAt(offset, data, n))
        return StorageError(job);
      offset += n;
      remaining -= n;
      return true;
    };
    const auto write = [&](const uint8_t* data, size_t n) {
      if (n > e.bytes - written || job.stopped())
        return false;
      const size_t skip = written < sizeof header ? std::min<size_t>(n, sizeof header - written) : 0;
      if (skip)
        std::memcpy(header + written, data, skip);
      if (n > skip)
        XXH3_64bits_update(&body, data + skip, n - skip);
      sha.Add(data, n);
      written += n;
      return out.Write(data, n) || StorageError(job);
    };

    const auto capacity = Capacity(e);
    std::unique_ptr<uint8_t[]> first(new uint8_t[capacity]), second(new uint8_t[capacity]);
    auto* input = first.get();
    auto* output = second.get();
    if (e.zstd) {
      if (!context_)
        context_.reset(ZSTD_createDCtx());
      if (!context_)
        return StorageError(job);
      if (!read(input, sizeof header) || !write(input, sizeof header))
        return false;
      while (written < e.bytes) {
        const size_t size = std::min<uint64_t>(kChunk, e.bytes - written);
        uint32_t stored;
        if (!read(&stored, sizeof stored) || !stored || stored >= size || !read(input, stored) ||
            !RestoreFrame(context_.get(), input, stored, output, size) || !write(input, size))
          return false;
      }
    } else if (e.bytes == e.stored) {
      while (remaining) {
        const size_t n = std::min<uint64_t>(remaining, kPiece);
        if (!read(input, n) || !write(input, n))
          return false;
      }
    } else {
      z_stream z{};
      if (inflateInit(&z) != Z_OK)
        return false;
      int status = Z_OK;
      while (status == Z_OK) {
        if (!z.avail_in && remaining) {
          const size_t n = std::min<uint64_t>(remaining, kPiece);
          if (!read(input, n))
            break;
          z.next_in = input;
          z.avail_in = uInt(n);
        }
        z.next_out = output;
        z.avail_out = uInt(kPiece);
        status = inflate(&z, Z_NO_FLUSH);
        if (!write(output, kPiece - z.avail_out)) {
          status = Z_ERRNO;
          break;
        }
      }
      const bool ended = status == Z_STREAM_END && !z.avail_in;
      if (inflateEnd(&z) != Z_OK || !ended)
        return false;
    }
    if (remaining || written != e.bytes || sha.Finish() != e.digest ||
        !Texture(e, header, XXH3_64bits_digest(&body)) || job.stopped())
      return false;
    if (!out.Flush() || !out.Close() || FileDigest(path, job) != e.digest)
      return StorageError(job);
    return true;
  }

 private:
  static bool StorageError(InstallJob& job) {
    if (!job.stopped())
      job.Fail(kStorage);
    return false;
  }

  std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context_{nullptr, ZSTD_freeDCtx};
};

bool Unpack(const Range& range, const fs::path& folder, size_t receivers, InstallJob& job,
            bool& damaged) {
  if (!range.part->pieces.empty()) {
    const auto& e = range.part->entries.front();
    if (FileDigest(range.path, job) != e.digest || !FilmHeader(range.path, e.bytes)) {
      damaged = true;
      return false;
    }
    if (!Publish(range.path, folder / e.name, job))
      return false;
    if (FileDigest(folder / e.name, job) == e.digest)
      return true;
    if (!job.stopped())
      job.Fail(kStorage);
    return false;
  }
  // Reserve the network queues first. Each can hold a full window plus the block in use.
  constexpr size_t kThreads = 6;
  constexpr uint64_t kLimit = 192u << 20;
  static_assert(2 * (kBlocksAhead + 1) * kBlock + 2 * kChunk + 2 * kPiece <= kLimit);
  uint64_t free = kLimit - receivers * (kBlocksAhead + 1) * kBlock;
  uint64_t room = range.overlap;
  std::mutex mutex;
  std::condition_variable changed;
  std::atomic<size_t> next{range.first};
  std::atomic<bool> bad{false}, good{true};
  const auto worker = [&] {
    auto file = File::OpenForReading(range.path);
    if (!file.is_open() || file.Size() != range.size()) {
      job.Fail(kStorage);
      return;
    }
    while (good && !job.stopped()) {
      const size_t i = next++;
      if (i >= range.end)
        return;
      const auto& e = range.part->entries[i];
      const uint64_t bytes = 2 * Decoder::Capacity(e) + 2 * kPiece;
      // The disk estimate includes one old file alongside its replacement.
      const uint64_t overlap = std::min(range.overlap, (e.bytes + 4095) & ~uint64_t(4095));
      {
        std::unique_lock lock(mutex);
        while ((bytes > free || overlap > room) && good && !job.stopped())
          changed.wait_for(lock, std::chrono::milliseconds(200));
        if (!good || job.stopped())
          return;
        free -= bytes;
        room -= overlap;
      }
      const auto path = folder / e.name;
      const auto staging = range.path.parent_path() / (path.filename().string() + ".ready");
      if (!Decoder{}.Write(file, e.offset - range.start, e, staging, job)) {
        good = false;
        if (!job.stopped())
          bad = true;
        if (!RemoveTree(staging) && !job.stopped())
          job.Fail(kStorage);
      } else if (!Publish(staging, path, job)) {
        good = false;
      }
      {
        std::lock_guard lock(mutex);
        free += bytes;
        room += overlap;
      }
      changed.notify_all();
    }
  };
  std::vector<std::thread> threads;
  for (size_t i = 1; i < std::min(kThreads, range.end - range.first); ++i)
    if (!StartThread(threads, worker))
      break;
  worker();
  for (auto& thread : threads)
    thread.join();
  damaged = bad;
  if (!good || job.stopped())
    return false;
  if (!RemoveTree(range.path)) {
    job.Fail(kStorage);
    return false;
  }
  return true;
}

// Count completed downloads against the space reservation until they are published.
struct Download {
  const Range* range = nullptr;
  uint64_t saved = 0;
};

}  // namespace

bool DamagedTexture(const fs::path& path, InstallJob& job) {
  constexpr uint32_t kMagic = 0x58455441;
  const auto file = File::OpenForReading(path);
  if (!file.is_open())
    return false;
  const uint64_t size = file.Size();
  uint32_t header[12]{};
  if (size && !file.ReadAt(0, header, std::min<uint64_t>(size, sizeof header)))
    return false;
  if (std::all_of(std::begin(header), std::end(header), [](uint32_t word) { return !word; }))
    return true;
  if (header[0] != kMagic)
    return false;
  if (size != sizeof header + uint64_t(header[6]))
    return true;
  uint64_t hash;
  std::memcpy(&hash, header + 10, sizeof hash);
  XXH3_state_t body{};
  XXH3_64bits_reset(&body);
  std::vector<uint8_t> piece(kPiece);
  for (uint64_t done = sizeof header; done < size && !job.stopped();) {
    const size_t n = std::min<uint64_t>(size - done, piece.size());
    if (!file.ReadAt(done, piece.data(), n))
      return false;
    XXH3_64bits_update(&body, piece.data(), n);
    done += n;
  }
  return !job.stopped() && XXH3_64bits_digest(&body) != hash;
}

void InstallRanges(const Location& source, const std::vector<Range>& work, const fs::path& folder,
                   int parallel, size_t slots, InstallJob& job) {
  if (work.empty())
    return;
  std::mutex mutex;
  std::condition_variable changed;
  std::deque<Download> ready;
  std::deque<const Range*> retry;
  size_t next = 0, active = 0, finished = 0;
  const auto wait = [&](std::unique_lock<std::mutex>& lock, const auto& condition) {
    while (!job.stopped() && finished != work.size() && !condition())
      changed.wait_for(lock, std::chrono::milliseconds(200));
    return !job.stopped() && finished != work.size();
  };
  // A bad saved prefix gets one clean retry, also for a partial update.
  const auto failed = [&](Download item, bool damaged, uint64_t credited) {
    if (job.stopped())
      return;
    if (!damaged || !RemoveTree(item.range->path)) {
      job.Fail(kStorage);
    } else if (!item.saved) {
      job.Fail(kDamaged);
    } else {
      const uint64_t prefix = std::min(item.saved, credited);
      job.AddSaved(uint64_t(0) - prefix);
      job.AddDone(prefix - credited);
      std::lock_guard lock(mutex);
      retry.push_back(item.range);
    }
    changed.notify_all();
  };
  const auto receive = [&] {
    while (!job.stopped()) {
      Download item;
      {
        std::unique_lock lock(mutex);
        if (!wait(lock, [&] { return !retry.empty() || (next < work.size() && active < slots); }))
          return;
        if (!retry.empty()) {
          item.range = retry.front();
          retry.pop_front();
        } else {
          item.range = &work[next++];
          ++active;
        }
      }
      const auto& range = *item.range;
      const uint64_t saved = File::OpenForReading(range.path).Size();
      if (saved > range.size() && !RemoveTree(range.path))
        return job.Fail(kStorage);
      item.saved = saved <= range.size() ? saved : 0;
      bool damaged = false;
      uint64_t credited = range.size();
      const bool ok = range.part->pieces.empty() ? Receive(source, range, job, damaged)
                                                : ReceiveFilm(source, range, job, damaged, credited);
      if (!ok) {
        failed(item, damaged, credited);
        continue;
      }
      {
        std::lock_guard lock(mutex);
        ready.push_back(item);
      }
      changed.notify_all();
    }
  };

  std::vector<std::thread> downloads;
  for (size_t i = 0; i < std::min({size_t(parallel), slots, work.size()}); ++i)
    if (!StartThread(downloads, receive))
      break;
  if (downloads.empty())
    return job.Fail("The download could not start. Close the game and try again.");
  const size_t receivers = source.usb.empty() ? std::min(size_t(parallel), slots - 1) : 0;
  while (!job.stopped()) {
    Download item;
    {
      std::unique_lock lock(mutex);
      if (!wait(lock, [&] { return !ready.empty(); }))
        break;
      item = ready.front();
      ready.pop_front();
    }
    bool damaged = false;
    if (!Unpack(*item.range, folder, receivers, job, damaged)) {
      failed(item, damaged, item.range->size());
      continue;
    }
    {
      std::lock_guard lock(mutex);
      --active;
      ++finished;
    }
    changed.notify_all();
  }
  changed.notify_all();
  for (auto& thread : downloads)
    thread.join();
}

}  // namespace recomp::textures
