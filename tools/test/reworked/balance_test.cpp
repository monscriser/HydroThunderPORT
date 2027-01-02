// The balance of the boats by difficulty, with the boats of the game. Argument: the table of boat_table (docs/reworked/BARCOS-ORIGINAIS.csv).
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>
#include "ht_balance.h"
using namespace ht::balance;
static int bad = 0;
#define CHECK(x) (void)((x) ? std::printf("ok %s\n", #x) : (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))
int main(int, char** v) {
  std::ifstream in(v[1]);
  std::string line;
  std::getline(in, line);
  while (std::getline(in, line)) {
    std::vector<std::string> c; std::stringstream s(line); for (std::string x; std::getline(s, x, ',');) c.push_back(x);
    if (c[1] != "-") Boats()[c[0]] = {{std::stoi(c[2]), std::stoi(c[3]), std::stoi(c[4]), std::stoi(c[5])}, c[1][0], std::stof(c[6]), std::stof(c[7]) / std::stof(c[8])};
  }
  CHECK(Boats().size() == 19);
  const auto before = Boats();
  bool same = true, least = true, more = true, sides = true, sum = true;
  for (const auto& [name, b] : Boats()) for (int level = -1; level < 4; ++level) {
    const auto r = Of(name, level);
    const int rank = b.group == 'S' ? 3 : b.group - 'A';
    if (level < 0 || level == 2 || b.group == 'A' || name == "RubberDucky" || name == "SuperDuck" || (level == 1 && rank == 1)) same &= !r.any && r.speed == 1 && r.thrust == 1;
    else least &= r.bars[0] >= Least(level) && r.bars[1] >= Least(level) && (r.bars[0] == b.bars[0] || b.mph * r.speed >= kMph[r.bars[0] - 1] - .01f) && (r.bars[1] == b.bars[1] || b.push * r.thrust >= kPush[r.bars[1] - 1] - .01f);  // one not raised keeps its own number (the duck: 145 mph for a 6)
    more &= r.speed >= 1 && r.thrust >= 1 && r.bars[0] >= b.bars[0] && r.bars[1] >= b.bars[1];
    sides &= r.bars[2] == b.bars[2] && r.bars[3] == b.bars[3];
    sum &= r.bars == b.bars || r.bars[0] + r.bars[1] + r.bars[2] + r.bars[3] <= kWhole;
    if (r.any) std::printf("%-12s level %d: %d %d %d %d > %d %d, %.0f > %.0f mph, %.1f > %.1f\n", name.c_str(), level, b.bars[0], b.bars[1], b.bars[2], b.bars[3], r.bars[0], r.bars[1], b.mph, b.mph * r.speed, b.push, b.push * r.thrust);
  }
  CHECK(same); CHECK(least); CHECK(more); CHECK(sides); CHECK(sum);
  // Every boat of a mod the site may take: 30 points for five bars.
  bool mods = true, never = true;
  for (int a = 1; a <= 10; ++a) for (int b = 1; b <= 10; ++b) for (int c = 1; c <= 10; ++c) for (int d = 1; d <= 10; ++d) {
    if (a + b + c + d > 29) continue;
    Boats()["Mod_x"] = {{a, b, c, d}, 'B', kMph[a - 1], kPush[b - 1]};
    for (int level : {0, 1, 3}) { const auto r = Of("Mod_x", level); mods &= (r.bars[0] >= Least(level) && r.bars[1] >= Least(level)) || r.bars[0] + r.bars[1] + c + d >= kWhole; never &= r.bars[0] <= std::max(a, 8) && r.bars[1] <= std::max(b, 8); }
    never &= !Of("Mod_x", 2).any && !Of("Mod_x", -1).any;
  }
  CHECK(mods); CHECK(never);
  CHECK(!Of("gone", 0).any);
  Boats().erase("Mod_x");
  bool untouched = before.size() == Boats().size();
  for (const auto& [n, b] : before) untouched &= Boats()[n].bars == b.bars && Boats()[n].mph == b.mph;
  CHECK(untouched);
  std::printf("%s\n", bad ? "FAILED" : "balance ok");
  return bad != 0;
}
