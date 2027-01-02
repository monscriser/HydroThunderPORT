#pragma once
// The upgrades inside the game: they go into the engine and the hull of a boat that a player here drives, when it loads.
#include <chrono>
#include <cstdio>

#include "ht_rest.h"
#include "ht_reworked.h"
#include "ht_upgrades.h"

namespace ht::upgrades {
inline float Get(uint8_t* base, uint32_t at) { const uint32_t bits = REX_LOAD_U32(at); float v; std::memcpy(&v, &bits, 4); return v; }
inline void Put(uint8_t* base, uint32_t at, float v) { uint32_t bits; std::memcpy(&bits, &v, 4); REX_STORE_U32(at, bits); }

// The name of a boat in the database: the engine and the hull know their boat, the boat its entry (+200), and that its name.
// The name in one of the choices of a boat: its body (+200) or its skin (+204). At +96 is the text it comes from, a text
// of the game: up to 15 letters are in it, a longer one (those of the mods) is somewhere else.
inline std::string Chosen(uint8_t* base, uint32_t slot) {
  const uint32_t text = slot ? REX_LOAD_U32(slot + 96) : 0;
  return text ? reworked::Read(base, text) : std::string();
}
inline std::string BoatName(uint8_t* base, uint32_t boat) { return Chosen(base, REX_LOAD_U32(boat + 200)); }
inline bool Local(uint8_t* base, uint32_t boat) { return reworked::Read(base, boat + 432) == "Local"; }  // its driver: Local, AI, Remote

// Bench only: HT_BOOT_TEST=1 with HT_TEST_UPGRADES=<speed>/<acceleration>/<handling>/<stability>/<nitro>.
inline const Levels* Forced() {
  static Levels levels = kStock;
  static const bool on = [] {
    const char *test = std::getenv("HT_BOOT_TEST"), *text = std::getenv("HT_TEST_UPGRADES");
    return test && text && std::sscanf(text, "%d/%d/%d/%d/%d", &levels[0], &levels[1], &levels[2], &levels[3], &levels[4]) == 5;
  }();
  return on ? &levels : nullptr;
}
// The player may race with the boat as it left the factory and keep what was bought.
inline bool Stock(const std::string& boat) { return reworked::Choices().Get(0, "Stock:" + boat) == "1"; }
inline void SetStock(const std::string& boat, bool stock) { reworked::Choices().Set(0, "Stock:" + boat, stock ? "1" : "0"); }
inline Levels LevelsOf(uint8_t* base, uint32_t boat) {
  if (!mode::Reworked() || !Local(base, boat)) return kStock;
  if (Forced()) return *Forced();
  const auto name = BoatName(base, boat);
  return Stock(name) ? kStock : Bought(name);
}
// What the difficulty gives to the boat of who plays here. Bench only: HT_BOOT_TEST=1 with HT_TEST_BALANCE=0 takes it out.
inline balance::Raised Lifted(const PPCContext& ctx, uint8_t* base, uint32_t boat) {
  static const bool off = [] { const char *test = std::getenv("HT_BOOT_TEST"), *text = std::getenv("HT_TEST_BALANCE"); return test && text && *text == '0'; }();
  if (off || !Local(base, boat)) return {};
  return balance::Of(BoatName(base, boat), reworked::Chosen(ctx, base));
}
template <size_t N> void Raise(uint8_t* base, uint32_t object, const Change (&changes)[N], const Levels& levels) {
  for (const auto& c : changes) Put(base, object + c.at, Get(base, object + c.at) * Gain(levels, c.by));
}

// Bench only: HT_TEST_TELEMETRY=<file> writes what the boat of the player does, one line per tick of its engine, and
// HT_TEST_BOOST=<seconds of the event> keeps the boost on from then on; <seconds>/<on>/<off> turns it on and off.
inline void Telemetry(uint8_t* base, uint32_t engine, uint32_t boat) {
  static const char* path = std::getenv("HT_BOOT_TEST") ? std::getenv("HT_TEST_TELEMETRY") : nullptr;
  if (!path || !Local(base, boat)) return;
  static std::ofstream out(path);
  static const auto start = std::chrono::steady_clock::now();
  const uint32_t body = REX_LOAD_U32(boat + 468);
  if (!body) return;
  out << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  for (uint32_t at : {64u, 68u, 72u, 320u, 324u, 328u, 336u, 340u, 344u}) out << ',' << Get(base, body + at);
  out << ',' << int(REX_LOAD_U8(boat + 656)) << ',' << Get(base, engine + 8) << ',' << Get(base, engine + 16) << '\n';
}
inline void (*Stepped)(uint8_t* base, uint32_t boat) = nullptr;  // ht_history_hooks.h
}  // namespace ht::upgrades

// "Read the numbers of the engine": (engine, database). Also the last thing read of a boat, so the log is here.
REX_EXTERN(rex_original_sub_82284660);
REX_HOOK_RAW(sub_82284660) {
  const uint32_t engine = ctx.r3.u32;
  const PPCContext local = ctx;
  rex_original_sub_82284660(ctx, base);
  using namespace ht::upgrades;
  const uint32_t boat = REX_LOAD_U32(engine);
  if (const auto raised = Lifted(local, base, boat); raised.any) {
    const float speed = Get(base, engine + 8), thrust = Get(base, engine + 16);
    Put(base, engine + 8, speed * raised.speed); Put(base, engine + 16, thrust * raised.thrust);
    REXLOG_INFO("[ht-balance] {} at level {}: speed {} ({:.2f} > {:.2f}), acceleration {} ({:.0f} > {:.0f})", BoatName(base, boat), ht::reworked::Chosen(local, base), raised.bars[0], speed, speed * raised.speed, raised.bars[1], thrust, thrust * raised.thrust);
  }
  const auto levels = LevelsOf(base, boat);
  if (levels == kStock) return;
  Raise(base, engine, kEngine, levels);
  for (uint32_t at : {kBoostSpeed, kBoostThrust}) Put(base, engine + at, 1.0f + (Get(base, engine + at) - 1.0f) * Gain(levels, kNitro));
  REXLOG_INFO("[ht-up] {}: {}/{}/{}/{}/{}", BoatName(base, boat), levels[0], levels[1], levels[2], levels[3], levels[4]);
}
REX_EXTERN(rex_original_sub_82282270);
REX_HOOK_RAW(sub_82282270) {
  const uint32_t hull = ctx.r3.u32;
  rex_original_sub_82282270(ctx, base);
  using namespace ht::upgrades;
  const auto levels = LevelsOf(base, REX_LOAD_U32(hull));
  if (levels != kStock) Raise(base, hull, kHull, levels);
}
// One tick of an engine: (engine, forces). The bench looks at it.
REX_EXTERN(rex_original_sub_822852D0);
REX_HOOK_RAW(sub_822852D0) {
  ht::rest::Ticked();
  static const bool bench = std::getenv("HT_BOOT_TEST") && std::getenv("HT_TEST_TELEMETRY");
  if (ht::upgrades::Stepped && ht::mode::Reworked()) ht::upgrades::Stepped(base, REX_LOAD_U32(ctx.r3.u32));
  if (ht::diag::Telemetry::On()) {
    const uint32_t boat = REX_LOAD_U32(ctx.r3.u32), body = boat ? REX_LOAD_U32(boat + 468) : 0;
    if (body && ht::upgrades::Local(base, boat)) {
      using ht::upgrades::Get;
      ht::diag::Telemetry::Boat(Get(base, body + 64), Get(base, body + 68), Get(base, body + 320), Get(base, body + 324));
    }
  }
  if (bench) {
    const uint32_t engine = ctx.r3.u32, boat = REX_LOAD_U32(engine);
    if (static const char* on = std::getenv("HT_TEST_BOOST"); on && ht::upgrades::Local(base, boat)) {
      static int ticks = 0;  // 60 in a second
      static const auto plan = [] { std::array<float, 3> v{}; std::sscanf(on, "%f/%f/%f", &v[0], &v[1], &v[2]); return v; }();
      const float past = float(++ticks) / 60 - plan[0];
      if (past > 0 && (plan[1] <= 0 || std::fmod(past, plan[1] + plan[2]) < plan[1])) REX_STORE_U8(boat + 656, 1);
    }
    ht::upgrades::Telemetry(base, engine, boat);
  }
  rex_original_sub_822852D0(ctx, base);
}
