#pragma once
// The paint of a boat: three colours, stickers and the name on the hull, over a skin of the game. Pure: images and models
// in, an image out. The garage, the launcher and the tests share it.
//
// What is paint? The skins of a boat share one sheet, and the parts that no skin changes are metal, glass, engines and
// lights: what differs between skins is paint (Surface). Its colours are gathered in three groups, the largest first.
// Left and right often share the same piece of the sheet: Widen gives each side its own, so a sticker stays on its side.

#include <functional>
#include <map>
#include <memory>
#include <string>

#include "ht_model.h"
#include "ht_texture.h"

namespace ht::paint {
using model::Vec;
using texture::Image;
using texture::Rgba;

struct Sticker {
  std::string image;            // "lib:<name>", "png:<name>" or "text:<words>"
  Vec at, facing{0, 0, 1};      // on the boat at rest: where, and which way it looks
  float size = 1, turn = 0;     // width in metres, degrees
  float opacity = 1;
  bool mirror = false;
  int bone = 0;                 // the part in its middle; a hatch or a flap under it carries its own piece when it opens
  uint32_t tint = 0xFFFFFF;     // of the library and of texts
  bool operator==(const Sticker& o) const {
    return image == o.image && at.x == o.at.x && at.y == o.at.y && at.z == o.at.z && facing.x == o.facing.x && facing.y == o.facing.y && facing.z == o.facing.z &&
           size == o.size && turn == o.turn && opacity == o.opacity && mirror == o.mirror && bone == o.bone && tint == o.tint;
  }
};
inline constexpr int kColours = 3;  // main, secondary, detail
struct Design {
  std::array<int32_t, kColours> colours{-1, -1, -1};  // 0xRRGGBB, -1: as in the skin
  std::vector<Sticker> stickers;                      // the last one is on top
  bool clean = false;                                 // a plain hull, in the main colour: the drawing of the skin and its lettering are gone
  bool operator==(const Design&) const = default;
  bool Empty() const { return *this == Design{}; }
};

struct Lab { float l = 0, a = 0, b = 0; };
inline float Linear(uint8_t v) {
  static const auto table = [] { std::array<float, 256> t; for (int i = 0; i < 256; ++i) t[i] = i <= 10 ? i / 255.0f / 12.92f : std::pow((i / 255.0f + 0.055f) / 1.055f, 2.4f); return t; }();
  return table[v];
}
inline uint8_t Gamma(float v) {
  static const auto table = [] { std::array<uint8_t, 4097> t; for (int i = 0; i <= 4096; ++i) { const float x = i / 4096.0f; t[i] = uint8_t(std::lround(255 * (x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f))); } return t; }();
  return table[size_t(std::clamp(v, 0.0f, 1.0f) * 4096 + 0.5f)];
}
inline Lab ToLab(Rgba c) {
  const float r = Linear(c.r), g = Linear(c.g), b = Linear(c.b);
  const float l = std::cbrt(0.4122214708f * r + 0.5363325363f * g + 0.0514459929f * b), m = std::cbrt(0.2119034982f * r + 0.6806995451f * g + 0.1073969566f * b),
              s = std::cbrt(0.0883024619f * r + 0.2817188376f * g + 0.6299787005f * b);
  return {0.2104542553f * l + 0.7936177850f * m - 0.0040720468f * s, 1.9779984951f * l - 2.4285922050f * m + 0.4505937099f * s, 0.0259040371f * l + 0.7827717662f * m - 0.8086757660f * s};
}
inline Rgba FromLab(Lab c) {
  const float l = c.l + 0.3963377774f * c.a + 0.2158037573f * c.b, m = c.l - 0.1055613458f * c.a - 0.0638541728f * c.b, s = c.l - 0.0894841775f * c.a - 1.2914855480f * c.b;
  const float x = l * l * l, y = m * m * m, z = s * s * s;
  return {Gamma(4.0767416621f * x - 3.3077115913f * y + 0.2309699292f * z), Gamma(-1.2684380046f * x + 2.6097574011f * y - 0.3413193965f * z), Gamma(-0.0041960863f * x - 0.7034186147f * y + 1.7076147010f * z), 255};
}
inline Rgba FromHex(uint32_t c) { return {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c), 255}; }
inline float Apart(Lab a, Lab b) { return (a.l - b.l) * (a.l - b.l) * 0.7f + ((a.a - b.a) * (a.a - b.a) + (a.b - b.b) * (a.b - b.b)) * 4; }  // the hue tells two paints apart more than the light

// ---- what is paint -----------------------------------------------------------------------------------------------
// 0 to 255 at each pixel: how much it changes from skin to skin. With a single skin, everything is.
inline std::vector<uint8_t> Surface(const std::vector<const Image*>& skins) {
  const int w = skins[0]->width, h = skins[0]->height;
  std::vector<uint8_t> raw(size_t(w) * h, 255);
  if (skins.size() < 2) return raw;
  texture::Rows(h, [&](int first, int end) {
    for (int y = first; y < end; ++y) for (int x = 0; x < w; ++x) {
      uint8_t low[3]{255, 255, 255}, high[3]{};
      for (const auto* s : skins) {
        if (s->width != w || s->height != h) continue;
        const auto& p = s->At(x, y);
        const uint8_t v[3] = {p.r, p.g, p.b};
        for (int k = 0; k < 3; ++k) { low[k] = std::min(low[k], v[k]); high[k] = std::max(high[k], v[k]); }
      }
      const int d = std::max({high[0] - low[0], high[1] - low[1], high[2] - low[2]});
      raw[size_t(y) * w + x] = uint8_t(std::clamp((d - 26) * 8, 0, 255));
    }
  });
  // Texts and thin lines that happen to be alike in two skins: a small closing (the largest around, then the smallest).
  const auto pass = [&](std::vector<uint8_t> in, bool largest, int r) {
    for (int axis = 0; axis < 2; ++axis) {
      std::vector<uint8_t> out(in.size());
      texture::Rows(h, [&](int first, int end) {
        for (int y = first; y < end; ++y) for (int x = 0; x < w; ++x) {
          uint8_t v = largest ? 0 : 255;
          for (int k = -r; k <= r; ++k) {
            const uint8_t s = axis ? in[size_t(std::clamp(y + k, 0, h - 1)) * w + x] : in[size_t(y) * w + std::clamp(x + k, 0, w - 1)];
            v = largest ? std::max(v, s) : std::min(v, s);
          }
          out[size_t(y) * w + x] = v;
        }
      });
      in = std::move(out);
    }
    return in;
  };
  const int r = std::max(1, w / 340);
  return pass(pass(std::move(raw), true, r), false, r);
}

struct Palette { std::array<Lab, kColours> colour; std::array<float, kColours> share{}; };
// `seen`: where on the sheet to look, as fractions; the colours are then the ones that show on the boat, not the ones that fill the sheet.
inline Palette Colours(const Image& image, const std::vector<uint8_t>& surface, const std::vector<std::array<float, 2>>& seen = {}) {
  std::vector<Lab> samples;
  for (const auto& [u, v] : seen) {
    const int x = std::clamp(int((u - std::floor(u)) * image.width), 0, image.width - 1), y = std::clamp(int((v - std::floor(v)) * image.height), 0, image.height - 1);
    if (surface[size_t(y) * image.width + x] > 160) samples.push_back(ToLab(image.At(x, y)));
  }
  if (samples.size() < 500) samples.clear();
  const int step = std::max(1, image.width / 170);
  if (samples.empty()) for (int y = step / 2; y < image.height; y += step) for (int x = step / 2; x < image.width; x += step)
    if (surface[size_t(y) * image.width + x] > 160) samples.push_back(ToLab(image.At(x, y)));
  Palette p;
  if (samples.empty()) return p;
  // The most common colour first, then what is distant from the ones already there and common too.
  std::array<Lab, kColours> c{};
  for (int k = 0; k < kColours; ++k) {
    float best = -1;
    for (size_t i = 0; i < samples.size(); i += std::max<size_t>(1, samples.size() / 240)) {
      float score = 0, distant = 1e9f;
      for (int j = 0; j < k; ++j) distant = std::min(distant, Apart(samples[i], c[j]));
      for (size_t j = 0; j < samples.size(); j += std::max<size_t>(1, samples.size() / 600)) score += Apart(samples[i], samples[j]) < 0.006f;
      if (k) score *= std::min(distant, 0.12f);
      if (score > best) { best = score; c[k] = samples[i]; }
    }
  }
  std::array<float, kColours> n{};
  for (int round = 0; round < 12; ++round) {
    std::array<Lab, kColours> sum{};
    n = {};
    for (const auto& s : samples) {
      int closest = 0;
      for (int k = 1; k < kColours; ++k) if (Apart(s, c[k]) < Apart(s, c[closest])) closest = k;
      if (Apart(s, c[closest]) > 0.08f) continue;  // the few odd colours do not pull a group
      sum[closest].l += s.l; sum[closest].a += s.a; sum[closest].b += s.b; ++n[closest];
    }
    for (int k = 0; k < kColours; ++k) if (n[k]) c[k] = {sum[k].l / n[k], sum[k].a / n[k], sum[k].b / n[k]};
  }
  std::array<int, kColours> order{0, 1, 2};
  std::sort(order.begin(), order.end(), [&](int a, int b) { return n[a] > n[b]; });
  for (int k = 0; k < kColours; ++k) { p.colour[k] = c[order[k]]; p.share[k] = n[order[k]] / samples.size(); }
  return p;
}

inline Image Recolour(const Image& in, const std::vector<uint8_t>& surface, const Palette& palette, const Design& design) {
  bool any = false;
  std::array<Lab, kColours> to;
  for (int k = 0; k < kColours; ++k) { any |= design.colours[k] >= 0; to[k] = design.colours[k] >= 0 ? ToLab(FromHex(uint32_t(design.colours[k]))) : palette.colour[k]; }
  if (!any && !design.clean) return in;
  Image out = in;
  texture::Rows(in.height, [&](int first, int end) {
    for (int y = first; y < end; ++y) for (int x = 0; x < in.width; ++x) {
      const size_t i = size_t(y) * in.width + x;
      if (!surface[i]) continue;
      Lab p = ToLab(in.pixels[i]);
      if (design.clean) {  // one colour all over; the relief of the hull still shades it
        const int m = surface[i];
        const Rgba made = FromLab(to[0]);
        auto& o = out.pixels[i];
        o.r = uint8_t((o.r * (255 - m) + made.r * m) / 255); o.g = uint8_t((o.g * (255 - m) + made.g * m) / 255); o.b = uint8_t((o.b * (255 - m) + made.b * m) / 255);
        continue;
      }
      std::array<float, kColours> w;
      float all = 0, nearest = 1e9f;
      for (int k = 0; k < kColours; ++k) nearest = std::min(nearest, Apart(p, palette.colour[k]));
      for (int k = 0; k < kColours; ++k) { w[k] = std::exp((nearest - Apart(p, palette.colour[k])) * 160); all += w[k]; }
      Lab n;
      for (int k = 0; k < kColours; ++k) {
        w[k] /= all;
        if (design.colours[k] < 0) { n.l += p.l * w[k]; n.a += p.a * w[k]; n.b += p.b * w[k]; continue; }
        const float dl = p.l - palette.colour[k].l;  // the drawing over the paint: shades, scratches, highlights
        n.l += (to[k].l + dl * (dl > 0 ? 1 - 0.4f * to[k].l : 0.35f + 0.65f * to[k].l)) * w[k];
        n.a += (to[k].a + (p.a - palette.colour[k].a) * 0.25f) * w[k];
        n.b += (to[k].b + (p.b - palette.colour[k].b) * 0.25f) * w[k];
      }
      n.l = std::clamp(n.l, 0.0f, 1.0f);
      const Rgba made = FromLab(n);
      const int m = surface[i];
      auto& o = out.pixels[i];
      o.r = uint8_t((o.r * (255 - m) + made.r * m) / 255); o.g = uint8_t((o.g * (255 - m) + made.g * m) / 255); o.b = uint8_t((o.b * (255 - m) + made.b * m) / 255);
    }
  });
  return out;
}

// ---- each side its own piece of the sheet ------------------------------------------------------------------------
// The sheet is twice as wide: the triangles of the left (x < 0) use the second half. A second half equal to the first
// looks exactly as before, also where the sheet repeats.
inline model::Model Widen(const model::Model& in) {
  model::Model out = in;
  std::vector<int> twin(in.vertices.size(), -1);
  std::vector<uint8_t> used(in.vertices.size(), 0);
  std::vector<uint8_t> left(in.indices.size() / 3);
  for (size_t t = 0; t < left.size(); ++t) {
    float x = 0;
    for (int k = 0; k < 3; ++k) x += in.vertices[in.indices[t * 3 + k]].at.x;
    left[t] = x < 0;
    if (!left[t]) for (int k = 0; k < 3; ++k) used[in.indices[t * 3 + k]] = 1;
  }
  for (auto& v : out.vertices) v.u *= 0.5f;
  for (size_t t = 0; t < left.size(); ++t) {
    if (!left[t]) continue;
    for (int k = 0; k < 3; ++k) {
      auto& i = out.indices[t * 3 + k];
      const int from = in.indices[t * 3 + k];
      if (twin[from] < 0) {
        if (used[from] && out.vertices.size() < 65535) {
          twin[from] = int(out.vertices.size());
          out.vertices.push_back(out.vertices[from]);
        } else twin[from] = from;
        out.vertices[twin[from]].u += 0.5f;
      }
      i = uint16_t(twin[from]);
    }
  }
  for (auto& p : out.parts) {
    uint32_t low = 65535, high = 0;
    for (uint32_t i = p.first_index; i < p.first_index + p.triangles * 3 && i < out.indices.size(); ++i) { low = std::min<uint32_t>(low, out.indices[i]); high = std::max<uint32_t>(high, out.indices[i]); }
    p.first_vertex = low; p.last_vertex = high;
  }
  return out;
}
inline Image Twice(const Image& in) {
  Image out(in.width * 2, in.height);
  for (int y = 0; y < in.height; ++y) for (int k = 0; k < 2; ++k) std::copy_n(&in.At(0, y), in.width, &out.At(k * in.width, y));
  return out;
}
// The same for a texture of the game as it is, block by block: the relief (DXN) and the shine of the hull.
inline std::vector<uint8_t> TwiceFile(std::span<const uint8_t> file) {
  if (file.size() < 20) return {};
  const uint32_t w = texture::Word(&file[0]), h = texture::Word(&file[4]), count = texture::Word(&file[8]), format = texture::Word(&file[12]);
  const uint32_t log2_bytes = (format & 0x3F) == 0x12 ? 3 : 4;
  const uint32_t kind = format & 0x3F;  // DXT1, DXT5 (0x14), DXN (0x31)
  if ((kind != 0x12 && kind != 0x14 && kind != 0x31) || w > 2048 || h > 2048 || !w || !h || (w & (w - 1)) || (h & (h - 1))) return {};
  uint32_t size = 0, from_size = 0;
  const auto from = texture::Levels(int(w), int(h), int(count), log2_bytes, &from_size), to = texture::Levels(int(w) * 2, int(h), int(count), log2_bytes, &size);
  if (20 + from_size > file.size()) return {};
  std::vector<uint8_t> out;
  for (const uint32_t v : {w * 2, h, count, format, size}) texture::PutWord(out, v);
  out.resize(20 + size);
  const uint32_t n = 1u << log2_bytes;
  for (size_t i = 0; i < to.size(); ++i) {
    const uint32_t fw = std::max(1, (from[i].width + 3) / 4), tw = std::max(1, (to[i].width + 3) / 4), th = std::max(1, (to[i].height + 3) / 4);
    for (uint32_t y = 0; y < th; ++y) for (uint32_t x = 0; x < tw; ++x)
      std::memcpy(out.data() + 20 + to[i].offset + texture::Tiled(x + to[i].x, y + to[i].y, to[i].pitch, log2_bytes),
                  file.data() + 20 + from[i].offset + texture::Tiled(x % fw + from[i].x, y + from[i].y, from[i].pitch, log2_bytes), n);
  }
  return out;
}

inline Image Enlarge(const Image& in, int times) {  // smooth
  if (times <= 1) return in;
  Image out(in.width * times, in.height * times);
  const auto weight = [](float t, float w[4]) { const float a = t * t, b = a * t; w[0] = -0.5f * b + a - 0.5f * t; w[1] = 1.5f * b - 2.5f * a + 1; w[2] = -1.5f * b + 2 * a + 0.5f * t; w[3] = 0.5f * b - 0.5f * a; };
  texture::Rows(out.height, [&](int first, int end) {
    for (int y = first; y < end; ++y) {
      const float fy = (y + 0.5f) / times - 0.5f; const int y0 = int(std::floor(fy)); float wy[4]; weight(fy - y0, wy);
      for (int x = 0; x < out.width; ++x) {
        const float fx = (x + 0.5f) / times - 0.5f; const int x0 = int(std::floor(fx)); float wx[4]; weight(fx - x0, wx);
        float s[3]{};
        for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
          const auto& p = in.At((x0 + i - 1 + in.width) % in.width, (y0 + j - 1 + in.height) % in.height);
          const float w = wx[i] * wy[j];
          s[0] += p.r * w; s[1] += p.g * w; s[2] += p.b * w;
        }
        const auto byte = [](float v) { return uint8_t(std::clamp(v + 0.5f, 0.0f, 255.0f)); };
        out.At(x, y) = {byte(s[0]), byte(s[1]), byte(s[2]), 255};
      }
    }
  });
  return out;
}

// ---- stickers ----------------------------------------------------------------------------------------------------
inline Rgba Clear(const Image& t, float u, float v, float blur) {  // u, v from 0 to 1; outside is clear; premultiplied average over `blur` pixels
  const int n = std::clamp(int(std::ceil(blur)), 1, 6);
  float s[4]{};
  for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
    const float x = u * t.width + ((i + 0.5f) / n - 0.5f) * blur - 0.5f, y = v * t.height + ((j + 0.5f) / n - 0.5f) * blur - 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    for (int k = 0; k < 4; ++k) {
      const int px = x0 + (k & 1), py = y0 + (k >> 1);
      if (px < 0 || py < 0 || px >= t.width || py >= t.height) continue;
      const auto& p = t.At(px, py);
      const float w = (k & 1 ? x - x0 : 1 - x + x0) * (k >> 1 ? y - y0 : 1 - y + y0) * p.a;
      s[0] += p.r * w; s[1] += p.g * w; s[2] += p.b * w; s[3] += w;
    }
  }
  if (s[3] < 1e-3f) return {0, 0, 0, 0};
  return {uint8_t(s[0] / s[3] + 0.5f), uint8_t(s[1] / s[3] + 0.5f), uint8_t(s[2] / s[3] + 0.5f), uint8_t(std::min(255.0f, s[3] / (n * n) + 0.5f))};
}
struct Frame { Vec right, up, out; };  // of a sticker, seen from outside; up is the sky, or the bow on a deck
inline Frame FrameOf(const Sticker& s) {
  Frame f;
  f.out = model::Unit(s.facing);
  const Vec sky = std::fabs(f.out.z) > 0.8f ? Vec{0, f.out.z > 0 ? 1.0f : -1.0f, 0} : Vec{0, 0, 1};
  const Vec right = model::Unit(model::Cross(sky, f.out)), up = model::Cross(f.out, right);
  const float a = s.turn * 3.14159265f / 180, c = std::cos(a), n = std::sin(a);
  f.right = right * c + up * n;
  f.up = up * c - right * n;
  return f;
}
// The seams, scratches and dirt of the sheet, as how much lighter or darker each pixel is than those around it (128 is the same).
// A sticker keeps them, so it looks like paint on the hull and not like something laid over it.
inline std::vector<uint8_t> Wear(const Image& in) {
  const int w = in.width, h = in.height, r = std::max(2, w / 256);
  std::vector<float> light(in.pixels.size()), row(light.size()), around(light.size());
  for (size_t i = 0; i < light.size(); ++i) light[i] = in.pixels[i].r * 0.3f + in.pixels[i].g * 0.59f + in.pixels[i].b * 0.11f + 12;
  const auto blur = [&](const std::vector<float>& from, std::vector<float>& to, int n, int lines, size_t step, size_t next) {
    for (int l = 0; l < lines; ++l) {
      const size_t at = l * next;
      float sum = 0;
      for (int k = -r; k <= r; ++k) sum += from[at + size_t((k + n) % n) * step];
      for (int i = 0; i < n; ++i) { to[at + i * step] = sum / (2 * r + 1); sum += from[at + size_t((i + r + 1) % n) * step] - from[at + size_t((i - r + n) % n) * step]; }
    }
  };
  blur(light, row, w, h, 1, size_t(w));
  blur(row, around, h, w, size_t(w), 1);
  std::vector<uint8_t> out(light.size());
  for (size_t i = 0; i < out.size(); ++i) out[i] = uint8_t(128 * std::clamp(std::sqrt(light[i] / around[i]), 0.72f, 1.16f) + 0.5f);
  return out;
}
using Library = std::function<std::shared_ptr<const Image>(const Sticker&)>;
// On `sheet`, the sheet of `m` (already widened, if it is to be).
inline void Stick(Image& sheet, const model::Model& m, const std::vector<Sticker>& stickers, const Library& library) {
  const auto wear = stickers.empty() ? std::vector<uint8_t>() : Wear(sheet);
  for (const auto& s : stickers) {
    const auto image = library(s);
    if (!image || image->width < 1 || s.size <= 0) continue;
    const Frame f = FrameOf(s);
    const float tall = s.size * image->height / image->width, reach = std::max(0.35f, std::max(s.size, tall) * 0.6f);
    const bool side = std::fabs(f.out.x) > 0.6f;
    std::vector<size_t> found;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const model::Vertex* v[3] = {&m.vertices[m.indices[t]], &m.vertices[m.indices[t + 1]], &m.vertices[m.indices[t + 2]]};
      if (side && (v[0]->at.x + v[1]->at.x + v[2]->at.x) * s.at.x < 0) continue;
      if (model::Dot(v[0]->normal + v[1]->normal + v[2]->normal, f.out) < 0.75f) continue;  // turned away
      float low[3] = {1e9f, 1e9f, 1e9f}, high[3] = {-1e9f, -1e9f, -1e9f};
      for (const auto* p : v) {
        const Vec d = p->at - s.at;
        const float c[3] = {model::Dot(d, f.right), model::Dot(d, f.up), model::Dot(d, f.out)};
        for (int k = 0; k < 3; ++k) { low[k] = std::min(low[k], c[k]); high[k] = std::max(high[k], c[k]); }
      }
      if (high[0] < -s.size / 2 || low[0] > s.size / 2 || high[1] < -tall / 2 || low[1] > tall / 2 || high[2] < -reach || low[2] > reach) continue;
      found.push_back(t);
    }
    // What is under another surface is not painted (the inside of a wing, the deck below a canopy): a map of depth, seen from the sticker.
    const int side_of_map = 128;
    std::vector<float> top(size_t(side_of_map) * side_of_map, -1e9f);
    const float extent = std::max(s.size, tall);
    const auto cell = [&](Vec p, float& x, float& y) { const Vec d = p - s.at; x = (model::Dot(d, f.right) / extent + 0.5f) * side_of_map; y = (model::Dot(d, f.up) / extent + 0.5f) * side_of_map; return model::Dot(d, f.out); };
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      float x[3], y[3], z[3];
      for (int k = 0; k < 3; ++k) z[k] = cell(m.vertices[m.indices[t + k]].at, x[k], y[k]);
      if (std::max({z[0], z[1], z[2]}) < -reach || std::min({z[0], z[1], z[2]}) > reach) continue;
      const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
      if (std::fabs(area) < 1e-7f) continue;
      const int x0 = std::max(0, int(std::floor(std::min({x[0], x[1], x[2]})))), x1 = std::min(side_of_map - 1, int(std::max({x[0], x[1], x[2]})));
      const int y0 = std::max(0, int(std::floor(std::min({y[0], y[1], y[2]})))), y1 = std::min(side_of_map - 1, int(std::max({y[0], y[1], y[2]})));
      for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i) {
        const float px = i + 0.5f, py = j + 0.5f;
        const float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area, b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area, c = 1 - a - b;
        if (a < 0 || b < 0 || c < 0) continue;
        const float d = a * z[0] + b * z[1] + c * z[2];
        if (d <= reach) top[size_t(j) * side_of_map + i] = std::max(top[size_t(j) * side_of_map + i], d);
      }
    }
    std::vector<uint8_t> done(sheet.pixels.size(), 0);  // the edge goes a little past the triangle, never twice on a pixel
    const auto draw = [&](size_t t, float past) {
      const model::Vertex* v[3] = {&m.vertices[m.indices[t]], &m.vertices[m.indices[t + 1]], &m.vertices[m.indices[t + 2]]};
      const float bu = std::floor(std::min({v[0]->u, v[1]->u, v[2]->u})), bv = std::floor(std::min({v[0]->v, v[1]->v, v[2]->v}));
      float x[3], y[3];
      for (int k = 0; k < 3; ++k) { x[k] = (v[k]->u - bu) * sheet.width; y[k] = (v[k]->v - bv) * sheet.height; }
      const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
      if (std::fabs(area) < 0.01f) return;
      const int x0 = int(std::floor(std::min({x[0], x[1], x[2]}) - past)), x1 = int(std::ceil(std::max({x[0], x[1], x[2]}) + past));
      const int y0 = int(std::floor(std::min({y[0], y[1], y[2]}) - past)), y1 = int(std::ceil(std::max({y[0], y[1], y[2]}) + past));
      float edge[3];  // how much of each weight one pixel is
      for (int k = 0; k < 3; ++k) { const int a = (k + 1) % 3, b = (k + 2) % 3; edge[k] = std::hypot(x[a] - x[b], y[a] - y[b]) / std::fabs(area) * past; }
      // How many pixels of the image one of the sheet covers.
      const Vec along = (v[1]->at - v[0]->at) * ((y[2] - y[0]) / area) + (v[2]->at - v[0]->at) * (-(y[1] - y[0]) / area);
      const Vec down = (v[2]->at - v[0]->at) * ((x[1] - x[0]) / area) + (v[1]->at - v[0]->at) * (-(x[2] - x[0]) / area);
      const float blur = std::max(std::sqrt(model::Dot(along, along)), std::sqrt(model::Dot(down, down))) / s.size * image->width;
      for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i) {
        const float px = i + 0.5f, py = j + 0.5f;
        const float a = ((x[1] - px) * (y[2] - py) - (x[2] - px) * (y[1] - py)) / area, b = ((x[2] - px) * (y[0] - py) - (x[0] - px) * (y[2] - py)) / area, c = 1 - a - b;
        if (a < -edge[0] || b < -edge[1] || c < -edge[2]) continue;
        const size_t at = size_t(((j % sheet.height) + sheet.height) % sheet.height) * sheet.width + size_t(((i % sheet.width) + sheet.width) % sheet.width);
        if (done[at]) continue;
        const Vec p = v[0]->at * a + v[1]->at * b + v[2]->at * c, d = p - s.at;
        float u = model::Dot(d, f.right) / s.size + 0.5f, w = 0.5f - model::Dot(d, f.up) / tall;
        if (u < -0.02f || u > 1.02f || w < -0.02f || w > 1.02f) continue;
        float mx, my;
        const float depth = cell(p, mx, my), above = top[size_t(std::clamp(int(my), 0, side_of_map - 1)) * side_of_map + std::clamp(int(mx), 0, side_of_map - 1)];
        if (std::fabs(depth) > reach || above > depth + 0.06f + extent * 0.03f) continue;
        done[at] = 1;
        if (s.mirror) u = 1 - u;
        const Rgba k = Clear(*image, u, w, blur);
        const float o = k.a / 255.0f * s.opacity;
        auto& to = sheet.pixels[at];
        const float worn = wear[at] / 128.0f;
        const auto mix = [&](uint8_t from, uint8_t with, int tint) { return uint8_t(from + (std::min(255.0f, with * tint / 255.0f * worn) - from) * o + 0.5f); };
        to.r = mix(to.r, k.r, s.tint >> 16 & 255); to.g = mix(to.g, k.g, s.tint >> 8 & 255); to.b = mix(to.b, k.b, s.tint & 255);
      }
    };
    for (const size_t t : found) draw(t, 0);
    for (const size_t t : found) draw(t, 2.0f);
  }
}
}  // namespace ht::paint
