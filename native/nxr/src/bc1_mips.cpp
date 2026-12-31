// NativeXRenderer (UFC3MONS) - see bc1_mips.h.

#include "bc1_mips.h"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace native_x_renderer {
namespace {

struct Texel {
  uint8_t c[4];  // RGBA
};

Texel Unpack565(uint32_t v) {
  uint32_t r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
  return {{uint8_t(r << 3 | r >> 2), uint8_t(g << 2 | g >> 4), uint8_t(b << 3 | b >> 2), 255}};
}

uint32_t Pack565(const int* c) {
  return uint32_t((c[0] * 31 + 127) / 255) << 11 | uint32_t((c[1] * 63 + 127) / 255) << 5 |
         uint32_t((c[2] * 31 + 127) / 255);
}

// The four colors of a block: the third and fourth are a third apart, or, with c0 <= c1 in BC1, the middle and
// transparent.
std::array<Texel, 4> Palette(uint32_t c0, uint32_t c1, bool bc3) {
  const bool four = bc3 || c0 > c1;
  std::array<Texel, 4> p{Unpack565(c0), Unpack565(c1), Texel{{0, 0, 0, 255}}, Texel{{0, 0, 0, 0}}};
  for (int i = 0; i < 3; ++i) {
    int a = p[0].c[i], b = p[1].c[i];
    if (four) {
      p[2].c[i] = uint8_t((2 * a + b) / 3);
      p[3].c[i] = uint8_t((a + 2 * b) / 3);
    } else {
      p[2].c[i] = uint8_t((a + b) / 2);
    }
  }
  if (four) p[3].c[3] = 255;
  return p;
}

std::array<uint8_t, 8> AlphaPalette(uint32_t a0, uint32_t a1) {
  std::array<uint8_t, 8> p{uint8_t(a0), uint8_t(a1)};
  for (uint32_t i = 1; i < 7; ++i) {
    if (a0 > a1) {
      p[i + 1] = uint8_t(((7 - i) * a0 + i * a1) / 7);
    } else {
      p[i + 1] = i < 5 ? uint8_t(((5 - i) * a0 + i * a1) / 5) : i == 5 ? 0 : 255;
    }
  }
  return p;
}

uint64_t EncodeAlpha(const Texel (&texels)[16]) {
  uint32_t low = 255, high = 0;
  for (const Texel& t : texels) low = std::min<uint32_t>(low, t.c[3]), high = std::max<uint32_t>(high, t.c[3]);
  uint64_t bits = uint64_t(high) | uint64_t(low) << 8;
  if (high == low) return bits;
  std::array<uint8_t, 8> palette = AlphaPalette(high, low);
  for (int n = 0; n < 16; ++n) {
    int best = 0;
    for (int k = 1; k < 8; ++k) {
      if (std::abs(palette[k] - texels[n].c[3]) < std::abs(palette[best] - texels[n].c[3])) best = k;
    }
    bits |= uint64_t(best) << (16 + 3 * n);
  }
  return bits;
}

// A block's 16 texels.
void Decode(const BcBlock& block, bool bc3, Texel (&out)[16]) {
  std::array<Texel, 4> palette = Palette(uint32_t(block.color & 0xFFFF), uint32_t(block.color >> 16 & 0xFFFF), bc3);
  for (int n = 0; n < 16; ++n) out[n] = palette[block.color >> (32 + 2 * n) & 3];
  if (!bc3) return;
  std::array<uint8_t, 8> alpha = AlphaPalette(uint32_t(block.alpha & 0xFF), uint32_t(block.alpha >> 8 & 0xFF));
  for (int n = 0; n < 16; ++n) out[n].c[3] = alpha[block.alpha >> (16 + 3 * n) & 7];
}

uint64_t Encode(const Texel (&source)[16], bool bc3) {
  Texel texels[16];
  for (int n = 0; n < 16; ++n) {
    texels[n] = source[n];
    if (bc3) texels[n].c[3] = 255;  // the colors are opaque, the alpha is apart
  }
  int low[3] = {255, 255, 255}, high[3] = {0, 0, 0}, mean[3] = {0, 0, 0}, count = 0;
  for (const Texel& t : texels) {
    if (t.c[3] < 128) continue;
    ++count;
    for (int i = 0; i < 3; ++i) {
      low[i] = std::min<int>(low[i], t.c[i]);
      high[i] = std::max<int>(high[i], t.c[i]);
      mean[i] += t.c[i];
    }
  }
  if (!count) return 0xFFFFFFFF00000000ull;  // all transparent
  // The box's diagonal that follows the colors: a channel that falls while the widest one rises is flipped.
  int widest = 0;
  for (int i = 1; i < 3; ++i) {
    if (high[i] - low[i] > high[widest] - low[widest]) widest = i;
  }
  for (int i = 0; i < 3; ++i) {
    if (i == widest) continue;
    int covariance = 0;
    for (const Texel& t : texels) {
      if (t.c[3] >= 128) covariance += (t.c[i] - mean[i] / count) * (t.c[widest] - mean[widest] / count);
    }
    if (covariance < 0) std::swap(low[i], high[i]);
  }
  uint32_t c0 = Pack565(high), c1 = Pack565(low);
  if ((count == 16) != (c0 > c1)) std::swap(c0, c1);  // opaque blocks take c0 > c1, the others c0 <= c1
  std::array<Texel, 4> palette = Palette(c0, c1, false);
  uint64_t bits = uint64_t(c0) | uint64_t(c1) << 16;
  for (int n = 0; n < 16; ++n) {
    int best = 3;
    if (texels[n].c[3] >= 128) {
      int best_distance = INT32_MAX;
      for (int k = 0; k < (c0 > c1 ? 4 : 3); ++k) {
        int distance = 0;
        for (int i = 0; i < 3; ++i) {
          int d = texels[n].c[i] - palette[k].c[i];
          distance += d * d;
        }
        if (distance < best_distance) best_distance = distance, best = k;
      }
    }
    bits |= uint64_t(best) << (32 + 2 * n);
  }
  return bits;
}

Texel Average(const Texel& a, const Texel& b, const Texel& c, const Texel& d) {
  Texel out;
  for (int i = 0; i < 4; ++i) out.c[i] = uint8_t((a.c[i] + b.c[i] + c.c[i] + d.c[i] + 2) / 4);
  return out;
}

}  // namespace

std::vector<BcLevel> BuildBcMips(bool bc3, uint32_t width, uint32_t height,
                                 const std::function<BcBlock(uint32_t x, uint32_t y)>& block) {
  std::vector<BcLevel> levels;
  uint32_t w = width / 2, h = height / 2;
  if (w < 4 || h < 4) return levels;
  // Level 1 straight from the base level's blocks: each one gives 2x2 texels.
  std::vector<Texel> texels(size_t(w) * h);
  for (uint32_t by = 0; by < height / 4; ++by) {
    for (uint32_t bx = 0; bx < width / 4; ++bx) {
      Texel decoded[16];
      Decode(block(bx, by), bc3, decoded);
      auto texel = [&](uint32_t x, uint32_t y) -> const Texel& { return decoded[4 * y + x]; };
      for (uint32_t y = 0; y < 2; ++y) {
        for (uint32_t x = 0; x < 2; ++x) {
          texels[size_t(2 * by + y) * w + 2 * bx + x] = Average(texel(2 * x, 2 * y), texel(2 * x + 1, 2 * y),
                                                                texel(2 * x, 2 * y + 1), texel(2 * x + 1, 2 * y + 1));
        }
      }
    }
  }
  while (true) {
    BcLevel level{w, h, std::vector<uint8_t>(size_t(w / 4) * (h / 4) * (bc3 ? 16 : 8))};
    uint8_t* out = level.blocks.data();
    for (uint32_t by = 0; by < h; by += 4) {
      for (uint32_t bx = 0; bx < w; bx += 4) {
        Texel source[16];
        for (uint32_t n = 0; n < 16; ++n) source[n] = texels[size_t(by + n / 4) * w + bx + n % 4];
        if (bc3) {
          uint64_t alpha = EncodeAlpha(source);
          for (int i = 0; i < 8; ++i) *out++ = uint8_t(alpha >> (8 * i));
        }
        uint64_t bits = Encode(source, bc3);
        for (int i = 0; i < 8; ++i) *out++ = uint8_t(bits >> (8 * i));
      }
    }
    levels.push_back(std::move(level));
    if (w / 2 < 4 || h / 2 < 4) return levels;
    // In place: every texel written is at or before the ones still to be read.
    for (uint32_t y = 0; y < h / 2; ++y) {
      for (uint32_t x = 0; x < w / 2; ++x) {
        const Texel* row = &texels[size_t(2 * y) * w + 2 * x];
        texels[size_t(y) * (w / 2) + x] = Average(row[0], row[1], row[w], row[w + 1]);
      }
    }
    w /= 2;
    h /= 2;
  }
}

float MipDifference(bool bc3, uint32_t width, uint32_t height, const std::function<BcBlock(uint32_t x, uint32_t y)>& base,
                    const std::function<BcBlock(uint32_t x, uint32_t y)>& level1) {
  uint64_t sum = 0, count = 0;
  for (uint32_t by = 0; by < height / 8; ++by) {
    for (uint32_t bx = 0; bx < width / 8; ++bx) {
      // Each block of level 1 against the 2x2 blocks of the base level it covers.
      int mean[2][4] = {};
      Texel texels[16];
      Decode(level1(bx, by), bc3, texels);
      for (const Texel& t : texels) {
        for (int i = 0; i < 4; ++i) mean[1][i] += 4 * t.c[i];
      }
      for (uint32_t n = 0; n < 4; ++n) {
        Decode(base(2 * bx + n % 2, 2 * by + n / 2), bc3, texels);
        for (const Texel& t : texels) {
          for (int i = 0; i < 4; ++i) mean[0][i] += t.c[i];
        }
      }
      for (int i = 0; i < 4; ++i) sum += uint64_t(std::abs(mean[0][i] - mean[1][i]) / 64), ++count;
    }
  }
  return count ? float(sum) / float(count) : 0.0f;
}

}  // namespace native_x_renderer
