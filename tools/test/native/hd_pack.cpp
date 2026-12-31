#include "ht_hd_pack.h"
#include <iostream>

// hd_pack <folder> get [stop at this progress] | remove | discard | check: what the launcher's button does, for hd_pack.py.
// Needs HT_TEST_HD and HT_SETTINGS_ROOT.
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  using Phase = ht::hd::Pack::Phase;
  const auto folder = std::filesystem::path(argv[1]) / "hd_textures";
  const auto word = std::filesystem::path(argv[2]).string();
  const double stop = argc > 3 ? std::stod(std::filesystem::path(argv[3]).string()) : 2;
  ht::hd::Pack pack;
  pack.Open(folder, folder);
  const auto start = std::chrono::steady_clock::now();
  if (word == "get") pack.Download();
  if (word == "remove") pack.Remove();
  if (word == "discard") pack.Discard();
  if (word == "check") {
    pack.Check();
    std::this_thread::sleep_for(std::chrono::seconds(2));
  }
  double last = 0;
  bool back = false;
  auto phase = Phase::kIdle;
  double seconds[8] = {};
  while (pack.Busy()) {
    const auto now = pack.Now();
    back |= now.progress + 1e-9 < last && now.phase != Phase::kInstalling;
    last = now.progress;
    phase = now.phase;
    if (now.progress >= stop) pack.Cancel();
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    seconds[int(phase)] += .002;
  }
  const auto view = pack.Now();
  std::cout << "phase " << int(view.phase) << " installed " << view.installed << " ours " << view.ours << " partial " << view.partial
            << " update " << view.update << " back " << back << " error " << view.error << std::endl;
  std::cerr << std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() << " s\n";
  return 0;
}
