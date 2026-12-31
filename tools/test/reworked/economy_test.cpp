// How long the economy of Reworked takes, for players who buy in different orders. g++ -std=c++20 -I app/src
#include <cstdio>
#include <string_view>

#include "ht_upgrades.h"
#include "ht_wallet.h"
using namespace ht::wallet;
struct Row { std::string_view kind, name; int level; };
static const Row kRows[] = {
#include "levels.inc"
};
static int RowCost(const Row& r) {
  int race = 0;
  for (const auto& x : kRows) if (x.kind == "Race" && x.name == r.name.substr(0, r.name.find(':'))) race = x.level;
  return ItemPrice(std::string(r.kind) + ":" + std::string(r.name), r.level, race);
}
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))

// Plays the best paying thing it owns and has not just done, at this level and place; buys in its own order.
static int Play(int level, int place, int order, bool print) {
  std::vector<Row> left(std::begin(kRows), std::end(kRows));
  std::erase_if(left, [](const Row& r) { return r.level <= 0; });
  const auto group = [&](const Row& r) { const bool boat = r.kind == "Body"; return order == 0 ? 0 : (order == 1) == boat ? 0 : 1; };
  std::stable_sort(left.begin(), left.end(), [&](const Row& a, const Row& b) { return group(a) != group(b) ? group(a) < group(b) : a.level < b.level; });
  int races = 0, longest = 0, since = 0, first = 0, half = 0;
  int64_t money = 0;
  const size_t all = left.size();
  for (size_t bought = 0; bought < all;) {
    const int pay = EventPay(level, place);
    if (pay <= 0) return -1;
    money += pay; ++races; ++since;
    while (bought < all && money >= RowCost(left[bought])) {
      money -= RowCost(left[bought]);
      if (++bought == 1) first = races;
      if (bought == all / 2) half = races;
      longest = std::max(longest, since);
      since = 0;
    }
  }
  if (print) std::printf("  level %c place %d order %d: first purchase after %d, half after %d, all after %d races; longest wait %d\n", "ABC"[level], place + 1, order, first, half, races, longest);
  CHECK(first <= 3);
  CHECK(longest <= 10);
  return races;
}
int main() {
  int content = 0, n = 0, dearest = 0;
  for (const auto& r : kRows) if (r.level > 0) { content += RowCost(r); dearest = std::max(dearest, RowCost(r)); ++n; }
  std::printf("%d items, %d credits, dearest %d\n", n, content, dearest);
  for (int level : {2, 1, 0}) for (int place : {0, 1, 2}) for (int order : {0, 1, 2}) Play(level, place, order, order == 0);
  // Everything of the base game won once, each event at its level.
  int once = 0;
  for (const auto& r : kRows) {
    if (r.kind == "Race" || r.kind == "TimeTrial") once += EventPay(1, 1);
    else if (r.kind == "Slalom") once += EventPay(r.name.back() - 'A', 1);
  }
  const int events[] = {5, 6, 8, 8, 8, 3, 4, 4, 2, 3};
  for (int i = 0; i < 10; ++i) once += ChampionshipPay(i < 5 ? 0 : i < 8 ? 1 : 2, events[i], 1);
  std::printf("each event once, second place: %d credits = %d%% of the content\n", once, once * 100 / content);
  CHECK(once > content);  // nobody has to repeat an event to own everything; what is left over goes to the boats
  for (int i = 0; i < 10; ++i) std::printf("%d ", ChampionshipPay(i < 5 ? 0 : i < 8 ? 1 : 2, events[i], 0));
  for (int level = 0; level < 3; ++level) for (int place = 0; place < 3; ++place) {
    CHECK(EventPay(level, place) > EventPay(level, place + 1));
    if (level) CHECK(EventPay(level - 1, place) > EventPay(level, place));
  }
  for (int place : {3, 4, 15}) CHECK(EventPay(0, place) == 0 && ChampionshipPay(0, 8, place) == 0);  // only the podium pays
  CHECK(ChampionshipPay(0, 8, 0) < content / 3);  // the original: 16,000
  // The same work pays the same: credits per minute on the shortest and on the longest track.
  double low = 1e9, high = 0;
  for (const char* track : {"Area51", "Asgard", "Babylon", "City", "Hydroelectric", "Sewers", "Stadium", "Tropical"}) {
    const double minute = TrackPay(EventPay(1, 0), TrackSeconds(track)) / TrackSeconds(track) * 60;
    low = std::min(low, minute); high = std::max(high, minute);
    for (int level = 0; level < 3; ++level) for (int place = 0; place < 3; ++place)
      CHECK(TrackPay(EventPay(level, place), TrackSeconds(track)) > TrackPay(EventPay(level, place + 1), TrackSeconds(track)));
  }
  std::printf("\na minute pays %.0f to %.0f", low, high);
  CHECK(high < low * 1.1);
  CHECK(TrackPay(300, 0) == 300);  // a track that is not known: the plain prize
  // The upgrades of a boat.
  using namespace ht::upgrades;
  int boat = 0;
  for (int to = kFactory + kStep; to <= kFull; to += kStep) { boat += Cost(to) * kAttributes; CHECK(to == kFactory + kStep || Cost(to) >= Cost(to - kStep)); }
  std::printf("\none boat: %d", boat);
  CHECK(boat == 6250 && Cost(kFactory) == 0 && Cost(kFull + kStep) == 0 && Cost(57) == 0);
  for (int a = 0; a < kAttributes; ++a) {
    auto l = kStock;
    CHECK(Gain(l, Attribute(a)) == 1.0f);
    float before = 1.0f;
    for (l[a] = kFactory + kStep; l[a] <= kFull; l[a] += kStep) {
      CHECK(Gain(l, Attribute(a)) > before);
      before = Gain(l, Attribute(a));
      for (int other = 0; other < kAttributes; ++other) if (other != a) CHECK(Gain(l, Attribute(other)) == 1.0f);
    }
  }
  std::printf("\n%s\n", bad ? "FAILED" : "economy ok");
  return bad != 0;
}
