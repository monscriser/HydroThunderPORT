#pragma once
// A can of boost the boat goes past comes up to the camera, which cuts it open: its last slice was a blue line across the picture
// for a frame. It is left out from the moment the camera would start to cut it.
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_aspect.h"
#include "ht_shadow_cover.h"

REXCVAR_DEFINE_BOOL(ht_boost_can_whole, true, "Hydro Thunder", "A can of boost that the camera would cut open is not drawn");
REXCVAR_DEFINE_BOOL(ht_boost_can_log, false, "Hydro Thunder", "Diagnostic: writes the parts of the cans near the camera");

namespace ht::can {
inline std::mutex g_lock;
inline std::map<uint32_t, uint32_t> g_shown;  // the cans of the track, but not those just taken, and what kind of object each was
// Where a can is, or 0 once the game let go of it: its memory may hold anything then.
inline uint32_t Place(uint8_t* base, const std::pair<const uint32_t, uint32_t>& can) {
  if (REX_LOAD_U32(can.first) != can.second) return 0;
  const uint32_t body = REX_LOAD_U32(can.first + 124);
  return body >= 0x40000000u && body < 0xBFFFFF00u ? body + 16 + 48 : 0;
}
// Those nobody took stayed here after their race. A can with no body closed the game in Ring Master (Ally, 29/12).
inline void Forget(uint8_t* base) {
  const std::lock_guard guard(g_lock);
  if (g_shown.empty()) return;
  const auto gone = std::count_if(g_shown.begin(), g_shown.end(), [&](const auto& can) { return !Place(base, can); });
  REXLOG_INFO("[ht-can] {} of the last race forgotten, {} of them gone already", g_shown.size(), gone);
  g_shown.clear();
}
// "Is this part in sight?" said yes: (its box, its matrix to the world). Whether it is of a can the camera would cut.
inline bool Cut(uint8_t* base, uint32_t box, uint32_t world) {
  const float* m = cover::g_camera.m;
  const float at[3] = {aspect::Read(base, world + 48), aspect::Read(base, world + 52), aspect::Read(base, world + 56)};
  const float away = at[0] * m[3] + at[1] * m[7] + at[2] * m[11] + m[15];
  if (!(away < 12) || away < -6) return false;
  {
    const std::lock_guard guard(g_lock);
    std::erase_if(g_shown, [&](const auto& can) {
      if (Place(base, can)) return false;
      REXLOG_WARN("[ht-can] {:08X} is gone: kind {:08X}, now {:08X}, body {:08X}", can.first, can.second, REX_LOAD_U32(can.first), REX_LOAD_U32(can.first + 124));
      return true;
    });
    if (std::none_of(g_shown.begin(), g_shown.end(), [&](const auto& can) {
          const uint32_t place = Place(base, can);
          float sum = 0;
          for (uint32_t i = 0; i < 3; ++i) { const float d = aspect::Read(base, place + i * 4) - at[i]; sum += d * d; }
          return sum < 9;
        })) return false;
  }
  // How far its nearest point is, and how near the camera sees: its third column is a * depth + b, 0 there.
  float nearest = 1e9f, a = 0, along = 0, b = m[14];
  for (uint32_t i = 0; i < 3; ++i) a += m[i * 4 + 2] * m[i * 4 + 3], along += m[i * 4 + 3] * m[i * 4 + 3], b += m[i * 4 + 2] * cover::g_eye[i];
  a /= along;
  // A can is round: what fits in its box touches no corner of it.
  float middle = m[15], half = 0;
  for (uint32_t i = 0; i < 3; ++i) middle += aspect::Read(base, world + 48 + i * 4) * m[i * 4 + 3];
  for (uint32_t k = 0; k < 3; ++k) {
    const float low = aspect::Read(base, box + k * 4), high = aspect::Read(base, box + 16 + k * 4);
    float way = 0;
    for (uint32_t i = 0; i < 3; ++i) way += aspect::Read(base, world + k * 16 + i * 4) * m[i * 4 + 3];
    middle += (low + high) * 0.5f * way;
    half += (high - low) * (high - low) * 0.25f * way * way;
  }
  nearest = middle - std::sqrt(half);
  if (REXCVAR_GET(ht_boost_can_log))
    REXLOG_INFO("[ht-can] part {:08X} {:.2f} m, nearest {:.2f}, seen from {:.2f}, box {:.2f} {:.2f} {:.2f} to {:.2f} {:.2f} {:.2f}", box, away, nearest, -b / a, aspect::Read(base, box), aspect::Read(base, box + 4),
                aspect::Read(base, box + 8), aspect::Read(base, box + 16), aspect::Read(base, box + 20), aspect::Read(base, box + 24));
  return REXCVAR_GET(ht_boost_can_whole) && nearest < -b / a;
}
}  // namespace ht::can

// "Show this" of a can of boost, and "hide this" of whatever is there to be taken.
REX_EXTERN(rex_original_sub_82239458);
REX_HOOK_RAW(sub_82239458) {
  { const std::lock_guard guard(ht::can::g_lock); ht::can::g_shown[ctx.r3.u32] = REX_LOAD_U32(ctx.r3.u32); }
  if (REXCVAR_GET(ht_boost_can_log)) REXLOG_INFO("[ht-can] show {:08X} kind {:08X} body {:08X} placed {} on {}", ctx.r3.u32, REX_LOAD_U32(ctx.r3.u32), REX_LOAD_U32(ctx.r3.u32 + 124), REX_LOAD_U8(ctx.r3.u32 + 362), REX_LOAD_U8(ctx.r3.u32 + 360));
  rex_original_sub_82239458(ctx, base);
}
REX_EXTERN(rex_original_sub_822789F8);
REX_HOOK_RAW(sub_822789F8) {
  { const std::lock_guard guard(ht::can::g_lock); ht::can::g_shown.erase(ctx.r3.u32); }
  if (REXCVAR_GET(ht_boost_can_log)) REXLOG_INFO("[ht-can] hide {:08X} kind {:08X} body {:08X}", ctx.r3.u32, REX_LOAD_U32(ctx.r3.u32), REX_LOAD_U32(ctx.r3.u32 + 124));
  rex_original_sub_822789F8(ctx, base);
}
