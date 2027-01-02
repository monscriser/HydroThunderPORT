#pragma once
// The mods inside the game. Before the game starts the folder is looked at (ht_mod_store.h) and each boat that is ready
// becomes one more boat of the game: an entry in its databases, files under names of our own, a line on the list. The
// databases and the packs on the disk do not change. In both modes; the garage, the upgrades and the paint of Reworked stay out of Original.
#include <rex/logging.h>

#include "ht_boat_paint.h"
#include "ht_garage_files.h"
#include "ht_mod_draw.h"
#include "ht_mod_place.h"
#include "ht_reworked.h"

namespace ht::mods {
inline std::vector<Ready>& Boats() { static std::vector<Ready> boats; return boats; }
inline const Ready* Find(std::string_view boat) { for (const auto& b : Boats()) if (b.boat == boat) return &b; return nullptr; }

// What a skin has of its own ("Mod_xSkin02", also under a paint of the player): its rarity, its files, its turbo.
inline const Wear* WearOf(std::string_view boat, const std::string& skin) {
  const auto* b = Find(boat);
  const auto name = paint::BaseSkin(skin);
  const size_t k = name.size() > 6 && name.substr(name.size() - 6, 5) == "Skin0" ? size_t(name.back() - '1') : 0;  // the two teams wear the first
  return !b || b->report.wears.empty() ? nullptr : &b->report.wears[k < b->report.wears.size() ? k : 0];
}
// What the game started with, to know when a restart would change its boats: "boat|build" of each one in use.
inline std::set<std::string> Lineup(const std::vector<Item>& items) {
  std::set<std::string> out;
  for (const auto& i : items) if (i.state == State::kReady || i.state == State::kReview) out.insert(i.boat + "|" + i.build);
  return out;
}
inline std::set<std::string>& Loaded() { static std::set<std::string> boats; return boats; }
// The files of the folder MODS, and how it was when the store last looked at it.
inline std::string Seen() {
  std::set<std::string> files;
  std::error_code ec;
  int left = 512;
  for (fs::directory_iterator it(Mine().Folder(), ec), end; !ec && it != end && left--; it.increment(ec)) {
    std::error_code each;
    files.insert(detail::Utf(it->path().filename()) + "|" + std::to_string(it->file_size(each)) + "|" + std::to_string((long long)(it->last_write_time(each).time_since_epoch().count())) + "\n");
  }
  std::string out;
  for (const auto& f : files) out += f;
  return out;
}
// Boats and skins of mods a save still names (a championship half way keeps the player's and the rivals') and that are not here
// any more: the game closed when it loaded one. They race as the Vector, off the lists; the save does not change, and the mod may return.
inline std::set<std::string>& Absent() { static std::set<std::string> names; return names; }
inline bool IsSkin(const std::string& name) { return name.rfind("Skin") != name.npos && name.rfind("Skin") > 4; }
inline void SeekAbsent(const fs::path& library) {
  auto& absent = Absent();
  absent.clear();
  std::error_code ec;
  for (const auto& root : {ht::reworked_profile::Folder(library), ht::OriginalUserDataRoot(library)})
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
      std::ifstream in(it->path() / "5841096A" / "00000001" / "ht2save.dat" / "ht2save.dat", std::ios::binary);
      const std::string save((std::istreambuf_iterator<char>(in)), {});
      for (size_t at = save.find("Mod_"); at != save.npos; at = save.find("Mod_", at + 4)) {
        size_t to = at;
        while (to < save.size() && (std::isalnum(uint8_t(save[to])) || save[to] == '_')) ++to;
        const auto name = save.substr(at, to - at);
        const auto* boat = IsSkin(name) ? Find(name.substr(0, name.rfind("Skin"))) : Find(name);
        akjb::Value skins;
        if (boat) skins = boat->skins;
        if (!boat || (IsSkin(name) && !skins.Find(name) && !skins.Find(paint::BaseSkin(name)))) absent.insert(name);
      }
    }
  for (const auto& name : absent) REXLOG_INFO("[ht-mods] a save names {}, which is not here: the Vector stands in", name);
}
inline std::string& LastSeen() { static std::string seen; return seen; }

inline bool Data(std::span<const uint8_t> file) {  // one of the databases the boats go in
  using reworked::Has;
  if (Boats().empty() && Absent().empty() && !mode::Reworked()) return false;
  return (Has(file, "InertiaFactor") && Has(file, "RubberDucky")) || (Has(file, "VectorSkin01") && (Has(file, "DiffuseTexture") || Has(file, "LiveCreateMatch"))) || Has(file, "BoatContextValues") || Has(file, "Unlockables") || (Has(file, "AkPfxEmitBoatBody") && Has(file, "Razorback_Rocket_Fire"));
}
inline void Amend(const std::string& database, akjb::Value& entries) {
  if (database == "BoatBodyDB") for (const auto& b : Boats()) entries.Set(b.boat, b.body);
  if (database == "BoatSkinDB") for (const auto& b : Boats()) for (const auto& [name, skin] : b.skins.map) entries.Set(name, skin);
  const bool bodies = database == "BoatBodyDB";
  if (const auto* like = bodies || database == "BoatSkinDB" ? entries.Find(bodies ? "Vector" : "VectorSkin01") : nullptr) {
    const auto one = *like;
    for (const auto& name : Absent()) if (IsSkin(name) != bodies && !entries.Find(name)) entries.Set(name, one);
  }
}
inline bool Change(akjb::Value& tree) {
  using akjb::Value;
  if (smoke::Put(tree)) { REXLOG_INFO("[ht-mods] the smoke of the exhausts is in the effects"); return true; }
  auto* db = tree.Find("AkDBAsset");
  if (!db || db->kind != Value::kMap) return false;
  if (auto* v = db->Find("Vector"); v && v->Find("InertiaFactor")) {
    Amend("BoatBodyDB", *db);
    REXLOG_INFO("[ht-mods] {} boats", Boats().size());
    return true;
  }
  if (auto* v = db->Find("VectorSkin01"); v && v->Find("Textures")) {
    Amend("BoatSkinDB", *db);
    if (mode::Reworked()) {
      std::vector<akjb::Entry> plain;
      for (const auto& e : db->map) if (e.first.size() > 6 && e.first.substr(e.first.size() - 6, 5) == "Skin0") plain.push_back(e);
      for (const auto& e : plain) for (int k = 0; k < paint::kOwn; ++k) db->Set(paint::OwnName(e.first, k), e.second);
    }
    return true;
  }
  if (auto* list = db->Find("Unlockables"); list && list->kind == Value::kList) {  // the paid skins, locked until they are bought
    const Value* like = nullptr;
    for (auto& u : list->list) if (const auto* type = u.Find("Type"); type && type->text == "Skin") { like = &u; break; }
    if (!like) return false;
    const auto one = *like;
    bool any = false;
    for (const auto& b : Boats()) for (size_t k = 1; b.paid && k < b.looks.size(); ++k) {
      const auto skin = b.boat + "Skin0" + std::to_string(k + 1);
      auto item = one;
      item.Set("Name", Value::Text(skin)); item.Set("StringID", Value::Text("Unlock_" + skin)); item.Set("InfoStringID", Value::Text("Unlock_" + skin + "_Info"));
      list->list.push_back(std::move(item));
      any = true;
    }
    return any;
  }
  if (auto* v = db->Find("BoatContextValues")) {
    const auto* like = v->Find("Vector");
    if (!like) return false;
    const auto plain = *like;  // `like` moves when the list grows
    for (const auto& b : Boats()) { auto one = plain; if (one.kind == Value::kMap) one.Set("StringID", Value::Text("BoatBody_" + b.boat)); v->Set(b.boat, std::move(one)); }
    { const auto one = *v->Find("Vector"); for (const auto& name : Absent()) if (!IsSkin(name)) v->Set(name, one); }
    return true;
  }
  auto* config = db->Find("BoatConfig");
  if (!config || config->kind != Value::kList || config->list.empty() || !db->Find("LiveCreateMatch")) return false;
  auto* choices = config->list[0].Find("Choices");
  if (!choices || choices->kind != Value::kList) return false;
  for (const auto& b : Boats()) {
    std::vector<Value> skins;
    std::vector<std::string> names;
    for (size_t k = 0; k < std::max<size_t>(1, b.looks.size()); ++k) names.push_back("Skin0" + std::to_string(k + 1));
    names.insert(names.end(), {"SkinBlueTeam", "SkinRedTeam"});
    for (const auto& skin : names) {
      auto one = Value::Map();
      one.Set("StringID", Value::Text(skin[4] == '0' ? "BoatSkin_" + b.boat + skin : "BoatSkin_" + skin.substr(4)));
      one.Set("Value", Value::Text(b.boat + skin));
      skins.push_back(std::move(one));
    }
    auto option = Value::Map(), row = Value::Map();
    option.Set("Choices", Value::List(std::move(skins))); option.Set("Name", Value::Text("Skin")); option.Set("StringID", Value::Text("Option_Skin"));
    row.Set("InfoStringID", Value::Text("BoatBody_" + b.boat + "_Info")); row.Set("Options", Value::List({std::move(option)})); row.Set("StringID", Value::Text("BoatBody_" + b.boat)); row.Set("Value", Value::Text(b.boat));
    choices->list.push_back(std::move(row));
  }
  if (mode::Reworked())  // the places for the player's paints, after the skin they are made on
    for (auto& boat : choices->list) {
      auto* options = boat.Find("Options");
      if (!options || options->kind != Value::kList) continue;
      for (auto& option : options->list) {
        auto *name = option.Find("Name"), *skins = option.Find("Choices");
        if (!name || name->text != "Skin" || !skins || skins->kind != Value::kList) continue;
        std::vector<Value> all;
        for (auto& skin : skins->list) {
          const auto* value = skin.Find("Value");
          const auto id = value ? value->text : std::string();
          all.push_back(skin);
          if (id.size() < 6 || id.substr(id.size() - 6, 5) != "Skin0") continue;
          for (int k = 0; k < paint::kOwn; ++k) {
            auto one = skin;
            one.Set("StringID", Value::Text("BoatSkin_" + paint::OwnName(id, k))); one.Set("Value", Value::Text(paint::OwnName(id, k)));
            all.push_back(std::move(one));
          }
        }
        skins->list = std::move(all);
      }
    }
  return true;
}
inline std::string Words(const std::string& id, const std::string& plain) {  // Body_Mod_x, Body_Mod_x_Info, Skin_Mod_xSkin01
  if (id.starts_with("Skin_")) {  // the name the file gives it
    const auto cut = id.rfind("Skin0");
    const auto* b = cut > 5 && cut != id.npos && cut + 6 == id.size() ? Find(id.substr(5, cut - 5)) : nullptr;
    const size_t k = b ? size_t(id.back() - '1') : 0;
    return SkinTitle(b && k < b->looks.size() && !b->looks[k].empty() ? b->looks[k] : plain, b && k < b->report.wears.size() ? b->report.wears[k].tier : std::string(), garage::Language());
  }
  auto boat = id.size() > 5 ? id.substr(5) : std::string();
  const bool info = boat.ends_with("_Info");
  if (info) boat.resize(boat.size() - 5);
  const auto* b = Find(boat);
  if (!b || !info) return b ? b->name : "";
  return !b->description.empty() ? b->description : b->author.empty() ? "Mod " + b->version : "Mod " + b->version + " - " + b->author;
}
// A file of the game of the same type, whose place in the pack ours borrow.
inline std::string Like(const std::string& type, const std::string& file) {
  if (type == "AkAnimationAsset") return "Boats/Banshee/Xform";
  if (type == "AkFluidsMeshAsset" || type == "AkCollisionMeshAsset" || type == "AkStaticModelAsset")
    return file.starts_with('w') ? "Boats/Banshee_dest00" : type == "AkFluidsMeshAsset" ? "Boats/DeepV" : type == "AkStaticModelAsset" ? "Boats/Banshee_lod2" : "Boats/Banshee";
  return "Boats/Banshee";
}
// A part of a boat, read now. With HT_TEST_BOAT_TIME the time of each goes to the log.
inline std::vector<uint8_t> Timed(const Piece& piece, const std::string& name) {
  static const bool told = std::getenv("HT_TEST_BOAT_TIME") != nullptr;
  if (!told) return piece.Read();
  const auto start = std::chrono::steady_clock::now();
  auto out = piece.Read();
  REXLOG_INFO("[ht-boat-time] {} {} bytes {} us", name, out.size(), std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
  return out;
}
// The packs are open already. Never throws: a mod that cannot be read stays out, and the game starts.
inline void Start(const fs::path& executable, const fs::path& data) {
  const auto start = std::chrono::steady_clock::now();
  try {
    auto& store = Mine();
    store.Open(FolderOf(ContentLibrary(executable), executable), data, &pack::Files(), Decoded);
    LastSeen() = Seen();
    store.Scan();
    Loaded() = Lineup(store.Items());
    for (const auto& i : store.Items())
      if (i.state == State::kError) REXLOG_WARN("[ht-mods] {}: {}", i.file, i.error);
      else REXLOG_INFO("[ht-mods] {}: {} {} as {} ({}){}", i.file, i.about.name, i.about.version, i.boat, i.shape, i.state == State::kOff ? " off" : i.state == State::kOther ? " another version" : i.state == State::kReview ? " jets to review" : "");
    Boats() = store.Boats();
  } catch (const std::exception& e) { REXLOG_ERROR("[ht-mods] {}", e.what()); Boats().clear(); }
  try { SeekAbsent(ContentLibrary(executable)); } catch (const std::exception& e) { REXLOG_ERROR("[ht-mods] {}", e.what()); }
  reworked::ModData = Data;
  reworked::ModChange = Change;
  if (Boats().empty()) return;
  for (const auto& b : Boats())
    for (const auto& [name, piece] : b.files) {
      const auto type = name.substr(0, name.find('/'));
      assets::Add(name, {Like(type, name.substr(name.rfind('/') + 1)), [piece, name] { return Timed(piece, name); }});
    }
  pack::Files().more = [](const std::string& name, bool whole) -> std::optional<pack::Bytes> {
    if (name.find("/Rw/B/") == name.npos) return {};
    for (const auto& b : Boats()) if (const auto it = b.files.find(name); it != b.files.end()) return whole ? it->second.Read() : pack::Bytes();
    return {};
  };
  pack::Files().amend = Amend;
  paint::OwnSet = [](const std::string& boat, const std::string& skin) { const auto* w = WearOf(boat, skin); return w ? w->set : 0; };
  wallet::SkinTier = [](const std::string& skin) { const auto* w = WearOf(paint::BoatOfSkin(skin), skin); return w ? w->tier : std::string(); };
  paint::OwnSurface = [](const std::string& boat) -> std::optional<std::vector<uint8_t>> { const auto* b = Find(boat); return b ? std::optional(b->Surface()) : std::nullopt; };
  REXLOG_INFO("[ht-mods] {} boats in {} ms", Boats().size(), std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
}
inline const bool kStarts = (HtStartMods = Start, true);
}  // namespace ht::mods
