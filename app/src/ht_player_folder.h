#pragma once
// The folders the player puts things in or takes things from: MODS, ADESIVOS, PINTURAS, FOTOS. Beside the program that is
// opened: the ZIP of Windows keeps the game itself inside data, an AppImage is one file.
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include <rex/filesystem.h>

#include "ht_library_paths.h"

namespace ht {
inline std::filesystem::path PlayerFolder(const char* name) {
  // An update of RecompLauncher replaces the program: beside the game, with MODS and hd_textures.
  if (const auto managed = RecompLauncherData(); !managed.empty()) return managed / "library" / name;
  if (const char* image = std::getenv("APPIMAGE"); image && *image) return std::filesystem::u8path(image).parent_path() / name;
  const auto program = rex::filesystem::GetExecutableFolder();
  const auto last = program.filename().u8string();
  return (last == u8"data" || last == u8"Data" || last == u8"DATA" ? program.parent_path() : program) / name;
}
// Where the performance analyzer (ht_diag.h) puts its sessions. `settings`: used when the game's folder cannot be written.
inline std::filesystem::path AnalysesFolder(const std::filesystem::path& settings) {
#if !defined(_WIN32) && defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
  if (const char* home = std::getenv("HOME"); home && *home) return std::filesystem::path(home) / "hydro-medicao";
#endif
  const auto folder = PlayerFolder("ANALISES"), probe = folder / ".teste";
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  const bool written = bool(std::ofstream(probe) << "1" << std::flush);
  std::filesystem::remove(probe, ec);
  return written ? folder : settings / "diag";
}
}  // namespace ht
