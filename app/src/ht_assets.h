#pragma once
// Files that are in no pack: the game asks by name and gets the bytes made here. A name of ours borrows the entry of
// `like`, an asset of the game of the same type.
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ht::assets {
struct File { std::string like; std::function<std::vector<uint8_t>()> bytes; };
inline std::mutex& Lock() { static std::mutex lock; return lock; }
inline std::map<std::string, File>& All() { static std::map<std::string, File> all; return all; }
inline void Add(const std::string& name, File file) { std::lock_guard guard(Lock()); All()[name] = std::move(file); }
inline std::optional<File> Find(const std::string& name, std::string type = {}) {
  std::lock_guard guard(Lock());
  if (type.starts_with('.')) type.erase(0, 1);
  if (!type.empty()) if (const auto it = All().find(type + "/" + name); it != All().end()) return it->second;  // of a mod: the same name for its model, its collision and its water
  const auto it = All().find(name);
  return it == All().end() ? std::nullopt : std::optional(it->second);
}
}  // namespace ht::assets
