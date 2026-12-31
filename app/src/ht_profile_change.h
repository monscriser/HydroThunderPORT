#pragma once
// A change of the save editor touches several files of the profile of Reworked: the wallet, the last choices and the
// garage. They change together or not at all: before, a copy of them goes to edicao/; a change that did not get to its
// end is put back the next time anyone opens the profile. The copy of the last one stays (edicao_anterior/), to undo it.
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>

#include "ht_wallet.h"

namespace ht::profile_change {
namespace fs = std::filesystem;
using Files = std::map<std::string, std::string>;  // the path inside the profile, with '/', and what it has
inline std::string Read(const fs::path& file) { std::ifstream in(file, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
inline Files Now(const fs::path& profile) {
  Files files;
  std::error_code ec;
  for (const char* name : {wallet::kFile, "last_choice.txt"})
    if (fs::is_regular_file(profile / name, ec) && !fs::is_symlink(profile / name, ec)) files[name] = Read(profile / name);
  for (fs::directory_iterator it(profile / "garage", ec), end; !ec && it != end; it.increment(ec))
    if (it->is_regular_file(ec) && !it->is_symlink(ec) && it->path().extension() == ".txt") files["garage/" + it->path().filename().string()] = Read(it->path());
  return files;
}
inline std::string Mark(const Files& files) {
  uint64_t h = 14695981039346656037ull;
  const auto add = [&](const std::string& t) { for (const unsigned char c : t + '\0') h = (h ^ c) * 1099511628211ull; };
  for (const auto& [name, text] : files) { add(name); add(text); }
  return std::to_string(h);
}
inline bool Write(const fs::path& file, const std::string& text) {
  std::error_code ec;
  fs::create_directories(file.parent_path(), ec);
  auto next = file;
  next += ".new";
  {
    std::ofstream out(next, std::ios::binary | std::ios::trunc);
    out << text;
    out.flush();
    if (!out) return false;
  }
  fs::rename(next, file, ec);
  return !ec;
}
inline bool Copy(const fs::path& folder, const Files& files) {  // whole when "completa.txt" is there
  std::error_code ec;
  fs::remove_all(folder, ec);
  for (const auto& [name, text] : files) if (!Write(folder / name, text)) return false;
  return Write(folder / "completa.txt", Mark(files));
}
inline std::optional<Files> Copied(const fs::path& folder) {
  std::error_code ec;
  if (!fs::is_regular_file(folder / "completa.txt", ec)) return {};
  auto files = Now(folder);
  if (Mark(files) != Read(folder / "completa.txt")) return {};
  return files;
}
inline bool Put(const fs::path& profile, const Files& files) {  // exactly these: a file that came after goes away
  bool ok = true;
  std::error_code ec;
  for (const auto& [name, text] : Now(profile)) if (!files.contains(name)) ok &= fs::remove(profile / name, ec);
  for (const auto& [name, text] : files) ok &= Write(profile / name, text);
  return ok && Mark(Now(profile)) == Mark(files);
}
// Before anything of the profile is read. True when a change cut short was put back.
inline bool Recover(const fs::path& profile) {
  std::error_code ec;
  const auto folder = profile / "edicao";
  if (!fs::is_directory(folder, ec)) return false;
  const auto files = Copied(folder);
  const bool put = files && Put(profile, *files);
  if (!files || put) fs::remove_all(folder, ec);  // no whole copy: the change had not begun
  return put;
}
class Change {
 public:
  explicit Change(const fs::path& profile) : profile_(profile) { open_ = Copy(profile / "edicao", Now(profile)); }
  ~Change() { if (open_) Recover(profile_); }
  explicit operator bool() const { return open_; }
  bool Done() {  // the last step: from here on it is the new state that counts
    std::error_code ec;
    const auto now = profile_ / "edicao", last = profile_ / "edicao_anterior";
    if (!Write(now / "depois.txt", Mark(Now(profile_)))) return false;
    fs::remove_all(last, ec);
    fs::rename(now, last, ec);
    if (ec) return false;
    open_ = false;
    return true;
  }
 private:
  fs::path profile_;
  bool open_ = false;
};
// The last change may be undone while nothing else happened: a race after it is worth more.
inline bool CanUndo(const fs::path& profile) {
  const auto folder = profile / "edicao_anterior";
  return Copied(folder) && Read(folder / "depois.txt") == Mark(Now(profile));
}
inline bool Undo(const fs::path& profile) {
  if (!CanUndo(profile)) return false;
  const auto files = Copied(profile / "edicao_anterior");
  Change change(profile);
  if (!change || !Put(profile, *files)) return false;
  return change.Done();
}
}  // namespace ht::profile_change
