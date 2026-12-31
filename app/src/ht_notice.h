#pragma once
// A short notice over the game: no input, no pause. Drawn with those of the achievements (ht_achievement_notice.h).
#include <deque>
#include <mutex>
#include <string>
#include <utility>

namespace ht::notice {
inline std::mutex& Lock() { static std::mutex lock; return lock; }
inline std::deque<std::pair<std::string, std::string>>& Waiting() { static std::deque<std::pair<std::string, std::string>> list; return list; }
inline void Say(std::string title, std::string text) {  // from any thread
  std::lock_guard guard(Lock());
  if (Waiting().size() > 3) Waiting().pop_front();
  Waiting().emplace_back(std::move(title), std::move(text));
}
}  // namespace ht::notice
