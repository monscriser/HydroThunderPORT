#pragma once
// The paint of the player's boat inside the game. The game dresses a boat with the textures its skin names
// (sub_822514F8 for the boat, sub_822811D0 for each of its models, sub_8212F498 for each material). While it dresses the
// boat of a player here, the names are ours; the rivals keep the files of the game.
#include "ht_assets.h"
#include "ht_boat_sheet.h"
#include "ht_upgrades_hooks.h"

namespace ht::paint {
inline uint32_t Mark(const std::string& text) {
  uint64_t hash = 14695981039346656037ull;
  for (const unsigned char c : text) hash = (hash ^ c) * 1099511628211ull;
  return uint32_t(hash ^ hash >> 32);
}
inline std::string Name(const char* kind, const std::string& what) { char text[40]; std::snprintf(text, sizeof text, "Rw/%s/%08x", kind, Mark(what)); return text; }

// The design being tried in the garage: it is used instead of the one in the file.
struct Trial { std::string boat, skin, ready; bool on = false; };  // ready: the asset with its sheet, made aside (ht_garage_live.h)
inline Trial& Trying() { static Trial t; return t; }
inline bool OnTrial(const std::string& boat, const std::string& skin) { const auto& t = Trying(); return t.on && !t.ready.empty() && t.boat == boat && t.skin == skin; }
// The boat on show in the menus, by address.
inline uint32_t& OnShow() { static uint32_t boat = 0; return boat; }
inline bool Mirrors(const std::string& boat) {  // some paint of this boat has stickers: its model gives each side its own sheet
  for (const auto& [skin, design] : Mine().Get(boat).skins) if (!design.stickers.empty()) return true;
  return false;
}
// The boats of the game that carry the wide model now, by address.
inline std::map<uint32_t, bool>& Wide() { static std::map<uint32_t, bool> wide; return wide; }

struct Dressing { bool on = false, wide = false; std::string boat, skin, diffuse; int models = 0; };
inline Dressing& Now() { static thread_local Dressing d; return d; }
inline bool Ours(uint8_t* base, uint32_t boat) {
  if (!mode::Reworked()) return false;
  const auto driver = reworked::Read(base, boat + 432);
  return driver == "Local" || driver == "UI";
}
inline std::string CText(uint8_t* base, uint32_t at, size_t most = 64) {
  std::string text;
  for (size_t i = 0; at && i < most; ++i) { const char c = char(REX_LOAD_U8(at + uint32_t(i))); if (!c) break; text += c; }
  return text;
}
inline std::string SkinName(uint8_t* base, uint32_t boat) { return upgrades::Chosen(base, REX_LOAD_U32(boat + 204)); }

// The texture that takes the place of `path` in a material being made, or empty.
inline std::string Instead(const std::string& param, const std::string& path) {
  auto& d = Now();
  const bool body = d.models <= 3 || OwnFile(path);  // the boat and its two simpler ones; after them the pieces of the wreck, on the plain sheet
  if (param == "DiffuseTexture" && path == d.diffuse && !(d.wide && body && !OnTrial(d.boat, d.skin) && Mine().Of(d.boat, d.skin).Empty())) {
    const auto design = Mine().Of(d.boat, d.skin);
    const bool wide = d.wide && body;
    if (wide && OnTrial(d.boat, d.skin)) return Trying().ready;
    if (design.Empty() && !wide) return {};
    const auto name = Name(wide ? "W" : "P", d.boat + "/" + path + "/" + WriteDesign(design));
    if (!assets::Find(name))
      assets::Add(name, {LikeOf(path), [boat = d.boat, path, design, wide, name] {
        static std::mutex lock;
        static std::vector<std::pair<std::string, std::vector<uint8_t>>> kept;  // the last four: a race asks for the same ones again
        std::lock_guard guard(lock);
        for (const auto& [n, f] : kept) if (n == name) return f;
        const auto start = std::chrono::steady_clock::now();
        const auto open = Open(boat);
        const auto sheet = open ? Bake(*open, path, design, wide, 2) : Image();
        auto file = sheet.width ? texture::Write(sheet) : std::vector<uint8_t>();
        REXLOG_INFO("[ht-paint] {} {}: {}x{}, {} stickers, {} ms", boat, path, sheet.width, sheet.height, design.stickers.size(),
                    std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
        kept.emplace_back(name, file);
        if (kept.size() > 4) kept.erase(kept.begin());
        return file;
      }});
    return name;
  }
  if (d.wide && body && !OwnFile(path) && (param == "NormalTexture" || param == "GlossTexture" || path == d.diffuse)) {
    const auto name = Name("R", path);
    if (assets::Find(name)) return name;
    auto file = std::make_shared<std::vector<uint8_t>>(TwiceFile(pack::Files().Read("AkTextureAsset", path)));
    if (file->empty()) { REXLOG_WARN("[ht-paint] {} cannot be widened", path); return {}; }
    assets::Add(name, {path, [file] { return *file; }});
    return name;
  }
  return {};
}
// The model of a boat that is wide.
inline std::string InsteadModel(const std::string& path, bool animated) {
  if (OwnFile(path)) return path;
  const auto name = Name("M", path);
  if (assets::Find(name)) return name;
  const auto m = model::Model::Read(pack::Files().Read(animated ? "AkAnimatedModelAsset" : "AkStaticModelAsset", path), animated);
  if (!m) return {};
  auto file = std::make_shared<std::vector<uint8_t>>(Widen(*m).Write());
  assets::Add(name, {path, [file] { return *file; }});
  return name;
}
inline int SetOf(uint8_t* base, uint32_t boat) { return OwnSet ? OwnSet(upgrades::BoatName(base, boat), BaseSkin(SkinName(base, boat))) : 0; }
// `skin`: the one it began with. Its model, the way it opens and its turbo are all of that one, whatever is chosen meanwhile.
struct Loading { bool on = false, done = false; int set = 0; uint32_t boat = 0; std::string skin; };
inline Loading& Load() { static thread_local Loading l; return l; }
}  // namespace ht::paint

HT_GUEST_CALL(sub_82162AF8)

// "Load this boat": (boat).
REX_EXTERN(rex_original_sub_82250BB0);
REX_HOOK_RAW(sub_82250BB0) {
  using namespace ht::paint;
  const uint32_t boat = ctx.r3.u32;
  const bool wide = Ours(base, boat) && (Mirrors(ht::upgrades::BoatName(base, boat)) || ht::reworked::Read(base, boat + 432) == "UI");  // the one of the menus may get stickers in the garage
  Wide()[boat] = false;
  const auto skin = SkinName(base, boat);
  Load() = {wide, false, OwnSet ? OwnSet(ht::upgrades::BoatName(base, boat), BaseSkin(skin)) : 0, boat, skin};
  rex_original_sub_82250BB0(ctx, base);
  Wide()[boat] = Load().done;
  if (const int now = SetOf(base, boat); now != Load().set) REXLOG_WARN("[ht-paint] {}: the skin went from {} (set {}) to {} (set {}) while it was loaded", ht::upgrades::BoatName(base, boat), skin, Load().set, SkinName(base, boat), now);
  Load() = {};
}
#define HT_BOAT_MODEL(function, animated)                                                                   \
  REX_EXTERN(rex_original_##function);                                                                      \
  REX_HOOK_RAW(function) { /* "use this model": (holder, name) */                                           \
    if ((ht::paint::Load().on || ht::paint::Load().set) && ctx.r4.u32) {                                    \
      const PPCContext local = ctx;                                                                         \
      const auto was = ht::reworked::Read(base, local.r4.u32);                                              \
      auto name = ht::paint::Load().on ? ht::paint::InsteadModel(was, animated) : was;                      \
      if (!name.empty()) {                                                                                  \
        ht::paint::Load().done |= ht::paint::Load().on;                                                     \
        name = ht::paint::InSet(name, ht::paint::Load().set);                                               \
        ctx.r4.u64 = ht::menu_screens::Object(local, base, name);                                           \
      }                                                                                                     \
    }                                                                                                       \
    rex_original_##function(ctx, base);                                                                     \
  }
HT_BOAT_MODEL(sub_821E7F20, true)
HT_BOAT_MODEL(sub_821D60E8, false)

// "Dress this boat with its skin": (boat).
REX_EXTERN(rex_original_sub_822514F8);
REX_HOOK_RAW(sub_822514F8) {
  using namespace ht::paint;
  const PPCContext local = ctx;
  const uint32_t boat = local.r3.u32;
  auto& now = Now();
  now = {};
  if (Ours(base, boat)) {
    now.boat = ht::upgrades::BoatName(base, boat);
    now.skin = SkinName(base, boat);
    now.wide = Wide()[boat] || Load().done;  // the first time it is dressed is while it loads
    now.on = now.wide || !Mine().Of(now.boat, now.skin).Empty();
    if (ht::reworked::Read(base, boat + 432) == "UI") OnShow() = boat;
    if (now.on && !ht::pack::Files().Ready()) now.on = false;
  }
  rex_original_sub_822514F8(ctx, base);
  now = {};
}
// "Dress this model": (materials, model, skin).
REX_EXTERN(rex_original_sub_822811D0);
REX_HOOK_RAW(sub_822811D0) {
  auto& now = ht::paint::Now();
  if (now.on) {
    const PPCContext local = ctx;
    ++now.models;
    now.diffuse = ht::reworked::Text(local, base, local.r5.u32, {0x820F2850, ht::menu_screens::Plain(local, base, "DiffuseTexture")});
  }
  rex_original_sub_822811D0(ctx, base);
}
// "The material with these numbers": (materials, numbers). Its textures: 136 bytes each at +792, name and path; how many at +1880, their hash after it.
REX_EXTERN(rex_original_sub_8212F498);
REX_HOOK_RAW(sub_8212F498) {
  if (ht::paint::Now().on) {
    const PPCContext local = ctx;
    const uint32_t at = local.r4.u32, count = REX_LOAD_U32(at + 1880);
    bool changed = false;
    for (uint32_t i = 0; i < count && i < 8; ++i) {
      const uint32_t entry = at + 792 + i * 136;
      const auto name = ht::paint::Instead(ht::paint::CText(base, entry, 48), ht::paint::CText(base, entry + 48));
      if (name.empty()) continue;
      for (uint32_t k = 0; k < 64; ++k) REX_STORE_U8(entry + 48 + k, k < name.size() ? uint8_t(name[k]) : 0);
      changed = true;
    }
    if (changed) REX_STORE_U32(at + 1884, sub_82162AF8_call(local, base, at + 792, count * 136, 0));
  }
  rex_original_sub_8212F498(ctx, base);
}
