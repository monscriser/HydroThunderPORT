// Paints sent and received: paint_share_test <Base.apf> <empty work folder> <a PNG with a clear background>
#include <cstdio>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
#include "../../../app/src/ht_paint_share.h"
using namespace ht;
namespace fs = std::filesystem;
static fs::path work;
namespace rex::filesystem { fs::path GetExecutableFolder() { return work / "data"; } }
namespace rex { spdlog::logger* GetLoggerRaw(LogCategoryId) { return spdlog::default_logger_raw(); } LogCategoryId RegisterLogCategory(const char*) { return LogCategoryId(0); } }
namespace rex::ui {
std::vector<uint8_t> DecodeImageRGBA(const uint8_t* d, size_t n, int& w, int& h) { int c; auto* p = stbi_load_from_memory(d, int(n), &w, &h, &c, 4); if (!p) return {}; std::vector<uint8_t> v(p, p + size_t(w) * h * 4); stbi_image_free(p); return v; }
}
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))
static std::string Zip(std::vector<std::pair<std::string, std::string>> files, const char* name) { share::Put(work / name, share::Bundle(files)); return (work / name).string(); }

int main(int, char** argv) {
  work = argv[2];
  fs::remove_all(work); fs::create_directories(work / "data");
  setenv("APPIMAGE", (work / "game.AppImage").c_str(), 1);
  // The PNG writer against another reader: flat, noisy and small pictures, clear or not.
  for (const auto [w, h] : {std::pair{1, 1}, {7, 3}, {640, 361}, {1920, 1080}}) for (const bool clear : {false, true}) for (const int kind : {0, 1, 2}) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    uint32_t r = 77;
    for (size_t i = 0; i < px.size(); ++i) { r = r * 1664525u + 1013904223u; px[i] = kind == 0 ? 200 : kind == 1 ? uint8_t(r >> 24) : uint8_t((i / 4 % size_t(w)) / 3 + (r >> 30)); if (!clear && i % 4 == 3) px[i] = 255; }
    std::vector<uint8_t> file;
    CHECK(png::Write(w, h, clear, [&](int y) { return &px[size_t(y) * w * 4]; }, [&](const uint8_t* p, size_t n) { file.insert(file.end(), p, p + n); return true; }));
    int gw, gh; const auto got = rex::ui::DecodeImageRGBA(file.data(), file.size(), gw, gh);
    CHECK(gw == w && gh == h && got == px);
    if (w == 1920 && !clear) std::printf("png 1920x1080 kind %d: %zu KB\n", kind, file.size() / 1024);
  }
  CHECK(!png::Write(64, 64, false, [&](int) { static uint8_t z[256]; return z; }, [](const uint8_t*, size_t) { return false; }));  // the disk is full

  pack::Files().Open(argv[1], "");
  paint::Mine().Open(work / "a");
  const auto own = stickers::Import(argv[3]);
  CHECK(own.error.empty());
  const auto boat = paint::Open("Vector");
  CHECK(bool(boat));
  if (!boat) return 1;
  const auto top = garage::Meet(boat->model, {0.2f, 0.5f, 9}, {0, 0, -1});
  CHECK(bool(top));
  share::Paint p;
  p.boat = "Vector"; p.boat_name = "VECTOR"; p.skin = "VectorSkin01"; p.name = "Fogo & gelo 1"; p.custom = "Relâmpago";
  p.design.colours = {0xC8102E, -1, 0x141518}; p.design.clean = true;
  paint::Sticker s; s.at = top->at; s.facing = top->facing; s.size = 1.5f; s.turn = 30; s.opacity = .75f; s.mirror = true; s.image = "png:" + own.name; s.tint = 0x00FF10;
  p.design.stickers.push_back(s); s.image = "text:23"; p.design.stickers.push_back(s);
  const auto read = share::Read(share::Write(p));
  CHECK(read && share::Write(*read) == share::Write(p) && paint::WriteDesign(read->design) == paint::WriteDesign(p.design));
  const auto kept = share::Keep(p);
  CHECK(!kept.empty() && share::Mine("Vector").size() == 1 && share::Mine("Dam").empty());
  CHECK(share::Keep(p) != kept);  // the same name twice: two files
  auto over = p; over.name = "Outra"; CHECK(share::Keep(over, kept) == kept && share::Mine("Vector").size() == 2);
  // Out, with the picture, and into another profile.
  const auto file = share::Export(p, true, true);
  CHECK(fs::is_regular_file(file) && file.parent_path() == work / "PINTURAS" && share::Export(p, true, true) == file);
  std::printf("exported: %s, %zu KB\n", file.filename().c_str(), size_t(fs::file_size(file)) / 1024);
  const auto all = update::Slurp(file);
  CHECK(all.find(work.string()) == all.npos);  // no path of the player
  { update::Zip zip(file); for (const auto& n : zip.Names()) std::printf("  %s %d\n", n.c_str(), int(zip.Size(n))); std::fputs(zip.Read("pintura.txt", 9999).c_str(), stdout); }
  paint::Mine().Open(work / "b");
  const auto o = share::Open(file);
  CHECK(o.error.empty() && o.paint.number == "23" && o.paint.custom == "Relâmpago" && !o.picture.empty() && o.images.size() == 1 && o.paint.missing.empty());
  std::string got;
  CHECK(share::Take(o, &got).empty() && share::Mine("Vector").size() == 1 && fs::exists(stickers::Folder() / (own.name + ".png")));
  CHECK(share::Take(o) == "paint-same" && share::Mine().size() == 1);
  CHECK(paint::WriteDesign(share::Mine()[0].design) == paint::WriteDesign(p.design) && share::Mine()[0].shape == share::Shape(boat->model));
  CHECK(!fs::exists(work / "b" / "garage" / "Vector.txt") && !fs::exists(work / "b" / "carteira.txt"));  // nothing worn, nothing given
  { auto other = p; other.design.clean = false; share::Put(work / "same-name.zip", share::Pack(other, {}, true)); }
  CHECK(share::Open(work / "same-name.zip").error == "paint-damaged");  // a picture of nothing
  { auto other = p; other.design.clean = false; const auto z = share::Export(other, true, true); paint::Mine().Open(work / "b"); CHECK(share::Take(share::Open(z)).empty() && share::Mine().size() == 2 && share::Mine()[1].name == p.name + " 2" && share::Take(share::Open(z)) == "paint-same"); }
  CHECK(share::Plain("Relâmpago São João!") == "Relampago-Sao-Joao" && share::Plain("ÁÇÑÿ") == "ACNy");
  // Without the picture: it is named, and nothing breaks.
  paint::Mine().Open(work / "a");
  const auto light = share::Export(p, false, false);
  const auto l = share::Open(light);
  CHECK(l.error.empty() && l.paint.missing.size() == 1 && l.images.empty() && l.paint.custom.empty());
  CHECK(share::Forget(kept) && share::Mine("Vector").size() == 1 && !share::Forget("../x"));
  // What is not a paint, or lies.
  { std::ofstream(work / "x.zip") << "no"; }
  CHECK(share::Open(work / "x.zip").error == "paint-damaged" && share::Open(work / "gone.zip").error == "paint-size");
  CHECK(share::Open(Zip({{"mod.json", "{}"}, {"a.glb", "x"}}, "boat.zip")).error == "paint-none");
  const auto text = share::Write(p);
  const std::string png = share::Png(share::Picture("Vector", "VectorSkin01", {}, 64, 36));
  CHECK(share::Open(Zip({{"pintura.txt", text}, {"miniatura.png", png}}, "ok.zip")).error.empty());
  for (const auto& files : std::vector<std::vector<std::pair<std::string, std::string>>>{
           {{"pintura.txt", "HTH-PAINT-1\nboat=../../x\nskin=a\n"}}, {{"pintura.txt", "hello"}}, {{"pintura.txt", text}, {"boat.glb", "x"}}, {{"pintura.txt", text}, {"miniatura.png", "not a picture"}},
           {{"pintura.txt", text}, {"adesivos/../../../x.png", png}}, {{"pintura.txt", text}, {"adesivos/a b.png", png}}, {{"pintura.txt", std::string(300000, 'a')}}})
    CHECK(share::Open(Zip(files, "bad.zip")).error == "paint-damaged");
  auto cut = all; cut.resize(cut.size() / 2); share::Put(work / "cut.zip", cut); CHECK(share::Open(work / "cut.zip").error == "paint-damaged");
  auto flip = all; flip[flip.size() / 3] ^= 0x40; share::Put(work / "flip.zip", flip); CHECK(share::Open(work / "flip.zip").error == "paint-damaged");
  { auto wild = text; wild += "sticker=nan 0 0 0 0 1 1 0 1 0 0 FFFFFF lib:x\nsticker=0 0 0 0 0 1 999 0 1 0 0 FFFFFF lib:x\nsticker=0 0 0 0 0 1 1 0 1 0 0 FFFFFF png:../a\n"; CHECK(share::Read(wild)->design.stickers.size() == 2); }
  // On a hull that is not the same.
  auto same = p.design; auto f = share::Fit(boat->model, same); CHECK(!f.moved && !f.gone && same == p.design);
  auto taller = boat->model; for (auto& v : taller.vertices) v.at.z += 0.6f;
  auto moved = p.design; f = share::Fit(taller, moved); CHECK(f.moved == 2 && !f.gone && !share::Fit(taller, moved).moved && share::Shape(taller) != share::Shape(boat->model));
  auto away = p.design; away.stickers[0].at.x = 40; f = share::Fit(boat->model, away); CHECK(f.gone == 1 && away.stickers.size() == 1);
  std::printf(bad ? "%d bad\n" : "paint share: all right\n", bad);
  return bad != 0;
}
