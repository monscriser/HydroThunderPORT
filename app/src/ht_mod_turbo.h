#pragma once
// The turbo of a mod: Turbo_On, then Turbo_Loop for as long as there is energy in the tank (faster while it blows), then Turbo_Off. The game only opens a boat when
// its tank has energy and plays the same backwards; the files "x", "l" and "f" (ht_mod_build.h) are three more animations
// in the mixer it already has for each boat. Boats without a loop are not touched.
#include "ht_mods.h"
#include <mutex>

HT_GUEST_CALL(sub_821E9D68)  // an animation: (room of 44 bytes, name)
HT_GUEST_CALL(sub_821E9CF8)  // one more in the mixer: (mixer, animation)
HT_GUEST_CALL(sub_82135F80)  // no longer ours: (object)

namespace ht::mods {
inline constexpr uint32_t kAnimLoops = 20, kAnimRate = 24, kAnimTime = 28, kAnimWeight = 32, kAnimFile = 16;
inline constexpr float kTurboAgain = 0.08f;
inline constexpr float kTurboFade = 0.18f;  // from wherever the loop is to the way it closes
// What this boat shows, apart from what the game thinks. Its own animation stays at work with no weight, for the game only
// lets a boat blow when that one is open; one more like it is the one seen.
struct Turbo {
  uint32_t open = 0, loop = 0, close = 0;  // animations of ours
  float open_for = 0.5f, close_for = 0.5f;  // seconds
  float rate = 0, speed = 1;                // of the loop: as the file has it, and how many times that now
  float left = 0;                           // seconds since it opened again in the middle of closing: from that pose to this one
  float at = 0, end = 0;                    // how far it is open and, while it closes, how far that went: 0 to 1
  enum { kRest, kOpening, kLoop, kClosing } now = kRest;
  std::string boat;
};
inline std::map<uint32_t, Turbo>& Turbos() { static std::map<uint32_t, Turbo> all; return all; }  // by "what moves"
// A boat is loaded on one thread while those on the screen move on another. (The same thread may come back to it: a boat can load inside a moment.)
inline std::recursive_mutex& TurbosLock() { static std::recursive_mutex lock; return lock; }
// (what moves in the boat, its options)
inline void AddTurbo(const PPCContext& local, uint8_t* base, uint32_t moving) {
  Turbo before;
  {
    const std::lock_guard guard(TurbosLock());
    if (const auto it = Turbos().find(moving); it != Turbos().end()) before = it->second, Turbos().erase(it);
  }
  const uint32_t mixer = REX_LOAD_U32(moving + 4), opening = REX_LOAD_U32(moving + 16);
  if (!mixer || !opening) return;
  const auto* boat = Find(upgrades::BoatName(base, REX_LOAD_U32(moving)));
  if (!boat) return;
  Report own = boat->report;
  std::string set;
  if (const auto* worn = WearOf(boat->boat, paint::Load().boat == REX_LOAD_U32(moving) ? paint::Load().skin : paint::SkinName(base, REX_LOAD_U32(moving)))) {
    own.open = worn->open; own.close = worn->close; own.loop = worn->loop;
    set = SetOf(worn->set);
    if (worn->set) { upgrades::Put(base, moving + 40, std::max(0.05f, own.open)); upgrades::Put(base, moving + 44, std::max(0.05f, own.close)); }  // as TransformOpenTime and TransformCloseTime
  }
  if (own.loop <= 0) return;
  Turbo turbo;
  turbo.open_for = std::max(0.05f, own.open);
  turbo.close_for = std::max(0.05f, own.close);
  for (const auto& [file_name, piece] : boat->files) {
    if (!file_name.starts_with("AkAnimationAsset/Rw/B/")) continue;
    const auto name = file_name.substr(file_name.find('/', 22) + 1);  // "x", or "2/x" of a skin with its own
    uint32_t* const place = name == set + "x" ? &turbo.open : name == set + "l" ? &turbo.loop : name == set + "f" ? &turbo.close : nullptr;
    if (!place) continue;
    const uint32_t anim = sub_822F8BC0_call(local, base, 44);
    if (!anim) return;
    sub_821E9D68_call(local, base, anim, menu_screens::Object(local, base, file_name.substr(17)));
    if (const uint32_t file = REX_LOAD_U32(anim + kAnimFile)) {
      const bool loops = place == &turbo.loop;
      REX_STORE_U8(anim + kAnimLoops, loops ? 1 : 0);
      if (loops) turbo.rate = upgrades::Get(base, file + 28) / std::max(0.05f, own.loop);
      upgrades::Put(base, anim + kAnimRate, loops ? turbo.rate : 0.0f);
      upgrades::Put(base, anim + kAnimWeight, 0);
      sub_821E9CF8_call(local, base, mixer, anim);
      *place = anim;
    }
    sub_82135F80_call(local, base, anim);  // the mixer keeps it
  }
  turbo.boat = boat->boat;
  if (before.boat == turbo.boat && reworked::Read(base, REX_LOAD_U32(moving) + 432) == "UI")  // another skin on the boat on show goes on from there
    turbo.now = before.now, turbo.at = before.at, turbo.end = before.end, turbo.speed = before.speed;
  if (turbo.open && turbo.loop) {
    const std::lock_guard guard(TurbosLock());
    Turbos()[moving] = turbo;
  }
}
// A moment later: open while there is energy in the tank (+624) and nothing holds it shut (+698); +656: it blows.
inline void PlayTurbo(uint8_t* base, uint32_t moving, float dt) {
  const std::lock_guard guard(TurbosLock());
  const auto it = Turbos().find(moving);
  if (it == Turbos().end()) return;
  auto& t = it->second;
  const uint32_t boat = REX_LOAD_U32(moving);
  const bool blows = REX_LOAD_U8(boat + 656) != 0, ready = blows || (upgrades::Get(base, boat + 624) > 0 && !REX_LOAD_U8(boat + 698));
  const auto put = [&](uint32_t anim, float part) { if (anim) upgrades::Put(base, anim + kAnimTime, upgrades::Get(base, REX_LOAD_U32(anim + kAnimFile) + 24) * std::clamp(part, 0.0f, 1.0f)); };
  if (ready && (t.now == Turbo::kRest || t.now == Turbo::kClosing)) {
    if (t.now == Turbo::kClosing) { t.at = 1 - t.end; t.left = kTurboAgain; }
    t.now = Turbo::kOpening;
  } else if (!ready && t.now == Turbo::kLoop) {
    t.now = Turbo::kClosing;
    t.end = 0;
  }
  float open = 1, loop = 0, close = 0;
  if (t.now == Turbo::kOpening) {
    t.at += (ready ? dt : -dt) / t.open_for;
    if (t.at >= 1) { t.now = Turbo::kLoop; t.at = 1; upgrades::Put(base, t.loop + kAnimTime, 0); }  // the opening ends where the loop begins
    if (t.at <= 0) { t.now = Turbo::kRest; t.at = 0; }
  } else if (t.now == Turbo::kClosing) {
    t.end += dt / t.close_for;
    if (t.end >= 1) { t.now = Turbo::kRest; t.at = 0; }
  }
  if (t.now == Turbo::kLoop) { open = 0; loop = 1; }
  if (t.now == Turbo::kClosing) {
    const float k = std::min(1.0f, t.end * t.close_for / kTurboFade);
    loop = 1 - k;
    if (t.close) { open = 0; close = k; } else { open = k; t.at = 1 - t.end; }
  }
  if (t.left > 0 && t.close) {
    t.left -= dt;
    if (t.now == Turbo::kOpening && t.left > 0) { close = t.left / kTurboAgain; open = 1 - close; }
  }
  t.speed += ((blows ? kBlowFaster : 1.0f) - t.speed) * std::min(1.0f, dt * 6);  // it speeds up, it does not jump
  upgrades::Put(base, t.loop + kAnimRate, t.rate * t.speed);
  put(t.open, t.at);
  put(t.close, t.end);
  upgrades::Put(base, REX_LOAD_U32(moving + 16) + kAnimWeight, 0);
  upgrades::Put(base, t.open + kAnimWeight, open);
  upgrades::Put(base, t.loop + kAnimWeight, loop);
  if (t.close) upgrades::Put(base, t.close + kAnimWeight, close);
}
}  // namespace ht::mods

namespace ht::mods { inline int& OpeningSet() { static thread_local int set = 0; return set; } }
// "An animation": (room, name). The one the game opens the boat with is that of the skin it wears.
REX_EXTERN(rex_original_sub_821E9D68);
REX_HOOK_RAW(sub_821E9D68) {
  if (const int set = ht::mods::OpeningSet(); set && ctx.r4.u32) {
    const PPCContext local = ctx;
    const auto was = ht::reworked::Read(base, local.r4.u32), name = ht::paint::InSet(was, set);
    if (name != was) ctx.r4.u64 = ht::menu_screens::Object(local, base, name);
  }
  rex_original_sub_821E9D68(ctx, base);
}
// "What moves in this boat": (its place, the options).
REX_EXTERN(rex_original_sub_82285EF0);
REX_HOOK_RAW(sub_82285EF0) {
  const PPCContext local = ctx;
  ht::mods::OpeningSet() = ht::paint::Load().set;
  rex_original_sub_82285EF0(ctx, base);
  ht::mods::OpeningSet() = 0;
  if (!ht::mods::Boats().empty()) ht::mods::AddTurbo(local, base, local.r3.u32);
}
