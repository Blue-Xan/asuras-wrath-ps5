#pragma once
// Shared by the offline packer and the renderer. No graphics library needed.
#include <cstddef>
#include <cstdint>
#include <vector>

#include <xxhash.h>

namespace mantra {

// New files use XXH3_64bits_withSeed of the first resident level, one face
// per file. Tight block rows after endian swap and untile, before decoding.
inline constexpr uint64_t TextureReplacementSeed(uint32_t format, uint32_t width, uint32_t height) {
  return (uint64_t(format) << 32) | (uint64_t(width) << 16) | height;
}

inline uint64_t TextureReplacementKey(uint32_t format, uint32_t width, uint32_t height,
                                      const void* tight, size_t bytes) {
  return XXH3_64bits_withSeed(tight, bytes, TextureReplacementSeed(format, width, height));
}

// Xenos format numbers. Zero means this format cannot use a BC7 copy.
inline uint32_t ReplacementBlockBytes(uint32_t format) {
  switch (format) {
    case 2: case 8: case 9: return 1;      // 8
    case 10: return 2;                    // 8_8
    case 6: case 14: return 4;            // 8_8_8_8
    case 18: case 59: case 60: return 8;  // DXT1, DXT5A, CTX1
    case 19: case 20: case 49: return 16; // DXT3, DXT5, DXN
    default: return 0;
  }
}

// Xenos 2D tiled offset of block (x, y), as texture_util::GetTiledOffset2D,
// inlined for the untile loops.
inline uint32_t ReplacementTiledOffset2D(uint32_t x, uint32_t y, uint32_t pitch, uint32_t bpb_log2) {
  pitch = (pitch + 31) & ~31u;
  const int32_t ix = int32_t(x), iy = int32_t(y);
  const int32_t macro = ((ix >> 5) + (iy >> 5) * int32_t(pitch >> 5)) << (bpb_log2 + 7);
  const int32_t micro = ((ix & 7) + ((iy & 0xE) << 2)) << bpb_log2;
  const int32_t offset = macro + ((micro & ~0xF) << 1) + (micro & 0xF) + ((iy & 1) << 4);
  return uint32_t(((offset & ~0x1FF) << 3) + ((iy & 16) << 7) + ((offset & 0x1C0) << 2) +
                  (((((iy & 8) >> 2) + (ix >> 3)) & 3) << 6) + (offset & 0x3F));
}

// One stored level or packed tail. Origin and pitch are in guest blocks.
// XOR the byte address with 0 (native), 1 (swap pairs), 2 (halves) or 3 (words).
inline bool UnpackReplacementLevel(uint32_t format, uint32_t width, uint32_t height,
                                   const uint8_t* raw, size_t bytes, uint32_t pitch_blocks,
                                   uint32_t x_blocks, uint32_t y_blocks, bool tiled,
                                   uint32_t endian_xor, std::vector<uint8_t>& tight) {
  const uint32_t bpb = ReplacementBlockBytes(format);
  if (!raw || !bpb || !width || !height || width > 8192 || height > 8192 || endian_xor > 3 ||
      !pitch_blocks || pitch_blocks > 8192 || (tiled && (pitch_blocks & 31))) {
    return false;
  }
  const uint32_t side = bpb >= 8 ? 4 : 1;
  const uint32_t cols = (width + side - 1) / side, rows = (height + side - 1) / side;
  if (x_blocks > pitch_blocks || cols > pitch_blocks - x_blocks || y_blocks > 8192 - rows ||
      size_t(cols) * rows * bpb > bytes) {
    return false;
  }
  uint32_t shift = 0;
  while ((1u << shift) < bpb) ++shift;
  tight.resize(size_t(cols) * rows * bpb);
  for (uint32_t y = 0; y < rows; ++y) {
    for (uint32_t x = 0; x < cols; ++x) {
      const uint32_t sx = x + x_blocks, sy = y + y_blocks;
      const size_t offset = tiled ? ReplacementTiledOffset2D(sx, sy, pitch_blocks, shift)
                                  : (size_t(sy) * pitch_blocks + sx) * bpb;
      for (uint32_t i = 0; i < bpb; ++i) {
        const size_t index = (offset + i) ^ endian_xor;
        if (index >= bytes) return false;
        tight[(y * cols + x) * bpb + i] = raw[index];
      }
    }
  }
  return true;
}

}  // namespace mantra
