#pragma once
// The pieces the menus of Reworked are drawn with, in the style of the game's own: silver strips with a slanted end, blue
// glass, gold. They are made here, at the size of the place they fill, and served to the game as textures (ht_assets.h).
#include <algorithm>
#include <bit>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "ht_assets.h"
#include "ht_texture.h"

namespace ht::art {
using texture::Image;
using texture::Rgba;
struct Point { float x, y; };
struct Ink { float r, g, b, a = 1; };  // 0 to 255, and 0 to 1
inline Ink Mix(const Ink& a, const Ink& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
inline void Over(Rgba& to, const Ink& c, float cover) {
  const float a = std::clamp(c.a * cover, 0.0f, 1.0f), under = to.a / 255.0f * (1 - a), all = a + under;
  if (all <= 0) return;
  const auto put = [&](uint8_t old, float now) { return uint8_t(std::clamp((now * a + old * under) / all + 0.5f, 0.0f, 255.0f)); };
  to = {put(to.r, c.r), put(to.g, c.g), put(to.b, c.b), uint8_t(all * 255 + 0.5f)};
}
// Drawn in the units of the screen (1280 x 720), kept in more pixels than that.
class Canvas {
 public:
  Canvas(float width, float height) : w(width), h(height), image(Side(width), Side(height), Rgba{0, 0, 0, 0}) {}
  // A convex shape, clockwise, from one colour at its top to another at its bottom. `band`: only an edge this thick.
  void Shape(const std::vector<Point>& p, const Ink& top, const Ink& bottom, float band = 0) {
    float y0 = 1e9f, y1 = -1e9f, x0 = 1e9f, x1 = -1e9f;
    for (const auto& q : p) { y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); }
    std::vector<std::array<float, 3>> sides;
    for (size_t i = 0; i < p.size(); ++i) {
      const auto &a = p[i], &b = p[(i + 1) % p.size()];
      const float dx = b.x - a.x, dy = b.y - a.y, n = std::max(1e-6f, std::hypot(dx, dy));
      sides.push_back({dy / n, -dx / n, (dy * a.x - dx * a.y) / n});
    }
    Each(x0 - 1, y0 - 1, x1 + 1, y1 + 1, [&](Rgba& to, float x, float y, float pixel) {
      float d = -1e9f;
      for (const auto& s : sides) d = std::max(d, s[0] * x + s[1] * y - s[2]);
      float cover = std::clamp(0.5f - d / pixel, 0.0f, 1.0f);
      if (band > 0) cover *= std::clamp(0.5f + (d + band) / pixel, 0.0f, 1.0f);
      if (cover > 0) Over(to, Mix(top, bottom, std::clamp((y - y0) / std::max(1e-6f, y1 - y0), 0.0f, 1.0f)), cover);
    });
  }
  void Disc(float cx, float cy, float r, const Ink& c, float soft = 0) {
    Each(cx - r - soft, cy - r - soft, cx + r + soft, cy + r + soft, [&](Rgba& to, float x, float y, float pixel) {
      const float d = std::hypot(x - cx, y - cy) - r, edge = std::max(pixel, soft);
      Over(to, c, std::clamp(0.5f - d / edge, 0.0f, 1.0f));
    });
  }
  // A word made by stickers::Words (white ink over a dark edge) in colours, from one at its top to another at its bottom.
  void Word(const Image& word, float x, float y, float width, float height, const Ink& top, const Ink& bottom, const Ink& edge) {
    if (!word.width || !word.height) return;
    const float kx = word.width / width, ky = word.height / height;
    Each(x, y, x + width, y + height, [&](Rgba& to, float px, float py, float pixel) {
      float ink = 0, all = 0;
      const int n = 4;
      for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
        const int u = int((px - x + ((i + 0.5f) / n - 0.5f) * pixel) * kx), v = int((py - y + ((j + 0.5f) / n - 0.5f) * pixel) * ky);
        if (u < 0 || v < 0 || u >= word.width || v >= word.height) continue;
        const auto& p = word.At(u, v);
        ink += p.r / 255.0f; all += std::min(1.0f, p.a / 255.0f * 1.6f);
      }
      ink /= n * n; all /= n * n;
      if (all <= 0) return;
      Over(to, edge, all);
      Over(to, Mix(top, bottom, std::clamp((py - y) / height, 0.0f, 1.0f)), ink);
    });
  }
  // Any picture: `ink` gives the colour of a point, and sixteen points make a pixel.
  template <typename F>
  void Fill(float x0, float y0, float x1, float y1, const F& ink) {
    Each(x0, y0, x1, y1, [&](Rgba& to, float x, float y, float) {
      const float sx = w / image.width / 4, sy = h / image.height / 4;
      Ink sum{0, 0, 0, 0};
      for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
        const Ink c = ink(x + (i - 1.5f) * sx, y + (j - 1.5f) * sy);
        sum.r += c.r * c.a; sum.g += c.g * c.a; sum.b += c.b * c.a; sum.a += c.a;
      }
      if (sum.a > 0) Over(to, {sum.r / sum.a, sum.g / sum.a, sum.b / sum.a, sum.a / 16}, 1);
    });
  }
  float w, h;
  Image image;

 private:
  static int Side(float v) { return int(std::bit_ceil(unsigned(std::clamp(int(v * 1.4f), 32, 2048)))); }
  template <typename F>
  void Each(float x0, float y0, float x1, float y1, const F& f) {
    const float sx = w / image.width, sy = h / image.height, pixel = std::max(sx, sy);
    const int a = std::clamp(int(x0 / sx) - 1, 0, image.width), b = std::clamp(int(x1 / sx) + 2, 0, image.width);
    const int top = std::clamp(int(y0 / sy) - 1, 0, image.height), end = std::clamp(int(y1 / sy) + 2, 0, image.height);
    for (int y = top; y < end; ++y) for (int x = a; x < b; ++x) f(image.At(x, y), (x + 0.5f) * sx, (y + 0.5f) * sy, pixel);
  }
};
// The name of a texture drawn by `draw` over width x height; made the first time the game asks for it.
inline std::string Use(const std::string& name, float width, float height, std::function<void(Canvas&)> draw) {
  const auto full = "Rw/U/" + name + "_" + std::to_string(int(width)) + "x" + std::to_string(int(height));
  if (!assets::Find(full))
    assets::Add(full, {"UI/StatsTickOn", [=, file = std::make_shared<std::vector<uint8_t>>()] {
      if (file->empty()) { Canvas c(width, height); draw(c); *file = texture::WritePlain(c.image); }
      return *file;
    }});
  return full;
}

inline constexpr Ink kSilverTop{250, 252, 254}, kSilverLow{198, 206, 216}, kBlueTop{58, 160, 212}, kBlueLow{14, 84, 142}, kGoldTop{255, 222, 90}, kGoldLow{226, 160, 20}, kRim{244, 248, 252, 0.95f};
// Blue glass with a silver rim, its lower corners cut like the message boxes of the game.
inline std::string Panel(float w, float h) {
  return Use("Panel", w, h, [](Canvas& c) {
    const float k = 16;
    const std::vector<Point> all = {{1, 1}, {c.w - 1, 1}, {c.w - 1, c.h - k}, {c.w - k, c.h - 1}, {k, c.h - 1}, {1, c.h - k}};
    c.Shape(all, {22, 104, 160, 0.84f}, {6, 44, 88, 0.88f});
    c.Shape({{1, 1}, {c.w - 1, 1}, {c.w - 1, 30}, {1, 46}}, {255, 255, 255, 0.20f}, {255, 255, 255, 0.05f});
    c.Shape(all, kRim, {188, 200, 214, 0.95f}, 2.5f);
  });
}
// A step of a bar that was bought: the yellow one of the game, in green.
inline std::string GreenTick() {
  return Use("TickGreen", 32, 32, [](Canvas& c) {
    const std::vector<Point> all = {{0.8f, 1.5f}, {13.2f, 1.5f}, {18.6f, 11}, {6.2f, 11}};
    c.Shape(all, {150, 240, 90}, {58, 178, 44});
    c.Shape(all, {16, 56, 22, 0.85f}, {10, 40, 16, 0.85f}, 1.2f);
  });
}
// A strip of the results table: a slanted block at the left, which holds a picture, and a slanted end.
inline std::string Card(float w, float h, bool lit) {
  return Use(lit ? "CardOn" : "CardOff", w, h, [lit](Canvas& c) {
    const float s = c.h * 0.42f, block = c.h + 8;
    const std::vector<Point> all = {{1, 1}, {c.w - 1, 1}, {c.w - 1 - s, c.h - 1}, {1, c.h - 1}}, left = {{1, 1}, {block + s, 1}, {block, c.h - 1}, {1, c.h - 1}};
    if (lit) {
      c.Shape(all, kSilverTop, kSilverLow);
      c.Shape({{1, 1}, {c.w - 1, 1}, {c.w - 1 - s * 0.5f, c.h * 0.5f}, {1, c.h * 0.5f}}, {255, 255, 255, 0.55f}, {255, 255, 255, 0.10f});
      c.Shape(left, kGoldTop, kGoldLow);
      c.Shape(all, {255, 255, 255}, {150, 162, 176}, 1.5f);
    } else {
      c.Shape(all, {20, 84, 130, 0.80f}, {8, 44, 82, 0.84f});
      c.Shape(left, {120, 134, 148, 0.75f}, {70, 82, 96, 0.80f});
      c.Shape(all, {190, 212, 230, 0.55f}, {120, 150, 178, 0.55f}, 1.5f);
    }
  });
}
// The table of the results: a dark top and light rows, one a little darker than the other.
inline std::string Table(float w, float head, float row, int rows) {
  return Use("Table" + std::to_string(int(head)) + "." + std::to_string(int(row)), w, head + row * rows, [=](Canvas& c) {
    c.Shape({{14, 0}, {c.w - 14, 0}, {c.w, 12}, {c.w, head}, {0, head}, {0, 12}}, {16, 66, 108, 0.94f}, {8, 40, 74, 0.94f});
    for (int i = 0; i < rows; ++i) {
      const float y = head + i * row;
      const Ink top = i & 1 ? Ink{222, 229, 236, 0.96f} : Ink{250, 252, 254, 0.96f}, low = i & 1 ? Ink{204, 213, 223, 0.96f} : Ink{232, 238, 244, 0.96f};
      if (i == rows - 1) c.Shape({{0, y}, {c.w, y}, {c.w, y + row - 14}, {c.w - 14, y + row}, {14, y + row}, {0, y + row - 14}}, top, low);
      else c.Shape({{0, y}, {c.w, y}, {c.w, y + row}, {0, y + row}}, top, low);
    }
    c.Shape({{0, head - 2}, {c.w, head - 2}, {c.w, head + 1}, {0, head + 1}}, kGoldTop, kGoldLow);
  });
}
// A blue plate for one big number.
inline std::string Plate(float w, float h) {
  return Use("Plate", w, h, [](Canvas& c) {
    const float s = 18;
    const std::vector<Point> all = {{1, 1}, {c.w - 1, 1}, {c.w - 1, c.h - s}, {c.w - s, c.h - 1}, {s, c.h - 1}, {1, c.h - s}};
    c.Shape(all, kBlueTop, kBlueLow);
    c.Shape({{1, 1}, {c.w - 1, 1}, {c.w - 1, c.h * 0.32f}, {1, c.h * 0.46f}}, {255, 255, 255, 0.34f}, {255, 255, 255, 0.06f});
    c.Shape(all, kRim, {176, 194, 212}, 2.5f);
  });
}
// How far something is: a dark groove in a silver frame, gold up to `part` of it.
inline std::string Bar(float w, float h, int part, int all) {
  return Use("Bar" + std::to_string(part) + "." + std::to_string(all), w, h, [=](Canvas& c) {
    const float s = c.h * 0.6f, in = 4;
    c.Shape({{1, 1}, {c.w - 1 - s, 1}, {c.w - 1, c.h - 1}, {1 + s, c.h - 1}}, kSilverTop, kSilverLow);
    const auto groove = [&](float to) { return std::vector<Point>{{in + 5, in}, {to - s, in}, {to, c.h - in}, {in + 5 + s, c.h - in}}; };
    c.Shape(groove(c.w - in - 5), {10, 36, 62}, {26, 66, 100});
    if (part > 0 && all > 0) c.Shape(groove(std::max(in + 12 + s * 2, (c.w - in - 5) * std::min(1.0f, float(part) / all))), kGoldTop, kGoldLow);
  });
}
// The frame of a value in the game's own rows, longer.
inline std::string Groove(float w, float h) {
  return Use("Groove", w, h, [](Canvas& c) {
    const float s = c.h * 0.72f;
    c.Shape({{0, 1}, {c.w - s, 1}, {c.w, c.h - 1}, {s, c.h - 1}}, kSilverTop, {206, 218, 226});
    c.Shape({{s + 4, 5}, {c.w - s - 8, 5}, {c.w - s - 4, 9}, {c.w - s - 4, c.h - 9}, {c.w - s - 8, c.h - 5}, {s + 4, c.h - 5}, {s, c.h - 9}, {s, 9}}, {18, 40, 58, 0.96f}, {30, 60, 82, 0.96f});
  });
}
// The pieces of a list that scrolls: the groove of its bar, the thumb and the arrows. The rows draw a picture as big as it
// is, so these are made at the size they have on the screen.
inline std::string Exact(const std::string& name, int side, std::function<void(Image&)> draw) {
  const auto full = "Rw/U/" + name;
  if (!assets::Find(full))
    assets::Add(full, {"UI/StatsTickOn", [=] { Image image(side, side, {0, 0, 0, 0}); draw(image); return texture::WritePlain(image); }});
  return full;
}
inline std::string Clear() { return Exact("Clear", 32, [](Image&) {}); }
inline std::string Thumb(int height) {
  return Exact("Thumb", height, [height](Image& image) {
    for (int y = 0; y < height; ++y) for (int x = 0; x < 8; ++x) if (x + y > 1 && 7 - x + y > 1 && x + height - 1 - y > 1 && 7 - x + height - 1 - y > 1) image.At(x, y) = {255, uint8_t(222 - 62 * y / height), uint8_t(90 - 70 * y / height), 255};
  });
}
inline std::string Heading() {  // dark glass under the name of a group, fading out to the left
  return Exact("Heading", 512, [](Image& image) {
    for (int y = 0; y < 31; ++y) for (int x = 100; x < 492 - (30 - y) * 2 / 3; ++x) image.At(x, y) = {8, 34, 62, uint8_t(std::min(200, (x - 100) * 200 / 160))};
  });
}
inline std::string Arrow(bool up) {
  return Exact(up ? "Up" : "Down", 32, [up](Image& image) {
    for (int y = 0; y < 14; ++y) for (int x = 0; x < 32; ++x) if (std::abs(x - 15.5f) <= float(up ? y : 13 - y)) image.At(x, y + 4) = {255, 205, 20, 255};
  });
}
inline std::string Track(float w, float h) {
  return Use("Track", w, h, [](Canvas& c) { c.Shape({{0, 0}, {c.w, 0}, {c.w, c.h}, {0, c.h}}, {10, 36, 62, 0.75f}, {10, 36, 62, 0.75f}); });
}
// The ball that shows how far an upgrade is; the clear one shows where the next step puts it.
inline std::string Ball(bool next) {
  return Use(next ? "Next" : "Ball", 24, 24, [next](Canvas& c) {
    if (next) {
      c.Disc(12, 12, 9, {255, 255, 255, 0.95f});
      c.Disc(12, 12, 6.5f, {24, 90, 140, 0.95f});
      return;
    }
    c.Disc(12, 12.6f, 10, {0, 0, 0, 0.45f}, 2);
    c.Disc(12, 12, 9.6f, {255, 255, 255});
    c.Disc(12, 12, 7.6f, {232, 92, 10});
    c.Disc(12, 11, 6.2f, {255, 150, 30}, 3);
    c.Disc(10, 9, 2.0f, {255, 255, 255, 0.85f}, 1.5f);
  });
}
// A smooth line through points given from left to right.
inline float Along(const std::vector<Point>& p, float x) {
  if (x <= p.front().x) return p.front().y;
  for (size_t i = 0; i + 1 < p.size(); ++i) {
    if (x > p[i + 1].x) continue;
    const auto slope = [&](size_t k) { const auto &a = p[k ? k - 1 : 0], &b = p[std::min(k + 1, p.size() - 1)]; return (b.y - a.y) / (b.x - a.x); };
    const float d = p[i + 1].x - p[i].x, t = (x - p[i].x) / d, u = 1 - t;
    return u * u * (1 + 2 * t) * p[i].y + t * t * (3 - 2 * t) * p[i + 1].y + d * (t * u * u * slope(i) - t * t * u * slope(i + 1));
  }
  return p.back().y;
}
// The challenge of the day: a wave of the water of the menu. 620 x 110.
inline std::string Wave() {
  return Use("Wave", 620, 110, [](Canvas& c) {
    const auto soft = [](float a, float b, float v) { const float t = std::clamp((v - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); };
    const std::vector<Point> low = {{4, 57}, {40, 53}, {76, 63}, {112, 82}, {156, 95}, {240, 101}, {350, 101}, {440, 95}, {506, 78}, {560, 57}, {616, 45}};
    const std::vector<Point> left = {{4, 57}, {34, 48}, {62, 47}, {92, 58}, {122, 78}, {156, 95}}, right = {{428, 96}, {474, 80}, {518, 59}, {564, 46}, {616, 45}};
    // the body of the water: dark at its foot, gone over the title
    c.Fill(0, 0, 620, 110, [&](float x, float y) {
      const float foot = Along(low, x), inside = soft(foot + 0.6f, foot - 0.6f, y);
      const float top = x < 156 ? Along(left, x) : x > 428 ? Along(right, x) : -1000, wing = top > -999 ? soft(top - 0.6f, top + 0.6f, y) : 0.0f;
      const float middle = soft(80, 190, x) * soft(570, 440, x);  // behind the words the water has no upper edge
      const float body = std::max(wing, middle * soft(2, 74, y));
      const float down = std::clamp((y - 30) / 70, 0.0f, 1.0f);
      return Ink{6 + 10 * (1 - down), 52 + 30 * (1 - down), 84 + 34 * (1 - down), inside * body * (0.50f + 0.22f * down)};
    });
    const auto line = [&](const std::vector<Point>& p, float strength) {
      c.Fill(p.front().x, 30, p.back().x, 110, [&](float x, float y) {
        const float at = Along(p, x), slope = Along(p, x + 0.5f) - Along(p, x - 0.5f), d = std::fabs(y - at) / std::sqrt(1 + slope * slope);
        const float ends = soft(p.front().x, p.front().x + 24, x) * soft(p.back().x, p.back().x - 24, x);
        const float core = soft(1.3f, 0.3f, d), glow = soft(7, 0, d) * 0.28f;
        return Ink{70 + 90 * core, 190 + 40 * core, 224 + 20 * core, ends * strength * std::min(1.0f, core * 0.85f + glow)};
      });
    };
    line(left, 0.95f); line(right, 0.95f); line(low, 0.75f);
  });
}
// A chequered flag in a ring with a piece for each day of the round, gold up to today. 96 x 96.
inline std::string Flag(int step, int all) {
  return Use("Flag" + std::to_string(step) + "." + std::to_string(all), 96, 96, [=](Canvas& c) {
    constexpr float kX = 48, kY = 48, kOut = 41, kIn = 36.6f, kTurn = 6.2831853f;
    c.Disc(kX, kY, 34, {4, 34, 58, 0.34f}, 14);
    c.Fill(kX - 45, kY - 45, kX + 45, kY + 45, [&](float x, float y) {
      const float dx = x - kX, dy = y - kY, r = std::hypot(dx, dy);
      if (r < kIn - 1 || r > kOut + 1) return Ink{0, 0, 0, 0};
      float turn = std::atan2(dx, -dy) / kTurn - 0.57f;  // from the top, clockwise; the first piece is at the lower left
      turn -= std::floor(turn);
      const float piece = turn * all, in = (piece - std::floor(piece)) * kTurn * r / all, edge = std::min(in, kTurn * r / all - in) - 2.6f;
      if (edge < -1) return Ink{0, 0, 0, 0};
      if (edge < 0 || r < kIn || r > kOut) return Ink{8, 34, 54, 0.75f};
      const float light = std::clamp(0.5f - (dx * 0.5f + dy) / (2 * kOut) + 0.25f * (r - kIn) / (kOut - kIn), 0.0f, 1.0f);
      return int(piece) <= step ? Mix({236, 166, 16}, {255, 222, 80}, light) : Mix({184, 196, 208}, {252, 254, 255}, light);
    });
    // the flag
    c.Fill(kX - 42, kY - 36, kX + 46, kY + 34, [&](float px, float py) {
      const float x = px - kX, y = py - kY;
      const auto wave = [](float u) { return 4.2f * std::sin(u * 6.6f + 0.5f) - 2 * u; };
      float u = 0.5f, v = 0.5f;
      for (int i = 0; i < 8; ++i) { v = (y + 23 - wave(u)) / 31; u = (x + 14 + 8 * v) / 52; }
      const float out = std::max(std::max(-u, u - 1) * 52, std::max(-v, v - 1) * 31);
      // the pole, from the foot to a little over the cloth
      const float t = std::clamp((y + 29) / 53, 0.0f, 1.0f), pole = std::hypot(x - (-13 - 14 * t), y - (-29 + 53 * t));
      if (pole < 1.7f) return Mix({250, 252, 254}, {150, 162, 176}, std::clamp((x + 13 + 14 * t) / 3 + 0.5f, 0.0f, 1.0f));
      if (out < 0) {
        const bool white = (int(u * 5) + int(v * 4)) % 2 == 0;
        const float fold = 0.5f + 0.5f * std::cos(u * 6.6f + 0.5f);
        return white ? Mix({164, 178, 192}, {255, 255, 255}, fold) : Mix({16, 26, 36}, {64, 80, 96}, fold);
      }
      if (out < 1 || pole < 2.7f) return Ink{6, 24, 40, 0.8f};
      return Ink{0, 0, 0, 0};
    });
  });
}
// The mark of something new: two strokes in the gold of the game that lean as the silver end of a button does and stay inside it,
// at one of the strengths they go through as they breathe.
inline constexpr int kDots = 12;
inline std::string Dot(int level, int all = kDots) {
  return Use("Mark" + std::to_string(level) + "." + std::to_string(all), 24, 24, [=](Canvas& c) {
    const float a = 0.12f + 0.88f * level / (all - 1);
    for (const float x : {6.5f, 13.5f}) {  // its left edge, half way down
      const auto stroke = [&](float d) { return std::vector<Point>{{x - 5.5f - d * 2, 6.5f - d}, {x - 1.5f + d, 6.5f - d}, {x + 9.5f + d * 2, 17.5f + d}, {x + 5.5f - d, 17.5f + d}}; };
      c.Shape(stroke(0.5f), {120, 74, 4, 0.8f * a}, {96, 56, 2, 0.8f * a});
      c.Shape(stroke(0), {255, 206, 44, a}, {240, 160, 10, a});
    }
  });
}
// The name of this mode under the logo: a plate of chrome with a red heart, slanted like the word THUNDER.
inline std::string Badge(float w, float h, std::function<Image()> word) {
  return Use("Reworked", w, h, [word](Canvas& c) {
    const float s = c.h * 0.42f, in = std::max(2.0f, c.h * 0.075f);
    const auto plate = [&](float d, float rise) { return std::vector<Point>{{s + d, d + rise}, {c.w - 2 - d * 1.6f, d + rise}, {c.w - 2 - s - d, c.h - 3 - d + rise}, {d * 1.6f, c.h - 3 - d + rise}}; };
    c.Shape(plate(0, 2.5f), {0, 0, 0, 0.45f}, {0, 0, 0, 0.45f});
    c.Shape(plate(0, 0), {12, 14, 20}, {30, 34, 44});
    c.Shape(plate(in * 0.45f, 0), {255, 255, 255}, {120, 134, 158});
    c.Shape(plate(in * 1.2f, 0), {22, 10, 60}, {10, 6, 34});
    c.Shape(plate(in * 1.6f, 0), {255, 96, 24}, {176, 18, 0});
    const auto p = plate(in * 1.6f, 0);
    c.Shape({p[0], p[1], {p[1].x - s * 0.36f, c.h * 0.42f}, {p[0].x - s * 0.36f, c.h * 0.42f}}, {255, 255, 255, 0.42f}, {255, 255, 255, 0.10f});
    c.Word(word(), c.w * 0.115f, c.h * 0.14f, c.w * 0.77f, c.h * 0.68f, {255, 255, 255}, {255, 214, 70}, {40, 6, 0, 0.9f});
  });
}
// One key of the letters, leaning as the buttons of the menus do: blue glass, silver for the wide ones, gold for the one in use.
inline std::string LetterKey(float w, float h, float lean, int kind) {
  return Use("Letter" + std::to_string(kind) + "." + std::to_string(int(lean)), w, h, [=](Canvas& c) {
    const std::vector<Point> all = {{lean + 1, 1}, {c.w - 1, 1}, {c.w - 1 - lean, c.h - 1}, {1, c.h - 1}};
    const Ink top = kind == 2 ? kGoldTop : kind == 1 ? kSilverTop : kBlueTop, low = kind == 2 ? kGoldLow : kind == 1 ? kSilverLow : kBlueLow;
    c.Shape(all, top, low);
    c.Shape({all[0], all[1], {c.w - 1 - lean * 0.45f, c.h * 0.45f}, {1 + lean * 0.55f, c.h * 0.45f}}, {255, 255, 255, 0.38f}, {255, 255, 255, 0.08f});
    c.Shape(all, kind == 2 ? Ink{255, 250, 214} : kRim, kind == 2 ? Ink{190, 130, 10} : Ink{150, 186, 214, 0.9f}, kind == 2 ? 2.0f : 1.4f);
  });
}
// What the keys stand on: dark glass that leans with them, a silver rim, and the gold and blue stripes of the game along its top.
inline std::string KeyBoard(float w, float h, float lean, float head) {
  return Use("KeyBoard" + std::to_string(int(lean)), w, h, [=](Canvas& c) {
    const auto x = [&](float y) { return lean * (1 - y / c.h); };  // of the left side at this height
    const auto band = [&](float y0, float y1, float in) { return std::vector<Point>{{x(y0) + in, y0}, {c.w - lean + x(y0) - in, y0}, {c.w - lean + x(y1) - in, y1}, {x(y1) + in, y1}}; };
    c.Shape(band(5, c.h, 0), {0, 0, 0, 0.35f}, {0, 0, 0, 0.35f});
    c.Shape(band(0, c.h - 4, 1), {16, 74, 122, 0.93f}, {5, 32, 66, 0.95f});
    c.Shape(band(0, head, 1), {40, 132, 188, 0.95f}, {12, 72, 122, 0.95f});
    c.Shape(band(head, head + 4, 1), kGoldTop, kGoldLow);
    c.Shape(band(head + 6, head + 8, 1), {90, 180, 226, 0.9f}, {58, 160, 212, 0.9f});
    c.Shape(band(0, c.h - 4, 1), kSilverTop, kSilverLow, 3);
  });
}
// The gold of the selected button, for one letter.
inline std::string Key(float w, float h) {
  return Use("Key", w, h, [](Canvas& c) {
    const std::vector<Point> all = {{5, 1}, {c.w - 1, 1}, {c.w - 5, c.h - 1}, {1, c.h - 1}};
    c.Shape(all, kGoldTop, kGoldLow);
    c.Shape(all, {255, 246, 200}, {190, 130, 10}, 1.5f);
  });
}
}  // namespace ht::art
