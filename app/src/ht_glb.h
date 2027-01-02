#pragma once
// Reads a GLB (glTF 2.0 in one file): the pieces, how they hang from each other, the materials and the animations. Nothing
// in it is ever run and nothing outside it is ever opened. What does not fit the limits is refused with a reason.
#include <functional>
#include <map>
#include <set>

#include "ht_json.h"
#include "ht_model.h"
#include "ht_texture.h"

namespace ht::glb {
using model::Quat;
using model::Vec;
struct Limit {
  static constexpr size_t kBytes = 128u << 20, kNodes = 4096, kTriangles = 600'000, kImages = 32, kMaterials = 256, kSamples = 20'000, kLooks = 8;
};
// 3 rows of 4: turn, size and place.
struct Matrix {
  float m[3][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};
  Vec Point(Vec v) const { return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z + m[0][3], m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z + m[1][3], m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z + m[2][3]}; }
  Vec Direction(Vec v) const { return Point(v) - Vec{m[0][3], m[1][3], m[2][3]}; }
  Vec Column(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
  float Size() const { return model::Dot(Column(0), model::Cross(Column(1), Column(2))); }
};
inline Matrix operator*(const Matrix& a, const Matrix& b) {
  Matrix r;
  for (int i = 0; i < 3; ++i)
    for (int k = 0; k < 4; ++k) r.m[i][k] = a.m[i][0] * b.m[0][k] + a.m[i][1] * b.m[1][k] + a.m[i][2] * b.m[2][k] + (k == 3 ? a.m[i][3] : 0);
  return r;
}
inline Matrix Inverse(const Matrix& a) {
  const Vec x = a.Column(0), y = a.Column(1), z = a.Column(2), t = a.Column(3);
  const float d = a.Size(), k = std::fabs(d) > 1e-20f ? 1 / d : 0;
  const Vec rx = model::Cross(y, z) * k, ry = model::Cross(z, x) * k, rz = model::Cross(x, y) * k;
  return {{{rx.x, rx.y, rx.z, -model::Dot(rx, t)}, {ry.x, ry.y, ry.z, -model::Dot(ry, t)}, {rz.x, rz.y, rz.z, -model::Dot(rz, t)}}};
}
inline Matrix ToMatrix(const model::Pose& p) {
  const Vec x = model::Turn(p.turn, {1, 0, 0}) * p.scale.x, y = model::Turn(p.turn, {0, 1, 0}) * p.scale.y, z = model::Turn(p.turn, {0, 0, 1}) * p.scale.z;
  return {{{x.x, y.x, z.x, p.at.x}, {x.y, y.y, z.y, p.at.y}, {x.z, y.z, z.z, p.at.z}}};
}
inline Quat Unit(Quat q) { const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return n > 1e-9f ? Quat{q.x / n, q.y / n, q.z / n, q.w / n} : Quat{}; }
inline model::Pose ToPose(const Matrix& a) {
  model::Pose p;
  Vec x = a.Column(0), y = a.Column(1), z = a.Column(2);
  const auto length = [](Vec v) { return std::sqrt(model::Dot(v, v)); };
  p.at = a.Column(3);
  p.scale = {length(x), length(y), length(z)};
  if (a.Size() < 0) p.scale.x = -p.scale.x;
  x = x * (std::fabs(p.scale.x) > 1e-9f ? 1 / p.scale.x : 0); y = y * (p.scale.y > 1e-9f ? 1 / p.scale.y : 0); z = z * (p.scale.z > 1e-9f ? 1 / p.scale.z : 0);
  const float trace = x.x + y.y + z.z;
  Quat q;
  if (trace > 0) { const float s = std::sqrt(trace + 1) * 2; q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4}; }
  else if (x.x > y.y && x.x > z.z) { const float s = std::sqrt(1 + x.x - y.y - z.z) * 2; q = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s}; }
  else if (y.y > z.z) { const float s = std::sqrt(1 + y.y - x.x - z.z) * 2; q = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s}; }
  else { const float s = std::sqrt(1 + z.z - x.x - y.y) * 2; q = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s}; }
  p.turn = Unit(q);
  return p;
}

inline model::Pose Mix(const model::Pose& a, const model::Pose& b, float k) {  // from one to the other, the short way round
  const float side = a.turn.x * b.turn.x + a.turn.y * b.turn.y + a.turn.z * b.turn.z + a.turn.w * b.turn.w < 0 ? -k : k, rest = 1 - k;
  return {a.at + (b.at - a.at) * k, Unit(Quat{a.turn.x * rest + b.turn.x * side, a.turn.y * rest + b.turn.y * side, a.turn.z * rest + b.turn.z * side, a.turn.w * rest + b.turn.w * side}), a.scale + (b.scale - a.scale) * k};
}

// Bones as the game puts them together: a child is moved and turned by its parent, but its size is its own, whatever the
// size of the parent. A GLB passes the size on, so each bone is given the one it ends with.
struct Joint { Matrix all, turn; };  // where it is; only how it is turned
inline Joint Joined(const Joint* parent, const model::Pose& own) {
  Joint j;
  j.turn = ToMatrix({{}, own.turn});
  if (parent) j.turn = parent->turn * j.turn;
  j.all = j.turn * ToMatrix({{}, {}, own.scale});
  const Vec at = parent ? parent->all.Point(own.at) : own.at;
  j.all.m[0][3] = at.x; j.all.m[1][3] = at.y; j.all.m[2][3] = at.z;
  return j;
}
inline model::Pose Apart(const Joint* parent, const Matrix& world) {  // the pose that ends there
  model::Pose p = ToPose(world);
  if (!parent) return p;
  p.at = Inverse(parent->all).Point(p.at);
  p.turn = ToPose(Inverse(parent->turn) * ToMatrix({{}, p.turn})).turn;
  return p;
}

struct Material {
  std::string name;
  std::array<float, 4> colour{1, 1, 1, 1};  // linear
  float metal = 1, rough = 1;
  Vec light;  // what it gives off
  int image = -1, set = 0;
  bool clear = false;  // glass
};
struct Piece { int material = -1; std::vector<Vec> at, normal; std::vector<std::array<float, 2>> uv; std::vector<uint32_t> indices; };
struct Node { std::string name; int parent = -1, mesh = -1; model::Pose pose; Matrix fixed; bool matrix = false; };
struct Track { int node = -1, what = 0; bool steps = false, cubic = false; std::vector<float> time; std::vector<std::array<float, 4>> value; };  // what: 0 place, 1 turn, 2 size
struct Look { std::string name; std::vector<int> wears; };  // KHR_materials_variants: for each material of the pieces, the one it becomes
// extras.htpSkins, one for each skin: its rarity, the node with the pieces only it has and the turbo of its own.
struct Wear { std::string key, tier; int group = -1; bool own = false; std::string on, off, loop; };
inline bool Tier(std::string_view t) { return t == "common" || t == "epic" || t == "legendary"; }
struct Exhaust { int node = -1; Vec way; };  // extras.htpExhaust: where the smoke of an engine comes out, and to where in that node
struct Clip { std::string name; float length = 0; std::vector<Track> tracks; };
struct Scene {
  std::vector<Node> nodes;  // a parent always comes before its children
  std::vector<std::vector<Piece>> meshes;
  std::vector<Material> materials;
  std::vector<texture::Image> images;
  std::vector<Clip> clips;
  std::vector<Look> looks;  // the skins of the file; none: only what the pieces have
  std::vector<Wear> wears;  // empty, or as many as the skins (one without skins)
  std::vector<Exhaust> exhausts;  // none: the boat has no smoke
  std::string trouble;      // why what the file says of its skins cannot be used: only the first is left
  size_t triangles = 0;
  int Find(std::string_view name) const { for (size_t i = 0; i < nodes.size(); ++i) if (nodes[i].name == name) return int(i); return -1; }
  const Clip* ClipOf(std::string_view name) const { for (const auto& c : clips) if (c.name == name) return &c; return nullptr; }
  // Where every node is, `clip` at `time`. What it says nothing of stays as `under` leaves it at its end.
  std::vector<Matrix> Pose(const Clip* clip = nullptr, float time = 0, const Clip* under = nullptr) const {
    std::vector<model::Pose> local(nodes.size());
    std::vector<bool> moved(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) local[i] = nodes[i].pose;
    const auto play = [&](const Clip& c, float time) {
      for (const auto& t : c.tracks) {
        size_t k = size_t(std::upper_bound(t.time.begin(), t.time.end(), time) - t.time.begin());
        const auto value = [&](size_t i) -> const std::array<float, 4>& { return t.value[t.cubic ? i * 3 + 1 : i]; };
        std::array<float, 4> v = value(k ? k - 1 : 0);
        if (k && k < t.time.size() && !t.steps) {
          const float span = t.time[k] - t.time[k - 1], f = span > 0 ? (time - t.time[k - 1]) / span : 0;
          auto b = value(k);
          if (t.cubic) {
            const float f2 = f * f, f3 = f2 * f;
            for (int c = 0; c < 4; ++c)
              v[c] = (2 * f3 - 3 * f2 + 1) * v[c] + span * (f3 - 2 * f2 + f) * t.value[(k - 1) * 3 + 2][c] + (3 * f2 - 2 * f3) * b[c] + span * (f3 - f2) * t.value[k * 3][c];
          } else if (t.what == 1) {
            float d = v[0] * b[0] + v[1] * b[1] + v[2] * b[2] + v[3] * b[3];
            if (d < 0) { d = -d; for (auto& x : b) x = -x; }
            float p = 1 - f, q = f;
            if (d < 0.9995f) { const float a = std::acos(d), s = std::sin(a); p = std::sin(p * a) / s; q = std::sin(q * a) / s; }
            for (int c = 0; c < 4; ++c) v[c] = v[c] * p + b[c] * q;
          } else for (int c = 0; c < 4; ++c) v[c] += (b[c] - v[c]) * f;
        }
        auto& p = local[size_t(t.node)];
        moved[size_t(t.node)] = true;
        if (t.what == 0) p.at = {v[0], v[1], v[2]};
        else if (t.what == 1) p.turn = Unit(Quat{v[0], v[1], v[2], v[3]});
        else for (int c = 0; c < 3; ++c) (c == 0 ? p.scale.x : c == 1 ? p.scale.y : p.scale.z) = std::fabs(v[size_t(c)]) < 1e-4f ? 1e-4f : v[size_t(c)];  // closed to nothing: still a place its children can be told from
      }
    };
    if (under) play(*under, under->length);
    if (clip) play(*clip, time);
    std::vector<Matrix> all(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
      const Matrix here = nodes[i].matrix && !moved[i] ? nodes[i].fixed : ToMatrix(local[i]);
      all[i] = nodes[i].parent < 0 ? here : all[size_t(nodes[i].parent)] * here;
    }
    return all;
  }
};

// Where the smoke of the exhausts comes out (extras.htpExhaust, version 1). The game blows it with particles of its own, so the cards
// of the animation that showed it in other programs (`animatedMeshPrefix`, of a see-through material) are left out: one smoke, not two.
// What cannot be used leaves the file as it is.
inline void Exhausts(const json::Value& table, Scene& s) {
  if (table["version"].Number(0) != 1 || table["style"].Text() != "diesel") return;
  const auto& to = table["localDirection"];
  Vec way{0, 0, -1};
  if (to.Size() == 3) way = {float(to[0].Number()), float(to[1].Number()), float(to[2].Number())};
  if (!(model::Dot(way, way) > 1e-6f)) return;
  for (const auto& name : table["markers"].list) {
    const int k = name.Text().empty() ? -1 : s.Find(name.Text());
    if (k >= 0 && s.exhausts.size() < 8 && std::none_of(s.exhausts.begin(), s.exhausts.end(), [&](const Exhaust& e) { return e.node == k; })) s.exhausts.push_back({k, model::Unit(way)});
  }
  const auto prefix = table["animatedMeshPrefix"].Text();
  if (s.exhausts.empty() || prefix.empty()) return;
  std::vector<uint8_t> card(s.nodes.size());
  for (size_t i = 0; i < s.nodes.size(); ++i) {
    auto& n = s.nodes[i];
    if (!n.name.starts_with(prefix) || n.mesh < 0) continue;
    const auto& pieces = s.meshes[size_t(n.mesh)];
    if (!std::all_of(pieces.begin(), pieces.end(), [&](const Piece& p) { return p.material >= 0 && s.materials[size_t(p.material)].clear; })) continue;
    for (const auto& p : pieces) s.triangles -= p.indices.size() / 3;
    n.mesh = -1;
    card[i] = 1;
  }
  for (size_t i = 0; i < s.nodes.size(); ++i) if (const int p = s.nodes[i].parent; p >= 0 && !card[i]) card[size_t(p)] = 0;  // it carries something else
  for (auto& c : s.clips) std::erase_if(c.tracks, [&](const Track& t) { return card[size_t(t.node)] != 0; });
}

// What the file says of each skin (extras.htpSkins, version 1). The pieces of a skin hang from one node. That node is full size
// here, whatever the file says: who draws the boat leaves out the pieces of the others. Returns false when not even
// the first skin can be told from the others.
inline bool Skins(const json::Value& table, Scene& s) {
  const auto& rows = table["profiles"].list;
  const auto named = [&](const std::string& name) { std::vector<int> at; for (size_t i = 0; i < s.nodes.size(); ++i) if (s.nodes[i].name == name) at.push_back(int(i)); return at; };
  const auto clips = [&](const std::string& name) { return std::count_if(s.clips.begin(), s.clips.end(), [&](const Clip& c) { return c.name == name; }); };
  const auto inside = [&](int node, int root) { for (; node >= 0; node = s.nodes[size_t(node)].parent) if (node == root) return true; return false; };
  const auto read = [&](const json::Value& row, std::string& why) {
    Wear w;
    w.key = row["key"].Text();
    w.tier = row["tier"].Text();
    if (w.key.empty() || w.key.size() > 64) why = "skins-key";
    if (!Tier(w.tier)) why = "skins-tier";
    if (const auto& group = row["group"]; group.kind == json::Value::kText) {
      const auto at = named(group.text);
      if (at.size() != 1 || s.nodes[size_t(at[0])].matrix) why = "group"; else w.group = at[0];
    } else if (group) why = "group";
    if (const auto& turbo = row["turbo"]; turbo.kind == json::Value::kMap) {
      w.own = true;
      w.on = turbo["on"].Text(); w.off = turbo["off"].Text(); w.loop = turbo["loop"].Text();
      if (clips(w.on) != 1 || clips(w.off) != 1 || (turbo["loop"] && clips(w.loop) != 1)) why = "skins-turbo";
    } else if (turbo) why = "skins-turbo";
    return w;
  };
  const size_t skins = std::max<size_t>(1, s.looks.size());
  std::string why = table["version"].Number(0) != 1 ? "skins-version" : table["defaultVariant"].Number(0) != 0 || rows.size() != skins ? "skins-count" : "";
  std::vector<Wear> wears(skins);
  std::set<std::string> keys;
  std::vector<uint8_t> given(skins);
  if (why.empty()) for (const auto& row : rows) {
    const int k = row["variant"].Index();
    if (k < 0 || size_t(k) >= skins || given[size_t(k)]) { why = "skins-count"; break; }
    given[size_t(k)] = 1;
    wears[size_t(k)] = read(row, why);
    if (!keys.insert(wears[size_t(k)].key).second) why = "skins-key";
  }
  for (size_t a = 0; a < skins; ++a) for (size_t b = 0; b < skins; ++b) if (a != b && wears[a].group >= 0 && inside(wears[a].group, wears[b].group)) why = "group";
  std::vector<uint8_t> gone(s.nodes.size());
  if (!why.empty()) {  // only the first, without the pieces of the others
    if (why == "group") return false;  // some piece would stay on the boat that is not of it
    s.trouble = why;
    std::string first_why;
    const json::Value* first = nullptr;
    for (const auto& row : rows) if (row["variant"].Index() == 0) { if (first) return false; first = &row; }
    if (!first) return false;
    wears = {read(*first, first_why)};
    if (first_why == "group" || first_why == "skins-turbo") return false;
    if (!Tier(wears[0].tier)) wears[0].tier.clear();
    for (const auto& row : rows) if (&row != first && row["group"].kind == json::Value::kText && named(row["group"].text).empty()) return false;  // its pieces cannot be told from the boat
    for (const auto& row : rows) if (&row != first) for (const int root : named(row["group"].Text())) {
      if (wears[0].group >= 0 && inside(wears[0].group, root)) return false;
      for (size_t i = 0; i < gone.size(); ++i) if (inside(int(i), root)) gone[i] = 1;
    }
    if (s.looks.size() > 1) s.looks.resize(1);
    for (size_t i = 0; i < gone.size(); ++i) if (gone[i]) s.nodes[i].mesh = -1;
  }
  s.triangles = 0;
  size_t most = 0;
  std::vector<size_t> of(wears.size(), 0);
  for (size_t i = 0; i < s.nodes.size(); ++i) if (s.nodes[i].mesh >= 0) {
    size_t n = 0;
    for (const auto& p : s.meshes[size_t(s.nodes[i].mesh)]) n += p.indices.size() / 3;
    bool mine = false;
    for (size_t k = 0; k < wears.size(); ++k) if (wears[k].group >= 0 && inside(int(i), wears[k].group)) of[k] += n, mine = true;
    if (!mine) s.triangles += n;
  }
  for (const size_t n : of) most = std::max(most, n);
  s.triangles += most;  // the most that is ever on the screen
  if (!s.triangles) return false;
  for (const auto& w : wears) if (w.group >= 0) {
    s.nodes[size_t(w.group)].pose.scale = {1, 1, 1};
    for (auto& c : s.clips) std::erase_if(c.tracks, [&](const Track& t) { return t.node == w.group && t.what == 2; });
  }
  for (auto& c : s.clips) std::erase_if(c.tracks, [&](const Track& t) { return gone[size_t(t.node)] != 0; });
  s.wears = std::move(wears);
  return true;
}

using Decode = std::function<std::optional<texture::Image>(std::span<const uint8_t>)>;  // a PNG or JPEG
// The reasons are codes: the launcher has the words (ht_mod_text.h).
using Near = std::function<std::optional<std::vector<uint8_t>>(const std::string&)>;  // a file that came in the same package, by its relative path
inline std::optional<Scene> Read(std::span<const uint8_t> file, const Decode& decode, std::string& error, const Near& near_file = {}) {
  const auto fail = [&](const char* why) { error = why; return std::nullopt; };
  const auto word = [&](size_t at) { return uint32_t(file[at]) | uint32_t(file[at + 1]) << 8 | uint32_t(file[at + 2]) << 16 | uint32_t(file[at + 3]) << 24; };
  if (file.size() < 20 || word(0) != 0x46546C67 || word(4) != 2 || word(8) > file.size()) return fail("glb-damaged");
  if (file.size() > Limit::kBytes) return fail("glb-too-big");
  const size_t text = word(12);
  if (word(16) != 0x4E4F534A || text > file.size() - 20) return fail("glb-damaged");
  const auto tree = json::Read({reinterpret_cast<const char*>(file.data() + 20), text});
  if (!tree || tree->kind != json::Value::kMap) return fail("glb-damaged");
  std::span<const uint8_t> data;
  if (const size_t at = 20 + ((text + 3) & ~size_t(3)); at + 8 <= file.size() && word(at + 4) == 0x004E4942 && word(at) <= file.size() - at - 8) data = file.subspan(at + 8, word(at));
  const auto& j = *tree;
  for (const auto& e : j["extensionsRequired"].list)
    if (e.text != "KHR_mesh_quantization" && e.text != "KHR_materials_emissive_strength" && e.text != "KHR_materials_unlit" && e.text != "KHR_materials_specular" && e.text != "KHR_materials_ior" && e.text != "KHR_materials_clearcoat" && e.text != "KHR_materials_transmission")
      return fail("glb-compressed");
  if (j["buffers"].Size() != 1) return fail("glb-outside");
  std::vector<uint8_t> apart;
  if (const auto& uri = j["buffers"][0]["uri"]) {
    auto got = near_file ? near_file(uri.Text()) : std::nullopt;
    if (!got) return fail("glb-outside");
    apart = std::move(*got);
    data = apart;
  }
  if (j["nodes"].Size() > Limit::kNodes || j["materials"].Size() > Limit::kMaterials || j["images"].Size() > Limit::kImages) return fail("glb-too-big");

  struct View { size_t at = 0, size = 0, stride = 0; };
  const auto view = [&](int i) -> std::optional<View> {
    const auto& v = j["bufferViews"][size_t(i)];
    if (i < 0 || !v || v["buffer"].Number(-1) != 0) return {};
    const double at = v["byteOffset"].Number(0), size = v["byteLength"].Number(-1), stride = v["byteStride"].Number(0);
    if (at < 0 || size < 0 || stride < 0 || stride > 252 || at + size > double(data.size())) return {};
    return View{size_t(at), size_t(size), size_t(stride)};
  };
  // Any accessor as floats, `n` of them for each element.
  const auto floats = [&](int index, int n, bool& ok) {
    std::vector<std::array<float, 4>> out;
    ok = false;
    const auto& a = j["accessors"][size_t(index)];
    if (index < 0 || !a || a["sparse"]) return out;
    static const std::pair<const char*, int> kTypes[] = {{"SCALAR", 1}, {"VEC2", 2}, {"VEC3", 3}, {"VEC4", 4}};
    int parts = 0;
    for (const auto& [name, k] : kTypes) if (a["type"].text == name) parts = k;
    const int kind = a["componentType"].Index();
    const size_t bytes = kind == 5120 || kind == 5121 ? 1 : kind == 5122 || kind == 5123 ? 2 : kind == 5125 || kind == 5126 ? 4 : 0;
    const auto v = view(a["bufferView"].Index());
    const double count = a["count"].Number(-1), offset = a["byteOffset"].Number(0);
    if (parts < n || !bytes || !v || count < 1 || count > 4e6 || offset < 0) return out;
    const size_t stride = v->stride ? v->stride : bytes * size_t(parts);
    if (stride < bytes * size_t(parts) || offset + double(stride) * (count - 1) + double(bytes) * parts > double(v->size)) return out;
    const bool whole = a["normalized"].Flag();
    out.resize(size_t(count));
    for (size_t i = 0; i < out.size(); ++i)
      for (int c = 0; c < n; ++c) {
        const uint8_t* p = data.data() + v->at + size_t(offset) + i * stride + size_t(c) * bytes;
        float f = 0;
        if (kind == 5126) { std::memcpy(&f, p, 4); if (!std::isfinite(f) || std::fabs(f) > 1e6f) return out; }
        else if (kind == 5125) { uint32_t u; std::memcpy(&u, p, 4); f = float(u); }
        else if (kind == 5123) f = float(p[0] | p[1] << 8) / (whole ? 65535.0f : 1);
        else if (kind == 5122) f = std::max(float(int16_t(p[0] | p[1] << 8)) / (whole ? 32767.0f : 1), whole ? -1.0f : -40000.0f);
        else if (kind == 5121) f = float(p[0]) / (whole ? 255.0f : 1);
        else f = std::max(float(int8_t(p[0])) / (whole ? 127.0f : 1), whole ? -1.0f : -200.0f);
        out[i][size_t(c)] = f;
      }
    ok = true;
    return out;
  };
  const auto indices = [&](int index, std::vector<uint32_t>& out) {
    const auto& a = j["accessors"][size_t(index)];
    const int kind = a["componentType"].Index();
    const size_t bytes = kind == 5121 ? 1 : kind == 5123 ? 2 : kind == 5125 ? 4 : 0;
    const auto v = view(a["bufferView"].Index());
    const double count = a["count"].Number(-1), offset = a["byteOffset"].Number(0);
    if (index < 0 || !bytes || !v || a["sparse"] || a["type"].text != "SCALAR" || count < 0 || count > double(Limit::kTriangles) * 3 || offset < 0 || offset + count * double(bytes) > double(v->size)) return false;
    out.resize(size_t(count));
    for (size_t i = 0; i < out.size(); ++i) {
      const uint8_t* p = data.data() + v->at + size_t(offset) + i * bytes;
      out[i] = bytes == 1 ? p[0] : bytes == 2 ? uint32_t(p[0] | p[1] << 8) : uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    }
    return true;
  };

  Scene s;
  for (size_t i = 0; i < j["images"].Size(); ++i) {
    const auto& image = j["images"][i];
    std::vector<uint8_t> beside;
    std::span<const uint8_t> bytes;
    if (image["uri"]) {
      auto got = near_file ? near_file(image["uri"].Text()) : std::nullopt;
      if (!got) return fail("glb-outside");
      beside = std::move(*got);
      bytes = beside;
    } else {
      const auto v = view(image["bufferView"].Index());
      if (!v) return fail("glb-damaged");
      bytes = data.subspan(v->at, v->size);
    }
    // Only the ones that colour something are opened.
    bool used = false;
    for (const auto& m : j["materials"].list)
      if (const int t = m["pbrMetallicRoughness"]["baseColorTexture"]["index"].Index(); t >= 0) used |= j["textures"][size_t(t)]["source"].Index() == int(i);
    auto picture = used ? decode(bytes) : std::optional(texture::Image());
    if (!picture) return fail("glb-picture");
    s.images.push_back(std::move(*picture));
  }
  for (const auto& m : j["materials"].list) {
    Material to;
    to.name = m["name"].Text();
    const auto& p = m["pbrMetallicRoughness"];
    for (size_t c = 0; c < 4; ++c) to.colour[c] = std::clamp(float(p["baseColorFactor"][c].Number(1)), 0.0f, 1.0f);
    to.metal = std::clamp(float(p["metallicFactor"].Number(1)), 0.0f, 1.0f);
    to.rough = std::clamp(float(p["roughnessFactor"].Number(1)), 0.0f, 1.0f);
    if (p["metallicRoughnessTexture"]) { to.metal *= 0.3f; to.rough *= 0.5f; }  // the picture is not read: a middle value
    const float power = std::clamp(float(m["extensions"]["KHR_materials_emissive_strength"]["emissiveStrength"].Number(1)), 0.0f, 8.0f);
    to.light = Vec{float(m["emissiveFactor"][0].Number()), float(m["emissiveFactor"][1].Number()), float(m["emissiveFactor"][2].Number())} * power;
    if (const auto& t = p["baseColorTexture"]; t) {
      to.image = j["textures"][size_t(std::max(0, t["index"].Index()))]["source"].Index();
      to.set = std::clamp(t["texCoord"].Index(), 0, 1);
      if (to.image >= int(s.images.size())) return fail("glb-damaged");
    }
    to.clear = m["alphaMode"].text == "BLEND" || m["extensions"]["KHR_materials_transmission"];
    s.materials.push_back(std::move(to));
  }
  // Pieces with the same material that part ways in some skin get a copy of it each: one material, one place on the sheet.
  for (const auto& v : j["extensions"]["KHR_materials_variants"]["variants"].list) if (s.looks.size() < Limit::kLooks) s.looks.push_back({v["name"].Text(), {}});
  const int made = int(s.materials.size());
  for (auto& look : s.looks) for (int i = 0; i < made; ++i) look.wears.push_back(i);
  std::map<std::vector<int>, int> outfits;  // the material and what it becomes in each skin
  std::vector<uint8_t> dressed(size_t(made), 0);
  const auto dress = [&](const json::Value& p, int material) {
    if (s.looks.empty() || material < 0) return material;
    std::vector<int> outfit(s.looks.size() + 1, material);
    for (const auto& m : p["extensions"]["KHR_materials_variants"]["mappings"].list) {
      const int to = m["material"].Index();
      if (to < 0 || to >= made) continue;
      for (const auto& v : m["variants"].list) if (const int k = v.Index(); k >= 0 && k < int(s.looks.size())) outfit[size_t(k) + 1] = to;
    }
    if (const auto it = outfits.find(outfit); it != outfits.end()) return it->second;
    int at = material;
    if (dressed[size_t(material)]) {
      if (s.materials.size() >= Limit::kMaterials) return material;
      at = int(s.materials.size());
      s.materials.push_back(Material(s.materials[size_t(material)]));
      for (auto& look : s.looks) look.wears.push_back(at);
    } else dressed[size_t(material)] = 1;
    for (size_t k = 0; k < s.looks.size(); ++k) s.looks[k].wears[size_t(at)] = outfit[k + 1];
    return outfits[outfit] = at;
  };
  for (const auto& m : j["meshes"].list) {
    std::vector<Piece> pieces;
    for (const auto& p : m["primitives"].list) {
      const int mode = p["mode"] ? p["mode"].Index() : 4;
      if (mode < 4) continue;  // points and lines
      if (mode != 4) return fail("glb-strips");
      Piece piece;
      bool ok;
      for (const auto& v : floats(p["attributes"]["POSITION"].Index(), 3, ok)) piece.at.push_back({v[0], v[1], v[2]});
      if (!ok) return fail("glb-damaged");
      if (p["attributes"]["NORMAL"]) { for (const auto& v : floats(p["attributes"]["NORMAL"].Index(), 3, ok)) piece.normal.push_back({v[0], v[1], v[2]}); if (!ok || piece.normal.size() != piece.at.size()) return fail("glb-damaged"); }
      piece.material = p["material"] ? p["material"].Index() : -1;
      if (piece.material >= made) return fail("glb-damaged");
      piece.material = dress(p, piece.material);
      const auto& uv = p["attributes"][piece.material >= 0 && s.materials[size_t(piece.material)].set ? "TEXCOORD_1" : "TEXCOORD_0"];
      if (uv) { for (const auto& v : floats(uv.Index(), 2, ok)) piece.uv.push_back({v[0], v[1]}); if (!ok || piece.uv.size() != piece.at.size()) return fail("glb-damaged"); }
      if (p["indices"]) { if (!indices(p["indices"].Index(), piece.indices)) return fail("glb-damaged"); }
      else for (uint32_t i = 0; i < piece.at.size(); ++i) piece.indices.push_back(i);
      piece.indices.resize(piece.indices.size() / 3 * 3);
      for (const uint32_t i : piece.indices) if (i >= piece.at.size()) return fail("glb-damaged");
      pieces.push_back(std::move(piece));
    }
    s.meshes.push_back(std::move(pieces));
  }
  // The nodes of the scene in use, parents first.
  std::vector<int> place(j["nodes"].Size(), -1);
  std::vector<std::pair<int, int>> open;
  const int scene = j["scene"] ? j["scene"].Index() : 0;
  for (const auto& n : j["scenes"][size_t(std::max(0, scene))]["nodes"].list) open.push_back({n.Index(), -1});
  std::reverse(open.begin(), open.end());
  while (!open.empty()) {
    const auto [i, parent] = open.back();
    open.pop_back();
    if (i < 0 || i >= int(place.size()) || place[size_t(i)] >= 0) return fail("glb-damaged");
    place[size_t(i)] = int(s.nodes.size());
    const auto& n = j["nodes"][size_t(i)];
    Node to;
    to.name = n["name"].Text("node" + std::to_string(i));
    to.parent = parent;
    to.mesh = n["mesh"] ? n["mesh"].Index() : -1;
    if (to.mesh >= int(s.meshes.size())) return fail("glb-damaged");
    if (n["skin"]) return fail("glb-skin");
    if (n["matrix"].Size() == 16) {
      to.matrix = true;
      for (size_t c = 0; c < 4; ++c) for (size_t r = 0; r < 3; ++r) to.fixed.m[r][c] = float(n["matrix"][c * 4 + r].Number());
      to.pose = ToPose(to.fixed);
    } else {
      const auto& t = n["translation"]; const auto& r = n["rotation"]; const auto& k = n["scale"];
      if (t.Size() == 3) to.pose.at = {float(t[0].Number()), float(t[1].Number()), float(t[2].Number())};
      if (r.Size() == 4) to.pose.turn = Unit(Quat{float(r[0].Number()), float(r[1].Number()), float(r[2].Number()), float(r[3].Number(1))});
      if (k.Size() == 3) to.pose.scale = {float(k[0].Number(1)), float(k[1].Number(1)), float(k[2].Number(1))};
    }
    if (to.mesh >= 0) for (const auto& p : s.meshes[size_t(to.mesh)]) s.triangles += p.indices.size() / 3;
    if (s.triangles > Limit::kTriangles) return fail("glb-too-big");
    const int here = int(s.nodes.size());
    s.nodes.push_back(std::move(to));
    for (size_t c = n["children"].Size(); c-- > 0;) open.push_back({n["children"][c].Index(), here});
  }
  if (!s.triangles) return fail("glb-empty");
  size_t samples = 0;
  for (const auto& a : j["animations"].list) {
    Clip clip;
    clip.name = a["name"].Text();
    for (const auto& c : a["channels"].list) {
      const int node = c["target"]["node"].Index();
      const auto& path = c["target"]["path"].text;
      const auto& from = a["samplers"][size_t(std::max(0, c["sampler"].Index()))];
      if (node < 0 || node >= int(place.size()) || place[size_t(node)] < 0 || !from) continue;
      Track t;
      t.node = place[size_t(node)];
      if (path == "translation") t.what = 0; else if (path == "rotation") t.what = 1; else if (path == "scale") t.what = 2; else continue;
      t.steps = from["interpolation"].text == "STEP";
      t.cubic = from["interpolation"].text == "CUBICSPLINE";
      bool ok, more;
      for (const auto& v : floats(from["input"].Index(), 1, ok)) t.time.push_back(v[0]);
      t.value = floats(from["output"].Index(), t.what == 1 ? 4 : 3, more);
      if (!ok || !more || t.value.size() != t.time.size() * (t.cubic ? 3 : 1) || !std::is_sorted(t.time.begin(), t.time.end()) || (samples += t.time.size()) > Limit::kSamples * 8) return fail("glb-animation");
      clip.length = std::max(clip.length, t.time.back());
      clip.tracks.push_back(std::move(t));
    }
    if (clip.length > 0 && clip.length <= 60) s.clips.push_back(std::move(clip));
  }
  if (const auto& table = j["extras"]["htpSkins"]; table && !Skins(table, s)) return fail("mod-skins");
  if (const auto& table = j["extras"]["htpExhaust"]) Exhausts(table, s);
  return s;
}
}  // namespace ht::glb
