#pragma once
// The measuring package only: both sticks pressed in together (L3 + R3) on a list of tracks, and the game goes through all of that
// list by itself, then stops: 11 races, 11 of Ring Master (its first level) or 11 of Gauntlet. On the board of a championship
// it races that championship to its end. The same two buttons stop it before; pressed again, it goes on with the tracks left.
// The bench's pilot steers (ht_boat_at.h); this one presses the buttons of the menus between two races. During a race the
// player's own buttons still count, so it can be paused and the settings changed.
// Pressed in a race, it only drives: that race and the next ones the player chooses, until it is turned off.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <utility>
#include <algorithm>

#include <rex/logging.h>

#include "ht_boot_test.h"
#include "ht_mode.h"
#include "ht_notice.h"
#include "ht_rest.h"

namespace ht::autopilot {
inline constexpr size_t kTracks = 11;
enum Kind { kNone, kRaces, kRings, kGauntlet, kChampionship };
inline constexpr size_t kMost[] = {0, kTracks, kTracks, kTracks, 1000};
inline constexpr uint16_t kDown = 2, kLeft = 4, kRight = 8, kA = 4096, kBoth = 64 | 128;
inline bool Allowed() {
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
  return true;
#else
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  return test;
#endif
}
// The measuring package has every track and championship open, with no purchase: only the answer changes, never the save.
inline bool OpenAll() {
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
  return true;
#else
  static const bool test = Allowed() && std::getenv("HT_TEST_OPEN_ALL");
  return test;
#endif
}
enum class Step { kOff, kFind, kStart, kRace, kAfter, kWait };
inline std::atomic<Step> g_step{Step::kOff};
inline std::atomic<bool> g_over{false}, g_end{false};
inline std::atomic<int64_t> g_drove{0};
inline std::mutex g_name_lock;
inline std::string g_name;  // the track chosen
inline bool On() { return g_step.load(std::memory_order_relaxed) != Step::kOff; }
inline void Named(const std::string& track) { std::lock_guard guard(g_name_lock); g_name = track; }
inline std::string Name() { std::lock_guard guard(g_name_lock); return g_name; }
// The game builds a screen when it opens it: the last one is the list of tracks.
inline std::atomic<int> g_list{kNone};
inline std::atomic<bool> g_menu{false};  // back on the menu of the modes: a championship is over
inline void Opened(const std::string& file) {
  if (file.ends_with("MessageBox.akprj")) return;  // built with the menus, shown when needed
  const auto is = [&](const char* name) { return file.ends_with(std::string("Screens/") + name + ".akprj"); };
  g_list = is("GameConfigRace") ? kRaces : is("GameConfigSlalom") ? kRings : is("GameConfigTimeTrial") ? kGauntlet : is("Championship") ? kChampionship : kNone;
  g_menu = is("SinglePlayer") || is("GameConfigChampionship");
  if (Allowed()) REXLOG_INFO("[ht-pilot] screen {}", file);
}
// A on something locked asks to buy it: never with the credits of the player while the machine presses. It goes to the next one.
inline std::atomic<bool> g_locked{false};
inline bool Refuse() {
  const Step step = g_step;
  if (step == Step::kOff || step == Step::kWait) return false;
  g_locked = true;
  return true;
}
inline void Over() { if (On()) g_over = true; }
inline bool End() { return g_end.load(std::memory_order_relaxed); }  // a race that does not end by itself
inline void Drove() { g_drove.store(rest::NowMs(), std::memory_order_relaxed); }
struct Pad { uint16_t buttons = 0; uint8_t gas = 0; int16_t steer = 0; bool ours = false; };

class Run {
 public:
  static Run& Get() { static Run run; return run; }
  Run() {  // the bench starts further on
    const char *test = std::getenv("HT_BOOT_TEST"), *from = std::getenv("HT_TEST_PILOT_FROM");
    if (test && from) for (size_t& n : next_) n = size_t(std::atoi(from));
  }
  // Each time the game reads the pad of the player: what it held -> what the game is told.
  Pad Read(uint16_t held) {
    const int64_t now = rest::NowMs();
    const bool both = (held & kBoth) == kBoth;
    if (both && !both_) Toggle(now);
    both_ = both;
    Pad pad;
    if (!On()) return pad;
    const bool race = rest::g_race.load(std::memory_order_relaxed);
    switch (g_step.load()) {
      case Step::kFind: Find(now); break;
      case Step::kStart:
        if (race) { racing_ = Name(); Go(Step::kRace, now); spent_ = 0; g_over = g_end = false; break; }
        if (kind_ == kChampionship && g_menu) { Done(); break; }  // that board was the last one
        if (now - since_ > 90000) { Stop("a race did not start"); break; }
        if (Free(now)) {
          if (kind_ != kChampionship && g_list == kind_ && (g_locked.exchange(false) || ++taps_ > 3)) {  // it does not open: locked
            REXLOG_INFO("[ht-pilot] {} of the list does not open", next_[kind_] + 1);
            if (++next_[kind_] >= kMost[kind_]) { Done(); break; }
            Look(now);
          } else Tap(kA, 3000, now);
        }
        break;
      case Step::kRace: {
        if (g_over.load()) { if (!all_) { REXLOG_INFO("[ht-pilot] {} over", racing_); Go(Step::kWait, now); return pad; } REXLOG_INFO("[ht-pilot] {} over, {} of {}", racing_, next_[kind_] + 1, kMost[kind_]); ++next_[kind_]; Go(Step::kAfter, now); wait_ = now + 9000; break; }
        if (!race) { if (all_) Stop("the race was left"); else Go(Step::kWait, now); return pad; }
        const bool driving = now - g_drove.load(std::memory_order_relaxed) < 300;
        if (driving) spent_ += std::min<int64_t>(now - last_, 300);
        if (spent_ > 600000 && !g_end.exchange(true)) REXLOG_WARN("[ht-pilot] {}: 10 minutes, ended", racing_);
        last_ = now;
        if (driving && rex::input::g_test_pilot != 1 << 20)
          return {uint16_t((held & ~kBoth) | rex::input::g_test_pilot_buttons), uint8_t(rex::input::g_test_pilot_gas), int16_t(rex::input::g_test_pilot), true};
        return pad;  // paused, or not started: the player's
      }
      case Step::kWait:  // the player is in the menus
        if (!race) { left_ = true; g_end = false; }
        else if (std::exchange(left_, false)) { racing_ = Name(); spent_ = 0; g_over = g_end = false; Go(Step::kRace, now); }
        return pad;
      case Step::kAfter:
        if (race) { if (Free(now)) Tap(kA, 3000, now); break; }
        g_end = false;
        if (kind_ == kChampionship) {  // its board comes back by itself, until the list of the championships does
          if (g_list == kind_) { taps_ = 0; Go(Step::kStart, now); wait_ = now + 4000; }
          else if (g_menu || now - since_ > 90000) Done();
          else if (Free(now)) Tap(kA, 3000, now);
          break;
        }
        if (next_[kind_] >= kMost[kind_]) { Done(); break; }
        Look(now + 5000);
        break;
      default: break;
    }
    if (!On()) return pad;
    return {now < down_ ? button_ : uint16_t(0), 0, 0, true};
  }

 private:
  enum class Text { kOn, kDrives, kStopped, kDone, kWhere };
  static void Tell(Text what) {
    const char* const title[] = {"Piloto automático", "Autopilot", "Piloto automático"};
    const char* const text[][3] = {
        {"Ligado: vai correr as pistas que faltam. L3 + R3 desliga.", "On: it races the tracks left. L3 + R3 turns it off.", "Activado: corre las pistas que faltan. L3 + R3 lo apaga."},
        {"Ligado: ele dirige e você escolhe as pistas. L3 + R3 desliga.", "On: it drives, you choose the tracks. L3 + R3 turns it off.", "Activado: conduce, tú eliges las pistas. L3 + R3 lo apaga."},
        {"Desligado.", "Off.", "Apagado."},
        {"Pronto: chegou ao fim da lista.", "Done: the end of the list.", "Listo: fin de la lista."},
        {"Entre na lista de pistas ou numa corrida e aperte L3 + R3.", "Enter a list of tracks or a race and press L3 + R3.", "Entra en una lista de pistas o en una carrera y pulsa L3 + R3."}};
    const auto language = rex::cvar::GetFlagByName("ht_ui_language");
    const int k = language.starts_with("pt") ? 0 : language.starts_with("es") ? 2 : 1;
    notice::Say(title[k], text[int(what)][k]);
    REXLOG_INFO("[ht-pilot] {}", text[int(what)][1]);
  }
  void Toggle(int64_t now) {
    if (On()) return Stop("asked");
    g_over = g_end = false;
    all_ = !rest::g_race;
    if (!all_) { left_ = false; racing_ = Name(); spent_ = 0; last_ = now; Go(Step::kRace, now); }
    else if (g_list == kNone) return Tell(Text::kWhere);
    else {
      kind_ = Kind(g_list.load());
      if (kind_ == kChampionship) next_[kind_] = 0, taps_ = 0, Go(Step::kStart, now), wait_ = now + 600;
      else Look(now + 600);
    }
    Tell(all_ ? Text::kOn : Text::kDrives);
  }
  void Stop(const char* why) { REXLOG_INFO("[ht-pilot] stopped: {}", why); g_step = Step::kOff; g_end = false; Tell(Text::kStopped); }
  void Go(Step step, int64_t now) { g_step = step; since_ = last_ = now; }
  void Look(int64_t from) { Go(Step::kFind, from); wait_ = from; taps_ = 0; down_ = 0; }
  bool Free(int64_t now) const { return now >= wait_; }
  void Tap(uint16_t button, int64_t after, int64_t now) { button_ = button; down_ = now + 200; wait_ = down_ + after; }
  // To the first of the list, and from there to the right.
  void Find(int64_t now) {
    if (!Free(now)) return;
    if (g_list != kind_) {  // a panel of the race that ended is still in front
      if (now - since_ > 60000) return Stop("no list of tracks");
      taps_ = 0;
      return Tap(kA, 3000, now);
    }
    const int tap = taps_++, track = int(next_[kind_] % kTracks), level = kind_ == kRings ? int(next_[kind_] / kTracks) : -1;
    if (tap < 12) return Tap(kLeft, 350, now);
    if (tap < 12 + track) return Tap(kRight, 450, now);
    if (level >= 0) {
      if (tap == 12 + track) return Tap(kDown, 450, now);
      if (tap < 16 + track) return Tap(kLeft, 450, now);
      if (tap < 16 + track + level) return Tap(kRight, 450, now);
    }
    REXLOG_INFO("[ht-pilot] {} of the list", next_[kind_] + 1);
    Go(Step::kStart, now);
    taps_ = 0;
    wait_ = now + 600;
  }
  void Done() { next_[kind_] = 0; g_step = Step::kOff; g_end = false; Tell(Text::kDone); }
  bool both_ = false, all_ = true, left_ = false;
  Kind kind_ = kRaces;
  size_t next_[5] = {};  // place in each list
  std::string racing_;
  uint16_t button_ = 0;
  int taps_ = 0;
  int64_t down_ = 0, wait_ = 0, since_ = 0, last_ = 0, spent_ = 0;
};
}  // namespace ht::autopilot
