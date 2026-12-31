#pragma once
// The models of the game: AkAnimatedModelAsset (bones) and AkStaticModelAsset. Read, change, write again. No dependency
// on the game. All numbers big endian:
//   materials (12 bytes each: a name) | bones: names (32), parents, position + turn + scale (48) and the box (32) |
//   vertices | indices | meshes: name, layout, parts (name, vertices, triangles, box) | the materials themselves.
// What comes after the indices is kept as it is, except for the counts and boxes of the parts.

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ht::model {
struct Vec { float x = 0, y = 0, z = 0; };
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float Dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec Cross(Vec a, Vec b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec Unit(Vec a) { const float n = std::sqrt(Dot(a, a)); return n > 1e-12f ? a * (1 / n) : Vec{0, 0, 1}; }
struct Quat { float x = 0, y = 0, z = 0, w = 1; };
inline Quat operator*(Quat a, Quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
          a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Vec Turn(Quat q, Vec v) { const Vec u{q.x, q.y, q.z}; return v + Cross(u, Cross(u, v) + v * q.w) * 2.0f; }
struct Pose { Vec at; Quat turn; Vec scale{1, 1, 1}; };
struct Bone { std::string name; int parent = -1; Pose pose; };
struct Vertex { Vec at, normal, tangent; float u = 0, v = 0; std::array<uint8_t, 4> bone{}; std::array<float, 3> weight{1, 0, 0}; };
struct Part { std::string name; uint32_t first_vertex = 0, last_vertex = 0, first_index = 0, triangles = 0; };

inline uint32_t Get(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
inline float GetFloat(const uint8_t* p) { return std::bit_cast<float>(Get(p)); }
inline void Put(uint8_t* p, uint32_t v) { p[0] = uint8_t(v >> 24); p[1] = uint8_t(v >> 16); p[2] = uint8_t(v >> 8); p[3] = uint8_t(v); }
inline void Put(uint8_t* p, float v) { Put(p, std::bit_cast<uint32_t>(v)); }
inline float FromHalf(uint32_t h) {
  const uint32_t e = h >> 10 & 31, m = h & 1023;
  const float v = e == 0 ? std::ldexp(float(m), -24) : std::ldexp(float(m | 1024), int(e) - 25);
  return h & 0x8000 ? -v : v;
}
inline uint32_t ToHalf(float f) {
  const uint32_t sign = std::signbit(f) ? 0x8000 : 0;
  f = std::fabs(f);
  if (f < 6.1e-5f) return sign | uint32_t(std::lround(std::ldexp(f, 24)));
  int e;
  const float m = std::frexp(std::min(f, 65504.0f), &e);
  uint32_t mantissa = uint32_t(std::lround(m * 2048)), exponent = uint32_t(e + 14);
  if (mantissa == 2048) { mantissa = 1024; ++exponent; }
  return sign | exponent << 10 | (mantissa & 1023);
}
inline Vec FromPacked(uint32_t v) {
  const auto s = [&](int at) { return std::max(-1.0f, float(int32_t(v << (22 - at)) >> 22) / 511.0f); };
  return {s(0), s(10), s(20)};
}
inline uint32_t ToPacked(Vec n, uint32_t top = 0) {
  const auto s = [](float f) { return uint32_t(std::lround(std::clamp(f, -1.0f, 1.0f) * 511)) & 1023; };
  return s(n.x) | s(n.y) << 10 | s(n.z) << 20 | top << 30;
}

struct Model {
  bool animated = false;
  std::vector<uint8_t> file;  // as it was
  std::vector<Bone> bones;
  std::vector<Vertex> vertices;
  std::vector<uint16_t> indices;
  std::vector<Part> parts;
  uint32_t stride = 0, bounds = 0, vertex_block = 0, tail = 0;
  std::vector<uint32_t> part_at;  // where the numbers of each part are in the file

  static std::optional<Model> Read(std::span<const uint8_t> in, bool animated) {
    Model m;
    m.animated = animated;
    m.file.assign(in.begin(), in.end());
    const uint8_t* p = m.file.data();
    const size_t size = m.file.size();
    size_t at = 4;
    if (size < 64) return {};
    const uint32_t materials = Get(p);
    if (materials > 64) return {};
    at += materials * 12;
    if (animated) {
      const uint32_t n = Get(p + at);
      if (n < 1 || n > 256 || at + 4 + n * 84 + 32 > size) return {};
      at += 4;
      m.bones.resize(n);
      for (uint32_t i = 0; i < n; ++i) {
        const char* name = reinterpret_cast<const char*>(p + at + i * 32);
        auto& bone = m.bones[i];
        bone.name.assign(name, strnlen(name, 32));
        bone.parent = int32_t(Get(p + at + n * 32 + i * 4));
        const uint8_t* t = p + at + n * 36 + i * 48;
        bone.pose = {{GetFloat(t), GetFloat(t + 4), GetFloat(t + 8)}, {GetFloat(t + 16), GetFloat(t + 20), GetFloat(t + 24), GetFloat(t + 28)},
                     {GetFloat(t + 32), GetFloat(t + 36), GetFloat(t + 40)}};
        if (bone.parent >= int(i)) return {};
      }
      at += n * 84;
      m.bounds = uint32_t(at);
      at += 32;
    }
    m.vertex_block = uint32_t(at);
    if (at + 8 > size) return {};
    m.stride = Get(p + at);
    const uint32_t bytes = Get(p + at + 4);
    at += 8;
    if (m.stride < 24 || m.stride > 64 || bytes % m.stride || at + bytes + 8 > size) return {};
    m.vertices.resize(bytes / m.stride);
    // Positions, normal, tangent, texture; a second texture in one boat (36 bytes); weights and bones at the end.
    for (size_t i = 0; i < m.vertices.size(); ++i) {
      const uint8_t* v = p + at + i * m.stride;
      auto& to = m.vertices[i];
      to.at = {GetFloat(v), GetFloat(v + 4), GetFloat(v + 8)};
      to.normal = FromPacked(Get(v + 12));
      to.tangent = FromPacked(Get(v + 16));
      to.u = FromHalf(v[20] << 8 | v[21]); to.v = 1 - FromHalf(v[22] << 8 | v[23]);  // the game counts from the bottom of the sheet
      if (animated) {
        const uint32_t w = Get(v + m.stride - 8), b = Get(v + m.stride - 4);
        to.weight = {float(w & 1023) / 1023, float(w >> 10 & 1023) / 1023, float(w >> 20 & 1023) / 1023};
        to.bone = {uint8_t(b), uint8_t(b >> 8), uint8_t(b >> 16), uint8_t(b >> 24)};
      }
    }
    at += bytes;
    const uint32_t index_bytes = Get(p + at), index_size = Get(p + at + 4);
    at += 8;
    if (index_size != 2 || at + index_bytes + 8 > size) return {};
    m.indices.resize(index_bytes / 2);
    for (size_t i = 0; i < m.indices.size(); ++i) {
      m.indices[i] = uint16_t(p[at + i * 2] << 8 | p[at + i * 2 + 1]);
      if (m.indices[i] >= m.vertices.size()) return {};
    }
    at += index_bytes;
    m.tail = uint32_t(at);
    const uint32_t meshes = Get(p + at + 4);
    at += 8;
    const auto text = [&]() -> std::string {
      const size_t from = at;
      while (at < size && p[at]) ++at;
      return std::string(reinterpret_cast<const char*>(p + from), at++ - from);
    };
    if (meshes >= 1) {  // the first mesh; the pieces of a wreck have more, nobody changes those
      text();
      if (at + 4 > size) return {};
      const uint32_t elements = Get(p + at);
      at += 4 + elements * 16;
      if (elements > 16 || at + 4 > size) return {};
      const uint32_t parts = Get(p + at);
      at += 4;
      for (uint32_t i = 0; i < parts && i < 32; ++i) {
        Part part;
        part.name = text();
        if (at + 48 > size) return {};
        part.first_vertex = Get(p + at); part.last_vertex = Get(p + at + 4); part.first_index = Get(p + at + 8); part.triangles = Get(p + at + 12);
        m.part_at.push_back(uint32_t(at));
        at += 48;
        m.parts.push_back(std::move(part));
      }
    }
    return m;
  }

  std::pair<Vec, Vec> Box(size_t first = 0, size_t end = SIZE_MAX) const {
    Vec low{FLT_MAX, FLT_MAX, FLT_MAX}, high{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (size_t i = first; i < std::min(end, vertices.size()); ++i) {
      const Vec v = vertices[i].at;
      low = {std::min(low.x, v.x), std::min(low.y, v.y), std::min(low.z, v.z)};
      high = {std::max(high.x, v.x), std::max(high.y, v.y), std::max(high.z, v.z)};
    }
    return {low, high};
  }

  // The same file with the vertices, indices, bones and parts as they are now. `keep` leaves the bytes of the vertices
  // that were not touched (only the texture coordinates are written).
  std::vector<uint8_t> Write(bool keep = false) const {
    std::vector<uint8_t> out(file.begin(), file.begin() + 4 + Get(file.data()) * 12);
    const auto put = [&](auto v) { out.resize(out.size() + 4); Put(out.data() + out.size() - 4, v); };
    const auto box = [&](Vec low, Vec high) { put(low.x); put(low.y); put(low.z); put(0.0f); put(high.x); put(high.y); put(high.z); put(0.0f); };
    if (animated) {
      put(uint32_t(bones.size()));
      for (const auto& b : bones) { std::array<char, 32> name{}; std::memcpy(name.data(), b.name.data(), std::min<size_t>(31, b.name.size())); out.insert(out.end(), name.begin(), name.end()); }
      for (const auto& b : bones) put(uint32_t(b.parent));
      for (const auto& b : bones)
        for (const float f : {b.pose.at.x, b.pose.at.y, b.pose.at.z, 0.0f, b.pose.turn.x, b.pose.turn.y, b.pose.turn.z, b.pose.turn.w, b.pose.scale.x, b.pose.scale.y, b.pose.scale.z, 0.0f}) put(f);
      const auto [low, high] = Box();
      box(low, high);
    }
    put(stride);
    put(uint32_t(vertices.size() * stride));
    const size_t first = out.size();
    out.resize(first + vertices.size() * stride);
    for (size_t i = 0; i < vertices.size(); ++i) {
      uint8_t* v = out.data() + first + i * stride;
      const auto& from = vertices[i];
      if (keep && vertex_block + 8 + (i + 1) * stride <= tail) std::memcpy(v, file.data() + vertex_block + 8 + i * stride, stride);
      else {
        Put(v, from.at.x); Put(v + 4, from.at.y); Put(v + 8, from.at.z);
        Put(v + 12, ToPacked(from.normal)); Put(v + 16, ToPacked(from.tangent));
        if (animated) {
          uint32_t w[3];
          for (int k = 0; k < 3; ++k) w[k] = uint32_t(std::lround(std::clamp(from.weight[k], 0.0f, 1.0f) * 1023));
          Put(v + stride - 8, w[0] | w[1] << 10 | w[2] << 20);
          Put(v + stride - 4, uint32_t(from.bone[0]) | uint32_t(from.bone[1]) << 8 | uint32_t(from.bone[2]) << 16 | uint32_t(from.bone[3]) << 24);
        }
        if (stride - (animated ? 8 : 0) > 24) { const uint32_t uv = ToHalf(from.u) << 16 | ToHalf(1 - from.v); Put(v + 24, uv); }
      }
      Put(v + 20, ToHalf(from.u) << 16 | ToHalf(1 - from.v));
    }
    put(uint32_t(indices.size() * 2));
    put(uint32_t(2));
    for (const uint16_t i : indices) { out.push_back(uint8_t(i >> 8)); out.push_back(uint8_t(i)); }
    const size_t moved = out.size();
    out.insert(out.end(), file.begin() + tail, file.end());
    Put(out.data() + moved, uint32_t(indices.size()));
    for (size_t i = 0; i < parts.size(); ++i) {
      uint8_t* p = out.data() + moved + part_at[i] - tail;
      Put(p, parts[i].first_vertex); Put(p + 4, parts[i].last_vertex); Put(p + 8, parts[i].first_index); Put(p + 12, parts[i].triangles);
      if (keep) continue;
      const auto [low, high] = Box(parts[i].first_vertex, size_t(parts[i].last_vertex) + 1);
      Put(p + 16, low.x); Put(p + 20, low.y); Put(p + 24, low.z);
      Put(p + 32, high.x); Put(p + 36, high.y); Put(p + 40, high.z);
    }
    return out;
  }
};
}  // namespace ht::model
