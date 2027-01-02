#pragma once
// Where the garage reads from: the packs of the game, the folder of the profile and the font of the port.
#include <rex/filesystem.h>

#include "ht_challenges.h"
#include "ht_dlc.h"
#include "ht_history.h"
#include "ht_library_paths.h"
#include "ht_mod_fresh.h"
#include "ht_pack.h"
#include "ht_ui_text.h"
#include "ht_stickers.h"

inline void (*HtStartMods)(const std::filesystem::path& executable, const std::filesystem::path& data) = nullptr;  // ht_mods.h

// The boats that are mods, in both modes.
inline void HtOpenMods(const std::filesystem::path& library) {
  const auto profile = ht::UserDataRoot(library);
  ht::pack::Files().Open(ht::GameDirectory(library) / "Base.apf", ht::dlc::Folder(profile) / "Pack01.apf");
  if (HtStartMods) HtStartMods(rex::filesystem::GetExecutableFolder(), ht::SettingsDirectory() / "mods");
  ht::pack::ReadBars(ht::pack::Files(), false);
  ht::g_added = ht::Added;
}
// Only in Reworked: the paint, the statistics and the stickers.
inline void HtOpenGarage(const std::filesystem::path& library) {
  const auto profile = ht::UserDataRoot(library);
  ht::pack::ReadBars(ht::pack::Files());
  if (const int back = ht::upgrades::GiveBack()) REXLOG_INFO("[ht-up] {} steps over the limits of their boats given back, balance {}", back, ht::wallet::Mine().Balance());
  ht::paint::Mine().Open(profile);
  ht::history::Mine().Open(profile, true);
  ht::stickers::FontFile() = rex::filesystem::GetExecutableFolder() / "ui" / "Barlow-ExtraBoldItalic.ttf";
  ht::stickers::LibraryFolder() = rex::filesystem::GetExecutableFolder() / "ui" / "stickers";
}
