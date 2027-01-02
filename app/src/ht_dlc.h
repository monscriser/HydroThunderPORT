#pragma once
// Taking the DLC out and putting it back. Nothing is deleted: the folder moves, in one step and on the same disk, to
// user_data/dlc_removida, where the game does not look.
#include "ht_library_paths.h"
#include <string_view>

namespace ht::dlc {
namespace fs = std::filesystem;
inline fs::path Content(const fs::path& user_data) { return user_data / "0000000000000000" / "5841096A"; }
inline fs::path Folder(const fs::path& user_data) { return Content(user_data) / "00000002" / "Pack01"; }
inline fs::path Removed(const fs::path& user_data) { return user_data / "dlc_removida"; }
inline bool Has(const fs::path& folder) {
  std::error_code ec;
  return fs::is_regular_file(folder / "Pack01.apf", ec);
}
inline bool Installed(const fs::path& user_data) { return Has(Folder(user_data)); }
inline bool CanRestore(const fs::path& user_data) { return !Installed(user_data) && Has(Removed(user_data) / "Pack01"); }
inline uint64_t Bytes(const fs::path& user_data) {
  std::error_code ec;
  uint64_t total = 0;
  for (fs::recursive_directory_iterator it(Folder(user_data), ec), end; !ec && it != end; it.increment(ec))
    if (it->is_regular_file(ec)) total += it->file_size(ec);
  return total;
}
// Moves `from` to `to`; a folder already at `to` is kept beside it under another name.
inline void Move(const fs::path& from, const fs::path& to) {
  fs::create_directories(to.parent_path());
  if (fs::exists(to))
    for (int i = 1;; ++i) {
      auto old = to;
      old += "-anterior-" + std::to_string(i);
      if (!fs::exists(old)) { fs::rename(to, old); break; }
    }
  fs::rename(from, to);
}
inline void Remove(const fs::path& user_data) {
  if (!Installed(user_data)) throw std::runtime_error("A DLC nao esta instalada.");
  Move(Folder(user_data), Removed(user_data) / "Pack01");
}
inline void Restore(const fs::path& user_data) {
  if (!CanRestore(user_data)) throw std::runtime_error("Nenhuma DLC removida para restaurar.");
  Move(Removed(user_data) / "Pack01", Folder(user_data));
}
// The sounds of a DLC track are in Audio/Xbox360Pack01Track01.fsb, without a bar: that is the name in the package and
// the one the game opens. Audio/Xbox360/Pack01Track01.fsb only holds the line "Pack01Track01 ". Up to 2.2.0 the import
// of a package moved the sounds over that line, and the tracks were left without the sounds of the scenery (issue 22).
// Puts them back; returns how many. A folder that is already right is not touched.
inline int RestoreSounds(const fs::path& user_data) {
  int restored = 0;
  const auto audio = Folder(user_data) / "Audio";
  for (const char* track : {"Pack01Track01", "Pack01Track02", "Pack01Track03"}) {
    std::error_code ec;
    const std::string name = std::string(track) + ".fsb";
    const auto moved = audio / "Xbox360" / name, right = audio / ("Xbox360" + name);
    if (fs::exists(right, ec) || ec) continue;
    char magic[4] = {};
    if (!std::ifstream(moved, std::ios::binary).read(magic, 4) || std::string_view(magic, 4) != "FSB4") continue;
    // Renamed, never written over: the two profiles may share this file by hard link.
    fs::rename(moved, right, ec);
    if (ec) continue;
    std::ofstream(moved, std::ios::binary) << track << " \r\n";
    ++restored;
  }
  return restored;
}
}  // namespace ht::dlc
