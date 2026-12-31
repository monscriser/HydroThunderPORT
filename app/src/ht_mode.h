#pragma once
// Original and Reworked: two ways to play the same installation. The mode is read once, before
// any data or profile is loaded; each one has its own user_data (saves, achievements, garage).
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
namespace ht::mode {
enum class Mode { kOriginal, kReworked };
inline Mode Parse(std::string_view text) { return text == "reworked" ? Mode::kReworked : Mode::kOriginal; }
inline const char* Name(Mode mode) { return mode == Mode::kReworked ? "reworked" : "original"; }
inline Mode& Current() { static Mode mode = Mode::kOriginal; return mode; }
inline bool Reworked() { return Current() == Mode::kReworked; }
// <library>/user_data -> <library>/user_data_reworked, also for a folder picked by the player.
inline std::filesystem::path Profile(Mode mode, const std::filesystem::path& original) {
  if (mode == Mode::kOriginal) return original;
  auto name = original.filename();
  name += "_reworked";
  return original.parent_path() / name;
}
// The downloadable tracks are installed once: the profile of Reworked points to the same files (hard links; copies
// when the disk has none). The small header files, which the game writes again, are copies. Nothing else is shared.
inline void ShareTracks(const std::filesystem::path& original, const std::filesystem::path& own) {
  namespace fs = std::filesystem;
  const fs::path title = fs::path("0000000000000000") / "5841096A";
  std::error_code gone;
  const auto pack = fs::path("00000002") / "Pack01";
  if (!fs::exists(original / title / pack, gone) && fs::exists(own / title / pack, gone)) {
    // Taken out of the installation: out of here too, kept where the original keeps it.
    const auto kept = own / "dlc_removida";
    fs::create_directories(kept, gone);
    if (!fs::exists(kept / "Pack01", gone)) fs::rename(own / title / pack, kept / "Pack01", gone);
  }
  for (const char* folder : {"00000002", "Headers"}) {
    std::error_code ec;
    const auto from = original / title / folder;
    if (!fs::is_directory(from, ec)) continue;
    for (const auto& item : fs::recursive_directory_iterator(from, ec)) {
      if (!item.is_regular_file(ec)) continue;
      const auto to = own / title / folder / fs::relative(item.path(), from, ec);
      if (fs::exists(to, ec)) continue;
      fs::create_directories(to.parent_path(), ec);
      if (std::string_view(folder) == "00000002") {
        fs::create_hard_link(item.path(), to, ec);
        if (!ec) continue;
      }
      fs::copy_file(item.path(), to, ec);
    }
  }
}
}  // namespace ht::mode
