// Skins with pieces, turbos and rarities of their own (extras.htpSkins): mod_wears_test <Base.apf> <Kyuubi.glb>
// The boat as it is, then the same file with its table broken in every way that may come from outside.
#include <cstdio>
#include <iterator>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "../../../app/src/ht_mod_build.h"
#include "../../../app/src/ht_wallet.h"
using namespace ht;
using Bytes = std::vector<uint8_t>;
static int bad = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok" : "WRONG", what.c_str()); bad += !ok; }
static Bytes Load(const std::string& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static std::optional<texture::Image> Decode(std::span<const uint8_t>) { texture::Image i(4, 4, {}); i.pixels.resize(16); return i; }
// The file with one piece of its text changed.
static Bytes With(const Bytes& file, const std::vector<std::pair<std::string, std::string>>& changes) {
  uint32_t size; std::memcpy(&size, &file[12], 4);
  std::string text(file.begin() + 20, file.begin() + 20 + size);
  for (const auto& [from, to] : changes) {
    const auto at = text.find(from, text.find("htpSkins") - (from.find("htpSkins") != from.npos ? 1 : 0));
    if (at == text.npos) { Check(false, "the file has " + from); continue; }
    text.replace(at, from.size(), to);
  }
  while (text.size() & 3) text += ' ';
  Bytes out(file.begin(), file.begin() + 20);
  out.insert(out.end(), text.begin(), text.end());
  out.insert(out.end(), file.begin() + 20 + size, file.end());
  const uint32_t all = uint32_t(out.size()), json = uint32_t(text.size());
  std::memcpy(&out[8], &all, 4); std::memcpy(&out[12], &json, 4);
  return out;
}
int main(int, char** argv) {
  pack::Files().Open(argv[1], "");
  const auto file = Load(argv[2]);
  std::string error;
  const auto whole = glb::Read(file, Decode, error);
  if (!whole) { std::printf("WRONG %s\n", error.c_str()); return 1; }
  Check(whole->trouble.empty() && whole->wears.size() == 5, "five skins without a complaint");
  Check(whole->triangles == 18798, "triangles of the boat with the most pieces: " + std::to_string(whole->triangles));
  const char* tiers[] = {"common", "legendary", "epic", "legendary", "epic"};
  for (size_t k = 0; k < 5; ++k) Check(whole->wears[k].tier == tiers[k] && whole->wears[k].group >= 0 && whole->wears[k].own, "skin " + whole->wears[k].key);
  const auto only_first = [&](const char* what, const char* why, const std::vector<std::pair<std::string, std::string>>& changes) {
    std::string e;
    const auto s = glb::Read(With(file, changes), Decode, e);
    Check(s && s->trouble == why && s->wears.size() == 1 && s->looks.size() <= 1 && s->triangles == 18798, std::string(what) + ": only the first skin (" + (s ? s->trouble : e) + ")");
  };
  const auto refused = [&](const char* what, const std::vector<std::pair<std::string, std::string>>& changes) {
    std::string e;
    const auto s = glb::Read(With(file, changes), Decode, e);
    Check(!s && e == "mod-skins", std::string(what) + ": refused (" + (s ? "opened" : e) + ")");
  };
  only_first("a newer version", "skins-version", {{"\"version\":1", "\"version\":2"}});
  only_first("an unknown rarity", "skins-tier", {{"\"legendary\"", "\"mythic\""}});
  refused("two skins with one group", {{"\"group\":\"Skin_02_Sasuke\"", "\"group\":\"Skin_03_Kakashi\""}});
  refused("a group that is not there", {{"\"group\":\"Skin_02_Sasuke\"", "\"group\":\"Nobody\""}});
  only_first("two skins with one key", "skins-key", {{"\"key\":\"sasuke\"", "\"key\":\"naruto\""}});
  only_first("two profiles of one variant", "skins-count", {{"\"variant\":2", "\"variant\":1"}});
  only_first("an animation that is not there", "skins-turbo", {{"\"off\":\"Turbo_Off_S02\"", "\"off\":\"Turbo_Off_S99\""}});
  refused("the first skin without its pieces", {{"\"group\":\"Skin_01_Naruto\"", "\"group\":\"Nobody\""}});
  {  // without a loop, only paint, and the table out of the file: all of them open
    std::string e;
    auto s = glb::Read(With(file, {{",\"loop\":\"Turbo_Loop_S02\"", ""}}), Decode, e);
    Check(s && s->trouble.empty() && s->wears[1].loop.empty(), "a skin without a loop");
    s = glb::Read(With(file, {{"\"group\":\"Skin_03_Kakashi\"", "\"group\":null"}}), Decode, e);
    Check(s && s->trouble.empty() && s->wears[2].group < 0, "a skin of paint only");
    s = glb::Read(With(file, {{"\"htpSkins\"", "\"htpSkinz\""}}), Decode, e);
    Check(s && s->wears.empty() && s->looks.size() == 5, "the old way, without the table");
  }
  mods::Plan plan;
  plan.id = "x"; plan.sure = true;
  plan.tiers = {"epic", "", "common", "", ""};
  const auto built = mods::Build(*whole, plan, pack::Files(), "test", error);
  Check(built.has_value(), "it is built " + error);
  if (built) {
    const auto& w = built->report.wears;
    Check(w.size() == 5 && w[0].tier == "epic" && w[1].tier == "legendary" && w[2].tier == "common", "the rarity of the one who sends it is worth more than the one of the model");
    std::set<std::string> names;
    for (const auto& f : built->files) names.insert(f.name);
    for (const auto& one : w) for (const char* f : {"0", "1", "x", "l", "f"}) Check(names.contains("Rw/B/test/" + mods::SetOf(one.set) + f), "file " + mods::SetOf(one.set) + f);
    std::set<int> sets;
    for (const auto& one : w) sets.insert(one.set);
    Check(sets.size() == 5 && built->shapes.size() == 4, "five sets of pieces");
  }
  Check(wallet::SkinPrice(1, "legendary") == 0 && wallet::SkinPrice(2, "common") == 150 && wallet::SkinPrice(2, "epic") == 300 && wallet::SkinPrice(5, "legendary") == 450 && wallet::SkinPrice(2) == 150 && wallet::SkinPrice(8) == 450, "the prices, inside those there were");
  std::printf("%s\n", bad ? "BAD" : "all right");
  return bad != 0;
}
