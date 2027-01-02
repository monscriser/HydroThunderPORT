// The list of the site and its downloads, against a server that misbehaves (catalog_server.py):
// mod_catalog_test <Base.apf> <port> <empty work folder> [live]. With "live" it reads the real list and installs its boats.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdio>

#include "../../../app/src/ht_mod_catalog.h"
using namespace ht;
namespace fs = std::filesystem;
static int bad = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok   " : "WRONG", what.c_str()); std::fflush(stdout); bad += !ok; }
static std::optional<texture::Image> Decode(std::span<const uint8_t> d) {
  int w, h, n;
  auto* p = stbi_load_from_memory(d.data(), int(d.size()), &w, &h, &n, 4);
  if (!p) return {};
  texture::Image i(w, h);
  std::memcpy(i.pixels.data(), p, size_t(w) * h * 4);
  stbi_image_free(p);
  return i;
}
static mods::Network Ask(mods::Catalog& c) {
  c.Refresh();
  for (int i = 0; i < 600 && c.State() == mods::Network::kAsking; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  return c.State();
}
int main(int argc, char** argv) {
  using mods::Network;
  pack::Files().Open(argv[1], "");
  const fs::path work = argv[3], folder = work / "MODS", data = work / "data";
  fs::remove_all(work);
  const std::string base = std::string("http://127.0.0.1:") + argv[2] + "/";
  mods::Store s;
  s.Open(folder, data, &pack::Files(), Decode);
  const auto find = [&](const std::string& id) { for (const auto& i : s.Items()) if (i.about.id == id) return i; return mods::Item(); };
  const auto get = [&](mods::Catalog& c, const mods::Offer& o) {
    fs::path zip;
    auto why = c.Download(o, zip, {});
    if (why.empty()) why = s.Install(zip, o.id, nullptr, o.version);
    std::error_code ec;
    if (!zip.empty()) fs::remove(zip, ec);
    s.Scan();
    return why;
  };
  if (argc > 4) {
    mods::Catalog c;
    c.Open(data);
    Check(Ask(c) == Network::kWhole, "the real site answers");
    std::map<std::string, int> jets{{"reworked.arraia_07", 2}, {"reworked.brasa_23", 1}, {"reworked.aurora_12", 4}, {"reworked.orbita_09", 3}, {"reworked.torque_28", 2}};
    for (const auto& o : c.Offers()) {
      const auto why = o.Whole() ? get(c, o) : "not whole";
      const auto i = find(o.id);
      Check(why.empty() && i.state == mods::State::kReady && (!jets.contains(o.id) || i.jets == jets[o.id]), o.name + " " + o.version + ": " + (why.empty() ? std::to_string(i.jets) + " jets, " + i.shape : why));
      c.Cover(o);
    }
    std::this_thread::sleep_for(std::chrono::seconds(3));
    size_t covers = 0;
    for (const auto& o : c.Offers()) covers += Decode(c.Cover(o)).has_value();
    Check(covers == c.Offers().size(), std::to_string(covers) + " pictures");
    return bad != 0;
  }
  const auto fresh = [](const mods::Catalog& c) { size_t n = 0; for (const auto& o : c.Offers()) n += o.fresh; return n; };
  {
    mods::Catalog c;
    c.Open(data, base + "down/catalog.json");
    Check(Ask(c) == Network::kOffline && c.Offers().empty(), "no list and none kept: offline, nothing breaks");
  }
  {  // the order of the site: the most downloaded first, whoever made them; equal ones as they came
    const auto l = mods::ReadListing(R"({"formatVersion":1,"items":[{"id":"a.a","version":"1","name":"A","downloads":3,"community":false},{"id":"b.b","version":"1","name":"B","downloads":9,"community":true,"specs":{"bars":{"speed":8,"acceleration":5,"handling":6,"air":4,"nitro":7}}},{"id":"c.c","version":"1","name":"C","community":true,"rating":5,"voteCount":4},{"id":"d.d","version":"1","name":"D","downloads":9}]})", base + "catalog.json");
    std::string by_downloads, by_rating;
    if (l) { auto o = l->offers; mods::Order(o, false); for (const auto& i : o) by_downloads += i.name; mods::Order(o, true); by_rating = o[0].name; }
    Check(by_downloads == "BDAC" && by_rating == "C", "the most downloaded first: " + by_downloads);
    Check(l && l->offers[1].bars == std::array<int, 5>{8, 5, 6, 4, 7} && mods::Strength(l->offers[0].bars, "Catamarã")[2] == 9, "the bars of a boat of the site");
  }
  mods::Catalog c;
  c.Open(data, base + "whole/catalog.json");
  Check(c.Offers().empty() && Ask(c) == Network::kWhole && fresh(c) == 5, "the whole list: five boats");
  const auto offers = c.Offers();
  Check(offers[0].rating == 4.5 && offers[0].votes == 12 && !offers[0].video.empty() && !offers[0].viewer.empty(), "rating, votes, video and 3D view");
  c.Cover(offers[0]);
  for (int i = 0; i < 40 && c.Cover(offers[0]).empty(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  Check(c.Cover(offers[0]).size() == 12, "a picture is fetched and kept");
  Check(get(c, offers[0]).empty() && find(offers[0].id).state == mods::State::kReady, "installed from the site");
  {
    fs::path zip;
    int pieces = 0;
    Check(c.Download(offers[1], zip, [&](uint64_t) { return ++pieces < 2; }) == "stopped" && !fs::exists(zip), "a download can be stopped");
  }
  const auto before = find(offers[0].id).about.sha;
  const auto one = [&](const char* how, const char* want, const char* what) {
    mods::Catalog o;
    o.Open(work / "other", base + how + "/catalog.json");
    const auto state = Ask(o);
    const auto list = o.Offers();
    const auto why = state == Network::kWhole && !list.empty() ? get(o, list[0]) : "no list";
    Check(why == want && find(offers[0].id).about.sha == before && find(offers[0].id).state == mods::State::kReady, std::string(what) + ": " + why + ", the installed one stays");
  };
  one("hash", "site-hash", "wrong SHA-256");
  one("size", "site-size", "larger than the list says");
  one("short", "site-size", "smaller than the list says");
  one("cut", "site-network", "the connection falls in the middle");
  one("away", "site-network", "sent to another address");
  one("other", "mod-other", "the ZIP is of another boat");
  one("newer", "mod-other", "the ZIP is of another version");
  one("outside", "site-offer", "an address out of the site");
  Check(fs::is_empty(data / "incoming"), "nothing is left of the downloads");
  {
    mods::Catalog o;
    o.Open(work / "other", base + "outside/catalog.json");
    Ask(o);
    size_t whole = 0;
    for (const auto& i : o.Offers()) whole += i.Whole();
    Check(whole == 2 && o.Offers()[3].page.empty(), "only the addresses of the site are kept");
    mods::Catalog b;
    b.Open(work / "bare", base + "bare/catalog.json");
    Check(Ask(b) == Network::kWhole && b.Offers().size() == 6 && !b.Offers()[0].Whole(), "a boat with only a name is shown and cannot be installed");
    mods::Catalog d;
    d.Open(work / "odd", base + "odd/catalog.json");
    Check(Ask(d) == Network::kWhole && d.Offers().size() == 5, "what is wrong in the list is left out");
  }
  for (const char* how : {"down", "garbage", "future", "partial", "fewer"}) {
    mods::Catalog o;
    o.Open(data, base + how + "/catalog.json");
    Check(o.Offers().size() == 5 && fresh(o) == 0, std::string(how) + ": the kept list shows at once, none to install");
    const auto state = Ask(o);
    if (std::string(how) == "partial") Check(state == Network::kPartial && o.Offers().size() == 5 && fresh(o) == 2, "partial: two to install, the others only seen");
    else if (std::string(how) == "fewer") Check(state == Network::kWhole && o.Offers().size() == 4 && fresh(o) == 4, "a whole list without a boat: it is no longer offered");
    else Check(state == Network::kOffline && o.Offers().size() == 5 && fresh(o) == 0, std::string(how) + ": offline with the kept list");
  }
  Check(find(offers[0].id).state == mods::State::kReady, "the installed boat stays through all of it");
  std::printf(bad ? "%d WRONG\n" : "all right\n", bad);
  return bad != 0;
}
