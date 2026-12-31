// pack_dump <pack.apf> <folder> <type> [name]: the files of a type ("AkMaterialAsset"), or one, unpacked. Without a type: how many there are of each.
#include <cstdio>
#include <fstream>
#include <map>
#include <string>
#include "../../../app/src/ht_mod_build.h"
int main(int argc, char** argv) {
  std::ifstream in(argv[1], std::ios::binary);
  ht::pack::Files().Open(argv[1], "");
  uint8_t b[24];
  in.read(reinterpret_cast<char*>(b), 16);
  const uint32_t count = ht::pack::Word(b + 12);
  in.seekg(ht::pack::Word(b + 8));
  std::map<std::string, int> types;
  int n = 0;
  for (uint32_t i = 0; i < count; ++i) {
    in.read(reinterpret_cast<char*>(b), 4);
    std::string name(ht::pack::Word(b), 0);
    in.read(name.data(), name.size()); in.read(reinterpret_cast<char*>(b), 24);
    const auto type = name.substr(0, name.find('/'));
    ++types[type];
    if (argc < 4 || type != argv[3] || (argc > 4 && name != std::string(argv[3]) + "/" + argv[4])) continue;
    const auto d = ht::pack::Files().Read(name);
    for (char& c : name) if (c == '/') c = '~';
    std::ofstream(std::string(argv[2]) + "/" + name + ".bin", std::ios::binary).write(reinterpret_cast<const char*>(d.data()), d.size());
    ++n;
  }
  if (argc < 4) for (auto& [t, k] : types) std::printf("%s %d\n", t.c_str(), k);
  else std::printf("%d files\n", n);
}
