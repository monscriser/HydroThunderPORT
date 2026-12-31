#pragma once
// How far away the objects of a track are drawn. Each has its own distance ("Draw Distance", of its file), chosen for the console:
// whole parts of the track, 900 m across, and buildings came up in full view. ht_draw_distance multiplies it; at Original nothing
// here costs anything.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <set>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_aspect.h"
#include "ht_mode.h"

REXCVAR_DECLARE(int32_t, ht_draw_distance);
REXCVAR_DEFINE_BOOL(ht_cover_moving, false, "Hydro Thunder", "Test: leave out behind walls what is not of the track's scenery too, as until 28/12");
REXCVAR_DEFINE_DOUBLE(ht_plate_distance, 8.0, "Hydro Thunder", "Test: how many times farther the signs of the scenery are drawn at the longest draw distance; 1 as other parts of their size");
REXCVAR_DEFINE_DOUBLE(ht_bush_distance, 6.0, "Hydro Thunder", "Test: how many times farther bushes and other full shapes of some metres are drawn at the longest draw distance; 1 as other parts of their size");
REXCVAR_DEFINE_DOUBLE(ht_large_distance, 1.8, "Hydro Thunder", "Test: how many times farther parts of 10 m and more are drawn at the longest draw distance");
REXCVAR_DEFINE_DOUBLE(ht_plate_thick, 0.25, "Hydro Thunder", "Test: how thick a sign of 3 m or more may be, of its shorter side");
REXCVAR_DEFINE_BOOL(ht_object_distance_log, false, "Hydro Thunder", "Diagnostic: write the objects that come and go");

namespace ht::distance {
// How many times the game's own distances. The largest parts of a track are 900 m across and the game measures to their middle.
inline float Times() { constexpr float kTimes[] = {1, 2, 5}; return kTimes[std::clamp(REXCVAR_GET(ht_draw_distance), 0, 2)]; }
// From the eye to the middle of the object's box, as the game measures it.
inline float Away(uint8_t* base, uint32_t box, uint32_t eye) {
  float sum = 0;
  for (uint32_t i = 0; i < 12; i += 4) {
    const float d = (aspect::Read(base, box + 32 + i) + aspect::Read(base, box + 48 + i)) * 0.5f - aspect::Read(base, eye + i);
    sum += d * d;
  }
  return std::sqrt(sum);
}
// What an object is drawn for: the picture and its depth, or the maps of the sun's shadow. The game goes through its objects once
// for the four maps of the scene and once for the two of the water's mirror.
inline thread_local bool t_shadow = false;
// An object of the track's scenery is being drawn. Only those are left out behind walls: what moves on its own
// is tried with the box of where it rests, and may come up all at once in the middle of its way.
inline thread_local bool t_scenery = false;
inline thread_local bool t_hidden = false;  // the object whose parts come next is behind a wall
// Half the size of the object's box over how far it is: what it takes of the picture. 0.0016 is about three points at 1080p.
inline constexpr float kSeen = 0.0016f, kShades = 0.012f;
inline float Size(uint8_t* base, uint32_t box) {
  float sum = 0;
  for (uint32_t i = 0; i < 12; i += 4) { const float d = aspect::Read(base, box + 48 + i) - aspect::Read(base, box + 32 + i); sum += d * d; }
  return std::sqrt(sum) * 0.5f;
}
// How many times its own distance this one goes. Beyond that distance the game drew nothing, and what cannot be told apart is
// left out there: specks, the shadows of small things, and what the water's mirror repeats (its shadows, and the far half of it).
inline float TimesOf(uint8_t* base, uint32_t object, bool mirror, float limit, float away) {
  const float times = Times();
  if (times <= 1.0f || away < limit) return times;
  if (mirror) return t_shadow ? 1.0f : std::min(times, 2.0f);
  return Size(base, REX_LOAD_U32(object + 168)) < away * (t_shadow ? kShades : kSeen) ? 1.0f : times;
}
// Diagnostic: every object made, by its distance settings; written when the photo camera is sent somewhere.
inline std::atomic<int> g_frame{0};  // of the race
inline std::set<uint32_t> g_made;
inline std::mutex g_lock;
inline void Tell(uint8_t* base) {
  const std::lock_guard guard(g_lock);
  for (const uint32_t object : g_made) {
    const uint32_t box = REX_LOAD_U32(object + 168);
    if (box < 0x40000000u || box > 0xBFFFFF00u) continue;
    REXLOG_INFO("[ht-distance] made {:08X} at {:.0f} {:.0f} {:.0f} to {:.0f} {:.0f} {:.0f} limit {:.0f} kinds {:08X} {:08X} {:08X} {:08X}", object, aspect::Read(base, box + 32), aspect::Read(base, box + 36),
                aspect::Read(base, box + 40), aspect::Read(base, box + 48), aspect::Read(base, box + 52), aspect::Read(base, box + 56), aspect::Read(base, object + 128),
                REX_LOAD_U32(object - 136), REX_LOAD_U32(object - 144), REX_LOAD_U32(object - 148), REX_LOAD_U32(object - 168));
  }
}
}  // namespace ht::distance

REX_EXTERN(rex_original_sub_821E2F58);
REX_HOOK_RAW(sub_821E2F58) {
  if (REXCVAR_GET(ht_object_distance_log)) {
    const std::lock_guard guard(ht::distance::g_lock);
    static std::chrono::steady_clock::time_point last;
    const auto now = std::chrono::steady_clock::now();
    if (now - last > std::chrono::seconds(8)) ht::distance::g_made.clear();  // those of the last place are gone
    last = now;
    ht::distance::g_made.insert(ctx.r3.u32);
  }
  rex_original_sub_821E2F58(ctx, base);
}

// "Which model of this object?": (object, eye, for the water's mirror) -> the near, the middle or the far one; 0 too far.
REX_EXTERN(rex_original_sub_821E39B0);
REX_HOOK_RAW(sub_821E39B0) {
  const uint32_t object = ctx.r3.u32, eye = ctx.r4.u32;
  const bool mirror = ctx.r5.u32 & 0xFF;
  rex_original_sub_821E39B0(ctx, base);
  if (ht::distance::Times() <= 1.0f && !REXCVAR_GET(ht_object_distance_log)) return;
  const float limit = ht::aspect::Read(base, object + 128), away = ht::distance::Away(base, REX_LOAD_U32(object + 168), eye);
  const float times = ht::distance::TimesOf(base, object, mirror, limit, away);
  // Behind a wall it stays as the game has it: not drawn past its own distance, and else its own model.
  const bool within = away < limit * times;
  const bool hidden = !mirror && (within || ctx.r3.u32) && ht::cover::Behind(base, REX_LOAD_U32(object + 168) + 32, ht::distance::t_shadow);
  ht::distance::t_hidden = hidden;
  if (times > 1.0f && within && !hidden) {
    const auto has = [&](uint32_t model) { return REX_LOAD_U32(object + model + 16) != 0; };
    const uint32_t model = mirror ? 272 : away < ht::aspect::Read(base, object + 132) * times ? 176 : away < ht::aspect::Read(base, object + 136) * times ? 208 : 240;
    // An object whose far model was never needed has none: the last it has.
    ctx.r3.u64 = object + (mirror || has(model) ? model : has(208) && model > 208 ? 208 : 176);
  }
  if (REXCVAR_GET(ht_object_distance_log)) {
    if (static int calls = 0; ++calls % 200000 == 100000) ht::distance::Tell(base);
    static std::map<uint32_t, bool> seen;
    static std::map<uint32_t, int> drawn;
    static std::mutex lock;
    const std::lock_guard guard(lock);
    if (!mirror && !ht::distance::t_shadow && ctx.r3.u32) {
      const int now = ht::distance::g_frame;
      auto& last = drawn[object];
      const uint32_t box = REX_LOAD_U32(object + 168);
      if (const int gap = now - last; last && gap > 1 && gap < 90)
        REXLOG_INFO("[ht-distance] blink {:08X} {} frames at {:.0f} {:.0f} {:.0f} to {:.0f} {:.0f} {:.0f}, {:.0f} m", object, gap, ht::aspect::Read(base, box + 32), ht::aspect::Read(base, box + 36),
                    ht::aspect::Read(base, box + 40), ht::aspect::Read(base, box + 48), ht::aspect::Read(base, box + 52), ht::aspect::Read(base, box + 56), away);
      last = now;
    }
    const auto [it, first] = seen.emplace(object, ctx.r3.u32 != 0);
    if (!mirror && !ht::distance::t_shadow && (first || it->second != (ctx.r3.u32 != 0))) {
      it->second = ctx.r3.u32 != 0;
      const uint32_t box = REX_LOAD_U32(object + 168);
      REXLOG_INFO("[ht-distance] object {:08X} {} at {:.0f} {:.0f} {:.0f}: {:.0f} m of {:.0f}, size {:.0f}, models {:08X} {:08X} {:08X} until {:.0f} {:.0f}", object, first ? "new" : it->second ? "in" : "out",
                  ht::aspect::Read(base, box + 32), ht::aspect::Read(base, box + 36), ht::aspect::Read(base, box + 40), away, limit,
                  ht::aspect::Read(base, box + 48) - ht::aspect::Read(base, box + 32), REX_LOAD_U32(object + 192), REX_LOAD_U32(object + 224), REX_LOAD_U32(object + 256),
                  ht::aspect::Read(base, object + 132), ht::aspect::Read(base, object + 136));
    }
  }
}

namespace ht::distance {
// Tests: the effects of the track, each when it first comes within its distance.
inline void TellEffect(uint8_t* base, uint32_t object, uint32_t eye) {
  const uint32_t box = REX_LOAD_U32(object + 132);
  const float limit = aspect::Read(base, object + 196), away = Away(base, box, eye);
  static std::map<uint32_t, bool> seen;
  static std::mutex lock;
  const std::lock_guard guard(lock);
  const auto [it, first] = seen.emplace(object, away < limit);
  if (!first && it->second == (away < limit)) return;
  it->second = away < limit;
  REXLOG_INFO("[ht-distance] effect {:08X} {} at {:.0f} {:.0f} {:.0f}: {:.0f} m of {:.0f}, size {:.0f}", object, first ? "new" : it->second ? "in" : "out", aspect::Read(base, box + 32), aspect::Read(base, box + 36),
              aspect::Read(base, box + 40), away, limit, aspect::Read(base, box + 48) - aspect::Read(base, box + 32));
}
// Tests: a part of the scenery that comes into the picture nearer than it was looked at before, and what had left it out.
inline void TellPart(uint8_t* base, uint32_t view, uint32_t box, uint32_t world, float factor, int state) {  // 0 drawn, 1 left out by the game, 2 behind something
  const auto at = [&](uint32_t from) { return aspect::Read(base, from); };
  float size[3], middle[3], radius = 0, away = 0;
  for (uint32_t k = 0; k < 3; ++k) middle[k] = at(world + 48 + k * 4);
  for (uint32_t i = 0; i < 3; ++i) {
    const float a = at(box + i * 4), b = at(box + 16 + i * 4);
    float row = 0;
    for (uint32_t k = 0; k < 3; ++k) { const float m = at(world + i * 16 + k * 4); middle[k] += (a + b) * 0.5f * m; row += m * m; }
    size[i] = (b - a) * std::sqrt(row), radius += size[i] * size[i] * 0.25f;
  }
  for (uint32_t k = 0; k < 3; ++k) away += (middle[k] - at(view + k * 4)) * (middle[k] - at(view + k * 4));
  away = std::sqrt(away), radius = std::sqrt(radius);
  if (state == 1 && radius >= at(view + 20) * factor * away) state = 3;  // out of the sides of the picture
  static std::mutex lock;
  static std::map<std::array<int, 4>, int> last;
  const std::lock_guard guard(lock);
  int& before = last[{int(box), int(middle[0]), int(middle[1]), int(middle[2])}];
  if (state == 0 && (before == 1 || before == 2))
    REXLOG_INFO("[ht-distance] part {:08X} in at {:.0f} {:.0f} {:.0f}, {:.1f} x {:.1f} x {:.1f}, {:.0f} m, {:.4f} of the picture, was {}", box, middle[0], middle[1], middle[2], size[0], size[1], size[2], away,
                radius / away, before == 1 ? "small" : "hidden");
  before = state;
}
}  // namespace ht::distance

// "Draw this effect of the track", in the picture and in its depth: (object, eye).
#define HT_DRAWN_EFFECT(function)                                                                \
  REX_EXTERN(rex_original_##function);                                                           \
  REX_HOOK_RAW(function) {                                                                       \
    const float times = ht::distance::Times();                                                   \
    const uint32_t object = ctx.r3.u32;                                                          \
    const uint32_t own = REX_LOAD_U32(object + 196);                                             \
    if (REXCVAR_GET(ht_object_distance_log)) ht::distance::TellEffect(base, object, ctx.r4.u32); \
    if (times > 1.0f) ht::aspect::Write(base, object + 196, ht::aspect::Read(base, object + 196) * times); \
    rex_original_##function(ctx, base);                                                          \
    if (times > 1.0f) REX_STORE_U32(object + 196, own);                                          \
  }
HT_DRAWN_EFFECT(sub_821C6AD8)
HT_DRAWN_EFFECT(sub_821C6BF0)
#undef HT_DRAWN_EFFECT

// "Is this part of a model in sight?": (view, box, matrix, the object's own factor). Parts smaller in the picture than view+20 are left
// out, however far the object itself goes: the lights of the arrows on Area 51's walls came on one by one, under 280 m.
REX_EXTERN(rex_original_sub_821959F8);
REX_HOOK_RAW(sub_821959F8) {
  const uint32_t view = ctx.r3.u32, box = ctx.r4.u32, world = ctx.r5.u32;
  // 0.02 of the view in the picture, 0.05 in the water's mirror, which stays. What is some metres large is worth it from afar (those
  // arrows are 11 m); pipes and rails are not: in Area 51's halls they were nearly all that the longer distances cost. A sign is a flat
  // plate: those of Lake Powell's dam, 5 x 4 m, came up at 190 m, and are read from much farther.
  if (const int choice = std::clamp(REXCVAR_GET(ht_draw_distance), 0, 2); choice && !ht::distance::t_hidden && ht::aspect::Read(base, view + 20) < 0.03f) {
    float across = 0, scale = 0, side[3];
    for (uint32_t i = 0; i < 12; i += 4) {
      const float d = ht::aspect::Read(base, box + 16 + i) - ht::aspect::Read(base, box + i), m = ht::aspect::Read(base, world + i);
      across += d * d, scale += m * m, side[i / 4] = d;
    }
    std::sort(side, side + 3);
    // The squares between the arches of that dam are 6.5 x 5.9 m and 1.2 m thick: they came up at 250 m.
    const float wide = side[1] * std::sqrt(scale);
    const bool plate = wide > 0.8f && side[0] < side[1] * (wide > 3 ? float(REXCVAR_GET(ht_plate_thick)) : 0.1f) && side[2] < side[1] * 8;
    const bool large = across * scale > 100;  // 10 m from corner to corner
    // About as long as wide and high, 3 m or more from corner to corner: the bushes of Lake Powell, 5 to 8 m, came up at 235 to 600 m, 20 to
    // 30 points high. Pipes and rails are long and thin.
    const bool full = across * scale > 9 && side[0] > side[2] * 0.4f;
    const double sign = REXCVAR_GET(ht_plate_distance), bush = REXCVAR_GET(ht_bush_distance);
    if (plate && sign > 1) ctx.f1.f64 = float(ctx.f1.f64 / (choice == 2 ? sign : sign * 0.5));
    else if (full && bush > 1) ctx.f1.f64 = float(ctx.f1.f64 / (choice == 2 ? bush : bush * 0.5));
    else ctx.f1.f64 = float(ctx.f1.f64 / (choice == 2 ? large ? REXCVAR_GET(ht_large_distance) : 1.15 : large ? 1 + (REXCVAR_GET(ht_large_distance) - 1) * 0.5 : 1.07));
  }
  const float factor = float(ctx.f1.f64);
  rex_original_sub_821959F8(ctx, base);
  const bool tell = REXCVAR_GET(ht_object_distance_log) && ht::distance::t_scenery && !ht::distance::t_shadow && !ht::distance::t_hidden && ht::aspect::Read(base, view + 20) < 0.03f;
  if (tell && !(ctx.r3.u32 & 0xFF)) ht::distance::TellPart(base, view, box, world, factor, 1);
  if ((ctx.r3.u32 & 0xFF) && !ht::distance::t_scenery && ht::can::Cut(base, box, world)) { ctx.r3.u64 = 0; return; }
  // Behind a wall, a cliff or a roof: the distances of the last pictures tell (ht_shadow_cover.h).
  if ((ctx.r3.u32 & 0xFF) && REXCVAR_GET(ht_view_cover) && (ht::distance::t_scenery || REXCVAR_GET(ht_cover_moving)) && ht::aspect::Read(base, view + 20) < 0.03f &&
      ht::cover::Unseen(base, box, ht::cover::kMargin, nullptr, world)) {
    if (!ht::distance::t_scenery && REXCVAR_GET(ht_object_distance_log)) {
      const auto at = [&](uint32_t from) { return ht::aspect::Read(base, from); };
      REXLOG_INFO("[ht-distance] moving cut {} frame {} at {:.1f} {:.1f} {:.1f} box {:.1f} {:.1f} {:.1f} to {:.1f} {:.1f} {:.1f}", box, ht::distance::g_frame.load(), at(world + 48), at(world + 52), at(world + 56),
                  at(box), at(box + 4), at(box + 8), at(box + 16), at(box + 20), at(box + 24));
    }
    ctx.r3.u64 = 0;
    if (tell) ht::distance::TellPart(base, view, box, world, factor, 2);
  } else if (tell && (ctx.r3.u32 & 0xFF)) ht::distance::TellPart(base, view, box, world, factor, 0);
}

// "Draw this object of the scenery": (object, view).
REX_EXTERN(rex_original_sub_821E37E8);
REX_HOOK_RAW(sub_821E37E8) {
  ht::distance::t_scenery = true;
  rex_original_sub_821E37E8(ctx, base);
  ht::distance::t_scenery = ht::distance::t_hidden = false;
}

// "Draw this object in the sun's shadow maps": (object, maps).
REX_EXTERN(rex_original_sub_821E3890);
REX_HOOK_RAW(sub_821E3890) {
  ht::distance::t_shadow = ht::distance::t_scenery = true;
  rex_original_sub_821E3890(ctx, base);
  ht::distance::t_shadow = ht::distance::t_scenery = ht::distance::t_hidden = false;
}

// How far each of the sun's shadow maps goes: (their settings), which makes the lists at +116 (10, 40 and 150 m; the fourth goes to the
// end) and +132 (the mirror's). At 1080p a point of the first map is a third of a pixel where it ends and one of the second is four: the
// shadows of a grate had smooth edges near the boat and stairs a few metres on. With 16 m the two are about 2.5 pixels.
// Maps of the console's own size (720p and less) have no points to spare for it.
REX_EXTERN(rex_original_sub_821D0A58);
REX_HOOK_RAW(sub_821D0A58) {
  const uint32_t settings = ctx.r3.u32;
  rex_original_sub_821D0A58(ctx, base);
  const uint32_t list = REX_LOAD_U32(settings + 116);
  if (ht::mode::Reworked() && std::atof(rex::cvar::GetFlagByName("native_x_renderer_shadow_scale").c_str()) >= 2 && list && ht::aspect::Read(base, list) == 10.0f) ht::aspect::Write(base, list, 16.0f);
}
