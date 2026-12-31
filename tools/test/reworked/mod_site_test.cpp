// The bars the owner of a boat chose on the site, all the way to the numbers of the race, with the launcher's own code:
// mod_site_test <Base.apf> <address of catalog.json> <work folder> <name of the boat> <speed> <acceleration> <handling> <air> <nitro>
// Installs the boat, or updates it when the site has a newer one. The work folder is kept: run it again after an edit.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdio>

#include "../../../app/src/ht_mod_catalog.h"
using namespace ht;
namespace fs = std::filesystem;
static int bad = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok   " : "WRONG", what.c_str()); bad += !ok; }
static std::optional<texture::Image> Decode(std::span<const uint8_t> d) {
  int w, h, n;
  auto* p = stbi_load_from_memory(d.data(), int(d.size()), &w, &h, &n, 4);
  if (!p) return {};
  texture::Image i(w, h);
  std::memcpy(i.pixels.data(), p, size_t(w) * h * 4);
  stbi_image_free(p);
  return i;
}
int main(int argc, char** argv) {
  if (argc != 10) return 2;
  pack::Files().Open(argv[1], "");
  const fs::path work = argv[3];
  std::array<int, 5> chosen;
  for (int k = 0; k < 5; ++k) chosen[size_t(k)] = std::atoi(argv[5 + k]);
  mods::Store store;
  store.Open(work / "MODS", work / "data", &pack::Files(), Decode);
  store.Scan();
  mods::Catalog site;
  site.Open(work / "data", argv[2]);
  site.Refresh();
  for (int i = 0; i < 600 && site.State() == mods::Network::kAsking; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  for (const auto& o : site.Offers()) {
    if (o.name != argv[4]) continue;
    const auto find = [&] { for (const auto& i : store.Items()) if (i.about.id == o.id && i.state == mods::State::kReady) return i; return mods::Item(); };
    const auto before = find();
    std::printf("installed: %s, on the site: %s\n", before.about.id.empty() ? "no" : before.about.version.c_str(), o.version.c_str());
    if (before.about.id.empty() || mods::Compare(o.version, before.about.version) > 0) {
      fs::path zip;
      auto why = site.Download(o, zip, {});
      if (why.empty()) why = store.Install(zip, o.id, nullptr, o.version);
      Check(why.empty(), "download and install " + why);
      store.Scan();
    }
    const auto item = find();
    Check(item.about.version == o.version, "the version of the site is the one in use");
    std::vector<uint8_t> glb;
    const auto about = mods::Look(item.from, "", &glb);
    Check(about.plan.specs == chosen, "the file has the bars chosen");
    std::string error;
    const auto scene = glb::Read(glb, Decode, error);
    const auto built = scene ? mods::Build(*scene, about.plan, pack::Files(), "test", error) : std::nullopt;
    if (!built) { Check(false, "build " + error); break; }
    auto plain = about.plan;
    plain.specs = {};
    const auto base = mods::Build(*scene, plain, pack::Files(), "test", error);
    auto body = built->body, was = base->body;
    const auto number = [](const akjb::Value* v) { return !v ? -1.0f : v->kind == akjb::Value::kFloat ? std::bit_cast<float>(uint32_t(v->bits)) : float(int32_t(v->bits)); };
    static const char* kBars[] = {"TopSpeed", "Acceleration", "Handling", "AirControl"};
    for (size_t k = 0; k < 4; ++k) Check(number(body.At({"Stats", kBars[k]})) == chosen[k], std::string("bar in the game: ") + kBars[k] + " " + std::to_string(chosen[k]));
    std::printf("in the race: %.0f mph, thrust %.0f, steering x%.2f, nitro thrust x%.2f\n", number(body.At({"Engine", "Max Forward Speed"})), number(body.At({"Engine", "Max Thrust"})),
                number(body.At({"Hull", "Fast Steering Speed"})) / number(was.At({"Hull", "Fast Steering Speed"})), number(body.At({"Engine", "Air Boost Long Thrust"})) / number(was.At({"Engine", "Air Boost Long Thrust"})));
    return bad != 0;
  }
  Check(false, "the site has the boat");
  return 1;
}
