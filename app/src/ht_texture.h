#pragma once
// The textures of the game (AkTextureAsset): read one, write one. No dependency on the game: the garage, the launcher and
// the tools share it. The file: width, height, levels, format and size, big endian, and then the pixels as the console
// kept them: tiles of 32x32 blocks, 16-bit words swapped, the levels of 16 pixels and under packed in one tile.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <thread>
#include <vector>

namespace ht::texture {
struct Rgba { uint8_t r = 0, g = 0, b = 0, a = 255; };
struct Image {
  int width = 0, height = 0;
  std::vector<Rgba> pixels;
  Image() = default;
  Image(int w, int h, Rgba fill = {}) : width(w), height(h), pixels(size_t(w) * h, fill) {}
  Rgba& At(int x, int y) { return pixels[size_t(y) * width + x]; }
  const Rgba& At(int x, int y) const { return pixels[size_t(y) * width + x]; }
};
inline constexpr uint32_t kDxt1 = 0x1A200152, kDxt5 = 0x1A200154, kPlain = 0x18280186;

inline uint32_t Word(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline void PutWord(std::vector<uint8_t>& out, uint32_t v) { for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s)); }

template <typename F>
void Rows(int count, const F& f) {  // f(first, end), on every core
  const int parts = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
  if (count < 64 || parts == 1) { f(0, count); return; }
  std::vector<std::thread> pool;
  for (int i = 0; i < parts; ++i) pool.emplace_back([&f, first = count * i / parts, end = count * (i + 1) / parts] { f(first, end); });
  for (auto& t : pool) t.join();
}

// Where a block is: x and y in blocks, the pitch in blocks (a multiple of 32), 2^log2_bytes per block.
inline uint32_t Tiled(uint32_t x, uint32_t y, uint32_t pitch, uint32_t log2_bytes) {
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (log2_bytes + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bytes;
  const uint32_t offset = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((offset & ~0x1FFu) << 3) + ((y & 16) << 7) + ((offset & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) + (offset & 0x3F);
}
inline int Log2(int v) { int n = 0; while ((1 << n) < v) ++n; return n; }
struct Level { int width, height; uint32_t offset, pitch, x, y; };  // offset in the data; x, y: blocks inside its tile
// Square or not, sides of a power of two.
inline std::vector<Level> Levels(int width, int height, int count, uint32_t log2_bytes, uint32_t* size = nullptr) {
  std::vector<Level> levels;
  const int lw = Log2(width), lh = Log2(height), least = std::min(lw, lh), first_packed = std::max(0, least - 4);
  uint32_t at = 0;
  for (int i = 0; i < count; ++i) {
    const int w = std::max(1, width >> i), h = std::max(1, height >> i);
    const uint32_t bw = std::max(1, (w + 3) / 4), bh = std::max(1, (h + 3) / 4);
    const uint32_t pitch = (bw + 31) & ~31u, rows = (bh + 31) & ~31u;
    Level level{w, h, at, pitch, 0, 0};
    if (i >= first_packed) {
      const int k = i - first_packed;
      uint32_t x = 0, y = 0;
      if (k < 3) (lw > lh ? y : x) = 16u >> k;
      else (lw > lh ? x : y) = (1u << ((lw > lh ? lw : lh) - first_packed)) >> (k - 2);
      level.x = x / 4; level.y = y / 4;
      const uint32_t tw = std::max(32u, (uint32_t(std::max(1, width >> first_packed)) / 4 + 31) & ~31u);
      level.pitch = tw;
      if (i == count - 1) at += (tw * std::max(32u, (uint32_t(std::max(1, height >> first_packed)) / 4 + 31) & ~31u)) << log2_bytes;
    } else {
      at += (pitch * rows) << log2_bytes;
      at = (at + 4095) & ~4095u;
    }
    levels.push_back(level);
  }
  if (size) *size = at;
  return levels;
}

inline Rgba From565(uint32_t c) {
  const uint32_t r = c >> 11, g = c >> 5 & 63, b = c & 31;
  return {uint8_t(r << 3 | r >> 2), uint8_t(g << 2 | g >> 4), uint8_t(b << 3 | b >> 2), 255};
}
inline uint32_t To565(float r, float g, float b) {
  const auto q = [](float v, float top) { return uint32_t(std::clamp(v * top / 255.0f + 0.5f, 0.0f, top)); };
  return q(r, 31) << 11 | q(g, 63) << 5 | q(b, 31);
}
inline void Palette(uint32_t c0, uint32_t c1, std::array<Rgba, 4>& p, bool four) {
  p[0] = From565(c0); p[1] = From565(c1);
  const auto mix = [&](int a, int b, int d) { return Rgba{uint8_t((p[0].r * a + p[1].r * b) / d), uint8_t((p[0].g * a + p[1].g * b) / d), uint8_t((p[0].b * a + p[1].b * b) / d), 255}; };
  if (four || c0 > c1) { p[2] = mix(2, 1, 3); p[3] = mix(1, 2, 3); }
  else { p[2] = mix(1, 1, 2); p[3] = {0, 0, 0, 0}; }
}
// The first level, as pixels. DXT1 and DXT5, which is what the boats use.
inline std::optional<Image> Read(std::span<const uint8_t> file) {
  if (file.size() < 20) return {};
  const int w = int(Word(file.data())), h = int(Word(file.data() + 4));
  const uint32_t format = Word(file.data() + 12) & 0x3F;
  if (w < 4 || h < 4 || w > 8192 || h > 8192 || (w & (w - 1)) || (h & (h - 1)) || (format != 0x12 && format != 0x14)) return {};
  const uint32_t log2 = format == 0x12 ? 3 : 4, pitch = (uint32_t(w) / 4 + 31) & ~31u;
  const auto data = file.subspan(20);
  if (data.size() < size_t(pitch) * ((uint32_t(h) / 4 + 31) & ~31u) << log2) return {};
  Image out(w, h);
  Rows(h / 4, [&](int first, int end) {
    for (int by = first; by < end; ++by) for (int bx = 0; bx < w / 4; ++bx) {
      uint8_t b[16];
      const uint8_t* in = data.data() + Tiled(bx, by, pitch, log2);
      for (int i = 0; i < 1 << log2; ++i) b[i] = in[i ^ 1];
      const uint8_t* c = b + (log2 == 4 ? 8 : 0);
      std::array<Rgba, 4> p;
      Palette(c[0] | c[1] << 8, c[2] | c[3] << 8, p, log2 == 4);
      const uint32_t bits = c[4] | c[5] << 8 | c[6] << 16 | uint32_t(c[7]) << 24;
      uint64_t alpha = 0;
      std::array<int, 8> a{};
      if (log2 == 4) {
        a[0] = b[0]; a[1] = b[1];
        for (int i = 2; i < 8; ++i) a[i] = a[0] > a[1] ? (a[0] * (8 - i) + a[1] * (i - 1)) / 7 : i == 6 ? 0 : i == 7 ? 255 : (a[0] * (6 - i) + a[1] * (i - 1)) / 5;
        for (int i = 0; i < 6; ++i) alpha |= uint64_t(b[2 + i]) << (8 * i);
      }
      for (int i = 0; i < 16; ++i) {
        auto& t = out.At(bx * 4 + (i & 3), by * 4 + (i >> 2));
        t = p[bits >> (2 * i) & 3];
        if (log2 == 4) t.a = uint8_t(a[alpha >> (3 * i) & 7]);
      }
    }
  });
  return out;
}

// One block of DXT1: the ends on the main axis of the colours, then one round of least squares.
inline void Block(const std::array<Rgba, 16>& in, uint8_t* out) {
  float mean[3]{}, cov[6]{};
  for (const auto& t : in) { mean[0] += t.r; mean[1] += t.g; mean[2] += t.b; }
  for (float& m : mean) m /= 16;
  for (const auto& t : in) {
    const float r = t.r - mean[0], g = t.g - mean[1], b = t.b - mean[2];
    cov[0] += r * r; cov[1] += r * g; cov[2] += r * b; cov[3] += g * g; cov[4] += g * b; cov[5] += b * b;
  }
  float axis[3] = {1, 1, 1};
  for (int i = 0; i < 4; ++i) {
    const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2], y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2],
                z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2], n = std::max({std::fabs(x), std::fabs(y), std::fabs(z)});
    if (n < 1e-6f) break;
    axis[0] = x / n; axis[1] = y / n; axis[2] = z / n;
  }
  const float norm = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
  float low = 1e9f, high = -1e9f;
  for (const auto& t : in) {
    const float d = ((t.r - mean[0]) * axis[0] + (t.g - mean[1]) * axis[1] + (t.b - mean[2]) * axis[2]) / norm;
    low = std::min(low, d); high = std::max(high, d);
  }
  uint32_t c0 = To565(mean[0] + axis[0] * high, mean[1] + axis[1] * high, mean[2] + axis[2] * high),
           c1 = To565(mean[0] + axis[0] * low, mean[1] + axis[1] * low, mean[2] + axis[2] * low), bits = 0;
  const auto choose = [&](uint32_t a, uint32_t b, uint32_t& pick) {
    std::array<Rgba, 4> p;
    Palette(a, b, p, true);
    int error = 0;
    pick = 0;
    for (int i = 0; i < 16; ++i) {
      int best = 1 << 30, at = 0;
      for (int k = 0; k < 4; ++k) {
        const int r = in[i].r - p[k].r, g = in[i].g - p[k].g, b2 = in[i].b - p[k].b, e = r * r * 3 + g * g * 6 + b2 * b2;
        if (e < best) { best = e; at = k; }
      }
      error += best;
      pick |= uint32_t(at) << (2 * i);
    }
    return error;
  };
  int error = choose(c0, c1, bits);
  if (error && c0 != c1) {
    static constexpr float kA[4] = {1, 0, 2 / 3.0f, 1 / 3.0f};
    float aa = 0, ab = 0, bb = 0, ax[3]{}, bx[3]{};
    for (int i = 0; i < 16; ++i) {
      const float a = kA[bits >> (2 * i) & 3], b = 1 - a, v[3] = {float(in[i].r), float(in[i].g), float(in[i].b)};
      aa += a * a; ab += a * b; bb += b * b;
      for (int k = 0; k < 3; ++k) { ax[k] += a * v[k]; bx[k] += b * v[k]; }
    }
    const float det = aa * bb - ab * ab;
    if (std::fabs(det) > 1e-4f) {
      float e0[3], e1[3];
      for (int k = 0; k < 3; ++k) { e0[k] = std::clamp((ax[k] * bb - bx[k] * ab) / det, 0.0f, 255.0f); e1[k] = std::clamp((bx[k] * aa - ax[k] * ab) / det, 0.0f, 255.0f); }
      const uint32_t n0 = To565(e0[0], e0[1], e0[2]), n1 = To565(e1[0], e1[1], e1[2]);
      uint32_t more;
      if (const int e = choose(n0, n1, more); e < error) { error = e; c0 = n0; c1 = n1; bits = more; }
    }
  }
  if (c0 < c1) { std::swap(c0, c1); bits ^= 0x55555555; }
  else if (c0 == c1) bits = 0;  // equal ends would make the fourth colour clear
  const uint8_t b[8] = {uint8_t(c0), uint8_t(c0 >> 8), uint8_t(c1), uint8_t(c1 >> 8), uint8_t(bits), uint8_t(bits >> 8), uint8_t(bits >> 16), uint8_t(bits >> 24)};
  for (int i = 0; i < 8; ++i) out[i] = b[i ^ 1];
}
inline Image Half(const Image& in) {
  Image out(std::max(1, in.width / 2), std::max(1, in.height / 2));
  Rows(out.height, [&](int first, int end) {
    for (int y = first; y < end; ++y) for (int x = 0; x < out.width; ++x) {
      int s[4]{};
      for (int k = 0; k < 4; ++k) {
        const auto& t = in.At(std::min(in.width - 1, x * 2 + (k & 1)), std::min(in.height - 1, y * 2 + (k >> 1)));
        s[0] += t.r; s[1] += t.g; s[2] += t.b; s[3] += t.a;
      }
      out.At(x, y) = {uint8_t((s[0] + 2) / 4), uint8_t((s[1] + 2) / 4), uint8_t((s[2] + 2) / 4), uint8_t((s[3] + 2) / 4)};
    }
  });
  return out;
}
// The pictures of the menus: 8_8_8_8, one level, with its transparency.
inline std::vector<uint8_t> WritePlain(const Image& image) {
  const uint32_t pitch = (uint32_t(image.width) + 31) & ~31u, rows = (uint32_t(image.height) + 31) & ~31u, size = (pitch * rows * 4 + 4095) & ~4095u;
  std::vector<uint8_t> out;
  for (const uint32_t v : {uint32_t(image.width), uint32_t(image.height), 1u, kPlain, size}) PutWord(out, v);
  out.resize(20 + size);
  Rows(image.height, [&](int first, int end) {
    for (int y = first; y < end; ++y) for (int x = 0; x < image.width; ++x) {
      const auto& p = image.At(x, y);
      uint8_t* to = out.data() + 20 + Tiled(uint32_t(x), uint32_t(y), pitch, 2);
      to[0] = p.a; to[1] = p.r; to[2] = p.g; to[3] = p.b;
    }
  });
  return out;
}
// DXT1 with all its levels, ready for the game.
inline std::vector<uint8_t> Write(const Image& image) {
  const int count = Log2(std::max(image.width, image.height)) + 1;
  uint32_t size = 0;
  const auto levels = Levels(image.width, image.height, count, 3, &size);
  std::vector<uint8_t> out;
  for (const uint32_t v : {uint32_t(image.width), uint32_t(image.height), uint32_t(count), kDxt1, size}) PutWord(out, v);
  out.resize(20 + size);
  Image small;
  const Image* from = &image;
  for (const auto& level : levels) {
    if (&level != &levels[0]) { small = Half(*from); from = &small; }
    const int bw = std::max(1, (level.width + 3) / 4), bh = std::max(1, (level.height + 3) / 4);
    Rows(bh, [&](int first, int end) {
      for (int by = first; by < end; ++by) for (int bx = 0; bx < bw; ++bx) {
        std::array<Rgba, 16> b;
        for (int i = 0; i < 16; ++i) b[i] = from->At(std::min(level.width - 1, bx * 4 + (i & 3)), std::min(level.height - 1, by * 4 + (i >> 2)));
        Block(b, out.data() + 20 + level.offset + Tiled(bx + level.x, by + level.y, level.pitch, 3));
      }
    });
  }
  return out;
}
}  // namespace ht::texture
