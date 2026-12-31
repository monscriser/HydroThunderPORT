#pragma once
// Where a sticker touches a boat.
#include <cmath>
#include <optional>

#include "ht_model.h"

namespace ht::garage {
// Where a line from outside meets the boat at rest.
struct Touch { model::Vec at, facing; int bone = 0; };
inline std::optional<Touch> Meet(const model::Model& m, model::Vec from, model::Vec ray) {
  using model::Vec;
  float best = 1e9f;
  std::optional<Touch> out;
  for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
    const model::Vertex &a = m.vertices[m.indices[t]], &b = m.vertices[m.indices[t + 1]], &c = m.vertices[m.indices[t + 2]];
    const Vec e = b.at - a.at, f = c.at - a.at, p = model::Cross(ray, f);
    const float det = model::Dot(e, p);
    if (std::fabs(det) < 1e-9f) continue;
    const Vec d = from - a.at;
    const float u = model::Dot(d, p) / det;
    if (u < 0 || u > 1) continue;
    const Vec q = model::Cross(d, e);
    const float v = model::Dot(ray, q) / det, z = model::Dot(f, q) / det;
    if (v < 0 || u + v > 1 || z < 0.05f || z >= best) continue;
    const Vec n = model::Unit(a.normal * (1 - u - v) + b.normal * u + c.normal * v);
    if (model::Dot(n, ray) > 0.1f) continue;  // from behind
    best = z;
    out = Touch{from + ray * z, n, m.animated ? a.bone[0] : 0};
  }
  return out;
}
}  // namespace ht::garage
