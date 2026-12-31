// The upgrades and their money. g++ -std=c++20 -I app/src; argument: an empty folder.
#include <cstdio>
#include "ht_upgrades.h"
using namespace ht::upgrades;
using ht::wallet::Bought;
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))
int main(int, char** argv) {
  namespace fs = std::filesystem;
  const fs::path folder = argv[1];
  auto& w = ht::wallet::Mine();
  fs::remove(folder / ht::wallet::kFile);
  w.Open(folder); w.Loaded(0); w.Edit(1000);
  // A save: five free points for any boat, then credits (the example of the order: 3 points in speed, 2 in acceleration, then 65 > 70).
  for (int from : {50, 55, 60}) CHECK(Improve("mod.brasa", kSpeed, from, true) == Bought::kYes);
  for (int from : {50, 55}) CHECK(Improve("mod.brasa", kAcceleration, from, true) == Bought::kYes);
  CHECK(PointsLeft() == 0 && w.Balance() == 1000);
  CHECK(Improve("mod.brasa", kAcceleration, 60, true) == Bought::kPoor);
  CHECK(Improve("mod.brasa", kSpeed, 65, false) == Bought::kYes && w.Balance() == 1000 - Cost(70));
  CHECK((ht::upgrades::Bought("mod.brasa") == Levels{70, 60, 50, 50, 50}));
  // Twice on the same button: the second still says 65.
  const auto balance = w.Balance();
  CHECK(Improve("mod.brasa", kSpeed, 65, false) == Bought::kOwned && w.Balance() == balance);
  // Out and in again: the points do not come back, for this boat or for another.
  w.Open(folder);
  CHECK(PointsLeft() == 0 && ht::upgrades::Bought("mod.brasa")[kSpeed] == 70 && w.Balance() == balance);
  CHECK(PointsLeft() == 0 && Improve("Vector", kNitro, 50, true) == Bought::kPoor);
  CHECK(ht::upgrades::Bought("Vector") == kStock && ht::upgrades::Bought("mod.aurora") == kStock);
  // No money: nothing changes. Up to 100 and no further, all five.
  w.Edit(10);
  CHECK(Improve("Vector", kSpeed, 50, false) == Bought::kPoor && w.Balance() == 10);
  w.Edit(6250);
  for (int a = 0; a < kAttributes; ++a) for (int from = 50; from < 100; from += 5) CHECK(Improve("Vector", Attribute(a), from, false) == Bought::kYes);
  CHECK((w.Balance() == 0 && ht::upgrades::Bought("Vector") == Levels{100, 100, 100, 100, 100}));
  w.Edit(500);
  CHECK(Improve("Vector", kSpeed, 100, false) == Bought::kOwned && w.Balance() == 500);
  // No boat gets everything: the two best go to 100, the third to 75, the last to 65, nitro to 80. Speed, acceleration, handling, air.
  Factory()["Dam"] = {4, 6, 7, 5};
  Factory()["Mod_x"] = {6, 6, 6, 6};
  CHECK((LimitsOf("Dam") == Levels{kLast, 100, 100, kThird, kNitroTop} && LimitsOf("Mod_x") == Levels{100, 100, kThird, kLast, kNitroTop} && LimitsOf("gone") == kWhole));
  CHECK(Bar(4, 50, 65) == 4 && Bar(4, 55, 65) == 5 && Bar(4, 65, 65) == 7 && Bar(5, 75, 75) == 8 && Bar(7, 100, 100) == 10 && Bar(9, 65, 65) == 9 && Bar(8, 75, 75) == 9 && Bar(10, 60, 65) == 10);
  for (int f = 1; f <= 10; ++f) for (int limit : {65, 75, 100}) for (int l = 55; l <= limit; l += 5) CHECK(Bar(f, l, limit) >= Bar(f, l - 5, limit) && Bar(f, l, limit) >= f && (limit == 100 || f == 10 || Bar(f, l, limit) < 10));
  w.Edit(5000);
  for (int from = 50; from < 65; from += 5) CHECK(Improve("Dam", kSpeed, from, false) == Bought::kYes);
  CHECK(Improve("Dam", kSpeed, 65, false) == Bought::kOwned && ht::upgrades::Bought("Dam")[kSpeed] == 65);
  // A profile of before the limits: the steps over them come back as they were paid, once.
  const auto limits = Factory();
  Factory().clear();
  w.Edit(2000);
  for (int from = 65; from < 100; from += 5) CHECK(Improve("Dam", kSpeed, from, false) == Bought::kYes);
  w.Adjust({{}, {}, 5, {}}, w.Revision());
  for (int from = 50; from < 75; from += 5) CHECK(Improve("Mod_x", kStability, from, true) == Bought::kYes);
  CHECK(PointsLeft() == 0 && ht::upgrades::Bought("Dam")[kSpeed] == 100);
  Factory() = limits;
  CHECK(GiveBack() == 9 && w.Balance() == 2000 && PointsLeft() == 2 && GiveBack() == 0);
  w.Open(folder);
  CHECK(w.Balance() == 2000 && w.Damaged() == 0 && PointsLeft() == 2 && ht::upgrades::Bought("Dam")[kSpeed] == 65 && ht::upgrades::Bought("Mod_x")[kStability] == 65);
  Factory().clear();
  CHECK(ht::upgrades::Bought("Dam")[kSpeed] == 65);
  std::printf("%s\n", bad ? "FAILED" : "upgrades ok");
  return bad != 0;
}
