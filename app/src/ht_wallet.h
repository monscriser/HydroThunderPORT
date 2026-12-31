#pragma once

// The wallet of Reworked: one balance for boats, tracks and upgrades. The save keeps only the credits earned in a life
// (TotalCredits), which the original compares with a level per item; that number stays there, untouched, so the save goes
// on working in Original and in FINAL BUILD. What was spent and what is owned are kept here, beside the profile.
//
// The file is a journal: one line per operation, never rewritten. A line holds the money and the item together, with its
// number and a checksum, so a purchase is there whole or not at all: a line cut short by a crash does not count.
//   HTH-WALLET-1
//   <number> <kind> <change of the balance> <credits of a life after it> <item or -> <time> <checksum>
// kinds: start, load (the save came with more credits than known), own (item without a purchase, of older versions), earn, buy, edit,
// prize (of an achievement: "Trophy:16", ht_prizes.h).
// Of the save editor, never a purchase: edit (the balance), set (gives an item), drop (takes it away; with money back only for
// what stopped being sold), forget (a boat removed for good: all that was bought for it goes, with no money back)
// and points ("Points:<boat>:<how many are left>").

#include "ht_disk.h"
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <optional>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace ht::wallet {
namespace fs = std::filesystem;
inline constexpr const char* kFile = "carteira.txt";
inline constexpr int64_t kMost = 9'999'999;  // what the counter of the game can show

// The price of an item from the credits of a life the original asks for it. Those are levels of one long count (the last
// is 60,000); paid one by one they would be over a million. The square root keeps their order and makes a boat, a track
// or a championship cost one to four wins at the level it belongs to.
inline int Price(int level) {
  if (level <= 0) return 0;
  return std::max(100, int(std::lround(6.0 * std::sqrt(double(level)) / 50.0)) * 50);
}
// A track is a race and four more events (the Gauntlet and three courses of Ring Master), each sold by itself. By the
// levels of the original the four cost more than the track, and one map was up to 5,000 credits. Here they are parts of
// the price of the map: all of it costs about two and a half times its race. A map that comes free counts as 200.
// key: "Body:Dam", "Race:Asgard", "Slalom:Asgard:CourseC"; race_level: the level of the race of the same track.
inline int ItemPrice(const std::string& key, int level, int race_level) {
  if (level <= 0) return 0;
  const int part = key.starts_with("TimeTrial:") ? 40 : !key.starts_with("Slalom:") ? 0 : key.ends_with("CourseC") ? 30 : key.ends_with("CourseB") ? 40 : 50;
  if (!part) return Price(level);
  return std::max(100, (std::max(200, Price(race_level)) * part / 100 + 25) / 50 * 50);
}
// A skin of a mod whose author chose paid skins. The author picks only whether they are paid: the first is always free and
// the others follow this table, 150 to 450, so no boat asks for more than one or two races for a skin.
// When the skins have a rarity it is the rarity that says the price, inside the same 150 to 450; the file never carries a price.
inline int SkinPrice(int number, std::string_view tier = {}) {
  if (number < 2) return 0;
  return tier == "common" ? 150 : tier == "epic" ? 300 : tier == "legendary" ? 450 : std::min(450, 50 + 50 * number);
}
inline std::string (*SkinTier)(const std::string& skin) = nullptr;  // "Mod_xSkin02": its rarity, or nothing (ht_mods.h)
// A skin of the game that comes from a special feat, sold only with the cheat ht_cheat_specials. Always above what a common
// skin can cost: 550 for the first of a cheap boat, and half of the price of its boat on top of that. boat: its price.
inline int SpecialPrice(int number, int boat) { return std::min(1500, 500 + 50 * std::max(1, number - 1) + boat / 100 * 50); }
// What an event pays. In the original the credits only counted up, so Expert paid four times Novice and one Expert
// championship 16,000. Spent, that would buy half of the game at once. Here a higher level pays more, but every level
// pays for something, and a championship pays its events and a fifth more for finishing the whole of it.
// level: 0 Expert, 1 Pro, 2 Novice, 3 Insane (a quarter more than Expert); place: 0 first. Only the podium pays.
inline int EventPay(int level, int place) {
  static constexpr int kPay[4][3] = {{650, 500, 325}, {450, 350, 225}, {300, 225, 150}, {800, 625, 400}};
  return level < 0 || level > 3 || place < 0 || place > 2 ? 0 : kPay[level][place];
}
// The longest track takes twice the shortest: with one prize for all, only the short one would be worth it. `seconds` is
// the time of the gold medal of the race of that track, as a Pro (TuningDB); 145 is the middle one. In steps of 25.
inline int TrackPay(int pay, double seconds) {
  if (pay <= 0 || seconds <= 0) return pay;
  return std::max(25, int(std::lround(pay * std::clamp(seconds / 145.0, 0.65, 1.45) / 25.0)) * 25);
}
inline int ChampionshipPay(int level, int events, int place) {
  return place > 2 ? 0 : (EventPay(level, place) * events * 6 / 5 + 25) / 50 * 50;
}
inline constexpr int kDuckPay = 300;

inline double TrackSeconds(const std::string& track) {
  static const std::map<std::string, double> kTimes{{"Area51", 140.7}, {"Asgard", 140.6}, {"Babylon", 126.2}, {"City", 98.0}, {"Hydroelectric", 136.4},
                                                    {"Sewers", 172.2}, {"Stadium", 146.0}, {"Tropical", 203.3},
                                                    {"Pack01Track01", 144.0}, {"Pack01Track02", 199.0}, {"Pack01Track03", 156.0}};
  const auto at = kTimes.find(track);
  return at == kTimes.end() ? 0 : at->second;
}

struct Item { std::string key; int level = 0; };  // "Body:Dam", "Race:Asgard", "Slalom:Asgard:CourseC"
enum class Bought { kYes, kOwned, kPoor, kFailed };

class Wallet {
 public:
  // Original: nothing is won or spent of the credits of a life, which open its boats and tracks. The balance is what they are
  // now less what was paid for skins, and the file has only the purchases.
  void Follow() { std::lock_guard lock(mutex_); follows_ = true; }
  void Open(const fs::path& folder) {
    std::lock_guard lock(mutex_);
    file_ = folder / kFile;
    balance_ = life_ = spent_ = 0;
    next_ = 1;
    owned_.clear(); by_point_.clear(); invested_.clear(); points_ = 0; points_fixed_ = false; lines_.clear();
    started_ = there_ = false;
    damaged_ = 0;
    std::ifstream in(file_, std::ios::binary);
    std::string line;
    std::getline(in, line);
    whole_ = true;
    while (std::getline(in, line)) {
      whole_ = !in.eof();  // the last line had its end
      Take(line);
    }
  }
  // The save was read: `life` is what it says. A save with more than known (a copy, another version) changes neither the
  // balance nor what is owned: everything here is bought.
  void Loaded(int64_t life) {
    std::lock_guard lock(mutex_);
    if (follows_) { now_ = life; return; }
    if (file_.empty() || (started_ && life <= life_)) return;
    Write({{started_ ? "load" : "start", 0, life, "-"}});
  }
  // A prize. The game counts it up on the screen, little by little, and then writes its save: the pieces are kept here
  // and become one operation together with the save, so neither has a race the other does not know.
  void Count(int64_t amount) {
    std::lock_guard lock(mutex_);
    if (!follows_ && started_ && amount > 0) counted_ = std::min(counted_ + amount, std::max<int64_t>(0, kMost - balance_));
  }
  bool Settle(int64_t life) { std::lock_guard lock(mutex_); return SettleLocked(life); }
  bool Earned(int64_t amount, int64_t life) { Count(amount); return amount > 0 && Started() && Settle(life); }
  Bought Buy(const std::string& item, int price) {
    std::lock_guard lock(mutex_);
    if (owned_.contains(item)) return Bought::kOwned;
    if (!SettleLocked(life_)) return Bought::kFailed;
    if ((!started_ && !follows_) || price < 0 || BalanceLocked() < price) return Bought::kPoor;
    return Write({{"buy", -int64_t(price), follows_ ? now_ : life_, item}}) ? Bought::kYes : Bought::kFailed;
  }
  // The player set the balance by hand (the save editor): an operation of its own.
  bool Edit(int64_t balance) {
    std::lock_guard lock(mutex_);
    if (!started_ || balance < 0 || balance > kMost || !SettleLocked(life_)) return false;
    return balance == balance_ || Write({{"edit", balance - balance_, life_, "-"}});
  }
  // What the save editor changes, all of it or nothing: items given and taken, the balance, the free points.
  // `revision` is the one it was looking at: with another one in the file, nothing is written.
  struct Changes { std::vector<std::string> set, drop; std::optional<int> points; std::optional<int64_t> balance; };
  bool Adjust(const Changes& c, uint64_t revision) {
    std::lock_guard lock(mutex_);
    if (!started_ || revision != next_ || !SettleLocked(life_)) return false;
    std::vector<Entry> entries;
    for (const auto& i : c.set) if (!owned_.contains(i)) entries.push_back({"set", 0, life_, i});
    for (const auto& i : c.drop) if (owned_.contains(i)) entries.push_back({"drop", 0, life_, i});
    if (c.points && *c.points >= 0 && *c.points <= 50) entries.push_back(PointsAre(*c.points));
    if (c.balance) {
      if (*c.balance < 0 || *c.balance > kMost) return false;
      if (*c.balance != balance_) entries.push_back({"edit", *c.balance - balance_, life_, "-"});
    }
    return entries.empty() || Write(entries);
  }
  // Items that are no longer sold: each goes away and what was paid for it comes back, a free point as a free point.
  // `first`: the free points a save comes with.
  bool GiveBack(const std::vector<std::string>& items, int first) {
    std::lock_guard lock(mutex_);
    if (!started_ || !SettleLocked(life_)) return false;
    std::vector<Entry> entries;
    int back = 0;
    for (const auto& i : items) {
      const auto at = owned_.find(i);
      if (at == owned_.end()) continue;
      entries.push_back({"drop", std::max<int64_t>(0, at->second), life_, i});
      back += by_point_.contains(i);
    }
    if (back) entries.push_back(PointsAre(std::min(50, PointsLocked(first) + back)));
    return entries.empty() || Write(entries);
  }
  // Prizes of achievements: the item of each and its credits, and the free points of all of them, in one write. `first` as above.
  bool Prizes(const std::vector<std::pair<std::string, int>>& items, int points, int first) {
    std::lock_guard lock(mutex_);
    if (!started_) return false;
    std::vector<Entry> entries;
    int64_t room = std::max<int64_t>(0, kMost - balance_ - counted_);
    for (const auto& [item, credits] : items) {
      if (owned_.contains(item)) return false;  // paid meanwhile
      const auto now = std::min<int64_t>(room, credits);
      room -= now;
      entries.push_back({"prize", now, life_, item});
    }
    if (points > 0) entries.push_back(PointsAre(std::min(50, PointsLocked(first) + points)));
    return !entries.empty() && Write(entries);
  }
  // A mod that was removed for good (its id in the game): what was bought for it is gone, and so is what was spent on it.
  bool Forget(const std::string& boat) {
    std::lock_guard lock(mutex_);
    const auto of = [&](const auto& all) { return std::any_of(all.begin(), all.end(), [&](const auto& i) { return Of(i.first, boat); }); };
    return !started_ || (!of(owned_) && !of(invested_)) || Write({{"forget", 0, life_, boat}});
  }
  uint64_t Revision() { std::lock_guard lock(mutex_); return next_; }
  struct Line { std::string kind, item; int64_t change = 0; int64_t when = 0; };
  std::vector<Line> Last(size_t most) {  // the newest first
    std::lock_guard lock(mutex_);
    return {lines_.rbegin(), lines_.rbegin() + std::ptrdiff_t(std::min(most, lines_.size()))};
  }
  // Money really spent on what starts like this, also on what the editor took away later.
  int64_t Invested(const std::string& start) {
    std::lock_guard lock(mutex_);
    int64_t sum = 0;
    for (auto it = invested_.lower_bound(start); it != invested_.end() && it->first.starts_with(start); ++it) sum += it->second;
    return sum;
  }
  // The free points still there, for any boat: `first` is what the save comes with. (Until 26/12/2026 each boat had its own;
  // who used more than `first` keeps what was improved and has none left.)
  int Points(int first) {
    std::lock_guard lock(mutex_);
    return PointsLocked(first);
  }
  bool Owns(const std::string& item) { std::lock_guard lock(mutex_); return owned_.contains(item); }
  int64_t Paid(const std::string& item) { std::lock_guard lock(mutex_); const auto at = owned_.find(item); return at == owned_.end() ? 0 : at->second; }
  int64_t Balance() { std::lock_guard lock(mutex_); return BalanceLocked(); }
  int64_t Life() { std::lock_guard lock(mutex_); return life_; }
  int64_t Spent() { std::lock_guard lock(mutex_); return spent_; }
  bool Started() { std::lock_guard lock(mutex_); return started_; }
  int Damaged() { std::lock_guard lock(mutex_); return damaged_; }

 private:
  int64_t BalanceLocked() const { return follows_ ? std::max<int64_t>(0, now_ - spent_) : balance_ + counted_; }
  int PointsLocked(int first) { return std::max(0, (points_fixed_ ? 0 : first) + points_); }
  bool SettleLocked(int64_t life) {
    if (counted_ <= 0) return true;
    if (!Write({{"earn", counted_, life, "-"}})) return false;
    counted_ = 0;
    return true;
  }
  static bool Of(const std::string& item, const std::string& boat) {  // Body:<boat>, Up:<boat>:..., Skin:<boat>Skin01
    const auto at = item.find(':');
    if (at == item.npos || item.compare(at + 1, boat.size(), boat)) return false;
    const auto rest = std::string_view(item).substr(at + 1 + boat.size());
    return rest.empty() || rest[0] == ':' || rest.starts_with("Skin0");
  }
  struct Entry { std::string kind; int64_t change = 0; int64_t life = 0; std::string item; int64_t when = 0; };
  Entry PointsAre(int left) { return {"points", 0, life_, std::string(kAllBoats) + std::to_string(left)}; }
  static uint32_t Sum(const std::string& text) {  // FNV-1a
    uint32_t sum = 2166136261u;
    for (const unsigned char c : text) sum = (sum ^ c) * 16777619u;
    return sum;
  }
  void Take(const std::string& line) {
    if (line.empty()) return;
    const auto cut = line.rfind(' ');
    uint32_t sum = 0;
    if (cut == std::string::npos || line.size() - cut != 9 || std::sscanf(line.c_str() + cut + 1, "%8x", &sum) != 1 || sum != Sum(line.substr(0, cut))) {
      ++damaged_;
      return;
    }
    std::istringstream in(line);
    uint64_t number = 0;
    Entry e;
    if (!(in >> number >> e.kind >> e.change >> e.life >> e.item) || number < next_) { ++damaged_; return; }  // a line repeated does not count twice
    in >> e.when;
    next_ = number + 1;
    Apply(e);
  }
  void Apply(const Entry& e) {
    started_ = true;
    balance_ += e.change;
    life_ = std::max(life_, e.life);
    if (e.kind == "buy") spent_ -= e.change;
    if (e.kind == "buy") {
      invested_[e.item] -= e.change;
      if (!e.change && e.item.starts_with("Up:")) {  // paid with a free point
        --points_;
        by_point_.insert(e.item);
      }
    }
    if (e.kind != "own") {
      lines_.push_back({e.kind, e.item, e.change, e.when});
      if (lines_.size() > 400) lines_.erase(lines_.begin(), lines_.begin() + 100);
    }
    if (e.kind == "forget") {
      const auto of = [&](const auto& i) { return Of(i.first, e.item); };
      std::erase_if(owned_, of); std::erase_if(invested_, of);
      std::erase_if(by_point_, [&](const auto& i) { return Of(i, e.item); });
    } else if (e.kind == "points") {
      if (e.item.starts_with(kAllBoats)) { points_ = std::atoi(e.item.c_str() + kAllBoats.size()); points_fixed_ = true; }  // the others were of one boat
    } else if (e.kind == "drop") {  // with money when it was given back (GiveBack)
      owned_.erase(e.item); by_point_.erase(e.item);
      spent_ -= e.change;
      if (e.change) invested_[e.item] -= e.change;
    }
    else if (e.item != "-") owned_[e.item] += -e.change;
  }
  bool Write(const std::vector<Entry>& entries) {
    std::error_code error;
    there_ = there_ || fs::exists(file_, error);
    std::string text = there_ ? (whole_ ? "" : "\n") : "HTH-WALLET-1\n";
    uint64_t number = next_;
    const auto now = int64_t(std::time(nullptr));
    for (const auto& e : entries) {
      std::string line = std::to_string(number++) + " " + e.kind + " " + std::to_string(e.change) + " " + std::to_string(e.life) + " " + e.item + " " + std::to_string(now);
      char sum[16];
      std::snprintf(sum, sizeof sum, " %08x\n", Sum(line));
      text += line + sum;
    }
    const bool ok = disk::Files().Append(file_, std::move(text));
    if (!ok) {  // unknown what is there: read it again, so memory and disk say the same
      const auto folder = file_.parent_path();
      Reload(folder);
      return false;
    }
    whole_ = there_ = true;
    next_ = number;
    for (auto e : entries) { e.when = now; Apply(e); }
    return true;
  }
  void Reload(const fs::path& folder) {
    mutex_.unlock();
    Open(folder);
    mutex_.lock();
  }

  std::mutex mutex_;
  fs::path file_;
  int64_t balance_ = 0, life_ = 0, spent_ = 0, counted_ = 0;  // counted: won, still not in the file
  int64_t now_ = 0;       // Original: the credits of a life, as they are
  bool follows_ = false;
  uint64_t next_ = 1;
  std::map<std::string, int64_t> owned_;  // and what was paid for it
  std::map<std::string, int64_t> invested_;
  std::set<std::string> by_point_;
  static constexpr std::string_view kAllBoats = "Points:*:";
  int points_ = 0;             // how many were used, below zero; once a line said how many are left, those
  bool points_fixed_ = false;  // one did
  std::vector<Line> lines_;
  bool started_ = false, whole_ = true, there_ = false;
  int damaged_ = 0;
};
inline Wallet& Mine() { static Wallet wallet; return wallet; }
}  // namespace ht::wallet
