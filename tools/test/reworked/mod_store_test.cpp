// The folder of mods from the ZIP to the boat, with good, bad and hostile packages: mod_store_test <Base.apf> <the five ZIPs' folder> <broken ZIPs> <empty work folder>
// The broken ones are made by make_bad_mods.py; each name says the reason it has to be refused with.
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include <cstdio>

#include "../../../app/src/ht_mod_store.h"
using namespace ht;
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
int main(int, char** argv) {
  namespace fs = std::filesystem;
  pack::Files().Open(argv[1], "");
  const fs::path good = argv[2], broken = argv[3], work = argv[4], folder = work / "MODS", data = work / "data";
  fs::remove_all(work);
  mods::Store s;
  const auto open = [&] { s.Open(folder, data, &pack::Files(), Decode); };
  const auto scan = [&] { const auto t = std::chrono::steady_clock::now(); s.Scan(); return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count(); };
  const auto find = [&](const std::string& id) { for (const auto& i : s.Items()) if (i.about.id == id) return i; return mods::Item(); };
  const auto old = [&](const fs::path& p) { fs::last_write_time(p, fs::file_time_type::clock::now() - std::chrono::hours(1)); };
  open();
  scan();
  Check(s.Items().empty(), "no folder at all: nothing, no error");
  Check(s.Prepare().empty() && fs::is_directory(folder), "the folder is made");
  for (const auto& f : fs::directory_iterator(good)) { fs::copy_file(f, folder / f.path().filename()); old(folder / f.path().filename()); }
  auto ms = scan();
  const auto five = s.Items();
  Check(five.size() == 5 && std::all_of(five.begin(), five.end(), [](auto& i) { return i.state == mods::State::kReady; }), "the five of the kit are ready, " + std::to_string(ms) + " ms");
  ms = scan();
  Check(ms < 700, "again, from what was kept: " + std::to_string(ms) + " ms");
  const auto boats = s.Boats();
  Check(boats.size() == 5 && boats[0].files.size() > 15 && boats[0].Surface().size() == 2048u * 2048 && s.Boat(s.Items()[0], false)->photo.width == 480, "whole boats come out");
  {  // the parts are read from the file when they are asked, also after it was removed with the game open
    std::map<std::string, std::vector<uint8_t>> parts;
    bool whole = true;
    for (const auto& b : boats) for (const auto& [name, p] : b.files) { parts[name] = p.Read(); whole &= p.size > 0 && parts[name].size() == p.size; }
    Check(whole && parts.size() > 75, "every part is read when it is asked");
    std::error_code gone;
    for (const auto& i : s.Items()) fs::remove(work / "data" / "cache" / i.build, gone);
    bool same = true;
    for (const auto& b : boats) for (const auto& [name, p] : b.files) same &= p.Read() == parts[name];
    Check(same, "and is still there after the file was removed");
    scan();
  }
  const std::string torque = "reworked.torque_28";
  // The same ZIP under another name, and off, and on.
  fs::copy_file(folder / "Torque_28.zip", folder / "outra copia.zip"); old(folder / "outra copia.zip");
  scan();
  Check(s.Items().size() == 5, "the same content twice is one boat");
  fs::remove(folder / "outra copia.zip");
  s.SetOff(torque, true); scan();
  Check(find(torque).state == mods::State::kOff && s.Boats().size() == 4, "off");
  s.SetOff(torque, false); scan();
  Check(find(torque).state == mods::State::kReady, "on again");
  // Every bad one is refused for its own reason, and the good ones stay.
  std::map<std::string, std::string> want;
  for (const auto& f : fs::directory_iterator(broken / "bad")) {
    auto name = f.path().stem().string();
    fs::copy_file(f, folder / f.path().filename()); old(folder / f.path().filename());
    for (const char* cut : {"-1", "-2", "-3", "-4", "-files"}) if (name.ends_with(cut)) { name.resize(name.size() - std::strlen(cut)); break; }
    want[f.path().filename().string()] = name;
  }
  ms = scan();
  size_t right = 0;
  for (const auto& i : s.Items()) if (const auto w = want.find(i.file); w != want.end()) { const bool ok = i.state == mods::State::kError && i.error == w->second; right += ok; if (!ok) Check(false, i.file + " gave " + i.error); }
  Check(right == want.size(), std::to_string(right) + " bad packages refused for the right reason, " + std::to_string(ms) + " ms");
  Check(s.Boats().size() == 5 && !fs::exists(work / "fora.txt"), "the good ones stay and nothing got out");
  for (const auto& [file, why] : want) fs::remove(folder / file);
  // The unusual ones.
  for (const auto& f : fs::directory_iterator(broken / "good")) { fs::copy_file(f, folder / f.path().filename()); old(folder / f.path().filename()); }
  scan();
  std::string local;
  for (const auto& i : s.Items()) {
    std::printf("      %s | %s %s | %s | %s | jets %d%s%s\n", i.file.c_str(), i.about.name.c_str(), i.about.version.c_str(), i.about.id.c_str(), i.state == mods::State::kReady ? "ready" : i.state == mods::State::kReview ? "review" : i.state == mods::State::kOther ? "other version" : i.error.c_str(), i.jets, i.notes.empty() ? "" : " ", i.notes.empty() ? "" : i.notes[0].c_str());
    if (i.about.id.starts_with("local.")) local = i.about.id;
  }
  size_t locals = 0, ready = 0;
  for (const auto& i : s.Items()) { locals += i.about.id == local && i.state == mods::State::kReady; ready += i.state == mods::State::kReady || i.state == mods::State::kReview; }
  Check(locals == 1, "a bare model has an id of its own, the same however it is packed");
  Check(ready == 11, "eleven boats");
  Check(find("community.0b6f3f0a-1111-4222-8333-444455556666").jets == 2, "one of the community");
  // Two versions: the newest is used; the player picks the other; and goes back.
  std::string first, second;
  for (const auto& i : s.Items()) if (i.about.id == torque) (i.about.version == "1.0.0" ? first : second) = i.about.sha;
  Check(find(torque).about.id == torque && !first.empty() && !second.empty(), "both versions are seen");
  const auto used = [&] { for (const auto& i : s.Items()) if (i.about.id == torque && i.state == mods::State::kReady) return i.about.version; return std::string(); };
  Check(used() == "1.0.10", "1.0.10 is newer than 1.0.0");
  s.Pick(torque, first); scan();
  Check(used() == "1.0.0", "the player picked 1.0.0");
  open(); scan();
  Check(used() == "1.0.0", "and it is remembered");
  // A model whose geometry is a file beside it, in the same ZIP.
  std::string beside;
  Check(s.Install(broken / "good/ao_lado.zip", "", &beside).empty(), "its geometry in another file of the ZIP");
  scan();
  Check(find(beside).state == mods::State::kReady && find(beside).jets == 2, "and it works like the others");
  s.Remove(find(beside), true); scan();
  // Installing, going back, removing.
  Check(s.Install(broken / "good/versao2.zip", torque).empty(), "installed");
  scan();
  for (const auto& i : s.Items()) std::printf("      %s %s %.8s %d\n", i.file.c_str(), i.about.id.c_str(), i.about.sha.c_str(), int(i.state));
  for (const auto& f : fs::directory_iterator(folder)) std::printf("      - %s\n", f.path().filename().string().c_str());
  std::printf("      %s, Torque_28.zip %d, old %d\n", used().c_str(), fs::exists(folder / "Torque_28.zip"), s.HasOld(mods::BoatId(torque)));
  Check(used() == "1.0.10" && !fs::exists(folder / "Torque_28.zip") && s.HasOld(mods::BoatId(torque)), "the update took its place, the old one is kept");
  { const auto why = s.Back(mods::BoatId(torque)); Check(why.empty(), "back " + why); } scan();
  Check(used() == "1.0.0", "back to 1.0.0");
  const auto before = used();
  Check(s.Install(broken / "bad/zip-damaged-1.zip", torque) == "zip-damaged", "a cut download is refused"); scan();
  Check(used() == before, "and the installed one stays");
  Check(s.Install(good / "Brasa_23.zip", torque) == "mod-other", "another boat in the place of this one is refused");
  // Out of the selection: no ZIP and nothing built stays, what the player did does. For good: nothing stays.
  const auto name = mods::BoatId(torque), sha20 = find(torque).about.sha.substr(0, 20);
  const auto zips = [&] { int n = 0; for (const auto& f : fs::recursive_directory_iterator(work)) if (f.is_regular_file() && (f.path().extension() == ".zip" ? mods::Look(f, "").id == torque : f.path().string().find(sha20) != std::string::npos)) ++n; return n; };
  const auto gone = [&] { for (const auto& [boat, a] : s.Gone()) if (boat == name) return a; return mods::About(); };
  { mods::Plan p; p.height = .25f; s.SetFix(name, p); } scan();
  Check(s.Remove(find(torque), false).empty(), "removed"); scan();
  Check(used().empty() && zips() == 0 && fs::exists(data / "fix" / (name + ".json")), "out of the selection: its ZIP is not on the disk, its corrections are, " + std::to_string(zips()));
  open(); scan();
  Check(gone().id == torque && gone().version == "1.0.0" && !gone().name.empty(), "and the list says what it was");
  Check(s.Install(good / "Torque_28.zip", torque).empty(), "installed again"); scan();
  Check(used() == "1.0.0" && gone().id.empty() && find(torque).corrected, "it is back, with the corrections, and off the list");
  Check(s.Remove(find(torque), true).empty(), "removed for good"); scan();
  const auto forget = update::Slurp(data / "forget.txt");
  Check(used().empty() && zips() == 0 && gone().id.empty() && !fs::exists(data / "fix" / (name + ".json")) && forget.find(name + "\n") != forget.npos && update::Slurp(data / "registry.json").find(torque) == std::string::npos, "nothing of it stays");
  Check(s.Install(good / "Torque_28.zip", torque).empty(), "installed once more"); scan();
  Check(s.Remove(find(torque), false).empty() && s.Forget(name, torque).empty() && gone().id.empty(), "from the list of the removed, for good");
  Check(s.Install(good / "Torque_28.zip", torque).empty(), "and back"); scan();
  Check(used() == "1.0.0" && !find(torque).corrected, "as new");
  // A changed model without an id is another boat until the player says which one it replaces.
  std::string one, two;
  Check(s.Install(broken / "good/sem_id_1.zip", "", &one).empty() && s.Install(broken / "good/sem_id_2.zip", "", &two).empty() && one != two, "two contents, two ids");
  scan();
  const auto newer = find(two).about;
  Check(find(one).state != mods::State::kError && find(two).state != mods::State::kError, "both are boats, even with the same name");
  s.Join(newer, one); scan();
  const auto sha_used = [&](const std::string& id) { std::string used; for (const auto& i : s.Items()) if (i.about.id == id && (i.state == mods::State::kReady || i.state == mods::State::kReview)) used += i.about.sha; return used; };
  Check(sha_used(one) == newer.sha && find(two).about.id.empty(), "joined: the new content under the old id");
  open(); scan();
  Check(sha_used(one) == newer.sha, "and it is remembered");
  s.Join(newer, mods::Store::OwnId(newer)); scan();
  Check(sha_used(two) == newer.sha && !sha_used(one).empty() && sha_used(one) != newer.sha, "a boat apart again");
  s.Remove(find(one), true); s.Remove(find(two), true); scan();
  // Centimetres, a quarter turn, away from the origin: the same boat comes out.
  std::string odd;
  { const auto why = s.Install(broken / "good/outra_medida.zip", "", &odd); Check(why.empty(), "another unit, direction and origin " + why); } scan();
  const auto &plain = find(torque), &turned = find(odd);
  std::printf("      %.2f %.2f %.2f against %.2f %.2f %.2f, jets %d and %d\n", turned.size.x, turned.size.y, turned.size.z, plain.size.x, plain.size.y, plain.size.z, turned.jets, plain.jets);
  Check(std::abs(turned.size.x - plain.size.x) < 0.05f && std::abs(turned.size.y - plain.size.y) < 0.05f && std::abs(turned.size.z - plain.size.z) < 0.05f, "the same size as the right one");
  Check(turned.jets == plain.jets && turned.shape == plain.shape, "the same nozzles and hull");
  s.Remove(find(odd), true); scan();
  // A correction: outside the ZIP, it builds again and stays with a new version.
  auto plan = s.Fix(mods::BoatId(torque));
  plan.own_jets = true;
  plan.jets = {{"FX_Boost_L", {-0.7f, -4.3f, 0.3f}, {0, -1, 0}, 0.2f}};
  s.SetFix(mods::BoatId(torque), plan); scan();
  Check(find(torque).jets == 1 && find(torque).corrected, "corrected: one jet");
  s.SetFix(mods::BoatId(torque), {}); scan();
  Check(find(torque).jets == 2 && !find(torque).corrected, "as found again");
  // What was kept is damaged on the disk: made again.
  { const auto f = data / "cache" / find(torque).build; std::string t = update::Slurp(f); t[t.size() / 2] ^= 1; std::ofstream(f, std::ios::binary) << t; }
  scan();
  Check(find(torque).state == mods::State::kReady && s.Boat(find(torque)).has_value(), "a damaged copy is made again");
  // The limit of boats: a new one waits for another to go, a new version of one that is here does not.
  {
    const auto here = s.Items();
    std::set<std::string> ids;
    for (const auto& i : here) if (i.error.empty()) ids.insert(i.about.id);
    s.most = ids.size();
    Check(s.Install(broken / "good/outra_medida.zip", "") == "mod-full", "full: one more does not come in");
    scan();
    Check(s.Items().size() == here.size(), "and nothing changed");
    Check(s.Room(torque).empty() && s.Install(find(torque).from, "") == "", "the same boat again can");
    scan();
    s.most = ids.size() - 1; scan();
    const auto out = s.Items();
    Check(std::count_if(out.begin(), out.end(), [](auto& i) { return i.error == "mod-full"; }) == 1 && s.Boats().size() <= s.most, "one too many in the folder: it stays out, with the reason");
    s.most = 100; scan();
    Check(s.Items().size() == here.size() && find(torque).error.empty(), "with room again it is back");
  }
  std::printf(bad ? "%d WRONG\n" : "all right\n", bad);
  return bad != 0;
}
