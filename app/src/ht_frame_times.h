// One line per game frame while ht_perf_log is on: <settings>/logs/frames.csv (the previous one is replaced).
// The measuring kit (tools/portatil) and the reference measurements read it.
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include <rex/cvar.h>

#include "ht_library_paths.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

namespace ht {

// Processor time of every thread of the game so far, in ms.
inline double ProcessCpuMs() {
#if defined(_WIN32)
  FILETIME made, ended, kernel, user;
  if (!GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user)) return 0;
  const auto ticks = [](const FILETIME& t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
  return double(ticks(kernel) + ticks(user)) / 10000.0;
#else
  timespec t{};
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
  return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

// Called by the game's own thread each time it presents a frame.
inline void RecordFrameTime() {
  using Clock = std::chrono::steady_clock;
  static std::FILE* const file = []() -> std::FILE* {
    if (rex::cvar::GetFlagByName("ht_perf_log") != "true") return nullptr;
    std::error_code error;
    const auto folder = SettingsDirectory() / "logs";
    std::filesystem::create_directories(folder, error);
#if defined(_WIN32)
    std::FILE* out = _wfopen((folder / "frames.csv").c_str(), L"wb");
#else
    std::FILE* out = std::fopen((folder / "frames.csv").c_str(), "wb");
#endif
    if (out) std::fputs("unix_ms,frame_ms,process_cpu_ms\n", out);
    return out;
  }();
  if (!file) return;
  static Clock::time_point last = Clock::now(), flushed = last;
  const auto now = Clock::now();
  const auto unix_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch());
  std::fprintf(file, "%lld,%.3f,%.1f\n", static_cast<long long>(unix_ms.count()),
               std::chrono::duration<double, std::milli>(now - last).count(), ProcessCpuMs());
  last = now;
  if (now - flushed >= std::chrono::seconds(1)) {  // the game may be closed at any moment
    std::fflush(file);
    flushed = now;
  }
}

}  // namespace ht
