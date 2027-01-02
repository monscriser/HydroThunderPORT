#pragma once
// Where the game tells what the statistics count: the start of an event (ht_reworked.h), every step of an engine
// (ht_upgrades_hooks.h), the menus (ht_garage_live.h) and the end of an event, here. Only the boat of the first player.
#include "ht_challenges.h"
#include "ht_fx_options.h"
#include "ht_history.h"
#include "ht_notice.h"
#include "ht_options.h"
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
// The challenge of the day, when an event ends.
inline std::string TaskWords(const challenges::Task& t) {
  std::string track;
  if (t.track >= 0) for (const auto& k : fx::kTracks) if (std::string_view(k.name) == challenges::kTrackIds[t.track]) track = options::Tr(k.pt, k.en, k.es);
  return challenges::Words(t, track, [](const char* pt, const char* en, const char* es) { return options::Tr(pt, en, es); });
}
inline void Challenge(const PPCContext& ctx, uint8_t* base, int place) {
  using namespace reworked;
  const uint32_t config = Child(ctx, base, name::kRoot, {name::kGameConfig});
  const auto race = Mine().Last();
  const int level = Chosen(ctx, base);  // 0 Expert, 1 Pro, 2 Novice, 3 Insane
  const challenges::Event e{Text(ctx, base, config, {name::kMode}), Text(ctx, base, config, {name::kTrack}), level == 1 ? 1 : level == 0 || level == kInsane ? 2 : 0, place, race.top * 2.236936, race.seconds, race.metres};
  auto& all = challenges::Mine();
  const auto before = all.Today();
  const auto paid = all.Ended(e);
  const auto now = all.Today();
  REXLOG_INFO("[ht-day] {} {} level {} place {} {:.0f} mph {:.0f} s {:.0f} m: challenge {} {:.1f} of {:.0f}, paid {} and {}", e.mode, e.track, e.level, place, e.mph, e.seconds, e.metres, now.number + 1, now.done, now.goal, paid.credits, paid.points);
  if (rex::cvar::GetFlagByName("ht_daily_challenge") == "false" && !paid.credits) return;
  if (paid.credits) notice::Say(options::Tr("Desafio do dia cumprido!", "Daily challenge done!", "¡Reto del día cumplido!"), prizes::Words(paid.credits, paid.points, std::atoi(GameText()("0", "1", "2"))));
  else if (now.done > before.done && now.goal > 1) notice::Say(options::Tr("Desafio do dia", "Daily challenge", "Reto del día"), std::to_string(int(now.done)) + options::Tr(" de ", " of ", " de ") + std::to_string(int(now.goal)));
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
    ht::history::Challenge(local, base, place);
    const auto boat = ht::upgrades::BoatName(base, ht::history::Followed());
    const auto b = ht::history::Mine().Of(boat);
    REXLOG_INFO("[ht-stats] {}: place {}, {} races, {} wins, {} podiums, {:.0f} m, {:.0f} km/h, {:.0f} s", boat, place, b.races, b.wins, b.podiums, b.metres, b.top * 3.6, b.seconds);
  }
  rex_original_sub_8227EA50(ctx, base);
}
