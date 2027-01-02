#pragma once
// The part of HydroThunderPORT that lives inside the game. The level of a race is in both modes; the rest only in Reworked.
//
// Difficulty. The original takes the level of a race from the class of the boat ("A" Expert, "B" Pro, "C" Novice in
// BoatBodyDB) and uses it for: the rivals (Novice 5 Pro + 10 Novice, Pro 4 Expert + 7 Pro + 4 Novice, Expert 10 Expert
// + 5 Pro), their speed and the target times (TuningDB), the credits and the trophy (UnlockDB) and the loading screen.
// All of these ask the race for its class with one virtual call (sub_82259230 action, sub_82259FE0 championship,
// sub_8225A538 split screen). Here the answer is the level the player picked. Reads that describe the boat itself
// (its physics, the class of each rival) keep the boat's own class.
// The level is one more row of the game's own list of options, "Difficulty", so arrows, focus, sounds and the last
// choice are the game's.
#include "ht_paint_store.h"
#include "ht_balance.h"
#include "ht_upgrades.h"
#include "ht_akjb.h"
#include "ht_last_choice.h"
#include "ht_lan.h"
#include "ht_mode.h"
#include "ht_nxr_trace.h"
#include <array>
#include <cstdlib>
#include <string>
#include <vector>

namespace ht::fx { inline void Expect(const std::string& track); inline void Hold(bool race); }  // ht_fx_shaders.h
namespace ht::reworked {
namespace name {  // strings of the game, by address
constexpr uint32_t kRoot = 0x82960698, kGameConfig = 0x820E67D4, kBoatConfig = 0x820E6780, kLast = 0x820EC93C,
                   kProperties = 0x820CBCB8, kBody = 0x820E65D0,
                   kMode = 0x820E67F8, kCourse = 0x820E6828, kTrack = 0x820E67E0, kChampionship = 0x820E76C4,
                   kIsChampionship = 0x820E6800, kClass = 0x820EA61C, kName = 0x820CBC98, kValue = 0x820CBD1C;
}
inline constexpr const char* kLevels = "ABCI";  // Expert, Pro, Novice: the order of the original "highest class wins"; Insane
// Insane: the race of Expert, rivals and all, but the player's boat blows up when it touches a wall (sub_8224FFD0).
inline constexpr int kInsane = 3;

inline akjb::Value LevelRow() {
  using akjb::Value;
  auto row = Value::Map();
  std::vector<Value> choices;
  for (const char* level : {"C", "B", "A", "I"}) {
    if (level[0] == 'I' && !mode::Reworked()) continue;  // Insane is of Reworked
    auto choice = Value::Map();
    choice.Set("StringID", Value::Text(std::string("Common_Difficulty") + level));
    choice.Set("Value", Value::Text(level));
    choices.push_back(std::move(choice));
  }
  row.Set("Choices", Value::List(std::move(choices)));
  row.Set("Name", Value::Text("Difficulty"));
  row.Set("StringID", Value::Text("Option_Difficulty"));
  return row;
}
inline bool RemoveEntities(akjb::Value& v, std::initializer_list<std::string_view> names) {
  bool changed = false;
  if (v.kind == akjb::Value::kList)
    changed = std::erase_if(v.list, [&](akjb::Value& x) {
      const auto* n = x.Find("name");
      if (n) for (auto name : names) if (n->text == name) return true;
      return false;
    }) != 0;
  for (auto& x : v.list) changed |= RemoveEntities(x, names);
  for (auto& [key, x] : v.map) changed |= RemoveEntities(x, names);
  return changed;
}
template <typename F>
void EachEntity(akjb::Value& v, const F& f) {
  if (v.Find("name") && v.Find("type")) f(v);
  for (auto& x : v.list) EachEntity(x, f);
  for (auto& [key, x] : v.map) EachEntity(x, f);
}
inline bool Has(std::span<const uint8_t> data, std::string_view text) {
  return std::string_view(reinterpret_cast<const char*>(data.data()), data.size()).find(text) != std::string_view::npos;
}
// The menus, in both modes (ht_native_menu.h).
inline std::vector<uint8_t> (*MenuChange)(std::span<const uint8_t>) = nullptr;
// The boats that are mods (ht_mods.h): puts them in a database being read. False when it is not one of theirs.
inline bool (*ModChange)(akjb::Value&) = nullptr;
inline bool (*ModData)(std::span<const uint8_t>) = nullptr;
// The new data for a tree of the game, or nothing when it stays as it is.
inline std::vector<uint8_t> Change(std::span<const uint8_t> data) {
  const bool options = Has(data, "LiveCreateMatch") && Has(data, "SlalomCourse") && Has(data, "Option_Skin");
  const bool screen = Has(data, "BoatConfigTemplate") && Has(data, "DifficultyText1");
  const bool list = Has(data, "AkBoatConfigEntity") && Has(data, "TopSpeedStat");
  const bool mods = ModData && ModData(data);
  const bool badge = Has(data, "AkDifficultyImageEntity") && Has(data, "Loading Screen");
  const bool ship = mode::Reworked() && Has(data, "PlayAnimation1 Firsthover");  // the track Area 51
  if (!options && !screen && !list && !mods && !badge && !ship) return {};
  akjb::Reader reader(data);
  auto tree = reader.Read();
  if (!tree) return {};
  bool changed = false;
  if (options)
    if (auto* boats = tree->At({"AkDBAsset", "BoatConfig"}); boats && boats->kind == akjb::Value::kList) {
      boats->list.push_back(LevelRow());
      changed = true;
    }
  if (mods) changed |= ModChange(*tree);
  if (badge)  // these screens are read only once, so the name of the badge of Expert is asked by a key of ours (ht_native_menu.h)
    EachEntity(*tree, [&](akjb::Value& e) {
      auto* id = e.At({"data", "Properties", "A String ID"});
      if (id && id->text == "Common_DifficultyA") { *id = akjb::Value::Text("Common_DifficultyX"); changed = true; }
    });
  if (screen) changed |= RemoveEntities(*tree, {"DifficultyImage1", "DifficultyText1"});
  // The first spaceship of Area 51 came down again for every boat that went by, from the start: it vanished and began anew in front of
  // the player. The script of the second one leaves the rivals out; so does the first now.
  if (ship)
    EachEntity(*tree, [&](akjb::Value& scene) {
      if (scene.Find("name")->text != "UFO" || scene.Find("type")->text != "AkSceneEntity") return;
      EachEntity(scene, [&](akjb::Value& e) {
        auto* p = e.At({"data", "Properties"});
        if (!p || e.Find("type")->text != "AkTriggerPlaneEntity") return;
        p->Set("Accept AI", akjb::Value::Bool(false));
        p->Set("Reject AI", akjb::Value::Bool(true));
        changed = true;
      });
    });
  if (list)  // room for the third row: the four bars of the boat go one row down
    EachEntity(*tree, [&](akjb::Value& e) {
      const auto& n = e.Find("name")->text;
      auto* p = e.At({"data", "Properties"});
      if (!p || (!n.ends_with("Stat") && !(n.ends_with("Text") && p->Find("String ID") && p->Find("String ID")->text.starts_with("BoatConfig_02")))) return;
      for (const char* key : {"Position Y", "Y"})
        if (auto* y = p->Find(key); y && y->kind == akjb::Value::kInt) { y->bits += 74; changed = true; }
    });
  if (!changed) return {};
  auto out = akjb::Write(*tree);
  out.insert(out.end(), data.begin() + reader.used(), data.end());
  REXLOG_INFO("[ht-reworked] {} changed: {} -> {} bytes", options ? "options" : ship ? "Area 51's spaceship" : badge ? "loading screen" : mods ? "boats" : screen ? "boat screen" : "boat list", data.size(), out.size());
  return out;
}
}  // namespace ht::reworked

// Functions of the game used below. sub_822F8BC0 allocates, sub_822C43A8 frees; the others walk its property tree:
// 8215FA00 child by name, 8215F998 child by string, 8215F878 item of a list, 821600F8 text of a value,
// 821602C0 stores a text, 82120C08 assigns to a string.
#define HT_GUEST_CALL(name)                                                                                    \
  REX_EXTERN(name);                                                                                            \
  inline uint32_t name##_call(const PPCContext& from, uint8_t* base, uint32_t a, uint32_t b = 0, uint32_t c = 0) { \
    PPCContext ctx = from;                                                                                     \
    ctx.r1.u32 -= 512; /* below the red zone of the caller */                                                 \
    ctx.r3.u64 = a; ctx.r4.u64 = b; ctx.r5.u64 = c;                                                            \
    name(ctx, base);                                                                                           \
    return ctx.r3.u32;                                                                                         \
  }
HT_GUEST_CALL(sub_822F8BC0)
HT_GUEST_CALL(sub_822C43A8)
HT_GUEST_CALL(sub_8215FA00)
HT_GUEST_CALL(sub_8215F998)
HT_GUEST_CALL(sub_8215F878)
HT_GUEST_CALL(sub_82120C08)
HT_GUEST_CALL(sub_8215FBF8)
HT_GUEST_CALL(sub_8227C708)
HT_GUEST_CALL(sub_8215FCC0)
REX_EXTERN(rex_original_sub_821600F8);

namespace ht::reworked {
inline uint32_t TextOf(const PPCContext& from, uint8_t* base, uint32_t node) {
  PPCContext ctx = from;
  ctx.r1.u32 -= 512;
  ctx.r3.u64 = node;
  rex_original_sub_821600F8(ctx, base);
  return ctx.r3.u32;
}
inline std::string Read(uint8_t* base, uint32_t string) {
  const uint32_t size = REX_LOAD_U32(string + 16), room = REX_LOAD_U32(string + 20);
  if (size > 255) return {};
  const uint32_t at = room < 16 ? string : REX_LOAD_U32(string);
  std::string text;
  for (uint32_t i = 0; i < size; ++i) text += char(REX_LOAD_U8(at + i));
  return text;
}
inline uint32_t Child(const PPCContext& ctx, uint8_t* base, uint32_t node, std::initializer_list<uint32_t> path) {
  for (uint32_t key : path) node = sub_8215FA00_call(ctx, base, node, key);
  return node;
}
inline std::string Text(const PPCContext& ctx, uint8_t* base, uint32_t node, std::initializer_list<uint32_t> path) {
  return Read(base, TextOf(ctx, base, Child(ctx, base, node, path)));
}
inline uint32_t Count(uint8_t* base, uint32_t list) {
  if (REX_LOAD_U32(list) != 5) return 0;
  const uint32_t items = REX_LOAD_U32(list + 8);
  return (REX_LOAD_U32(items + 4) - REX_LOAD_U32(items)) / 16;
}
// A tree of the game as text, for the log of the bench.
inline std::string Dump(const PPCContext& ctx, uint8_t* base, uint32_t node, int depth = 0) {
  const uint32_t kind = REX_LOAD_U32(node), bits = REX_LOAD_U32(node + 8);
  if (kind == 1) return std::to_string(int32_t(bits));
  if (kind == 2) { float f; std::memcpy(&f, &bits, 4); return std::to_string(f); }
  if (kind == 3) return bits >> 24 ? "true" : "false";
  if (kind == 4) return '"' + Read(base, TextOf(ctx, base, node)) + '"';
  if (kind < 5 || kind > 6 || depth > 6) return "<" + std::to_string(kind) + ">";
  std::string text = kind == 5 ? "[" : "{";
  const uint32_t n = kind == 5 ? Count(base, node) : REX_LOAD_U32(bits + 8);
  for (uint32_t i = 0; i < n && i < 64; ++i)
    if (kind == 5) text += Dump(ctx, base, sub_8215F878_call(ctx, base, node, i), depth + 1) + ", ";
    else {
      const uint32_t key = sub_8215FBF8_call(ctx, base, node, i);
      text += Read(base, key) + ": " + Dump(ctx, base, sub_8215FCC0_call(ctx, base, node, key), depth + 1) + ", ";
    }
  return text + (kind == 5 ? "]" : "}");
}
// A few constants the game has to be able to read: the name of the row and the levels as strings of the game.
struct Shared { uint32_t difficulty = 0; std::array<uint32_t, 4> level{}; };
inline const Shared& Guest(const PPCContext& ctx, uint8_t* base) {
  static const Shared shared = [&] {
    Shared s;
    const uint32_t at = sub_822F8BC0_call(ctx, base, 160);
    for (uint32_t i = 0; i < 160; ++i) REX_STORE_U8(at + i, 0);
    for (uint32_t i = 0; i < s.level.size(); ++i) {
      s.level[i] = at + i * 32;
      REX_STORE_U8(s.level[i], uint8_t(kLevels[i]));
      REX_STORE_U32(s.level[i] + 16, 1);
      REX_STORE_U32(s.level[i] + 20, 15);
    }
    s.difficulty = at + 128;
    for (uint32_t i = 0; i < 10; ++i) REX_STORE_U8(s.difficulty + i, uint8_t("Difficulty"[i]));
    return s;
  }();
  return shared;
}
inline int Rank(const std::string& level) {  // 0 Expert, 1 Pro, 2 Novice, 3 Insane, -1 none
  if (level == "I") return mode::Reworked() ? kInsane : 0;  // Original had it for a while: Expert there
  return level.size() == 1 && level[0] >= 'A' && level[0] <= 'C' ? level[0] - 'A' : -1;
}
// Championships and Ring Master have a level of their own (the event, the course); the others use the row.
inline int Fixed(const PPCContext& ctx, uint8_t* base) {
  const uint32_t config = Child(ctx, base, name::kRoot, {name::kGameConfig});
  const auto mode = Text(ctx, base, config, {name::kMode});
  const uint32_t flag = Child(ctx, base, config, {name::kIsChampionship});
  if (mode == "Championship" || (REX_LOAD_U32(flag) == 3 && REX_LOAD_U8(flag + 8))) {
    const auto event = Text(ctx, base, config, {name::kChampionship});  // ChampA1
    return event.starts_with("Champ") && event.size() > 5 ? Rank(event.substr(5, 1)) : -1;
  }
  if (mode == "Slalom") {
    const auto course = Text(ctx, base, config, {name::kCourse});
    return course.starts_with("Course") ? Rank(course.substr(6)) : -1;
  }
  return -1;
}
// The level of the race: the one of the event, or the row the player set, which the game keeps in GameConfig.
inline int Chosen(const PPCContext& ctx, uint8_t* base) {
  if (lan::Active()) return -1;  // each player would have a level of their own: the game's own rule, the same for all
  const int fixed = Fixed(ctx, base);
  if (fixed >= 0) return fixed;
  const int row = Rank(Text(ctx, base, name::kRoot, {name::kGameConfig, Guest(ctx, base).difficulty}));
  // A split screen starts without the screen of the row when nobody opens it: the level last chosen.
  return row >= 0 ? row : Rank(Choices().Get(0, "Difficulty"));
}
inline bool Insane(const PPCContext& ctx, uint8_t* base) { return Chosen(ctx, base) == kInsane; }
// The one the game knows: Insane is Expert to it.
inline int Level(const PPCContext& ctx, uint8_t* base) {
  const int level = Chosen(ctx, base);
  return level == kInsane ? 0 : level;
}
inline void Answer(PPCContext& ctx, uint8_t* base, uint32_t out) {
  const auto boat_class = Read(base, out);
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  if (test) REXLOG_INFO("[ht-level] {}", Dump(ctx, base, Child(ctx, base, name::kRoot, {name::kGameConfig})));
  const int level = Level(ctx, base);
  if (level < 0) return;
  sub_82120C08_call(ctx, base, out, Guest(ctx, base).level[level], 1);
  const uint32_t config = Child(ctx, base, name::kRoot, {name::kGameConfig});
  REXLOG_INFO("[ht-level] mode={} track={} boat class={} level={}", Text(ctx, base, config, {name::kMode}),
              Text(ctx, base, config, {name::kTrack}), boat_class, kLevels[level]);
  ht::fx::Expect(Text(ctx, base, config, {name::kTrack}));
}
}  // namespace ht::reworked

// Every tree of the game goes through this parser: (reader, value, data, size).
REX_EXTERN(rex_original_sub_8215E220);
REX_HOOK_RAW(sub_8215E220) {
  if (ctx.r6.u32 > 8) {
    const std::span<const uint8_t> file(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(ctx.r5.u32)), ctx.r6.u32);
    std::vector<uint8_t> data;
    data = ht::reworked::Change(file);
    if (ht::reworked::MenuChange)
      if (auto more = ht::reworked::MenuChange(data.empty() ? file : std::span<const uint8_t>(data)); !more.empty()) data = std::move(more);
    if (!data.empty()) {
      const uint32_t copy = sub_822F8BC0_call(ctx, base, uint32_t(data.size()));
      if (copy) {
        std::memcpy(reinterpret_cast<uint8_t*>(REX_RAW_ADDR(copy)), data.data(), data.size());
        ctx.r5.u64 = copy;
        ctx.r6.u64 = data.size();
        rex_original_sub_8215E220(ctx, base);
        sub_822C43A8_call(ctx, base, copy);
        return;
      }
    }
  }
  rex_original_sub_8215E220(ctx, base);
}

// "What is the class of this race?": (mode, string to fill).
#define HT_LEVEL_HOOK(function)                                              \
  REX_EXTERN(rex_original_##function);                                              \
  REX_HOOK_RAW(function) {                                                          \
    const PPCContext from = ctx;                                                \
    rex_original_##function(ctx, base);                                             \
    PPCContext local = from;                                                    \
    ht::reworked::Answer(local, base, from.r4.u32);                             \
  }
HT_LEVEL_HOOK(sub_82259230)
HT_LEVEL_HOOK(sub_82259FE0)
HT_LEVEL_HOOK(sub_8225A538)

// The start of an event: race (82241F10), Ring Master (8223CFA0), Gauntlet (8223F9C8). From here on the game reads the
// class of each player's boat (+208, copied from the database when it loads) for the target times, the speed of the
// rivals, the records and the results, never for the boat itself: it becomes the level of the event.
namespace ht::reworked {
inline uint32_t Virtual(const PPCContext& from, uint8_t* base, uint32_t object, uint32_t slot, uint32_t a = 0) {
  PPCContext ctx = from;
  ctx.r1.u32 -= 512;
  ctx.r3.u64 = object;
  ctx.r4.u64 = a;
  ctx.ctr.u64 = REX_LOAD_U32(REX_LOAD_U32(object) + slot);
  REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
  return ctx.r3.u32;
}
inline void (*Started)(const PPCContext& ctx, uint8_t* base) = nullptr;  // ht_history_hooks.h
inline void SetPlayers(const PPCContext& ctx, uint8_t* base) {
  if (Started && mode::Reworked()) Started(ctx, base);
  const int level = Level(ctx, base);
  const uint32_t boats = REX_LOAD_U32(0x829618CC);
  if (level < 0 || !boats) return;
  for (uint32_t i = 0, n = Virtual(ctx, base, boats, 52); i < n; ++i) {
    const uint32_t boat = Virtual(ctx, base, boats, 56, i);
    if (!boat) continue;
    REXLOG_INFO("[ht-level] player {}: boat class={} level={}", i, Read(base, boat + 208), kLevels[level]);
    sub_82120C08_call(ctx, base, boat + 208, Guest(ctx, base).level[level], 1);
  }
}
}  // namespace ht::reworked
#define HT_START_HOOK(function)                  \
  REX_EXTERN(rex_original_##function);           \
  REX_HOOK_RAW(function) {                       \
    ht::reworked::SetPlayers(ctx, base);         \
    rex_original_##function(ctx, base);          \
  }
HT_START_HOOK(sub_82241F10)
HT_START_HOOK(sub_8223CFA0)
HT_START_HOOK(sub_8223F9C8)

namespace ht::reworked { inline thread_local bool g_duck = false; }  // the boat being asked about is the duck
// The class of the boat read straight from the database, in the three places where it stands for the level of the
// event: the rivals of a championship, its trophy, and which boats an event accepts. By return address.
REX_HOOK_RAW(sub_821600F8) {
  const uint32_t from = uint32_t(ctx.lr);
  if (from == 0x8221C940 || from == 0x8221D428 || from == 0x82228634) {
    const PPCContext local = ctx;
    rex_original_sub_821600F8(ctx, base);
    if (from == 0x82228634 && ht::reworked::Read(base, ctx.r3.u32) == "S" && !ht::reworked::g_duck) return;  // the ducks stay in their own mode
    int level = ht::reworked::Fixed(local, base);
    if (level < 0 && ht::reworked::g_duck) level = ht::reworked::Rank("C");
    if (level >= 0) ctx.r3.u64 = ht::reworked::Guest(local, base).level[level];
    return;
  }
  rex_original_sub_821600F8(ctx, base);
}

// The rubber duck was only for the matches of Xbox LIVE. In Reworked it is one more boat: SuperDuck, the one with a skin
// of its own (RubberDucky has only those of the teams).
// "Is this choice closed?": (screen, option, choice). In an event with a level of its own the row shows that level only.
REX_EXTERN(rex_original_sub_82228550);
REX_HOOK_RAW(sub_82228550) {
  {
    using namespace ht::reworked;
    const PPCContext local = ctx;
    if (Text(local, base, ctx.r4.u32, {name::kName}) == "Difficulty") {
      const int fixed = Fixed(local, base);
      ctx.r3.u64 = fixed >= 0 && Rank(Text(local, base, local.r5.u32, {name::kValue})) != fixed;
      return;
    }
    if (const auto skin = Text(local, base, local.r5.u32, {name::kValue}); ht::paint::OwnSkin(skin) && !ht::paint::Mine().Offers(skin)) { ctx.r3.u64 = 1; return; }
    g_duck = ht::mode::Reworked() && Text(local, base, local.r5.u32, {name::kValue}) == "SuperDuck";
  }
  rex_original_sub_82228550(ctx, base);
  ht::reworked::g_duck = false;
}
// "May this boat race in this mode?": (boats, boat, mode). Asked for every choice, and when a match opens, where the game
// puts its first boat in place of one that may not. A LAN match has none a player made: the others may not have it.
REX_EXTERN(rex_original_sub_821F0B08);
REX_HOOK_RAW(sub_821F0B08) {
  if (ht::lan::Active() && ht::reworked::Read(base, ctx.r4.u32).starts_with("Mod_")) { ctx.r3.u64 = 0; return; }
  rex_original_sub_821F0B08(ctx, base);
}

// Lists the rows of the screen: (screen, options), again for the options of each choice, so the paint of the boat comes
// right after the boat. Here the level goes between the two. The rows are pointers, from +648 to +652.
namespace ht::reworked { inline uint32_t& List() { static uint32_t screen = 0; return screen; } }  // the list on screen
namespace ht::reworked {
inline std::string& Shown() { static std::string boat; return boat; }  // the boat of the list that is on the screen
struct StatBars { bool on = false; uint32_t screen = 0; balance::Raised raised; upgrades::Levels levels = upgrades::kStock, limits = upgrades::kWhole; std::string name; int which = -1, factory = -1; };
inline StatBars& Bars() { static thread_local StatBars b; return b; }
// The bars on the screen (AkBoatStatEntity) that may show more than the boat came with: what the difficulty gives is orange,
// what was bought is green. `type`: the object it was, as its screen may be gone.
struct Stat { uint32_t screen = 0, type = 0; std::string boat; int which = 0, factory = 0, raised = 0, level = 0, limit = 0; };
struct Stats { std::mutex lock; std::map<uint32_t, Stat> all; };
inline Stats& OnScreen() { static auto* s = new Stats; return *s; }
inline thread_local int g_tick = -1;  // the bar being drawn
inline thread_local Stat g_stat;
inline thread_local int g_ticks = 0;
inline bool& NoLevel() { static bool on = false; return on; }  // the list being made is the one of the garage: no race, no level
inline int Raised(const balance::Raised& r, int which, int factory) { return r.any ? std::max(factory, r.bars[size_t(which)]) : factory; }
// Another difficulty: the same boats, with the bars they have in it.
inline void AgainBars(const PPCContext& ctx, uint8_t* base) {
  const int level = NoLevel() ? -1 : Chosen(ctx, base);
  std::lock_guard guard(OnScreen().lock);
  for (auto& [bar, s] : OnScreen().all) {
    if (REX_LOAD_U32(bar) != s.type) continue;
    s.raised = s.which < 2 ? Raised(balance::Of(s.boat, level), s.which, s.factory) : s.factory;
    REX_STORE_U32(bar + 204, uint32_t(upgrades::Bar(s.raised, s.level, s.limit)));
  }
}
}
// "Show the bars of this boat": (screen, choice). Every time another one comes to the screen.
REX_EXTERN(rex_original_sub_82228F48);
REX_HOOK_RAW(sub_82228F48) {
  const PPCContext local = ctx;
  const auto boat = ht::reworked::Text(local, base, local.r4.u32, {ht::reworked::name::kBody});
  auto& bars = ht::reworked::Bars();
  bars = {};
  bars.screen = local.r3.u32;
  if (ht::mode::Reworked()) {
    ht::reworked::Shown() = boat;
    bars.levels = ht::reworked::Choices().Get(0, "Stock:" + boat) == "1" ? ht::upgrades::kStock : ht::upgrades::Bought(boat);
    bars.limits = ht::upgrades::LimitsOf(boat);
  }
  bars.raised = ht::balance::Of(boat, ht::reworked::NoLevel() ? -1 : ht::reworked::Chosen(local, base));
  bars.on = true;
  {
    std::lock_guard guard(ht::reworked::OnScreen().lock);
    std::erase_if(ht::reworked::OnScreen().all, [&](const auto& s) { return s.second.screen == bars.screen; });
  }
  ht::reworked::g_stat.boat = boat;
  rex_original_sub_82228F48(ctx, base);
  bars.on = false;
}
// Inside it: "the name of entry i" and then "this number", for each of the four. What was bought fills the bar up to its end.
REX_EXTERN(rex_original_sub_8215FBF8);
REX_HOOK_RAW(sub_8215FBF8) {
  rex_original_sub_8215FBF8(ctx, base);
  if (auto& bars = ht::reworked::Bars(); bars.on) bars.name = ht::reworked::Read(base, ctx.r3.u32);
}
REX_EXTERN(rex_original_sub_82160058);
REX_HOOK_RAW(sub_82160058) {
  rex_original_sub_82160058(ctx, base);
  auto& bars = ht::reworked::Bars();
  if (!bars.on || bars.name.empty()) return;
  static constexpr const char* kNames[] = {"TopSpeed", "Acceleration", "Handling", "AirControl"};  // in the order of upgrades::Attribute
  for (size_t i = 0; i < std::size(kNames); ++i) if (bars.name == kNames[i]) {
    bars.which = int(i); bars.factory = ctx.r3.s32;
    ctx.r3.s64 = ht::upgrades::Bar(ht::reworked::Raised(bars.raised, int(i), ctx.r3.s32), bars.levels[i], bars.limits[i]);
  }
  bars.name.clear();
}
// "This many": (out, the bar, value). It comes right after the number above was read.
REX_EXTERN(rex_original_sub_822279E0);
REX_HOOK_RAW(sub_822279E0) {
  const uint32_t bar = ctx.r4.u32;
  rex_original_sub_822279E0(ctx, base);
  using namespace ht::reworked;
  auto& bars = Bars();
  std::lock_guard guard(OnScreen().lock);
  if (bars.on && bars.which >= 0) {
    const size_t i = size_t(bars.which);
    OnScreen().all[bar] = {bars.screen, REX_LOAD_U32(bar), g_stat.boat, bars.which, bars.factory, Raised(bars.raised, bars.which, bars.factory), bars.levels[i], bars.limits[i]};
  } else OnScreen().all.erase(bar);
  bars.which = -1;
}
// Draws a bar: ten pictures, one after the other, by sub_821368E0(renderer, ., picture, color, place, part). The yellow
// ones that the boat did not come with get a color that makes them orange or green.
REX_EXTERN(rex_original_sub_822278A0);
REX_HOOK_RAW(sub_822278A0) {
  using namespace ht::reworked;
  {
    std::lock_guard guard(OnScreen().lock);
    if (const auto at = OnScreen().all.find(ctx.r3.u32); at != OnScreen().all.end() && at->second.type == REX_LOAD_U32(ctx.r3.u32)) {
      const int ticks = int(REX_LOAD_U32(ctx.r3.u32 + 204));
      if (ticks > at->second.factory) { g_tick = 0; g_ticks = ticks; g_stat.factory = at->second.factory; g_stat.raised = at->second.raised; }
    }
  }
  rex_original_sub_822278A0(ctx, base);
  g_tick = -1;
}
REX_EXTERN(rex_original_sub_821368E0);
REX_HOOK_RAW(sub_821368E0) {
  if (ht::aspect::Below(ctx, base, ctx.r7.u32)) return;
  using namespace ht::reworked;
  if (g_tick >= 0) {
    const int i = g_tick++;
    if (i >= g_stat.raised && i < g_ticks) { REX_STORE_U8(ctx.r6.u32 + 1, 110); REX_STORE_U8(ctx.r6.u32 + 3, 60); }
    else if (i >= g_stat.factory && i < g_ticks) { REX_STORE_U8(ctx.r6.u32 + 2, 130); REX_STORE_U8(ctx.r6.u32 + 3, 30); }
  }
  rex_original_sub_821368E0(ctx, base);
}
REX_EXTERN(rex_original_sub_822750D0);
REX_HOOK_RAW(sub_822750D0) {
  const PPCContext local = ctx;
  using namespace ht::reworked;
  rex_original_sub_822750D0(ctx, base);
  const uint32_t screen = local.r3.u32;
  if (local.r4.u32 != screen + 616) return;
  List() = screen;
  const uint32_t rows = REX_LOAD_U32(screen + 648);
  if (REX_LOAD_U32(screen + 652) - rows != 12) return;
  const uint32_t second = REX_LOAD_U32(rows + 4), third = REX_LOAD_U32(rows + 8);
  if (Text(local, base, third, {name::kName}) != "Difficulty") return;
  if (NoLevel() || ht::lan::Active()) {  // the level is the last row: out
    REX_STORE_U32(screen + 652, rows + 8);
    return;
  }
  REX_STORE_U32(rows + 4, third);
  REX_STORE_U32(rows + 8, second);
}

// One level for everybody in a split screen, whose rows the game keeps apart for each player: the race has only one.
// Another choice of a row: (screen, row, step).
REX_EXTERN(rex_original_sub_822748F0);
REX_HOOK_RAW(sub_822748F0) {
  const PPCContext local = ctx;
  rex_original_sub_822748F0(ctx, base);
  using namespace ht::reworked;
  if (Fixed(local, base) >= 0) return;
  if (const auto level = Text(local, base, name::kRoot, {name::kGameConfig, Guest(local, base).difficulty}); Rank(level) >= 0) Choices().Set(0, "Difficulty", level);
  AgainBars(local, base);
}
// "What did this player choose here before?": (screen, name).
REX_EXTERN(rex_original_sub_822291E8);
REX_HOOK_RAW(sub_822291E8) {
  const PPCContext local = ctx;
  rex_original_sub_822291E8(ctx, base);
  using namespace ht::reworked;
  if (Read(base, local.r4.u32) != "Difficulty" || Fixed(local, base) >= 0) return;
  if (const int level = Rank(Choices().Get(0, "Difficulty")); level >= 0) ctx.r3.u64 = Guest(local, base).level[level];
}

// Remembers a choice while the game is open: (screen, name, value). Here it is also kept in the profile. The level of
// a course or championship is not a choice.
REX_EXTERN(rex_original_sub_82229248);
REX_HOOK_RAW(sub_82229248) {
  {
    const PPCContext local = ctx;
    const auto key = ht::reworked::Read(base, local.r4.u32);
    if (key == "Difficulty" && ht::reworked::Fixed(local, base) >= 0) return;
    if ((key == "Difficulty" || ht::mode::Reworked()) && !ht::reworked::Choices().Set(key == "Difficulty" ? 0 : REX_LOAD_U32(local.r3.u32 + 680), key, ht::reworked::Read(base, local.r5.u32)))
      REXLOG_WARN("[ht-choice] the profile did not take {}", key);
  }
  rex_original_sub_82229248(ctx, base);
}

namespace ht::reworked {
// The choice kept in the profile, when it is still offered and allowed (slot 64 of the screen: is it locked? Slot 60,
// which the game also asks, only tells the boats already seen: it starts a new profile with the first new one). True when it was written to `out`.
inline bool Restore(const PPCContext& local, uint8_t* base, const std::string& key) {
  const uint32_t screen = local.r3.u32, option = local.r4.u32;
  const bool shared = key == "Difficulty";
  auto saved = Choices().Get(shared ? 0 : REX_LOAD_U32(screen + 680), key);
  if (shared && saved == "I" && !mode::Reworked()) saved = "A";
  if (saved.empty() || (paint::OwnSkin(saved) && !paint::Mine().Offers(saved))) return false;
  const uint32_t last = sub_8215F878_call(local, base, Child(local, base, name::kRoot, {name::kLast}), REX_LOAD_U32(screen + 680));
  const uint32_t title = TextOf(local, base, Child(local, base, option, {name::kName}));
  if (!shared && !Read(base, TextOf(local, base, sub_8215F998_call(local, base, last, title))).empty()) return false;
  const uint32_t choices = Child(local, base, option, {0x820CBD2C});
  for (uint32_t i = 0, n = Count(base, choices); i < n; ++i) {
    const uint32_t value = TextOf(local, base, Child(local, base, sub_8215F878_call(local, base, choices, i), {name::kValue}));
    if (Read(base, value) != saved) continue;
    {
      PPCContext ask = local;
      ask.r1.u32 -= 512;
      ask.r3.u64 = screen; ask.r4.u64 = title; ask.r5.u64 = value;
      ask.ctr.u64 = REX_LOAD_U32(REX_LOAD_U32(screen) + 64);
      PPCContext& ctx = ask;
      REX_CALL_INDIRECT_FUNC(ctx.ctr.u32);
      if (ask.r3.u32 & 0xFF) { REXLOG_INFO("[ht-choice] {} {} is not allowed here", key, saved); return false; }
    }
    sub_82120C08_call(local, base, local.r5.u32, REX_LOAD_U32(value + 20) < 16 ? value : REX_LOAD_U32(value), uint32_t(saved.size()));
    REXLOG_INFO("[ht-choice] {} = {}", key, saved);
    return true;
  }
  REXLOG_INFO("[ht-choice] {} {} is not offered", key, saved);
  return false;
}
}  // namespace ht::reworked

// "What does this row start with?": (screen, option, string to fill). First the choice kept in the profile. A profile
// that never picked a level starts with the one of the last boat used, once; from there on only the row changes it.
REX_EXTERN(rex_original_sub_822292A8);
REX_HOOK_RAW(sub_822292A8) {
  const PPCContext local = ctx;
  rex_original_sub_822292A8(ctx, base);
  using namespace ht::reworked;
  const auto key = Text(local, base, local.r4.u32, {name::kName});
  if (key != "Difficulty" && !ht::mode::Reworked()) return;  // Original opens on the boat the game picks
  if (Restore(local, base, key)) { ctx.r3.u64 = 1; return; }
  if (key == "Body") {
    // The game goes to a boat never seen, every time the screen opens. The last one chosen comes first here.
    const uint32_t chosen = sub_8215F878_call(local, base, Child(local, base, name::kRoot, {name::kLast}), REX_LOAD_U32(local.r3.u32 + 680));
    const uint32_t title = TextOf(local, base, Child(local, base, local.r4.u32, {name::kName}));
    if (!Read(base, TextOf(local, base, sub_8215F998_call(local, base, chosen, title))).empty()) ctx.r3.u64 = 0;
    return;
  }
  if (key != "Difficulty") return;
  const uint32_t last = sub_8215F878_call(local, base, Child(local, base, name::kRoot, {name::kLast}), REX_LOAD_U32(local.r3.u32 + 680));
  if (Rank(Text(local, base, last, {Guest(local, base).difficulty})) >= 0) return;
  const uint32_t body = TextOf(local, base, Child(local, base, last, {name::kBody}));
  const uint32_t database = Child(local, base, REX_LOAD_U32(local.r3.u32 + 684) + 96, {0x820D7FD8});
  const int level = Rank(Text(local, base, sub_8215F998_call(local, base, database, body), {name::kClass}));
  REXLOG_INFO("[ht-level] first level of this profile: last boat {} -> {}", Read(base, body), level < 0 ? '-' : kLevels[level]);
  if (level < 0) return;
  sub_82120C08_call(local, base, local.r5.u32, Guest(local, base).level[level], 1);
  ctx.r3.u64 = 1;
}

// A boat touched something: (boat + 124, contact). The game measures the speed of the blow against the wall, and a player's
// boat blows up past its "Destruction Speed", 100 mph in every boat: hardly ever. In Insane that limit is a touch, for
// walls only: other boats, landings and a boat just put back on the water count as in Expert.
REXCVAR_DEFINE_DOUBLE(ht_insane_speed, 3.0, "Hydro Thunder", "Insane difficulty: speed of a blow against a wall that destroys the boat, in mph")
    .range(0.5, 100.0);
REX_EXTERN(rex_original_sub_8224FFD0);
REX_HOOK_RAW(sub_8224FFD0) {
  using namespace ht::reworked;
  const PPCContext local = ctx;
  const uint32_t boat = local.r3.u32 - 124, other = REX_LOAD_U32(local.r4.u32 + 8), pilot = REX_LOAD_U32(boat + 460);
  const float up = std::bit_cast<float>(REX_LOAD_U32(local.r4.u32 + 36));  // of the normal
  constexpr uint32_t kBoats = 4;
  if (!other || !pilot || REX_LOAD_U16(other + 714) == kBoats || std::abs(up) > 0.7f || REX_LOAD_U8(boat + 696) ||
      REX_LOAD_U8(boat + 705) || !Insane(local, base) || !(Virtual(local, base, pilot, 8) & 0xFF)) {
    rex_original_sub_8224FFD0(ctx, base);
    return;
  }
  const uint32_t limit = REX_LOAD_U32(boat + 276);
  const bool before = REX_LOAD_U8(boat + 702) != 0;
  REX_STORE_U32(boat + 276, std::bit_cast<uint32_t>(float(REXCVAR_GET(ht_insane_speed))));
  rex_original_sub_8224FFD0(ctx, base);
  REX_STORE_U32(boat + 276, limit);
  if (!before && REX_LOAD_U8(boat + 702)) REXLOG_INFO("[ht-insane] a wall (group {}, normal {:.2f})", REX_LOAD_U16(other + 714), up);
}

// The rivals of a race, once chosen: (mode, list of boats).
REX_EXTERN(rex_original_sub_82258C18);
REX_HOOK_RAW(sub_82258C18) {
  const PPCContext local = ctx;
  rex_original_sub_82258C18(ctx, base);
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  if (!test) return;
  using namespace ht::reworked;
  const uint32_t database = Child(local, base, REX_LOAD_U32(local.r3.u32 + 120) + 96, {0x820D7FD8});
  std::string rivals;
  int count[4] = {};
  for (uint32_t i = 0, n = Count(base, local.r4.u32); i < n; ++i) {
    const uint32_t body = TextOf(local, base, Child(local, base, sub_8215F878_call(local, base, local.r4.u32, i), {name::kProperties, name::kBody}));
    const auto boat = Read(base, body);
    const auto boat_class = Text(local, base, sub_8215F998_call(local, base, database, body), {name::kClass});
    if (const int rank = Rank(boat_class); rank >= 0) ++count[rank];
    rivals += boat + "(" + boat_class + ") ";
  }
  REXLOG_INFO("[ht-level] rivals: Expert {} Pro {} Novice {}: {}", count[0], count[1], count[2], rivals);
}

// The pace of the rivals of a race, set when it starts: (race). What it reads from TuningDB goes to the log of the bench.
REX_EXTERN(rex_original_sub_82243B18);
REX_HOOK_RAW(sub_82243B18) {
  const PPCContext local = ctx;
  ht::fx::Hold(true);
  rex_original_sub_82243B18(ctx, base);
  ht::HdWait(6000);  // the loading screen is still up: the track starts with its HD textures
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  if (!test) return;
  using namespace ht::reworked;
  const uint32_t race = local.r3.u32;
  uint32_t node = sub_8227C708_call(local, base, race);
  for (uint32_t key : {race + 3788, race + 124, race + 3816}) node = sub_8215F998_call(local, base, node, key);
  REXLOG_INFO("[ht-level] pace: track={} mode={} level={} {}", Read(base, race + 3788), Read(base, race + 124),
              Read(base, race + 3816), Dump(local, base, node));
}
