#pragma once
// Where the folder of the mods is and how a picture is read: the same for the launcher and the game.
#include <rex/ui/image_decode.h>

#include "ht_extra_paths.h"
#include "ht_mod_store.h"

namespace ht::mods {
// Beside the game. Versions up to 2.1 beta kept it beside the program the player opens: the ZIP of Windows keeps the game
// itself inside data, an AppImage is one file.
inline fs::path OldFolderOf(const fs::path& executable) {
  if (const char* image = std::getenv("APPIMAGE"); image && *image) return fs::u8path(image).parent_path() / "MODS";
  return (detail::Small(detail::Utf(executable.filename())) == "data" ? executable.parent_path() : executable) / "MODS";
}
inline fs::path FolderOf(const fs::path& root, const fs::path& executable) {
  return extras::PlayerFolder(root, "MODS", {OldFolderOf(executable)});
}
inline std::optional<texture::Image> Decoded(std::span<const uint8_t> data) {
  int w = 0, h = 0;
  const auto rgba = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
  if (w < 1 || h < 1 || w > 8192 || h > 8192 || rgba.size() < size_t(w) * h * 4) return {};
  texture::Image i(w, h);
  std::memcpy(i.pixels.data(), rgba.data(), size_t(w) * h * 4);
  return i;
}
}  // namespace ht::mods
