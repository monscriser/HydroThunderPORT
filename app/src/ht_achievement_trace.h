#pragma once

// Says in the log why the game did or did not award an achievement. The original functions run as they are (what is asked
// of them meanwhile: ht_offline_wins.h), and the lines are written only under HT_BOOT_TEST=1. The game's own order is
//   sub_82271A68(player)        checks the criteria kept in the save
//   sub_82272128(player, name)  queues one award, or refuses it
//   sub_82272298()              gives the queued awards to the system
#include <cstdlib>
#include <cstring>

#include <rex/hook.h>
#include <rex/logging.h>

#include "ht_offline_wins.h"
#include "hydrothunder_init.h"

namespace ht {
inline bool AchievementTrace() {
  static const bool on = [] {
    const char* test = std::getenv("HT_BOOT_TEST");
    return test && !std::strcmp(test, "1");
  }();
  return on;
}
}  // namespace ht

REX_EXTERN(rex_original_sub_82271A68);
REX_HOOK_RAW(sub_82271A68) {
  if (ht::AchievementTrace()) REXLOG_INFO("[ht-achievement] checking the criteria of player {}", ctx.r3.u32);
  ht::g_checking_achievements = true;
  rex_original_sub_82271A68(ctx, base);
  ht::g_checking_achievements = false;
}

REX_EXTERN(rex_original_sub_82272128);
REX_HOOK_RAW(sub_82272128) {
  const uint32_t player = ctx.r3.u32, name = ctx.r4.u32;
  rex_original_sub_82272128(ctx, base);
  if (!ht::AchievementTrace()) return;
  std::string words;
  for (uint32_t i = 0; i < 28; ++i) words += fmt::format("{:02x}", base[name + i]);
  REXLOG_INFO("[ht-achievement] player {} name {} queued={}", player, words, ctx.r3.u32);
}

REX_EXTERN(rex_original_sub_82272298);
REX_HOOK_RAW(sub_82272298) {
  rex_original_sub_82272298(ctx, base);
  if (ht::AchievementTrace()) REXLOG_INFO("[ht-achievement] awards handed over, result {}", ctx.r3.u32);
}
