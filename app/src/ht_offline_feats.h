#pragma once
// Five skins asked for a Gold in a race of Xbox LIVE (Cutthroat, Razorback, Rad Hazard, Whiplash and Psyclone), and there is
// no Xbox LIVE any more. The game names a feat by track, mode, boat and where it was done, "SewersRaceCutthroatLocal" or
// "...Online", and the save keeps one bit for each feat UnlockDB asks for. A Gold won alone or in split screen now counts for
// the online one of the same track and boat too. Nothing else opens: the other skins ask for no feat of that kind, and the
// credits have no part in it. The texts of the five lose their "Xbox LIVE multiplayer" here, in every language.
#include <map>
#include <string>
#include <string_view>

#include "ht_economy.h"
#include "ht_native_menu.h"

namespace ht::offline_feats {
inline constexpr std::string_view kHere = "Local", kOnline = "Online";
// The bit of the online twin of a feat, or 0: (manager, name).
inline uint64_t Twin(const PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t name);
}  // namespace ht::offline_feats

// "Which bit is this feat?": (manager, name); 0 when nothing asks for it.
REX_EXTERN(rex_original_sub_821FD958);
inline uint64_t ht::offline_feats::Twin(const PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t name) {
  auto text = reworked::Read(base, name);
  if (!text.ends_with(kHere)) return 0;
  text.replace(text.size() - kHere.size(), kHere.size(), kOnline);
  PPCContext ask = ctx;
  ask.r1.u32 -= 512;
  ask.r3.u64 = manager;
  ask.r4.u64 = menu_screens::Object(ctx, base, text);
  rex_original_sub_821FD958(ask, base);
  return ask.r3.u64;
}
REX_HOOK_RAW(sub_821FD958) {
  const PPCContext local = ctx;
  rex_original_sub_821FD958(ctx, base);
  if (!ht::economy::g_feat_done) return;
  const uint64_t twin = ht::offline_feats::Twin(local, base, local.r3.u32, local.r4.u32);
  if (twin) REXLOG_INFO("[ht-feats] {} counts as online too", ht::reworked::Read(base, local.r4.u32));
  ctx.r3.u64 |= twin;
}
// "This feat was done": (manager, name, who hears what it opens).
REX_EXTERN(rex_original_sub_821FC988);
REX_HOOK_RAW(sub_821FC988) {
  const ht::economy::Within done(ht::economy::g_feat_done);
  rex_original_sub_821FC988(ctx, base);
}
// "What would these open?": (manager, credits, feats).
REX_EXTERN(rex_original_sub_821FCBC0);
REX_HOOK_RAW(sub_821FCBC0) {
  const ht::economy::Within done(ht::economy::g_feat_done);
  rex_original_sub_821FCBC0(ctx, base);
}
// "Was it done before?": (manager, name). Only when its twin was too, or a feat done in an older version would never count.
REX_EXTERN(rex_original_sub_821FCA40);
REX_HOOK_RAW(sub_821FCA40) {
  const PPCContext local = ctx;
  rex_original_sub_821FCA40(ctx, base);
  if (!ctx.r3.u32 || !ht::offline_feats::Twin(local, base, local.r3.u32, local.r4.u32)) return;
  auto text = ht::reworked::Read(base, local.r4.u32);
  text.replace(text.size() - ht::offline_feats::kHere.size(), ht::offline_feats::kHere.size(), ht::offline_feats::kOnline);
  PPCContext ask = local;
  ask.r1.u32 -= 512;
  ask.r4.u64 = ht::menu_screens::Object(local, base, text);
  rex_original_sub_821FCA40(ask, base);
  ctx.r3.u64 = ask.r3.u64;
}
