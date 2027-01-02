#pragma once
// What the save editor of the launcher shows and changes in a profile of Reworked: the same boats, limits and files the
// garage uses. A change waits here until it is saved; saving is one operation (ht_profile_change.h), never a purchase.
#include <functional>
#include <set>
#include <sstream>

#include "ht_boat_sheet.h"
#include "ht_garage_files.h"
#include "ht_last_choice.h"
#include "ht_mod_store.h"
#include "ht_profile_change.h"
#include "ht_save_backup.h"
#include "ht_stats_words.h"
#include "ht_upgrades.h"

namespace ht::desk {
namespace fs = std::filesystem;
struct SkinRow { std::string id, name, diffuse; bool first = false; std::string tier; int price = 0; };  // of a mod: its rarity, and its price when it is sold
struct BoatRow { std::string id, name; bool mod = false, missing = false; std::vector<SkinRow> skins; };
struct ItemRow { std::string key, name; int kind = 0, price = 0; };  // kind: 0 boat, 1 track, 2 championship; price 0: comes free
struct Profile {  // as it is in the files
  std::vector<BoatRow> boats;
  std::vector<ItemRow> items;
  std::map<std::string, std::string> texts;
  std::string mark, body, skin, difficulty;
  uint64_t revision = 0;
  int64_t balance = 0;
  bool started = false, can_undo = false;
  const BoatRow* Find(const std::string& id) const { for (const auto& b : boats) if (b.id == id) return &b; return nullptr; }
};
// What was changed and not saved.
struct Pending {
  std::map<std::string, upgrades::Levels> levels;
  std::optional<int> points;  // of the save
  std::map<std::string, paint::Look> looks;
  std::map<std::string, bool> items;      // tracks, boats, skins: owned or not
  std::optional<int64_t> balance;
  std::optional<std::string> difficulty;
  std::optional<std::pair<std::string, std::string>> next;  // boat and skin of the next race
  bool Any() const { return !levels.empty() || points || !looks.empty() || !items.empty() || balance || difficulty || next; }
};

inline std::string Plain(std::string xml) {
  for (const auto& [from, to] : {std::pair<const char*, const char*>{"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&apos;", "'"}, {"&amp;", "&"}})
    for (size_t at = 0; (at = xml.find(from, at)) != xml.npos; at += std::strlen(to)) xml.replace(at, std::strlen(from), to);
  for (auto& c : xml) if (c == '\n' || c == '\r') c = ' ';
  return xml;
}
inline void Texts(const fs::path& file, std::map<std::string, std::string>& out) {
  const auto xml = profile_change::Read(file);
  for (size_t at = 0; (at = xml.find("<data name=\"", at)) != xml.npos;) {
    at += 12;
    const auto quote = xml.find('"', at), open = xml.find("<value>", at), close = xml.find("</value>", at), next = xml.find("<data ", at);
    if (quote == xml.npos || open == xml.npos || close == xml.npos) return;
    if (next == xml.npos || close < next) out[xml.substr(at, quote - at)] = Plain(xml.substr(open + 7, close - open - 7));
  }
}

// All of it, from the files. The packs of the game and the mods too when `whole`. Not while the game is open.
inline Profile Load(const fs::path& library, int language, bool whole, const std::string& locale = {}) {
  Profile p;
  const auto profile = UserDataRoot(library);
  if (whole) {
    pack::Files().Open(GameDirectory(library) / "Base.apf", dlc::Folder(profile) / "Pack01.apf");
    if (HtStartMods) HtStartMods(rex::filesystem::GetExecutableFolder(), SettingsDirectory() / "mods");
    paint::Forget();
    stickers::FontFile() = rex::filesystem::GetExecutableFolder() / "ui" / "Barlow-ExtraBoldItalic.ttf";
    stickers::LibraryFolder() = rex::filesystem::GetExecutableFolder() / "ui" / "stickers";
  }
  profile_change::Recover(profile);
  paint::Mine().Open(profile);
  wallet::Mine().Open(profile);
  history::Mine().Open(profile, false);
  reworked::Choices().Open(profile);
  auto& money = wallet::Mine();
  pack::ReadBars(pack::Files());
  p.mark = profile_change::Mark(profile_change::Now(profile));
  p.can_undo = profile_change::CanUndo(profile);
  p.revision = money.Revision(); p.balance = money.Balance(); p.started = money.Started();
  p.body = reworked::Choices().Get(0, "Body"); p.skin = reworked::Choices().Get(0, "Skin"); p.difficulty = reworked::Choices().Get(0, "Difficulty");
  static constexpr const char* kFiles[] = {"pt-pt.resx", "en-us.resx", "es-es.resx"};
  Texts(GameDirectory(library) / "Strings" / kFiles[language], p.texts);
  Texts(dlc::Folder(profile) / "Strings" / kFiles[language], p.texts);
  if (!locale.empty()) {  // over the English, for what one of them may not have
    Texts(GameDirectory(library) / "Strings" / (locale + ".resx"), p.texts);
    Texts(dlc::Folder(profile) / "Strings" / (locale + ".resx"), p.texts);
  }
  if (language == 0 || !locale.empty()) {  // the game gets these over its own texts too
    std::istringstream table(profile_change::Read(rex::filesystem::GetExecutableFolder() / "translations" / (locale.empty() ? "pt-br-base.txt" : "game-" + locale + ".txt")));
    for (std::string line; std::getline(table, line);)
      if (const auto tab = line.find('\t'); tab != line.npos && line[0] != '#') { if (line.back() == '\r') line.pop_back(); p.texts[line.substr(0, tab)] = Plain(line.substr(tab + 1)); }
  }
  const auto text = [&](const std::string& id) { const auto it = p.texts.find(id); return it == p.texts.end() ? id : it->second; };
  // The boats: those of the game in the order of its list, then the mods, then what the profile knows and is not here.
  std::map<std::string, std::string> names;
  std::map<std::string, std::vector<std::string>> looks, tiers;  // the skins of a mod carry their names and may have a rarity
  std::set<std::string> sold;
  for (const auto& i : mods::Mine().Items()) if (!i.boat.empty() && i.error.empty()) { names[i.boat] = i.about.name; looks[i.boat] = i.looks; tiers[i.boat] = mods::Tiers(i.wears); if (i.about.paid) sold.insert(i.boat); }
  const auto all = pack::Boats(pack::Files());
  std::vector<std::string> order;
  auto options = pack::Files().Database("OptionDB");
  if (auto* config = options.Find("BoatConfig"); config && !config->list.empty())
    if (auto* choices = config->list[0].Find("Choices")) for (auto& c : choices->list) order.push_back(pack::TextOf(c.Find("Value")));
  for (const auto& b : all) if (std::find(order.begin(), order.end(), b.id) == order.end() && names.contains(b.id)) order.push_back(b.id);
  for (const auto& id : order) {
    if (id == "RubberDucky") continue;  // the one of the teams of Xbox LIVE; SuperDuck is the same boat with a skin of its own
    const auto it = std::find_if(all.begin(), all.end(), [&](auto& b) { return b.id == id; });
    if (it == all.end() || p.Find(id)) continue;
    BoatRow row{id, names.contains(id) ? names[id] : text("BoatBody_" + paint::FileName(id)), names.contains(id), false, {}};
    for (const auto& s : it->skins) {
      if (s.id.ends_with("Team") || s.diffuse.empty()) continue;
      if (paint::OwnSkin(s.id)) { row.skins.push_back({s.id, "", s.diffuse, false}); continue; }
      auto key = s.text;  // BoatSkin_VectorSkin01 is BoatSkin_Vector01 in the texts
      if (const auto cut = key.rfind("Skin"); cut != key.npos && cut > 9) key.erase(cut, 4);
      const auto name = text(key);
      const size_t at = size_t(s.id.back() - '1');
      const auto own = looks.find(id);
      row.skins.push_back({s.id, own != looks.end() && at < own->second.size() ? own->second[at] : name == key ? std::string() : name, s.diffuse, s.id.ends_with("Skin01")});
      if (const auto rare = tiers.find(id); rare != tiers.end() && at < rare->second.size()) row.skins.back().tier = rare->second[at];
      if (sold.contains(id)) row.skins.back().price = wallet::SkinPrice(int(at) + 1, row.skins.back().tier);
    }
    p.boats.push_back(std::move(row));
  }
  std::error_code ec;  // recent.txt has the last colours used
  for (fs::directory_iterator it(profile / "garage", ec), end; !ec && it != end; it.increment(ec)) {
    const auto id = it->path().stem().string();
    if (it->path().extension() == ".txt" && paint::PlainId(id) && id != "recent" && !p.Find(id)) p.boats.push_back({id, id.starts_with("Mod_") ? id.substr(4) : id, id.starts_with("Mod_"), true, {}});
  }
  // What the credits open.
  auto unlock = pack::Files().Database("UnlockDB");
  if (auto* list = unlock.Find("Unlockables")) {
    std::map<std::string, int> races;
    std::vector<std::pair<std::string, int>> items;
    for (auto& u : list->list) {
      const auto type = pack::TextOf(u.Find("Type")), mode = pack::TextOf(u.Find("Mode")), course = pack::TextOf(u.Find("Course"));
      const auto* credits = u.Find("Credits");
      const int level = credits && credits->kind == akjb::Value::kInt ? int(credits->bits) : 0;
      const auto key = !type.empty() ? type + ":" + pack::TextOf(u.Find("Name")) : mode + ":" + pack::TextOf(u.Find("Track")) + (course.empty() ? "" : ":" + course);
      if (key.starts_with("AvatarAward:") || key.starts_with("GamerPic:") || key.starts_with("Skin:") || key.starts_with(":") || key == "Body:RubberDucky") continue;
      if (key.starts_with("Race:")) races[key.substr(5)] = level;
      items.push_back({key, level});
    }
    for (const auto& [key, level] : items) {
      std::vector<std::string> part;
      std::istringstream in(key);
      for (std::string one; std::getline(in, one, ':');) part.push_back(one);
      if (part.size() < 2) continue;
      ItemRow row{key, {}, part[0] == "Body" ? 0 : part[0] == "Championship" ? 2 : 1, 0};
      row.price = wallet::ItemPrice(key, level, row.kind == 1 ? races[part[1]] : 0);
      row.name = row.kind == 0 ? text("BoatBody_" + paint::FileName(part[1])) : row.kind == 2 ? text("Option_Championship_" + part[1]) :
                 text("Option_Track_" + part[1]) + " - " + text("Option_Mode_" + part[0]) + (part.size() > 2 ? " " + part[2].substr(6) : "");
      p.items.push_back(std::move(row));
    }
    std::stable_sort(p.items.begin(), p.items.end(), [](auto& a, auto& b) { return a.kind != b.kind ? a.kind < b.kind : a.kind == 1 && a.name < b.name; });
  }
  return p;
}

// Writes it. Empty when it is done; "open", "changed" (someone else wrote meanwhile: nothing was touched), "failed" (all
// of it was put back). `backup`: where the copy of the save went.
inline std::string Save(const fs::path& library, const Profile& seen, const Pending& change, fs::path* backup) {
  const auto profile = UserDataRoot(library);
  if (profile_change::Mark(profile_change::Now(profile)) != seen.mark) return "changed";
  std::vector<std::string> set, drop;
  auto& money = wallet::Mine();
  money.Open(profile);
  for (const auto& [boat, levels] : change.levels) {
    const auto limits = upgrades::LimitsOf(boat);
    for (int a = 0; a < upgrades::kAttributes; ++a)
      for (int to = upgrades::kFactory + upgrades::kStep; to <= limits[a]; to += upgrades::kStep)  // what is over it, the game gives back
        (to <= levels[a] ? set : drop).push_back(upgrades::Item(boat, upgrades::Attribute(a), to));
  }
  for (const auto& [key, owned] : change.items) (owned ? set : drop).push_back(key);
  try { if (const auto copy = saves::Export(library, extras::PrepareBackupFolder(library)); backup) *backup = copy; }
  catch (const std::exception& e) { if (!autosave::Saves(profile).empty()) { REXLOG_ERROR("[ht-edit] {}", e.what()); return "backup"; } }  // a profile that never raced has no save to copy
  bool ok = true;
  {
    profile_change::Change files(profile);
    if (!files) return "failed";
    if (!set.empty() || !drop.empty() || change.points || change.balance) ok = money.Adjust({set, drop, change.points, change.balance}, seen.revision);
    for (const auto& [boat, look] : change.looks) ok = ok && paint::Mine().Set(boat, look);
    auto& last = reworked::Choices();
    if (change.difficulty) ok = ok && last.Set(0, "Difficulty", *change.difficulty);
    if (change.next) ok = ok && last.Set(0, "Body", change.next->first) && last.Set(0, "Skin", change.next->second);
    // Read again what was written: the wallet whole, every level where it was put.
    wallet::Wallet check;
    check.Open(profile);
    ok = ok && check.Damaged() == money.Damaged() && (!change.balance || check.Balance() == *change.balance);
    for (const auto& i : set) ok = ok && check.Owns(i);
    for (const auto& i : drop) ok = ok && !check.Owns(i);
    paint::Store looks;
    looks.Open(profile);
    for (const auto& [boat, look] : change.looks) ok = ok && paint::WriteLook(looks.Get(boat)) == paint::WriteLook(look);
    if (ok) ok = files.Done();
  }
  return ok ? "" : "failed";
}
}  // namespace ht::desk
