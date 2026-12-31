#pragma once
// Reworked always starts from zero: everything in it is won with its own prices and prizes. The first versions could
// copy the progress of the original, which opened boats nobody had paid for: Renew() puts such a profile aside, whole,
// and starts it again. Nothing is deleted.
#include "ht_auto_backup.h"
#include "ht_mode.h"
#include <ctime>
#include <fstream>

namespace ht::reworked_profile {
namespace fs = std::filesystem;
inline constexpr const char* kFile = "reworked.txt";
class Using {  // the folders of a mode for the length of a block
 public:
  explicit Using(mode::Mode m) : before_(mode::Current()) { mode::Current() = m; }
  ~Using() { mode::Current() = before_; }
 private:
  mode::Mode before_;
};
inline fs::path Folder(const fs::path& library) { return mode::Profile(mode::Mode::kReworked, OriginalUserDataRoot(library)); }
inline bool Exists(const fs::path& library) {
  std::error_code ec;
  return fs::is_regular_file(Folder(library) / kFile, ec) || !autosave::Saves(Folder(library)).empty();
}
inline void Mark(const fs::path& own) {
  fs::create_directories(own);
  std::ofstream out(own / kFile, std::ios::binary);
  out << "HTH-REWORKED-1\norigem=zero\nquando=" << std::time(nullptr) << "\n";
  out.close();
  if (!out) throw std::runtime_error("Nao foi possivel criar o perfil do Reworked.");
}
inline void Start(const fs::path& library) {
  if (Exists(library)) throw std::runtime_error("O perfil do Reworked ja existe.");
  Mark(Folder(library));
}
// True when a profile that came from the original was put aside: progresso_anterior/<when>, in the same folder. The
// paint of the boats and the installed tracks stay in use.
inline bool Renew(const fs::path& library) {
  const auto own = Folder(library);
  std::ifstream in(own / kFile, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(in), {}};
  in.close();
  if (text.find("\norigem=original") == text.npos) return false;
  const auto aside = own / "progresso_anterior" / std::to_string(std::time(nullptr));
  fs::create_directories(aside);
  std::vector<fs::path> move;
  for (const auto& entry : fs::directory_iterator(own)) {
    const auto name = extras::Utf8(entry.path().filename());
    if (entry.is_directory() ? name == "achievements" || (saves::ProfileName(name) && name.find_first_not_of('0') != name.npos)
                             : name == "carteira.txt" || name == "estatisticas.txt" || name == "last_choice.txt" || name == "aviso-dlc.txt" || name == "aviso-reworked.txt") move.push_back(entry.path());
  }
  std::vector<std::pair<fs::path, fs::path>> done;
  try {
    for (const auto& from : move) { fs::rename(from, aside / from.filename()); done.push_back({from, aside / from.filename()}); }
    fs::copy_file(own / kFile, aside / kFile);
    Mark(own);
  } catch (const std::exception&) {  // all or nothing
    std::error_code ec;
    for (const auto& [from, to] : done) fs::rename(to, from, ec);
    throw;
  }
  return true;
}
// The progress of the other mode, over the one of the mode in use, which is copied to its backup folder before.
inline bool CanBring(const fs::path& library) {  // only from Reworked to Original: here nothing comes ready
  if (mode::Reworked()) return false;
  const Using other(mode::Reworked() ? mode::Mode::kOriginal : mode::Mode::kReworked);
  return !autosave::Saves(UserDataRoot(library)).empty();
}
inline void Bring(const fs::path& library) {
  if (mode::Reworked()) throw std::runtime_error("O Reworked comeca do zero.");
  fs::path from;
  {
    const Using other(mode::Reworked() ? mode::Mode::kOriginal : mode::Mode::kReworked);
    from = UserDataRoot(library);
  }
  const auto own = UserDataRoot(library);
  if (autosave::Saves(from).empty()) throw std::runtime_error("O outro modo ainda nao tem save.");
  autosave::Check(autosave::Saves(from));
  if (!autosave::Saves(own).empty()) saves::Export(library, extras::PrepareBackupFolder(library));
  saves::CopySaves(from, own);
  autosave::Check(autosave::Saves(own));
}
}  // namespace ht::reworked_profile
