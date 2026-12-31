// hd_download_test hash <file> | get <folder>: the launcher's SHA-256, and the whole download of the HD pack from the
// real release. Built with and without AF_ALG blocked (block_af_alg.c) on Linux.
#include "../../../app/src/ht_hd_pack.h"
#include <cstdio>
int main(int argc, char** argv) {
  using namespace ht;
  if (argc < 3) return 2;
  if (std::string(argv[1]) == "hash") {
    try {
      const auto data = update::Slurp(argv[2]);
      std::printf("%s\n", update::Hash(data.data(), data.size()).c_str());
    } catch (const std::exception& e) { std::printf("%s\n", e.what()); return 1; }
    return 0;
  }
  hd::Pack pack;
  const std::filesystem::path root = argv[2];
  pack.Open(root / "hd_textures", root / "hd_textures");
  pack.Download();
  for (int i = 0;; ++i) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const auto v = pack.Now();
    if (!pack.Busy() || i % 10 == 0) { std::printf("%d s phase %d part %zu/%zu %.0f%% %s\n", i, int(v.phase), v.part + 1, v.parts, v.progress * 100, v.error.c_str()); std::fflush(stdout); }
    if (!pack.Busy()) return v.phase == hd::Pack::Phase::kDone ? 0 : 1;
  }
}
