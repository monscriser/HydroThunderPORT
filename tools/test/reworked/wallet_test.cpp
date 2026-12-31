// The wallet of Reworked (app/src/ht_wallet.h): purchases, crashes, repeated loads. g++ -std=c++20 -I app/src
#include <cstdio>

#include "ht_prizes.h"
#include "ht_wallet.h"
using namespace ht::wallet;
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))

int main(int, char** argv) {
  const fs::path dir = argv[1];
  fs::remove_all(dir / "w");
  const auto folder = dir / "w";
  fs::create_directories(folder);
  Wallet w;
  w.Open(folder);
  CHECK(!w.Started() && w.Balance() == 0);
  CHECK(w.Buy("Body:Dam", 150) == Bought::kPoor);
  w.Loaded(400);  // a save with credits opens nothing
  CHECK(!w.Owns("Body:Dam") && !w.Owns("Race:Asgard") && w.Balance() == 0);
  CHECK(w.Earned(1000, 1400));
  CHECK(w.Balance() == 1000 && !w.Owns("Race:Asgard"));  // a total reached opens nothing
  CHECK(w.Buy("Race:Asgard", 900) == Bought::kYes && w.Balance() == 100);
  CHECK(w.Buy("Race:Asgard", 900) == Bought::kOwned && w.Balance() == 100);  // twice
  CHECK(w.Buy("Body:RadHazard", 101) == Bought::kPoor && w.Balance() == 100);
  w.Loaded(1400); w.Loaded(900);  // the same save again, an older one
  CHECK(w.Balance() == 100 && w.Life() == 1400);
  Wallet again;
  again.Open(folder);
  CHECK(again.Balance() == 100 && again.Life() == 1400 && again.Spent() == 900 && again.Owns("Race:Asgard") && again.Paid("Race:Asgard") == 900 && !again.Damaged());
  again.Loaded(30000);  // a copy with more
  CHECK(again.Balance() == 100 && !again.Owns("Body:RadHazard"));
  CHECK(again.Edit(5000) && again.Balance() == 5000 && again.Spent() == 900);

  // The screen counts a prize in pieces: one line in the file, only when the save is written.
  {
    const auto lines = [&] { std::ifstream f(folder / kFile); int n = 0; for (std::string l; std::getline(f, l);) ++n; return n; };
    const int before = lines();
    for (int i = 0; i < 6; ++i) again.Count(50);
    CHECK(again.Balance() == 5300 && lines() == before);
    { Wallet crashed; crashed.Open(folder); CHECK(crashed.Balance() == 5000); }
    CHECK(again.Settle(30300) && again.Settle(30300) && lines() == before + 1 && again.Balance() == 5300 && again.Edit(5000));
  }

  // A crash at every byte of a purchase: all of it or nothing.
  CHECK(again.Buy("Slalom:Asgard:CourseC", 450) == Bought::kYes);
  std::ifstream in(folder / kFile, std::ios::binary);
  const std::string all((std::istreambuf_iterator<char>(in)), {});
  in.close();
  const size_t last = all.rfind('\n', all.size() - 2) + 1;
  for (size_t cut = last; cut <= all.size(); ++cut) {
    std::ofstream(folder / kFile, std::ios::binary | std::ios::trunc) << all.substr(0, cut);
    Wallet c;
    c.Open(folder);
    const bool owned = c.Owns("Slalom:Asgard:CourseC");
    CHECK(c.Balance() == (owned ? 4550 : 5000));
    CHECK(owned == (cut + 1 >= all.size()));
    CHECK(c.Earned(10, 30010));  // goes on after the cut line
    Wallet d;
    d.Open(folder);
    CHECK(d.Balance() == (owned ? 4560 : 5010) && d.Owns("Slalom:Asgard:CourseC") == owned);
  }
  // A line repeated or changed by hand does not count.
  std::ofstream(folder / kFile, std::ios::binary | std::ios::trunc) << all << all.substr(last);
  Wallet r;
  r.Open(folder);
  CHECK(r.Balance() == 4550 && r.Damaged() == 1);
  auto changed = all;
  changed.replace(changed.find("edit 4900"), 9, "edit 9900");
  std::ofstream(folder / kFile, std::ios::binary | std::ios::trunc) << changed;
  r.Open(folder);
  CHECK(r.Damaged() == 1 && r.Balance() == 100 - 450);
  // The save editor: gives and takes, never a purchase; an older revision writes nothing.
  {
    fs::remove(folder / kFile);
    Wallet e;
    e.Open(folder); e.Loaded(0); e.Edit(1000);
    CHECK(e.Buy("Up:Mod_a:speed:55", 0) == Bought::kYes && e.Points(5) == 4 && e.Buy("Up:Mod_a:speed:60", 50) == Bought::kYes);
    CHECK(e.Buy("Body:Dam", 100) == Bought::kYes && e.Balance() == 850);
    const auto seen = e.Revision();
    CHECK(e.Adjust({{"Race:Asgard", "Up:Mod_a:speed:65"}, {"Body:Dam", "Up:Mod_a:speed:60"}, {}, {}}, seen));
    CHECK(e.Balance() == 850 && e.Owns("Race:Asgard") && !e.Owns("Body:Dam") && !e.Owns("Up:Mod_a:speed:60") && e.Points(5) == 4);
    CHECK(e.Invested("Body:Dam") == 100 && e.Invested("Up:Mod_a:") == 50 && e.Spent() == 150);
    CHECK(!e.Adjust({{"Race:City"}, {}, {}, 5}, seen) && !e.Owns("Race:City") && e.Balance() == 850);
    CHECK(e.Adjust({{}, {}, 2, 5000}, e.Revision()) && e.Points(5) == 2 && e.Balance() == 5000);
    CHECK(e.Buy("Up:Mod_a:nitro:55", 0) == Bought::kYes && e.Points(5) == 1);
    Wallet f;
    f.Open(folder);
    CHECK(f.Balance() == 5000 && f.Points(5) == 1 && f.Invested("Body:") == 100 && !f.Owns("Body:Dam") && f.Damaged() == 0);
    const auto last = f.Last(3);
    CHECK(last.size() == 3 && last[0].item == "Up:Mod_a:nitro:55" && last[1].kind == "edit" && last[0].when > 0);
    CHECK(f.Buy("Body:Dam", 100) == Bought::kYes && f.Invested("Body:Dam") == 200);  // bought again: spent again
    // A mod removed for good: only what is of it goes, and no money comes back.
    CHECK(f.Buy("Up:Mod_ab:speed:55", 50) == Bought::kYes && f.Buy("Skin:Mod_aSkin02", 150) == Bought::kYes);
    const auto money = f.Balance();
    CHECK(f.Forget("Mod_a") && f.Forget("Mod_nobody"));
    for (Wallet* w : {&f, &e}) {
      if (w == &e) e.Open(folder);
      CHECK(w->Balance() == money && !w->Owns("Up:Mod_a:speed:55") && !w->Owns("Skin:Mod_aSkin02") && w->Invested("Up:Mod_a:") == 0 && w->Owns("Up:Mod_ab:speed:55") && w->Owns("Body:Dam") && !w->Damaged());
    }
  }
  // Prizes of achievements: once each, credits and points in one write, and the same after reading the file again.
  {
    fs::remove(folder / kFile);
    Wallet p;
    p.Open(folder);
    CHECK(!p.Prizes({{"Trophy:12", 100}}, 0, 5));  // no wallet yet
    p.Loaded(700);
    CHECK(p.Prizes({{"Trophy:12", 100}, {"Trophy:16", 1000}}, 6, 5) && p.Balance() == 1100 && p.Points(5) == 11 && p.Life() == 700);
    CHECK(!p.Prizes({{"Trophy:16", 1000}}, 6, 5) && p.Balance() == 1100 && p.Points(5) == 11);
    CHECK(p.Buy("Up:Dam:speed:55", 0) == Bought::kYes && p.Points(5) == 10 && p.Spent() == 0);
    CHECK(p.Edit(kMost - 40) && p.Prizes({{"Trophy:14", 500}}, 45, 5) && p.Balance() == kMost && p.Points(5) == 50);
    Wallet q;
    q.Open(folder);
    CHECK(q.Balance() == kMost && q.Points(5) == 50 && q.Owns("Trophy:12") && q.Owns("Trophy:14") && q.Life() == 700 && !q.Damaged());
  }
  // The gifts of the game: the first with the first win and the second with the second one, also on the track that pays least at
  // the start; once each; and a profile from before they paid gets what it had reached.
  {
    using namespace ht::prizes;
    fs::remove(folder / kFile);
    auto& w = Mine();
    w.Open(folder);
    w.Loaded(0);
    const int win = TrackPay(EventPay(2, 0), TrackSeconds("Hydroelectric"));
    CHECK(Scaled(win) >= kGifts[0].level && Scaled(win) < kGifts[1].level && Scaled(2 * win) >= kGifts[1].level);
    CHECK(w.Earned(win, win) && PayGift("GamerPic1") == 100 && PayGift("GamerPic1") == 0 && PayGift("Other") == 0 && w.Balance() == win + 100 && w.Life() == win);
    CHECK(PayGifts() == 0);
    CHECK(w.Earned(win, 2 * win) && PayGifts() == 150 && PayGifts() == 0 && w.Balance() == 2 * win + 250);
    fs::remove(folder / kFile);
    w.Open(folder);
    w.Loaded(16950);
    CHECK(PayGifts() == 1050 && w.Balance() == 1050);
    w.Open(folder);
    CHECK(PayGifts() == 0 && w.Balance() == 1050 && w.Owns("Gift:AvatarItem2") && !w.Damaged());
    int all = 0;
    for (const auto& g : kGifts) all += g.credits;
    CHECK(all == 1050);
  }
  // Prices: rising with the level.
  int total = 0;
  for (int level : {0, 200, 300, 500, 1250, 3000, 6000, 24000, 60000}) std::printf("%d->%d ", level, Price(level));
  for (int level = 100; level < 60000; level += 100) CHECK(Price(level) <= Price(level + 100));
  // Skins of mods: the first free, never over 450. The special ones of the game (a cheat): dearer than any common one.
  CHECK(SkinPrice(1) == 0 && SkinPrice(2) == 150 && SkinPrice(8) == 450 && SkinPrice(99) == 450);
  for (int n = 2; n <= 8; ++n) for (int boat : {0, 100, 950, 2700}) CHECK(SpecialPrice(n, boat) > 450 && SpecialPrice(n, boat) <= 1500 && SpecialPrice(n, boat) % 50 == 0);
  CHECK(SpecialPrice(2, 950) == 1000 && SpecialPrice(3, 950) > SpecialPrice(2, 950));
  (void)total;
  std::printf("\n%s\n", bad ? "FAILED" : "wallet ok");
  return bad != 0;
}
