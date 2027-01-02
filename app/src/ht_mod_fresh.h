#pragma once
// The boats of the site the player has not seen yet. The button Reworked carries a dot while there is one, and it goes when the
// player stops on that boat in the list of the site, in the game or in the launcher. On the way there the tab Mods and the
// button of the boats of the site have a dot too: each goes when the player passes over it, whatever the others do.
//   <settings>/mods/seen.txt     HTH-SEEN-1 and an id in each line; after "reworked:", "mods:" or "site:" the dot of that
//                                place was passed, the boat not yet
// The first time everything that is there counts as seen: a new boat is one that came after.
#include "ht_mod_catalog.h"

namespace ht::mods {
class Fresh {
 public:
  static constexpr const char* kPlaces[] = {"reworked:", "mods:", "site:"};
  // Boats whose dot is still on at a place, and the player passing over it.
  int Count(int place) {
    Count();
    std::lock_guard guard(lock_);
    return int(std::count_if(fresh_.begin(), fresh_.end(), [&](const std::string& id) { return !passed_.contains(kPlaces[place] + id); }));
  }
  void Pass(int place) {
    if (!Count(place)) return;
    std::lock_guard guard(lock_);
    for (const auto& id : fresh_) passed_.insert(kPlaces[place] + id);
    Save();
  }
  void Open(const fs::path& data, const std::string& address, bool ask) {
    { std::lock_guard guard(lock_); file_ = data / "seen.txt"; Load(); turn_ = ~0u; fresh_.clear(); }
    catalog_.Open(data, address.empty() ? std::string() : address);
    if (ask && !address.empty()) catalog_.Refresh();  // on a thread of its own: opening the game does not wait
  }
  // What the site has now. Only a whole answer of it makes the first list.
  void Look(const std::vector<Offer>& offers) {
    std::lock_guard guard(lock_);
    if (file_.empty() || std::none_of(offers.begin(), offers.end(), [](const Offer& o) { return o.fresh; })) return;
    if (!known_) { for (const auto& o : offers) seen_.insert(o.id); known_ = true; Save(); }
    fresh_.clear();
    for (const auto& o : offers) if (o.fresh && !seen_.contains(o.id)) fresh_.insert(o.id);
  }
  int Count() {
    if (const auto now = catalog_.Turn(); now != turn_) { turn_ = now; if (catalog_.State() == Network::kWhole) Look(catalog_.Offers()); }
    std::lock_guard guard(lock_);
    return int(fresh_.size());
  }
  bool Is(const std::string& id) { std::lock_guard guard(lock_); return fresh_.contains(id); }
  void Saw(const std::string& id) {
    std::lock_guard guard(lock_);
    if (!fresh_.erase(id)) return;
    Load();  // the launcher may have seen others meanwhile
    seen_.insert(id); known_ = true;
    for (const char* place : kPlaces) passed_.erase(place + id);
    Save();
  }

 private:
  void Load() {
    std::ifstream in(file_, std::ios::binary);
    std::string line;
    if (!std::getline(in, line) || !line.starts_with("HTH-SEEN-1")) return;
    known_ = true;
    while (std::getline(in, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); if (const auto colon = line.find(':'); colon != line.npos) { if (detail::Id(line.substr(colon + 1))) passed_.insert(line); } else if (detail::Id(line)) seen_.insert(line); }
  }
  void Save() {
    std::string text = "HTH-SEEN-1\n";
    for (const auto& id : seen_) text += id + "\n";
    for (const auto& line : passed_) text += line + "\n";
    try { std::error_code ec; fs::create_directories(file_.parent_path(), ec); update::WriteDurable(file_, text); } catch (const std::exception&) {}
  }
  Catalog catalog_;
  std::mutex lock_;
  fs::path file_;
  std::set<std::string> seen_, fresh_, passed_;
  std::atomic<unsigned> turn_ = ~0u;
  bool known_ = false;
};
inline Fresh& News() { static Fresh fresh; return fresh; }
}  // namespace ht::mods
