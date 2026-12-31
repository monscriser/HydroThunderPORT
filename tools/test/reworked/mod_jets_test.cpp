// N02 and N03: mod_jets_test <Base.apf> <nitro_30fps.csv> <folder BARCOS>
// Every frame of the turbo against the reference table, then the same boats with their markers removed, moved, turned
// round or doubled: the builder has to find the same nozzles or ask for a review, never trust the marker.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>

#include "../../../app/src/ht_mod_build.h"
using namespace ht;
using model::Vec;
static std::vector<uint8_t> Load(const std::string& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
static float Angle(Vec a, Vec b) { return std::acos(std::clamp(model::Dot(model::Unit(a), model::Unit(b)), -1.f, 1.f)) * 57.29578f; }
static float Far(Vec a, Vec b) { const Vec d = a - b; return std::sqrt(model::Dot(d, d)); }
int main(int, char** argv) {
  pack::Files().Open(argv[1], "");
  int bad = 0;
  std::map<std::string, std::string> out;
  std::mutex lock;
  std::vector<std::thread> all;
  for (const std::string boat : {"Arraia_07", "Aurora_12", "Brasa_23", "Orbita_09", "Torque_28"}) all.emplace_back([&, boat] {
    std::string text; int wrong = 0; char line[256];
    const auto say = [&](bool ok, const char* format, auto... v) { std::snprintf(line, sizeof line, format, v...); text += std::string(ok ? "ok    " : "WRONG ") + boat + ": " + line + "\n"; wrong += !ok; };
    const std::string base = std::string(argv[3]) + "/" + boat + "/";
    std::string error;
    const auto scene = glb::Read(Load(base + boat + ".glb"), [](auto) { return std::optional<texture::Image>(); }, error);
    const auto raw = Load(base + "mod.json");
    const auto j = json::Read({reinterpret_cast<const char*>(raw.data()), raw.size()});
    if (!scene || !j) { say(false, "%s", error.c_str()); }
    else {
      const std::string id = (*j)["id"].Text();
      std::ifstream csv(argv[2]); std::string row; int rows = 0; float place = 0, turn = 0;
      while (std::getline(csv, row)) {
        std::vector<std::string> c; std::stringstream s(row); for (std::string f; std::getline(s, f, ',');) c.push_back(f);
        if (c.size() < 12 || c[0] != id) continue;
        const glb::Clip* clip = nullptr; for (const auto& k : scene->clips) if (k.name == c[1]) clip = &k;
        const int node = scene->Find(c[4]);
        if (!clip || node < 0) { say(false, "no %s %s", c[1].c_str(), c[4].c_str()); break; }
        const auto pose = scene->Pose(clip, std::stof(c[3]));
        place = std::max(place, Far(pose[size_t(node)].Point({}), {std::stof(c[6]), std::stof(c[7]), std::stof(c[8])}));
        turn = std::max(turn, Angle(pose[size_t(node)].Direction({0, 0, -1}), {std::stof(c[9]), std::stof(c[10]), std::stof(c[11])}));
        ++rows;
      }
      say(rows >= 35 && place < 0.001f && turn < 0.5f, "%d poses of the table: at most %.2f mm and %.2f degrees away", rows, place * 1000, turn);
      mods::Plan plan; plan.id = id; plan.sure = true;
      for (const auto& n : (*j)["turbo"]["boostNodes"].list) plan.boost.push_back(n.Text());
      for (const auto& n : (*j)["wakeNodes"].list) plan.wake.push_back(n.Text());
      const auto right = mods::Build(*scene, plan, pack::Files(), "a", error);
      say(right && !right->report.Review() && right->report.jets.size() == plan.boost.size(), "as delivered: %d nozzles", right ? int(right->report.jets.size()) : -1);
      const auto jets = right ? right->report.jets : std::vector<mods::Nozzle>();
      const auto altered = [&](const char* what, auto change) {
        glb::Scene s = *scene; mods::Plan p = plan; change(s, p);
        const auto r = mods::Build(s, p, pack::Files(), what, error);
        if (!r) { say(false, "%s: %s", what, error.c_str()); return; }
        float worst = 0;
        for (const auto& a : r->report.jets) { float near = 99; for (const auto& b : jets) near = std::min(near, Far(a.at, b.at)); worst = std::max(worst, near); }
        const bool same = r->report.jets.size() == jets.size() && worst < 0.12f;
        std::string notes; for (const auto& n : r->report.notes) if (n.starts_with("jets")) notes += " " + n;
        say(same || r->report.Review(), "%s: %d nozzles, %.0f cm from the right ones, %s%s", what, int(r->report.jets.size()), worst * 100, r->report.Review() ? "asks for a review" : "ready", notes.c_str());
      };
      altered("markers removed", [](glb::Scene& s, mods::Plan& p) { for (auto& n : s.nodes) if (n.name.starts_with("FX_Boost")) n.name = "Empty"; p.boost.clear(); });
      altered("one marker moved 1.2 m up", [](glb::Scene& s, mods::Plan& p) { s.nodes[size_t(s.Find(p.boost[0]))].pose.at.y += 1.2f; });
      altered("one marker 60 cm into the hull", [](glb::Scene& s, mods::Plan& p) { s.nodes[size_t(s.Find(p.boost[0]))].pose.at.z += 0.6f; });
      altered("markers turned round", [](glb::Scene& s, mods::Plan& p) { for (const auto& b : p.boost) s.nodes[size_t(s.Find(b))].pose.turn = {0, 1, 0, 0}; });
      altered("a marker twice", [](glb::Scene& s, mods::Plan& p) { auto n = s.nodes[size_t(s.Find(p.boost[0]))]; n.name = "FX_Boost_Again"; s.nodes.push_back(n); p.boost.push_back(n.name); });
      altered("the wake named as a nozzle", [](glb::Scene&, mods::Plan& p) { if (!p.wake.empty()) p.boost.push_back(p.wake[0]); });
    }
    std::lock_guard guard(lock); out[boat] = text; bad += wrong;
  });
  for (auto& t : all) t.join();
  for (const auto& [b, t] : out) std::printf("%s", t.c_str());
  std::printf("%s\n", bad ? "WRONG" : "all right");
  return bad ? 1 : 0;
}
