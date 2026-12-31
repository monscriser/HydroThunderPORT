// A change of the save editor is whole or nothing (app/src/ht_profile_change.h). g++ -std=c++20 -I app/src
#include <cstdio>

#include "ht_profile_change.h"
using namespace ht::profile_change;
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))

int main(int, char** argv) {
  const auto p = fs::path(argv[1]) / "pc";
  fs::remove_all(p);
  const Files first{{"carteira.txt", "one\n"}, {"last_choice.txt", "a=1\n"}, {"garage/Vector.txt", "red\n"}};
  CHECK(Put(p, first) && Now(p) == first && !CanUndo(p) && !Undo(p) && !Recover(p));
  Write(p / "estatisticas.txt", "mine");  // not part of a change, never touched
  const Files second{{"carteira.txt", "two\n"}, {"last_choice.txt", "a=1\n"}, {"garage/Vector.txt", "blue\n"}, {"garage/Dam.txt", "new\n"}};
  { Change c(p); CHECK(bool(c)); Write(p / "carteira.txt", "two\n"); Write(p / "garage/Dam.txt", "new\n"); }  // given up in the middle
  CHECK(Now(p) == first && !fs::exists(p / "edicao"));
  // The power goes in the middle: the copy is there, half of the files are new.
  CHECK(Copy(p / "edicao", first)); Write(p / "carteira.txt", "two\n"); Write(p / "garage/Dam.txt", "new\n");
  CHECK(Recover(p) && Now(p) == first && !Recover(p));
  // It goes while the copy was being made: the profile is still the one from before, the half copy is thrown away.
  Write(p / "edicao" / "carteira.txt", "half");
  CHECK(!Recover(p) && Now(p) == first && !fs::exists(p / "edicao"));
  // A copy that says to be whole and is not is never put over the profile.
  CHECK(Copy(p / "edicao", first)); Write(p / "edicao" / "carteira.txt", "rotten");
  CHECK(!Recover(p) && Now(p) == first);
  { Change c(p); CHECK(Put(p, second)); CHECK(c.Done()); }
  CHECK(Now(p) == second && CanUndo(p));
  CHECK(Undo(p) && Now(p) == first && CanUndo(p));   // the undo can be undone
  CHECK(Undo(p) && Now(p) == second);
  Write(p / "carteira.txt", "a race\n");
  CHECK(!CanUndo(p) && !Undo(p) && Read(p / "carteira.txt") == "a race\n");  // a race after it stays
  CHECK(Read(p / "estatisticas.txt") == "mine");
  std::printf(bad ? "%d bad\n" : "profile change: all right\n", bad);
  return bad != 0;
}
