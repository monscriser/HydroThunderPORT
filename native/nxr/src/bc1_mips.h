// NativeXRenderer (UFC3MONS) - mips for the BC1 and BC3 textures a game ships without any.
//
// UFC 3's octagon canvas is one 2048x2048 DXT1 texture with its base level only: seen at an angle, its logos shimmer
// and show jagged edges, and the forced anisotropic filtering does not apply to a texture without mips. The cage's pads
// and parts of the fighters' clothes (DXT4_5) have none either.

#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace native_x_renderer {

struct BcBlock {
  uint64_t color;
  uint64_t alpha;  // BC3 only
};

struct BcLevel {
  uint32_t width, height;       // texels, multiples of 4
  std::vector<uint8_t> blocks;  // tightly packed rows of 8-byte (BC3: 16-byte) blocks, little-endian
};

// Levels 1 and up, to the last whose both sides are at least 4 texels, box filtered. `block(x, y)` returns the base
// level's block as the host reads it. `width` and `height` are powers of two.
std::vector<BcLevel> BuildBcMips(bool bc3, uint32_t width, uint32_t height,
                                 const std::function<BcBlock(uint32_t x, uint32_t y)>& block);

// The mean difference (0-255 per channel) between the stored level 1 and the base level filtered down to it.
float MipDifference(bool bc3, uint32_t width, uint32_t height, const std::function<BcBlock(uint32_t x, uint32_t y)>& base,
                    const std::function<BcBlock(uint32_t x, uint32_t y)>& level1);

}  // namespace native_x_renderer
