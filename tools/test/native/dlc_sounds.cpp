// Sounds of the DLC tracks (issue 22): a folder left by the import of 2.2.0 gets them back under the name the game opens,
// byte for byte; the other profile, which shares the files by hard link, is not harmed; a right folder is not touched.
// Usage: dlc_sounds <new folder> <Audio folder of a real DLC, only read>
#undef NDEBUG
#include "ht_dlc.h"
#include <cassert>
#include <iostream>
#include <iterator>
namespace fs = std::filesystem;
static std::string Read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  assert(in);
  return {std::istreambuf_iterator<char>(in), {}};
}
int main(int argc, char** argv) {
  assert(argc == 3);
  const fs::path root = argv[1], real = argv[2];
  assert(!fs::exists(root));
  const fs::path a = root / "user_data", b = root / "user_data_reworked";
  const char* tracks[] = {"Pack01Track01.fsb", "Pack01Track02.fsb", "Pack01Track03.fsb"};
  for (const char* t : tracks) {
    const auto flat = std::string("Xbox360") + t;
    for (const auto& u : {a, b}) fs::create_directories(ht::dlc::Folder(u) / "Audio/Xbox360");
    // What the import of 2.2.0 left: the sounds over the short file, shared by the two profiles.
    fs::copy_file(real / flat, ht::dlc::Folder(a) / "Audio/Xbox360" / t);
    fs::create_hard_link(ht::dlc::Folder(a) / "Audio/Xbox360" / t, ht::dlc::Folder(b) / "Audio/Xbox360" / t);
  }
  const auto same = [&](const fs::path& u) {
    for (const char* t : tracks) {
      const auto audio = ht::dlc::Folder(u) / "Audio";
      const auto flat = std::string("Xbox360") + t;
      if (!fs::exists(audio / flat)) return false;
      if (Read(audio / flat) != Read(real / flat) || Read(audio / "Xbox360" / t) != Read(real / "Xbox360" / t)) return false;
    }
    return true;
  };
  assert(!same(a) && !same(b));  // the fault is there before the repair
  assert(ht::dlc::RestoreSounds(a) == 3 && same(a) && !same(b));
  assert(ht::dlc::RestoreSounds(b) == 3 && same(a) && same(b));
  assert(ht::dlc::RestoreSounds(a) == 0 && ht::dlc::RestoreSounds(b) == 0 && same(a) && same(b));
  assert(ht::dlc::RestoreSounds(root / "none") == 0);
  std::cout << "dlc_sounds: ok\n";
}
