#pragma once
// What each achievement gives, only in Reworked: credits, and for the hard ones free points for the boats as well. By the
// time those are done the boats and the tracks are bought, and the upgrades are what is still worth something.
// All of them together: 5,050 credits (the whole game costs 22,150) and 15 points. The cheat of the double credits does not count here.
// Each is a line of the wallet by itself ("Trophy:16"), so none is ever paid twice, also when the option is turned off and on.
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "ht_upgrades.h"
#include "ht_wallet.h"

namespace ht::prizes {
struct Prize { uint32_t id; int credits, points; };
inline constexpr Prize kPrizes[] = {
    {12, 100, 0},   // Splish Splash: a bronze
    {21, 150, 0},   // Spare Change: 1,000 credits
    {20, 300, 0},   // Ding Dong: a buoy at every checkpoint, and first
    {22, 300, 0},   // Cha Ching!: 5,000 credits
    {19, 400, 0},   // Humans Gooood: four in split screen
    {13, 500, 0},   // It's a Start: a bronze on every track
    {18, 500, 0},   // People Person: 10,000 credits in split screen
    {15, 400, 1},   // Special Delivery: 80 packages
    {17, 400, 1},   // Taste My Wake: 10 wins in split screen
    {14, 500, 3},   // Medal Master: a bronze in every event
    {23, 500, 4},   // Loco For Thunder Pops: 100,000 credits
    {16, 1000, 6},  // Golden Delicious: gold in every event
};
inline Prize Of(uint32_t id) {
  for (const auto& p : kPrizes) if (p.id == id) return p;
  return {id, 0, 0};
}
// "+400 créditos, +1 ponto"; language: 0 Portuguese, 1 English, 2 Spanish. Short: "+400 cr +1 pt".
inline std::string Words(int credits, int points, int language, bool brief = false) {
  std::string text;
  if (credits) text = "+" + std::to_string(credits) + (brief ? " cr" : language == 1 ? " credits" : " créditos");
  if (points) text += (text.empty() ? "+" : brief ? " +" : ", +") + std::to_string(points) +
                      (brief ? points == 1 ? " pt" : " pts" : language == 1 ? points == 1 ? " boat point" : " boat points" : language == 2 ? points == 1 ? " punto de mejora" : " puntos de mejora"
                                                                                                                              : points == 1 ? " ponto de melhoria" : " pontos de melhoria");
  return text;
}
// Pays those not paid yet and says how much that was.
inline Prize Pay(const std::vector<uint32_t>& ids) {
  std::vector<std::pair<std::string, int>> items;
  Prize sum{0, 0, 0};
  for (const auto id : ids) {
    const auto p = Of(id);
    const auto item = "Trophy:" + std::to_string(id);
    if ((!p.credits && !p.points) || wallet::Mine().Owns(item)) continue;
    items.push_back({item, p.credits});
    sum.credits += p.credits; sum.points += p.points;
  }
  return !items.empty() && wallet::Mine().Prizes(items, sum.points, upgrades::kPoints) ? sum : Prize{0, 0, 0};
}

// The four gifts the game gives on the screen of the credits when those of a life reach a level: two gamer pictures and two
// things for the avatar. They were for the profile of the console and are worth nothing on a PC, so in Reworked each pays
// credits, once ("Gift:GamerPic1"). In the original the first two come with the first and the second win, of 500 each. A win
// pays about three fifths of that here, and the levels follow: Scaled is what the game compares with them.
struct Gift { const char* id; int level, credits; };
inline constexpr Gift kGifts[] = {{"GamerPic1", 350, 100}, {"AvatarItem1", 800, 150}, {"GamerPic2", 4050, 300}, {"AvatarItem2", 18500, 500}};
inline int64_t Scaled(int64_t life) { return life * 5 / 3; }
// Pays one of them and says how much it was: 0 when it is not one of these or was already paid.
inline int PayGift(std::string_view id) {
  for (const auto& g : kGifts)
    if (id == g.id) return wallet::Mine().Prizes({{std::string("Gift:") + g.id, g.credits}}, 0, upgrades::kPoints) ? g.credits : 0;
  return 0;
}
// Those a life already reached and that were not paid: of a profile from before they paid, or of a game closed too early.
inline int PayGifts() {
  int sum = 0;
  for (const auto& g : kGifts) if (Scaled(wallet::Mine().Life()) >= g.level) sum += PayGift(g.id);
  return sum;
}
}  // namespace ht::prizes
