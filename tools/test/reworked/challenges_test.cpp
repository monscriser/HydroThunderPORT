// The challenges of the day: 365 different ones in an order that always is the same, each round harder day after day, only what
// the player has, and a prize once. challenges_test <new folder> [list]
#include <cstdio>

#include "../../../app/src/ht_challenges.h"
using namespace ht;
using namespace ht::challenges;
static int bad = 0;
static void Check(bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok   " : "WRONG", what); bad += !ok; }
int main(int argc, char** argv) {
  const auto& year = Year();
  const auto say = [](const char* pt, const char*, const char*) { return std::string(pt); };
  if (argc > 2) for (int i = 0; i < kYear; ++i) std::printf("%3d %d %.1f %s\n", i + 1, i % 7 + 1, Weight(year[size_t(i)]), Words(year[size_t(i)], year[size_t(i)].track < 0 ? "" : kTrackIds[year[size_t(i)].track], say).c_str());
  Check(year.size() == 365, "365 of them");
  Check(std::set<Task>(year.begin(), year.end()).size() == 365, "all different");
  std::set<std::string> words;
  for (const auto& t : year) words.insert(Words(t, t.track < 0 ? "" : kTrackIds[t.track], say));
  Check(words.size() == 365, "and no two with the same words");
  int same = 0, track = 0, down = 0;
  for (size_t i = 1; i < year.size(); ++i) {
    same += year[i].kind == year[i - 1].kind; track += year[i].track >= 0 && year[i].track == year[i - 1].track;
    down += i % 7 && Weight(year[i]) + 1e-9 < Weight(year[i - 1]);
  }
  std::printf("same kind %d, same track %d, easier than the day before %d\n", same, track, down);
  Check(same < 60, "the kind changes from a day to the next"); Check(!track, "and the track always"); Check(!down, "each day of a round is no easier than the one before");
  // Who has only the first track never gets another, nor a mode not bought.
  bool only = true;
  for (int i = 0; i < kYear; ++i) { const auto t = Fit(year[size_t(i)], i, [](const char* mode, int at) { return !at && std::string(mode) == "Race:"; }); only &= t.track <= 0 && t.kind != kRing && t.kind != kGauntlet && t.kind != kTracks; }
  Check(only, "a new player is asked only for what is there");
  int credits = 0, points = 0;
  for (const auto& p : kPrizes) credits += p.credits, points += p.points;
  Check(credits == 1300 && points == 1, "a round pays 1,300 credits and one point");
  const fs::path folder = argv[1];
  fs::create_directories(folder);
  wallet::Mine().Open(folder); wallet::Mine().Loaded(0);
  setenv("HT_BOOT_TEST", "1", 1); setenv("HT_TEST_DAY", std::to_string(kFirst + 365 * 2 + 6).c_str(), 1);
  auto& mine = Mine();
  mine.Open(folder);
  auto now = mine.Today();
  Check(now.number == 6 && now.step == 6 && !now.paid && now.done == 0, "the same again after a year");
  std::printf("%s\n", Words(now.task, now.task.track < 0 ? "" : kTrackIds[now.task.track], say).c_str());
  const Event lost{"Race", "Hydroelectric", 2, 9, 0, 999, 0}, won{"Race", "Hydroelectric", 2, 0, 200, 60, 90000};
  Check(!mine.Ended(lost).credits && !wallet::Mine().Balance(), "a race lost pays nothing");
  Prize paid{};
  const int before = wallet::Mine().Points(upgrades::kPoints);
  for (int i = 0; i < 6 && !paid.credits; ++i) { paid = mine.Ended(won); if (!i) { disk::Files().Flush(std::chrono::seconds(5)); mine.Open(folder); } }  // kept between two games
  Check(paid.credits == 300 && paid.points == 1 && wallet::Mine().Balance() == 300 && wallet::Mine().Points(upgrades::kPoints) == before + 1, "the last of a round pays 300 and a point");
  Check(!mine.Ended(won).credits && wallet::Mine().Balance() == 300 && mine.Today().paid, "and only once");
  disk::Files().Flush(std::chrono::seconds(5));
  wallet::Mine().Open(folder); mine.Open(folder);
  Check(!mine.Ended(won).credits && mine.Today().paid, "also after the game is opened again");
  { std::ofstream(folder / "desafios.txt") << "HTH-DAY-1\nday=" << kFirst + 736 << "\ntask=99 5 1\n"; }
  mine.Open(folder);
  Check(mine.Today().task.kind < kKinds, "a damaged file is another start, not a fall");
  std::printf("%s\n", bad ? "FAILED" : "all right");
  return bad != 0;
}
