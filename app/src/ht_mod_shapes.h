#pragma once
// The two hidden shapes of a boat, written the way the game keeps them: the one that hits things (AkCollisionMeshAsset, a
// mesh of the physics engine with its tree) and the one that floats (AkFluidsMeshAsset). No dependency on the game;
// tools/test/reworked/mod_test.cpp rebuilds the shapes of the original boats and compares them with the files.
#include <map>

#include "ht_model.h"

namespace ht::shape {
using model::Vec;
struct Mesh {
  std::vector<Vec> points;
  std::vector<std::array<uint32_t, 3>> faces;
  std::pair<Vec, Vec> Box() const {
    Vec low{FLT_MAX, FLT_MAX, FLT_MAX}, high{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (const Vec v : points) {
      low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
      high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
    }
    return {low, high};
  }
  float Volume() const {
    float v = 0;
    for (const auto& f : faces) v += model::Dot(points[f[0]], model::Cross(points[f[1]], points[f[2]])) / 6;
    return v;
  }
};
struct Out {
  std::vector<uint8_t> bytes;
  void Word(uint32_t v) { bytes.resize(bytes.size() + 4); model::Put(bytes.data() + bytes.size() - 4, v); }
  void Half(uint32_t v) { bytes.push_back(uint8_t(v >> 8)); bytes.push_back(uint8_t(v)); }
  void Float(float v) { Word(std::bit_cast<uint32_t>(v)); }
  void Point(Vec v, uint32_t w) { Float(v.x); Float(v.y); Float(v.z); Word(w); }
  void Zero(size_t n) { bytes.resize(bytes.size() + n); }
};
// The points and triangles at the start of a shape of the game, to copy the proportions of a known hull.
inline std::optional<Mesh> ReadCollision(std::span<const uint8_t> in) {
  if (in.size() < 8) return {};
  const uint32_t n = model::Get(in.data());
  if (n > 4096 || in.size() < 8 + size_t(n) * 16) return {};
  Mesh m;
  for (uint32_t i = 0; i < n; ++i) { const uint8_t* p = in.data() + 4 + i * 16; m.points.push_back({model::GetFloat(p), model::GetFloat(p + 4), model::GetFloat(p + 8)}); }
  const uint8_t* p = in.data() + 4 + n * 16;
  const uint32_t count = model::Get(p);
  if (count % 3 || count > 65535 || in.size() < 8 + size_t(n) * 16 + size_t(count) * 4) return {};
  for (uint32_t i = 0; i < count; i += 3) {
    m.faces.push_back({model::Get(p + 4 + i * 4), model::Get(p + 8 + i * 4), model::Get(p + 12 + i * 4)});
    for (const uint32_t v : m.faces.back()) if (v >= n) return {};
  }
  return m;
}
inline std::optional<Mesh> ReadFluid(std::span<const uint8_t> in) {
  if (in.size() < 8) return {};
  const uint32_t n = model::Get(in.data());
  if (n > 4096 || in.size() < 12 + size_t(n) * 16) return {};
  Mesh m;
  for (uint32_t i = 0; i < n; ++i) { const uint8_t* p = in.data() + 4 + i * 16; m.points.push_back({model::GetFloat(p), model::GetFloat(p + 4), model::GetFloat(p + 8)}); }
  size_t at = 4 + size_t(n) * 16;
  const uint32_t edges = model::Get(in.data() + at);
  at += 4 + size_t(edges) * 8;
  if (edges > 65535 || in.size() < at + 4) return {};
  const uint32_t faces = model::Get(in.data() + at);
  at += 4;
  if (in.size() < at + size_t(faces) * 64) return {};
  for (uint32_t i = 0; i < faces; ++i, at += 64) {
    m.faces.push_back({model::Get(in.data() + at), model::Get(in.data() + at + 4), model::Get(in.data() + at + 8)});
    for (const uint32_t v : m.faces.back()) if (v >= n) return {};
  }
  return m;
}

// ---- What hits: a quantized tree of boxes and the angles between the faces.
class Tree {
 public:
  struct Node { std::array<uint16_t, 3> low, high; int32_t next; };
  struct Branch { std::array<uint16_t, 3> low, high; uint32_t root, size; };
  std::vector<Node> nodes;
  std::vector<Branch> branches;
  Vec low, high, scale;

  explicit Tree(const Mesh& m) {
    const auto [a, b] = m.Box();
    low = a - Vec{1, 1, 1}; high = b + Vec{1, 1, 1};
    const Vec size = high - low;
    scale = {65533.0f / size.x, 65533.0f / size.y, 65533.0f / size.z};
    for (size_t i = 0; i < m.faces.size(); ++i) {
      float from[3], to[3];
      for (int k = 0; k < 3; ++k) {
        from[k] = std::min({At(m.points[m.faces[i][0]], k), At(m.points[m.faces[i][1]], k), At(m.points[m.faces[i][2]], k)});
        to[k] = std::max({At(m.points[m.faces[i][0]], k), At(m.points[m.faces[i][1]], k), At(m.points[m.faces[i][2]], k)});
        if (to[k] - from[k] < 0.002f) { to[k] += 0.001f; from[k] -= 0.001f; }
      }
      Node n{};
      for (int k = 0; k < 3; ++k) {
        n.low[k] = uint16_t(uint16_t((from[k] - At(low, k)) * At(scale, k)) & 0xFFFE);
        n.high[k] = uint16_t(uint16_t((to[k] - At(low, k)) * At(scale, k) + 1) | 1);
      }
      n.next = int32_t(i);
      leaves_.push_back(n);
    }
    if (!leaves_.empty()) Build(0, int(leaves_.size()));
    if (branches.empty() && !nodes.empty()) branches.push_back({nodes[0].low, nodes[0].high, 0, Size(0)});
  }

 private:
  static float At(Vec v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }
  float Real(uint16_t q, int k) const { return float(q) / At(scale, k) + At(low, k); }
  float Middle(const Node& n, int k) const { return 0.5f * (Real(n.high[k], k) + Real(n.low[k], k)); }
  uint32_t Size(int i) const { return nodes[i].next >= 0 ? 1 : uint32_t(-nodes[i].next); }
  void Build(int start, int end) {
    const int count = end - start, here = int(nodes.size());
    if (count == 1) { nodes.push_back(leaves_[start]); return; }
    float mean[3], spread[3];
    for (int k = 0; k < 3; ++k) {
      mean[k] = spread[k] = 0;
      for (int i = start; i < end; ++i) mean[k] += Middle(leaves_[i], k);
      mean[k] *= 1.0f / float(count);
      for (int i = start; i < end; ++i) { const float d = Middle(leaves_[i], k) - mean[k]; spread[k] += d * d; }
    }
    const int axis = spread[0] < spread[1] ? (spread[1] < spread[2] ? 2 : 1) : (spread[0] < spread[2] ? 2 : 0);
    int split = start;
    for (int i = start; i < end; ++i) if (Middle(leaves_[i], axis) > mean[axis]) std::swap(leaves_[i], leaves_[split++]);
    if (split <= start + count / 3 || split >= end - 1 - count / 3) split = start + (count >> 1);
    Node n = leaves_[start];
    for (int i = start; i < end; ++i)
      for (int k = 0; k < 3; ++k) { n.low[k] = std::min(n.low[k], leaves_[i].low[k]); n.high[k] = std::max(n.high[k], leaves_[i].high[k]); }
    nodes.push_back(n);
    const int left = int(nodes.size());
    Build(start, split);
    const int right = int(nodes.size());
    Build(split, end);
    const int all = int(nodes.size()) - here;
    nodes[here].next = -all;
    if (all * 16 > 2048)
      for (const int side : {left, right}) if (Size(side) * 16 <= 2048) branches.push_back({nodes[side].low, nodes[side].high, uint32_t(side), Size(side)});
  }
  std::vector<Node> leaves_;
};
inline Vec Spin(Vec v, Vec axis, float angle) {
  const float c = std::cos(angle), s = std::sin(angle);
  return v * c + model::Cross(axis, v) * s + axis * (model::Dot(axis, v) * (1 - c));
}
struct Corner { uint32_t flags = 0; std::array<float, 3> angle{6.283185307179586f, 6.283185307179586f, 6.283185307179586f}; bool known = false; };
// For each side of a face, the angle to the face across it: 01, 12, 20.
inline std::vector<Corner> Corners(const Mesh& m) {
  std::vector<Corner> all(m.faces.size());
  const auto normal = [&](const std::array<uint32_t, 3>& f) { return model::Unit(model::Cross(m.points[f[1]] - m.points[f[0]], m.points[f[2]] - m.points[f[0]])); };
  std::multimap<std::pair<uint32_t, uint32_t>, size_t> sides;
  for (size_t i = 0; i < m.faces.size(); ++i)
    for (int k = 0; k < 3; ++k) { const uint32_t a = m.faces[i][k], b = m.faces[i][(k + 1) % 3]; sides.insert({{std::min(a, b), std::max(a, b)}, i}); }
  for (size_t i = 0; i < m.faces.size(); ++i) {
    const auto& f = m.faces[i];
    const Vec na = normal(f);
    for (int k = 0; k < 3; ++k) {
      const uint32_t a = f[k], b = f[(k + 1) % 3], other = f[(k + 2) % 3];
      for (auto [it, end] = sides.equal_range({std::min(a, b), std::max(a, b)}); it != end; ++it) {
        if (it->second == i) continue;
        const auto& g = m.faces[it->second];
        uint32_t farthest = g[0];
        for (const uint32_t v : g) if (v != a && v != b) farthest = v;
        const Vec nb = normal(g), edge = model::Unit(m.points[a] - m.points[b]);
        Vec ca = model::Unit(model::Cross(edge, na)), cb = model::Unit(model::Cross(edge, nb));
        if (model::Dot(ca, m.points[other] - m.points[a]) < 0) ca = ca * -1;
        if (model::Dot(cb, m.points[farthest] - m.points[a]) < 0) cb = cb * -1;
        Vec turn = model::Cross(ca, cb);
        float angle = 0;
        bool convex = false;
        if (model::Dot(turn, turn) >= 1e-4f) {
          turn = model::Unit(turn);
          const Vec up = model::Unit(model::Cross(turn, ca));
          const float between = 3.14159265f - std::atan2(model::Dot(cb, up), model::Dot(cb, ca));
          convex = model::Dot(na, cb) < 0;
          angle = convex ? between : -between;
        }
        auto& c = all[i];
        c.known = true;
        if (angle == 0 && !convex) { c.angle[k] = -0.0f; continue; }
        if (model::Dot(Spin(na, edge, -angle), nb) < 0) c.flags |= 8u << k;
        c.angle[k] = -angle;
        if (convex) c.flags |= 1u << k;
      }
    }
  }
  return all;
}
inline std::vector<uint8_t> WriteCollision(const Mesh& m) {
  Out o;
  o.Word(uint32_t(m.points.size()));
  for (const Vec v : m.points) o.Point(v, 0x3F800000);
  o.Word(uint32_t(m.faces.size() * 3));
  for (const auto& f : m.faces) for (const uint32_t v : f) o.Word(v);
  o.Word(uint32_t(m.faces.size()));
  o.Zero(m.faces.size());  // every face is the one surface below
  o.Word(1);
  std::array<char, 34> surface{"Metal"};
  surface[32] = 7;
  o.bytes.insert(o.bytes.end(), surface.begin(), surface.end());
  const Tree tree(m);
  o.Word(uint32_t(192 + tree.nodes.size() * 16 + tree.branches.size() * 32));
  o.Zero(16);
  o.Point(tree.low, 0); o.Point(tree.high, 0); o.Point(tree.scale, 0);
  o.Word(276); o.Word(uint32_t(tree.nodes.size())); o.Word(0x01000000); o.Word(0);
  o.Zero(12); o.Word(0x01000000); o.Zero(16); o.Word(0x01000000); o.Zero(12);
  o.Word(0); o.Word(0x01000000); o.Zero(8); o.Zero(32);
  o.Word(0); o.Word(uint32_t(tree.branches.size())); o.Zero(8);
  for (const auto& n : tree.nodes) { for (const auto v : n.low) o.Half(v); for (const auto v : n.high) o.Half(v); o.Word(uint32_t(n.next)); }
  for (const auto& b : tree.branches) { for (const auto v : b.low) o.Half(v); for (const auto v : b.high) o.Half(v); o.Word(b.root); o.Word(b.size); o.Zero(12); }
  // The table from a face to its corners.
  const auto corners = Corners(m);
  std::vector<uint32_t> keys;
  for (uint32_t i = 0; i < corners.size(); ++i) if (corners[i].known) keys.push_back(i);
  uint32_t room = 1;
  while (room < keys.size()) room *= 2;
  std::vector<uint32_t> first(room, ~0u), next(room, ~0u);
  for (uint32_t i = 0; i < keys.size(); ++i) {
    uint32_t h = keys[i];
    h += ~(h << 15); h = uint32_t(int32_t(h) ^ (int32_t(h) >> 10)); h += h << 3; h = uint32_t(int32_t(h) ^ (int32_t(h) >> 6)); h += ~(h << 11); h = uint32_t(int32_t(h) ^ (int32_t(h) >> 16));
    h &= room - 1;
    next[i] = first[h]; first[h] = i;
  }
  o.Word(0); o.Word(0x38D1B717); o.Word(0x322BCC77); o.Word(0x3DCCCCCD); o.Word(0x322BCC77);
  for (const auto* table : {&first, &next}) { o.Word(room); o.Word(room); for (const uint32_t v : *table) o.Word(v); }
  o.Word(room); o.Word(uint32_t(keys.size()));
  for (const uint32_t k : keys) { o.Word(corners[k].flags); for (const float a : corners[k].angle) o.Float(a); }
  o.Word(room); o.Word(uint32_t(keys.size()));
  for (const uint32_t k : keys) o.Word(k);
  const auto [low, high] = m.Box();
  o.Point(low, 1); o.Point(high, 1);
  return o.bytes;
}

// ---- What floats: the sides once each, and for every face its sides, area, direction and middle.
inline std::vector<uint8_t> WriteFluid(const Mesh& m) {
  Out o;
  o.Word(uint32_t(m.points.size()));
  for (const Vec v : m.points) o.Point(v, 0x3F800000);
  std::vector<std::pair<uint32_t, uint32_t>> edges;
  std::map<std::pair<uint32_t, uint32_t>, uint32_t> known;
  std::vector<std::array<uint32_t, 3>> sides;
  for (const auto& f : m.faces) {
    std::array<uint32_t, 3> s{};
    for (int k = 0; k < 3; ++k) {
      const uint32_t a = f[k], b = f[(k + 1) % 3];
      const auto [it, fresh] = known.insert({{std::min(a, b), std::max(a, b)}, uint32_t(edges.size())});
      if (fresh) edges.push_back({a, b});
      s[k] = it->second;
    }
    sides.push_back(s);
  }
  o.Word(uint32_t(edges.size()));
  for (const auto& [a, b] : edges) { o.Word(a); o.Word(b); }
  o.Word(uint32_t(m.faces.size()));
  float total = 0;
  for (size_t i = 0; i < m.faces.size(); ++i) {
    const auto& f = m.faces[i];
    const Vec a = m.points[f[0]], b = m.points[f[1]], c = m.points[f[2]], n = model::Cross(b - a, c - a);
    const float area = std::sqrt(model::Dot(n, n)) / 2;
    total += area;
    for (const uint32_t v : f) o.Word(v);
    for (const uint32_t v : sides[i]) o.Word(v);
    o.Float(area); o.Word(0);
    o.Point(model::Unit(n), 0);
    o.Point((a + b + c) * (1 / 3.0f), 0);
  }
  const auto [low, high] = m.Box();
  o.Point(low, 0); o.Point(high, 0);
  o.Float(total); o.Float(m.Volume());
  return o.bytes;
}
}  // namespace ht::shape
