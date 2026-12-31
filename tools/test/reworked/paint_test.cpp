// The paint of the garage over the real boats: paint_test <data folder> <out folder> [boat...]. Pictures and checks.
#include <cstdio>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include "ht_paint_store.h"
#include "ht_render.h"
using namespace ht;
namespace fs = std::filesystem;
static std::vector<uint8_t> Load(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {(std::istreambuf_iterator<char>(in)), {}}; }
static void Save(const fs::path& p, const texture::Image& i) { std::ofstream o(p, std::ios::binary); o << "P6\n" << i.width << " " << i.height << "\n255\n"; for (auto& c : i.pixels) o.put(char(c.r)).put(char(c.g)).put(char(c.b)); }
static int failures = 0;
static void Check(bool ok, const std::string& what) { if (!ok) { ++failures; std::printf("FAIL %s\n", what.c_str()); } }
struct Clock { std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now(); double Ms() { const auto n = std::chrono::steady_clock::now(); const double d = std::chrono::duration<double, std::milli>(n - t).count(); t = n; return d; } };
int main(int n, char** v) {
  const fs::path data = v[1], out = v[2];
  struct Boat { std::string model; std::vector<std::string> skins; };
  const std::vector<std::pair<std::string, Boat>> boats = {
    {"Vector", {"Vector", {"Vector", "Vector_pirate", "Vector_skinC", "Vector_blue", "Vector_red"}}}, {"Razorback", {"Razorback", {}}}, {"Banshee", {"Banshee", {}}}, {"Cutthroat", {"Cutthroat", {}}},
    {"Dam", {"Dam", {}}}, {"MissB", {"MissB", {}}}, {"RadHazard", {"RadHazard", {}}}, {"Thresher", {"Thresher", {}}}, {"TidalBlade", {"TidalBlade", {}}}, {"RubberDucky", {"RubberDucky", {}}}};
  for (auto [name, boat] : boats) {
    if (n > 3 && std::find_if(v + 3, v + n, [&](char* a) { return name == a; }) == v + n) continue;
    const std::string sheet = name == "Dam" ? "DamTheTorpedoes" : name;
    std::vector<std::pair<std::string, texture::Image>> skins;
    for (const auto& e : fs::directory_iterator(data / "AkTextureAsset/Boats")) {
      const auto f = e.path().filename().string();
      if (!f.starts_with(sheet) || f.find("_dest") != f.npos || f.ends_with("_n") || f.ends_with("_s")) continue;
      if (auto i = texture::Read(Load(e.path()))) skins.push_back({f, std::move(*i)});
    }
    std::sort(skins.begin(), skins.end(), [](auto& a, auto& b) { return a.first < b.first; });
    const auto m = model::Model::Read(Load(data / "AkAnimatedModelAsset/Boats" / boat.model), true);
    if (!m || skins.empty()) { Check(false, name + " files"); continue; }
    std::vector<const texture::Image*> all;
    for (auto& s : skins) all.push_back(&s.second);
    Clock clock;
    const auto surface = paint::Surface(all);
    const double t0 = clock.Ms();
    const auto palette = paint::Colours(skins[0].second, surface, render::Seen(*m));
    const double t1 = clock.Ms();
    paint::Design d;
    Check(!std::memcmp(paint::Recolour(skins[0].second, surface, palette, d).pixels.data(), skins[0].second.pixels.data(), skins[0].second.pixels.size() * 4), name + ": no colour, no change");
    d.colours = {0x1E6FE0, 0xF2F2F2, 0xFF7A00};
    const auto made = paint::Recolour(skins[0].second, surface, palette, d);
    const double t2 = clock.Ms();
    for (size_t i = 0; i < surface.size(); ++i) if (!surface[i] && std::memcmp(&made.pixels[i], &skins[0].second.pixels[i], 3)) { Check(false, name + ": metal changed"); break; }
    const auto wide = paint::Widen(*m);
    auto sheet2 = paint::Twice(made);
    // The same picture from the wide pair as from the plain one.
    const render::Camera cams[] = {{{7, 9, 4}}, {{-7, 9, 4}}, {{4, -9, 7}}};
    const int w = 420, h = 236;
    texture::Image row(w * 3, h * 3, {40, 60, 90, 255});
    const auto put = [&](const texture::Image& i, int x0, int y0) { for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (i.At(x, y).a > 127) row.At(x0 * w + x, y0 * h + y) = i.At(x, y); };
    long long apart = 0, most = 0;
    for (int k = 0; k < 3; ++k) {
      put(render::Draw({&*m, &skins[0].second}, cams[k], w, h).image, k, 0);
      const auto a = render::Draw({&*m, &made}, cams[k], w, h).image, b = render::Draw({&wide, &sheet2}, cams[k], w, h).image;
      put(a, k, 1);
      for (size_t i = 0; i < a.pixels.size(); ++i) { const int e = std::abs(a.pixels[i].r - b.pixels[i].r) + std::abs(a.pixels[i].g - b.pixels[i].g); most += e; apart += e > 60; }
    }
    Check(apart < 400, name + ": the wide sheet looks different, " + std::to_string(apart) + " pixels");
    // Stickers: one on each side and one on the deck, found by a ray from outside.
    const auto art = [&](const paint::Sticker& k) -> std::shared_ptr<const texture::Image> {  // <data>/../stickers/<name>.rgba: width, height, pixels
      const auto raw = Load(data / ".." / "stickers" / (k.image.substr(4) + ".rgba"));
      if (raw.size() < 8) return nullptr;
      auto i = std::make_shared<texture::Image>(int(raw[0] | raw[1] << 8), int(raw[2] | raw[3] << 8));
      std::memcpy(i->pixels.data(), &raw[4], i->pixels.size() * 4);
      return i;
    };
    const auto [low, high] = m->Box();
    const auto touch = [&](render::Camera c, float x, float y, float size, const char* image, uint32_t tint, bool mirror) {
      const auto shot = render::Draw({&*m, nullptr}, c, 256, 256, 1);
      const int px = int(x * 256), py = int(y * 256), t = shot.triangle[size_t(py) * 256 + px];
      if (t < 0) return;
      const render::View view(c, 256, 256);
      const auto ray = view.Ray(px + 0.5f, py + 0.5f);
      paint::Sticker s;
      s.at = view.eye + ray * (shot.depth[size_t(py) * 256 + px] / model::Dot(ray, view.ahead));
      s.facing = ray * -1.0f; s.size = size; s.bone = m->vertices[m->indices[size_t(t) * 3]].bone[0]; s.image = std::string("lib:") + image; s.tint = tint; s.mirror = mirror;
      d.stickers.push_back(s);
    };
    const float mid = (low.z + high.z) / 2 - 0.1f, mark = float(boats[0].first == name);
    d.colours = {-1, -1, -1};
    sheet2 = paint::Twice(skins[0].second);
    for (const int side : {1, -1}) {
      touch({{12.0f * side, 0.2f, mid}, {0, 0.2f, mid}, 40}, 0.5f, 0.5f, 3.6f, mark ? "fx-chamas" : "tat-tribal-lamina", mark ? 0xFFFFFF : 0x101014, side > 0);
      touch({{12.0f * side, 2.6f, mid}, {0, 2.6f, mid}, 40}, 0.5f, 0.5f, 0.9f, "flag-br", 0xFFFFFF, false);
    }
    touch({{0, 1.6f, 12}, {0, 1.61f, 0}, 40}, 0.5f, 0.5f, 1.3f, "sym-caveira", 0xFFFFFF, false);
    paint::Look look; look.name = "Teste"; look.skins[name + "Skin01"] = d; look.other = {"later=1"};
    const auto back = paint::ReadLook(paint::WriteLook(look));
    Check(back && back->name == "Teste" && back->other == look.other && paint::WriteLook(*back) == paint::WriteLook(look), name + ": the file of the garage");
    { std::ofstream f(out / (name + ".txt"), std::ios::binary); f << paint::WriteLook(look); }
    clock.Ms();
    paint::Stick(sheet2, wide, d.stickers, art);
    const double t3 = clock.Ms();
    const auto file = texture::Write(sheet2);
    const double t4 = clock.Ms();
    for (int k = 0; k < 3; ++k) put(render::Draw({&wide, &sheet2}, cams[k], w, h).image, k, 2);
    Save(out / ("p_" + name + ".ppm"), row);
    texture::Image mask(256, 256);
    for (int y = 0; y < 256; ++y) for (int x = 0; x < 256; ++x) { const auto g = surface[size_t(y) * 4 * 1024 + x * 4]; mask.At(x, y) = {g, g, g, 255}; }
    Save(out / ("m_" + name + ".ppm"), mask);
    std::printf("%-12s %zu skins, shares %.2f %.2f %.2f, %zu stickers, surface %.0f colours %.0f paint %.0f stickers %.0f file %.0f ms (%zu bytes), wide differs %lld\n", name.c_str(), skins.size(), palette.share[0], palette.share[1],
                palette.share[2], d.stickers.size(), t0, t1, t2, t3, t4, file.size(), apart);
  }
  for (const auto& e : fs::directory_iterator(data / "AkTextureAsset/Boats")) {  // relief and shine
    const auto f = e.path().filename().string();
    if (!(f.ends_with("_n") || f.ends_with("_s")) || f.find("dest") != f.npos) continue;
    const auto in = Load(e.path()), two = paint::TwiceFile(in);
    if (two.empty()) { std::printf("not widened: %s %x\n", f.c_str(), texture::Word(&in[12])); continue; }
    if (auto a = texture::Read(in)) { const auto b = texture::Read(two); Check(b && b->width == a->width * 2, f + " size"); if (b) for (int y = 0; y < a->height; y += 7) for (int x = 0; x < b->width; x += 5) if (std::memcmp(&b->At(x, y), &a->At(x % a->width, y), 3)) { Check(false, f + " wide"); y = a->height; break; } }
  }
  std::puts(failures ? "paint FAILED" : "paint ok");
  return failures != 0;
}
