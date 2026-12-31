// One save, three programs: the FINAL BUILD, Original and Reworked read each other's copies.
// Compiled twice, against the sources of the FINAL BUILD (-DFINAL_BUILD) and against these.
// Usage: save_exchange <library> <original|reworked> <export <folder> | import <copy> | bring>
#undef NDEBUG
#ifdef FINAL_BUILD
#include "ht_save_backup.h"
#else
#include "ht_reworked_profile.h"
#endif
#include <iostream>
int main(int argc, char** argv) try {
  using namespace ht;
  namespace fs = std::filesystem;
  if (argc < 4) return 2;
  const fs::path library = fs::absolute(argv[1]);
  const std::string mode = argv[2], action = argv[3];
#ifndef FINAL_BUILD
  mode::Current() = mode::Parse(mode);
  if (action == "bring") return reworked_profile::Bring(library), 0;
#endif
  if (action == "export") { std::cout << saves::Export(library, fs::absolute(argv[4])).string() << "\n"; return 0; }
  if (action == "import") return saves::Import(library, fs::absolute(argv[4])), 0;
  return 2;
} catch (const std::exception& error) {
  std::cerr << error.what() << "\n";
  return 1;
}
