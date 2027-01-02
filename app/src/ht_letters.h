#pragma once
// The fonts of the game with the letters it never had: Cyrillic and simplified Chinese from ui/letters.bin (made by
// tools/languages/make_letters.py), Polish and Turkish put together from its own letters and marks. The file of a font is:
// three floats, the number of letters, then for each one its code, left/right/top/bottom in the picture (0 to 1), left/right/
// top/bottom and advance in ems, and a number; then width, height, the picture (a byte for each pixel, a map of distance:
// 4 pixels of margin, 32 per pixel, 128 at the edge) and the names of the pictures of the buttons. All of it is made in memory:
// the letters and the picture of the game stay where they are, with the same pixels.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace ht::letters {
struct Letter {
  uint32_t code = 0, extra = 0;
  float left = 0, right = 0, top = 0, bottom = 0, advance = 0;  // ems
  int w = 0, h = 0;
  std::vector<uint8_t> map;
};
inline uint32_t Big(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline float BigFloat(const uint8_t* p) { return std::bit_cast<float>(Big(p)); }
inline void PutBig(std::vector<uint8_t>& out, uint32_t v) { for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s)); }
inline void PutBig(std::vector<uint8_t>& out, float v) { PutBig(out, std::bit_cast<uint32_t>(v)); }

// ---- how wide a text is --------------------------------------------------------------------------------------------
inline std::map<uint32_t, float>& Widths(bool bold) { static std::map<uint32_t, float> all[2]; return all[bold]; }  // ems, as the fonts are read
inline void Measure(const uint8_t* data, size_t size, bool bold) {
  if (size < 16) return;
  const size_t count = Big(data + 12);
  if (count > 65536 || 16 + count * 44 > size) return;
  for (size_t i = 0; i < count; ++i) Widths(bold)[Big(data + 16 + i * 44)] = BigFloat(data + 16 + i * 44 + 36);
}
inline std::vector<uint32_t> Codes(const std::string& text) {
  std::vector<uint32_t> out;
  for (size_t i = 0; i < text.size();) {
    const uint8_t c = uint8_t(text[i++]);
    uint32_t code = c < 0x80 ? c : c < 0xE0 ? c & 31 : c < 0xF0 ? c & 15 : c & 7;
    for (int n = c < 0x80 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3; n && i < text.size(); --n) code = code << 6 | (uint8_t(text[i++]) & 63);
    out.push_back(code);
  }
  return out;
}
inline float Wide(uint32_t code, bool bold) { const auto& w = Widths(bold); const auto it = w.find(code); return it != w.end() ? it->second : code >= 0x2E80 ? 1.0f : 0.6f; }
inline float Wide(const std::string& text, bool bold) { float w = 0; for (const auto c : Codes(text)) w += Wide(c, bold); return w; }
// The widths of its lines when none may pass `most` ems: broken at the spaces, or after any letter of the East.
inline std::vector<float> Lines(const std::string& text, bool bold, float most) {
  std::vector<float> lines(1);
  float word = 0, gap = 0;
  const auto end = [&] { if (!word) return; if (lines.back() && lines.back() + gap + word > most) lines.push_back(word); else lines.back() += gap + word; word = gap = 0; };
  for (const auto c : Codes(text)) {
    const float w = Wide(c, bold);
    if (c == ' ') { end(); gap += w; } else { word += w; if (c >= 0x2E80) end(); }
  }
  end();
  return lines;
}

// ---- a letter from others ------------------------------------------------------------------------------------------
struct Canvas {  // pixels around the origin of the letter
  static constexpr int kSide = 160, kX = 48, kY = 104;
  float px;
  std::vector<uint8_t> v = std::vector<uint8_t>(kSide * kSide);
  explicit Canvas(float pixels) : px(pixels) {}
  void Dot(int x, int y, int value) {
    x += kX; y += kY;
    if (x >= 0 && y >= 0 && x < kSide && y < kSide) v[y * kSide + x] = std::max(v[y * kSide + x], uint8_t(std::clamp(value, 0, 255)));
  }
  // The rows of a letter from `from` to `to` (pixels from the line it stands on), moved, or turned left to right.
  void Put(const Letter& l, int dx = 0, int dy = 0, int from = -999, int to = 999, bool mirror = false) {
    const int x0 = int(std::lround(l.left * px)), y0 = int(std::lround(l.top * px));
    for (int y = 0; y < l.h; ++y) {
      if (y0 + y < from || y0 + y >= to) continue;
      for (int x = 0; x < l.w; ++x) Dot(x0 + dx + (mirror ? l.w - 1 - x : x), y0 + dy + y, l.map[y * l.w + x]);
    }
  }
  // A line with round ends, `half` thick to each side.
  void Line(float ax, float ay, float bx, float by, float half) {
    for (int y = int(std::min(ay, by)) - 12; y < int(std::max(ay, by)) + 12; ++y)
      for (int x = int(std::min(ax, bx)) - 12; x < int(std::max(ax, bx)) + 12; ++x) {
        const float px_ = x + .5f - ax, py = y + .5f - ay, dx = bx - ax, dy = by - ay;
        const float t = std::clamp((px_ * dx + py * dy) / (dx * dx + dy * dy), 0.f, 1.f);
        Dot(x, y, int(128 + 32 * (half - std::hypot(px_ - t * dx, py - t * dy))));
      }
  }
  Letter Take(uint32_t code, float advance) const {
    int x0 = kSide, x1 = 0, y0 = kSide, y1 = 0;
    for (int y = 0; y < kSide; ++y) for (int x = 0; x < kSide; ++x) if (v[y * kSide + x]) x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
    Letter l;
    if (x1 <= x0) return l;
    l.code = code; l.w = x1 - x0; l.h = y1 - y0; l.advance = advance;
    l.left = (x0 - kX) / px; l.right = (x1 - kX) / px; l.top = (y0 - kY) / px; l.bottom = (y1 - kY) / px;
    for (int y = y0; y < y1; ++y) l.map.insert(l.map.end(), v.begin() + y * kSide + x0, v.begin() + y * kSide + x1);
    return l;
  }
};
// Polish and Turkish, in the drawing of the font itself.
inline std::vector<Letter> Marked(const std::map<uint32_t, Letter>& own, float px) {
  std::vector<Letter> out;
  const auto get = [&](uint32_t c) -> const Letter* { const auto it = own.find(c); return it == own.end() || !it->second.w ? nullptr : &it->second; };
  const auto *acute = get(0xB4), *dot = get('.'), *cedilla = get(0xE7), *small = get('x'), *tall = get('I'), *e = get(0xE9), *E = get(0xC9), *i = get('i');
  if (!acute || !dot || !cedilla || !small || !tall || !e || !E || !i) return out;
  const auto at = [&](float ems) { return int(std::lround(ems * px)); };
  const auto middle = [&](const Letter& l) { return (l.left + l.right) * px / 2; };
  const float stem = (tall->right - tall->left) * px - 8;
  const auto top = [&](bool capital) { return at((capital ? E : E == e ? E : e)->top); };  // where the acute of the game begins
  const auto mark = [&](uint32_t code, uint32_t base, const Letter& sign) {
    if (own.contains(code)) return;
    const auto* b = get(base);
    if (!b) return;
    Canvas c(px);
    c.Put(*b);
    c.Put(sign, int(std::lround(middle(*b) - middle(sign))), top(base < 'a') - at(sign.top));
    out.push_back(c.Take(code, b->advance));
  };
  for (const auto [code, base] : {std::pair{0x106u, 'C'}, {0x107u, 'c'}, {0x143u, 'N'}, {0x144u, 'n'}, {0x15Au, 'S'}, {0x15Bu, 's'}, {0x179u, 'Z'}, {0x17Au, 'z'}, {0xD3u, 'O'}, {0xF3u, 'o'}}) mark(code, uint32_t(base), *acute);
  for (const auto [code, base] : {std::pair{0x17Bu, 'Z'}, {0x17Cu, 'z'}, {0x130u, 'I'}}) mark(code, uint32_t(base), *dot);
  const int under = at(0) + 1;  // the hook of the c with a cedilla begins below the line
  for (const auto [code, base] : {std::pair{0x15Eu, 'S'}, {0x15Fu, 's'}})
    if (const auto* b = get(uint32_t(base))) {
      Canvas c(px);
      c.Put(*b);
      c.Put(*cedilla, int(std::lround(middle(*b) - middle(*cedilla))), 0, under + 3);
      out.push_back(c.Take(code, b->advance));
    }
  for (const auto [code, base] : {std::pair{0x104u, 'A'}, {0x105u, 'a'}, {0x118u, 'E'}, {0x119u, 'e'}})
    if (const auto* b = get(uint32_t(base))) {
      Canvas c(px);
      c.Put(*b);
      const float x = b->right * px - 4 - stem * .45f, half = std::max(1.3f, stem * .22f), y = -.5f;
      c.Line(x, y, x - stem * .45f, y + px * .07f, half);
      c.Line(x - stem * .45f, y + px * .07f, x - stem * .30f, y + px * .125f, half);
      c.Line(x - stem * .30f, y + px * .125f, x + stem * .25f, y + px * .135f, half);
      out.push_back(c.Take(code, b->advance));
    }
  for (const auto [code, base] : {std::pair{0x141u, 'L'}, {0x142u, 'l'}})
    if (const auto* b = get(uint32_t(base))) {
      Canvas c(px);
      const int more = code == 0x142 ? at(.05f) : 0;
      c.Put(*b, more / 2);
      const float x = b->left * px + 4 + stem / 2 + more / 2, y = (tall->top * px + 4) * .5f, reach = stem * .5f + px * .085f;
      c.Line(x - reach, y + reach * .45f, x + reach, y - reach * .45f, std::max(1.5f, stem * .27f));
      out.push_back(c.Take(code, b->advance + more / px));
    }
  for (const auto [code, base] : {std::pair{0x11Eu, 'G'}, {0x11Fu, 'g'}})
    if (const auto* b = get(uint32_t(base))) {
      Canvas c(px);
      c.Put(*b);
      const float x = middle(*b), y = float(top(code == 0x11E)) + 5.5f, wide = px * .11f, half = std::max(1.4f, stem * .24f);
      for (int step = -4; step < 4; ++step) {
        const auto deep = [&](int s) { return y + px * .075f * (1 - s * s / 16.f); };
        c.Line(x + wide * step / 4, deep(step), x + wide * (step + 1) / 4, deep(step + 1), half);
      }
      out.push_back(c.Take(code, b->advance));
    }
  {
    Canvas c(px);
    c.Put(*i, 0, 0, at(small->top));  // the i without its dot
    out.push_back(c.Take(0x131, i->advance));
  }
  return out;
}

// ---- the file of a font ----------------------------------------------------------------------------------------------
// font: 0 Title, 1 UI, 2 UIBold. group: the letters of letters.bin besides the Cyrillic ones (0 none, 1 simplified Chinese,
// 2 Japanese, 3 Korean, 4 traditional Chinese). Empty when the file is not what is expected.
inline std::vector<uint8_t> Extend(const uint8_t* data, size_t size, int font, int group, const std::string& more) {
  if (size < 16) return {};
  const uint32_t count = Big(data + 12);
  const size_t picture = 16 + size_t(count) * 44;
  if (count > 8000 || size < picture + 8) return {};
  const uint32_t width = Big(data + picture), height = Big(data + picture + 4);
  if (width < 256 || width > 2048 || height < 256 || height > 2048 || size < picture + 8 + size_t(width) * height) return {};
  const uint8_t* pixels = data + picture + 8;
  std::map<uint32_t, Letter> own;
  float px = 0;
  for (uint32_t n = 0; n < count; ++n) {
    const uint8_t* g = data + 16 + n * 44;
    Letter l;
    l.code = Big(g); l.extra = Big(g + 40);
    const int x0 = int(std::lround(BigFloat(g + 4) * width)), x1 = int(std::lround(BigFloat(g + 8) * width));
    const int y0 = int(std::lround(BigFloat(g + 12) * height)), y1 = int(std::lround(BigFloat(g + 16) * height));
    l.left = BigFloat(g + 20); l.right = BigFloat(g + 24); l.top = BigFloat(g + 28); l.bottom = BigFloat(g + 32); l.advance = BigFloat(g + 36);
    if (x0 >= 0 && y0 >= 0 && x1 > x0 && y1 > y0 && x1 <= int(width) && y1 <= int(height) && !l.extra) {
      l.w = x1 - x0; l.h = y1 - y0;
      for (int y = y0; y < y1; ++y) l.map.insert(l.map.end(), pixels + y * width + x0, pixels + y * width + x1);
      if (l.code == 'I' && l.bottom > l.top) px = l.h / (l.bottom - l.top);
    }
    own.emplace(l.code, std::move(l));
  }
  if (px < 20 || px > 120) return {};
  if (std::max(width, height) > 512 && !group) return {};
  std::vector<Letter> added = Marked(own, px);
  for (const auto& l : added) own.try_emplace(l.code);  // those put together above stay
  if (more.starts_with("HTL1"))
    for (size_t at = 4; at + 28 <= more.size();) {
      const auto* p = reinterpret_cast<const uint8_t*>(more.data()) + at;
      Letter l;
      l.w = p[2]; l.h = p[3];
      const size_t bytes = size_t(l.w) * l.h;
      std::memcpy(&l.code, p + 4, 4);
      std::memcpy(&l.left, p + 8, 20);
      if (at + 28 + bytes > more.size()) break;
      if (p[0] == font && (p[1] == 0 || p[1] == group) && !own.contains(l.code)) {
        l.map.assign(p + 28, p + 28 + bytes);
        added.push_back(std::move(l));
      }
      at += 28 + bytes;
    }
  // The picture of the game in the corner, the new letters in rows beside and below it.
  const uint32_t side = group ? (std::max(width, height) > 1024 ? 4096 : 2048) : 1024;
  std::stable_sort(added.begin(), added.end(), [](const Letter& a, const Letter& b) { return a.h > b.h; });
  std::vector<uint8_t> atlas(size_t(side) * side);
  for (uint32_t y = 0; y < height; ++y) std::memcpy(&atlas[size_t(y) * side], pixels + y * width, width);
  std::vector<uint8_t> out(data, data + 12);
  std::vector<uint8_t> table;
  uint32_t total = count, x = width + 1, y = 0, row = 0;
  for (uint32_t n = 0; n < count; ++n) {
    const uint8_t* g = data + 16 + n * 44;
    table.insert(table.end(), g, g + 4);
    for (int k = 0; k < 2; ++k) PutBig(table, BigFloat(g + 4 + k * 4) * width / side);
    for (int k = 2; k < 4; ++k) PutBig(table, BigFloat(g + 4 + k * 4) * height / side);
    table.insert(table.end(), g + 20, g + 44);
  }
  for (const auto& l : added) {
    if (!l.w) continue;
    if (x + l.w > side) y += row + 1, row = 0, x = y < height ? width + 1 : 0;
    if (y + l.h > side) break;
    row = std::max(row, uint32_t(l.h));
    for (int r = 0; r < l.h; ++r) std::memcpy(&atlas[size_t(y + r) * side + x], &l.map[size_t(r) * l.w], l.w);
    PutBig(table, l.code);
    for (const float v : {float(x) / side, float(x + l.w) / side, float(y) / side, float(y + l.h) / side, l.left, l.right, l.top, l.bottom, l.advance}) PutBig(table, v);
    PutBig(table, 0u);
    x += l.w + 1;
    ++total;
  }
  PutBig(out, total);
  out.insert(out.end(), table.begin(), table.end());
  PutBig(out, side);
  PutBig(out, side);
  out.insert(out.end(), atlas.begin(), atlas.end());
  out.insert(out.end(), pixels + size_t(width) * height, data + size);
  return out;
}
}  // namespace ht::letters
