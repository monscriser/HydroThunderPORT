#pragma once
// A small picture of a boat, drawn by the processor: the thumbnails of the garage, of the Save Editor and of the mods,
// and the preview of the launcher. Nothing here depends on the game or on the video card.

#include "ht_model.h"
#include "ht_texture.h"

namespace ht::render {
using model::Vec;
struct Camera { Vec eye{7, 9, 4}, target{0, 0.3f, 0.2f}; float fov = 32; };  // degrees, the height of the picture; z is up
struct Triangle { const model::Vertex* v[3]; };
struct Scene {
  const model::Model* model = nullptr;
  const texture::Image* paint = nullptr;
  std::vector<Vec> moved;  // the vertices where the bones took them; empty: at rest
  std::vector<Vec> turned;
};
struct Shot { texture::Image image; std::vector<int> triangle; std::vector<float> depth; };  // triangle: what is at each pixel, -1 nothing
struct View {  // the axes of a camera
  Vec eye, right, up, ahead;
  float scale = 1, cx = 0, cy = 0;
  View(const Camera& c, int width, int height) : eye(c.eye) {
    ahead = model::Unit(c.target - c.eye);
    right = model::Unit(model::Cross(ahead, {0, 0, 1}));
    up = model::Cross(right, ahead);
    scale = height * 0.5f / std::tan(c.fov * 3.14159265f / 360);
    cx = width * 0.5f; cy = height * 0.5f;
  }
  Vec Project(Vec p) const { const Vec d = p - eye; const float z = model::Dot(d, ahead); return {cx + model::Dot(d, right) / z * scale, cy - model::Dot(d, up) / z * scale, z}; }
  Vec Ray(float x, float y) const { return model::Unit(ahead * scale + right * (x - cx) - up * (y - cy)); }
};
inline texture::Rgba Sample(const texture::Image& t, float u, float v) {
  u = (u - std::floor(u)) * t.width - 0.5f; v = (v - std::floor(v)) * t.height - 0.5f;
  const int x = int(std::floor(u)), y = int(std::floor(v));
  const float fx = u - x, fy = v - y;
  float s[4]{};
  for (int k = 0; k < 4; ++k) {
    const auto& p = t.At((x + (k & 1) + t.width) % t.width, (y + (k >> 1) + t.height) % t.height);
    const float w = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy);
    s[0] += p.r * w; s[1] += p.g * w; s[2] += p.b * w; s[3] += p.a * w;
  }
  return {uint8_t(s[0] + 0.5f), uint8_t(s[1] + 0.5f), uint8_t(s[2] + 0.5f), uint8_t(s[3] + 0.5f)};
}
// Drawn at twice the size and halved. The background is clear.
inline Shot Draw(const Scene& scene, const Camera& camera, int width, int height, int over = 2) {
  const int w = width * over, h = height * over;
  const View view(camera, w, h);
  const auto& m = *scene.model;
  Shot shot{texture::Image(w, h, {0, 0, 0, 0}), std::vector<int>(size_t(w) * h, -1), std::vector<float>(size_t(w) * h, 1e30f)};
  std::vector<Vec> at(m.vertices.size());
  for (size_t i = 0; i < at.size(); ++i) at[i] = view.Project(scene.moved.empty() ? m.vertices[i].at : scene.moved[i]);
  const auto shade = [&](int first, int end) {
    for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const uint16_t* id = &m.indices[t];
      const Vec a = at[id[0]], b = at[id[1]], c = at[id[2]];
      if (a.z < 0.05f || b.z < 0.05f || c.z < 0.05f) continue;
      const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
      if (std::fabs(area) < 1e-6f) continue;
      const int y0 = std::max(first, int(std::ceil(std::min({a.y, b.y, c.y}) - 0.5f))), y1 = std::min(end - 1, int(std::floor(std::max({a.y, b.y, c.y}) - 0.5f)));
      const int x0 = std::max(0, int(std::ceil(std::min({a.x, b.x, c.x}) - 0.5f))), x1 = std::min(w - 1, int(std::floor(std::max({a.x, b.x, c.x}) - 0.5f)));
      for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
        const float px = x + 0.5f, py = y + 0.5f;
        const float wa = ((b.x - px) * (c.y - py) - (c.x - px) * (b.y - py)) / area, wb = ((c.x - px) * (a.y - py) - (a.x - px) * (c.y - py)) / area, wc = 1 - wa - wb;
        if (wa < 0 || wb < 0 || wc < 0) continue;
        const float inverse = wa / a.z + wb / b.z + wc / c.z, z = 1 / inverse;
        const size_t k = size_t(y) * w + x;
        if (z >= shot.depth[k]) continue;
        const float ka = wa / a.z * z, kb = wb / b.z * z, kc = wc / c.z * z;
        const auto &va = m.vertices[id[0]], &vb = m.vertices[id[1]], &vc = m.vertices[id[2]];
        const auto colour = scene.paint ? Sample(*scene.paint, va.u * ka + vb.u * kb + vc.u * kc, va.v * ka + vb.v * kb + vc.v * kc) : texture::Rgba{170, 175, 185, 255};
        const auto side = [&](uint16_t i) { return scene.turned.empty() ? m.vertices[i].normal : scene.turned[i]; };
        Vec n = model::Unit(side(id[0]) * ka + side(id[1]) * kb + side(id[2]) * kc);
        const Vec ray = view.Ray(px, py);
        if (model::Dot(n, ray) > 0) n = n * -1.0f;
        static const Vec kSun = model::Unit({0.45f, 0.35f, 0.82f});
        const float light = 0.42f + 0.25f * (n.z * 0.5f + 0.5f) + 0.55f * std::max(0.0f, model::Dot(n, kSun));
        const float shine = std::pow(std::max(0.0f, model::Dot(n, model::Unit(kSun - ray))), 40.0f) * 90;
        const auto lit = [&](uint8_t v) { return uint8_t(std::min(255.0f, v * light + shine)); };
        shot.depth[k] = z;
        shot.triangle[k] = int(t / 3);
        shot.image.pixels[k] = {lit(colour.r), lit(colour.g), lit(colour.b), 255};
      }
    }
  };
  texture::Rows(h, shade);
  for (int s = over; s > 1; s /= 2) {
    // Clear pixels do not count for the colour, or the edge goes dark.
    texture::Image half(shot.image.width / 2, shot.image.height / 2, {0, 0, 0, 0});
    for (int y = 0; y < half.height; ++y) for (int x = 0; x < half.width; ++x) {
      int sum[4]{};
      for (int k = 0; k < 4; ++k) { const auto& p = shot.image.At(x * 2 + (k & 1), y * 2 + (k >> 1)); sum[0] += p.r * p.a; sum[1] += p.g * p.a; sum[2] += p.b * p.a; sum[3] += p.a; }
      if (sum[3]) half.At(x, y) = {uint8_t(sum[0] / sum[3]), uint8_t(sum[1] / sum[3]), uint8_t(sum[2] / sum[3]), uint8_t(sum[3] / 4)};
    }
    shot.image = std::move(half);
  }
  return shot;
}
// Where on its sheet a model shows, from around and above.
inline std::vector<std::array<float, 2>> Seen(const model::Model& m) {
  std::vector<std::array<float, 2>> out;
  const auto [low, high] = m.Box();
  const float away = (high.y - low.y) * 1.3f;
  for (const Vec from : {Vec{0.7f, 0.6f, 0.4f}, Vec{-0.7f, 0.6f, 0.4f}, Vec{0.6f, -0.6f, 0.5f}, Vec{0, 0.3f, 1}}) {
    const Camera c{(low + high) * 0.5f + model::Unit(from) * away, (low + high) * 0.5f};
    const auto shot = Draw({&m, nullptr}, c, 160, 120, 1);
    const View view(c, 160, 120);
    for (int y = 0; y < 120; ++y) for (int x = 0; x < 160; ++x) {
      const size_t k = size_t(y) * 160 + x;
      if (shot.triangle[k] < 0) continue;
      const Vec ray = view.Ray(x + 0.5f, y + 0.5f), p = view.eye + ray * (shot.depth[k] / model::Dot(ray, view.ahead));
      const model::Vertex* v[3];
      for (int i = 0; i < 3; ++i) v[i] = &m.vertices[m.indices[size_t(shot.triangle[k]) * 3 + i]];
      const Vec e = v[1]->at - v[0]->at, f = v[2]->at - v[0]->at, d = p - v[0]->at;
      const float ee = model::Dot(e, e), ef = model::Dot(e, f), ff = model::Dot(f, f), de = model::Dot(d, e), df = model::Dot(d, f), area = ee * ff - ef * ef;
      if (area < 1e-12f) continue;
      const float a = (ff * de - ef * df) / area, b = (ee * df - ef * de) / area;
      out.push_back({v[0]->u * (1 - a - b) + v[1]->u * a + v[2]->u * b, v[0]->v * (1 - a - b) + v[1]->v * a + v[2]->v * b});
    }
  }
  return out;
}
}  // namespace ht::render
