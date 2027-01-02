// boat_table <Base.apf> <Pack01.apf or ->: the numbers of every boat, as the game has them, in CSV. Only reads.
#include <bit>
#include <cstdio>

#include "../../../app/src/ht_pack.h"
using ht::akjb::Value;
int main(int, char** v) {
  auto& game = ht::pack::Files();
  game.Open(v[1], std::string(v[2]) == "-" ? "" : v[2]);
  auto bodies = game.Database("BoatBodyDB");
  const auto number = [](const Value* x) { return !x ? -1.0f : x->kind == Value::kFloat ? std::bit_cast<float>(uint32_t(x->bits)) : float(int32_t(x->bits)); };
  std::puts("boat,class,top,accel,handling,air,mph,thrust,mass,slow,slowacc,fast,fastacc,boostspeed,boostthrust,airlong");
  for (auto& [id, b] : bodies.map) {
    auto* c = b.Find("Class");
    const auto at = [&](const char* g, const char* k) { return number(b.At({g, k})); };
    std::printf("%s,%s,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g,%g\n", id.c_str(), c ? c->text.c_str() : "-", at("Stats", "TopSpeed"), at("Stats", "Acceleration"), at("Stats", "Handling"), at("Stats", "AirControl"),
                at("Engine", "Max Forward Speed"), at("Engine", "Max Thrust"), number(b.Find("Mass")), at("Hull", "Slow Steering Speed"), at("Hull", "Slow Steering Accel"), at("Hull", "Fast Steering Speed"), at("Hull", "Fast Steering Accel"),
                at("Engine", "Boost Speed Modifier"), at("Engine", "Boost Thrust Modifier"), at("Engine", "Air Boost Long Thrust"));
  }
  return bodies.map.empty();
}
