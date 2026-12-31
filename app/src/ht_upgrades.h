#pragma once
// The upgrades of the boats: what each one changes in the physics of the game, how far it goes and what it costs. Only
// in Reworked. Nothing here knows how the garage is drawn.
//
// A boat reads its numbers from BoatBodyDB when an event loads: the engine in sub_82284660, the hull in sub_82282270.
// They keep a copy of their own, so the database (and the boats of the rivals, the menus and Original) never change and
// an upgrade bought later only counts from the next event on. 50% is the boat as it left the factory; every step adds
// 5 points, up to 100%. What is added is a part of the boat's own number, so two boats at 100% are still two boats.
// No boat gets everything: only the two things it is best at go up to 100%, the others stop before (Limits).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "ht_wallet.h"

namespace ht::upgrades {
enum Attribute { kSpeed, kAcceleration, kHandling, kStability, kNitro, kAttributes };
inline constexpr std::array<const char*, kAttributes> kIds{"speed", "acceleration", "handling", "stability", "nitro"};
inline constexpr int kFactory = 50, kStep = 5, kFull = 100, kPoints = 5;  // points: the free steps of a save, for any boat
using Levels = std::array<int, kAttributes>;
inline constexpr Levels kStock{kFactory, kFactory, kFactory, kFactory, kFactory}, kWhole{kFull, kFull, kFull, kFull, kFull};
// The four bars of ten of a boat, in the order of Attribute (the last is the control in the air); nitro has none.
using Bars = std::array<int, 4>;
inline constexpr int kThird = 75, kLast = 65, kNitroTop = 80;
inline Levels Limits(const Bars& factory) {
  std::array<int, 4> order{0, 1, 2, 3};
  std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return factory[size_t(a)] > factory[size_t(b)]; });
  Levels limits = kWhole;
  limits[size_t(order[2])] = kThird; limits[size_t(order[3])] = kLast; limits[kNitro] = kNitroTop;
  return limits;
}
// What each boat comes with, by its name (ht_pack.h reads it). A boat that is not here (its mod was taken out) has no limit,
// so nothing of it is touched meanwhile.
inline std::map<std::string, Bars, std::less<>>& Factory() { static std::map<std::string, Bars, std::less<>> bars; return bars; }
inline Levels LimitsOf(std::string_view boat) {
  const auto at = Factory().find(boat);
  return at == Factory().end() ? kWhole : Limits(at->second);
}
// The bar the game shows with what was bought: at the limit it is full for the two best, 8 for the third, 7 for the last;
// one more at least from the first step, and never full where the boat is not at its best.
inline int Bar(int factory, int level, int limit = kFull) {
  if (level <= kFactory || factory >= 10) return factory;
  const int top = limit >= kFull ? 10 : std::min(9, std::max(limit >= kThird ? 8 : 7, factory + 1)), room = top - factory, all = limit - kFactory;
  return room <= 0 ? factory : std::min(top, factory + std::max(1, (room * (std::min(level, limit) - kFactory) + all / 2) / all));
}

// How much of its own number an attribute gains at 100%. Measured in docs/reworked/MELHORIAS.md.
inline constexpr float kTop[kAttributes] = {0.08f, 0.30f, 0.20f, 0.50f, 0.40f};
inline float Gain(const Levels& levels, Attribute a) {
  const float t = float(std::clamp(levels[a], kFactory, kFull) - kFactory) / float(kFull - kFactory);
  return 1.0f + kTop[a] * t;
}

// The step that arrives at `to`. Five attributes of one boat, all the way up, are 6,250 credits: some 14 wins.
inline int Cost(int to) {
  static constexpr int kCost[] = {25, 50, 50, 75, 100, 100, 150, 200, 225, 275};
  const int i = (to - kFactory) / kStep - 1;
  return i < 0 || i >= int(std::size(kCost)) || (to - kFactory) % kStep ? 0 : kCost[i];
}

// Each step is an item of the wallet: money and step go in one line of its journal, and the same step is never paid twice.
// A step paid with a free point is there with no money, so it never comes back.
inline std::string Item(std::string_view boat, Attribute a, int to) {
  return "Up:" + std::string(boat) + ":" + kIds[a] + ":" + std::to_string(to);
}
inline Levels Bought(std::string_view boat) {
  Levels levels = kStock;
  const auto limits = LimitsOf(boat);
  for (int a = 0; a < kAttributes; ++a)
    while (levels[a] < limits[a] && wallet::Mine().Owns(Item(boat, Attribute(a), levels[a] + kStep))) levels[a] += kStep;
  return levels;
}
inline int PointsLeft() { return wallet::Mine().Points(kPoints); }
// `from` is the level the player saw: a second press of the button, with the step already done, buys nothing.
inline wallet::Bought Improve(std::string_view boat, Attribute a, int from, bool point) {
  const int now = Bought(boat)[a];
  if (now != from || now >= LimitsOf(boat)[a]) return wallet::Bought::kOwned;
  if (point && PointsLeft() <= 0) return wallet::Bought::kPoor;
  return wallet::Mine().Buy(Item(boat, a, now + kStep), point ? 0 : Cost(now + kStep));
}
// Steps over the limits, of the versions that had none: they go, and what was paid for them (credits or free points) comes back.
inline int GiveBack() {
  std::vector<std::string> over;
  for (const auto& [boat, bars] : Factory()) {
    const auto limits = Limits(bars);
    for (int a = 0; a < kAttributes; ++a)
      for (int to = limits[a] + kStep; to <= kFull; to += kStep)
        if (auto item = Item(boat, Attribute(a), to); wallet::Mine().Owns(item)) over.push_back(std::move(item));
  }
  return over.empty() || wallet::Mine().GiveBack(over, kPoints) ? int(over.size()) : -1;
}

// The numbers of the game, by the place each has in the engine and in the hull.
struct Change { uint32_t at; Attribute by; };
inline constexpr Change kEngine[] = {{8, kSpeed}, {16, kAcceleration}, {20, kNitro}};  // Max Forward Speed, Max Thrust, Air Boost Long Thrust
inline constexpr Change kHull[] = {{100, kHandling}, {104, kHandling}, {112, kHandling}, {116, kHandling},  // Slow and Fast Steering, Speed and Accel
                                   {48, kStability}, {52, kStability}, {56, kStability}};                   // Stability X, Y, Z
inline constexpr uint32_t kBoostSpeed = 36, kBoostThrust = 40;  // 1.2 and 1.5 times: only the part over 1 grows
}  // namespace ht::upgrades
