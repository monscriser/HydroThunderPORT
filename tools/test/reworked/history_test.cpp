// The statistics of the boats (app/src/ht_history.h). Argument: an empty folder.
#include <cstdio>
#include "ht_history.h"
using namespace ht::history;
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))
static void Drive(History& h, float& x, float speed, double seconds) { for (double t = 0; t < seconds; t += 0.01) { x += speed * 0.01f; h.Step(x, 0, speed, 0, 0.01); } }
int main(int, char** argv) {
  const fs::path dir = argv[1];
  fs::remove(dir / kFile);
  History h; h.Open(dir, true);
  float x = 0;
  h.Ready("Vector"); Drive(h, x, 0.6f, 5); Drive(h, x, 14, 1);
  CHECK(h.Of("Vector") == Boat{});  // the countdown is not a race
  Drive(h, x, 40, 10);
  CHECK(h.Of("Vector").races == 1 && std::fabs(h.Of("Vector").metres - 400) < 3 && std::fabs(h.Of("Vector").seconds - 10) < 0.05 && std::fabs(h.Of("Vector").top - 40) < 0.01);
  auto before = h.Of("Vector");
  h.Step(x + 300, 0, 40, 0, 0.01); x += 300;   // put back on the course
  CHECK(h.Of("Vector").metres == before.metres);
  h.Step(x, 0, 900, 0, 0.01);                  // a wild number
  h.Step(x, 0, 40, 0, 12);                     // a pause
  CHECK(h.Of("Vector").top == before.top && h.Of("Vector").seconds < before.seconds + 0.05);
  h.Finish(0); h.Finish(0); Drive(h, x, 50, 5); h.Menus(); h.Menus();
  CHECK((h.Of("Vector").wins == 1 && h.Of("Vector").podiums == 1 && h.Of("Vector").abandoned == 0 && h.Of("Vector").top < 41));
  h.Ready("Mod_a"); Drive(h, x, 30, 2); h.Ready("Mod_a"); Drive(h, x, 30, 2); h.Menus();
  CHECK((h.Of("Mod_a").races == 2 && h.Of("Mod_a").restarts == 1 && h.Of("Mod_a").abandoned == 1 && h.Of("Mod_a").wins == 0));
  h.Ready("Mod_a"); h.Ready("Mod_a"); h.Menus();  // left before the start
  CHECK(h.Of("Mod_a").races == 2 && h.Of("Mod_a").restarts == 1);
  h.Ready("Mod_a"); Drive(h, x, 30, 2);           // and the game dies here
  History look; look.Open(dir, false); CHECK(look.Of("Mod_a").abandoned == 1);
  History again; again.Open(dir, true); CHECK(again.Of("Mod_a").abandoned == 2 && again.Of("Mod_a").races == 3 && again.Of("Vector").races == 1 && std::fabs(again.Of("Vector").metres - h.Of("Vector").metres) < 0.01);
  History third; third.Open(dir, true); CHECK(third.Of("Mod_a").abandoned == 2 && third.Since() > 0);
  again.Ready("Mod_a"); Drive(again, x, 30, 2); again.Finish(5); again.Ready("Mod_a"); Drive(again, x, 30, 1); again.Finish(2);
  CHECK((again.Of("Mod_a").podiums == 1 && again.Of("Mod_a").wins == 0 && again.Of("Mod_a").restarts == 1));
  CHECK(again.Forget("Mod_a") && again.Forget("Mod_nobody"));
  History after; after.Open(dir, false); CHECK(after.Of("Mod_a") == Boat{} && after.Of("Vector").races == 1);
  std::printf("%s\n", bad ? "FAILED" : "history ok");
  return bad != 0;
}
