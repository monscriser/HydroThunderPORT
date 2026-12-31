// The shapes of the original boats, taken apart and written again by ht_mod_shapes.h, against the files of the game.
#include "../../../app/src/ht_mod_shapes.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
using namespace ht;
static std::vector<uint8_t> Read(const std::string& f) { std::ifstream in(f, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
int main(int argc, char** argv) {
  int bad = 0;
  for (int i = 1; i < argc; ++i) {
    const std::string name = argv[i];
    const bool fluid = name.find("Fluids") != name.npos;
    const auto file = Read(name);
    const auto mesh = fluid ? shape::ReadFluid(file) : shape::ReadCollision(file);
    if (!mesh) { std::printf("%s: not read\n", name.c_str()); ++bad; continue; }
    const auto mine = fluid ? shape::WriteFluid(*mesh) : shape::WriteCollision(*mesh);
    if (mine.size() != file.size()) { std::printf("%s: %zu bytes, not %zu\n", name.c_str(), mine.size(), file.size()); ++bad; continue; }
    int other = 0, first = -1; float worst = 0;
    for (size_t w = 0; w + 4 <= file.size(); ++w) {  // whole words: from the start, or from the end after the names
      const size_t at = w * 4;
      if (at + 4 > file.size()) break;
      const uint32_t a = model::Get(&file[file.size() - at - 4]), b = model::Get(&mine[file.size() - at - 4]);
      if (a == b) continue;
      const float x = std::bit_cast<float>(a), y = std::bit_cast<float>(b);
      if (std::fabs(x) < 1e5f && std::fabs(y) < 1e5f && std::fabs(x - y) < 2e-3f * std::max(1.0f, std::fabs(x)) && (std::fabs(x) > 1e-6f || x == 0) ) { worst = std::max(worst, std::fabs(x - y)); continue; }
      if (std::getenv("HT_SHOW")) std::printf("  %zu: %08x %08x  %g %g\n", file.size() - at - 4, a, b, x, y);
      ++other; first = int(file.size() - at - 4);
    }
    std::printf("%-70s words that differ %3d (first at %d of %zu), rounding %.5f\n", name.c_str(), other, first, file.size(), worst);
  }
  return bad != 0;
}
