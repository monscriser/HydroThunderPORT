// The smoke of the exhausts (extras.htpExhaust): mod_smoke_test <Base.apf> <glb with exhausts>
// The boat as it is, then the same file with its table changed in every way that may come from outside.
#include <cstdio>
#include <iterator>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "../../../app/src/ht_mod_build.h"
using namespace ht;
using Bytes = std::vector<uint8_t>;
static int bad = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok" : "WRONG", what.c_str()); bad += !ok; }
static Bytes Load(const std::string& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::optional<texture::Image> Decode(std::span<const uint8_t>) { texture::Image i(4, 4, {}); i.pixels.resize(16); return i; }
static Bytes With(const Bytes& file, const std::string& from, const std::string& to) {  // inside the table of the exhausts
  uint32_t size; std::memcpy(&size, &file[12], 4);
  std::string text(file.begin() + 20, file.begin() + 20 + size);
  const auto at = text.find(from, text.find("\"htpExhaust\""));
  if (at == text.npos) { Check(false, "the file has " + from); return file; }
  text.replace(at, from.size(), to);
  while (text.size() & 3) text += ' ';
  Bytes out(file.begin(), file.begin() + 20);
  out.insert(out.end(), text.begin(), text.end());
  out.insert(out.end(), file.begin() + 20 + size, file.end());
  const uint32_t all = uint32_t(out.size()), json = uint32_t(text.size());
  std::memcpy(&out[8], &all, 4); std::memcpy(&out[12], &json, 4);
  return out;
}
static size_t Cards(const glb::Scene& s) { size_t n = 0; for (const auto& x : s.nodes) n += x.name.starts_with("Fumaca_") && x.mesh >= 0; return n; }
int main(int, char** argv) {
  pack::Files().Open(argv[1], "");
  const auto file = Load(argv[2]);
  std::string error;
  const auto read = [&](const Bytes& b) { auto s = glb::Read(b, Decode, error); Check(s.has_value(), "it is read " + error); return std::move(*s); };
  const auto whole = read(file), plain = read(With(file, "\"htpExhaust\"", "\"htpExhauzt\""));
  Check(whole.exhausts.size() == 8 && Cards(whole) == 0, "eight exhausts, and no card of the animation beside them");
  Check(plain.exhausts.empty() && Cards(plain) == 24 && plain.triangles == whole.triangles + 24 * 64, "without the table: the file as it is");
  // The pose of the cards halfway, where the file has it (the description of the boat says 0.25 s).
  const auto at = plain.Pose(plain.ClipOf("Turbo_On"), 0.25f)[size_t(plain.Find("Fumaca_L1_0"))].Point({});
  Check(std::fabs(at.x - 1.92273f) < 0.001f && std::fabs(at.y - 1.02180f) < 0.001f && std::fabs(at.z + 2.91674f) < 0.001f, "what moves only in the middle of a clip is kept");
  Check(read(With(file, "\"version\":1", "\"version\":2")).exhausts.empty(), "another version: as it is");
  Check(read(With(file, "FX_Exhaust_L1", "FX_Exhaust_??")).exhausts.size() == 7, "a mark that is not there");
  Check(read(With(file, "FX_Exhaust_L2", "FX_Exhaust_L1")).exhausts.size() == 7, "a mark said twice");
  const auto none = read(With(file, "\"markers\"", "\"markerz\""));
  Check(none.exhausts.empty() && Cards(none) == 24, "no marks: the cards stay");
  const auto greedy = read(With(file, "\"animatedMeshPrefix\":\"Fumaca_\"", "\"animatedMeshPrefix\":\"\""));
  Check(greedy.exhausts.size() == 8 && Cards(greedy) == 24, "no prefix: nothing is taken out");
  const auto hull = read(With(file, "\"animatedMeshPrefix\":\"Fumaca_\"", "\"animatedMeshPrefix\":\"B\""));
  Check(hull.triangles == plain.triangles, "a prefix of solid pieces takes nothing out");

  mods::Plan plan;
  plan.id = "test.smoke"; plan.sure = true;
  plan.boost = {"FX_Boost_L", "FX_Boost_R"}; plan.wake = {"FX_Wake_L", "FX_Wake_R"};
  const auto built = mods::Build(whole, plan, pack::Files(), "test", error), before = mods::Build(plain, plan, pack::Files(), "test", error);
  Check(built && before, "it is built " + error);
  if (!built || !before) return 1;
  Check(built->report.smokes == 8 && before->report.smokes == 0, "its exhausts are in the boat");
  const auto effects = [](mods::Built b) { int smoke = 0, fire = 0; for (auto& e : b.body.At({"Pfx", "BoostEffects"})->list) (e.Find("Effect")->text == smoke::kName ? smoke : fire)++; return std::pair(smoke, fire); };
  const auto with = effects(*built), without = effects(*before);
  Check(with.first == 8 && without.first == 0 && with.second == without.second, "eight effects of smoke, and the fire as before (" + std::to_string(with.second) + ")");
  std::printf("triangles %zu -> %zu, bones %d -> %d\n", before->report.drawn, built->report.drawn, before->report.bones, built->report.bones);
  auto tree = akjb::Reader(pack::Files().Read("AkPfxAsset", "Generic")).Read();
  if (!tree) { const auto d = pack::Files().Read("AkPfxAsset", "Generic"); tree = akjb::Reader(std::span(d).subspan(4)).Read(); }
  Check(tree && smoke::Put(*tree), "the effects of the game take ours");
  if (tree) { const auto again = akjb::Reader(akjb::Write(*tree)).Read(); Check(again && const_cast<akjb::Value&>(*again).At({"ChildNodes", "Boat", "ChildNodes", "Boost", "ChildNodes", "Htp_Diesel", "ChildNodes", "Burst"}), "and it is still there once written"); }
  std::printf("%d wrong\n", bad);
  return bad != 0;
}
