#pragma once
// Where the game tells what the statistics count: the start of an event (ht_reworked.h), every step of an engine
// (ht_upgrades_hooks.h), the menus (ht_garage_live.h) and the end of an event, here. Only the boat of the first player.
#include "ht_history.h"
#include "ht_upgrades_hooks.h"

namespace ht::history {
inline uint32_t& Followed() { static uint32_t boat = 0; return boat; }
inline void Begin(const PPCContext& ctx, uint8_t* base) {
  const uint32_t boats = REX_LOAD_U32(0x829618CC);
  const uint32_t boat = boats && reworked::Virtual(ctx, base, boats, 52) ? reworked::Virtual(ctx, base, boats, 56, 0) : 0;
  Followed() = boat;
  Mine().Ready(boat ? upgrades::BoatName(base, boat) : "");
}
inline void Tick(uint8_t* base, uint32_t boat) {
  if (!boat || boat != Followed()) return;
  static std::chrono::steady_clock::time_point last{};
  const auto now = std::chrono::steady_clock::now();
  const double seconds = std::chrono::duration<double>(now - last).count();
  last = now;
  const uint32_t body = REX_LOAD_U32(boat + 468);
  if (!body || !upgrades::Local(base, boat)) return;
  const bool was = Mine().Running();
  Mine().Step(upgrades::Get(base, body + 64), upgrades::Get(base, body + 68), upgrades::Get(base, body + 320), upgrades::Get(base, body + 324), seconds);
  if (!was && Mine().Running()) REXLOG_INFO("[ht-stats] {}: race {}", upgrades::BoatName(base, boat), Mine().Of(upgrades::BoatName(base, boat)).races);
}
inline const bool kFollows = (reworked::Started = Begin, upgrades::Stepped = Tick, true);
}  // namespace ht::history

// The end of an event, before its results: (mode). Its place, the official one, is the answer of its slot 120.
REX_EXTERN(rex_original_sub_8227EA50);
REX_HOOK_RAW(sub_8227EA50) {
  if (ht::mode::Reworked() && ht::history::Mine().Running()) {
    const PPCContext local = ctx;
    using namespace ht::reworked;
    int place = int(Virtual(local, base, local.r3.u32, 120));
    // With more than one player here, that is the best of them. A race has the place of each.
    const uint32_t boats = REX_LOAD_U32(0x829618CC);
    if (boats && Virtual(local, base, boats, 52) > 1) {
      const uint32_t each = Text(local, base, name::kRoot, {name::kGameConfig, name::kMode}) == "Race" ? REX_LOAD_U32(local.r3.u32 + 3880) : 0;
      place = each ? int(REX_LOAD_U32(each)) : -1;
    }
    ht::history::Mine().Finish(place);
    const auto boat = ht::upgrades::BoatName(base, ht::history::Followed());
    const auto b = ht::history::Mine().Of(boat);
    REXLOG_INFO("[ht-stats] {}: place {}, {} races, {} wins, {} podiums, {:.0f} m, {:.0f} km/h, {:.0f} s", boat, place, b.races, b.wins, b.podiums, b.metres, b.top * 3.6, b.seconds);
  }
  rex_original_sub_8227EA50(ctx, base);
}
