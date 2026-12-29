#pragma once
// Enlarged copies of guest textures, one file each in a folder, made ahead of
// time by the game side. A file is named by the texture's guest data
// (TextureReplacementName of the guest hash) and holds this header and BC7 blocks: `levels`
// levels, the first `scale` times the guest's width and height, each tightly
// packed. One level replaces a texture without mips, more one with them.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#include "render_scale.h"  // MANTRA_EXPORT

// The folder to take them from, listed when this is called; null: none (the
// default). Call before the game starts.
MANTRA_EXPORT void mantra_set_texture_replacements(const char* folder);
// Optional interface pack, with its own index.
MANTRA_EXPORT void mantra_set_interface_replacements(const char* folder);

namespace mantra {

#if REX_PLATFORM_PS5
struct TextureFrame {
  uint64_t need = 0, given = 0, denied = 0;
  uint64_t guest = 0, staging = 0;
  uint32_t reduced = 0;
};
// Registered before starting the renderer in a developer title.
using TextureReporter = void (*)(const TextureFrame&);
void SetTextureReporter(TextureReporter report);
#endif

struct TextureReplacementHeader {
  static constexpr uint32_t kMagic = 0x58455441;  // "ATEX"
  static constexpr uint32_t kVersion = 2;
  uint32_t magic = kMagic;
  uint32_t version = kVersion;
  uint32_t width = 0, height = 0;  // guest texels
  uint32_t scale = 0;
  uint32_t levels = 0;
  uint32_t size = 0;  // bytes of blocks after the header
  uint32_t reserved = 0;
  uint64_t guest_hash = 0;  // as in the name
  uint64_t data_hash = 0;   // XXH3_64bits of the blocks
};
static_assert(sizeof(TextureReplacementHeader) == 48);

inline constexpr uint32_t kMaxReplacementScale = 32;
// Older tiled DXT1/5 files use unseeded XXH3 of guest base memory.
inline constexpr uint32_t kMinReplacedSide = 32;  // legacy keys only
inline constexpr const char* kTextureReplacementExtension = ".tex";
// Other guest data a file stands for: the smaller levels the game may load
// instead of the largest. Lines of "hash width height hash-in-the-file's-name".
inline constexpr const char* kTextureReplacementIndex = "index.txt";

inline uint32_t TextureReplacementLevelSize(uint32_t width, uint32_t height, uint32_t level) {
  const uint32_t w = width >> level ? width >> level : 1, h = height >> level ? height >> level : 1;
  return ((w + 3) / 4) * ((h + 3) / 4) * 16;
}

inline uint32_t TextureReplacementSize(uint32_t width, uint32_t height, uint32_t scale,
                                       uint32_t levels) {
  uint32_t size = 0;
  for (uint32_t i = 0; i < levels; ++i) {
    size += TextureReplacementLevelSize(width * scale, height * scale, i);
  }
  return size;
}

inline std::string TextureReplacementName(uint64_t guest_hash) {
  char name[17];
  std::snprintf(name, sizeof(name), "%016llx", static_cast<unsigned long long>(guest_hash));
  return name + std::string(kTextureReplacementExtension);
}

}  // namespace mantra
