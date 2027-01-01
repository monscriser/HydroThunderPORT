#pragma once

#include "ht_library_paths.h"
#include <rex/logging.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>

namespace ht::extras {
namespace fs = std::filesystem;

inline std::string Utf8(const fs::path& path) {
  auto bytes = path.u8string();
  return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

inline bool IsImage(const fs::path& path) {
  auto ext = Utf8(path.extension());
  for (char& c : ext) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  return ext == ".iso";
}

// Keep the choice local to this user and library. Never trust a path supplied
// inside imported game content. Verify the full root as well as the lookup key.
inline fs::path Record(const std::string& root) {
  uint64_t hash = 14695981039346656037ull;
  for (unsigned char c : root) hash = (hash ^ c) * 1099511628211ull;
  return SettingsDirectory() / ("source-" + std::to_string(hash) + ".txt");
}

inline void RememberSource(const fs::path& root, const fs::path& source) {
  if (source.empty()) return;  // DLC-only or update-only import
  const bool image = IsImage(source) && fs::is_regular_file(source);
  const auto key = Utf8(fs::absolute(root).lexically_normal());
  const auto file = Record(key);
  if (!image && !fs::exists(file)) return;
  fs::create_directories(file.parent_path());
  auto temp = file;
  temp += "." + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".new";
  const auto location = image ? Utf8(fs::absolute(source).lexically_normal()) : std::string{};
  std::ofstream out(temp, std::ios::binary);
  out << "HTH-SOURCE-1\n" << std::quoted(key) << '\n' << std::quoted(location) << '\n';
  out.close();
  if (!out) throw std::runtime_error("Nao foi possivel registrar a origem do jogo.");
#if defined(_WIN32)
  if (!MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    throw std::runtime_error("Nao foi possivel atualizar a origem do jogo.");
#else
  fs::rename(temp, file);
#endif
}

inline fs::path GameFolder(const fs::path& root) {
  // RecompLauncher's folders point into the library, also when the game came from an ISO.
  if (!RecompLauncherData().empty()) return GameDirectory(root);
  const auto key = Utf8(fs::absolute(root).lexically_normal());
  std::ifstream in(Record(key), std::ios::binary);
  std::string version, stored, value;
  if (std::getline(in, version) && version == "HTH-SOURCE-1" &&
      (in >> std::quoted(stored) >> std::quoted(value)) && stored == key &&
      !value.empty() && value.find(char(0)) == std::string::npos) {
    const auto iso = fs::u8path(value);
    if (iso.is_absolute() && IsImage(iso)) return iso.parent_path();
  }
  return GameDirectory(root);
}

inline bool HasFiles(const fs::path& folder) {
  std::error_code ec;
  return fs::is_directory(folder, ec) && !fs::is_empty(folder, ec) && !ec;
}

// What the player downloads (MODS, hd_textures) stays beside the folder of the game, or beside its ISO: one place, that
// does not change with the program. A game at the top of a disk keeps them inside its own folder.
inline fs::path BesideGame(const fs::path& root) {
  const auto game = fs::absolute(GameFolder(root)).lexically_normal();
  if (game != fs::absolute(GameDirectory(root)).lexically_normal()) return game;  // the folder of the ISO
  const auto parent = (game.has_filename() ? game : game.parent_path()).parent_path();
  return parent.empty() || parent == parent.root_path() ? game : parent;
}
// The folder `name` of the player: beside the game. One that an earlier version left in another place goes there, by a
// rename on the same disk. What cannot be moved goes on being used from where it is.
inline fs::path PlayerFolder(const fs::path& root, const char* name, const std::vector<fs::path>& before) {
  const auto place = BesideGame(root) / name;
  if (HasFiles(place)) return place;
  std::error_code ec;
  for (const auto& old : before) {
    if (!HasFiles(old) || (fs::exists(place, ec) && fs::equivalent(old, place, ec))) continue;
    if (fs::is_symlink(old, ec)) return old;
    if (fs::is_directory(place, ec)) fs::remove(place, ec);  // empty: only an empty folder can be removed this way
    fs::rename(old, place, ec);
    if (!ec) { REXLOG_INFO("[ht-files] {} moved beside the game: {} -> {}", name, Utf8(old), Utf8(place)); return place; }
    static std::vector<fs::path> told;  // asked again and again by the launcher
    static std::mutex telling;
    std::lock_guard one(telling);
    if (std::find(told.begin(), told.end(), old) == told.end()) { told.push_back(old); REXLOG_WARN("[ht-files] {} stays in {}: {}", name, Utf8(old), ec.message()); }
    return old;
  }
  return place;
}
inline fs::path HdFolder(const fs::path& root, const fs::path& executable) {
  return PlayerFolder(root, "hd_textures", {GameFolder(root) / "hd_textures", executable / "hd_textures"});
}

inline fs::path BackupFolder(const fs::path& root) {
  return GameFolder(root) / (mode::Reworked() ? "save_backups_reworked" : "save_backups");
}

inline fs::path PrepareBackupFolder(const fs::path& root) {
  const auto dir = BackupFolder(root);
  std::error_code ec;
  if (!fs::is_directory(dir.parent_path(), ec) || fs::is_symlink(dir, ec) ||
      (!fs::create_directory(dir, ec) && !fs::is_directory(dir, ec)))
    throw std::runtime_error("Nao foi possivel criar save_backups. Confira a pasta do jogo ou ISO e a permissao de escrita.");
  return dir;
}

inline std::vector<fs::path> LegacyBackups(const fs::path& root, const fs::path& config) {
  std::vector<fs::path> folders;
  if (mode::Reworked()) return folders;
  const auto target = BackupFolder(root);
  for (const auto& parent : {root, config}) {
    const auto old = parent / "save_backups";
    if (old != target && HasFiles(old) && std::find(folders.begin(), folders.end(), old) == folders.end())
      folders.push_back(old);
  }
  return folders;
}
}  // namespace ht::extras
