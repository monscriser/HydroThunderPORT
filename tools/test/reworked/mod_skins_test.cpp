// A file with more than one skin through the builder: mod_skins_test <Base.apf> <out.ppm> <glb with its mod.json beside it>
// Every skin has its own sheet on the same mesh, the entries of the game point at them and the pack keeps their names.
#include <cstdio>
#include <iterator>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "../../../app/src/ht_mod_build.h"
#ifndef HT_BEFORE  // built on an older tree: only the prints of the files
#include "../../../app/src/ht_mod_store.h"
#endif
using namespace ht;
static std::vector<uint8_t> Load(const std::string& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::optional<texture::Image> Decode(std::span<const uint8_t> d) {
  int w = 0, h = 0, n = 0;
  auto* p = stbi_load_from_memory(d.data(), int(d.size()), &w, &h, &n, 4);
  if (!p) return {};
  texture::Image out(w, h, {});
  std::memcpy(out.pixels.data(), p, size_t(w) * h * 4);
  stbi_image_free(p);
  return out;
}
int main(int, char** argv) {
  pack::Files().Open(argv[1], "");
  const std::string path = argv[3];
  std::string error;
  const auto scene = glb::Read(Load(path), Decode, error);
  const auto text = Load(path.substr(0, path.rfind('/')) + "/mod.json");
  const auto j = json::Read({reinterpret_cast<const char*>(text.data()), text.size()});
  if (!scene || !j) { std::printf("WRONG %s\n", error.c_str()); return 1; }
  mods::Plan plan;
  plan.id = (*j)["id"].Text(); plan.sure = true;
  for (const auto& n : (*j)["turbo"]["boostNodes"].list) plan.boost.push_back(n.Text());
  for (const auto& n : (*j)["wakeNodes"].list) plan.wake.push_back(n.Text());
  plan.paint = {(*j)["paintSlots"]["primary"].Text(), (*j)["paintSlots"]["secondary"].Text(), (*j)["paintSlots"]["accent"].Text()};
  const auto built = mods::Build(*scene, plan, pack::Files(), "test", error);
  if (!built) { std::printf("WRONG %s\n", error.c_str()); return 1; }
  std::printf("%zu triangles -> %zu, %zu vertices, %zu jets, %s\n", built->report.triangles, built->report.drawn, built->report.vertices, built->report.jets.size(), built->report.shape.c_str());
  for (const auto& n : built->report.notes) std::printf("note %s\n", n.c_str());
  uint64_t print = 14695981039346656037ull;
  for (const auto& f : built->files) for (const uint8_t c : f.bytes) print = (print ^ c) * 1099511628211ull;
  std::printf("print %016llx of %zu files\n", static_cast<unsigned long long>(print), built->files.size());
#ifndef HT_BEFORE
  int bad = 0;
  const auto check = [&](bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok" : "WRONG", what.c_str()); bad += !ok; };
  const auto id = mods::BoatId(plan.id);
  const size_t skins = std::max<size_t>(1, scene->looks.size());
  mods::About about;
  about.id = plan.id; about.name = "x";
  const std::string file = std::string(argv[2]) + ".boat";
  update::WriteDurable(file, mods::Pack(*built, about, {}));
  const auto back = mods::Open(file);
  std::filesystem::remove(file);
  check(back && back->looks.size() == (skins > 1 ? skins : 0), "the pack keeps the skins");
  for (size_t k = 0; back && k < back->looks.size(); ++k) check(back->looks[k] == scene->looks[k].name && !back->looks[k].empty(), "skin " + back->looks[k]);
  auto entries = built->skins;
  check(entries.map.size() == skins + 2, "one entry for each skin and the two teams");
  std::vector<texture::Image> sheets;
  for (size_t k = 0; k < skins; ++k) {
    auto* e = entries.Find(id + "Skin0" + std::to_string(k + 1));
    const auto name = e ? pack::TextOf(e->At({"Textures", "DiffuseTexture"})) : "", shine = e ? pack::TextOf(e->At({"Textures", "GlossTexture"})) : "";
    bool gloss = false;
    for (const auto& f : built->files) { if (f.name == name) if (auto t = texture::Read(f.bytes)) sheets.push_back(std::move(*t)); gloss |= f.name == shine; }
    check(sheets.size() == k + 1 && gloss, "its sheets " + name);
  }
  for (size_t a = 0; a < sheets.size(); ++a) for (size_t b = a + 1; b < sheets.size(); ++b) {
    size_t other = 0;
    for (size_t i = 0; i < sheets[a].pixels.size(); ++i) { const auto &p = sheets[a].pixels[i], &q = sheets[b].pixels[i]; other += std::abs(p.r - q.r) + std::abs(p.g - q.g) + std::abs(p.b - q.b) > 24; }
    check(other > sheets[a].pixels.size() / 50, "skins " + std::to_string(a + 1) + " and " + std::to_string(b + 1) + " differ in " + std::to_string(other) + " points");
  }
  const int w = 640, h = 400;
  texture::Image page(w * 2, h * int((sheets.size() + 1) / 2), {40, 60, 90, 255});
  for (size_t k = 0; k < sheets.size(); ++k) {
    const auto shot = render::Draw({&built->shape, &sheets[k], {}, {}}, {{k == 1 ? -7.0f : 7.0f, 9, 4}}, w, h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (const auto& p = shot.image.At(x, y); p.a > 127) page.At(int(k % 2) * w + x, int(k / 2) * h + y) = p;
  }
  std::ofstream ppm(argv[2], std::ios::binary);
  ppm << "P6\n" << page.width << ' ' << page.height << "\n255\n";
  for (const auto& p : page.pixels) ppm.put(char(p.r)).put(char(p.g)).put(char(p.b));
  std::printf(bad ? "%d WRONG\n" : "all right\n", bad);
  return bad != 0;
#endif
}
