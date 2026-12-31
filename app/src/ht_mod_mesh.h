#pragma once
// The surface of a boat that came from outside, on its way to a model of the game: fewer triangles where they are not
// seen, and a sheet where every painted part has a place of its own.
#include <deque>
#include <functional>
#include <numeric>
#include <queue>
#include <unordered_map>

#include "ht_model.h"

namespace ht::mesh {
using model::Vec;
struct Corner { Vec at, normal; float u = 0, v = 0; int bone = 0, group = 0; };  // group: triangles of one never take a corner of another
struct Mesh {
  std::vector<Corner> corners;
  std::vector<uint32_t> indices;
  size_t Triangles() const { return indices.size() / 3; }
};
struct Key {
  std::array<int32_t, 10> v{};
  bool operator==(const Key&) const = default;
};
struct Hash { size_t operator()(const Key& k) const { uint64_t h = 14695981039346656037ull; for (const auto x : k.v) h = (h ^ uint32_t(x)) * 1099511628211ull; return size_t(h ^ h >> 29); } };
inline Key PlaceKey(Vec p) { return {{int32_t(std::lround(p.x * 20000)), int32_t(std::lround(p.y * 20000)), int32_t(std::lround(p.z * 20000))}}; }
// Equal corners become one; triangles without a surface go away.
inline Mesh Weld(const Mesh& in) {
  Mesh out;
  std::unordered_map<Key, uint32_t, Hash> known;
  known.reserve(in.corners.size());
  std::vector<uint32_t> to(in.corners.size());
  for (size_t i = 0; i < in.corners.size(); ++i) {
    const auto& c = in.corners[i];
    Key k = PlaceKey(c.at);
    k.v[3] = int32_t(std::lround(c.normal.x * 400)); k.v[4] = int32_t(std::lround(c.normal.y * 400)); k.v[5] = int32_t(std::lround(c.normal.z * 400));
    k.v[6] = int32_t(std::lround(c.u * 16384)); k.v[7] = int32_t(std::lround(c.v * 16384)); k.v[8] = c.bone; k.v[9] = c.group;
    const auto [it, fresh] = known.insert({k, uint32_t(out.corners.size())});
    if (fresh) out.corners.push_back(c);
    to[i] = it->second;
  }
  for (size_t t = 0; t + 2 < in.indices.size(); t += 3) {
    const uint32_t a = to[in.indices[t]], b = to[in.indices[t + 1]], c = to[in.indices[t + 2]];
    const Vec n = model::Cross(out.corners[b].at - out.corners[a].at, out.corners[c].at - out.corners[a].at);
    if (a != b && b != c && a != c && model::Dot(n, n) > 1e-16f) out.indices.insert(out.indices.end(), {a, b, c});
  }
  return out;
}
// Only the corners in use, in the order the triangles need them.
inline Mesh Compact(const Mesh& in) {
  Mesh out;
  std::vector<int> to(in.corners.size(), -1);
  for (const uint32_t i : in.indices) {
    if (to[i] < 0) { to[i] = int(out.corners.size()); out.corners.push_back(in.corners[i]); }
    out.indices.push_back(uint32_t(to[i]));
  }
  return out;
}

// Garland and Heckbert: each place keeps the planes it touched; the edge that moves the surface the least goes first. A
// corner moves onto another that is already there, so the sheet, the bones and the edges between parts stay right.
class Simplifier {
 public:
  explicit Simplifier(const Mesh& in) : m_(in) {
    std::unordered_map<Key, int, Hash> known;
    place_.resize(m_.corners.size());
    for (size_t i = 0; i < m_.corners.size(); ++i) {
      const auto [it, fresh] = known.insert({PlaceKey(m_.corners[i].at), int(at_.size())});
      if (fresh) { at_.push_back(m_.corners[i].at); corners_.emplace_back(); }
      place_[i] = it->second;
      corners_[size_t(it->second)].push_back(uint32_t(i));
    }
    faces_.resize(at_.size());
    error_.resize(at_.size());
    version_.assign(at_.size(), 0);
    alive_.assign(m_.Triangles(), 1);
    left_ = m_.Triangles();
    std::unordered_map<uint64_t, int> sides;
    for (size_t t = 0; t < alive_.size(); ++t) {
      const auto n = Normal(t);
      const float area = std::sqrt(model::Dot(n, n)) / 2;
      Quadric q;
      q.Plane(model::Unit(n), at_[size_t(P(t, 0))], area);
      for (int k = 0; k < 3; ++k) { faces_[size_t(P(t, k))].push_back(uint32_t(t)); error_[size_t(P(t, k))].Add(q); ++sides[Side(P(t, k), P(t, (k + 1) % 3))]; }
    }
    // An open edge holds: a plane that stands on it.
    for (size_t t = 0; t < alive_.size(); ++t)
      for (int k = 0; k < 3; ++k) {
        const int a = P(t, k), b = P(t, (k + 1) % 3);
        if (sides[Side(a, b)] != 1) continue;
        const Vec e = at_[size_t(b)] - at_[size_t(a)];
        Quadric q;
        q.Plane(model::Unit(model::Cross(e, Normal(t))), at_[size_t(a)], model::Dot(e, e) * 2);
        error_[size_t(a)].Add(q); error_[size_t(b)].Add(q);
      }
    for (size_t t = 0; t < alive_.size(); ++t) for (int k = 0; k < 3; ++k) Offer(P(t, k), P(t, (k + 1) % 3));
  }
  // Down to `triangles`, or until the next one would move the surface more than `most` metres.
  Mesh Down(size_t triangles, float most = 1e9f) {
    while (left_ > triangles && !queue_.empty()) {
      const Step s = queue_.top();
      queue_.pop();
      if (version_[size_t(s.from)] != s.from_version || version_[size_t(s.to)] != s.to_version) continue;
      if (s.cost > most * most) break;
      Move(s.from, s.to);
    }
    Mesh out;
    out.corners = m_.corners;
    for (size_t t = 0; t < alive_.size(); ++t) if (alive_[t]) out.indices.insert(out.indices.end(), {m_.indices[t * 3], m_.indices[t * 3 + 1], m_.indices[t * 3 + 2]});
    return Compact(out);
  }

 private:
  struct Quadric {
    double a[10]{}, w = 0;
    void Plane(Vec n, Vec p, double area) {
      const double v[4] = {n.x, n.y, n.z, -double(model::Dot(n, p))};
      int k = 0;
      for (int i = 0; i < 4; ++i) for (int j = i; j < 4; ++j) a[k++] = v[i] * v[j] * area;
      w = area;
    }
    void Add(const Quadric& o) { for (int i = 0; i < 10; ++i) a[i] += o.a[i]; w += o.w; }
    double At(Vec p) const {  // the mean square distance
      const double x = p.x, y = p.y, z = p.z;
      const double e = a[0] * x * x + 2 * a[1] * x * y + 2 * a[2] * x * z + 2 * a[3] * x + a[4] * y * y + 2 * a[5] * y * z + 2 * a[6] * y + a[7] * z * z + 2 * a[8] * z + a[9];
      return w > 0 ? std::max(0.0, e / w) : 0;
    }
  };
  struct Step { double cost; int from, to; uint32_t from_version, to_version; bool operator<(const Step& o) const { return cost > o.cost; } };
  static uint64_t Side(int a, int b) { return uint64_t(uint32_t(std::min(a, b))) << 32 | uint32_t(std::max(a, b)); }
  int P(size_t t, int k) const { return place_[m_.indices[t * 3 + size_t(k)]]; }
  Vec Normal(size_t t) const { const Vec a = at_[size_t(P(t, 0))]; return model::Cross(at_[size_t(P(t, 1))] - a, at_[size_t(P(t, 2))] - a); }
  // The corner of `to` that takes the place of `c`: of the same part, the nearest on the sheet and in direction.
  int Heir(const Corner& c, int to) const {
    int best = -1;
    float least = 1e30f;
    for (const uint32_t i : corners_[size_t(to)]) {
      const auto& o = m_.corners[i];
      if (o.group != c.group || o.bone != c.bone) continue;
      const float d = 1 - model::Dot(o.normal, c.normal) + std::fabs(o.u - c.u) + std::fabs(o.v - c.v);
      if (d < least) { least = d; best = int(i); }
    }
    return best;
  }
  bool Allowed(int from, int to) const {
    for (const uint32_t t : faces_[size_t(from)]) {
      if (!alive_[t]) continue;
      int k = 0;
      bool both = false;
      for (int i = 0; i < 3; ++i) { if (P(t, i) == from) k = i; both |= P(t, i) == to; }
      if (Heir(m_.corners[m_.indices[t * 3 + size_t(k)]], to) < 0) return false;
      if (both) continue;
      const Vec b = at_[size_t(P(t, (k + 1) % 3))], c = at_[size_t(P(t, (k + 2) % 3))];
      const Vec before = model::Cross(b - at_[size_t(from)], c - at_[size_t(from)]), after = model::Cross(b - at_[size_t(to)], c - at_[size_t(to)]);
      if (model::Dot(before, after) < 0.25f * std::sqrt(model::Dot(before, before) * model::Dot(after, after)) || model::Dot(after, after) < 1e-16f) return false;  // it would fold
    }
    return true;
  }
  void Offer(int a, int b) {
    if (a == b) return;
    Quadric q = error_[size_t(a)];
    q.Add(error_[size_t(b)]);
    const Vec e = at_[size_t(a)] - at_[size_t(b)];
    const double tie = 1e-7 * double(model::Dot(e, e));  // on a flat part the short edges go first
    const double ab = q.At(at_[size_t(b)]), ba = q.At(at_[size_t(a)]);
    queue_.push({ab + tie, a, b, version_[size_t(a)], version_[size_t(b)]});
    queue_.push({ba + tie, b, a, version_[size_t(b)], version_[size_t(a)]});
  }
  void Move(int from, int to) {
    if (!Allowed(from, to)) return;
    std::vector<std::pair<uint32_t*, uint32_t>> changes;
    for (const uint32_t t : faces_[size_t(from)]) {
      if (!alive_[t]) continue;
      for (int i = 0; i < 3; ++i) if (P(t, i) == from) { auto& slot = m_.indices[t * 3 + size_t(i)]; changes.push_back({&slot, uint32_t(Heir(m_.corners[slot], to))}); }
    }
    for (const auto& [slot, value] : changes) *slot = value;
    for (const uint32_t t : faces_[size_t(from)]) {
      if (!alive_[t]) continue;
      if (P(t, 0) == P(t, 1) || P(t, 1) == P(t, 2) || P(t, 0) == P(t, 2)) { alive_[t] = 0; --left_; } else faces_[size_t(to)].push_back(t);
    }
    error_[size_t(to)].Add(error_[size_t(from)]);
    faces_[size_t(from)].clear();
    ++version_[size_t(from)];
    auto& mine = faces_[size_t(to)];
    std::erase_if(mine, [&](uint32_t t) { return !alive_[t]; });
    ++version_[size_t(to)];
    std::vector<int> around;
    for (const uint32_t t : mine) for (int i = 0; i < 3; ++i) if (P(t, i) != to) around.push_back(P(t, i));
    std::sort(around.begin(), around.end());
    around.erase(std::unique(around.begin(), around.end()), around.end());
    for (const int p : around) Offer(to, p);
  }
  Mesh m_;
  std::vector<int> place_;
  std::vector<Vec> at_;
  std::vector<std::vector<uint32_t>> corners_, faces_;
  std::vector<Quadric> error_;
  std::vector<uint32_t> version_;
  std::vector<uint8_t> alive_;
  std::priority_queue<Step> queue_;
  size_t left_ = 0;
};

// ---- the sheet ---------------------------------------------------------------------------------------------------
struct Chart { std::vector<uint32_t> faces; Vec right, up; float low_x = 0, low_y = 0, width = 0, height = 0, area = 0; int x = 0, y = 0; };
// Connected triangles that look about the same way, of the same group.
inline std::vector<Chart> Charts(const Mesh& m, const std::function<bool(int)>& wanted) {
  const size_t n = m.Triangles();
  std::vector<Vec> normal(n);
  std::vector<float> area(n);
  std::unordered_map<Key, int, Hash> known;
  std::vector<int> place(m.corners.size());
  for (size_t i = 0; i < place.size(); ++i) place[i] = known.insert({PlaceKey(m.corners[i].at), int(known.size())}).first->second;
  std::unordered_multimap<uint64_t, uint32_t> sides;
  const auto side = [&](size_t t, int k) { const uint32_t a = uint32_t(place[m.indices[t * 3 + size_t(k)]]), b = uint32_t(place[m.indices[t * 3 + size_t((k + 1) % 3)]]); return uint64_t(std::min(a, b)) << 32 | std::max(a, b); };
  const auto group = [&](size_t t) { return m.corners[m.indices[t * 3]].group; };
  std::vector<uint32_t> order;
  for (size_t t = 0; t < n; ++t) {
    const Vec c = model::Cross(m.corners[m.indices[t * 3 + 1]].at - m.corners[m.indices[t * 3]].at, m.corners[m.indices[t * 3 + 2]].at - m.corners[m.indices[t * 3]].at);
    area[t] = std::sqrt(model::Dot(c, c)) / 2;
    normal[t] = model::Unit(c);
    if (!wanted(group(t))) continue;
    order.push_back(uint32_t(t));
    for (int k = 0; k < 3; ++k) sides.insert({side(t, k), uint32_t(t)});
  }
  std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return area[a] > area[b]; });
  std::vector<uint8_t> done(n);
  std::vector<Chart> out;
  for (const uint32_t seed : order) {
    if (done[seed]) continue;
    Chart c;
    Vec mean = normal[seed] * area[seed];
    std::queue<uint32_t> open;
    open.push(seed);
    done[seed] = 1;
    while (!open.empty()) {
      const uint32_t t = open.front();
      open.pop();
      c.faces.push_back(t);
      c.area += area[t];
      for (int k = 0; k < 3; ++k)
        for (auto [it, end] = sides.equal_range(side(t, k)); it != end; ++it) {
          const uint32_t o = it->second;
          if (done[o] || group(o) != group(seed) || model::Dot(normal[o], model::Unit(mean)) < 0.6f || model::Dot(normal[o], normal[seed]) < 0.4f) continue;
          done[o] = 1;
          mean = mean + normal[o] * area[o];
          open.push(o);
        }
    }
    const Vec out_way = model::Unit(mean);
    c.right = Vec{0, 1, 0} - out_way * out_way.y;  // along the boat
    if (model::Dot(c.right, c.right) < 0.05f) c.right = Vec{1, 0, 0} - out_way * out_way.x;
    c.right = model::Unit(c.right);
    c.up = model::Cross(out_way, c.right);
    float hx = -1e9f, hy = -1e9f;
    c.low_x = c.low_y = 1e9f;
    for (const uint32_t t : c.faces) for (int k = 0; k < 3; ++k) {
      const Vec p = m.corners[m.indices[t * 3 + size_t(k)]].at;
      const float x = model::Dot(p, c.right), y = model::Dot(p, c.up);
      c.low_x = std::min(c.low_x, x); c.low_y = std::min(c.low_y, y); hx = std::max(hx, x); hy = std::max(hy, y);
    }
    c.width = hx - c.low_x; c.height = hy - c.low_y;
    out.push_back(std::move(c));
  }
  return out;
}
// Places the charts under `top` on a sheet of `size`; returns the pixels per metre, or 0.
inline float Pack(std::vector<Chart>& charts, int size, int top, int gap, float most) {
  std::vector<size_t> order(charts.size());
  std::iota(order.begin(), order.end(), size_t(0));
  std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return charts[a].height > charts[b].height; });
  const auto fits = [&](float scale) {
    // A skyline: how far down each column is taken.
    std::vector<int> line(size_t(size / 4), top / 4);
    for (const size_t i : order) {
      auto& c = charts[i];
      const int w = (int(std::ceil(c.width * scale)) + 1 + gap * 2 + 3) / 4, h = (int(std::ceil(c.height * scale)) + 1 + gap * 2 + 3) / 4;
      if (w > int(line.size())) return false;
      int best = 1 << 30, where = 0;
      std::deque<int> window;  // the largest of the last w columns
      for (int x = 0; x < int(line.size()); ++x) {
        while (!window.empty() && line[size_t(window.back())] <= line[size_t(x)]) window.pop_back();
        window.push_back(x);
        if (window.front() <= x - w) window.pop_front();
        if (x >= w - 1 && line[size_t(window.front())] < best) { best = line[size_t(window.front())]; where = x - w + 1; }
      }
      if (best + h > size / 4) return false;
      for (int x = where; x < where + w; ++x) line[size_t(x)] = best + h;
      c.x = where * 4 + gap; c.y = best * 4 + gap;
    }
    return true;
  };
  float low = 0, high = most;
  if (fits(high)) return high;
  for (int i = 0; i < 14; ++i) { const float mid = (low + high) / 2; (fits(mid) ? low : high) = mid; }
  return low > 0 && fits(low) ? low : 0;
}
}  // namespace ht::mesh
