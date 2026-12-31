// Reworked starts from zero, and a profile copied from Original by an older version is put aside whole, never deleted.
#include <cstdio>

#include "ht_reworked_profile.h"
using namespace ht;
namespace fs = std::filesystem;
static int bad = 0;
#define CHECK(x) (void)((x) || (++bad, std::printf("BAD line %d: %s\n", __LINE__, #x)))
static void Put(const fs::path& p, const char* text) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << text; }
static std::string Get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }

int main(int, char** argv) {
  const auto library = fs::path(argv[1]) / "lib";
  fs::remove_all(library);
  const auto own = reworked_profile::Folder(library);
  const std::string save = "B13EBABEBABEBABE/5841096A/00000001/ht2save.dat/ht2save.dat";
  Put(library / "user_data" / save, "original");
  Put(own / "reworked.txt", "HTH-REWORKED-1\norigem=original\nquando=1\nhistorico=B13EBABEBABEBABE 20000\n");
  Put(own / save, "copied"); Put(own / "carteira.txt", "20000"); Put(own / "achievements/5841096A.toml", "a");
  Put(own / "estatisticas.txt", "s"); Put(own / "garage/Thresher.txt", "paint"); Put(own / "0000000000000000/5841096A/track", "dlc");
  CHECK(reworked_profile::Renew(library));
  CHECK(!fs::exists(own / save) && !fs::exists(own / "carteira.txt") && !fs::exists(own / "achievements") && !fs::exists(own / "estatisticas.txt"));
  CHECK(Get(own / "garage/Thresher.txt") == "paint" && Get(own / "0000000000000000/5841096A/track") == "dlc" && reworked_profile::Exists(library));
  const auto aside = fs::directory_iterator(own / "progresso_anterior")->path();
  CHECK(Get(aside / save) == "copied" && Get(aside / "carteira.txt") == "20000" && Get(aside / "achievements/5841096A.toml") == "a" && Get(aside / "estatisticas.txt") == "s");
  CHECK(Get(library / "user_data" / save) == "original");
  CHECK(!reworked_profile::Renew(library));  // once
  fs::remove_all(own);
  reworked_profile::Start(library);
  CHECK(reworked_profile::Exists(library) && !fs::exists(own / save) && !reworked_profile::Renew(library));
  std::printf(bad ? "%d bad\n" : "profile start: all right\n", bad);
  return bad != 0;
}
