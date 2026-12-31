#include "ht_update_package.h"
#include <iostream>

// One step of the updater per run, for update_package.py. Works only on the folders it is given.
using namespace ht::update;

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  std::vector<std::string> a;
  // Not through generic_string, which would tidy "data//x".
  for (int i = 1; i < argc; ++i) {
    const auto text = fs::path(argv[i]).u8string();
    a.emplace_back(text.begin(), text.end());
  }
  try {
    if (a[0] == "extract") {
      Zip zip(U8Path(a[1]));
      for (const auto& name : zip.Names()) WriteDurable(U8Path(a[2]) / Hash(name.data(), name.size()), zip.Read(name, 1 << 28));
    } else if (a[0] == "prepare") {  // zip, new version, installed version, root, update
      auto journal = PreparePackage(U8Path(a[1]), a[2], a[3], U8Path(a[4]), U8Path(a[5]), "data/hydrothunder.exe",
                                    [](double) { return true; });
      Save(U8Path(a[5]), journal);
      for (const auto& change : journal.changes) std::cout << change.kind << " " << change.path << "\n";
    } else if (a[0] == "swap") {
      auto journal = Load(U8Path(a[1]));
      Swap(U8Path(a[1]), U8Path(a[2]), journal);
      journal.phase = "confirmed";
      Save(U8Path(a[1]), journal);
    } else if (a[0] == "recover") {
      Recover(U8Path(a[1]), U8Path(a[2]));
      std::cout << Load(U8Path(a[1])).phase;
    } else if (a[0] == "back") {
      auto journal = Load(U8Path(a[1]));
      Restore(U8Path(a[1]), U8Path(a[2]), journal, "restored");
    } else if (a[0] == "managed") {
      for (size_t i = 1; i < a.size(); ++i) std::cout << ManagedPath(a[i]);
    }
  } catch (const std::exception& error) {
    std::cout << error.what();
    return 1;
  }
  return 0;
}
