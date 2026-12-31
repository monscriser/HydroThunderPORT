// Pictures of boats: render_boats <out.ppm> <model> <texture|-> [<texture>...]: one row, three views each. Also checks that a model written again is the same.
#include <cstdio>
#include <fstream>
#include <iterator>
#include "ht_render.h"
using namespace ht;
static std::vector<uint8_t> Load(const char* p) { std::ifstream in(p, std::ios::binary); return {(std::istreambuf_iterator<char>(in)), {}}; }
int main(int n, char** v) {
  const auto file = Load(v[2]);
  const auto m = model::Model::Read(file, std::string(v[2]).find("AkAnimated") != std::string::npos);
  if (!m) { std::printf("cannot read %s\n", v[2]); return 1; }
  const auto again = m->Write(true);
  size_t differs = again.size() == file.size() ? 0 : 1;
  for (size_t i = 0; i < std::min(again.size(), file.size()); ++i) differs += again[i] != file[i];
  const auto fresh = model::Model::Read(m->Write(), m->animated);
  float worst = 0;
  for (size_t i = 0; fresh && i < m->vertices.size(); ++i) worst = std::max(worst, std::fabs(fresh->vertices[i].normal.x - m->vertices[i].normal.x) + std::fabs(fresh->vertices[i].u - m->vertices[i].u));
  std::printf("%s: %zu vertices, %zu triangles, parts", v[2], m->vertices.size(), m->indices.size() / 3);
  for (const auto& p : m->parts) std::printf(" %s(%u-%u, %u+%u)", p.name.c_str(), p.first_vertex, p.last_vertex, p.first_index, p.triangles);
  std::printf("; bytes that differ %zu, worst %.4f\n", differs, worst);
  const int w = 420, h = 236, count = std::max(1, n - 3);
  texture::Image sheet(w * 3, h * count, {40, 60, 90, 255});
  for (int i = 0; i < count; ++i) {
    std::optional<texture::Image> paint;
    if (n > 3 && v[3 + i][0] != '-') paint = texture::Read(Load(v[3 + i]));
    int k = 0;
    for (const auto& c : {render::Camera{{7, 9, 4}}, render::Camera{{-11, 0.3f, 1.2f}}, render::Camera{{4, -9, 7}}}) {
      const auto shot = render::Draw({&*m, paint ? &*paint : nullptr}, c, w, h);
      for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (const auto& p = shot.image.At(x, y); p.a > 127) sheet.At(k * w + x, i * h + y) = p;
      ++k;
    }
  }
  std::ofstream out(v[1], std::ios::binary);
  out << "P6\n" << sheet.width << " " << sheet.height << "\n255\n";
  for (const auto& p : sheet.pixels) out.put(char(p.r)).put(char(p.g)).put(char(p.b));
}
