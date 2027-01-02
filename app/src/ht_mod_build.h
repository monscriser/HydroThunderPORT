#pragma once
// Makes a boat of the game out of a model that came from outside: looks at it (which way it points, how big it is, where
// the jets come out, what is hull and what is paint) and writes the files the game wants, on the moulds of an original
// boat. Pure: a scene and the packs in, files and a report out. Never changes what it was given.
#include <numeric>
#include <set>

#include "ht_balance.h"
#include "ht_glb.h"
#include "ht_mod_mesh.h"
#include "ht_mod_shapes.h"
#include "ht_mod_smoke.h"
#include "ht_pack.h"
#include "ht_render.h"

namespace ht::mods {
using glb::Matrix;
using model::Vec;
inline constexpr float kBlowFaster = 2.5f;  // the loop of a turbo turns this much faster while it blows
inline constexpr int kBuilder = 17;  // a new number builds every mod again

// What the owner of a boat chooses for it, as the bars of the game: 1 to 10 each, kSpecBudget for the five together. An
// original has 19 to 33 in the first four. Who asks for more gets less of what is highest, whatever wrote the file.
inline constexpr std::array<const char*, 5> kSpecs{"speed", "acceleration", "handling", "air", "nitro"};
inline constexpr int kSpecBudget = 30;
inline std::array<int, 5> Fair(std::array<int, 5> v) {
  if (std::all_of(v.begin(), v.end(), [](int x) { return x == 0; })) return v;
  for (int& x : v) x = std::clamp(x, 1, 10);
  while (std::accumulate(v.begin(), v.end(), 0) > kSpecBudget) --*std::max_element(v.begin(), v.end());
  return v;
}
// The bars of a boat as the player sees them. Without a choice of its owner they are those of the original it is made on, by its hull.
inline std::array<int, 5> Strength(const std::array<int, 5>& specs, std::string_view hull) {
  if (specs[0]) return Fair(specs);
  const auto has = [&](std::string_view t) { return hull.find(t) != hull.npos; };
  return has("atamar") ? std::array<int, 5>{5, 6, 9, 4, 5} : has("lat") || has("chato") || has("plano") ? std::array<int, 5>{7, 7, 3, 7, 5} : std::array<int, 5>{6, 8, 5, 6, 5};
}
struct Nozzle { std::string node; Vec at, way{0, -1, 0}; float size = 0.2f; };  // in the space of the boat at rest, x right, y bow, z up; node: what carries it
struct Plan {  // what the package says and what the player corrected
  std::string id, name, root, on = "Turbo_On", off = "Turbo_Off", loop = "Turbo_Loop";
  std::array<std::string, 3> paint;       // materials: main, secondary, detail
  std::vector<std::string> boost, wake;   // nodes
  Vec jet{0, 0, -1};                      // of the boost nodes
  bool sure = false;                      // the package says how it is turned and its unit
  float unit = 1;
  // corrections
  int turn = -1;                          // quarters; -1: as found
  float scale = 0, height = 0;            // 0: as found; metres up
  std::string shape;                      // DeepV, Catamaran, Flatbottom
  bool own_jets = false;
  std::vector<Nozzle> jets;
  std::vector<std::string> tiers;         // the rarity its author chose for each skin on the site; empty: as the model says
  std::array<int, 5> specs{};             // what its owner chose (ht::mods::kSpecs); all zero: those of the original it is made on
};
// One skin of a boat whose skins have pieces or a turbo of their own. `set`: the files it uses, 0 for those of the first skin.
struct Wear { std::string tier; int set = 0; float open = 0, close = 0, loop = 0; };
inline std::string SetOf(int set) { return set ? std::to_string(set) + "/" : std::string(); }  // before "0", "x"... in the folder of the boat
struct Report {
  std::string shape;
  Vec low, high;
  int turn = 0, bones = 0, smokes = 0;    // smokes: exhausts
  float scale = 1, open = 0, close = 0, loop = 0;  // seconds; loop: 0 when the open turbo stands still
  size_t triangles = 0, drawn = 0, vertices = 0, second = 0, third = 0;
  std::vector<Nozzle> jets, wakes;
  std::vector<Wear> wears;                // one for each skin, or empty: they are only paint and have no rarity
  std::vector<std::string> notes;         // codes: what the player should look at
  bool Review() const { for (const auto& n : notes) if (n.starts_with("jets")) return true; return false; }
};
struct File { std::string type, name; std::vector<uint8_t> bytes; };
struct Built {
  std::vector<File> files;
  akjb::Value body, skins;                // as in BoatBodyDB and BoatSkinDB
  model::Model shape;                     // to draw it
  texture::Image sheet;
  std::vector<uint8_t> surface;           // what is paint on the sheet
  std::vector<std::string> looks;         // the names of its skins, when the file has more than one
  std::vector<model::Model> shapes;       // of the other sets of files: 1, 2...
  std::vector<texture::Image> sheets;     // of the other skins
  std::vector<std::string> carriers;      // the node of the file each bone comes from
  Report report;
};
inline std::string BoatId(const std::string& id) {  // the name of the boat in the game and in the garage
  std::string out = "Mod_";
  for (const unsigned char c : id) out += std::isalnum(c) ? char(c) : '_';
  if (out.size() <= 32) return out;
  uint64_t h = 14695981039346656037ull;
  for (const unsigned char c : id) h = (h ^ c) * 1099511628211ull;
  char tail[12];
  std::snprintf(tail, sizeof tail, "_%08x", unsigned(h ^ h >> 32));
  return out.substr(0, 23) + tail;
}

namespace detail {
inline Matrix Turned(int quarters) {  // the file (x left, y up, z bow) to the boat (x right, y bow, z up)
  const Matrix base{{{-1, 0, 0, 0}, {0, 0, 1, 0}, {0, 1, 0, 0}}};
  static constexpr float c[4] = {1, 0, -1, 0}, s[4] = {0, 1, 0, -1};
  const int q = quarters & 3;
  return Matrix{{{c[q], -s[q], 0, 0}, {s[q], c[q], 0, 0}, {0, 0, 1, 0}}} * base;
}
struct Triangles { std::vector<std::array<Vec, 3>> face; std::vector<int> node, material; };
inline Triangles Posed(const glb::Scene& s, const std::vector<Matrix>& pose, const std::vector<int>& group = {}) {  // group: without what only some skin has
  Triangles t;
  for (size_t n = 0; n < s.nodes.size(); ++n) {
    if (s.nodes[n].mesh < 0 || (!group.empty() && group[n] >= 0)) continue;
    const bool flip = pose[n].Size() < 0;
    for (const auto& p : s.meshes[size_t(s.nodes[n].mesh)])
      for (size_t k = 0; k + 2 < p.indices.size(); k += 3) {
        const Vec a = pose[n].Point(p.at[p.indices[k]]), b = pose[n].Point(p.at[p.indices[k + 1]]), c = pose[n].Point(p.at[p.indices[k + 2]]);
        t.face.push_back(flip ? std::array{a, c, b} : std::array{a, b, c});
        t.node.push_back(int(n)); t.material.push_back(p.material);
      }
  }
  return t;
}
inline std::pair<Vec, Vec> BoxOf(const Triangles& t) {
  Vec low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
  for (const auto& f : t.face) for (const Vec v : f) {
    low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
    high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
  }
  return {low, high};
}
// How far along the ray the first triangle is.
inline float Hit(const Triangles& t, Vec from, Vec way, float most) {
  for (const auto& f : t.face) {
    const Vec e = f[1] - f[0], g = f[2] - f[0], p = model::Cross(way, g);
    const float d = model::Dot(e, p);
    if (std::fabs(d) < 1e-9f) continue;
    const Vec s = from - f[0];
    const float u = model::Dot(s, p) / d;
    if (u < 0 || u > 1) continue;
    const Vec q = model::Cross(s, e);
    const float v = model::Dot(way, q) / d;
    if (v < 0 || u + v > 1) continue;
    const float k = model::Dot(g, q) / d;
    if (k > 0 && k < most) most = k;
  }
  return most;
}
inline float Area(const std::array<Vec, 3>& f) { const Vec n = model::Cross(f[1] - f[0], f[2] - f[0]); return std::sqrt(model::Dot(n, n)) / 2; }

// The bow is the narrow end. Quarters to turn so that it points ahead.
inline int Bow(const Triangles& t) {
  const auto [low, high] = BoxOf(t);
  const int side = high.x - low.x > (high.y - low.y) * 1.15f ? 1 : 0;  // longer across than along
  float wide[2]{};
  for (const auto& f : t.face) for (const Vec v : f) {
    const float along = side ? (v.x - low.x) / (high.x - low.x) : (v.y - low.y) / (high.y - low.y);
    const float across = std::fabs(side ? v.y - (low.y + high.y) / 2 : v.x - (low.x + high.x) / 2);
    if (along > 0.88f) wide[1] = std::max(wide[1], across);
    if (along < 0.12f) wide[0] = std::max(wide[0], across);
  }
  const bool ahead = wide[1] <= wide[0] * 1.02f;
  return side ? (ahead ? 1 : 3) : (ahead ? 0 : 2);
}
// The nozzles and the wake are at the stern: what the marks of a mod say of its bow, or -1. A pointed stern (fins, a tail) would be
// taken for the bow by its form alone, and what the site publishes does not say which way the boat looks.
inline int BowOfMarks(const glb::Scene& s, const Plan& plan, const std::vector<Matrix>& pose, const Triangles& t) {
  const auto [low, high] = BoxOf(t);
  Vec sum{};
  int count = 0;
  const auto take = [&](size_t i) { sum = sum + pose[i].Point({}) - (low + high) * 0.5f; ++count; };
  for (const auto* names : {&plan.boost, &plan.wake}) for (const auto& name : *names) if (const int k = s.Find(name); k >= 0) take(size_t(k));
  if (!count) for (size_t i = 0; i < s.nodes.size(); ++i) if (s.nodes[i].mesh < 0) {
    std::string name = s.nodes[i].name;
    for (auto& ch : name) ch = char(std::tolower(uint8_t(ch)));
    if (name.starts_with("fx_boost") || name.starts_with("fx_wake")) take(i);
  }
  if (!count) return -1;
  const float x = sum.x / count / std::max(high.x - low.x, 1e-4f), y = sum.y / count / std::max(high.y - low.y, 1e-4f);
  if (std::max(std::fabs(x), std::fabs(y)) < 0.15f) return -1;  // amidships: they say nothing
  return std::fabs(y) >= std::fabs(x) ? (y < 0 ? 0 : 2) : (x < 0 ? 1 : 3);
}
inline std::string ShapeOf(const Triangles& t, Vec low, Vec high) {
  // The lowest point across the boat, in ten slices along it. A second hull is in the water, with a tunnel beside it, along most
  // of the boat: wheels, fins and cannons at the sides are not hulls. The site (fonte/conferir.js) and its kit count the same way.
  constexpr int kSlices = 10, kAcross = 16;
  float bottom[kSlices][kAcross], half = 0.1f;
  for (auto& slice : bottom) std::fill(std::begin(slice), std::end(slice), 9.0f);
  for (const auto& f : t.face) for (const Vec v : f) if (v.z < 0.35f) half = std::max(half, std::fabs(v.x));
  const float length = std::max(high.y - low.y, 1e-4f);
  for (const auto& f : t.face) {
    float side = 0;
    for (int k = 0; k < 3; ++k) { const Vec e = f[size_t(k)] - f[size_t((k + 1) % 3)]; side = std::max(side, std::sqrt(e.x * e.x + e.y * e.y + e.z * e.z)); }
    const int n = std::clamp(int(std::ceil(side / 0.12f)), 2, 60);  // points inside each triangle, close enough to leave no gap
    for (int i = 0; i <= n; ++i) for (int j = 0; i + j <= n; ++j) {
      const float a = float(i) / float(n), b = float(j) / float(n);
      const Vec v = f[0] * (1 - a - b) + f[1] * a + f[2] * b;
      const float along = ((v.y - low.y) / length - 0.15f) / 0.6f;
      if (along < 0 || along >= 1) continue;
      auto& at = bottom[std::min(int(along * kSlices), kSlices - 1)][std::min(int(std::fabs(v.x) / half * kAcross), kAcross - 1)];
      at = std::min(at, v.z);
    }
  }
  int tunnels = 0;
  for (const auto& slice : bottom) {
    bool found = false;
    for (int i = 1; i < 12; ++i) { const float outer = *std::min_element(slice + i + 1, slice + 15); found |= outer < -0.05f && std::min(slice[i], slice[i - 1]) > outer + 0.2f; }  // two wide: one alone is a gap between the points
    tunnels += found;
  }
  if (tunnels >= 5) return "Catamaran";
  const auto across = [&](int i) { float d = 9; for (int k = 0; k < 7; ++k) d = std::min(d, bottom[k][i]); return d; };
  return low.z > -0.42f && across(9) - across(0) < 0.12f ? "Flatbottom" : "DeepV";
}

// The points of `points` furthest out in many directions, closed into one solid without hollows.
inline shape::Mesh Closed(const std::vector<Vec>& points, int directions) {
  std::vector<Vec> on;
  for (int i = 0; i < directions; ++i) {
    const float z = 1 - 2 * (i + 0.5f) / float(directions), r = std::sqrt(1 - z * z), a = float(i) * 2.399963f;
    for (const float side : {1.0f, -1.0f}) {
      const Vec way{std::fabs(std::cos(a) * r) * side, std::sin(a) * r * 0.6f, z};
      float most = -1e9f;
      Vec best;
      for (const Vec p : points) if (const float d = model::Dot(p, way); d > most) { most = d; best = p; }
      bool fresh = true;
      for (const Vec p : on) { const Vec d = p - best; fresh &= model::Dot(d, d) > 0.0064f; }
      if (fresh) on.push_back(best);
    }
  }
  shape::Mesh m;
  if (on.size() < 4) return m;
  // One point at a time: the faces that see it go, their border closes on it.
  std::array<size_t, 4> first{0, 0, 0, 0};
  const auto farthest = [&](auto distance) { size_t best = 0; float most = -1; for (size_t i = 0; i < on.size(); ++i) if (const float d = distance(on[i]); d > most) { most = d; best = i; } return best; };
  first[1] = farthest([&](Vec p) { const Vec d = p - on[0]; return model::Dot(d, d); });
  const Vec e = model::Unit(on[first[1]] - on[0]);
  first[2] = farthest([&](Vec p) { const Vec c = model::Cross(p - on[0], e); return model::Dot(c, c); });
  const Vec n = model::Unit(model::Cross(on[first[1]] - on[0], on[first[2]] - on[0]));
  first[3] = farthest([&](Vec p) { return std::fabs(model::Dot(p - on[0], n)); });
  if (std::fabs(model::Dot(on[first[3]] - on[0], n)) < 0.02f) return m;
  if (model::Dot(on[first[3]] - on[0], n) > 0) std::swap(first[1], first[2]);
  using Face = std::array<uint32_t, 3>;
  const uint32_t a = uint32_t(first[0]), b = uint32_t(first[1]), c = uint32_t(first[2]), d = uint32_t(first[3]);
  std::vector<Face> faces{{a, b, c}, {a, d, b}, {b, d, c}, {c, d, a}};
  for (uint32_t i = 0; i < on.size(); ++i) {
    if (i == a || i == b || i == c || i == d) continue;
    std::vector<Face> keep;
    std::set<std::pair<uint32_t, uint32_t>> edge;
    for (const auto& f : faces) {
      const Vec w = model::Unit(model::Cross(on[f[1]] - on[f[0]], on[f[2]] - on[f[0]]));
      if (model::Dot(on[i] - on[f[0]], w) <= 1e-4f) { keep.push_back(f); continue; }
      for (int k = 0; k < 3; ++k) { const std::pair s{f[size_t(k)], f[size_t((k + 1) % 3)]}; if (!edge.erase({s.second, s.first})) edge.insert(s); }
    }
    if (edge.empty()) continue;
    for (const auto& [p, q] : edge) keep.push_back({p, q, i});
    faces = std::move(keep);
  }
  std::vector<int> to(on.size(), -1);
  for (auto f : faces) {
    for (auto& v : f) { if (to[v] < 0) { to[v] = int(m.points.size()); m.points.push_back(on[v]); } v = uint32_t(to[v]); }
    m.faces.push_back(f);
  }
  return m;
}

inline shape::Mesh Around(const std::vector<Vec>& points, int directions) {  // points on one plane can leave a gap: other directions, then
  for (int i = 0; i < 12; ++i) {
    auto m = Closed(points, directions + i);
    std::map<std::pair<uint32_t, uint32_t>, int> sides;
    for (const auto& f : m.faces) for (size_t k = 0; k < 3; ++k) ++sides[{f[k], f[(k + 1) % 3]}];
    if (!m.faces.empty() && std::all_of(sides.begin(), sides.end(), [&](auto& s) { return s.second == 1 && sides.count({s.first.second, s.first.first}); })) return m;
  }
  return {};
}

// The numbers a mould keeps apart from its parts: its box and how many corners and triangles it has.
inline std::vector<uint8_t> Refit(const model::Model& mould, const model::Model& now) {
  auto out = now.Write();
  const auto word = [&](size_t at) { return model::Get(out.data() + at); };
  const uint8_t* old = mould.file.data() + mould.part_at[0] + 16;
  const auto [low, high] = now.Box();
  const size_t start = out.size() - (mould.file.size() - mould.tail);
  const uint32_t vertices = uint32_t(mould.vertices.size()), triangles = uint32_t(mould.indices.size() / 3);
  for (size_t at = start + 8; at + 32 <= out.size(); ++at) {
    if (!std::memcmp(out.data() + at, old, 12)) { model::Put(&out[at], low.x); model::Put(&out[at + 4], low.y); model::Put(&out[at + 8], low.z); }
    if (!std::memcmp(out.data() + at, old + 16, 12)) { model::Put(&out[at], high.x); model::Put(&out[at + 4], high.y); model::Put(&out[at + 8], high.z); }
    if (word(at) == vertices && word(at + 4) == triangles) { model::Put(&out[at], uint32_t(now.vertices.size())); model::Put(&out[at + 4], uint32_t(now.indices.size() / 3)); }
  }
  const size_t after = start + (mould.part_at[0] - mould.tail) + 48;
  if (word(after) == vertices) model::Put(&out[after], uint32_t(now.vertices.size()));
  return out;
}
inline void Rename(std::vector<uint8_t>& file, const std::string& from, const std::string& to) {  // a path in a field of 64
  if (to.size() > 63) return;
  for (size_t at = 0; at + 64 <= file.size(); ++at)
    if (!std::memcmp(file.data() + at, from.data(), from.size()) && !file[at + from.size()] && (at == 0 || !file[at - 1])) { std::memset(file.data() + at, 0, 64); std::memcpy(file.data() + at, to.data(), to.size()); at += 63; }
}
inline model::Model Fill(const model::Model& mould, const mesh::Mesh& m) {
  model::Model out = mould;
  out.vertices.clear();
  out.indices.clear();
  for (const auto& c : m.corners) {
    model::Vertex v;
    v.at = c.at; v.normal = c.normal; v.u = c.u; v.v = c.v;
    const Vec side = std::fabs(c.normal.y) < 0.9f ? Vec{0, 1, 0} : Vec{1, 0, 0};
    v.tangent = model::Unit(side - c.normal * model::Dot(side, c.normal));
    v.bone = {uint8_t(c.bone), 0, 0, 0};
    out.vertices.push_back(v);
  }
  for (const uint32_t i : m.indices) out.indices.push_back(uint16_t(i));
  out.parts.resize(1);
  out.part_at.resize(1);
  out.parts[0] = {out.parts[0].name, 0, uint32_t(out.vertices.size() - 1), 0, uint32_t(out.indices.size() / 3)};
  return out;
}
inline akjb::Value Vector(Vec v) { auto m = akjb::Value::Map(); m.Set("X", akjb::Value::Float(v.x)); m.Set("Y", akjb::Value::Float(v.y)); m.Set("Z", akjb::Value::Float(v.z)); return m; }
// The effects that start at the point they are put on. Most of the others were drawn for one boat and carry the place of its
// exhausts inside (Vector_engine, on a mod, burnt in the air two metres from it): a mod may use only these.
inline constexpr std::string_view kPlacedEffects[] = {
    "Generic/Boat/Boost/Razorback_Rocket_Fire", "Generic/Boat/Churn/SmallL", "Generic/Boat/Churn/SmallR", "Generic/Boat/Churn/BigCenter",
    "Generic/Boat/Thrust/Jet", "Generic/Boat/Speed/MissB_Wing", smoke::kName};
inline bool Placed(std::string_view effect) { return std::find(std::begin(kPlacedEffects), std::end(kPlacedEffects), effect) != std::end(kPlacedEffects); }
inline akjb::Value Effect(const std::string& what, const std::string& bone, Vec at, Vec turn = {}) {
  auto m = akjb::Value::Map();
  if (!bone.empty()) m.Set("Bone", akjb::Value::Text(bone));
  m.Set("Effect", akjb::Value::Text(what)); m.Set("PosOffset", Vector(at)); m.Set("RotOffset", Vector(turn));
  return m;
}

// Openings at the back, for a model that does not say where its jets are: what is deeper than all that surrounds it.
// `back`: how far each node goes astern when the turbo opens. `sure`: every one found is a part that moves or shines.
inline std::vector<Nozzle> Openings(const Triangles& t, const glb::Scene& s, Vec low, Vec high, const std::vector<float>& back, bool& sure) {
  constexpr float kCell = 0.025f;
  const int w = std::clamp(int((high.x - low.x) / kCell) + 1, 1, 400), h = std::clamp(int((high.z - low.z) / kCell) + 1, 1, 240);
  std::vector<float> depth(size_t(w) * h, 1e9f);
  std::vector<int> who(depth.size(), -1), made(depth.size(), -1);
  for (size_t i = 0; i < t.face.size(); ++i) {
    const auto& f = t.face[i];
    const float x[3] = {(f[0].x - low.x) / kCell, (f[1].x - low.x) / kCell, (f[2].x - low.x) / kCell}, z[3] = {(f[0].z - low.z) / kCell, (f[1].z - low.z) / kCell, (f[2].z - low.z) / kCell};
    const float area = (x[1] - x[0]) * (z[2] - z[0]) - (x[2] - x[0]) * (z[1] - z[0]);
    if (std::fabs(area) < 1e-6f) continue;
    for (int j = std::max(0, int(std::min({z[0], z[1], z[2]}))); j <= std::min(h - 1, int(std::max({z[0], z[1], z[2]}))); ++j)
      for (int k = std::max(0, int(std::min({x[0], x[1], x[2]}))); k <= std::min(w - 1, int(std::max({x[0], x[1], x[2]}))); ++k) {
        const float px = k + 0.5f, pz = j + 0.5f;
        const float a = ((x[1] - px) * (z[2] - pz) - (x[2] - px) * (z[1] - pz)) / area, b = ((x[2] - px) * (z[0] - pz) - (x[0] - px) * (z[2] - pz)) / area, c = 1 - a - b;
        if (a < 0 || b < 0 || c < 0) continue;
        const float y = a * f[0].y + b * f[1].y + c * f[2].y;
        if (auto& d = depth[size_t(j) * w + k]; y < d) { d = y; who[size_t(j) * w + k] = t.node[i]; made[size_t(j) * w + k] = t.material[i]; }
      }
  }
  // Around each cell, in 12 directions and up to 45 cm, the rim nearest to the stern.
  std::vector<uint8_t> deep(depth.size());
  for (int j = 2; j < h - 2; ++j) for (int k = 2; k < w - 2; ++k) {
    const float d = depth[size_t(j) * w + k];
    if (d > high.y || low.z + j * kCell < 0) continue;
    int walls = 0;
    for (int a = 0; a < 12; ++a) {
      const float cx = std::cos(a * 0.5235988f), cz = std::sin(a * 0.5235988f);
      for (int r = 2; r <= 18; ++r) {
        const int x = int(k + cx * r + 0.5f), z = int(j + cz * r + 0.5f);
        if (x < 0 || z < 0 || x >= w || z >= h) break;
        if (depth[size_t(z) * w + x] < d - 0.015f) { ++walls; break; }
      }
    }
    deep[size_t(j) * w + k] = walls >= 11;
  }
  std::vector<Nozzle> out;
  struct Candidate { float score; Nozzle nozzle; bool firm; };
  std::vector<Candidate> found;
  for (size_t seed = 0; seed < deep.size(); ++seed) {
    if (deep[seed] != 1) continue;
    std::vector<size_t> open{seed};
    deep[seed] = 2;
    double sx = 0, sz = 0;
    int x0 = w, x1 = 0, z0 = h, z1 = 0;
    std::map<int, int> nodes;
    size_t bright = 0;
    float bottom = -1e9f;
    for (size_t i = 0; i < open.size(); ++i) {
      const int x = int(open[i] % size_t(w)), z = int(open[i] / size_t(w));
      sx += x; sz += z;
      x0 = std::min(x0, x); x1 = std::max(x1, x); z0 = std::min(z0, z); z1 = std::max(z1, z);
      ++nodes[who[open[i]]];
      bottom = std::max(bottom, depth[open[i]]);
      if (const int g = made[open[i]]; g >= 0 && size_t(g) < s.materials.size()) bright += model::Dot(s.materials[size_t(g)].light, s.materials[size_t(g)].light) > 0.02f;
      for (const int o : {-1, 1, -w, w}) if (const size_t q = open[i] + size_t(ptrdiff_t(o)); q < deep.size() && deep[q] == 1) { deep[q] = 2; open.push_back(q); }
    }
    const float n = float(open.size()), bw = float(x1 - x0 + 1), bh = float(z1 - z0 + 1), radius = std::sqrt(n / 3.14159f) * kCell;
    if (radius < 0.07f || radius > 0.6f || std::max(bw, bh) > std::min(bw, bh) * 1.8f || n < bw * bh * 0.5f) continue;
    int node = -1, most = 0;
    for (const auto& [i, c] : nodes) if (c > most) { most = c; node = i; }
    float rim = 1e9f;
    for (int z = std::max(0, z0 - 3); z <= std::min(h - 1, z1 + 3); ++z) for (int x = std::max(0, x0 - 3); x <= std::min(w - 1, x1 + 3); ++x) rim = std::min(rim, depth[size_t(z) * w + x]);
    if (rim > low.y + (high.y - low.y) * 0.4f) continue;  // jets are at the stern
    float score = radius * (n / (bw * bh)) * std::min(bw, bh) / std::max(bw, bh);
    const bool moves = node >= 0 && back[size_t(node)] > 0.08f, shines = bright > open.size() / 4;
    score *= (moves ? 3.0f : 1.0f) * (shines ? 2.5f : 1.0f) * (bottom - rim > 0.1f ? 1.6f : 1.0f);
    for (int i = node; i >= 0; i = s.nodes[size_t(i)].parent) {
      std::string name = s.nodes[size_t(i)].name;
      for (auto& ch : name) ch = char(std::tolower(uint8_t(ch)));
      for (const char* good : {"boost", "jet", "nozzle", "turbo", "thrust", "rocket", "bocal"}) if (name.find(good) != name.npos) score *= 2;
      for (const char* bad : {"intake", "exhaust", "vent", "cockpit", "stack"}) if (name.find(bad) != name.npos) score *= 0.2f;
    }
    if (score < 0.05f) continue;
    found.push_back({score, {node >= 0 ? s.nodes[size_t(node)].name : "", {low.x + float(sx / n + 0.5) * kCell, rim, low.z + float(sz / n + 0.5) * kCell}, {0, -1, 0}, radius}, moves || shines});
  }
  std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.score > b.score; });
  sure = !found.empty();
  for (const auto& f : found) if (out.size() < 4 && f.score > found[0].score * 0.45f) { out.push_back(f.nozzle); sure &= f.firm; }
  return out;
}
}  // namespace detail

// `key`: the folder of its files, "Rw/B/<key>".
inline std::optional<Built> Build(const glb::Scene& s, const Plan& plan, pack::Game& game, const std::string& key, std::string& error) {
  using namespace detail;
  const auto fail = [&](const char* why) { error = why; return std::nullopt; };
  Built out;
  auto& r = out.report;
  const auto* on = s.ClipOf(plan.on);
  const auto* off = s.ClipOf(plan.off);
  const auto* loop = s.ClipOf(plan.loop);
  if (!on && !plan.sure) for (const auto& c : s.clips) {  // without a manifest: by the name
    std::string name = c.name;
    for (auto& ch : name) ch = char(std::tolower(uint8_t(ch)));
    const bool turbo = name.find("turbo") != name.npos || name.find("boost") != name.npos || name.find("nitro") != name.npos;
    if (turbo && name.find("loop") != name.npos) loop = &c; else if (turbo && (name.find("off") != name.npos || name.find("close") != name.npos)) off = &c; else if (turbo) on = &c;
  }
  if (!on && !loop) off = nullptr;
  if (loop && loop->length < 0.05f) loop = nullptr;
  float opening = on ? on->length : loop ? 0.3f : 0;  // only a loop: it comes in from the rest
  r.triangles = s.triangles;
  if (!s.trouble.empty()) r.notes.push_back(s.trouble);

  // What each skin plays and shows. Most boats have one set for all; skins with pieces or a turbo of their own get theirs.
  struct Set { const glb::Clip *on, *off, *loop; float opening; int group; bool hold; };  // hold: no loop in its own turbo, it stays open
  std::vector<Set> sets{{on, off, loop, opening, -1, false}};
  std::vector<int> group(s.nodes.size(), -1);  // which skin a node belongs to, by the node its pieces hang from
  if (!s.wears.empty()) {
    sets.clear();
    for (const auto& w : s.wears) {
      Set one{on, off, loop, opening, w.group, false};
      if (w.own) {
        one.on = s.ClipOf(w.on); one.off = s.ClipOf(w.off); one.loop = w.loop.empty() ? nullptr : s.ClipOf(w.loop);
        if (one.loop && one.loop->length < 0.05f) one.loop = nullptr;
        if (!one.on || !one.off) return fail("mod-skins");
        one.opening = one.on->length; one.hold = !one.loop;
      }
      size_t at = 0;
      while (at < sets.size() && (sets[at].on != one.on || sets[at].off != one.off || sets[at].loop != one.loop || sets[at].group != one.group)) ++at;
      if (at == sets.size()) sets.push_back(one);
      r.wears.push_back({w.tier, int(at), one.opening, one.off ? one.off->length : one.opening, one.loop ? one.loop->length : one.hold ? 1.0f : 0.0f});
    }
    for (size_t i = 0; i < group.size(); ++i) {
      group[i] = s.nodes[i].parent < 0 ? -1 : group[size_t(s.nodes[i].parent)];
      for (const auto& one : sets) if (one.group == int(i)) group[i] = int(i);
    }
    if (std::any_of(sets.begin(), sets.end(), [](const Set& one) { return one.opening > 0; }))  // the game asks for it in all of them or in none
      for (auto& one : sets) if (!one.opening) one.opening = 0.3f;
    for (auto& w : r.wears) w.open = sets[size_t(w.set)].opening;
    on = sets[0].on; off = sets[0].off; loop = sets[0].loop; opening = sets[0].opening;
  }
  const auto worn_in = [&](size_t node, const Set& one) { return group[node] < 0 || group[node] == one.group; };

  // Which way and how big.
  const auto rest = s.Pose(on, 0);
  Matrix to = Turned(0);
  const auto placed = [&](const std::vector<Matrix>& pose) { std::vector<Matrix> all; for (const auto& m : pose) all.push_back(to * m); return all; };
  r.turn = plan.turn >= 0 ? plan.turn & 3 : plan.sure ? 0 : [&] {
    const auto pose = placed(rest);
    const auto faces = Posed(s, pose, group);
    const int marked = BowOfMarks(s, plan, pose, faces);
    return marked >= 0 ? marked : Bow(faces);
  }();
  to = Turned(r.turn);
  auto [low, high] = BoxOf(Posed(s, placed(rest), group));
  const float length = high.y - low.y;
  if (!(length > 1e-4f)) return fail("mod-flat");
  r.scale = plan.scale > 0 ? plan.scale : plan.sure ? plan.unit : [&] {
    // Metres, or the unit it was drawn in: centimetres, millimetres, inches, feet. None gives a boat: a usual length.
    for (const float unit : {1.0f, 0.01f, 0.001f, 0.0254f, 0.3048f}) if (length * unit >= 4 && length * unit <= 14) return unit;
    return 7.5f / length;
  }();
  if (length * r.scale < 2.5f || length * r.scale > 20) return fail("mod-size");
  if (!plan.sure && plan.scale <= 0 && r.scale != 1) r.notes.push_back("size-guessed");
  Matrix grow;
  for (int i = 0; i < 3; ++i) grow.m[i][i] = r.scale;
  const bool centred = plan.sure;
  grow.m[0][3] = centred ? 0 : -(low.x + high.x) / 2 * r.scale;
  grow.m[1][3] = centred ? 0 : -(low.y + high.y) / 2 * r.scale + 0.3f;
  const float bottom = low.z * r.scale;
  grow.m[2][3] = plan.height + (plan.sure || (bottom > -1.2f && bottom < -0.15f) ? 0 : -0.5f - bottom);
  to = grow * to;
  auto still = placed(rest);
  const auto shape = Posed(s, still, group);
  std::tie(low, high) = BoxOf(shape);
  r.low = low; r.high = high;
  if (high.x - low.x > 10 || high.z - low.z > 8) return fail("mod-size");
  auto opened = placed(on ? s.Pose(on, on->length) : s.Pose(loop, 0));
  const auto wide_open = opening ? Posed(s, opened, group) : shape;
  for (const auto& one : sets) if (one.group >= 0 && &one != &sets[0] && one.on) {  // the pieces of a skin, as its own turbo has them
    const auto rests = placed(s.Pose(one.on, 0)), opens = placed(s.Pose(one.on, one.on->length));
    for (size_t i = 0; i < group.size(); ++i) if (group[i] == one.group) { still[i] = rests[i]; opened[i] = opens[i]; }
  }
  r.open = opening;
  r.close = off ? off->length : r.open;
  r.loop = loop ? loop->length : sets[0].hold ? 1.0f : 0;
  // What is closed to nothing at rest (a ball of energy) is kept as it is when it opens: the shape would be lost otherwise.
  auto bind = still;
  std::vector<uint8_t> hidden(bind.size());
  const auto keep = [&](size_t i, const Matrix& full) { bind[i] = still[i]; hidden[i] = 0; if (std::cbrt(std::fabs(still[i].Size())) < 0.05f * std::cbrt(std::fabs(full.Size()))) { bind[i] = full; hidden[i] = 1; } };
  for (size_t i = 0; i < bind.size(); ++i) keep(i, opened[i]);
  r.shape = !plan.shape.empty() ? plan.shape : ShapeOf(shape, low, high);

  // The bones: what moves, and one for each jet.
  std::vector<uint8_t> moves(s.nodes.size());
  for (const auto& one : sets) for (const auto* clip : {one.on, one.loop, one.loop || one.hold ? one.off : nullptr}) if (clip) for (const auto& t : clip->tracks) {
    float change = 0;
    for (const auto& v : t.value) for (size_t c = 0; c < 4; ++c) change = std::max(change, std::fabs(v[c] - t.value[0][c]));
    if (change > 1e-5f) moves[size_t(t.node)] = 1;
  }
  for (size_t i = 0; i < moves.size(); ++i) if (s.nodes[i].name.starts_with("Spin_")) moves[i] = 1;  // wheels: ht_spin.h
  for (const auto& one : sets) if (one.group >= 0) moves[size_t(one.group)] = 1;  // so a corner says by its bone which skin it is of
  if (!s.wears.empty()) {  // what a skin shows only in the middle of its loop: at the moment it is largest, the same for all that goes with it
    std::vector<std::vector<Matrix>> moments{opened};
    std::vector<size_t> best(bind.size(), 0);
    for (const auto& one : sets) for (const auto* clip : {one.on, one.loop}) for (int k = 0; clip && k <= 12; ++k) {
      moments.push_back(placed(s.Pose(clip, clip->length * float(k) / 12, one.on)));
      const auto& pose = moments.back();
      for (size_t i = 0; i < pose.size(); ++i) if (worn_in(i, one) && std::fabs(pose[i].Size()) > std::fabs(moments[best[i]][i].Size()) * 1.01f) best[i] = moments.size() - 1;
    }
    for (size_t i = 0; i < bind.size(); ++i) {
      if (!moves[i] && s.nodes[i].parent >= 0) best[i] = best[size_t(s.nodes[i].parent)];
      keep(i, moments[best[i]][i]);
      if (const int p = s.nodes[i].parent; !moves[i] && p >= 0 && hidden[size_t(p)] != hidden[i]) hidden[i] = hidden[size_t(p)], bind[i] = hidden[i] ? moments[best[i]][i] : still[i];
    }
  }
  model::Model rig;  // only its bones
  rig.bones.push_back({"Base", -1, {}});
  std::vector<int> bone(s.nodes.size(), 0);
  std::vector<int> node_of{-1};
  for (size_t i = 0; i < s.nodes.size(); ++i) {
    const int parent = s.nodes[i].parent < 0 ? 0 : bone[size_t(s.nodes[i].parent)];
    bone[i] = parent;
    if (!moves[i]) continue;
    if (rig.bones.size() >= 56) return fail("mod-bones");
    bone[i] = int(rig.bones.size());
    rig.bones.push_back({"M" + std::to_string(bone[i]) + "_" + s.nodes[i].name.substr(0, 24), parent, {}});
    node_of.push_back(int(i));
  }

  // The jets: what the player said, the marks of the package, or what the geometry shows.
  auto boost = plan.boost, wake = plan.wake;
  const bool no_boost = boost.empty(), no_wake = wake.empty();
  if (!plan.sure) for (const auto& n : s.nodes) if (n.mesh < 0) {  // without a manifest: marks with a name that says it
    std::string name = n.name;
    for (auto& ch : name) ch = char(std::tolower(uint8_t(ch)));
    if (!name.starts_with("fx")) continue;
    if (no_boost && boost.size() < 8 && (name.find("boost") != name.npos || name.find("turbo") != name.npos || name.find("jet") != name.npos)) boost.push_back(n.name);
    if (no_wake && wake.size() < 4 && name.find("wake") != name.npos) wake.push_back(n.name);
  }
  const auto Seen = [&] {
    std::vector<float> back(s.nodes.size(), 0);
    for (size_t i = 0; i < back.size(); ++i) back[i] = still[i].Point({}).y - opened[i].Point({}).y;
    std::pair<std::vector<Nozzle>, bool> out;
    out.first = Openings(wide_open, s, low, high, back, out.second);
    for (auto& n : out.first) {  // from the open place back to rest
      const int k = s.Find(n.node);
      if (k >= 0) { const Matrix back = bind[size_t(k)] * glb::Inverse(opened[size_t(k)]); n.at = back.Point(n.at); n.way = model::Unit(back.Direction(n.way)); }
    }
    return out;
  };
  if (plan.own_jets) {
    for (const auto& n : plan.jets) if (n.node.empty() || s.Find(n.node) >= 0) r.jets.push_back(n); else r.notes.push_back("jets-missing:" + n.node);
  }
  else if (!boost.empty()) {
    const size_t doubts = r.notes.size();
    for (const auto& name : boost) {
      const int k = s.Find(name);
      if (std::find(wake.begin(), wake.end(), name) != wake.end()) { r.notes.push_back("jets-wake:" + name); continue; }  // where the water parts
      if (k < 0) { r.notes.push_back("jets-missing:" + name); continue; }
      Nozzle n{name, opened[size_t(k)].Point({}), model::Unit(opened[size_t(k)].Direction(plan.jet)), 0.2f};
      // Open: it looks astern, nothing is in its way and it is by some metal.
      std::vector<float> ring;
      const Vec side = model::Unit(model::Cross(n.way, std::fabs(n.way.z) < 0.9f ? Vec{0, 0, 1} : Vec{1, 0, 0})), up = model::Cross(side, n.way);
      for (int a = 0; a < 16; ++a) {
        const Vec way = side * std::cos(a * 0.3926991f) + up * std::sin(a * 0.3926991f);
        ring.push_back(std::min({Hit(wide_open, n.at - n.way * 0.02f, way, 0.7f), Hit(wide_open, n.at - n.way * 0.1f, way, 0.7f), Hit(wide_open, n.at - n.way * 0.2f, way, 0.7f)}));
      }
      std::sort(ring.begin(), ring.end());
      const float middle = ring[8];
      n.size = std::clamp(middle < 0.69f ? middle : 0.2f, 0.06f, 0.6f);
      int clear = 0;
      for (int a = 0; a < 8; ++a) clear += Hit(wide_open, n.at + n.way * 0.03f + (side * std::cos(a * 0.785f) + up * std::sin(a * 0.785f)) * (n.size * 0.5f), n.way, 1.2f) >= 1.2f;
      if (Hit(wide_open, n.at + n.way * 0.02f, n.way, 1.2f) < 1.2f || clear < 6) { r.notes.push_back("jets-blocked:" + name); continue; }
      if (n.way.y > -0.3f || n.at.y > low.y + (high.y - low.y) * 0.45f) { r.notes.push_back("jets-direction:" + name); continue; }
      if (middle >= 0.69f) { r.notes.push_back("jets-loose:" + name); continue; }  // no metal around it: not a nozzle
      // Kept as it is at rest: the bone takes it along.
      n.at = bind[size_t(k)].Point({}); n.way = model::Unit(bind[size_t(k)].Direction(plan.jet));
      const auto twice = [&](const Nozzle& o) { const Vec d = o.at - n.at; return model::Dot(d, d) < 0.36f * n.size * n.size; };
      if (std::none_of(r.jets.begin(), r.jets.end(), twice)) r.jets.push_back(n);
    }
    // A mark that does not hold: when the shape alone leaves no doubt, it is the shape that says where the fire comes out.
    if (r.notes.size() > doubts) if (auto found = Seen(); found.second && found.first.size() >= r.jets.size()) {
      r.notes.resize(doubts);
      r.notes.push_back("fixed-jets");
      r.jets = std::move(found.first);
    }
  } else {
    auto found = Seen();
    r.jets = std::move(found.first);
    if (r.jets.empty() || !found.second) r.notes.push_back(r.jets.empty() ? "jets-none" : "jets-guessed");
  }
  if (r.jets.size() > 8) r.jets.resize(8);
  std::vector<std::string> jet_bones;
  for (size_t i = 0; i < r.jets.size(); ++i) {
    const auto& n = r.jets[i];
    const int k = s.Find(n.node);
    // y of the bone is against the jet, z as near to up as it can be.
    const Vec y = n.way * -1, x = model::Unit(model::Cross(y, std::fabs(y.z) < 0.95f ? Vec{0, 0, 1} : Vec{0, 1, 0})), z = model::Cross(x, y);
    Matrix m{{{x.x, y.x, z.x, n.at.x}, {x.y, y.y, z.y, n.at.y}, {x.z, y.z, z.z, n.at.z}}};
    jet_bones.push_back("Jet" + std::to_string(i + 1));
    rig.bones.push_back({jet_bones.back(), k < 0 ? 0 : bone[size_t(k)], glb::ToPose(m)});
    node_of.push_back(-1);
  }
  std::vector<std::pair<std::string, Vec>> smokes;  // the bone of each exhaust, or only its place when there is no room for more
  for (const auto& e : s.exhausts) {
    const size_t k = size_t(e.node);
    if (group[k] >= 0) continue;  // of one skin only
    const Vec at = bind[k].Point({}), y = model::Unit(bind[k].Direction(e.way)) * -1;
    if (rig.bones.size() >= 64) { smokes.push_back({"", at}); continue; }
    const Vec x = model::Unit(model::Cross(y, std::fabs(y.z) < 0.95f ? Vec{0, 0, 1} : Vec{0, 1, 0})), z = model::Cross(x, y);
    smokes.push_back({"Smoke" + std::to_string(smokes.size() + 1), {}});
    rig.bones.push_back({smokes.back().first, bone[k], glb::ToPose(Matrix{{{x.x, y.x, z.x, at.x}, {x.y, y.y, z.y, at.y}, {x.z, y.z, z.z, at.z}}})});
    node_of.push_back(-1);
  }
  r.smokes = int(smokes.size());
  for (const auto& name : wake) if (const int k = s.Find(name); k >= 0) r.wakes.push_back({name, still[size_t(k)].Point({}), {0, -1, 0}, 0.3f});
  if (r.wakes.empty()) for (const float x : {-1.0f, 1.0f}) r.wakes.push_back({"", {x * (high.x - low.x) * 0.22f, low.y + 0.25f, 0}, {0, -1, 0}, 0.3f});
  for (size_t b = 1; b < rig.bones.size(); ++b) if (node_of[b] >= 0) rig.bones[b].pose = glb::ToPose(bind[size_t(node_of[b])]);
  r.bones = int(rig.bones.size());
  for (const int n : node_of) out.carriers.push_back(n < 0 ? std::string() : s.nodes[size_t(n)].name);

  // ---- the surface, with every material apart
  const int count = std::max(1, int(s.materials.size()));
  mesh::Mesh all;
  const bool pictures = std::any_of(s.materials.begin(), s.materials.end(), [](auto& m) { return m.image >= 0; });
  std::vector<std::array<float, 2>> own;  // the places of the file's own pictures
  for (size_t n = 0; n < s.nodes.size(); ++n) {
    if (s.nodes[n].mesh < 0) continue;
    const Matrix& m = bind[n];
    const Matrix inverse = glb::Inverse(m);
    const bool flip = m.Size() < 0;
    for (const auto& p : s.meshes[size_t(s.nodes[n].mesh)])
      for (size_t t = 0; t + 2 < p.indices.size(); t += 3) {
        uint32_t id[3] = {p.indices[t], p.indices[t + 1], p.indices[t + 2]};
        if (flip) std::swap(id[1], id[2]);
        const Vec at[3] = {m.Point(p.at[id[0]]), m.Point(p.at[id[1]]), m.Point(p.at[id[2]])};
        const Vec flat = model::Unit(model::Cross(at[1] - at[0], at[2] - at[0]));
        for (int k = 0; k < 3; ++k) {
          mesh::Corner c;
          c.at = at[k];
          c.normal = flat;
          if (!p.normal.empty()) {
            const Vec v = p.normal[id[k]];
            c.normal = model::Unit(Vec{model::Dot({inverse.m[0][0], inverse.m[1][0], inverse.m[2][0]}, v), model::Dot({inverse.m[0][1], inverse.m[1][1], inverse.m[2][1]}, v), model::Dot({inverse.m[0][2], inverse.m[1][2], inverse.m[2][2]}, v)});
            if (model::Dot(c.normal, flat) < -0.2f) c.normal = flat;
          }
          c.bone = bone[n];
          c.group = std::max(0, p.material);
          if (pictures && !p.uv.empty()) { c.u = p.uv[id[k]][0]; c.v = p.uv[id[k]][1]; }
          all.indices.push_back(uint32_t(all.corners.size()));
          all.corners.push_back(c);
        }
      }
  }
  all = mesh::Weld(all);
  std::vector<int> group_of(rig.bones.size(), -1);  // by bone
  for (size_t b = 0; b < group_of.size(); ++b) if (node_of[b] >= 0) group_of[b] = group[size_t(node_of[b])];
  const bool apart = std::any_of(sets.begin(), sets.end(), [](const Set& one) { return one.group >= 0; });
  // What is seen with one of the sets; -1: only what all of them have.
  const auto dressed = [&](const mesh::Mesh& m, int which) {
    if (!apart) return m;
    mesh::Mesh out;
    out.corners = m.corners;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3)
      if (const int g = group_of[size_t(m.corners[m.indices[t]].bone)]; g < 0 || (which >= 0 && g == sets[size_t(which)].group)) out.indices.insert(out.indices.end(), m.indices.begin() + ptrdiff_t(t), m.indices.begin() + ptrdiff_t(t + 3));
    return mesh::Compact(out);
  };
  const auto most_of = [&](const mesh::Mesh& m) {  // triangles, corners: of the set with more
    std::pair<size_t, size_t> most;
    for (size_t k = 0; k < sets.size(); ++k) { const auto one = dressed(m, int(k)); most = {std::max(most.first, one.Triangles()), std::max(most.second, one.corners.size())}; }
    return most;
  };
  // One draw of the game takes 65,535 indices: at most 21,000 triangles, twice those of an original boat.
  if (const size_t most = most_of(all).first; most > 21000) all = mesh::Simplifier(all).Down(all.Triangles() * 21000 / most);
  const auto material = [&](int group) -> glb::Material { return size_t(group) < s.materials.size() ? s.materials[size_t(group)] : glb::Material{}; };

  // Each skin of the file is the same sheet with other colours: `worn` is the material a piece has in the one being drawn.
  const size_t skins = std::max<size_t>(1, s.looks.size());
  size_t skin = 0;
  const auto worn = [&](int group) { return material(skin < s.looks.size() && size_t(group) < s.looks[skin].wears.size() ? s.looks[skin].wears[size_t(group)] : group); };
  const auto drawn = [&](int group) {
    bool any = material(group).image >= 0;
    for (const auto& look : s.looks) any |= size_t(group) < look.wears.size() && material(look.wears[size_t(group)]).image >= 0;
    return any;
  };

  // ---- the sheet: a square of plain colour for each material on top, the parts with a place of their own below
  constexpr int kSheet = 2048, kSquare = 32;
  const int top = (count + kSheet / kSquare - 1) / (kSheet / kSquare) * kSquare;
  std::array<int, 3> paint{-1, -1, -1};
  std::vector<float> area(size_t(count), 0);
  for (size_t t = 0; t < all.Triangles(); ++t) area[size_t(all.corners[all.indices[t * 3]].group)] += Area({all.corners[all.indices[t * 3]].at, all.corners[all.indices[t * 3 + 1]].at, all.corners[all.indices[t * 3 + 2]].at});
  for (int k = 0; k < 3; ++k) for (int i = 0; i < int(s.materials.size()); ++i) if (!plan.paint[size_t(k)].empty() && s.materials[size_t(i)].name == plan.paint[size_t(k)]) paint[size_t(k)] = i;
  if (paint[0] < 0) {  // the largest that look like paint
    std::vector<int> order;
    for (int i = 0; i < int(s.materials.size()); ++i) if (const auto& m = s.materials[size_t(i)]; !m.clear && m.metal < 0.75f && model::Dot(m.light, m.light) < 0.01f && area[size_t(i)] > 0.3f) order.push_back(i);
    const auto weight = [&](int i) { const auto& c = s.materials[size_t(i)].colour; return area[size_t(i)] * (std::max({c[0], c[1], c[2]}) < 0.04f ? 0.2f : 1.0f); };
    std::sort(order.begin(), order.end(), [&](int a, int b) { return weight(a) > weight(b); });
    for (int k = 0; k < 3 && k < int(order.size()); ++k) paint[size_t(k)] = order[size_t(k)];
    if (paint[0] < 0) paint[0] = int(std::max_element(area.begin(), area.end()) - area.begin());
    r.notes.push_back("paint-guessed");
  }
  auto charts = mesh::Charts(all, [&](int g) { return !material(g).clear; });
  std::erase_if(charts, [&](const mesh::Chart& c) {
    const bool painted = std::find(paint.begin(), paint.end(), all.corners[all.indices[c.faces[0] * 3]].group) != paint.end(), picture = drawn(all.corners[all.indices[c.faces[0] * 3]].group);
    return c.area < (picture ? 0.002f : painted ? 0.01f : 0.08f);
  });
  const float scale = mesh::Pack(charts, kSheet, top, 4, 260);
  if (scale <= 0) return fail("mod-sheet");
  const auto look = [&](int g) {  // colour and shine: the game has no metal of its own, the shine carries it
    const auto m = worn(g);
    float c[3];
    const float lamp = std::max({m.light.x, m.light.y, m.light.z});
    for (int k = 0; k < 3; ++k) c[k] = std::clamp(m.colour[size_t(k)] * (1 - 0.35f * m.metal) + (k == 0 ? m.light.x : k == 1 ? m.light.y : m.light.z) / std::max(1.0f, lamp), 0.0f, 1.0f);
    const auto byte = [](float v) { return uint8_t(std::lround(255 * (v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f))); };
    const uint8_t shine = uint8_t(std::clamp(20 + 95 * (1 - m.rough) + 85 * m.metal * (1 - 0.5f * m.rough), 0.0f, 210.0f));
    return std::pair{texture::Rgba{byte(c[0]), byte(c[1]), byte(c[2]), 255}, texture::Rgba{shine, shine, shine, 255}};
  };
  std::vector<std::pair<texture::Image, texture::Image>> sheets(skins);  // colour, shine
  for (auto& [colour, shine] : sheets) { colour = texture::Image(kSheet, kSheet, {128, 128, 128, 255}); shine = texture::Image(kSheet / 2, kSheet / 2, {40, 40, 40, 255}); }
  out.surface.assign(size_t(kSheet) * kSheet, 0);
  const auto fill = [&](int x0, int y0, int x1, int y1, int g) {
    const auto [colour, shine] = look(g);
    const uint8_t mark = std::find(paint.begin(), paint.end(), g) != paint.end() ? 255 : 0;
    for (int y = std::max(0, y0); y < std::min(kSheet, y1); ++y) for (int x = std::max(0, x0); x < std::min(kSheet, x1); ++x) {
      sheets[skin].first.At(x, y) = colour; out.surface[size_t(y) * kSheet + x] = mark; sheets[skin].second.At(x / 2, y / 2) = shine;
    }
  };
  std::vector<std::array<float, 2>> square;
  mesh::Mesh flat;
  std::vector<uint8_t> charted(all.Triangles());
  for (skin = 0; skin < skins; ++skin) {
  for (int g = 0; g < count; ++g) {
    const int x = g % (kSheet / kSquare) * kSquare, y = g / (kSheet / kSquare) * kSquare;
    fill(x, y, x + kSquare, y + kSquare, g);
    if (!skin) square.push_back({(x + kSquare * 0.5f) / kSheet, (y + kSquare * 0.5f) / kSheet});
  }
  for (size_t i = 0; i < charts.size(); ++i) {
    const auto& c = charts[i];
    const int g = all.corners[all.indices[c.faces[0] * 3]].group;
    fill(c.x - 4, c.y - 4, c.x + int(std::ceil(c.width * scale)) + 5, c.y + int(std::ceil(c.height * scale)) + 5, g);
    const auto m = worn(g);
    for (const uint32_t t : c.faces) {
      charted[t] = 1;
      float px[3], py[3];
      const mesh::Corner* v[3];
      for (size_t k = 0; k < 3; ++k) {
        v[k] = &all.corners[all.indices[t * 3 + k]];
        px[k] = c.x + 0.5f + (model::Dot(v[k]->at, c.right) - c.low_x) * scale;
        py[k] = c.y + 0.5f + (c.height - (model::Dot(v[k]->at, c.up) - c.low_y)) * scale;
        if (skin) continue;
        auto corner = *v[k];
        corner.u = px[k] / kSheet; corner.v = py[k] / kSheet; corner.group = g * 65536 + int(i) + 1;
        flat.indices.push_back(uint32_t(flat.corners.size()));
        flat.corners.push_back(corner);
      }
      if (m.image < 0 || !s.images[size_t(m.image)].width) continue;
      // Its picture, moved to its place.
      const float a2 = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
      if (std::fabs(a2) < 1e-6f) continue;
      const auto tint = look(g).first;
      for (int y = int(std::min({py[0], py[1], py[2]})) - 2; y <= int(std::max({py[0], py[1], py[2]})) + 2; ++y) for (int x = int(std::min({px[0], px[1], px[2]})) - 2; x <= int(std::max({px[0], px[1], px[2]})) + 2; ++x) {
        const float qx = x + 0.5f, qy = y + 0.5f;
        const float a = ((px[1] - qx) * (py[2] - qy) - (px[2] - qx) * (py[1] - qy)) / a2, b = ((px[2] - qx) * (py[0] - qy) - (px[0] - qx) * (py[2] - qy)) / a2, d = 1 - a - b;
        const float past = 2.0f / std::max(1.0f, std::sqrt(std::fabs(a2)));
        if (x < 0 || y < top || x >= kSheet || y >= kSheet || a < -past || b < -past || d < -past) continue;
        const auto k = render::Sample(s.images[size_t(m.image)], a * v[0]->u + b * v[1]->u + d * v[2]->u, a * v[0]->v + b * v[1]->v + d * v[2]->v);
        sheets[skin].first.At(x, y) = {uint8_t(k.r * tint.r / 255), uint8_t(k.g * tint.g / 255), uint8_t(k.b * tint.b / 255), 255};
      }
    }
  }
  }
  for (size_t t = 0; t < all.Triangles(); ++t) {
    if (charted[t]) continue;
    for (size_t k = 0; k < 3; ++k) {
      auto corner = all.corners[all.indices[t * 3 + k]];
      const int g = corner.group;
      corner.u = square[size_t(g)][0]; corner.v = square[size_t(g)][1]; corner.group = g * 65536;
      flat.indices.push_back(uint32_t(flat.corners.size()));
      flat.corners.push_back(corner);
    }
  }
  auto fine = mesh::Compact(mesh::Weld(flat));
  for (size_t most = fine.Triangles(); most_of(fine).second > 65000 && most > 4000; most = most * 85 / 100) fine = mesh::Simplifier(fine).Down(most * 85 / 100);
  if (const auto [triangles, corners] = most_of(fine); corners > 65000 || triangles > 21800 || dressed(fine, -1).Triangles() < 20) return fail("mod-vertices");
  // Far away the parts may join: no places on the sheet to keep, only the colour of each material.
  auto distant = all;
  for (auto& c : distant.corners) { c.u = square[size_t(c.group)][0]; c.v = square[size_t(c.group)][1]; }
  struct Levels { mesh::Mesh fine, second, third; };
  std::vector<Levels> seen_in(sets.size());
  for (size_t k = 0; k < sets.size(); ++k) {
    seen_in[k].fine = dressed(fine, int(k));
    seen_in[k].second = mesh::Simplifier(seen_in[k].fine).Down(7000);
    if (seen_in[k].second.Triangles() > 12000) seen_in[k].second = mesh::Simplifier(mesh::Weld(dressed(distant, int(k)))).Down(7000);
  }
  // What only shows with the turbo is not in what has no bones: the boat far away and its wreck.
  const auto shown = [&](mesh::Mesh m) {
    std::vector<uint32_t> kept;
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const int n = node_of[size_t(m.corners[m.indices[t]].bone)];
      if (n < 0 || !hidden[size_t(n)]) kept.insert(kept.end(), m.indices.begin() + ptrdiff_t(t), m.indices.begin() + ptrdiff_t(t + 3));
    }
    m.indices = std::move(kept);
    return mesh::Compact(m);
  };
  for (size_t k = 0; k < sets.size(); ++k) {
    auto far_away = shown(dressed(distant, int(k)));
    for (auto& c : far_away.corners) c.bone = 0;
    seen_in[k].third = mesh::Simplifier(mesh::Weld(far_away)).Down(1500);
    r.drawn = std::max(r.drawn, seen_in[k].fine.Triangles()); r.vertices = std::max(r.vertices, seen_in[k].fine.corners.size());
    r.second = std::max(r.second, seen_in[k].second.Triangles()); r.third = std::max(r.third, seen_in[k].third.Triangles());
  }

  // ---- the files
  const std::string folder = "Rw/B/" + key + "/";
  const auto mould = [&](const char* type, const char* name, bool animated) { return model::Model::Read(game.Read(type, name), animated); };
  const auto lod0 = mould("AkAnimatedModelAsset", "Boats/Banshee", true), lod1 = mould("AkAnimatedModelAsset", "Boats/Banshee_lod1", true);
  const auto lod2 = mould("AkStaticModelAsset", "Boats/Banshee_lod2", false), piece = mould("AkStaticModelAsset", "Boats/Banshee_dest00", false);
  if (!lod0 || !lod1 || !lod2 || !piece || lod0->parts.empty() || piece->parts.empty()) return fail("mod-game-files");
  const auto add = [&](const char* type, const std::string& name, std::vector<uint8_t> bytes) { out.files.push_back({type, folder + name, std::move(bytes)}); };
  // The game turns the other way: its quaternions are the inverse of those of a GLB.
  auto bones = rig.bones;
  for (auto& b : bones) b.pose.turn = {-b.pose.turn.x, -b.pose.turn.y, -b.pose.turn.z, b.pose.turn.w};
  for (size_t k = 0; k < sets.size(); ++k) {
    auto main = Fill(*lod0, seen_in[k].fine);
    main.bones = bones;
    (k ? out.shapes.emplace_back() : out.shape) = main;
    auto file = Refit(*lod0, main);
    Rename(file, "Boats/Banshee_n", folder + "n"); Rename(file, "Boats/Banshee_s", folder + "s");
    add("AkAnimatedModelAsset", SetOf(int(k)) + "0", std::move(file));
    auto simple = Fill(*lod1, seen_in[k].second);
    simple.bones = bones;
    add("AkAnimatedModelAsset", SetOf(int(k)) + "1", Refit(*lod1, simple));
    add("AkStaticModelAsset", SetOf(int(k)) + "2", Refit(*lod2, Fill(*lod2, seen_in[k].third)));
  }
  const auto sheet_of = [](size_t k) { return k ? std::to_string(k + 1) : std::string(); };  // d, s, d2, s2...
  for (size_t k = 0; k < skins; ++k) {
    add("AkTextureAsset", "d" + sheet_of(k), texture::Write(sheets[k].first));
    add("AkTextureAsset", "s" + sheet_of(k), texture::Write(sheets[k].second));
  }
  out.sheet = std::move(sheets[0].first);
  for (size_t k = 1; k < skins; ++k) out.sheets.push_back(std::move(sheets[k].first));
  add("AkTextureAsset", "n", texture::Write(texture::Image(64, 64, {128, 128, 255, 255})));

  // The turbo: opening ("x"), and when the file has them the loop ("l") and its own way of closing ("f"). ht_mod_turbo.h plays the last two.
  if (opening) {
    using Bones = std::vector<model::Pose>;
    const auto seen = [&](const std::vector<Matrix>& pose) {  // each bone as its parent sees it
      std::vector<Matrix> at(rig.bones.size());
      Bones out(at.size());
      for (size_t b = 1; b < at.size(); ++b) {
        const int parent = rig.bones[b].parent;
        if (node_of[b] >= 0) at[b] = pose[size_t(node_of[b])];
        else at[b] = at[size_t(parent)] * glb::Inverse(parent ? glb::ToMatrix(rig.bones[size_t(parent)].pose) : Matrix{}) * glb::ToMatrix(rig.bones[b].pose);
      }
      std::vector<glb::Joint> joint(at.size());
      for (size_t b = 0; b < at.size(); ++b) {
        const auto* parent = b ? &joint[size_t(rig.bones[b].parent)] : nullptr;
        out[b] = glb::Apart(parent, at[b]);
        joint[b] = glb::Joined(parent, out[b]);
      }
      return out;
    };
    // 60 times a second; `end`: where it has to arrive, in its last moments when it does not by itself. A loop has no last frame: it is the first.
    const auto write = [&](const std::string& name, float length, bool turns, const std::function<Bones(float)>& pose, const Bones* end) {
      const uint32_t frames = uint32_t(std::clamp(int(std::lround(length * 60)) + (turns ? 0 : 1), 2, 901));
      const float soft = std::min(0.2f, length * 0.4f);
      shape::Out o;
      o.Word(uint32_t(rig.bones.size())); o.Word(frames);
      Vec low{FLT_MAX, FLT_MAX, FLT_MAX}, high{-FLT_MAX, -FLT_MAX, -FLT_MAX};
      for (uint32_t f = 0; f < frames; ++f) {
        const float time = length * float(f) / float(turns ? frames : frames - 1);
        auto now = pose(time);
        float k = end ? std::clamp((time - (length - soft)) / soft, 0.0f, 1.0f) : 0;
        k = k * k * (3 - 2 * k);
        for (size_t b = 0; b < now.size(); ++b) {
          auto p = now[b];
          if (k > 0) p = glb::Mix(p, (*end)[b], k);
          low = {std::min(low.x, p.at.x), std::min(low.y, p.at.y), std::min(low.z, p.at.z)};
          high = {std::max(high.x, p.at.x), std::max(high.y, p.at.y), std::max(high.z, p.at.z)};
          o.Point(p.at, 0x3F800000); o.Float(-p.turn.x); o.Float(-p.turn.y); o.Float(-p.turn.z); o.Float(p.turn.w); o.Point(p.scale, 0);
        }
      }
      // The box of all the places, and whether the poses are added to the rest pose (never in a boat). Without the box the
      // game reads that flag from beyond the end and moves the pieces twice.
      o.Point(low, 0x3F800000); o.Point(high, 0x3F800000);
      o.bytes.push_back(0);
      add("AkAnimationAsset", name, std::move(o.bytes));
    };
    for (size_t which = 0; which < sets.size(); ++which) {
      const auto& one = sets[which];
      const auto *on = one.on, *off = one.off, *loop = one.loop;
      const float opening = one.opening;
      const std::string set = SetOf(int(which));
      const Bones closed = seen(which ? placed(s.Pose(on, 0)) : still), first = loop ? seen(placed(s.Pose(loop, 0, on))) : one.hold ? seen(placed(s.Pose(on, on->length))) : closed;
      write(set + "x", opening, false, [&](float t) { return on ? seen(placed(s.Pose(on, t))) : [&] { Bones b = closed; for (size_t i = 0; i < b.size(); ++i) b[i] = glb::Mix(b[i], first[i], t / opening); return b; }(); }, loop ? &first : nullptr);
      if (loop) {
        // One that does not end where it begins is brought there: it never jumps.
        const Bones last = seen(placed(s.Pose(loop, loop->length, on)));
        bool whole = true;
        for (size_t i = 0; i < last.size(); ++i) {
          const auto &a = last[i], &b = first[i];
          const Vec d = a.at - b.at, e = a.scale - b.scale;
          whole &= model::Dot(d, d) < 1e-4f && model::Dot(e, e) < 1e-4f && std::fabs(a.turn.x * b.turn.x + a.turn.y * b.turn.y + a.turn.z * b.turn.z + a.turn.w * b.turn.w) > 0.9998f;
        }
        write(set + "l", loop->length, true, [&](float t) { return seen(placed(s.Pose(loop, t, on))); }, whole ? nullptr : &first);
      } else if (one.hold) write(set + "l", 1, true, [&](float) { return first; }, nullptr);
      if (off && (loop || one.hold)) write(set + "f", off->length, false, [&](float t) { return seen(placed(s.Pose(off, t, on ? on : loop))); }, &closed);
    }
  }

  // What hits: the still parts without what sticks out thinly.
  std::vector<Vec> solid;
  {
    std::vector<std::pair<float, float>> across, up;  // place, area
    float total = 0;
    for (size_t i = 0; i < shape.face.size(); ++i) {
      if (bone[size_t(shape.node[i])]) continue;
      const auto& f = shape.face[i];
      const float a = Area(f);
      across.push_back({std::fabs(f[0].x + f[1].x + f[2].x) / 3, a}); up.push_back({(f[0].z + f[1].z + f[2].z) / 3, a});
      total += a;
    }
    const auto edge = [&](std::vector<std::pair<float, float>>& v, float share) { std::sort(v.begin(), v.end()); float sum = 0; for (const auto& [at, a] : v) if ((sum += a) >= total * share) return at; return v.empty() ? 1.0f : v.back().first; };
    const float wide = edge(across, 0.97f), tall = edge(up, 0.96f);
    for (size_t i = 0; i < shape.face.size(); ++i) if (!bone[size_t(shape.node[i])]) for (const Vec v : shape.face[i]) solid.push_back({std::clamp(v.x, -wide, wide), v.y, std::min(v.z, tall)});
  }
  const auto hull = Around(solid, 34);
  if (hull.faces.size() < 8) return fail("mod-hull");
  add("AkCollisionMeshAsset", "c", shape::WriteCollision(hull));

  // The wreck: the middle, the two sides at the back and the stern.
  // Triangles are cut where the boat breaks: taken whole, the long ones would stick out of the pieces like thorns.
  auto broken = shown(dressed(seen_in[0].second, -1));
  const auto cut = [&](float Vec::*axis, float where) {
    mesh::Mesh next;
    next.corners = broken.corners;
    for (size_t t = 0; t + 2 < broken.indices.size(); t += 3) {
      const uint32_t v[3] = {broken.indices[t], broken.indices[t + 1], broken.indices[t + 2]};
      float d[3];
      for (int k = 0; k < 3; ++k) d[k] = next.corners[v[k]].at.*axis - where;
      std::vector<uint32_t> part[2];
      for (int k = 0; k < 3; ++k) {
        const int n = (k + 1) % 3;
        if (d[k] <= 0) part[0].push_back(v[k]);
        if (d[k] >= 0 && (d[0] || d[1] || d[2])) part[1].push_back(v[k]);
        if (d[k] * d[n] >= 0) continue;
        const float f = d[k] / (d[k] - d[n]);
        auto c = next.corners[v[k]];
        const auto e = next.corners[v[n]];
        c.at = c.at + (e.at - c.at) * f; c.normal = model::Unit(c.normal + (e.normal - c.normal) * f);
        c.u += (e.u - c.u) * f; c.v += (e.v - c.v) * f;
        for (auto& to : part) to.push_back(uint32_t(next.corners.size()));
        next.corners.push_back(c);
      }
      for (const auto& of : part) for (size_t k = 2; k < of.size(); ++k) next.indices.insert(next.indices.end(), {of[0], of[k - 1], of[k]});
    }
    if (next.corners.size() * 2 < 65000) broken = std::move(next);
  };
  for (const float along : {0.5f, 0.22f}) cut(&Vec::y, low.y + (high.y - low.y) * along);
  for (const float side : {-0.42f, 0.42f}) cut(&Vec::x, side * (high.x - low.x) / 2);
  cut(&Vec::z, 0.1f);
  const auto wreck = [&](const mesh::Mesh& m, int which) {
    mesh::Mesh part;
    part.corners = m.corners;
    for (size_t t = 0; t < m.Triangles(); ++t) {
      const Vec c = (m.corners[m.indices[t * 3]].at + m.corners[m.indices[t * 3 + 1]].at + m.corners[m.indices[t * 3 + 2]].at) * (1 / 3.0f);
      const float along = (c.y - low.y) / (high.y - low.y), side = c.x / (high.x - low.x) * 2;
      const int in = along < 0.5f && side < -0.42f ? 1 : along < 0.5f && side > 0.42f ? 2 : along < 0.22f && c.z > 0.1f ? 3 : 0;
      if (in == which) for (size_t k = 0; k < 3; ++k) part.indices.push_back(m.indices[t * 3 + k]);
    }
    const size_t one = part.indices.size();  // open where it broke: seen from inside too
    const uint32_t behind = uint32_t(part.corners.size());
    for (size_t i = 0; i < behind; ++i) { auto c = part.corners[i]; c.normal = c.normal * -1; part.corners.push_back(c); }
    for (size_t i = 0; i < one; i += 3) for (const size_t k : {size_t(0), size_t(2), size_t(1)}) { const uint32_t v = part.indices[i + k] + behind; part.indices.push_back(v); }
    return mesh::Compact(part);
  };
  const std::string reference = r.shape == "Catamaran" ? "Thresher" : r.shape == "Flatbottom" ? "Banshee" : "TidalBlade";
  auto bodies = game.Database("BoatBodyDB");
  const auto* from = bodies.Find(reference);
  const auto* pieces = bodies.At({"Banshee", "Damage"});
  if (!from || !pieces) return fail("mod-game-files");
  auto body = *from;
  auto damage = *pieces;
  std::vector<akjb::Value> list;
  for (int k = 0; k < 4; ++k) {
    const auto part = wreck(broken, k);
    if (part.Triangles() < 40) continue;
    std::vector<Vec> points;
    for (const auto& c : part.corners) points.push_back(c.at);
    const auto solid_part = Around(points, 14);
    if (solid_part.faces.size() < 4) continue;
    const std::string name = "w" + std::to_string(k);
    auto f = Refit(*piece, Fill(*piece, part));
    Rename(f, "Boats/Banshee_dest_n", folder + "n"); Rename(f, "Boats/Banshee_dest_s", folder + "s");
    add("AkStaticModelAsset", name, std::move(f));
    add("AkCollisionMeshAsset", name, shape::WriteCollision(solid_part));
    add("AkFluidsMeshAsset", name, shape::WriteFluid(solid_part));
    auto entry = damage.Find("Pieces")->list[size_t(k)];
    entry.Set("Asset", akjb::Value::Text(folder + name));
    list.push_back(std::move(entry));
  }
  if (list.empty()) return fail("mod-hull");
  damage.Set("Pieces", akjb::Value::List(std::move(list)));

  // ---- its entry in the data of the game, on that of an original with the same kind of hull
  using akjb::Value;
  const std::string id = BoatId(plan.id);
  const auto water = shape::ReadFluid(game.Read("AkFluidsMeshAsset", "Boats/" + r.shape));
  if (!water) return fail("mod-game-files");
  {  // the water sees the hull of the reference; only a boat of another size gets it larger or smaller, with the weight and the engine to match
    const auto [wl, wh] = water->Box();
    const float k = (high.y - low.y) / (r.shape == "Catamaran" ? 10.8f : r.shape == "Flatbottom" ? 8.9f : 10.6f), size = k > 0.68f && k < 1.25f ? 1.0f : std::clamp(k, 0.5f, 1.6f);
    (void)wl; (void)wh;
    std::string floats = "Boats/" + r.shape;
    if (size != 1) {
      auto scaled = *water;
      for (auto& p : scaled.points) p = p * size;
      add("AkFluidsMeshAsset", "f", shape::WriteFluid(scaled));
      floats = folder + "f";
      const float heavy = size * size * size;
      const auto times = [&](Value* v) { if (!v) return; if (v->kind == Value::kFloat) { const float f = std::bit_cast<float>(uint32_t(v->bits)); *v = Value::Float(f * heavy); } else if (v->kind == Value::kInt) *v = Value::Int(int32_t(std::lround(float(int32_t(v->bits)) * heavy))); };
      times(body.Find("Mass")); times(body.At({"Engine", "Max Thrust"})); times(body.At({"Engine", "Air Boost Lat Thrust"})); times(body.At({"Engine", "Air Boost Long Thrust"}));
    }
    if (auto* h = body.Find("Hull")) h->Set("Fluids Mesh Asset", Value::Text(floats));
    if (auto* e = body.At({"Pfx", "HullEffect"})) e->Set("Fluids Mesh Asset", Value::Text(floats));
  }
  body.Set("Model Asset", Value::Text(folder + "0")); body.Set("LOD 1 Model Asset", Value::Text(folder + "1")); body.Set("LOD 2 Model Asset", Value::Text(folder + "2"));
  body.Set("Collision Mesh Asset", Value::Text(folder + "c"));
  body.Set("Damage", std::move(damage));
  body.Set("StringID", Value::Text("BoatBody_" + id));
  std::vector<Value> rivals;  // each rival takes one of its skins
  for (size_t k = 0; k < skins; ++k) rivals.push_back(Value::Text(id + "Skin0" + std::to_string(k + 1)));
  body.Set("AISkins", Value::List(std::move(rivals)));
  if (const auto specs = Fair(plan.specs); specs[0]) {  // speed and thrust as in the originals with those bars; the rest from the original it is made on
    const auto number = [](const Value* v) { return !v ? 0.0f : v->kind == Value::kFloat ? std::bit_cast<float>(uint32_t(v->bits)) : float(int32_t(v->bits)); };
    const auto set = [&](Value* v, float x) { if (v) *v = v->kind == Value::kInt ? Value::Int(int32_t(std::lround(x))) : Value::Float(x); };
    const auto times = [&](Value* v, float k) { set(v, number(v) * k); };
    auto* stats = body.Find("Stats");
    const auto was = [&](const char* name) { const auto* v = stats ? stats->Find(name) : nullptr; return v ? number(v) : 6.0f; };
    set(body.At({"Engine", "Max Forward Speed"}), balance::kMph[specs[0] - 1]);
    set(body.At({"Engine", "Max Thrust"}), balance::kPush[specs[1] - 1] * number(body.Find("Mass")));
    const float handling = 1 + 0.04f * (float(specs[2]) - was("Handling")), air = 1 + 0.08f * (float(specs[3]) - was("AirControl")), nitro = 1 + 0.08f * float(specs[4] - 5);
    for (const char* key : {"Slow Steering Speed", "Slow Steering Accel", "Fast Steering Speed", "Fast Steering Accel"}) times(body.At({"Hull", key}), handling);
    for (const char* key : {"Air Control Accel", "Air Control Speed"}) if (auto* v = body.At({"Hull", key}); v && v->kind == Value::kMap) for (auto& [axis, x] : v->map) times(&x, air);
    times(body.At({"Engine", "Air Boost Long Thrust"}), nitro);
    for (const char* key : {"Boost Speed Modifier", "Boost Thrust Modifier"}) if (auto* v = body.At({"Engine", key})) *v = Value::Float(1 + (number(v) - 1) * nitro);
    if (stats) { const char* names[] = {"TopSpeed", "Acceleration", "Handling", "AirControl"}; for (int k = 0; k < 4; ++k) stats->Set(names[k], Value::Int(specs[size_t(k)])); }
  }
  if (auto* a = body.Find("Animation")) {
    std::erase_if(a->map, [](const akjb::Entry& e) { return e.first != "Audio" && e.first != "TurnRate"; });
    if (opening) { a->Set("TransformAsset", Value::Text(folder + "x")); a->Set("TransformOpenTime", Value::Float(std::max(0.05f, r.open))); a->Set("TransformCloseTime", Value::Float(std::max(0.05f, r.close))); }
  }
  if (auto* c = body.Find("Camera")) {
    c->Set("Cockpit Cam Offset", Vector({0, low.y + (high.y - low.y) * 0.3f, high.z + 0.55f}));
    c->Set("Nose Cam Offset", Vector({0, high.y - 1.0f, std::max(0.7f, high.z * 0.55f)}));
    c->Set("Reverse Cam Offset", Vector({0, low.y + (high.y - low.y) * 0.75f, high.z + 0.45f}));
  }
  if (auto* p = body.Find("Pfx")) {
    std::vector<Value> boost, thrust, churn, speed;
    const bool guessed = std::find(r.notes.begin(), r.notes.end(), "jets-guessed") != r.notes.end();  // no fire until somebody looks at them
    if (guessed) jet_bones.clear();
    for (const auto& name : jet_bones) boost.push_back(Effect("Generic/Boat/Boost/Razorback_Rocket_Fire", name, {}));
    for (const auto& [name, at] : smokes) boost.push_back(Effect(smoke::kName, name, at));
    Vec stern{0, low.y + 0.1f, 0};
    for (const auto& w : r.wakes) stern.y = std::min(stern.y, w.at.y);
    if (r.wakes.size() == 2 && std::fabs(r.wakes[0].at.x - r.wakes[1].at.x) > 1.6f) {
      for (const auto& w : r.wakes) churn.push_back(Effect(w.at.x > 0 ? "Generic/Boat/Churn/SmallL" : "Generic/Boat/Churn/SmallR", "", {w.at.x, w.at.y, 0.3f}));
    } else churn.push_back(Effect("Generic/Boat/Churn/BigCenter", "", {0, stern.y, 0.1f}));
    thrust.push_back(Effect("Generic/Boat/Thrust/Jet", "", {0, stern.y, -0.15f}));
    for (const float x : {-1.0f, 1.0f}) speed.push_back(Effect("Generic/Boat/Speed/MissB_Wing", "", {x * (high.x - low.x) * 0.45f, low.y + 1, high.z * 0.35f}, {0, 0, x * 14.79f}));
    p->Set("BoostEffects", Value::List(std::move(boost))); p->Set("ThrustEffects", Value::List(std::move(thrust))); p->Set("ChurnEffects", Value::List(std::move(churn)));
    p->Set("SpeedEffects", Value::List(std::move(speed))); p->Set("BackfireEffects", Value::List({}));
    for (auto& [key, list] : p->map)
      if (list.kind == Value::kList) std::erase_if(list.list, [](Value& e) { const auto* what = e.kind == Value::kMap ? e.Find("Effect") : nullptr; return what && !Placed(what->text); });
  }
  if (plan.tiers.size() == skins && skins > 1) {
    if (r.wears.empty()) r.wears.assign(skins, {"", 0, r.open, r.close, r.loop});
    for (size_t k = 0; k < skins; ++k) if (glb::Tier(plan.tiers[k])) r.wears[k].tier = plan.tiers[k];
  }
  out.body = std::move(body);
  out.skins = Value::Map();
  if (s.looks.size() > 1) for (const auto& look : s.looks) out.looks.push_back(look.name);
  const auto dress = [&](const std::string& name, const std::string& sheet, const char* team) {
    auto textures = Value::Map(), entry = Value::Map();
    textures.Set("DiffuseTexture", Value::Text(folder + "d" + sheet)); textures.Set("GlossTexture", Value::Text(folder + "s" + sheet)); textures.Set("NormalTexture", Value::Text(folder + "n"));
    entry.Set("Textures", std::move(textures));
    if (*team) entry.Set("Team", Value::Text(team));
    out.skins.Set(id + name, std::move(entry));
  };
  for (size_t k = 0; k < skins; ++k) dress("Skin0" + std::to_string(k + 1), sheet_of(k), "");
  dress("SkinBlueTeam", "", "Blue");
  dress("SkinRedTeam", "", "Red");
  return out;
}
}  // namespace ht::mods
