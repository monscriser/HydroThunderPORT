#pragma once
// The pieces of a mod that turn by themselves while the boat moves: paddle wheels, propellers. In the file of the boat
// they are nodes called Spin_<anything>, which turn around their own X. The faster the boat, the faster they turn.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include "ht_upgrades_hooks.h"

namespace ht::mods { inline void PlayTurbo(uint8_t* base, uint32_t moving, float seconds); }  // ht_mod_turbo.h
namespace ht::spin {
struct Wheel { uint32_t model = 0; float angle = 0, rate = 0; };
inline std::mutex lock;
inline std::array<Wheel, 64> wheels;  // one for each boat in the water
inline size_t next = 0;

// One moment of a boat. The rate follows the speed ahead; with the throttle down it already turns before the boat leaves.
inline void Step(uint8_t* base, uint32_t boat, uint32_t model, float seconds) {
  const uint32_t body = REX_LOAD_U32(boat + 468), place = REX_LOAD_U32(boat + 128);
  if (!body || !place || !(seconds > 0 && seconds < 1)) return;
  float ahead = 0;
  for (uint32_t k = 0; k < 12; k += 4) ahead += upgrades::Get(base, body + 320 + k) * upgrades::Get(base, place + 32 + k);
  const float throttle = std::clamp(upgrades::Get(base, boat + 608), -1.0f, 1.0f);
  // No more than 15 radians a second: beyond that the eye sees the wheel stand still or turn back.
  const float want = std::clamp(ahead * 0.4f + throttle * 5.0f, -8.0f, 15.0f);
  if (!std::isfinite(want)) return;
  const std::scoped_lock hold(lock);
  auto it = std::find_if(wheels.begin(), wheels.end(), [&](const Wheel& w) { return w.model == model; });
  if (it == wheels.end()) { it = wheels.begin() + ptrdiff_t(next++ % wheels.size()); *it = {model}; }
  it->rate += (want - it->rate) * std::min(1.0f, seconds * 4);
  it->angle = std::fmod(it->angle + it->rate * seconds, 6.2831853f);
}
// The places of the bones are ready (48 bytes each: place, turn, scale; the turn is written the other way around).
inline void Turn(uint8_t* base, uint32_t model) {
  const uint32_t asset = REX_LOAD_U32(model + 12), pose = REX_LOAD_U32(model + 52);
  if (!asset || !pose) return;
  const uint32_t count = REX_LOAD_U32(asset + 12), names = REX_LOAD_U32(asset + 16);
  if (!names || count < 2 || count > 64) return;
  float angle = 0;
  bool known = false;
  for (uint32_t b = 1; b < count; ++b) {
    const char* name = reinterpret_cast<const char*>(REX_RAW_ADDR(names + b * 32));
    if (name[0] != 'M') return;  // a boat of the game
    const char* mark = static_cast<const char*>(std::memchr(name, '_', 5));
    if (!mark || std::memcmp(mark, "_Spin_", 6) != 0) continue;
    if (!known) {
      const std::scoped_lock hold(lock);
      const auto it = std::find_if(wheels.begin(), wheels.end(), [&](const Wheel& w) { return w.model == model; });
      if (it == wheels.end()) return;
      angle = it->angle; known = true;
    }
    const uint32_t at = pose + b * 48 + 16;
    const float x = -upgrades::Get(base, at), y = -upgrades::Get(base, at + 4), z = -upgrades::Get(base, at + 8), w = upgrades::Get(base, at + 12);
    const float s = std::sin(angle / 2), c = std::cos(angle / 2);
    upgrades::Put(base, at, -(w * s + x * c)); upgrades::Put(base, at + 4, -(y * c + z * s)); upgrades::Put(base, at + 8, -(z * c - y * s)); upgrades::Put(base, at + 12, w * c - x * s);
  }
}
}  // namespace ht::spin

// One moment of what moves in a boat: (its animation, seconds).
REX_EXTERN(rex_original_sub_82286328);
REX_HOOK_RAW(sub_82286328) {
  const uint32_t self = ctx.r3.u32, boat = REX_LOAD_U32(self), model = REX_LOAD_U32(self + 4);
  const float seconds = float(ctx.f1.f64);
  if (boat && model) ht::spin::Step(base, boat, model, seconds);
  rex_original_sub_82286328(ctx, base);
  ht::mods::PlayTurbo(base, self, seconds);
}
// "Put the bones in place": (model).
REX_EXTERN(rex_original_sub_821E9A98);
REX_HOOK_RAW(sub_821E9A98) {
  const uint32_t model = ctx.r3.u32;
  rex_original_sub_821E9A98(ctx, base);
  ht::spin::Turn(base, model);
}
