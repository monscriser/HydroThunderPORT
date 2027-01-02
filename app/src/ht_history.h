#pragma once
// What each boat did in this profile (Reworked): estatisticas.txt, beside the wallet. One line per boat, by the id of the boat, so a
// new name, a paint, a level or an update of a mod keep it. It counts from the day the file is made; nothing is guessed
// from older saves. The race going on is written down too ("open"): a game that closes in the middle of one leaves an
// abandoned race, not a hole.
#include "ht_disk.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <locale>
#include <map>
#include <mutex>
#include <sstream>
#include <string>

namespace ht::history {
namespace fs = std::filesystem;
inline constexpr const char* kFile = "estatisticas.txt";
inline constexpr float kOff = 16;    // m/s: faster than the slow push the boats get while the countdown runs
inline constexpr float kMost = 160;  // m/s: more than any boat does; what is over it is a jump of place
struct Boat {
  int races = 0, abandoned = 0, restarts = 0, wins = 0, podiums = 0;
  double metres = 0, top = 0, seconds = 0;
  bool operator==(const Boat&) const = default;
};
class History {
 public:
  // `game`: the one that plays. The launcher only looks.
  void Open(const fs::path& profile, bool game) {
    std::lock_guard guard(lock_);
    file_ = profile / kFile; boats_.clear(); open_.clear(); since_ = 0; state_ = kNone; now_.clear();
    std::ifstream in(file_, std::ios::binary);
    in.imbue(std::locale::classic());
    std::string line;
    if (!std::getline(in, line) || !line.starts_with("HTH-STATS-1")) return;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const auto equal = line.find('=');
      if (equal == line.npos) continue;
      const auto key = line.substr(0, equal), value = line.substr(equal + 1);
      if (key == "since") since_ = std::strtoll(value.c_str(), nullptr, 10);
      else if (key == "open") open_ = value;
      else if (key.starts_with("boat:")) {
        std::istringstream v(value);
        v.imbue(std::locale::classic());
        Boat b;
        if (v >> b.races >> b.abandoned >> b.restarts >> b.wins >> b.podiums >> b.metres >> b.top >> b.seconds && std::isfinite(b.metres) && std::isfinite(b.top) && std::isfinite(b.seconds)) boats_[key.substr(5)] = b;
      }
    }
    if (game && !open_.empty()) { ++boats_[open_].abandoned; open_.clear(); Save(); }
  }
  // An event is ready, with this boat. The same one again without the menus in between is a restart.
  void Ready(const std::string& boat) {
    std::lock_guard guard(lock_);
    if (state_ == kRunning) { ++boats_[now_].restarts; open_.clear(); Save(); }
    now_ = boat; state_ = boat.empty() ? kNone : kWaiting; placed_ = false;
  }
  // The menus are on the screen.
  void Menus() {
    if (state_ == kNone) return;  // every frame
    std::lock_guard guard(lock_);
    if (state_ == kRunning) { ++boats_[now_].abandoned; open_.clear(); Save(); }
    state_ = kNone;
  }
  // One step of the boat: where it is, how fast (metres, metres per second) and how long since the last one.
  void Step(float x, float y, float vx, float vy, double seconds) {
    if (state_ != kWaiting && state_ != kRunning) return;
    std::lock_guard guard(lock_);
    const float speed = std::hypot(vx, vy), gone = std::hypot(x - x_, y - y_);
    const bool whole = placed_ && seconds > 0 && seconds < 0.25;  // a longer one is a pause
    x_ = x; y_ = y; placed_ = true;
    if (!std::isfinite(speed) || speed > kMost) return;
    if (state_ == kWaiting) {
      if (speed < kOff) return;
      state_ = kRunning; race_ = {}; open_ = now_; ++boats_[now_].races;
      if (!since_) since_ = std::time(nullptr);
      Save();
      return;
    }
    if (!whole) return;
    auto& b = boats_[now_];
    b.seconds += seconds; race_.seconds += seconds;
    if (gone > float(speed * seconds) * 3 + 2) return;  // put back on the course
    b.metres += gone; race_.metres += gone;
    b.top = std::max(b.top, double(speed)); race_.top = std::max(race_.top, double(speed));
  }
  struct Race { double metres = 0, top = 0, seconds = 0; };  // of the one going on, or the last
  Race Last() { std::lock_guard guard(lock_); return race_; }
  void Finish(int place) {  // 0: first; the official one
    std::lock_guard guard(lock_);
    if (state_ != kRunning) return;
    auto& b = boats_[now_];
    b.wins += place == 0; b.podiums += place >= 0 && place < 3;
    open_.clear(); state_ = kOver; Save();
  }
  bool Forget(const std::string& boat) {  // it was removed for good
    std::lock_guard guard(lock_);
    if (open_ == boat) open_.clear(); else if (!boats_.contains(boat)) return true;
    boats_.erase(boat);
    return Save();
  }
  bool Running() const { return state_ == kRunning; }
  Boat Of(const std::string& boat) { std::lock_guard guard(lock_); const auto it = boats_.find(boat); return it == boats_.end() ? Boat{} : it->second; }
  int64_t Since() { std::lock_guard guard(lock_); return since_; }

 private:
  bool Save() {
    if (file_.empty()) return false;
    if (!since_) since_ = std::time(nullptr);
    std::ostringstream out;
    {
      out.imbue(std::locale::classic());
      out.precision(9);
      out << "HTH-STATS-1\nsince=" << since_ << '\n';
      if (!open_.empty()) out << "open=" << open_ << '\n';
      for (const auto& [id, b] : boats_)
        out << "boat:" << id << '=' << b.races << ' ' << b.abandoned << ' ' << b.restarts << ' ' << b.wins << ' ' << b.podiums << ' ' << b.metres << ' ' << b.top << ' ' << b.seconds << '\n';
    }
    return disk::Files().Put(file_, out.str());
  }
  enum State { kNone, kWaiting, kRunning, kOver };
  std::mutex lock_;
  fs::path file_;
  std::map<std::string, Boat> boats_;
  std::string open_, now_;
  int64_t since_ = 0;
  State state_ = kNone;
  Race race_;
  float x_ = 0, y_ = 0;
  bool placed_ = false;
};
inline History& Mine() { static History history; return history; }
}  // namespace ht::history
