#pragma once

// Small functions of the game's own thread, computed natively. On the ROG Ally that thread is what holds the 120 FPS back,
// and these few were over a quarter of its time: recompiled, a sum of two floats goes through big endian memory, the
// guest's registers and doubles. The operations, their order and their rounding are the game's, so the results are the same
// to the bit.
//   sub_823FE658(out, point, matrix)       a point through a matrix
//   sub_823FE8A0(out, a, b)                a matrix times another
//   sub_82195908(box, matrix, out, radius) a box's bounding sphere
//   sub_821EC548(state, change; time)      one step of a rigid body
//   sub_8218A978(sea)                      the waves the boats float on, at the current time
//   sub_8218AB20(sea)                      their heights to the control points of the surface
// ht_native_math=false runs the game's own. ht_native_math_verify runs both and compares every byte they give;
// ht_native_math_verify_break spoils one bit of ours, to show that the comparison sees it.

#include <smmintrin.h>

#include "ht_water.h"

REXCVAR_DEFINE_BOOL(ht_native_math, true, "Hydro Thunder", "Compute the game's busiest small functions natively instead of in recompiled code");
REXCVAR_DEFINE_BOOL(ht_native_math_verify, false, "Hydro Thunder", "Run the game's own code of them too and compare the results");
REXCVAR_DEFINE_BOOL(ht_native_math_verify_break, false, "Hydro Thunder", "Spoil the result that ht_native_math_verify compares");

REX_EXTERN(rex_original_sub_823FE658);
REX_EXTERN(rex_original_sub_823FE8A0);
REX_EXTERN(rex_original_sub_82195908);
REX_EXTERN(rex_original_sub_821EC548);
REX_EXTERN(rex_original_sub_8218A978);
REX_EXTERN(rex_original_sub_8218AB20);

namespace ht::math {
using water::At;
using water::F32;
using water::U32;

// Read once: these run tens of thousands of times a frame.
inline bool On() { static const bool on = REXCVAR_GET(ht_native_math); return on; }
inline bool Checking() { static const bool on = REXCVAR_GET(ht_native_math_verify); return on; }

inline __m128i Order() { return _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3); }
inline __m128 Row(uint8_t* base, uint32_t a) {
  return _mm_castsi128_ps(_mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(At(base, a))), Order()));
}
inline void Put(uint8_t* base, uint32_t a, __m128 v) {
  _mm_storeu_si128(reinterpret_cast<__m128i*>(At(base, a)), _mm_shuffle_epi8(_mm_castps_si128(v), Order()));
}
inline void PutF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
template <int K> inline __m128 All(__m128 v) { return _mm_shuffle_ps(v, v, _MM_SHUFFLE(K, K, K, K)); }

// The caller has the guest's vector mode on (denormals are zero).
inline __m128 Point(uint8_t* base, uint32_t point, uint32_t matrix) {
  uint32_t w[3];
  std::memcpy(w, At(base, point), 12);  // the fourth word may not be there
  const __m128 p = _mm_castsi128_ps(_mm_shuffle_epi8(_mm_set_epi32(0, int(w[2]), int(w[1]), int(w[0])), Order()));
  __m128 sum = _mm_add_ps(_mm_mul_ps(Row(base, matrix + 32), All<2>(p)), Row(base, matrix + 48));
  sum = _mm_add_ps(_mm_mul_ps(All<1>(p), Row(base, matrix + 16)), sum);
  return _mm_add_ps(_mm_mul_ps(All<0>(p), Row(base, matrix)), sum);
}

struct Matrix { __m128 row[4]; };
inline Matrix Product(uint8_t* base, uint32_t a, uint32_t b) {
  const __m128 m[4] = {Row(base, b), Row(base, b + 16), Row(base, b + 32), Row(base, b + 48)};
  Matrix out;
  for (int i = 0; i < 4; ++i) {
    const __m128 r = Row(base, a + i * 16);
    __m128 sum = _mm_add_ps(_mm_mul_ps(All<1>(r), m[1]), _mm_mul_ps(All<0>(r), m[0]));
    sum = _mm_add_ps(_mm_mul_ps(All<2>(r), m[2]), sum);
    out.row[i] = _mm_add_ps(_mm_mul_ps(All<3>(r), m[3]), sum);
  }
  return out;
}

inline float FusedAdd(float a, float b, float c) { return float(double(a) * double(b) + double(c)); }  // as water::MulAdd

struct Sphere { alignas(16) float centre[4]; float radius; };
inline Sphere Bound(PPCContext& ctx, uint8_t* base, uint32_t box, uint32_t matrix) {
  alignas(16) float a[4], b[4];
  ctx.fpscr.enableFlushMode();
  _mm_store_ps(a, Point(base, box, matrix));
  _mm_store_ps(b, Point(base, box + 16, matrix));
  ctx.fpscr.disableFlushMode();
  const float half = F32(base, water::kConstants + 4);
  const float x = b[0] - a[0], y = b[1] - a[1], z = b[2] - a[2];
  Sphere s;
  s.centre[0] = (b[0] + a[0]) * half;
  s.centre[1] = (a[1] + b[1]) * half;
  s.centre[2] = (a[2] + b[2]) * half;
  s.centre[3] = b[3];
  s.radius = std::sqrt(FusedAdd(x, x, FusedAdd(z, z, y * y))) * half;
  return s;
}

inline constexpr uint32_t kBody[] = {0, 4, 8, 32, 36, 40, 16, 20, 24, 28};
struct Body { float value[10]; };  // in the order of kBody
inline Body Step(uint8_t* base, uint32_t state, uint32_t change, double time) {
  float s[10], d[10];
  for (int i = 0; i < 10; ++i) s[i] = F32(base, state + kBody[i]), d[i] = F32(base, change + kBody[i]);
  Body out;
  for (int i = 0; i < 6; ++i) out.value[i] = s[i] + float(double(d[i]) * time);
  // The rotation, by the shorter way around.
  float along = FusedAdd(s[6], d[6], d[8] * s[8]);
  along = FusedAdd(d[9], s[9], along);
  along = FusedAdd(s[7], d[7], along);
  const float sign = F32(base, water::kConstants + (along >= F32(base, 0x820D0000u + 15240) ? 256 : 260));
  const double by = sign >= 0.0f ? time : -time;
  for (int i = 6; i < 10; ++i) out.value[i] = s[i] + float(double(d[i]) * by);
  return out;
}

// One patch of the surface: its 16 control points from 12 heights around it.
inline void Patch(uint8_t* base, const float* p, float k, uint32_t to) {
  const float a = (p[4] - p[3]) * k, b = (p[11] - p[1]) * k, c = (p[0] - p[6]) * k, d = (p[5] - p[2]) * k;
  const float e = (p[3] - p[7]) * k, f = (p[1] - p[8]) * k, g = (p[10] - p[2]) * k, h = (p[0] - p[9]) * k;
  const float p0b = p[0] - b, p1d = p[1] - d, p2f = p[2] + f, p3h = p[3] + h;
  Put(base, to, _mm_loadu_ps(p));
  Put(base, to + 16, _mm_setr_ps(p0b, p[1] + c, p1d, p2f));
  Put(base, to + 32, _mm_setr_ps(p[2] + e, p[3] - g, p3h, p[0] - a));
  Put(base, to + 48, _mm_setr_ps(p0b - a, p1d + c, p2f + e, p3h - g));
}
struct Surface { uint32_t side, places, heights, to; };
inline Surface SurfaceOf(uint8_t* base, uint32_t sea) {
  const uint32_t which = sea + U32(base, sea + 164) * 16;
  return {U32(base, sea + 112), U32(base, sea + 160), U32(base, which + 184), U32(base, which + 188)};
}
inline void Patches(uint8_t* base, const Surface& s) {
  const float sixth = F32(base, water::kConstants + 248);
  uint32_t places = s.places, to = s.to;
  for (uint32_t left = s.side * s.side; left; --left, places += 48, to += 64) {
    float p[12];
    for (int i = 0; i < 12; ++i) p[i] = F32(base, s.heights + U32(base, places + i * 4) * 4);
    Patch(base, p, sixth, to);
  }
}

// Ours was computed first and kept; the game's is in memory now.
inline void Compare(int which, const void* ours, const void* game, size_t bytes) {
  static constexpr const char* kNames[] = {"point", "matrix", "sphere", "body", "waves", "surface"};
  static std::atomic<uint64_t> runs[6], different[6];
  std::vector<uint8_t> mine(static_cast<const uint8_t*>(ours), static_cast<const uint8_t*>(ours) + bytes);
  if (REXCVAR_GET(ht_native_math_verify_break)) mine[bytes / 2] ^= 1;
  const bool wrong = std::memcmp(mine.data(), game, bytes) != 0;
  if (wrong) ++different[which];
  const uint64_t run = ++runs[which];
  if (run % (which < 4 ? 1000000 : 600) == 1 || (wrong && different[which] <= 5))
    REXLOG_WARN("[ht-math] {}: compared={} different={}", kNames[which], run, different[which].load());
}
}  // namespace ht::math

REX_HOOK_RAW(sub_823FE658) {
  using namespace ht::math;
  if (!On()) return rex_original_sub_823FE658(ctx, base);
  ctx.fpscr.enableFlushMode();
  const uint32_t to = ctx.r3.u32;
  const __m128 v = Point(base, ctx.r4.u32, ctx.r5.u32);
  if (Checking()) {
    alignas(16) uint8_t ours[16];
    _mm_store_si128(reinterpret_cast<__m128i*>(ours), _mm_shuffle_epi8(_mm_castps_si128(v), Order()));
    rex_original_sub_823FE658(ctx, base);
    return Compare(0, ours, At(base, to), 16);
  }
  Put(base, to, v);
}

REX_HOOK_RAW(sub_823FE8A0) {
  using namespace ht::math;
  if (!On()) return rex_original_sub_823FE8A0(ctx, base);
  ctx.fpscr.enableFlushMode();
  const uint32_t to = ctx.r3.u32;
  const Matrix m = Product(base, ctx.r4.u32, ctx.r5.u32);
  if (Checking()) {
    alignas(16) uint8_t ours[64];
    for (int i = 0; i < 4; ++i) _mm_store_si128(reinterpret_cast<__m128i*>(ours + i * 16), _mm_shuffle_epi8(_mm_castps_si128(m.row[i]), Order()));
    rex_original_sub_823FE8A0(ctx, base);
    return Compare(1, ours, At(base, to), 64);
  }
  for (int i = 0; i < 4; ++i) Put(base, to + i * 16, m.row[i]);
}

REX_HOOK_RAW(sub_82195908) {
  using namespace ht::math;
  if (!On()) return rex_original_sub_82195908(ctx, base);
  const uint32_t to = ctx.r5.u32, radius = ctx.r6.u32;
  const Sphere s = Bound(ctx, base, ctx.r3.u32, ctx.r4.u32);
  if (Checking()) {
    rex_original_sub_82195908(ctx, base);
    float game[5];
    for (int i = 0; i < 4; ++i) game[i] = F32(base, to + i * 4);
    game[4] = F32(base, radius);
    return Compare(2, &s, game, 20);
  }
  Put(base, to, _mm_load_ps(s.centre));
  PutF(base, radius, s.radius);
}

REX_HOOK_RAW(sub_821EC548) {
  using namespace ht::math;
  if (!On()) return rex_original_sub_821EC548(ctx, base);
  ctx.fpscr.disableFlushMode();
  const uint32_t state = ctx.r3.u32;
  const Body body = Step(base, state, ctx.r4.u32, ctx.f1.f64);
  if (Checking()) {
    rex_original_sub_821EC548(ctx, base);
    Body game;
    for (int i = 0; i < 10; ++i) game.value[i] = F32(base, state + kBody[i]);
    return Compare(3, &body, &game, sizeof(game));
  }
  for (int i = 0; i < 10; ++i) PutF(base, state + kBody[i], body.value[i]);
}

REX_HOOK_RAW(sub_8218A978) {
  using namespace ht::math;
  const uint32_t sea = ctx.r3.u32;
  if (!On()) return rex_original_sub_8218A978(ctx, base);
  ctx.fpscr.disableFlushMode();
  const int side = int(U32(base, sea + 112));
  const ht::water::Waves waves{U32(base, sea + 144), U32(base, sea + 148), U32(base, U32(base, sea + 152) + 4) + 4,
                               U32(base, U32(base, sea + 156) + 4) + 4, sea + 136, side};
  const bool ours = ht::water::Animate(ctx, base, waves);
  ctx.r3.u64 = sea;
  if (!ours) {
    static std::atomic<bool> said;
    if (!said.exchange(true)) REXLOG_WARN("[ht-math] waves left to the game, side={}", side);
    return rex_original_sub_8218A978(ctx, base);
  }
  if (Checking()) {
    ht::water::Ranges outputs{{waves.edge, uint32_t(side) * 8}};
    for (int row = 0; row < side; ++row) outputs.emplace_back(U32(base, waves.rows + row * 4) + 4, side * 4);
    const auto mine = ht::water::Copy(base, outputs);
    rex_original_sub_8218A978(ctx, base);
    const auto game = ht::water::Copy(base, outputs);
    Compare(4, mine.data(), game.data(), game.size());
  }
}

REX_HOOK_RAW(sub_8218AB20) {
  using namespace ht::math;
  if (!On()) return rex_original_sub_8218AB20(ctx, base);
  ctx.fpscr.disableFlushMode();
  const Surface surface = SurfaceOf(base, ctx.r3.u32);
  if (int32_t(surface.side) <= 0) return;
  Patches(base, surface);
  if (Checking()) {
    const ht::water::Ranges outputs{{surface.to, surface.side * surface.side * 64}};
    const auto mine = ht::water::Copy(base, outputs);
    rex_original_sub_8218AB20(ctx, base);
    const auto game = ht::water::Copy(base, outputs);
    Compare(5, mine.data(), game.data(), game.size());
  }
}
