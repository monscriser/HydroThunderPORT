// akjb_test <file>...: every AKJB tree of the extracted files is read and written back byte for byte.
#include "../../../app/src/ht_akjb.h"
#include <cstdio>
#include <fstream>
#include <iterator>
int main(int c, char** v) {
  int trees = 0, bad = 0;
  for (int i = 1; i < c; ++i) {
    std::ifstream f(v[i], std::ios::binary);
    std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {});
    for (size_t p = 0; p + 8 < d.size();) {
      if (std::memcmp(&d[p], "AKJB\0\0\0\1", 8)) { ++p; continue; }
      ht::akjb::Reader r({d.data() + p, d.size() - p});
      auto t = r.Read();
      ++trees;
      if (!t) { ++bad; std::printf("unread %s @%zu\n", v[i], p); p += 8; continue; }
      const auto o = ht::akjb::Write(*t);
      if (o.size() != r.used() || std::memcmp(o.data(), &d[p], o.size())) { ++bad; std::printf("differs %s @%zu\n", v[i], p); }
      p += r.used();
    }
  }
  std::printf("%d trees, %d bad\n", trees, bad);
  return bad || !trees;
}
