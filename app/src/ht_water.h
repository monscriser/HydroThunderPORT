#pragma once

// The water's waves, computed natively. Every frame the game animates a 128x128 wave spectrum, takes it through an inverse
// Fourier transform and makes a relief map with its mipmaps of it, all on the thread that records its draws: recompiled,
// each value goes through the guest's registers and big endian memory, and that was over a third of the thread's time.
// These are the same operations in the same order and precision on whole arrays, so the results are the same to the bit.
//   sub_821D4230(data, sizes)  the transform (a 3D one, in place, of complex floats)
//   sub_821D3CF0(water)        the spectrum at the current time
//   sub_821D37B0(water)        one frame of it all, with the upload to the texture
// ht_native_water=false runs the game's own. ht_native_water_verify runs both and compares every byte they write;
// ht_native_water_verify_break spoils one bit of the reference, to show that the comparison sees it.

#include <emmintrin.h>
#include <tmmintrin.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "hydrothunder_pch.h"

REXCVAR_DEFINE_BOOL(ht_native_water, true, "Hydro Thunder", "Compute the water's waves natively instead of in recompiled code");
REXCVAR_DEFINE_BOOL(ht_native_water_verify, false, "Hydro Thunder", "Run the game's own water code too and compare the results");
REXCVAR_DEFINE_BOOL(ht_native_water_verify_break, false, "Hydro Thunder", "Spoil the reference of ht_native_water_verify");

REX_EXTERN(rex_original_sub_821D4230);
REX_EXTERN(rex_original_sub_821D3CF0);
REX_EXTERN(rex_original_sub_821D37B0);

namespace ht::water {

constexpr uint32_t kConstants = 0x820D0000u + 26352;  // the game's table of constants
constexpr int kSide = 128;

inline uint32_t U32(uint8_t* base, uint32_t a) { return REX_LOAD_U32(a); }
inline float F32(uint8_t* base, uint32_t a) { uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline double F64(uint8_t* base, uint32_t a) { uint64_t v = REX_LOAD_U64(a); double f; std::memcpy(&f, &v, 8); return f; }
inline uint8_t* At(uint8_t* base, uint32_t a) { return REX_RAW_ADDR(a); }

// Big endian words to the host's, or back. The count is a multiple of 4.
inline void Swap(void* to, const void* from, size_t words) {
  const __m128i order = _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3);
  for (size_t i = 0; i < words; i += 4)
    _mm_storeu_si128(reinterpret_cast<__m128i*>(static_cast<uint32_t*>(to) + i),
                     _mm_shuffle_epi8(_mm_loadu_si128(reinterpret_cast<const __m128i*>(static_cast<const uint32_t*>(from) + i)), order));
}

// The guest's fused multiply-adds of floats: rounded once to double and then to float. The product of two floats is exact
// in a double, so a double's add after it is that first rounding.
inline __m128 MulAdd(__m128 a, __m128 b, __m128 c) {
  __m128 low = _mm_cvtpd_ps(_mm_add_pd(_mm_mul_pd(_mm_cvtps_pd(a), _mm_cvtps_pd(b)), _mm_cvtps_pd(c)));
  __m128 high = _mm_cvtpd_ps(_mm_add_pd(_mm_mul_pd(_mm_cvtps_pd(_mm_movehl_ps(a, a)), _mm_cvtps_pd(_mm_movehl_ps(b, b))),
                                        _mm_cvtps_pd(_mm_movehl_ps(c, c))));
  return _mm_movelh_ps(low, high);
}

// Two butterflies: p, q = p + w * q, p - w * q, with q's products as the game rounds them.
inline void Butterflies(__m128& p, __m128& q, __m128 wr, __m128 wi) {
  const __m128 real_sign = _mm_castsi128_ps(_mm_set_epi32(0, int(0x80000000), 0, int(0x80000000)));
  __m128 cross = _mm_xor_ps(_mm_mul_ps(wi, _mm_shuffle_ps(q, q, _MM_SHUFFLE(2, 3, 0, 1))), real_sign);
  __m128 t = MulAdd(wr, q, cross);
  q = _mm_sub_ps(p, t);
  p = _mm_add_ps(p, t);
}

struct Twiddles { std::vector<float> re, im; };  // each value twice, for the two halves of a complex

// The factors of a stage of 2 * half points, by the game's own recurrence and its own sine.
inline const Twiddles& StageTwiddles(PPCContext& ctx, uint8_t* base, uint32_t half) {
  thread_local Twiddles stages[17];
  Twiddles& t = stages[__builtin_ctz(half)];
  if (!t.re.empty()) return t;
  const double one = F64(base, kConstants + 208);
  const double theta = F64(base, kConstants + 184) / double(half * 2);
  ctx.f1.f64 = theta * F64(base, kConstants + 192);
  sub_826A5400(ctx, base);
  const double sine = ctx.f1.f64;
  const double wpr = sine * sine * F64(base, kConstants + 200);
  ctx.f1.f64 = theta;
  sub_826A5400(ctx, base);
  ctx.fpscr.disableFlushMode();
  const double wpi = ctx.f1.f64, wpr1 = wpr + one;
  double wr = one, wi = F64(base, kConstants + 136);
  for (uint32_t i = 0; i < half; ++i) {
    t.re.insert(t.re.end(), 2, float(wr));
    t.im.insert(t.im.end(), 2, float(wi));
    double a = wi * wpi, b = wpi * wr;
    a = std::fma(wr, wpr, -a);
    wi = std::fma(wpr1, wi, b);
    wr = a + wr;
  }
  return t;
}

// False, with nothing written, for sizes that aren't powers of two or don't fit: the game's own code takes them.
inline bool Transform(PPCContext& ctx, uint8_t* base, uint32_t data, uint32_t sizes) {
  uint32_t n[3];
  uint64_t total = 1;
  for (int i = 0; i < 3; ++i) {
    n[i] = U32(base, sizes + 4 + 4 * i);
    if (!n[i] || n[i] > 65536 || (n[i] & (n[i] - 1))) return false;
    total *= n[i];
  }
  if (total < 2 || total > 65536) return false;
  alignas(16) thread_local float d[65536 * 2];
  const uint32_t count = uint32_t(total) * 2;
  uint8_t* memory = At(base, data + 4);
  Swap(d, memory, count);
  for (uint32_t dimension = 3, ip1 = 2; dimension--;) {
    const uint32_t ip2 = ip1 * n[dimension];
    for (uint32_t i = 0, reversed = 0; i < ip2; i += ip1) {
      if (i < reversed)
        for (uint32_t block = 0; block < count; block += ip2)
          for (uint32_t k = 0; k < ip1; ++k) std::swap(d[block + i + k], d[block + reversed + k]);
      uint32_t bit = ip2 >> 1;
      while (bit >= ip1 && reversed >= bit) reversed -= bit, bit >>= 1;
      reversed += bit;
    }
    for (uint32_t half = ip1; half < ip2; half *= 2) {
      const Twiddles& w = StageTwiddles(ctx, base, half / ip1);
      for (uint32_t block = 0; block < count; block += half * 2) {
        float *p = d + block, *q = p + half;
        if (ip1 == 2 && half >= 4) {
          for (uint32_t i = 0; i < half; i += 4) {
            __m128 a = _mm_load_ps(p + i), b = _mm_load_ps(q + i);
            Butterflies(a, b, _mm_loadu_ps(&w.re[i]), _mm_loadu_ps(&w.im[i]));
            _mm_store_ps(p + i, a), _mm_store_ps(q + i, b);
          }
          continue;
        }
        for (uint32_t k = 0; k < half; k += ip1) {
          const __m128 wr = _mm_set1_ps(w.re[k / ip1 * 2]), wi = _mm_set1_ps(w.im[k / ip1 * 2]);
          uint32_t i = k;
          for (; i + 4 <= k + ip1; i += 4) {
            __m128 a = _mm_load_ps(p + i), b = _mm_load_ps(q + i);
            Butterflies(a, b, wr, wi);
            _mm_store_ps(p + i, a), _mm_store_ps(q + i, b);
          }
          if (i < k + ip1) {
            __m128 a = _mm_loadl_pi(_mm_setzero_ps(), reinterpret_cast<__m64*>(p + i)), b = _mm_loadl_pi(_mm_setzero_ps(), reinterpret_cast<__m64*>(q + i));
            Butterflies(a, b, wr, wi);
            _mm_storel_pi(reinterpret_cast<__m64*>(p + i), a), _mm_storel_pi(reinterpret_cast<__m64*>(q + i), b);
          }
        }
      }
    }
    ip1 = ip2;
  }
  Swap(memory, d, count);
  return true;
}

// A spectrum at a point in time: each wave's phase, its cosine and sine by the game's polynomials, times the wave. The game
// has the same code for the waves drawn (Spectrum) and for the ones the boats float on (sub_8218A978).
struct Waves { uint32_t speeds, waves, rows, edge, time; int side; };
inline bool Animate(PPCContext& ctx, uint8_t* base, const Waves& at) {
  constexpr int kMost = kSide / 2;
  const int kHalf = at.side / 2, bytes = kHalf * 4;
  if (at.side < 8 || at.side > kSide || at.side % 8) return false;
  alignas(16) float speed[kMost], wave[kMost * 2], x[4][kMost], cosine[kMost], sine[kMost], out[kMost * 2], cos_k[4], sin_k[4];
  const __m128 half_turn = _mm_set1_ps(F32(base, kConstants + 288)), to_turns = _mm_set1_ps(F32(base, kConstants + 292));
  const __m128 turn = _mm_set1_ps(F32(base, kConstants + 180)), one = _mm_set1_ps(F32(base, kConstants + 12));
  const __m128 zero_point = _mm_set1_ps(F32(base, 0x820D0000u + 15240));
  const __m128 sign_mask = _mm_set1_ps(-0.0f);
  const bool flip_positive = !(F32(base, kConstants + 256) >= 0), flip_negative = !(F32(base, kConstants + 260) >= 0);
  const __m128 flip[2] = {flip_positive ? sign_mask : _mm_setzero_ps(), flip_negative ? sign_mask : _mm_setzero_ps()};
  const __m128d time = _mm_set1_pd(F64(base, at.time));
  Swap(cos_k, At(base, 0x820D0000u - 27088), 4);
  Swap(sin_k, At(base, 0x820D0000u - 27104), 4);
  uint32_t speeds = at.speeds, waves = at.waves, edge = at.edge;
  const uint32_t rows = at.rows, edge_value = REX_LOAD_U32(0x820D0000u + 15240);
  for (int row = 0; row < at.side; ++row, speeds += bytes, waves += bytes * 2, edge += 8) {
    Swap(speed, At(base, speeds), kHalf);
    Swap(wave, At(base, waves), kHalf * 2);
    for (int i = 0; i < kHalf; i += 4) {
      const __m128 v = _mm_load_ps(speed + i);
      const __m128 phase = _mm_add_ps(_mm_movelh_ps(_mm_cvtpd_ps(_mm_mul_pd(_mm_cvtps_pd(v), time)),
                                                    _mm_cvtpd_ps(_mm_mul_pd(_mm_cvtps_pd(_mm_movehl_ps(v, v)), time))), half_turn);
      const __m128 size = _mm_andnot_ps(sign_mask, phase), turns = _mm_mul_ps(size, to_turns);
      if (_mm_movemask_ps(_mm_cmplt_ps(turns, _mm_set1_ps(2147483520.0f))) != 15) return false;  // also a NaN
      const __m128 whole = _mm_cvtepi32_ps(_mm_cvttps_epi32(turns));
      // |phase| - whole * turn, rounded as the guest does, less the half turn that was added
      __m128 rest = _mm_sub_ps(MulAdd(_mm_xor_ps(whole, sign_mask), turn, size), half_turn);
      const __m128 negative = _mm_cmplt_ps(phase, zero_point);
      rest = _mm_xor_ps(rest, _mm_or_ps(_mm_and_ps(negative, flip[1]), _mm_andnot_ps(negative, flip[0])));
      const __m128 square = _mm_mul_ps(rest, rest);
      _mm_store_ps(x[0] + i, one);
      _mm_store_ps(x[1] + i, rest);
      _mm_store_ps(x[2] + i, square);
      _mm_store_ps(x[3] + i, _mm_mul_ps(square, rest));
    }
    ctx.fpscr.enableFlushModeUnconditional();
    for (int i = 0; i < kHalf; i += 4) {
      __m128 p[4], c[4], s[4];
      for (int k = 0; k < 4; ++k) {
        p[k] = _mm_load_ps(x[k] + i), p[k] = _mm_mul_ps(p[k], p[k]);
        c[k] = _mm_mul_ps(p[k], _mm_set1_ps(cos_k[k]));
      }
      for (int k = 0; k < 4; ++k) s[k] = _mm_mul_ps(_mm_mul_ps(p[k], _mm_load_ps(x[1] + i)), _mm_set1_ps(sin_k[k]));
      _mm_store_ps(cosine + i, _mm_add_ps(_mm_add_ps(c[3], c[2]), _mm_add_ps(c[1], c[0])));
      _mm_store_ps(sine + i, _mm_add_ps(_mm_add_ps(s[3], s[2]), _mm_add_ps(s[1], s[0])));
    }
    ctx.fpscr.disableFlushModeUnconditional();
    for (int i = 0; i < kHalf; i += 4) {
      const __m128 low = _mm_load_ps(wave + i * 2), high = _mm_load_ps(wave + i * 2 + 4);
      const __m128 re = _mm_shuffle_ps(low, high, _MM_SHUFFLE(2, 0, 2, 0)), im = _mm_shuffle_ps(low, high, _MM_SHUFFLE(3, 1, 3, 1));
      const __m128 c = _mm_load_ps(cosine + i), s = _mm_load_ps(sine + i);
      const __m128 a = MulAdd(re, c, _mm_xor_ps(_mm_mul_ps(im, s), sign_mask)), b = MulAdd(re, s, _mm_mul_ps(im, c));
      _mm_store_ps(out + i * 2, _mm_unpacklo_ps(a, b));
      _mm_store_ps(out + i * 2 + 4, _mm_unpackhi_ps(a, b));
    }
    Swap(At(base, U32(base, rows + row * 4) + 4), out, kHalf * 2);
    REX_STORE_U32(edge, edge_value);
    REX_STORE_U32(edge + 4, edge_value);
  }
  return true;
}

inline bool Spectrum(PPCContext& ctx, uint8_t* base, uint32_t water) {
  return Animate(ctx, base, {U32(base, water + 68), U32(base, water + 72), U32(base, U32(base, water + 76) + 4) + 4,
                             U32(base, U32(base, water + 80) + 4) + 4, water + 96, kSide});
}

inline __m128i ToInt(__m128 v) {  // the guest's conversion: too large gives the largest
  const __m128 large = _mm_cmpge_ps(v, _mm_set1_ps(2147483648.0f));
  return _mm_xor_si128(_mm_cvtps_epi32(v), _mm_castps_si128(large));
}

// The transform's result to heights: scaled, every other one negated.
inline void Heights(uint8_t* base, uint32_t water, float* heights) {
  const uint32_t rows = U32(base, U32(base, water + 76) + 4) + 4;
  const float scale = F32(base, water + 48), flip = F32(base, kConstants + 8);
  float sign = F32(base, kConstants + 12);
  for (int row = 0; row < kSide; ++row, sign *= flip) {
    float* h = heights + row * kSide;
    Swap(h, At(base, U32(base, rows + row * 4) + 4), kSide);
    for (int i = 0; i < kSide; ++i, sign *= flip) h[i] = scale * h[i] * sign;
  }
  Swap(At(base, U32(base, water + 84)), heights, kSide * kSide);
}

// The relief map: the slopes to the next texel across and down, as signed bytes, and its mipmaps 1 to 7.
inline void Slopes(uint8_t* base, uint32_t map, const float* heights) {
  const __m128 scale = _mm_set1_ps(F32(base, kConstants + 616));
  alignas(16) float next[kSide];
  for (int row = 0; row < kSide; ++row) {
    const float *h = heights + row * kSide, *below = heights + (row + 1) % kSide * kSide;
    std::memcpy(next, h + 1, sizeof(float) * (kSide - 1));
    next[kSide - 1] = h[0];
    __m128i* out = reinterpret_cast<__m128i*>(At(base, map + row * kSide * 2));
    for (int i = 0; i < kSide; i += 8) {
      __m128i across[2], down[2];
      for (int k = 0; k < 2; ++k) {
        const __m128 v = _mm_loadu_ps(h + i + k * 4);
        across[k] = ToInt(_mm_mul_ps(_mm_sub_ps(_mm_load_ps(next + i + k * 4), v), scale));
        down[k] = ToInt(_mm_mul_ps(_mm_sub_ps(_mm_loadu_ps(below + i + k * 4), v), scale));
      }
      const __m128i byte = _mm_set1_epi32(255);
      const __m128i low = _mm_or_si128(_mm_and_si128(across[0], byte), _mm_slli_epi32(_mm_and_si128(down[0], byte), 8));
      const __m128i high = _mm_or_si128(_mm_and_si128(across[1], byte), _mm_slli_epi32(_mm_and_si128(down[1], byte), 8));
      // both fit 16 bits: sign them first, as the packing saturates
      _mm_storeu_si128(out++, _mm_packs_epi32(_mm_srai_epi32(_mm_slli_epi32(low, 16), 16), _mm_srai_epi32(_mm_slli_epi32(high, 16), 16)));
    }
  }
}

inline void Mipmap(const int8_t* from, int8_t* to, int side) {
  for (int y = 0; y < side; ++y, from += side * 8) {
    const int8_t* below = from + side * 4;
    for (int x = 0; x < side; ++x)
      for (int c = 0; c < 2; ++c) *to++ = int8_t((below[x * 4 + c + 2] + from[x * 4 + c + 2] + below[x * 4 + c] + from[x * 4 + c]) / 4);
  }
}

inline void Frame(PPCContext& ctx, uint8_t* base, uint32_t water) {
  const uint32_t stack = ctx.r1.u32, frame = stack - 144;
  const uint64_t link = ctx.lr;
  REX_STORE_U32(frame, stack);
  ctx.r1.u32 = frame;
  REX_STORE_U32(water + 64, uint32_t((int32_t(U32(base, water + 64)) + 1) % 2));
  if (std::memcmp(At(base, water), At(base, water + 28), 28)) {
    std::memcpy(At(base, water + 28), At(base, water), 28);
    ctx.r3.u64 = water;
    sub_821D3AC0(ctx, base);
  }
  ctx.r3.u64 = water;
  sub_821D3CF0(ctx, base);
  ctx.r3.u64 = U32(base, water + 76);
  ctx.r4.u64 = U32(base, water + 80);
  ctx.r5.s64 = ctx.r6.s64 = kSide;
  sub_821D44F8(ctx, base);
  ctx.fpscr.disableFlushMode();

  alignas(16) thread_local float heights[kSide * kSide];
  Heights(base, water, heights);
  const uint32_t maps = U32(base, water + 88), map = U32(base, maps);
  Slopes(base, map, heights);

  const uint32_t texture = U32(base, water + (U32(base, water + 64) + 14) * 4);
  ctx.r3.u64 = texture;
  ctx.r4.s64 = ctx.r5.s64 = 0;
  ctx.r6.u64 = frame + 80;
  REX_CALL_INDIRECT_FUNC(U32(base, U32(base, texture) + 8));  // lock
  for (uint32_t row = 0, to = ctx.r3.u32, pitch = U32(base, frame + 80); row < kSide; ++row, to += pitch)
    std::memcpy(At(base, to), At(base, map + row * kSide * 2), kSide * 2);
  ctx.r3.u64 = texture;
  ctx.r4.s64 = 0;
  REX_CALL_INDIRECT_FUNC(U32(base, U32(base, texture) + 12));  // unlock
  for (uint32_t level = 1; level < 8; ++level) {
    Mipmap(reinterpret_cast<int8_t*>(At(base, U32(base, maps + level * 4 - 4))), reinterpret_cast<int8_t*>(At(base, U32(base, maps + level * 4))),
           kSide >> level);
    ctx.r3.u64 = water;
    ctx.r4.u64 = level;
    ctx.r5.u64 = U32(base, water + (U32(base, water + 64) + 14) * 4);
    sub_821D3E50(ctx, base);
  }
  ctx.r1.u32 = stack;
  ctx.lr = link;
}

using Ranges = std::vector<std::pair<uint32_t, uint32_t>>;  // address, bytes

inline std::vector<uint8_t> Copy(uint8_t* base, const Ranges& ranges) {
  std::vector<uint8_t> bytes;
  for (auto [address, size] : ranges) bytes.insert(bytes.end(), At(base, address), At(base, address) + size);
  return bytes;
}

// Runs the game's code, then puts back what it read and changed and runs ours: both have to leave the same bytes. Another
// thread moves the water's clock on: when `shared` changed meanwhile, the two had different inputs and it doesn't count.
template <typename Game, typename Ours>
inline void Verify(const char* name, uint8_t* base, const Ranges& inputs, const Ranges& outputs, const Ranges& shared, Game game, Ours ours) {
  static std::atomic<uint64_t> runs, moved, bytes, different;
  const std::vector<uint8_t> state = Copy(base, shared);
  const std::vector<uint8_t> before = Copy(base, inputs);
  game();
  std::vector<uint8_t> reference = Copy(base, outputs);
  if (REXCVAR_GET(ht_native_water_verify_break)) reference[reference.size() / 2] ^= 1;
  size_t at = 0;
  for (auto [address, size] : inputs) std::memcpy(At(base, address), before.data() + at, size), at += size;
  ours();
  const std::vector<uint8_t> result = Copy(base, outputs);
  if (state != Copy(base, shared)) return void(++moved);
  uint64_t wrong = 0;
  for (size_t i = 0; i < result.size(); ++i) wrong += result[i] != reference[i];
  bytes += result.size();
  different += wrong;
  if (runs++ % 600 == 0 || (wrong && different < 100000))
    REXLOG_WARN("[ht-water] {}: compared={} inputs_moved={} bytes={} different={}", name, runs.load(), moved.load(), bytes.load(), different.load());
}

}  // namespace ht::water

REX_HOOK_RAW(sub_821D4230) {
  using namespace ht::water;
  const uint32_t data = ctx.r3.u32, sizes = ctx.r4.u32;
  if (!REXCVAR_GET(ht_native_water)) return rex_original_sub_821D4230(ctx, base);
  ctx.fpscr.disableFlushMode();
  const uint64_t link = ctx.lr;
  if (REXCVAR_GET(ht_native_water_verify)) {
    const uint32_t size = U32(base, sizes + 4) * U32(base, sizes + 8) * U32(base, sizes + 12) * 8;
    const Ranges all{{data + 4, size}};
    Verify("transform", base, all, all, {}, [&] { rex_original_sub_821D4230(ctx, base); },
           [&] { if (!Transform(ctx, base, data, sizes)) REXLOG_WARN("[ht-water] transform left to the game"); });
  } else if (!Transform(ctx, base, data, sizes)) {
    ctx.r3.u64 = data, ctx.r4.u64 = sizes;
    return rex_original_sub_821D4230(ctx, base);
  }
  ctx.lr = link;
}

REX_HOOK_RAW(sub_821D3CF0) {
  using namespace ht::water;
  const uint32_t water = ctx.r3.u32;
  if (!REXCVAR_GET(ht_native_water)) return rex_original_sub_821D3CF0(ctx, base);
  ctx.fpscr.disableFlushMode();
  if (REXCVAR_GET(ht_native_water_verify)) {
    Ranges outputs{{U32(base, U32(base, water + 80) + 4) + 4, kSide * 8}};
    for (uint32_t row = 0, rows = U32(base, U32(base, water + 76) + 4) + 4; row < kSide; ++row) outputs.emplace_back(U32(base, rows + row * 4) + 4, kSide * 4);
    Verify("spectrum", base, outputs, outputs, {{water, 104}}, [&] { rex_original_sub_821D3CF0(ctx, base); },
           [&] { if (!Spectrum(ctx, base, water)) REXLOG_WARN("[ht-water] spectrum left to the game"); });
  } else if (!Spectrum(ctx, base, water)) {
    ctx.r3.u64 = water;
    rex_original_sub_821D3CF0(ctx, base);
  }
}

REX_HOOK_RAW(sub_821D37B0) {
  using namespace ht::water;
  const uint32_t water = ctx.r3.u32;
  if (!REXCVAR_GET(ht_native_water)) return rex_original_sub_821D37B0(ctx, base);
  if (!REXCVAR_GET(ht_native_water_verify)) return Frame(ctx, base, water);
  Ranges outputs{{water + 64, 4}, {U32(base, water + 84), kSide * kSide * 4}};
  for (uint32_t level = 0, maps = U32(base, water + 88); level < 8; ++level) outputs.emplace_back(U32(base, maps + level * 4), (kSide >> level) * (kSide >> level) * 2);
  Verify("frame", base, {{water + 28, 40}}, outputs, {{water, 64}, {water + 68, 36}}, [&] { rex_original_sub_821D37B0(ctx, base); },
         [&] { ctx.r3.u64 = water; Frame(ctx, base, water); });
}
