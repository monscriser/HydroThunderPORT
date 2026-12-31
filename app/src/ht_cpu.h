#pragma once
// What the game needs from the processor. Reads CPUID only, so the small front program can ask before opening the game.
#include <cpuid.h>
#include <cstring>
#include <string>
#include <thread>

namespace ht::cpu {
// The recompiled code and the SDK use SSSE3 and SSE4.1. Without them the game would close with no message.
inline bool Supported() {
  unsigned a = 0, b = 0, c = 0, d = 0;
  return __get_cpuid(1, &a, &b, &c, &d) && (c & (1u << 9)) && (c & (1u << 19));
}
inline std::string Name() {
  unsigned words[12] = {};
  if (__get_cpuid_max(0x80000000u, nullptr) < 0x80000004u) return {};
  for (unsigned i = 0; i < 3; ++i) __get_cpuid(0x80000002u + i, &words[i * 4], &words[i * 4 + 1], &words[i * 4 + 2], &words[i * 4 + 3]);
  char text[49] = {};
  std::memcpy(text, words, 48);
  std::string name = text;
  name.erase(0, name.find_first_not_of(' '));
  name.erase(name.find_last_not_of(' ') + 1);
  return name;
}
// The game was written for the six hardware threads of the console. With fewer it runs, but may stutter.
inline constexpr unsigned kThreads = 6;
inline unsigned Threads() { return std::thread::hardware_concurrency(); }
}  // namespace ht::cpu
