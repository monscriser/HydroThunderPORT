#pragma once
// The economy of Reworked inside the game: one balance, and the player picks what to buy. In Original only the skins are
// bought: those of the mods whose author asked for it, and with the cheat those of the feats (Wallet::Follow).
//
// The game's unlock manager (global 829618C4) opens an item of UnlockDB when the credits earned in a life reach its
// level. Every question about it ends in sub_821FD7E8(manager, item, credits, feats). Here the credits it compares are
// "enough" for what is owned or free and "none" for the rest, so its other conditions (the feats of the skins) stay,
// and an amount reached opens nothing. The credits of a life go on in the save as they are (ht_wallet.h).

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "ht_reworked.h"
#include "ht_autopilot.h"
#include "ht_diag.h"
#include "ht_prizes.h"
#include "ht_wallet.h"

namespace ht::economy {
using namespace ht::reworked;
inline constexpr uint32_t kManager = 0x829618C4, kDatabase = 0x820D7FD8, kUnlockables = 0x820E8B18, kCredits = 0x820E8BC4,
                          kType = 0x820CBC68, kTrack = 0x820E67E0;

// "Body:Dam", "Race:Asgard", "Slalom:Asgard:CourseC".
inline std::string Key(const PPCContext& ctx, uint8_t* base, uint32_t item) {
  const auto type = Text(ctx, base, item, {kType});
  if (!type.empty()) return type + ":" + Text(ctx, base, item, {name::kName});
  const auto mode = Text(ctx, base, item, {name::kMode});
  if (mode.empty()) return {};
  const auto course = Text(ctx, base, item, {name::kCourse});
  return mode + ":" + Text(ctx, base, item, {kTrack}) + (course.empty() ? "" : ":" + course);
}
inline int LevelOf(const PPCContext& ctx, uint8_t* base, uint32_t item) {
  const uint32_t credits = Child(ctx, base, item, {kCredits});
  return REX_LOAD_U32(credits) == 1 ? int(REX_LOAD_U32(credits + 8)) : 0;
}
// Pictures and clothes for the profile of the console are not for sale: they come with the credits of a life, and pay some (ht_prizes.h).
inline bool Sold(const std::string& key) { return !key.starts_with("AvatarAward:") && !key.starts_with("GamerPic:"); }

inline std::vector<wallet::Item> Items(const PPCContext& ctx, uint8_t* base, uint32_t manager) {
  std::vector<wallet::Item> items;
  const uint32_t list = Child(ctx, base, REX_LOAD_U32(manager + 24) + 96, {kDatabase, kUnlockables});
  for (uint32_t i = 0, n = Count(base, list); i < n; ++i) {
    const uint32_t item = sub_8215F878_call(ctx, base, list, i);
    if (auto key = Key(ctx, base, item); !key.empty() && Sold(key)) items.push_back({std::move(key), LevelOf(ctx, base, item)});
  }
  return items;
}

// What is for sale, by the key of the text the game shows for it when it is locked: Unlock_Race_Asgard_Info in the
// footer, the same with _Short on the lock. The names are in the language of the game.
struct Offer { std::string item, name; int price = 0; bool special = false; };  // special: sold only with the cheat
struct Shelf { std::map<std::string, Offer> offers; Offer picked; };  // picked: the locked one on screen
inline Shelf& Shop() { static Shelf shelf; return shelf; }
inline void Fill(const PPCContext& ctx, uint8_t* base, const std::function<std::string(const std::string&)>& text) {
  const uint32_t manager = REX_LOAD_U32(kManager);
  if (!Shop().offers.empty() || !manager || !REX_LOAD_U32(manager + 24)) return;
  const auto items = Items(ctx, base, manager);
  std::map<std::string, int> races, boats;
  for (const auto& item : items) if (item.key.starts_with("Race:")) races[item.key.substr(5)] = item.level; else if (item.key.starts_with("Body:")) boats[item.key.substr(5)] = wallet::Price(item.level);
  for (const auto& item : items) {
    if (!mode::Reworked() && !item.key.starts_with("Skin:")) continue;
    if (item.level <= 0 && !item.key.starts_with("Skin:")) continue;
    std::vector<std::string> part;
    std::istringstream in(item.key);
    for (std::string one; std::getline(in, one, ':');) part.push_back(one);
    if (part.size() < 2) continue;
    std::string id, name;
    if (part[0] == "Body") { id = part[1]; name = text("BoatBody_" + paint::FileName(part[1])); }
    else if (part[0] == "Championship") { id = part[1]; name = text("Option_Championship_" + part[1]); }
    else if (part[0] == "Skin" && part[1].starts_with("Mod_")) {  // ht_mods.h puts them in UnlockDB
      name = text("Body_" + part[1].substr(0, part[1].rfind("Skin"))) + " - " + text("Skin_" + part[1]);
      Shop().offers["Unlock_" + part[1] + "_Info"] = {item.key, name, wallet::SkinPrice(part[1].back() - '0', wallet::SkinTier ? wallet::SkinTier(part[1]) : std::string())};
      continue;
    }
    else if (part[0] == "Skin") {  // of the game: from a special feat, or with credits when the cheat is on
      const auto at = part[1].rfind("Skin");
      if (at == std::string::npos) continue;
      name = text("BoatBody_" + paint::FileName(part[1].substr(0, at))) + " - " + text("BoatSkin_" + part[1].substr(0, at) + part[1].substr(at + 4));
      std::replace(name.begin(), name.end(), '\n', ' ');
      Shop().offers["Unlock_" + part[1] + "_Info"] = {item.key, name, wallet::SpecialPrice(std::atoi(part[1].c_str() + at + 4), boats[part[1].substr(0, at)]), true};
      continue;
    }
    else {
      id = part[0] + "_" + (part.size() > 2 ? part[2] + "_" : "") + part[1];
      name = text("Option_Track_" + part[1]) + " (" + text("Option_Mode_" + part[0]);
      if (part.size() > 2) name += ", " + text("Option_Course_" + part[0] + part[2].substr(6));  // CourseA
      name += ")";
    }
    std::replace(name.begin(), name.end(), '\n', ' ');
    Shop().offers["Unlock_" + id + "_Info"] = {item.key, name, wallet::ItemPrice(item.key, item.level, part[0] == "Body" || part[0] == "Championship" ? 0 : races[part[1]])};
  }
  REXLOG_INFO("[ht-wallet] {} items for sale", Shop().offers.size());
}
// The offer behind a text of the game, when it is still for sale.
inline const Offer* Asked(std::string_view key) {
  if (key.ends_with("_Short")) key.remove_suffix(6);
  const auto at = Shop().offers.find(std::string(key));
  return at == Shop().offers.end() || wallet::Mine().Owns(at->second.item) || (at->second.special && !REXCVAR_GET(ht_cheat_specials)) ? nullptr : &at->second;
}

inline thread_local bool g_loading = false;  // the save is being read
inline thread_local bool g_showing = false;  // the counter on the screen asks
inline thread_local bool g_feat_done = false;  // a feat was done: one of here counts for the online one (ht_offline_feats.h)
struct Within {
  bool& flag;
  bool before;
  explicit Within(bool& f, bool to = true) : flag(f), before(f) { flag = to; }
  ~Within() { flag = before; }
};
}  // namespace ht::economy

// "Is it open with these credits and feats?": (manager, item, credits, feats).
REX_EXTERN(rex_original_sub_821FD7E8);
REX_HOOK_RAW(sub_821FD7E8) {
  {
    const PPCContext local = ctx;
    const auto key = ht::economy::Key(local, base, local.r4.u32);
    if (key.starts_with("Skin:") && (key.starts_with("Skin:Mod_") || ht::wallet::Mine().Owns(key))) { ctx.r3.u64 = ht::wallet::Mine().Owns(key); return; }  // bought, or given by the save editor
    if (ht::autopilot::OpenAll() && (key.starts_with("Race:") || key.starts_with("Slalom:") || key.starts_with("TimeTrial:") || key.starts_with("Championship:"))) { ctx.r3.u64 = 1; return; }
    if (ht::mode::Reworked())
      ctx.r5.u64 = !ht::economy::Sold(key) ? uint64_t(std::min<int64_t>(0x7FFFFFFF, ht::prizes::Scaled(local.r5.s32)))
                   : ht::economy::LevelOf(local, base, local.r4.u32) <= 0 || ht::wallet::Mine().Owns(key) ? 0x7FFFFFFF : 0;
  }
  const ht::economy::Within asked(ht::economy::g_feat_done, false);  // what an item asks for stays as it is
  rex_original_sub_821FD7E8(ctx, base);
}

// "Give this to the profile of the console": (player, name). The screen of the credits calls it as it shows the gift, and
// the text it asks for next says what the gift paid (ht_native_menu.h).
namespace ht::economy {
inline std::map<std::string, int>& GiftPaid() { static std::map<std::string, int> paid; return paid; }  // "Unlock_GamerPic": 100; the game's thread only
inline void Give(uint8_t* base, uint32_t name, const char* text) {
  if (!mode::Reworked()) return;
  const auto id = Read(base, name);
  const int paid = prizes::PayGift(id);
  if (!paid) return;  // the game gives again, at the start, all that is already open
  GiftPaid()[text] = paid;
  REXLOG_INFO("[ht-wallet] gift {} pays {}, balance {}", id, paid, wallet::Mine().Balance());
}
}  // namespace ht::economy
REX_EXTERN(rex_original_sub_8228AFE8);
REX_HOOK_RAW(sub_8228AFE8) {
  ht::economy::Give(base, ctx.r4.u32, "Unlock_AvatarAward");
  rex_original_sub_8228AFE8(ctx, base);
}
REX_EXTERN(rex_original_sub_8228B1D0);
REX_HOOK_RAW(sub_8228B1D0) {
  ht::economy::Give(base, ctx.r4.u32, "Unlock_GamerPic");
  rex_original_sub_8228B1D0(ctx, base);
}

// "These are the credits now": (manager, of a life, split screen, online). After a race, or from the save.
REX_EXTERN(rex_original_sub_821FC760);
REX_HOOK_RAW(sub_821FC760) {
  const PPCContext local = ctx;
  const int32_t before = int32_t(REX_LOAD_U32(local.r3.u32 + 8)), now = local.r4.s32;
  rex_original_sub_821FC760(ctx, base);
  auto& wallet = ht::wallet::Mine();
  if (!ht::mode::Reworked()) { wallet.Loaded(now); return; }
  if (!ht::economy::g_loading && now > before) {
    if (!wallet.Started()) wallet.Loaded(before);
    if (!wallet.Earned(now - before, now)) REXLOG_WARN("[ht-wallet] {} credits were not kept", now - before);
  } else {
    wallet.Loaded(now);
  }
  REXLOG_INFO("[ht-wallet] {} ({:08X}): life {} -> {}, balance {}, spent {}", ht::economy::g_loading ? "save" : "race", uint32_t(local.lr), before, now, wallet.Balance(), wallet.Spent());
}
// "Add these credits": (manager, credits, mode, ...). The screen of the results calls it many times while it counts.
REX_EXTERN(rex_original_sub_821FC7E8);
REX_HOOK_RAW(sub_821FC7E8) {
  const PPCContext local = ctx;
  if (ht::mode::Reworked() && !ht::wallet::Mine().Started())
    ht::wallet::Mine().Loaded(int32_t(REX_LOAD_U32(local.r3.u32 + 8)));
  rex_original_sub_821FC7E8(ctx, base);
  if (ht::mode::Reworked()) ht::wallet::Mine().Count(local.r4.s32);
  else ht::wallet::Mine().Loaded(int32_t(REX_LOAD_U32(local.r3.u32 + 8)));
}
// The save is written: (manager, its part of the save).
REX_EXTERN(rex_original_sub_821FD0C0);
REX_HOOK_RAW(sub_821FD0C0) {
  const int32_t life = int32_t(REX_LOAD_U32(ctx.r3.u32 + 8));
  rex_original_sub_821FD0C0(ctx, base);
  if (!ht::mode::Reworked()) return;
  auto& wallet = ht::wallet::Mine();
  if (!wallet.Settle(life)) REXLOG_WARN("[ht-wallet] the credits of the race were not kept");
  REXLOG_INFO("[ht-wallet] saved: life {}, balance {}, spent {}", life, wallet.Balance(), wallet.Spent());
}
// The save is read: (manager, its part of the save). What comes from there was earned before.
REX_EXTERN(rex_original_sub_821FD1D0);
REX_HOOK_RAW(sub_821FD1D0) {
  const ht::economy::Within loading(ht::economy::g_loading);
  rex_original_sub_821FD1D0(ctx, base);
}

// "How many credits?": the counters of the menus and of the results show the balance; the save, the life.
REX_EXTERN(rex_original_sub_821FC8B0);
REX_HOOK_RAW(sub_821FC8B0) {
  rex_original_sub_821FC8B0(ctx, base);
  if (ht::economy::g_showing && ht::mode::Reworked()) ctx.r3.u64 = uint64_t(std::max<int64_t>(0, ht::wallet::Mine().Balance()));
}
#define HT_SHOWS_BALANCE(function)                                  \
  REX_EXTERN(rex_original_##function);                              \
  REX_HOOK_RAW(function) {                                          \
    const ht::economy::Within showing(ht::economy::g_showing);      \
    rex_original_##function(ctx, base);                             \
  }
HT_SHOWS_BALANCE(sub_82213138)
HT_SHOWS_BALANCE(sub_822132C8)
// (sub_82271A68, which checks the achievements, asks too: those go on by the credits of a life.)

// "How far is the next one?": nothing comes by itself any more.
REX_EXTERN(rex_original_sub_821FCF68);
REX_HOOK_RAW(sub_821FCF68) {
  if (ht::mode::Reworked()) { ctx.r3.u64 = 0; return; }
  rex_original_sub_821FCF68(ctx, base);
}

// "What does this pay?": (manager, class or championship, place), one function for each mode. See EventPay.
namespace ht::economy {
inline uint64_t Prize(int pay) { return uint64_t(int64_t(REXCVAR_GET(ht_cheat_credits) && pay > 0 ? pay * 2 : pay)); }
inline int PayLevel(const std::string& level) { return level == "S" ? 2 : Rank(level); }
}
#define HT_PAY_HOOK(function)                                                                                         \
  REX_EXTERN(rex_original_##function);                                                                               \
  REX_HOOK_RAW(function) {                                                                                           \
    if (ht::mode::Reworked()) {                                                                                      \
      const auto level = ht::reworked::Read(base, ctx.r4.u32);                                                       \
      const PPCContext local = ctx;                                                                                  \
      using namespace ht::reworked;                                                                                  \
      const auto track = Text(local, base, name::kRoot, {name::kGameConfig, name::kTrack});                         \
      const int place = ctx.r5.s32;                                                                                  \
      const int pay = ht::wallet::TrackPay(ht::wallet::EventPay(level == "A" && Insane(local, base) ? kInsane : ht::economy::PayLevel(level), place), ht::wallet::TrackSeconds(track)); \
      REXLOG_INFO("[ht-wallet] {} class {} place {} pays {}", track, level, place, pay);                            \
      ctx.r3.u64 = ht::economy::Prize(pay);                                                                          \
      return;                                                                                                        \
    }                                                                                                                \
    rex_original_##function(ctx, base);                                                                              \
    ctx.r3.u64 = ht::economy::Prize(ctx.r3.s32);                                                                     \
  }
HT_PAY_HOOK(sub_821FC4B0)  // Race
HT_PAY_HOOK(sub_821FC5C0)  // Ring Master
HT_PAY_HOOK(sub_821FC648)  // Gauntlet
REX_EXTERN(rex_original_sub_821FC538);
REX_HOOK_RAW(sub_821FC538) {
  const PPCContext local = ctx;
  rex_original_sub_821FC538(ctx, base);
  if (!ht::mode::Reworked()) { ctx.r3.u64 = ht::economy::Prize(ctx.r3.s32); return; }
  using namespace ht::economy;
  const auto id = Read(base, local.r4.u32);  // ChampA1
  // The original pays its events too: 500, 1,000 or 2,000 each for the first place. From there, how many they are.
  PPCContext first = local;
  first.r1.u32 -= 512;
  first.r5.u64 = 0;
  rex_original_sub_821FC538(first, base);
  const int level = id.size() > 5 ? Rank(id.substr(5, 1)) : -1;
  if (level < 0) return;
  static constexpr int kEach[] = {2000, 1000, 500};
  const int pay = ht::wallet::ChampionshipPay(level, std::max(1, first.r3.s32 / kEach[level]), local.r5.s32);
  REXLOG_INFO("[ht-wallet] {} place {} pays {} (original {})", id, local.r5.s32, pay, ctx.r3.s32);
  ctx.r3.u64 = Prize(pay);
}
REX_EXTERN(rex_original_sub_821FC6D0);
REX_HOOK_RAW(sub_821FC6D0) {
  rex_original_sub_821FC6D0(ctx, base);
  if (ht::mode::Reworked() && ctx.r3.s32 > 0) ctx.r3.u64 = ht::wallet::kDuckPay;
  ctx.r3.u64 = ht::economy::Prize(ctx.r3.s32);
}

// Bench only: HT_BOOT_TEST=1 with HT_TEST_FINISH=<place, 0 first>:<seconds> ends a race by itself, to see what it pays.
// A third number, :1, only marks the first player as arrived (:2, the first two) and lets the game end the event: a championship and a feat need that.
namespace ht::economy {
struct TestFinish { int place = -1; double seconds = 0; int arrive = 0; };
inline const TestFinish& Finish() {
  static const TestFinish finish = [] {
    TestFinish f;
    const char *test = std::getenv("HT_BOOT_TEST"), *text = std::getenv("HT_TEST_FINISH");
    if (!test || !text || std::sscanf(text, "%d:%lf:%d", &f.place, &f.seconds, &f.arrive) < 2) f.place = -1;
    return f;
  }();
  return finish;
}
inline bool TimeUp() {  // asked in every frame of an event
  if (autopilot::End()) return true;
  if (Finish().place < 0) return false;
  static std::chrono::steady_clock::time_point last{}, first{};
  const auto now = std::chrono::steady_clock::now();
  if (now - last > std::chrono::seconds(2)) first = now;  // another one
  last = now;
  return std::chrono::duration<double>(now - first).count() > Finish().seconds;
}
}
// Race, Ring Master, Gauntlet and Rubber Ducky each have their own "is it over?" and "in which place?".
#define HT_TEST_OVER(function, players)                                                                                      \
  REX_EXTERN(rex_original_##function);                                                                               \
  REX_HOOK_RAW(function) {                                                                                           \
    const bool up = ht::economy::TimeUp();                                                                           \
    for (int i = 0; up && i < ht::economy::Finish().arrive; ++i) REX_STORE_U8(REX_LOAD_U32(ctx.r3.u32 + players) + 304 * i + 224, 1); \
    rex_original_##function(ctx, base);                                                                              \
    if (up && !ht::economy::Finish().arrive) ctx.r3.u64 = 1;                                                         \
    if (ctx.r3.u8) ht::diag::Telemetry::Finished(), ht::autopilot::Over();                                                                  \
  }
#define HT_TEST_PLACE(function)                                                                                      \
  REX_EXTERN(rex_original_##function);                                                                               \
  REX_HOOK_RAW(function) {                                                                                           \
    rex_original_##function(ctx, base);                                                                              \
    if (ht::economy::Finish().place >= 0) ctx.r3.u64 = uint64_t(ht::economy::Finish().place);                        \
  }
HT_TEST_OVER(sub_82242BE8, 3856)
HT_TEST_OVER(sub_8223FED0, 3848)
HT_TEST_OVER(sub_8223D6A0, 3884)
HT_TEST_PLACE(sub_82242398)
HT_TEST_PLACE(sub_8223FBD0)
HT_TEST_PLACE(sub_8223D2A8)
