#pragma once
// A challenge for each day, only in Reworked: 365 of them, all different, one after the other, seven to a round and each a little
// harder than the one before. It is done by racing as always and pays once ("Day:20822" in the wallet), less than a win of
// the level it asks: the seven of a round give 1,300 credits and one free point, about three good races.
//
// What has to be bought first is never asked: a track or a mode the player does not have gives way to a race on one that is there.
// The one of today and how much of it is done are in desafios.txt, beside the wallet:
//   HTH-DAY-1 / day=<days since 1970> / task=<kind track level place count value> / done=<n> / seen=<tracks>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "ht_disk.h"
#include "ht_upgrades.h"
#include "ht_wallet.h"

namespace ht::challenges {
namespace fs = std::filesystem;
enum Kind { kRace, kRing, kGauntlet, kSpeed, kTime, kEvents, kFar, kTracks, kStreak, kKinds };
// level: 0 any, 1 Pro or higher, 2 Expert or higher; place: 0 a win, 2 the podium; count: how many times; value: mph, seconds or km.
struct Task {
  int kind = kRace, track = -1, level = 0, place = 2, count = 1, value = 0;
  auto operator<=>(const Task&) const = default;
};
struct Prize { int credits, points; };
inline constexpr int kYear = 365, kRound = 7, kFirst = 20822;  // kFirst: Monday, 4 January 2027
inline constexpr Prize kPrizes[kRound] = {{100, 0}, {125, 0}, {150, 0}, {175, 0}, {200, 0}, {250, 0}, {300, 1}};
inline constexpr const char* kTrackIds[] = {"Hydroelectric", "Asgard", "Tropical", "Stadium", "Babylon", "Sewers", "City", "Area51", "Pack01Track01", "Pack01Track02", "Pack01Track03"};
inline constexpr int kTrackCount = int(std::size(kTrackIds));
inline int TrackOf(const std::string& id) { for (int i = 0; i < kTrackCount; ++i) if (id == kTrackIds[i]) return i; return -1; }
inline int Number(int64_t day) { return int(((day - kFirst) % kYear + kYear) % kYear); }
inline int64_t Today() {  // by the clock of the player
  static const char* const test = std::getenv("HT_BOOT_TEST") ? std::getenv("HT_TEST_DAY") : nullptr;
  if (test) return std::atoll(test);
  const std::time_t now = std::time(nullptr);
  std::tm at{};
#if defined(_WIN32)
  localtime_s(&at, &now);
#else
  localtime_r(&now, &at);
#endif
  return std::chrono::sys_days(std::chrono::year(at.tm_year + 1900) / (at.tm_mon + 1) / at.tm_mday).time_since_epoch().count();
}
// How hard one is, from about 1 to 10.
inline double Weight(const Task& t) {
  const double level[] = {0, 1.6, 3.4}, place = t.place ? 1 : 2.4;
  switch (t.kind) {
    case kRace: case kRing: case kGauntlet: return place + level[t.level] + (t.kind == kRing ? .5 : t.kind == kGauntlet ? .7 : 0) + (t.count - 1) * 1.5;
    case kSpeed: return .6 + (t.value - 115) * .12;
    case kTime: { const double gold = wallet::TrackSeconds(kTrackIds[t.track]); return 2 + (1.3 - t.value / gold) * 18; }
    case kEvents: case kTracks: return (t.count - 1) * (t.place ? 1.05 : 1.5) + level[t.level] * .9 + .4;
    case kFar: return t.value / 6.0;
    default: return t.count * 1.7 + level[t.level];
  }
}
// The 365, always the same and in the same order: everything that can be asked, from the easiest to the hardest, in seven parts;
// each day of a round takes from its own part one that repeats neither the kind nor the track of the days around it.
inline const std::vector<Task>& Year() {
  static const std::vector<Task> year = [] {
    std::vector<Task> all;
    for (int track = 0; track < kTrackCount; ++track) {
      for (int level = 0; level < 3; ++level) for (int place : {2, 0}) for (int count : {1, 2, 3}) all.push_back({kRace, track, level, place, count});
      for (int kind : {kRing, kGauntlet}) for (int place : {2, 0}) for (int count : {1, 2}) all.push_back({kind, track, 0, place, count});
      for (int mph : {115, 120, 125, 130, 135}) all.push_back({kSpeed, track, 0, 2, 1, mph});
      for (double more : {1.3, 1.2, 1.1}) all.push_back({kTime, track, 0, 2, 1, int(wallet::TrackSeconds(kTrackIds[track]) * more / 5 + .5) * 5});
    }
    for (int level = 0; level < 3; ++level) {
      for (int place : {2, 0}) for (int count = 2; count <= 5; ++count) all.push_back({kEvents, -1, level, place, count});
      for (int place : {2, 0}) for (int count = 2; count <= 4; ++count) all.push_back({kTracks, -1, level, place, count});
      for (int count : {2, 3, 4}) all.push_back({kStreak, -1, level, 0, count});
    }
    for (int km = 8; km <= 40; km += 2) all.push_back({kFar, -1, 0, 2, 1, km});
    std::stable_sort(all.begin(), all.end(), [](const Task& a, const Task& b) { const double x = Weight(a), y = Weight(b); return x != y ? x < y : a < b; });
    // The same draw in every machine: no function of the library.
    uint32_t seed = 20270104;
    const auto draw = [&](size_t n) { seed = seed * 1664525u + 1013904223u; return size_t((uint64_t(seed) * n) >> 32); };
    std::array<std::vector<Task>, kRound> part;
    for (size_t i = 0; i < all.size(); ++i) part[i * kRound / all.size()].push_back(all[i]);
    std::vector<Task> out;
    for (int day = 0; day < kYear; ++day) {
      auto& from = part[size_t(day % kRound)];
      size_t best = 0;
      int least = 1 << 20;
      for (int k = 0; k < 60; ++k) {
        const size_t at = draw(from.size());
        int bad = 0;
        for (int back = 1; back <= 6 && back <= day; ++back) {
          const auto& was = out[size_t(day - back)];
          bad += (was.kind == from[at].kind) * (back == 1 ? 50 : back < 4 ? 4 : 1) + (was.track >= 0 && was.track == from[at].track) * (back == 1 ? 50 : 8);
        }
        if (bad < least) least = bad, best = at;
      }
      out.push_back(from[best]);
      from.erase(from.begin() + std::ptrdiff_t(best));
    }
    return out;
  }();
  return year;
}
// What the player can do of it: `owns` says whether a track is there in a mode ("Race:", "Slalom:", "TimeTrial:").
template <typename Owns>
inline Task Fit(Task t, int number, const Owns& owns) {
  std::vector<int> have;
  for (int i = 0; i < kTrackCount; ++i) if (owns("Race:", i)) have.push_back(i);
  if (have.empty()) have.push_back(0);
  if (t.kind == kTracks) {
    if (int(have.size()) < t.count) t.kind = kEvents;
    return t;
  }
  if (t.track < 0) return t;
  const bool here = std::find(have.begin(), have.end(), t.track) != have.end();
  if (!here) {
    const int now = have[size_t(number) % have.size()];
    if (t.kind == kTime) t.value = int(t.value / wallet::TrackSeconds(kTrackIds[t.track]) * wallet::TrackSeconds(kTrackIds[now]) / 5 + .5) * 5;
    t.track = now;
  }
  if ((t.kind == kRing && !owns("Slalom:", t.track)) || (t.kind == kGauntlet && !owns("TimeTrial:", t.track))) t.kind = kRace;
  return t;
}
struct Event { std::string mode, track; int level = 0, place = -1; double mph = 0, seconds = 0, metres = 0; };  // level: as in Task

class Challenges {
 public:
  void Open(const fs::path& profile) {
    std::lock_guard guard(lock_);
    file_ = profile / "desafios.txt"; day_ = 0; done_ = 0; seen_.clear(); task_ = {};
    std::ifstream in(file_, std::ios::binary);
    std::string line;
    if (std::getline(in, line) && line.starts_with("HTH-DAY-1"))
      while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const auto equal = line.find('=');
        if (equal == line.npos) continue;
        std::istringstream v(line.substr(equal + 1));
        const auto key = line.substr(0, equal);
        if (key == "day") v >> day_;
        else if (key == "done") v >> done_;
        else if (key == "seen") for (int t; v >> t;) seen_.insert(t);
        else if (key == "task" && !(v >> task_.kind >> task_.track >> task_.level >> task_.place >> task_.count >> task_.value)) day_ = 0;
      }
    if (task_.kind < 0 || task_.kind >= kKinds || task_.track < -1 || task_.track >= kTrackCount || task_.count < 1 || task_.level < 0 || task_.level > 2 || done_ < 0) day_ = 0;
  }
  struct Now { Task task; int number = 0, step = 0; double done = 0, goal = 1; bool paid = false; Prize prize{}; };
  Now Today() { std::lock_guard guard(lock_); Renew(); return Shown(); }
  // An event ended, by this player. Says what it paid, when it was the last that was missing.
  Prize Ended(const Event& e) {
    std::lock_guard guard(lock_);
    Renew();
    if (Paid()) return {};
    const int track = TrackOf(e.track);
    const bool placed = e.place >= 0 && e.place <= task_.place, level = e.level >= task_.level, here = task_.track < 0 || task_.track == track;
    const double before = done_;
    switch (task_.kind) {
      case kRace: case kRing: case kGauntlet: done_ += placed && level && here && e.mode == (task_.kind == kRace ? "Race" : task_.kind == kRing ? "Slalom" : "TimeTrial"); break;
      case kSpeed: if (here && e.mph + .5 >= task_.value) done_ = 1; break;
      case kTime: if (here && e.mode == "Race" && e.seconds > 20 && e.seconds <= task_.value) done_ = 1; break;
      case kEvents: done_ += placed && level; break;
      case kFar: done_ += std::max(0.0, e.metres) / 1000; break;
      case kTracks: if (placed && level && track >= 0 && seen_.insert(track).second) ++done_; break;
      case kStreak: done_ = placed && level ? done_ + 1 : 0; break;
    }
    if (done_ != before) Save();
    return Pay();
  }
  bool Done() { std::lock_guard guard(lock_); return done_ >= Goal(); }

 private:
  static std::string Item(int64_t day) { return "Day:" + std::to_string(day); }
  double Goal() const { return task_.kind == kFar ? task_.value : task_.kind == kSpeed || task_.kind == kTime ? 1 : task_.count; }
  bool Paid() const { return wallet::Mine().Owns(Item(day_)); }
  Prize Pay() {
    if (done_ < Goal() || Paid()) return {};
    const auto prize = kPrizes[Number(day_) % kRound];
    return wallet::Mine().Prizes({{Item(day_), prize.credits}}, prize.points, upgrades::kPoints) ? prize : Prize{};
  }
  Now Shown() const { const int n = Number(day_); return {task_, n, n % kRound, std::min(done_, Goal()), Goal(), Paid(), kPrizes[n % kRound]}; }
  void Renew() {
    const auto today = challenges::Today();
    if (today == day_) return;
    day_ = today; done_ = 0; seen_.clear();
    const int number = Number(day_);
    task_ = Fit(Year()[size_t(number)], number, [](const char* mode, int track) {
      const std::string id = kTrackIds[track], key = mode + id;
      if (std::string_view(mode) == "Slalom:") { for (const char* c : {":CourseC", ":CourseB", ":CourseA"}) if (wallet::Mine().Owns(key + c)) return true; return false; }
      return wallet::Mine().Owns(key) || (!track && std::string_view(mode) == "Race:");  // the first track comes free
    });
    Save();
  }
  void Save() {
    if (file_.empty()) return;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "HTH-DAY-1\nday=" << day_ << "\ntask=" << task_.kind << ' ' << task_.track << ' ' << task_.level << ' ' << task_.place << ' ' << task_.count << ' ' << task_.value << "\ndone=" << done_ << "\nseen=";
    for (const int t : seen_) out << t << ' ';
    out << '\n';
    disk::Files().Put(file_, out.str());
  }
  std::mutex lock_;
  fs::path file_;
  int64_t day_ = 0;
  Task task_;
  double done_ = 0;
  std::set<int> seen_;
};
inline Challenges& Mine() { static Challenges all; return all; }

// `say(pt, en, es)`: the text in the language of the player; `track`: its name there.
template <typename Say>
inline std::string Words(const Task& t, const std::string& track, const Say& say) {
  const bool win = t.place == 0, many = t.count > 1;
  std::string text;
  switch (t.kind) {
    case kRace: text = many ? win ? say("Vença {n} vezes em {t}.", "Win {n} times at {t}.", "Gana {n} veces en {t}.") : say("Suba ao pódio {n} vezes em {t}.", "Finish on the podium {n} times at {t}.", "Sube al podio {n} veces en {t}.")
                            : win ? say("Vença uma corrida em {t}.", "Win a race at {t}.", "Gana una carrera en {t}.") : say("Suba ao pódio em {t}.", "Finish on the podium at {t}.", "Sube al podio en {t}."); break;
    case kRing: text = many ? win ? say("Vença {n} vezes no Mestre dos Anéis em {t}.", "Win {n} times in Ring Master at {t}.", "Gana {n} veces en Máster de aros en {t}.") : say("Suba ao pódio {n} vezes no Mestre dos Anéis em {t}.", "Finish on the podium {n} times in Ring Master at {t}.", "Sube al podio {n} veces en Máster de aros en {t}.")
                            : win ? say("Vença no Mestre dos Anéis em {t}.", "Win in Ring Master at {t}.", "Gana en Máster de aros en {t}.") : say("Suba ao pódio no Mestre dos Anéis em {t}.", "Finish on the podium in Ring Master at {t}.", "Sube al podio en Máster de aros en {t}."); break;
    case kGauntlet: text = many ? win ? say("Vença {n} vezes no modo Desafio em {t}.", "Win {n} times in Gauntlet at {t}.", "Gana {n} veces en el modo Desafío en {t}.") : say("Suba ao pódio {n} vezes no modo Desafio em {t}.", "Finish on the podium {n} times in Gauntlet at {t}.", "Sube al podio {n} veces en el modo Desafío en {t}.")
                                : win ? say("Vença no modo Desafio em {t}.", "Win in Gauntlet at {t}.", "Gana en el modo Desafío en {t}.") : say("Suba ao pódio no modo Desafio em {t}.", "Finish on the podium in Gauntlet at {t}.", "Sube al podio en el modo Desafío en {t}."); break;
    case kSpeed: text = say("Passe de {n} mph em {t}.", "Go over {n} mph at {t}.", "Supera las {n} mph en {t}."); break;
    case kTime: text = say("Termine a corrida em {t} em até {n}.", "Finish the race at {t} within {n}.", "Termina la carrera en {t} en {n} o menos."); break;
    case kEvents: text = win ? say("Vença {n} provas hoje.", "Win {n} events today.", "Gana {n} pruebas hoy.") : say("Suba ao pódio {n} vezes hoje.", "Finish on the podium {n} times today.", "Sube al podio {n} veces hoy."); break;
    case kFar: text = say("Corra {n} km hoje.", "Race {n} km today.", "Corre {n} km hoy."); break;
    case kTracks: text = win ? say("Vença em {n} pistas diferentes hoje.", "Win on {n} different tracks today.", "Gana en {n} pistas diferentes hoy.") : say("Suba ao pódio em {n} pistas diferentes hoje.", "Finish on the podium on {n} different tracks today.", "Sube al podio en {n} pistas diferentes hoy."); break;
    default: text = say("Vença {n} provas seguidas.", "Win {n} events in a row.", "Gana {n} pruebas seguidas."); break;
  }
  if (t.level) text += std::string(" ") + (t.level == 1 ? say("Nível Profissional ou acima.", "Level Pro or higher.", "Nivel Profesional o superior.") : say("Nível Especialista ou Insana.", "Level Expert or Insane.", "Nivel Experto o Demente."));
  char n[16];
  if (t.kind == kTime) std::snprintf(n, sizeof n, "%d:%02d", t.value / 60, t.value % 60);
  else std::snprintf(n, sizeof n, "%d", t.kind == kSpeed || t.kind == kFar ? t.value : t.count);
  const auto put = [&](const char* mark, const std::string& with) { if (const auto at = text.find(mark); at != text.npos) text.replace(at, 3, with); };
  put("{t}", track); put("{n}", n);
  return text;
}
}  // namespace ht::challenges
