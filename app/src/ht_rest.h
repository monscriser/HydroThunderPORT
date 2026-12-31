#pragma once
// In a paused race and in the photo mode nothing moves, and both were drawn as fast as the graphics card could, at the whole
// power of the machine. A handheld counts what it spent over the last minutes (ROG Ally, 29/12), so they go to 60 frames. The
// menus do not: they went to 60 too when nobody touched them, and the count of frames jumped at every touch (Ian, 30/12).
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>

#include <rex/cvar.h>
#include <rex/graphics/frame_limiter.h>
#include <rex/logging.h>

REXCVAR_DECLARE(int32_t, ht_rest_fps);
namespace ht::photo { std::atomic<bool>& Active(); }  // ht_photo.h
namespace ht::rest {
inline int64_t NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline std::atomic<int64_t> g_tick{0}, g_screen{0};
inline std::atomic<bool> g_race{false};
inline void Ticked() { g_tick.store(NowMs(), std::memory_order_relaxed); }     // an engine of a boat
inline void Screen() { g_screen.store(NowMs(), std::memory_order_relaxed); }   // a screen asked for its buttons; a loading one does not
inline void Race(bool on) { g_race.store(on, std::memory_order_relaxed); }
inline bool Still(bool resting) {
  if (photo::Active().load(std::memory_order_relaxed)) return true;
  const int64_t now = NowMs();
  // Between two screens of the pause nobody asks for a moment.
  return g_race.load(std::memory_order_relaxed) && now - g_tick.load(std::memory_order_relaxed) > 250 &&
         now - g_screen.load(std::memory_order_relaxed) < (resting ? 1000 : 100);
}
// The game's thread, before it presents a frame.
inline void Present() {
  static rex::graphics::FrameLimiter limiter;
  static bool resting = false;
  const int most = REXCVAR_GET(ht_rest_fps);
  bool rest = most > 0 && Still(resting);
  if (rest) {
    const int limit = std::atoi(rex::cvar::GetFlagByName("fps_limit").c_str());
    rest = limit <= 0 || limit > most;
  }
  if (rest != resting) {
    resting = rest;
    REXLOG_INFO("[ht-rest] {}", rest ? "the race stands still" : "over");
  }
  limiter.Pace(rest ? most : 0, 0);
}
}  // namespace ht::rest
