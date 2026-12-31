#pragma once
// Leaves out of the sun's shadow maps what is hidden from the sun. Under a roof the game draws every object into up to six maps and
// none of it is left in them: in Area 51's hall that was a third of all the draws. The renderer gives back each map in small, the
// farthest depth of each cell (native_x_renderer::ShadowWatch); what is behind it in every cell it covers cannot change the map, wherever
// the camera is: the sun does not move. So the maps stay the same, point by point (tested with the picture held still).
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_aspect.h"

REXCVAR_DEFINE_BOOL(ht_shadow_cover, true, "Hydro Thunder", "Do not draw into the shadow maps what is hidden from the sun: the same picture with less work");
REXCVAR_DEFINE_BOOL(ht_shadow_cover_break, false, "Hydro Thunder", "Test: leave out what is in front too, so that the check of the maps must find it");
REXCVAR_DEFINE_BOOL(ht_view_cover, true, "Hydro Thunder", "Do not draw the parts of the scenery that are behind something solid");
REXCVAR_DEFINE_BOOL(ht_cover_check, false, "Hydro Thunder", "Test: look for what ht_view_cover left out in the distances of the same picture");
REXCVAR_DEFINE_BOOL(ht_shadow_cover_log, false, "Hydro Thunder", "Diagnostic: how many objects are left out of the shadow maps");

namespace ht::cover {
using Watcher = native_x_renderer::ShadowWatch;
inline constexpr uint32_t kCells = Watcher::kCells, kMaps = 4;
struct Matrix { float m[16]; };
// The matrices of the maps of one frame: place in the world (a row) times this is x and y, -1 to 1 over the map, and the depth, 0 to 1.
struct Set { uint32_t id = 0, count = 0; std::array<Matrix, kMaps> maps; Matrix camera{}; float far_plane = 0, eye[3] = {}; };
// A map in small, and its halves down to one cell, each the farthest of the four under it.
struct Small { uint32_t id = 0; Matrix matrix; float far_plane = 0, eye[3] = {}; std::chrono::steady_clock::time_point when; std::vector<float> levels[8]; };

inline std::array<Set, 16> g_sets[2];  // the last ones, by id
inline std::atomic<uint32_t> g_newest[2];
inline std::array<Small, 5> g_small[2][kMaps];  // written in turn: the one being read is not written again for a dozen frames
inline std::atomic<const Small*> g_ready[2][kMaps];
inline std::array<Small, 5> g_seen;  // the same of what the camera saw
inline std::atomic<const Small*> g_seen_ready;
inline Matrix g_camera{};  // the one the game draws with, and how far it sees
inline float g_far_plane = 0, g_eye[3] = {};
inline std::atomic<uint32_t> g_picture{0};  // the id the set of the picture being made has, or gets
inline constexpr float kMargin = 0.03f;
inline constexpr uint32_t kOld = 32;  // frames a small map is asked for
inline void Check(const Small& small, const std::vector<float>& cells);
// The same check for the sun's maps: what was left out of each, looked for in that very map when it comes. Nearer to the sun than what
// is in one of its cells, its shadow is missing there and the sun shines through it.
struct Cast { float low[2], high[2], nearest; uint32_t from = 0; };
struct Casts { uint32_t id = 0; std::vector<Cast> all; };
inline std::array<Casts, 16> g_casts[2][kMaps];
inline std::mutex g_casts_lock;
inline Small g_pictures[16];  // what the camera saw, by id, for the check
// What the game asked of the maps in each frame, to tell what became of the one that hid another.
struct Try { uint32_t map, state; float middle[3], size[3], low[2], high[2], nearest; };  // state 0: drawn, 1: the game would not, 2: hidden
struct Tries { uint32_t id = 0; std::vector<Try> all; };
inline Tries g_tries[64];
inline Small g_near[kMaps];
inline void Note(uint8_t* base, uint32_t map, uint32_t box, uint32_t world, uint32_t state) {
  if (!REXCVAR_GET(ht_cover_check)) return;
  const uint32_t id = g_newest[0].load(std::memory_order_relaxed);
  const float* m = g_sets[0][id % 16].maps[map < kMaps ? map : 0].m;
  Try t{map, state};
  float half[3], w[12];
  for (uint32_t r = 0; r < 4; ++r) for (uint32_t k = 0; k < 3; ++k) w[r * 3 + k] = aspect::Read(base, world + r * 16 + k * 4);
  for (uint32_t k = 0; k < 3; ++k) t.middle[k] = w[9 + k], t.size[k] = 0;
  for (uint32_t i = 0; i < 3; ++i) {
    const float a = aspect::Read(base, box + i * 4), b = aspect::Read(base, box + 16 + i * 4);
    half[i] = (b - a) * 0.5f;
    for (uint32_t k = 0; k < 3; ++k) t.middle[k] += (a + b) * 0.5f * w[i * 3 + k], t.size[k] += std::abs(half[i] * w[i * 3 + k]) * 2;
  }
  for (uint32_t k = 0; k < 3; ++k) {
    float at = m[12 + k], size = 0;
    for (uint32_t i = 0; i < 3; ++i) at += t.middle[i] * m[i * 4 + k];
    for (uint32_t r = 0; r < 3; ++r) size += std::abs((w[r * 3] * m[k] + w[r * 3 + 1] * m[4 + k] + w[r * 3 + 2] * m[8 + k]) * half[r]);
    if (k < 2) t.low[k] = at - size, t.high[k] = at + size; else t.nearest = at - size;
  }
  const std::lock_guard guard(g_casts_lock);
  Tries& to = g_tries[id % 64];
  if (to.id != id) to.id = id, to.all.clear();
  to.all.push_back(t);
}
// What hid this point in the frame `from`, and what became of it in the frame `id`.
inline void Became(uint32_t map, uint32_t from, uint32_t id, const float* p, float before) {
  const Tries &old = g_tries[from % 64], &now = g_tries[id % 64];
  const float* m = g_sets[0][from % 16].maps[map].m;
  if (old.id != from || now.id != id || g_sets[0][from % 16].id != from) { REXLOG_INFO("[ht-cover]   of {}: no longer known", from); return; }
  float at[2];
  for (uint32_t k = 0; k < 2; ++k) at[k] = p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k] + m[12 + k];
  uint32_t told = 0;
  for (const Try& t : old.all) {
    if (t.map != map || t.state || t.nearest > before || at[0] < t.low[0] || at[0] > t.high[0] || at[1] < t.low[1] || at[1] > t.high[1] || ++told > 4) continue;
    std::string became;
    for (const Try& n : now.all) if ((n.map == map || n.map == 9) && std::abs(n.middle[0] - t.middle[0]) + std::abs(n.middle[1] - t.middle[1]) + std::abs(n.middle[2] - t.middle[2]) < 0.1f)
      became += n.map == 9 ? (n.state == 1 ? " model-not-by-game" : n.state == 2 ? " model-hidden" : " model-yes") : (n.state == 1 ? " not-by-game" : n.state == 2 ? " hidden" : " drawn");
    REXLOG_INFO("[ht-cover]   of {} it was hid by one at {:.0f} {:.0f} {:.0f}, {:.0f} x {:.0f} x {:.0f}, depth {:.3f}; now:{}", from, t.middle[0], t.middle[1], t.middle[2], t.size[0], t.size[1], t.size[2], t.nearest, became.empty() ? " not asked" : became);
  }
  if (!told) REXLOG_INFO("[ht-cover]   of {}: nothing drawn there then", from);
}
// How many cells of the picture have a point in the sun that one of these would have shaded. The maps go 16, 40 and 150 m far.
inline uint32_t Leaks(uint32_t map, const Small& small, const std::vector<Cast>& casts, float (&where)[3], Cast& by, float& depth) {
  const Small& seen = g_pictures[small.id % 16];
  if (seen.id != small.id || seen.levels[0].empty()) return 0;
  constexpr float kFrom[] = {0, 16, 40, 150, 1e9f};
  const float* m = seen.matrix.m;
  const float a[3][3] = {{m[0], m[4], m[8]}, {m[1], m[5], m[9]}, {m[3], m[7], m[11]}};
  const auto det = [](const float (&k)[3][3]) { return k[0][0] * (k[1][1] * k[2][2] - k[1][2] * k[2][1]) - k[0][1] * (k[1][0] * k[2][2] - k[1][2] * k[2][0]) + k[0][2] * (k[1][0] * k[2][1] - k[1][1] * k[2][0]); };
  const float whole = det(a);
  if (whole == 0) return 0;
  const int n = int(kCells);
  uint32_t leaks = 0;
  for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) {
    const float w = seen.levels[0][size_t(y) * n + x] * seen.far_plane;
    if (w < std::max(kFrom[map], 3.0f) || w >= kFrom[map + 1] || w > seen.far_plane * 0.99f) continue;
    const float b[3] = {((x + 0.5f) / n * 2 - 1) * w - m[12], (1 - (y + 0.5f) / n * 2) * w - m[13], w - m[15]};
    float p[3], at[3];
    for (int k = 0; k < 3; ++k) { float c[3][3]; std::memcpy(c, a, sizeof(c)); for (int r = 0; r < 3; ++r) c[r][k] = b[r]; p[k] = det(c) / whole; }
    for (int k = 0; k < 3; ++k) at[k] = p[0] * small.matrix.m[k] + p[1] * small.matrix.m[4 + k] + p[2] * small.matrix.m[8 + k] + small.matrix.m[12 + k];
    if (std::abs(at[0]) >= 1 || std::abs(at[1]) >= 1) continue;
    const float now = small.levels[0][size_t((0.5f - at[1] * 0.5f) * n) * n + size_t((at[0] * 0.5f + 0.5f) * n)];
    if (at[2] > now + 0.002f) continue;  // in the shade as it is
    // Not even the nearest of the cell is before it: in the sun for certain.
    if (const Small& near_one = g_near[map]; near_one.id == small.id && at[2] > near_one.levels[0][size_t((0.5f - at[1] * 0.5f) * n) * n + size_t((at[0] * 0.5f + 0.5f) * n)] + 0.0005f) continue;
    for (const Cast& cast : casts) if (at[0] > cast.low[0] && at[0] < cast.high[0] && at[1] > cast.low[1] && at[1] < cast.high[1] && at[2] > cast.nearest + 0.002f) { if (!leaks++) std::copy_n(p, 3, where), by = cast, depth = at[2]; break; }
  }
  return leaks;
}
inline void CheckMap(uint32_t mirror, uint32_t map, const Small& small) {
  const std::lock_guard guard(g_casts_lock);
  Casts& casts = g_casts[mirror][map][small.id % 16];
  static uint64_t maps = 0, asked = 0, wrong = 0; static float deepest = 0; static uint32_t most = 0;
  if (casts.id == small.id) {
    const int n = int(kCells);
    for (const Cast& cast : casts.all) {
      uint32_t open = 0;
      for (int y = std::max(0, int((0.5f - cast.high[1] * 0.5f) * n)); y <= std::min(n - 1, int((0.5f - cast.low[1] * 0.5f) * n)); ++y)
        for (int x = std::max(0, int((cast.low[0] * 0.5f + 0.5f) * n)); x <= std::min(n - 1, int((cast.high[0] * 0.5f + 0.5f) * n)); ++x)
          if (const float by = small.levels[0][size_t(y) * n + x] - cast.nearest; by > 0) ++open, deepest = std::max(deepest, by);
      ++asked, wrong += open != 0, most = std::max(most, open);
    }
    Cast by; float depth = 0;
    if (float at[3]; !mirror) if (const uint32_t leaks = Leaks(map, small, casts.all, at, by, depth)) {
      static uint32_t told = 0;
      if (told < 200 && !by.from) REXLOG_INFO("[ht-cover]   by one left out for its shadow being out of sight");
      else if (told < 200) Became(map, by.from, small.id, at, by.nearest);
      if (++told < 200) REXLOG_INFO("[ht-cover] sun: map {} of {}, {} parts out, may shine on {} cells of the picture, one at {:.0f} {:.0f} {:.0f}, eye {:.0f} {:.0f} {:.0f}", map, small.id, casts.all.size(), leaks, at[0], at[1], at[2], small.eye[0], small.eye[1], small.eye[2]);
    }
    casts.id = 0, casts.all.clear();
  }
  if (++maps % 1800 == 0) REXLOG_INFO("[ht-cover] shadow check: {} maps, {} parts left out, {} of them may have cast, the largest over {} cells, {:.4f} nearer", maps, asked, wrong, most, deepest);
}

// The renderer's thread: which set these pixel constants have. The rows are of 0 to 1 over the map, from its top.
inline uint32_t Match(uint32_t mirror, const float* c, uint32_t count) {
  const uint32_t newest = g_newest[mirror].load(std::memory_order_acquire);
  const float* now = g_sets[mirror][newest % 16].maps[0].m;
  const float x = now[0] * 0.5f, y = now[4] * 0.5f, z = now[8] * 0.5f;  // the same in every frame of a race
  if (x == 0) return 0;
  for (uint32_t r = 0; r + 2 < count; ++r) {
    const float* row = c + r * 4;
    if (std::abs(row[0] - x) > 1e-6f || std::abs(row[1] - y) > 1e-6f || std::abs(row[2] - z) > 1e-6f) continue;
    uint32_t found = 0;
    for (uint32_t back = 0; back < 10 && back < newest; ++back) {
      const Set& set = g_sets[mirror][(newest - back) % 16];
      const float* m = set.maps[0].m;
      if (set.id != newest - back || std::abs(row[3] - (m[12] * 0.5f + 0.5f)) > 1e-3f || std::abs(row[11] - m[14]) > 4e-6f) continue;
      // The sun's maps stay where they are while the camera only turns: two frames with the same maps and not the same camera cannot be
      // told apart, and what one saw is not taken for what the other saw.
      if (found && std::memcmp(&g_sets[mirror][found % 16].camera, &set.camera, sizeof(Matrix))) return 0;
      if (!found) found = set.id;
    }
    if (found) return found;
  }
  return 0;
}
inline void Give(uint32_t mirror, uint32_t map, uint32_t id, const float* cells) {
  const bool camera = mirror == Watcher::kCamera;
  if (!camera && map & 8) {
    if (mirror || (map & 7) >= kMaps) return;
    const std::lock_guard guard(g_casts_lock);
    g_near[map & 7].id = id, g_near[map & 7].levels[0].assign(cells, cells + kCells * kCells);
    return;
  }
  const Set& set = g_sets[camera ? 0 : mirror][id % 16];
  if (map >= kMaps || set.id != id) return;
  static uint32_t turn[2][kMaps];
  static uint32_t seen = 0;
  Small& small = camera ? g_seen[seen++ % 5] : g_small[mirror][map][turn[mirror][map]++ % 5];
  small.id = id;
  small.matrix = camera ? set.camera : set.maps[map];
  small.far_plane = set.far_plane;
  std::copy_n(set.eye, 3, small.eye);
  small.when = std::chrono::steady_clock::now();
  small.levels[0].assign(cells, cells + kCells * kCells);
  // The player's boat hides nothing: it turns and leaps as the world does not.
  static std::vector<float> whole;
  if (camera && REXCVAR_GET(ht_cover_check)) whole = small.levels[0];
  if (camera) for (float& cell : small.levels[0]) if (cell * set.far_plane < 14) cell = 1;
  for (uint32_t level = 1, n = kCells / 2; level < 8; ++level, n /= 2) {
    const auto& from = small.levels[level - 1];
    auto& to = small.levels[level];
    to.resize(n * n);
    for (uint32_t y = 0; y < n; ++y) for (uint32_t x = 0; x < n; ++x) {
      const size_t at = size_t(y) * 4 * n + x * 2;
      to[y * n + x] = std::max({from[at], from[at + 1], from[at + n * 2], from[at + n * 2 + 1]});
    }
  }
  if (camera && REXCVAR_GET(ht_cover_check)) { Check(small, whole); const std::lock_guard guard(g_casts_lock); g_pictures[id % 16] = small; g_pictures[id % 16].levels[0] = whole; }
  if (!camera && REXCVAR_GET(ht_cover_check)) CheckMap(mirror, map, small);
  (camera ? g_seen_ready : g_ready[mirror][map]).store(&small, std::memory_order_release);
}

// The game's thread.
inline uint32_t g_view = 0, g_kind = 0;  // whose maps are being drawn
inline uint64_t g_asked = 0, g_hidden = 0;
inline bool See(uint8_t* base, uint32_t view) {
  const uint32_t count = REX_LOAD_U32(view + 24), matrices = REX_LOAD_U32(view + 28);
  const uint32_t kind = REX_LOAD_U8(view + 36) ? 1 : 0;
  if (count != (kind ? 2u : 4u) || !matrices) return false;
  g_view = view, g_kind = kind;
  const uint32_t newest = g_newest[kind].load(std::memory_order_relaxed);
  const Set& last = g_sets[kind][newest % 16];
  bool same = last.id == newest && last.count == count;
  for (uint32_t i = 0; same && i < count; ++i)
    for (uint32_t k = 12; k < 15; ++k) same = same && last.maps[i].m[k] == aspect::Read(base, matrices + i * 272 + k * 4);
  if (same && (kind || !std::memcmp(&last.camera, &g_camera, sizeof(Matrix)))) return true;
  Set& set = g_sets[kind][(newest + 1) % 16];
  set.id = 0;
  set.count = count;
  for (uint32_t i = 0; i < count; ++i) for (uint32_t k = 0; k < 16; ++k) set.maps[i].m[k] = aspect::Read(base, matrices + i * 272 + k * 4);
  set.camera = g_camera;
  set.far_plane = g_far_plane;
  std::copy_n(g_eye, 3, set.eye);
  set.id = newest + 1;
  // The maps must go along with the camera by whole points of the 1024 (512) the game knows, or the edges of the shadows crawl.
  if (REXCVAR_GET(ht_shadow_cover_log)) {
    static float worst[2][kMaps]; static uint32_t steps[2] = {};
    for (uint32_t i = 0; last.id == newest && last.count == count && i < count; ++i) for (uint32_t k = 12; k < 14; ++k) {
      if (last.maps[i].m[0] != set.maps[i].m[0]) continue;
      const float by = (set.maps[i].m[k] - last.maps[i].m[k]) * (kind ? 256 : 512);
      worst[kind][i] = std::max(worst[kind][i], std::abs(by - std::round(by)));
    }
    if (++steps[kind] % 600 == 0) {
      REXLOG_INFO("[ht-cover] {} maps, 600 frames, farthest from a whole step: {:.3f} {:.3f} {:.3f} {:.3f}", kind ? "mirror" : "scene", worst[kind][0], worst[kind][1], worst[kind][2], worst[kind][3]);
      std::fill_n(worst[kind], kMaps, 0.0f);
    }
  }
  g_newest[kind].store(newest + 1, std::memory_order_release);
  return true;
}
// Whether the box (its two corners, in the model's space) is hidden from the sun in map `map` of the view last seen.
inline bool Hidden(uint8_t* base, uint32_t map, uint32_t box, uint32_t world) {
  const Small* small = map < kMaps ? g_ready[g_kind][map].load(std::memory_order_acquire) : nullptr;
  const uint32_t newest = g_newest[g_kind].load(std::memory_order_relaxed);
  if (!small || newest - small->id > kOld) return false;  // none, or of long ago
  const Matrix& m = small->matrix;
  const Matrix& now = g_sets[g_kind][newest % 16].maps[map];
  if (now.m[0] != m.m[0] || now.m[5] != m.m[5]) return false;  // another sun, or another track
  float middle[3], half[3], w[12];
  for (uint32_t i = 0; i < 3; ++i) {
    const float a = aspect::Read(base, box + i * 4), b = aspect::Read(base, box + 16 + i * 4);
    middle[i] = (a + b) * 0.5f, half[i] = (b - a) * 0.5f;
  }
  for (uint32_t r = 0; r < 4; ++r) for (uint32_t k = 0; k < 3; ++k) w[r * 3 + k] = aspect::Read(base, world + r * 16 + k * 4);
  float at[3], size[3];
  for (uint32_t k = 0; k < 3; ++k) {
    at[k] = m.m[12 + k], size[k] = 0;
    for (uint32_t i = 0; i < 3; ++i) at[k] += (middle[0] * w[i] + middle[1] * w[3 + i] + middle[2] * w[6 + i] + w[9 + i]) * m.m[i * 4 + k];
    for (uint32_t r = 0; r < 3; ++r) size[k] += std::abs((w[r * 3] * m.m[k] + w[r * 3 + 1] * m.m[4 + k] + w[r * 3 + 2] * m.m[8 + k]) * half[r]);
  }
  // Of what it covers, only what is in today's map counts; all of that must have been in the one we know. Both over -1 to 1.
  const float dx = m.m[12] - now.m[12], dy = m.m[13] - now.m[13];
  const float left = std::max(at[0] - size[0], dx - 1), right = std::min(at[0] + size[0], dx + 1);
  const float low = std::max(at[1] - size[1], dy - 1), high = std::min(at[1] + size[1], dy + 1);
  if (left >= right || low >= high) return false;  // the game knows better
  if (left < -1 || right > 1 || low < -1 || high > 1) return false;
  const int n = int(kCells);
  int x0 = int((left * 0.5f + 0.5f) * n - 0.02f), x1 = std::min(int((right * 0.5f + 0.5f) * n + 0.02f), n - 1);
  int y0 = int((0.5f - high * 0.5f) * n - 0.02f), y1 = std::min(int((0.5f - low * 0.5f) * n + 0.02f), n - 1);
  uint32_t level = 0;
  while (std::max(x1 - x0, y1 - y0) > 8) x0 >>= 1, x1 >>= 1, y0 >>= 1, y1 >>= 1, ++level;
  const float nearest = at[2] - size[2] - 0.0004f + (REXCVAR_GET(ht_shadow_cover_break) ? 0.02f : 0.0f);  // 40 cm in hand
  const auto& cells = small->levels[level];
  for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) if (cells[size_t(y) * (n >> level) + x] >= nearest) return false;
  if (REXCVAR_GET(ht_cover_check)) {
    const std::lock_guard guard(g_casts_lock);
    Casts& casts = g_casts[g_kind][map][newest % 16];
    if (casts.id != newest) casts.id = newest, casts.all.clear();
    // In the map of now: its depth moves along with the camera too.
    casts.all.push_back({{left - dx, low - dy}, {right - dx, high - dy}, at[2] - size[2] + now.m[14] - m.m[14], small->id});
  }
  return true;
}
// A box on the screen: its sides, -1 to 1, and how far its nearest corner is. `world`: the matrix from the box's space, 0 for the
// world's own. `along`: the box and all it is moved over by this, for the shadow it casts.
struct Place { float low[2] = {1e9f, 1e9f}, high[2] = {-1e9f, -1e9f}, nearest = 1e9f; };
inline bool PlaceOf(uint8_t* base, const float* m, uint32_t box, uint32_t world, const float* along, Place& to) {
  float side[2][3], w[12] = {};
  for (uint32_t k = 0; k < 2; ++k) for (uint32_t i = 0; i < 3; ++i) side[k][i] = aspect::Read(base, box + k * 16 + i * 4);
  if (world) for (uint32_t r = 0; r < 4; ++r) for (uint32_t k = 0; k < 3; ++k) w[r * 3 + k] = aspect::Read(base, world + r * 16 + k * 4);
  for (uint32_t corner = 0; corner < (along ? 16u : 8u); ++corner) {
    const float q[3] = {side[corner & 1][0], side[(corner >> 1) & 1][1], side[(corner >> 2) & 1][2]};
    float p[3];
    for (uint32_t i = 0; i < 3; ++i) p[i] = (world ? q[0] * w[i] + q[1] * w[3 + i] + q[2] * w[6 + i] + w[9 + i] : q[i]) + (corner & 8 ? along[i] : 0);
    const float depth = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
    if (!(depth >= 2.0f)) return false;  // beside the camera, or behind it
    to.nearest = std::min(to.nearest, depth);
    for (uint32_t k = 0; k < 2; ++k) {
      const float at = (p[0] * m[k] + p[1] * m[4 + k] + p[2] * m[8 + k] + m[12 + k]) / depth;
      to.low[k] = std::min(to.low[k], at), to.high[k] = std::max(to.high[k], at);
    }
  }
  return true;
}
// Whether all of that place, made larger by `margin` of the screen on each side, has something solid nearer.
// `beside`: more on each side, across and up. `front`: gets how far the nearest of what covers it is.
inline bool Covered(const Small& small, const Place& at, float margin, const float* beside = nullptr, float* front = nullptr) {
  float low[2], high[2];
  for (uint32_t k = 0; k < 2; ++k) {
    const float more = std::max(margin * 2, beside ? beside[k] : 0.0f);
    low[k] = at.low[k] - more, high[k] = at.high[k] + more;
    if ((low[k] < -1 || high[k] > 1)) return false;  // the picture had not all of it
  }
  const int n = int(kCells);
  int x0 = int((low[0] * 0.5f + 0.5f) * n), x1 = std::min(int((high[0] * 0.5f + 0.5f) * n), n - 1);
  int y0 = int((0.5f - high[1] * 0.5f) * n), y1 = std::min(int((0.5f - low[1] * 0.5f) * n), n - 1);
  uint32_t level = 0;
  while (std::max(x1 - x0, y1 - y0) > 8) x0 >>= 1, x1 >>= 1, y0 >>= 1, y1 >>= 1, ++level;
  const float limit = (at.nearest * 0.98f - 1.0f) / small.far_plane;
  const auto& cells = small.levels[level];
  float nearest = 1;
  for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
    const float cell = cells[size_t(y) * (n >> level) + x];
    if (cell >= limit) return false;
    nearest = std::min(nearest, cell);
  }
  if (front) *front = nearest * small.far_plane;
  return true;
}
// The camera has moved since that picture, and what is near slides over what is far: by how much, for this place behind something at `front`.
inline bool Slides(const Small& small, const Place& at, float front, float* beside) {
  const float* m = small.matrix.m;
  const float d[3] = {g_eye[0] - small.eye[0], g_eye[1] - small.eye[1], g_eye[2] - small.eye[2]};
  const float ahead = d[0] * m[3] + d[1] * m[7] + d[2] * m[11];
  if (!(front - ahead > 1 && at.nearest - ahead > 1)) return false;
  const float apart = 1 / (front - ahead) - 1 / std::max(at.nearest - ahead, front - ahead);
  for (uint32_t k = 0; k < 2; ++k) {
    const float across = d[0] * m[k] + d[1] * m[4 + k] + d[2] * m[8 + k];
    beside[k] = 0.03f + std::max(std::abs(at.low[k] * ahead - across), std::abs(at.high[k] * ahead - across)) * apart;
  }
  return true;
}
// What the camera saw a few frames ago, the same for the whole of the picture being made; null when there is none, or it was elsewhere.
inline std::atomic<const Small*> g_before;
// The menus have a camera of their own, which does not come by here: after a race their scenery was looked for in the last camera of the
// track, and the mountains and the house behind went out and came back while the camera turned. There nothing is left out by it.
inline void InMenus() { g_before.store(nullptr, std::memory_order_release); }
// The check (ht_cover_check): what was left out of each picture, looked for in the distances of that very picture when they come.
struct Left { uint32_t id = 0; std::vector<Place> places; Matrix camera; std::vector<std::array<float, 6>> how; };
inline std::array<Left, 16> g_left;
inline std::mutex g_left_lock;
inline void Check(const Small& small, const std::vector<float>& cells) {
  int open = 0;  // the cells it would show in
  const auto deepest = [&](const Place& at) {
    float deep = 0;
    open = 0;
    const int n = int(kCells);
    for (int y = std::max(0, int((0.5f - at.high[1] * 0.5f) * n)); y <= std::min(n - 1, int((0.5f - at.low[1] * 0.5f) * n)); ++y)
      for (int x = std::max(0, int((at.low[0] * 0.5f + 0.5f) * n)); x <= std::min(n - 1, int((at.high[0] * 0.5f + 0.5f) * n)); ++x) {
        const float cell = cells[size_t(y) * n + x];
        deep = std::max(deep, cell);
        open += cell * small.far_plane > at.nearest * 0.98f;
      }
    return deep * small.far_plane;
  };
  const std::lock_guard guard(g_left_lock);
  Left& left = g_left[small.id % 16];
  if (left.id != small.id) return;
  static uint64_t asked = 0, wrong = 0, pictures = 0, with = 0, shadows = 0; static double most = 0;
  uint32_t here = 0;
  for (size_t i = 0; i < left.places.size(); ++i) if (const Place& at = left.places[i]; deepest(at) > at.nearest * 0.98f) {
    ++here, shadows += left.how[i][5] != 0;
    const double part = double(open) / (kCells * kCells);
    static int told = 0;
    if (part > 0.002 && told < 60) { ++told; {
      const auto& h = left.how[i];
      REXLOG_INFO("[ht-cover] seen: {:.3f}% at {:.0f} m, across {:.2f} to {:.2f}, up {:.2f} to {:.2f}; now sees {:.0f} m; same camera {}; before: {:.0f} ms, {:.2f} m away, front {:.0f} m, beside {:.2f} {:.2f}; eye {:.0f} {:.0f} {:.0f}", part * 100, at.nearest, at.low[0], at.high[0], at.low[1], at.high[1], deepest(at), !std::memcmp(&left.camera, &small.matrix, sizeof(Matrix)), h[0], h[1], h[2], h[3], h[4], small.eye[0], small.eye[1], small.eye[2]);
    } }
    most = std::max(most, part);
  }
  asked += left.places.size(), wrong += here, with += here != 0;
  left.id = 0, left.places.clear(), left.how.clear();
  if (++pictures % 300 == 0) { REXLOG_INFO("[ht-cover] check: {} pictures, {} parts left out, {} of them may have been seen ({} by their shadow), in {} pictures, the largest {:.3f}% of the screen", pictures, asked, wrong, shadows, with, most * 100); most = 0; }
}
// Not what is by the boat, which goes behind it and comes out in no time, nor the sky, a dome that comes along at 760 m.
inline bool Unseen(uint8_t* base, uint32_t box, float margin, const float* along = nullptr, uint32_t world = 0) {
  const Small* small = g_before.load(std::memory_order_acquire);
  Place at;
  float front = 0, beside[2];
  if (!small || !PlaceOf(base, small->matrix.m, box, world, along, at) || at.nearest < 15 || at.nearest > 500 || !Covered(*small, at, margin, nullptr, &front) ||
      !Slides(*small, at, front, beside) || !Covered(*small, at, margin, beside)) return false;
  if (REXCVAR_GET(ht_cover_check)) {
    const std::lock_guard guard(g_left_lock);
    const uint32_t id = g_picture.load();
    Left& left = g_left[id % 16];
    if (left.id != id) left.id = id, left.places.clear(), left.how.clear(), left.camera = g_camera;
    if (Place now; PlaceOf(base, g_camera.m, box, world, along, now)) {
      left.places.push_back(now);
      const float d[3] = {g_eye[0] - small->eye[0], g_eye[1] - small->eye[1], g_eye[2] - small->eye[2]};
      left.how.push_back({std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - small->when).count(), std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), front, beside[0], beside[1], along ? 1.0f : 0.0f});
    }
  }
  return true;
}
// Behind something solid; for its shadow, so is all that lies up to 300 m behind it from the sun.
inline bool Behind(uint8_t* base, uint32_t box, bool shadow) {
  if (!REXCVAR_GET(ht_view_cover)) return false;
  if (!shadow) return Unseen(base, box, kMargin);
  const Set& set = g_sets[0][g_newest[0].load(std::memory_order_relaxed) % 16];
  if (!set.count) return false;
  const float x = set.maps[0].m[2], y = set.maps[0].m[6], z = set.maps[0].m[10], length = std::sqrt(x * x + y * y + z * z);
  if (!(length > 0)) return false;
  const float along[3] = {x / length * 300, y / length * 300, z / length * 300};
  if (!Unseen(base, box, kMargin, along)) return false;
  if (REXCVAR_GET(ht_cover_check)) {
    // Its shadow is said to be out of sight: the maps are asked that too.
    const std::lock_guard guard(g_casts_lock);
    const uint32_t id = g_newest[0].load(std::memory_order_relaxed);
    for (uint32_t map = 0; map < kMaps; ++map) {
      const float* m = set.maps[map].m;
      float at[3], size[3];
      for (uint32_t k = 0; k < 3; ++k) {
        at[k] = m[12 + k], size[k] = 0;
        for (uint32_t i = 0; i < 3; ++i) {
          const float a = aspect::Read(base, box + i * 4), b = aspect::Read(base, box + 16 + i * 4);
          at[k] += (a + b) * 0.5f * m[i * 4 + k], size[k] += std::abs((b - a) * 0.5f * m[i * 4 + k]);
        }
      }
      if (std::abs(at[0]) - size[0] >= 1 || std::abs(at[1]) - size[1] >= 1) continue;
      Casts& casts = g_casts[0][map][id % 16];
      if (casts.id != id) casts.id = id, casts.all.clear();
      casts.all.push_back({{at[0] - size[0], at[1] - size[1]}, {at[0] + size[0], at[1] + size[1]}, at[2] - size[2], 0});
    }
  }
  return true;
}
inline uint32_t g_left_out = 0;  // the maps the whole model is hidden in, a bit each
}  // namespace ht::cover

// "Does this model cast into any of the maps?": (view, box, matrix, the object's own factor).
REX_EXTERN(rex_original_sub_82195B28);
REX_HOOK_RAW(sub_82195B28) {
  const uint32_t view = ctx.r3.u32, box = ctx.r4.u32, world = ctx.r5.u32;
  rex_original_sub_82195B28(ctx, base);
  ht::cover::g_left_out = 0;
  ht::cover::g_view = 0;
  if (!REXCVAR_GET(ht_shadow_cover) || !ht::cover::See(base, view)) return;
  const auto note = [&](uint32_t state) { if (!ht::cover::g_kind) ht::cover::Note(base, 9, box, world, state); };
  if (!(ctx.r3.u32 & 0xFF)) return note(1);
  const uint32_t count = ht::cover::g_kind ? 2 : 4;
  for (uint32_t i = 0; i < count; ++i) if (ht::cover::Hidden(base, i, box, world)) ht::cover::g_left_out |= 1u << i;
  if (ht::cover::g_left_out == (1u << count) - 1) ctx.r3.u64 = 0;
  note(ctx.r3.u32 ? 0 : 2);
  if (REXCVAR_GET(ht_shadow_cover_log)) {
    static uint32_t frame = 0, models = 0, whole = 0;
    ++models, whole += !ctx.r3.u32;
    if (const uint32_t now = ht::cover::g_newest[0]; now / 60 != frame / 60) {
      frame = now;
      REXLOG_INFO("[ht-cover] 60 frames: {} models, {} left out whole; {} parts asked, {} left out", models, whole, ht::cover::g_asked, ht::cover::g_hidden);
      models = whole = 0, ht::cover::g_asked = ht::cover::g_hidden = 0;
    }
  }
}
// "Does this part of it cast into this map?": (view, which map, box, matrix, factor).
REX_EXTERN(rex_original_sub_82195C60);
REX_HOOK_RAW(sub_82195C60) {
  const uint32_t view = ctx.r3.u32, map = ctx.r4.u32, box = ctx.r5.u32, world = ctx.r6.u32;
  if (view == ht::cover::g_view && ((ht::cover::g_left_out >> map) & 1)) {
    ++ht::cover::g_asked, ++ht::cover::g_hidden;
    if (!ht::cover::g_kind) ht::cover::Note(base, map, box, world, 2);
    ctx.r3.u64 = 0;
    return;
  }
  rex_original_sub_82195C60(ctx, base);
  if (view != ht::cover::g_view) return;
  if (!(ctx.r3.u32 & 0xFF)) { if (!ht::cover::g_kind) ht::cover::Note(base, map, box, world, 1); return; }
  ++ht::cover::g_asked;
  if (ht::cover::Hidden(base, map, box, world)) ++ht::cover::g_hidden, ctx.r3.u64 = 0;
  if (!ht::cover::g_kind) ht::cover::Note(base, map, box, world, ctx.r3.u32 ? 0 : 2);
}
namespace ht::cover { const Watcher& Watch() { static const Watcher watch{&Match, &Give}; return watch; } }  // for ht_nxr_trace.cpp
// The camera of the next picture: its matrix from the world to the screen, and its far plane.
namespace ht::cover { void Camera(uint8_t* base, uint32_t camera); void Ask(bool on); }  // ht_nxr_trace.cpp
void ht::cover::Camera(uint8_t* base, uint32_t camera) {
  for (uint32_t i = 0; i < 16; ++i) g_camera.m[i] = aspect::Read(base, camera + 176 + i * 4);
  for (uint32_t i = 0; i < 3; ++i) g_eye[i] = aspect::Read(base, camera + 352 + i * 4);
  g_far_plane = aspect::Read(base, camera + 444);
  g_picture = g_newest[0].load(std::memory_order_relaxed) + 1;
  if (static bool watching = false; watching != (REXCVAR_GET(ht_shadow_cover) || REXCVAR_GET(ht_view_cover) || REXCVAR_GET(ht_shadow_cover_log))) Ask(watching = !watching);
  const Small* small = g_seen_ready.load(std::memory_order_acquire);
  if (small) {
    // Of long ago, or the camera has jumped or turned round since: 8 m, 14 degrees.
    const float* m = small->matrix.m;
    float jump = 0, turn = 0, ones = 0, own = 0;
    for (uint32_t i = 0; i < 3; ++i) {
      const float a = m[i * 4 + 3], b = g_camera.m[i * 4 + 3];
      jump += (g_eye[i] - small->eye[i]) * (g_eye[i] - small->eye[i]), turn += a * b, ones += a * a, own += b * b;
    }
    if (small->far_plane <= 0 || std::chrono::steady_clock::now() - small->when > std::chrono::milliseconds(90) || jump > 64 || turn < 0.97f * std::sqrt(ones * own)) small = nullptr;
  }
  g_before.store(small, std::memory_order_release);
}
