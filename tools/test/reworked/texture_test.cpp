// Reads textures of the game, writes them again and compares. g++ -std=c++20 -I app/src; arguments: extracted files.
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "ht_texture.h"
using namespace ht::texture;
int main(int n, char** v) {
  int bad = 0;
  for (int i = 1; i < n; ++i) {
    std::ifstream in(v[i], std::ios::binary);
    const std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), {});
    const auto a = Read(file);
    if (!a) { std::printf("%s: format %08x\n", v[i], Word(file.data() + 12)); continue; }
    const auto t = std::chrono::steady_clock::now();
    const auto again = Write(*a);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    const auto b = Read(again);
    double error = 0;
    for (size_t k = 0; k < a->pixels.size(); ++k) { const double d = a->pixels[k].g - b->pixels[k].g; error += d * d; }
    // The small levels, against the ones of the game: the same place in the file, so the same colours within reason.
    std::printf("%s %dx%d levels %u: size %zu/%zu, %.1f dB, %.0f ms;", v[i], a->width, a->height, Word(file.data() + 8), again.size(), file.size(), 10 * std::log10(255.0 * 255 / std::max(1e-9, error / a->pixels.size())), ms);
    if ((Word(file.data() + 12) & 63) == 0x12 && again.size() == file.size()) {
      const auto levels = Levels(a->width, a->height, Word(file.data() + 8), 3);
      for (const auto& l : levels) {
        double d = 0; int c = 0;
        for (int y = 0; y < std::max(1, l.height / 4); ++y) for (int x = 0; x < std::max(1, l.width / 4); ++x) {
          const auto at = 20 + l.offset + Tiled(x + l.x, y + l.y, l.pitch, 3);
          const auto g = [&](const std::vector<uint8_t>& f) { return ((f[at] << 8 | f[at + 1]) >> 5 & 63) + ((f[at + 2] << 8 | f[at + 3]) >> 5 & 63); };
          d += std::abs(g(file) - g(again)); ++c;
        }
        std::printf(" %d:%.1f", l.width, d / c);
        bad += d / c > 14;
      }
    }
    std::printf("\n");
  }
  std::printf("%s\n", bad ? "FAILED" : "textures ok");
}
