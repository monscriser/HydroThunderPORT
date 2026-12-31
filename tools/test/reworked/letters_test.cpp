// letters_test <font.bin> <0|1|2> <letters.bin> <0|1 chinese> <out.bin>: the font of the game with the new letters.
#include "../../../app/src/ht_letters.h"
#include <cstdio>
#include <fstream>
#include <iterator>
static std::string Read(const char* p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
int main(int, char** a) {
  const auto font = Read(a[1]), more = Read(a[3]);
  const auto out = ht::letters::Extend(reinterpret_cast<const uint8_t*>(font.data()), font.size(), a[2][0] - '0', a[4][0] == '1', more);
  std::ofstream(a[5], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), out.size());
  std::printf("%zu -> %zu\n", font.size(), out.size());
  // Every letter of the game: the same pixels and the same size.
  using namespace ht::letters;
  if (out.empty()) return 1;
  const auto* o = reinterpret_cast<const uint8_t*>(font.data());
  const uint32_t n = Big(o + 12), m = Big(out.data() + 12), side = Big(out.data() + 16 + m * 44);
  const uint8_t *from = o + 16 + n * 44 + 8, *to = out.data() + 16 + m * 44 + 8;
  size_t bad = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint8_t *g = o + 16 + i * 44, *h = out.data() + 16 + i * 44;
    bad += std::memcmp(g, h, 4) || std::memcmp(g + 20, h + 20, 24);
    for (int k = 1; k < 5; ++k) bad += BigFloat(g + k * 4) * 512 != BigFloat(h + k * 4) * side;
  }
  for (int y = 0; y < 512; ++y) bad += std::memcmp(from + y * 512, to + size_t(y) * side, 512) != 0;
  std::printf("letters %u -> %u, different: %zu\n", n, m, bad);
  return bad != 0;
}
