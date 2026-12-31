// pipeline_seed.cpp <seed file> <empty folder>: the list of the package joined to a player's file.
#include "../../../app/src/ht_pipeline_seed.h"
#include <cstdio>
#include <cstdlib>
#include <set>
namespace fs = std::filesystem;
using namespace ht::pipeline_seed;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
static void Write(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary).write(s.data(), std::streamsize(s.size())); }
static std::multiset<std::string> Keys(const std::string& s) {
  std::multiset<std::string> keys;
  size_t at = kHeader;
  for (std::string_view r; !(r = Next(s, at, 96)).empty();) keys.emplace(r);
  CHECK(at == s.size());
  return keys;
}
int main(int, char** argv) {
  const fs::path seed = argv[1], mine = fs::path(argv[2]) / "a" / kFile;
  const std::string all = Read(seed);
  const auto keys = Keys(all);
  CHECK(std::set<std::string>(keys.begin(), keys.end()).size() == keys.size());
  CHECK(Merge(seed, mine) == int(keys.size()) && Read(mine) == all);   // a first run
  CHECK(Merge(seed, mine) == 0 && Read(mine) == all);                  // the second changes nothing
  // Cut anywhere, as by a killed process: whole again, nothing twice, what was there stays first.
  for (size_t cut = 0; cut < all.size(); cut += 4999) {
    Write(mine, all.substr(0, cut));
    Merge(seed, mine);
    CHECK(Keys(Read(mine)) == keys);
  }
  // A record only the player has.
  const std::string own = all.substr(0, kHeader) + 'T' + std::string(17, '\x7f');
  Write(mine, own);
  CHECK(Merge(seed, mine) == int(keys.size()) && Read(mine).starts_with(own) && Keys(Read(mine)).size() == keys.size() + 1);
  // Another version of the renderer's file, and no list in the package: nothing is touched.
  std::string other = own;
  other[4] = 9;
  Write(mine, other);
  CHECK(Merge(seed, mine) == -1 && Read(mine) == other);
  CHECK(Merge(seed.parent_path() / "none", mine) == 0 && Read(mine) == other);
  CHECK(!fs::exists(fs::path(mine) += ".new"));
  std::printf("pipeline_seed: ok, %zu records\n", keys.size());
}
