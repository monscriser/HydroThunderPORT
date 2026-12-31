#pragma once
// Taste My Wake asked for ten wins online, and there is no online any more. The game counts the wins of each way to play
// apart (SinglePlayer, LocalMultiplayer, OnlineMultiplayer, in the save), and those of split screen were never looked at.
// While it checks the achievements, sub_82271A68 (ht_achievement_trace.h), its question about the online ones is answered
// with both. Nothing in the save changes. The text of the achievement is in ht_trophies.h.
#include <rex/hook.h>

#include "hydrothunder_init.h"

namespace ht { inline thread_local bool g_checking_achievements = false; }

// "How many races were won?": (statistics, way: 0 alone, 1 split screen, 2 online, where to put golds, silvers, bronzes).
REX_EXTERN(rex_original_sub_821FBB18);
REX_HOOK_RAW(sub_821FBB18) {
  const PPCContext local = ctx;
  rex_original_sub_821FBB18(ctx, base);
  if (!ht::g_checking_achievements || local.r4.u32 != 2) return;
  PPCContext split = local;
  split.r1.u32 -= 512;
  const uint32_t room = split.r1.u32 + 256;
  split.r4.u64 = 1;
  split.r5.u64 = room; split.r6.u64 = room + 4; split.r7.u64 = room + 8;
  rex_original_sub_821FBB18(split, base);
  REX_STORE_U32(local.r5.u32, REX_LOAD_U32(local.r5.u32) + REX_LOAD_U32(room));
}
