#pragma once
// The pictures of the stickers: the library of the port, texts in the font of the port and
// the player's own PNG files.
#include <rex/ui/image_decode.h>

#include "ht_paint_store.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
namespace ht::stickers::font {
#include <imstb_truetype.h>
}
#pragma clang diagnostic pop

namespace ht::stickers {
namespace fs = std::filesystem;
using texture::Image;
using texture::Rgba;
using Picture = std::shared_ptr<const Image>;

// ---- the library -------------------------------------------------------------------------------------------------
// ui/stickers/<group>-<name>.png beside the program, drawn by tools/reworked/make_stickers.py: fx (fire, light, water), tat (tattoos), sym (symbols), flag.
inline fs::path& LibraryFolder() { static fs::path folder; return folder; }
inline std::optional<Image> Decode(const std::vector<uint8_t>& data);
inline std::vector<uint8_t> LoadBytes(const fs::path& file);
inline std::vector<std::string> Pngs(const fs::path& folder);
inline const std::vector<std::string>& Names() { static const auto names = Pngs(LibraryFolder()); return names; }
inline std::optional<Image> Shape(const std::string& name) { return paint::PlainId(name) ? Decode(LoadBytes(LibraryFolder() / (name + ".png"))) : std::nullopt; }

// ---- texts -------------------------------------------------------------------------------------------------------
inline fs::path& FontFile() { static fs::path file; return file; }
inline std::optional<Image> Words(const std::string& text) {  // white with a thin dark edge, so it is seen on any colour
  static std::mutex lock;
  static std::vector<uint8_t> data;
  static font::stbtt_fontinfo info;
  static bool ready = false;
  std::lock_guard guard(lock);
  if (!ready) {
    std::ifstream in(FontFile(), std::ios::binary);
    data.assign((std::istreambuf_iterator<char>(in)), {});
    if (data.size() < 1000 || !font::stbtt_InitFont(&info, data.data(), font::stbtt_GetFontOffsetForIndex(data.data(), 0))) return {};
    ready = true;
  }
  std::vector<int> letters;
  for (size_t i = 0; i < text.size();) {
    const unsigned char c = uint8_t(text[i]);
    int code = c, n = 1;
    if (c >= 0xF0) { code = c & 7; n = 4; } else if (c >= 0xE0) { code = c & 15; n = 3; } else if (c >= 0xC0) { code = c & 31; n = 2; }
    for (int k = 1; k < n && i + k < text.size(); ++k) code = code << 6 | (text[i + k] & 63);
    i += size_t(n);
    letters.push_back(code);
  }
  if (letters.empty() || letters.size() > 32) return {};
  const float scale = font::stbtt_ScaleForPixelHeight(&info, 200);
  int x0 = 1 << 20, y0 = 1 << 20, x1 = -(1 << 20), y1 = -(1 << 20);
  std::vector<float> at;
  float x = 0;
  for (size_t i = 0; i < letters.size(); ++i) {
    int advance, bearing, a, b, c, d;
    at.push_back(x);
    font::stbtt_GetCodepointHMetrics(&info, letters[i], &advance, &bearing);
    font::stbtt_GetCodepointBitmapBox(&info, letters[i], scale, scale, &a, &b, &c, &d);
    if (c > a) { x0 = std::min(x0, int(x) + a); x1 = std::max(x1, int(x) + c + 1); y0 = std::min(y0, b); y1 = std::max(y1, d); }
    x += advance * scale;
    if (i + 1 < letters.size()) x += scale * font::stbtt_GetCodepointKernAdvance(&info, letters[i], letters[i + 1]);
  }
  if (x1 <= x0 || x1 - x0 > 6000) return {};
  const int edge = 8, w = x1 - x0 + edge * 2, h = y1 - y0 + edge * 2;
  std::vector<uint8_t> ink(size_t(w) * h, 0), around = ink;
  for (size_t i = 0; i < letters.size(); ++i) {
    int gw, gh, gx, gy;
    unsigned char* glyph = font::stbtt_GetCodepointBitmap(&info, scale, scale, letters[i], &gw, &gh, &gx, &gy);
    for (int j = 0; glyph && j < gh; ++j) for (int k = 0; k < gw; ++k) {
      const int px = int(at[i]) + gx + k - x0 + edge, py = gy + j - y0 + edge;
      if (px >= 0 && py >= 0 && px < w && py < h) ink[size_t(py) * w + px] = std::max(ink[size_t(py) * w + px], glyph[j * gw + k]);
    }
    font::stbtt_FreeBitmap(glyph, nullptr);
  }
  Image out(w, h, {0, 0, 0, 0});
  for (int py = 0; py < h; ++py) for (int px = 0; px < w; ++px) {
    int most = 0;
    for (int dy = -edge + 1; dy < edge; ++dy) for (int dx = -edge + 1; dx < edge; ++dx) {
      const int qx = px + dx, qy = py + dy;
      if (dx * dx + dy * dy < edge * edge * 3 / 5 && qx >= 0 && qy >= 0 && qx < w && qy < h) most = std::max<int>(most, ink[size_t(qy) * w + qx]);
    }
    const int in = ink[size_t(py) * w + px];
    out.At(px, py) = {uint8_t(in), uint8_t(in), uint8_t(in), uint8_t(std::max(in, most * 3 / 5))};
  }
  return out;
}

// ---- the player's own --------------------------------------------------------------------------------------------
inline fs::path Folder() { return paint::Mine().Folder() / "stickers"; }
inline constexpr uintmax_t kMostBytes = 16u << 20;
inline constexpr int kMostSide = 1024;  // larger ones are made smaller
inline std::optional<Image> Decode(const std::vector<uint8_t>& data) {
  if (data.size() < 33 || std::memcmp(data.data(), "\x89PNG\r\n\x1a\n", 8)) return {};
  const uint32_t w = texture::Word(&data[16]), h = texture::Word(&data[20]);
  if (!w || !h || w > 8192 || h > 8192 || uint64_t(w) * h > 32'000'000) return {};
  int width = 0, height = 0;
  const auto rgba = rex::ui::DecodeImageRGBA(data.data(), data.size(), width, height);
  if (rgba.size() != size_t(width) * height * 4 || rgba.empty()) return {};
  Image image(width, height);
  std::memcpy(image.pixels.data(), rgba.data(), rgba.size());
  while (image.width > kMostSide || image.height > kMostSide) image = texture::Half(image);
  return image;
}
inline std::vector<uint8_t> LoadBytes(const fs::path& file) {
  std::error_code ec;
  const auto size = fs::file_size(file, ec);
  if (ec || size > kMostBytes) return {};
  std::ifstream in(file, std::ios::binary);
  return {(std::istreambuf_iterator<char>(in)), {}};
}
inline std::vector<std::string> Pngs(const fs::path& folder) {
  std::vector<std::string> names;
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
    if (it->path().extension() == ".png") {
      const auto stem = it->path().stem().u8string();
      const std::string name(stem.begin(), stem.end());
      if (paint::PlainId(name) && name.size() <= 60) names.push_back(name);
    }
  std::sort(names.begin(), names.end());
  return names;
}
inline std::vector<std::string> Own() { return Pngs(Folder()); }
// Any PNG of the player, copied to the garage. The name of the sticker, or why not.
struct Imported { std::string name, error; };
inline Imported Import(const fs::path& file) {
  const auto data = LoadBytes(file);
  if (data.empty()) return {"", "size"};
  if (!Decode(data)) return {"", "png"};
  uint64_t hash = 14695981039346656037ull;
  for (const uint8_t b : data) hash = (hash ^ b) * 1099511628211ull;
  std::string name;
  const auto stem = file.stem().u8string();
  for (const char8_t c : stem) if (c < 0x80 && std::isalnum(int(c)) && name.size() < 24) name += char(c);
  char tail[12];
  std::snprintf(tail, sizeof tail, "-%08x", unsigned(hash ^ hash >> 32));
  name = (name.empty() ? "adesivo" : name) + tail;
  std::error_code ec;
  fs::create_directories(Folder(), ec);
  const auto to = Folder() / (name + ".png");
  if (!fs::exists(to, ec)) {
    auto next = to;
    next += ".new";
    { std::ofstream out(next, std::ios::binary); out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size())); out.flush(); if (!out) return {"", "write"}; }
    fs::rename(next, to, ec);
    if (ec) return {"", "write"};
  }
  return {name, ""};
}

inline Picture Get(const paint::Sticker& s) {
  static std::mutex lock;
  static std::map<std::string, Picture> kept;
  std::lock_guard guard(lock);
  if (const auto it = kept.find(s.image); it != kept.end()) return it->second;
  std::optional<Image> image;
  if (s.image.starts_with("lib:")) image = Shape(s.image.substr(4));
  else if (s.image.starts_with("text:")) image = Words(s.image.substr(5));
  else if (s.image.starts_with("png:") && paint::PlainId(s.image.substr(4))) image = Decode(LoadBytes(Folder() / (s.image.substr(4) + ".png")));
  if (kept.size() > 200) kept.clear();
  auto picture = image ? std::make_shared<const Image>(std::move(*image)) : nullptr;
  if (picture || !s.image.starts_with("png:")) kept[s.image] = picture;  // a file may come back
  return picture;
}
}  // namespace ht::stickers
