// SPDX-License-Identifier: GPL-3.0-only
#include "common/disc_image.h"
#include "common/file_io.h"
#include "gallery_art.h"
#include "shell/easing.h"
#include "xxx_package.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#include <rex/logging.h>

namespace asura {
namespace fs = std::filesystem;
using recomp::shell::NamedPicture;
using recomp::shell::Pixels;

namespace {

struct Painting {
  const char* name;
  const char* package;
  int shift_right = 0;
};
constexpr Painting kPaintings[] = {{"bg_home", "CollectionIllust_89_SF", 230},
                                   {"bg_content", "CollectionIllust_04_SF"},
                                   {"bg_saves", "CollectionIllust_01_SF"},
                                   {"bg_settings", "CollectionIllust_03_SF"},
                                   {"bg_credits", "CollectionIllust_83_SF"}};
constexpr const char* kPackageFolder = "BCGame/CookedXbox360/";

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kTexelsPerBlock = 4;
constexpr size_t kBytesPerBlock = 16;
constexpr int kTileBlocks = 32;
constexpr int kBlocksAcross = kWidth / kTexelsPerBlock;
constexpr int kBlocksDown = kHeight / kTexelsPerBlock;
constexpr int kPaddedBlocksDown = (kBlocksDown + kTileBlocks - 1) / kTileBlocks * kTileBlocks;
constexpr uint32_t kTextureSize = kBlocksAcross * kPaddedBlocksDown * kBytesPerBlock;

struct CacheHeader {
  char magic[4] = {'R', 'G', 'B', 'A'};
  int32_t width = kWidth * recomp::shell::Upscaler::kScale;
  int32_t height = kHeight * recomp::shell::Upscaler::kScale;
};

uint32_t Be32(const uint8_t* bytes) {
  return uint32_t(bytes[0]) << 24 | uint32_t(bytes[1]) << 16 | uint32_t(bytes[2]) << 8 | bytes[3];
}

const uint8_t* FindTexels(const std::vector<uint8_t>& body) {
  constexpr size_t kHeaderSize = 16, kTrailerSize = 8;
  constexpr size_t kWholeSize = kHeaderSize + kTextureSize + kTrailerSize;
  for (size_t at = 0; at + kWholeSize <= body.size(); ++at) {
    const uint8_t* header = &body[at];
    const uint8_t* trailer = header + kHeaderSize + kTextureSize;
    if (Be32(header + 4) == kTextureSize && Be32(header + 8) == kTextureSize &&
        Be32(trailer) == uint32_t(kWidth) && Be32(trailer + 4) == uint32_t(kHeight)) {
      return header + kHeaderSize;
    }
  }
  return nullptr;
}

size_t TiledBlockOffset(uint32_t x, uint32_t y) {
  constexpr uint32_t kLogBlockSize = 4;
  const uint32_t macro = (x / 32 + y / 32 * (kBlocksAcross / 32)) << (kLogBlockSize + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << kLogBlockSize;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) +
         (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F);
}

using Color = std::array<uint8_t, 4>;

Color ExpandRgb565(uint16_t value) {
  const auto widen = [](int channel, int bits) {
    return uint8_t(channel << (8 - bits) | channel >> (2 * bits - 8));
  };
  return {widen(value >> 11, 5), widen(value >> 5 & 0x3F, 6), widen(value & 0x1F, 5), 255};
}

std::array<Color, 4> BlockPalette(uint16_t first, uint16_t second) {
  std::array<Color, 4> palette{ExpandRgb565(first), ExpandRgb565(second), {}, {}};
  for (size_t channel = 0; channel < 3; ++channel) {
    const int a = palette[0][channel], b = palette[1][channel];
    palette[2][channel] = uint8_t((2 * a + b) / 3);
    palette[3][channel] = uint8_t((a + 2 * b) / 3);
  }
  palette[2][3] = palette[3][3] = 255;
  return palette;
}

void DecodeDxt5Colors(const uint8_t* block, int left, int top, Pixels& picture) {
  constexpr size_t kColorsAt = 8, kIndicesAt = 12;
  const auto be16 = [block](size_t at) { return uint16_t(block[at] << 8 | block[at + 1]); };
  const auto palette = BlockPalette(be16(kColorsAt), be16(kColorsAt + 2));
  const uint32_t indices = be16(kIndicesAt) | uint32_t(be16(kIndicesAt + 2)) << 16;
  for (int i = 0; i < kTexelsPerBlock * kTexelsPerBlock; ++i) {
    const int x = left + i % kTexelsPerBlock, y = top + i / kTexelsPerBlock;
    const Color& color = palette[indices >> (2 * i) & 3];
    std::memcpy(&picture.rgba[(size_t(y) * kWidth + x) * 4], color.data(), color.size());
  }
}

Pixels DecodeGalleryPackage(const std::vector<uint8_t>& package) {
  std::vector<uint8_t> body;
  mantra_shadergen::PackageStats stats;
  if (!mantra_shadergen::DecompressPackage(package, body, stats))
    return {};
  const uint8_t* texels = FindTexels(body);
  if (!texels)
    return {};
  Pixels picture{kWidth, kHeight, std::vector<uint8_t>(size_t(kWidth) * kHeight * 4)};
  for (int y = 0; y < kBlocksDown; ++y) {
    for (int x = 0; x < kBlocksAcross; ++x) {
      DecodeDxt5Colors(texels + TiledBlockOffset(uint32_t(x), uint32_t(y)), x * kTexelsPerBlock,
                       y * kTexelsPerBlock, picture);
    }
  }
  return picture;
}

Pixels ShiftRight(const Pixels& picture, int distance) {
  constexpr int kFadeWidth = 260;
  if (distance == 0)
    return picture;
  Pixels shifted{picture.width, picture.height, std::vector<uint8_t>(picture.rgba.size())};
  for (int y = 0; y < picture.height; ++y) {
    for (int x = 0; x < picture.width; ++x) {
      const int source_x = std::max(x - distance, 0);
      const float light = recomp::shell::SmoothStep(float(x - distance) / kFadeWidth);
      const uint8_t* from = &picture.rgba[(size_t(y) * picture.width + source_x) * 4];
      uint8_t* to = &shifted.rgba[(size_t(y) * picture.width + x) * 4];
      for (int channel = 0; channel < 3; ++channel)
        to[channel] = uint8_t(from[channel] * light);
      to[3] = 255;
    }
  }
  return shifted;
}

Pixels ReadCachedPicture(const fs::path& path) {
  const CacheHeader expected;
  CacheHeader header;
  const size_t size = size_t(expected.width) * expected.height * 4;
  const recomp::File file = recomp::File::OpenForReading(path);
  if (!file.is_open() || file.Size() != sizeof header + size ||
      !file.ReadAt(0, &header, sizeof header) ||
      std::memcmp(&header, &expected, sizeof header) != 0) {
    return {};
  }
  Pixels picture{header.width, header.height, std::vector<uint8_t>(size)};
  if (!file.ReadAt(sizeof header, picture.rgba.data(), size))
    return {};
  return picture;
}

void CachePicture(const fs::path& path, const Pixels& picture) {
  const CacheHeader header;
  std::vector<uint8_t> data(sizeof header + picture.rgba.size());
  std::memcpy(data.data(), &header, sizeof header);
  std::copy(picture.rgba.begin(), picture.rgba.end(), data.begin() + sizeof header);
  std::error_code error;
  fs::create_directories(path.parent_path(), error);
  recomp::ReplaceFile(path, data.data(), data.size());
}

int UpscalerThreads() {
  constexpr int kLeaveFree = 4, kMost = 8;
  return std::clamp(int(std::thread::hardware_concurrency()) - kLeaveFree, 1, kMost);
}

}  // namespace

GalleryArt::GalleryArt(GameLibrary library, fs::path upscaler_weights)
    : library_(std::move(library)), weights_file_(std::move(upscaler_weights)) {
  worker_ = std::thread([this] { Run(); });
}

GalleryArt::~GalleryArt() {
  Stop();
  worker_.join();
}

void GalleryArt::Stop() {
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
  }
  wake_.notify_all();
}

void GalleryArt::SetPaused(bool paused) {
  {
    std::lock_guard lock(mutex_);
    paused_ = paused;
  }
  wake_.notify_all();
}

std::optional<NamedPicture> GalleryArt::Next() {
  std::lock_guard lock(mutex_);
  if (ready_.empty())
    return std::nullopt;
  NamedPicture picture = std::move(ready_.front());
  ready_.pop_front();
  return picture;
}

void GalleryArt::Run() {
  const fs::path cache = library_.folders().cache / "start_screen";
  for (const Painting& painting : kPaintings) {
    const fs::path cached = cache / (std::string(painting.package) + ".rgba");
    Pixels picture = ReadCachedPicture(cached);
    const bool from_cache = !picture.empty();
    while (picture.empty()) {
      if (!WaitForGame())
        return;
      picture = MakePicture(painting.package, painting.shift_right);
      if (stop_)
        return;
      if (picture.empty()) {
        REXLOG_WARN("start screen: {} could not be read", painting.package);
        if (!WaitBeforeRetry())
          return;
      }
    }
    if (!from_cache)
      CachePicture(cached, picture);
    std::lock_guard lock(mutex_);
    ready_.push_back({painting.name, std::move(picture)});
  }
}

bool GalleryArt::WaitForGame() {
  {
    std::unique_lock lock(mutex_);
    wake_.wait(lock, [this] { return stop_ || !paused_; });
  }
  while (!stop_ && !library_.HasGame() && library_.FindDiscImage().usable.empty()) {
    WaitBeforeRetry();
  }
  return !stop_;
}

bool GalleryArt::WaitBeforeRetry() {
  std::unique_lock lock(mutex_);
  wake_.wait_for(lock, std::chrono::seconds(2), [this] { return stop_.load(); });
  return !stop_;
}

std::vector<uint8_t> GalleryArt::ReadPackage(const std::string& path) {
  if (library_.HasGame())
    return recomp::ReadWholeFile(library_.folders().game / path);
  recomp::DiscImage disc;
  std::string problem;
  if (!disc.Open(library_.FindDiscImage().usable, &problem))
    return {};
  const recomp::DiscFile* file = disc.Find(path);
  if (!file)
    return {};
  std::vector<uint8_t> data(file->size);
  if (!disc.Read(file->offset, data.data(), data.size()))
    return {};
  return data;
}

Pixels GalleryArt::MakePicture(const std::string& package, int shift_right) {
  const Pixels original = DecodeGalleryPackage(ReadPackage(kPackageFolder + package + ".xxx"));
  if (original.empty())
    return {};
  const Pixels placed = ShiftRight(original, shift_right);
  if (!upscaler_.loaded() && !upscaler_.Load(weights_file_)) {
    REXLOG_WARN("start screen: no upscaler; paintings stay at 720p");
    return placed;
  }
  return upscaler_.Enlarge(placed, UpscalerThreads(), stop_);
}

}  // namespace asura
