#pragma once
// Every boat in every difficulty: who races above the category of the boat gets speed and acceleration enough to win there.
// In both modes, only for who plays here, and never written anywhere: the database, the bars of the factory, the limits of
// the garage and what was bought stay as they are; the upgrades come after, on top. docs/reworked/EQUILIBRIO.md has the
// numbers and why.
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <string_view>

namespace ht::balance {
// What the originals have for each bar, 1 to 10: top speed in mph and thrust for each unit of mass.
inline constexpr float kMph[] = {131, 134, 137, 140, 144, 146, 148, 152, 156, 160}, kPush[] = {24, 25.7f, 27.4f, 29, 30.7f, 32.4f, 35, 37.5f, 40, 42.5f};
inline constexpr int kWhole = 32;  // raising stops here, in the sum of the four bars: an Expert boat has 27 to 33
using Bars = std::array<int, 4>;   // speed, acceleration, handling, air
struct Boat { Bars bars{5, 5, 5, 5}; char group = 0; float mph = 0, push = 0; };  // group: the class, A Expert, B Pro, C Novice, S
inline std::map<std::string, Boat, std::less<>>& Boats() { static std::map<std::string, Boat, std::less<>> all; return all; }

// The least speed and acceleration of a race. Levels: 0 Expert, 1 Pro, 2 Novice, 3 Insane, -1 none (the local network).
inline constexpr int Least(int level) { return level == 0 || level == 3 ? 8 : level == 1 ? 6 : 0; }
inline Bars Lift(Bars bars, int least) {
  for (bool more = true; more;) {  // one each time, so that the sum does not leave one of them behind
    more = false;
    for (size_t i : {0u, 1u}) if (bars[i] < least && bars[0] + bars[1] + bars[2] + bars[3] < kWhole) ++bars[i], more = true;
  }
  return bars;
}
// An original only above its category; the boats of the mods always; the duck stays a joke, in its two bodies (SuperDuck is the one raced in Reworked).
inline bool Below(std::string_view name, char group, int level) {
  if (!Least(level) || name == "RubberDucky" || name == "SuperDuck") return false;
  if (name.starts_with("Mod_")) return true;
  const int rank = group >= 'A' && group <= 'C' ? group - 'A' : 3;
  return rank > (level == 1 ? 1 : 0);
}
struct Raised { Bars bars{}; float speed = 1, thrust = 1; bool any = false; };  // times what the boat has
inline Raised Of(std::string_view name, int level) {
  Raised r;
  const auto at = Boats().find(name);
  if (at == Boats().end()) return r;
  const auto& b = at->second;
  r.bars = b.bars;
  if (!Below(name, b.group, level)) return r;
  r.bars = Lift(b.bars, Least(level));
  const auto times = [](int bar, int was, const float* table, float own) { return bar > was && own > 0 ? std::max(1.0f, table[bar - 1] / own) : 1.0f; };
  r.speed = times(r.bars[0], b.bars[0], kMph, b.mph);
  r.thrust = times(r.bars[1], b.bars[1], kPush, b.push);
  r.any = r.bars != b.bars;
  return r;
}
}  // namespace ht::balance
