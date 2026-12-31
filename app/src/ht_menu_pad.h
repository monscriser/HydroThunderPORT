// The buttons of a controller, as the game reads them.
#pragma once

#include <cstdint>

namespace ht::menu {
constexpr uint16_t kStart = 0x10, kBack = 0x20;
constexpr uint16_t kUp = 1, kDown = 2, kWest = 4, kEast = 8;
constexpr uint16_t kDirections = kUp | kDown | kWest | kEast;
constexpr uint16_t kLeft = 0x100, kRight = 0x200, kAccept = 0x1000, kCancel = 0x2000, kExit = 0x8000;

// The left stick as a direction: the larger axis, past half of its way.
constexpr uint16_t StickDirection(int x, int y) {
  constexpr int kHalf = 16000;
  const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
  if (ax < kHalf && ay < kHalf) return 0;
  if (ay >= ax) return y > 0 ? kUp : kDown;
  return x > 0 ? kEast : kWest;
}
}  // namespace ht::menu
