#pragma once
// "double": how many frames a second the game draws, for one generated between each two of them to fit in the display.
#include <cstdint>

namespace native_x_renderer {
struct GenerationPace {
  bool possible = true;
  double base = 0.0;    // the game is held at this rate; 0: at its own limit
  bool locked = false;  // the pictures go with the display's refreshes; if not, each is shown in its time
};
inline GenerationPace PaceGeneration(int limit, uint32_t refresh) {
  constexpr double kLowestBase = 36.0;  // a 60 Hz display would hold the game at 30: only for who asks for 30
  const bool truncated = refresh % 10 == 9 || refresh == 74 || refresh == 143 || refresh == 164;  // 74.97 Hz says 74
  const double half = (truncated ? refresh + 1 : refresh) / 2.0;
  // 90 drawn at a limit of 120 on 120 Hz: held at 60, and 60 generated. On 180 Hz the same 90 become 180.
  if (refresh && (limit <= 0 || double(limit) > half + 0.5)) return {half >= kLowestBase, half, true};
  // The display at a whole multiple of the pictures; 59, 119 and 143 are 59.94 and its kin.
  const uint32_t remainder = refresh && limit > 0 ? refresh % (uint32_t(limit) * 2) : 1;
  return {true, 0.0, refresh && limit > 0 && (remainder == 0 || remainder == uint32_t(limit) * 2 - 1)};
}
}  // namespace native_x_renderer
