#pragma once
// Cheats, off unless the player asks. All are read while the game runs.
// Boost: the boat keeps its boost in seconds at +624 (16 at most) and sub_8224F0E8 takes the time of the frame from it;
// sub_82249E00 is the frame of a boat steered by a local player, whose boat is at +32.
// Skins: sub_821FCCE8(manager, type, name) answers "is it unlocked?" from the credits in the save. The save is not changed.
// Intro: sub_82267338 starts the title sequence and has the original's own "SkipTitleSequence": step 5, its end.
// Double credits: at the four questions "what does this pay?" (ht_economy.h).
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

#include "ht_lan.h"

REXCVAR_DEFINE_BOOL(ht_cheat_boost, false, "Hydro Thunder", "The boost never runs out");
REXCVAR_DEFINE_BOOL(ht_cheat_skins, false, "Hydro Thunder", "Every boat skin can be picked");
REXCVAR_DEFINE_BOOL(ht_cheat_specials, false, "Hydro Thunder", "Reworked: what needs a special feat can also be bought with credits (ht_economy.h)");
REXCVAR_DEFINE_BOOL(ht_cheat_intro, false, "Hydro Thunder", "The logos of the companies are not shown when the game opens");
REXCVAR_DEFINE_BOOL(ht_cheat_credits, false, "Hydro Thunder", "Every prize in credits is paid twice");

REX_EXTERN(rex_original_sub_82267338);
REX_HOOK_RAW(sub_82267338) {
  const uint32_t sequence = ctx.r3.u32;
  rex_original_sub_82267338(ctx, base);
  if (REXCVAR_GET(ht_cheat_intro) && sequence) REX_STORE_U32(sequence, 5);
}

REX_EXTERN(rex_original_sub_82249E00);
REX_HOOK_RAW(sub_82249E00) {
  ++ht::distance::g_frame;
  ht::TestBoatAt(ctx, base, ctx.r3.u32, REX_LOAD_U32(ctx.r3.u32 + 32));
  ht::TestPilot(ctx, base, ctx.r3.u32, REX_LOAD_U32(ctx.r3.u32 + 32));
  if (REXCVAR_GET(ht_cheat_boost) && !ht::lan::Active()) {
    const uint32_t boat = REX_LOAD_U32(ctx.r3.u32 + 32);
    if (boat) REX_STORE_U32(boat + 624, 0x41800000);  // 16.0f
  }
  rex_original_sub_82249E00(ctx, base);
}

REX_EXTERN(rex_original_sub_821FCCE8);
REX_HOOK_RAW(sub_821FCCE8) {
  const auto text = [&](uint32_t address) { return address ? reinterpret_cast<const char*>(REX_RAW_ADDR(address)) : ""; };
  const std::string type = text(ctx.r4.u32), name = text(ctx.r5.u32);
  rex_original_sub_821FCCE8(ctx, base);
  const bool skin = type.find("Skin") != std::string::npos;
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  if (test) {
    static thread_local std::set<std::string> seen;
    const auto line = type + " " + name + " " + std::to_string(ctx.r3.u32);
    if (seen.insert(line).second) REXLOG_INFO("[ht-unlock] {}", line);
  }
  if (skin && REXCVAR_GET(ht_cheat_skins)) ctx.r3.u64 = 1;
}
