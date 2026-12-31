#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>

namespace ht::pad {  // what the controllers say, before any menu takes from it
struct State { uint16_t buttons = 0; float lt = 0, rt = 0, lx = 0, ly = 0, rx = 0, ry = 0; };
inline std::array<State, 4>& All() { static std::array<State, 4> all; return all; }
inline std::mutex& Lock() { static std::mutex lock; return lock; }
inline uint32_t& Last() { static uint32_t slot = 0; return slot; }  // who pressed a button last
inline void Seen(uint32_t slot, uint16_t buttons, int lt, int rt, int lx, int ly, int rx, int ry) {
  const auto axis = [](int v) { const float f = v / 32767.0f; return std::fabs(f) < 0.24f ? 0.0f : (f - (f > 0 ? 0.24f : -0.24f)) / 0.76f; };
  std::lock_guard guard(Lock());
  if (slot < 4 && buttons) Last() = slot;
  if (slot < 4) All()[slot] = {buttons, lt / 255.0f, rt / 255.0f, axis(lx), axis(ly), axis(rx), axis(ry)};
}
inline State Read() {
  State s;
  std::lock_guard guard(Lock());
  const auto more = [](float& a, float b) { if (std::fabs(b) > std::fabs(a)) a = b; };
  for (const auto& p : All()) { s.buttons |= p.buttons; more(s.lt, p.lt); more(s.rt, p.rt); more(s.lx, p.lx); more(s.ly, p.ly); more(s.rx, p.rx); more(s.ry, p.ry); }
  return s;
}
}  // namespace ht::pad
