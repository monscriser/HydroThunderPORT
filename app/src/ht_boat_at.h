#pragma once
// Tests only (HT_BOOT_TEST): ht_boat_at = "x,y,z" puts the player's boat on the course nearest to that place, the way the game's
// own recovery does (sub_8224DDE8: the piece of the course under the boat, and the boat on it), so any part of a track can be driven.
// ht_test_pilot steers along the course while the accelerator is held: a piece has its start at +128, its end at +144, how many
// come next at +212 and which at +208; the piece of a boat steered here is at +240 of its driver.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_aspect.h"
#include "ht_autopilot.h"
#include "ht_boot_test.h"

REXCVAR_DEFINE_STRING(ht_boat_at, "", "Hydro Thunder", "Tests only: puts the player's boat on the course at x,y,z; with \",free\" after them, right there");
REXCVAR_DEFINE_INT32(ht_test_pilot, 0, "Hydro Thunder", "Tests only: steers along the course; 1 the first way at a fork, 2 the second");

REXCVAR_DEFINE_INT32(ht_test_pilot_speed, 34, "Hydro Thunder", "Tests only: how fast it goes, in meters per second");

REXCVAR_DEFINE_STRING(ht_test_pilot_path, "", "Hydro Thunder", "Tests only: a file with the places (x y) it goes through instead of the course, such as a run somebody made; the boost is held");

REX_EXTERN(sub_8224DDE8);

namespace ht {
// The pieces of the course, followed from the one the race starts on. Two can be one above the other: the game tells them apart by
// where the boat came from, and a boat put somewhere came from nowhere.
inline uint32_t g_piece = 0;
inline std::vector<uint32_t> PiecesFrom(uint8_t* base, uint32_t first, size_t most) {
  std::vector<uint32_t> all;
  if (first) all.push_back(first);
  for (size_t i = 0; i < all.size() && all.size() < most; ++i)
    for (uint32_t k = 0, count = std::min<uint32_t>(REX_LOAD_U32(all[i] + 212), 8); k < count; ++k)
      if (const uint32_t next = REX_LOAD_U32(REX_LOAD_U32(all[i] + 208) + 4 * k); next && std::find(all.begin(), all.end(), next) == all.end()) all.push_back(next);
  return all;
}
// `high`: how much more a metre up or down counts than one across. `along`: only the pieces that lead this way.
inline uint32_t Nearest(uint8_t* base, const std::vector<uint32_t>& pieces, const float (&at)[3], float high = 1, float* away = nullptr, const float* along = nullptr) {
  uint32_t best = 0;
  float least = 1e30f;
  for (const uint32_t p : pieces) {
    float a[3], way[3], t = 0, length = 0, sum = 0;
    for (uint32_t i = 0; i < 3; ++i) { a[i] = aspect::Read(base, p + 128 + i * 4); way[i] = aspect::Read(base, p + 144 + i * 4) - a[i]; t += (at[i] - a[i]) * way[i]; length += way[i] * way[i]; }
    if (along && way[0] * along[0] + way[1] * along[1] <= 0) continue;
    t = length > 0 ? std::clamp(t / length, 0.0f, 1.0f) : 0;
    for (int i = 0; i < 3; ++i) { const float d = (a[i] + way[i] * t - at[i]) * (i == 2 ? high : 1); sum += d * d; }
    if (sum < least) least = sum, best = p;
  }
  if (away) *away = std::sqrt(least);
  return best;
}
// On the frame of a boat steered here: (driver, boat).
inline void TestBoatAt(PPCContext& ctx, uint8_t* base, uint32_t driver, uint32_t boat) {
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  if (!test || !boat) return;
  static std::string done;
  const std::string asked = REXCVAR_GET(ht_boat_at);
  static std::vector<uint32_t> course;
  static uint32_t raced = 0;
  if (raced != boat && REX_LOAD_U32(driver + 240)) { raced = boat; course = PiecesFrom(base, REX_LOAD_U32(driver + 240), 4000); g_piece = 0; }
  if (asked == done || course.empty()) return;  // not before the course is known
  done = asked;
  const uint32_t place = REX_LOAD_U32(boat + 128) + 64;
  std::istringstream words(asked);
  std::string word;
  float to[3], was[3];
  for (int i = 0; i < 3; ++i) {
    was[i] = aspect::Read(base, place + i * 4);
    to[i] = std::getline(words, word, ',') ? float(std::atof(word.c_str())) : was[i];
  }
  REXLOG_INFO("[ht-boat] at {:.0f} {:.0f} {:.0f}, asked for {}", was[0], was[1], was[2], asked);
  if (asked.find(',') == asked.npos) return;  // only where it is
  for (int i = 0; i < 3; ++i) aspect::Write(base, place + i * 4, to[i]);
  g_piece = Nearest(base, course, to);
  REX_STORE_U32(driver + 240, g_piece);
  // "x,y,z,free": right there, for a way the course does not know, such as a tunnel above it: the piece is moved there meanwhile.
  float by[3] = {};
  if (std::getline(words, word, ',') && g_piece) {
    float t = 0, length = 0;
    for (int i = 0; i < 3; ++i) { const float from = aspect::Read(base, g_piece + 128 + i * 4), way = aspect::Read(base, g_piece + 144 + i * 4) - from; t += (to[i] - from) * way, length += way * way; }
    t = length > 0 ? std::clamp(t / length, 0.0f, 1.0f) : 0;
    for (int i = 0; i < 3; ++i) { const float from = aspect::Read(base, g_piece + 128 + i * 4); by[i] = to[i] - (from + (aspect::Read(base, g_piece + 144 + i * 4) - from) * t); }
  }
  const auto move = [&](float sign) { for (uint32_t end : {128u, 144u}) for (uint32_t i = 0; i < 3; ++i) aspect::Write(base, g_piece + end + i * 4, aspect::Read(base, g_piece + end + i * 4) + by[i] * sign); };
  if (g_piece) move(1);
  PPCContext local = ctx;
  local.r3.u64 = boat;
  sub_8224DDE8(local, base);
  if (g_piece) move(-1);
  if (static bool told = false; !std::exchange(told, true)) for (const uint32_t p : course) REXLOG_INFO("[ht-boat] piece {:08X} {:.0f} {:.0f} {:.0f}, {} next", p, aspect::Read(base, p + 128), aspect::Read(base, p + 132), aspect::Read(base, p + 136), REX_LOAD_U32(p + 212));
  REXLOG_INFO("[ht-boat] {} pieces; now at {:.0f} {:.0f} {:.0f}", course.size(), aspect::Read(base, place), aspect::Read(base, place + 4), aspect::Read(base, place + 8));
}
inline void TestPilot(const PPCContext& ctx, uint8_t* base, uint32_t driver, uint32_t boat) {
  static const bool test = std::getenv("HT_BOOT_TEST") != nullptr;
  auto& stick = rex::input::g_test_pilot;
  auto& buttons = rex::input::g_test_pilot_buttons;
  const bool alone = autopilot::On();
  const int way = alone ? 1 : test ? REXCVAR_GET(ht_test_pilot) : 0;
  if (!way || !boat) { if (stick != 1 << 20) stick = 1 << 20, buttons = 0; return; }
  static std::chrono::steady_clock::time_point asked;
  // Not asked for a second: another race, whose boat may lie where the last one did; the last one's pieces are gone.
  if (const auto now = std::chrono::steady_clock::now(); now - std::exchange(asked, now) > std::chrono::seconds(1)) g_piece = 0;
  static std::vector<uint32_t> course;
  if (!g_piece) g_piece = REX_LOAD_U32(driver + 240), course = PiecesFrom(base, g_piece, 4000);
  if (!g_piece) return;
  autopilot::Drove();
  static float before[2], ahead[2] = {1, 0}, speed = 0;
  static std::chrono::steady_clock::time_point last, moving;
  const auto now = std::chrono::steady_clock::now();
  const float seconds = std::chrono::duration<float>(now - last).count();
  if (seconds < 0.03f) return;
  last = now;
  const uint32_t place = REX_LOAD_U32(boat + 128) + 64;
  const float at[2] = {aspect::Read(base, place), aspect::Read(base, place + 4)};
  const float went[2] = {at[0] - before[0], at[1] - before[1]}, moved = std::hypot(went[0], went[1]);
  before[0] = at[0]; before[1] = at[1];
  // Against a wall it can go round and round without getting anywhere: back on the course then, slower, and the other way at a fork.
  static float held[2] = {}, freed[2] = {};
  static std::chrono::steady_clock::time_point here, rescued;
  static int caught = 0;
  static bool started = false;  // it waits for the start as well
  if (seconds > 1) caught = 0, started = false;
  if (speed > 12) started = true;
  if (!started) here = now;
  if (seconds > 1 || std::hypot(at[0] - held[0], at[1] - held[1]) > 20) held[0] = at[0], held[1] = at[1], here = now;
  const float round = std::chrono::duration<float>(now - here).count();
  // Put back, it is often far from where it was caught already, and comes to the same wall in ten seconds: free is half a minute without one.
  if (caught && std::hypot(at[0] - freed[0], at[1] - freed[1]) > 150 && now - rescued > std::chrono::seconds(30)) caught = 0;
  if (alone && round > 5) {
    here = moving = rescued = now;
    freed[0] = at[0]; freed[1] = at[1];
    // The game's own recovery puts it on the piece, looking along it; each time again a little further on.
    uint32_t to = g_piece;
    for (int i = 0; i < caught * 2 && REX_LOAD_U32(to + 212); ++i) if (const uint32_t next = REX_LOAD_U32(REX_LOAD_U32(to + 208)); next) to = next;
    ++caught;
    for (uint32_t i = 0; i < 3; ++i) aspect::Write(base, place + i * 4, aspect::Read(base, to + 128 + i * 4));
    g_piece = to;
    REX_STORE_U32(driver + 240, to);
    PPCContext local = ctx;
    local.r3.u64 = boat;
    sub_8224DDE8(local, base);
    // The game may go back to the last piece it can put a boat on, before the same wall each time: past it then.
    if (caught > 3 && std::hypot(aspect::Read(base, place) - aspect::Read(base, to + 128), aspect::Read(base, place + 4) - aspect::Read(base, to + 132)) > 30)
      for (uint32_t i = 0; i < 3; ++i) aspect::Write(base, place + i * 4, aspect::Read(base, to + 128 + i * 4) + (i == 2 ? 1.0f : 0.0f));
    for (int i = 0; i < 2; ++i) before[i] = held[i] = aspect::Read(base, place + i * 4);
    ahead[0] = aspect::Read(base, to + 144) - aspect::Read(base, to + 128); ahead[1] = aspect::Read(base, to + 148) - aspect::Read(base, to + 132);
    if (const float length = std::hypot(ahead[0], ahead[1]); length > 0) ahead[0] /= length, ahead[1] /= length;
    REXLOG_INFO("[ht-boat] pilot caught at {:.0f} {:.0f}, {} times: back on the course at {:.0f} {:.0f}", at[0], at[1], caught, before[0], before[1]);
    return;
  }
  if (seconds > 1 || moved > 60) { moving = now; return; }  // put somewhere else
  speed = moved / seconds;
  if (speed > 3) { ahead[0] = went[0] / moved; ahead[1] = went[1] / moved; moving = now; }
  // On the monsters' island three ways lie one above the other after a fork: across alone, a boat on the upper one was on the lower one, and
  // pushed against the wall between them.
  const float there[3] = {at[0], at[1], aspect::Read(base, place + 8)};
  float away = 0, least = 0;
  g_piece = Nearest(base, PiecesFrom(base, g_piece, 6), there, alone ? 3.0f : 1.0f, &away);
  // Off one way and down on another, which does not come after its piece: the whole course is looked through. Not a way that leads back under a jump.
  if (alone && away > 24)
    if (const uint32_t other = Nearest(base, course, there, 3.0f, &least, ahead); other && least < away * 0.6f) {
      REXLOG_INFO("[ht-boat] pilot at {:.0f} {:.0f} {:.0f} fell on another way: {:.0f} from its own, {:.0f} from that", there[0], there[1], there[2], away, least);
      g_piece = other;
    }
  uint32_t piece = g_piece;
  // The place to go to, along the pieces.
  const auto point = [&](uint32_t p, uint32_t which, int i) { return aspect::Read(base, p + which + i * 4); };
  float left = 14 + speed * 0.4f, to[2] = {at[0], at[1]};
  for (int i = 0; i < 40; ++i) {
    const float from[2] = {i ? point(piece, 128, 0) : at[0], i ? point(piece, 128, 1) : at[1]}, end[2] = {point(piece, 144, 0), point(piece, 144, 1)};
    const float length = std::hypot(end[0] - from[0], end[1] - from[1]);
    const float part = length > left ? left / length : 1;
    to[0] = from[0] + (end[0] - from[0]) * part; to[1] = from[1] + (end[1] - from[1]) * part;
    left -= length;
    const uint32_t count = REX_LOAD_U32(piece + 212);
    if (left <= 0 || !count) break;
    piece = REX_LOAD_U32(REX_LOAD_U32(piece + 208) + 4 * std::min<uint32_t>(alone && caught % 4 > 1 ? 1 : way - 1, count - 1));
    if (!piece) break;
  }
  // A way of somebody's own: the place on it nearest to the boat, not far from the last one, and on from there.
  static const std::vector<std::pair<float, float>> path = [] {
    std::vector<std::pair<float, float>> all;
    std::ifstream file(REXCVAR_GET(ht_test_pilot_path));
    for (float px, py; file >> px >> py;) all.emplace_back(px, py);
    return all;
  }();
  bool following = false;
  if (!path.empty()) {
    const auto gap = [&](const std::pair<float, float>& p) { return std::hypot(p.first - at[0], p.second - at[1]); };
    size_t next = size_t(std::min_element(path.begin(), path.end(), [&](const auto& a, const auto& b) { return gap(a) < gap(b); }) - path.begin());
    if (gap(path[next]) < 60 && next + 1 < path.size()) {
      following = true;
      while (next + 1 < path.size() && gap(path[next]) < 14 + speed * 0.45f) ++next;
      to[0] = path[next].first, to[1] = path[next].second;
    }
  }
  const float x = to[0] - at[0], y = to[1] - at[1];
  const float turn = std::atan2(ahead[0] * y - ahead[1] * x, ahead[0] * x + ahead[1] * y);  // to the left above 0
  // How fast it turns already is taken off, or it swings from side to side.
  static float heading = 0;
  const float now_heading = std::atan2(ahead[1], ahead[0]), turning = std::remainder(now_heading - heading, 6.2831853f) / seconds;
  heading = now_heading;
  stick = int(std::clamp(-(turn * 1.6f - turning * 0.35f), -1.0f, 1.0f) * 32000);
  rex::input::g_test_pilot_gas = speed > (std::abs(turn) > 0.45f ? 18 : alone ? caught ? 40 : 60 : REXCVAR_GET(ht_test_pilot_speed)) ? 0 : 255;
  const float stopped = std::chrono::duration<float>(now - moving).count();
  buttons = !alone && stopped > 3 && std::fmod(stopped, 1.0f) < 0.3f ? 32 : following && std::abs(turn) < 0.35f ? 4096 : 0;  // the game's recovery
  if (static int told = 0; ++told % 60 == 0) REXLOG_INFO("[ht-boat] pilot at {:.0f} {:.0f} {:.0f}, {:.0f} m/s, to {:.0f} {:.0f}, stick {}", at[0], at[1], aspect::Read(base, place + 8), speed, to[0], to[1], int(stick));
}
}  // namespace ht
