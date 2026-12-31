#pragma once
// Automatic copies of the saves (A7), made when the game starts and before anything can write to them.
//
// They live in save_backups/automatic and only that folder is trimmed: copies the player made are never touched.
// A save that fails its own checksum is never copied, so a damaged one cannot push the good copies out.
#include <algorithm>
#include <string>
#include <vector>

#include "ht_save_editor.h"

namespace ht::autosave {
namespace fs = std::filesystem;
inline constexpr size_t kKeep = 10;

inline fs::path Folder(const fs::path& root) { return extras::BackupFolder(root) / "automatic"; }

// The game's save of every profile under `folder` (a user_data folder, or the one inside a backup).
inline std::vector<fs::path> Saves(const fs::path& folder) {
  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& profile : fs::directory_iterator(folder, ec)) {
    const auto file = profile.path() / "5841096A" / "00000001" / "ht2save.dat" / "ht2save.dat";
    if (saves::ProfileName(extras::Utf8(profile.path().filename())) && fs::is_regular_file(file, ec)) files.push_back(file);
  }
  std::sort(files.begin(), files.end());
  return files;
}

inline bool Good(const fs::path& file) {
  try {
    const auto save = saveedit::Parse(saveedit::ReadFile(file));
    return save.stored_crc == save.computed_crc;
  } catch (const std::exception&) {
    return false;
  }
}
inline bool Good(const std::vector<fs::path>& files) {
  return std::all_of(files.begin(), files.end(), [](const fs::path& file) { return Good(file); });
}

// Newest first. Export names them by time, always with the same number of digits.
inline std::vector<fs::path> List(const fs::path& root) {
  std::vector<fs::path> copies;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(Folder(root), ec))
    if (entry.is_directory(ec) && !entry.is_symlink(ec) && fs::is_regular_file(entry.path() / "Hydro-Thunder-backup.txt", ec) &&
        extras::Utf8(entry.path().filename()).starts_with("Hydro-Thunder-saves-"))
      copies.push_back(entry.path());
  std::sort(copies.rbegin(), copies.rend());
  return copies;
}

inline bool SameSaves(const fs::path& user_data, const fs::path& backup) {
  const auto now = Saves(user_data), then = Saves(backup / "user_data");
  return now.size() == then.size() && std::equal(now.begin(), now.end(), then.begin(), [&](const fs::path& a, const fs::path& b) {
           return fs::relative(a, user_data) == fs::relative(b, backup / "user_data") &&
                  saveedit::ReadFile(a) == saveedit::ReadFile(b);
         });
}

enum class Result { kCopied, kUnchanged, kNoSave, kDamagedSave };
inline Result Make(const fs::path& root) {
  const auto user_data = UserDataRoot(root);
  const auto files = Saves(user_data);
  if (files.empty()) return Result::kNoSave;
  if (!Good(files)) return Result::kDamagedSave;
  auto copies = List(root);
  if (!copies.empty() && SameSaves(user_data, copies.front())) return Result::kUnchanged;
  extras::PrepareBackupFolder(root);
  saves::Export(root, Folder(root));
  copies = List(root);
  std::error_code ec;
  for (size_t i = kKeep; i < copies.size(); ++i) fs::remove_all(copies[i], ec);
  return Result::kCopied;
}

// Before a restore or an import: the files must be whole.
inline void Check(const std::vector<fs::path>& files) {
  if (!Good(files)) throw std::runtime_error("The saves in this backup are damaged.");
}
}  // namespace ht::autosave
