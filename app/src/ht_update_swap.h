#pragma once
// Puts a prepared version in place of the installed one, and back (A8). Used by the small front program, so nothing
// here needs the SDK. The journal is written before anything moves: whatever happens, the old files can come back.
//
//   <update>/state.txt   phase, versions and what changes
//   <update>/new/        verified files waiting to go in
//   <update>/previous/   the files they replace; kept until the next update
//
// Only the files named in the journal are ever touched.
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "ht_instance.h"
#include "ht_update_trial.h"

namespace ht::update {
namespace fs = std::filesystem;

// ready: prepared. swapping, trial: under way, or cut short. confirmed: the new version opened. failed: it did not and
// the old one is back. restored: the player asked for the old one.
struct Journal {
  std::string phase, from, to;
  std::string program;  // what to open, from the installation folder
  struct Change {
    char kind;  // r: replace, a: add, x: remove
    std::string path;
  };
  std::vector<Change> changes;
};
inline fs::path U8Path(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }
inline std::string U8Text(const fs::path& path) {
  const auto text = path.generic_u8string();
  return {text.begin(), text.end()};
}

// On the disk before returning, and never half of it.
inline void WriteDurable(const fs::path& file, const std::string& text) {
  auto temporary = file;
  temporary += ".tmp";
#ifdef _WIN32
  const HANDLE out = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  DWORD written = 0;
  const bool good = out != INVALID_HANDLE_VALUE && WriteFile(out, text.data(), DWORD(text.size()), &written, nullptr) &&
                    written == text.size() && FlushFileBuffers(out);
  if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
  if (!good || !MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
#else
  const int out = open(temporary.c_str(), O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0600);
  const bool good = out >= 0 && write(out, text.data(), text.size()) == ssize_t(text.size()) && fsync(out) == 0;
  if (out >= 0) close(out);
  if (!good || rename(temporary.c_str(), file.c_str()) != 0)
#endif
    throw std::runtime_error("This folder cannot be written.");
}
inline void Save(const fs::path& update, const Journal& journal) {
  std::string text = "hydrothunder-swap 1\nphase " + journal.phase + "\nfrom " + journal.from + "\nto " + journal.to +
                     "\nprogram " + journal.program + "\n";
  for (const auto& change : journal.changes) text += std::string(1, change.kind) + " " + change.path + "\n";
  WriteDurable(update / "state.txt", text);
}
inline Journal Load(const fs::path& update) {
  Journal journal;
  std::ifstream in(update / "state.txt", std::ios::binary);
  std::string line;
  if (!std::getline(in, line) || line != "hydrothunder-swap 1") return {};
  while (std::getline(in, line)) {
    const auto space = line.find(' ');
    if (space == line.npos) return {};
    const auto key = line.substr(0, space), value = line.substr(space + 1);
    if (key == "phase") journal.phase = value;
    else if (key == "from") journal.from = value;
    else if (key == "to") journal.to = value;
    else if (key == "program") journal.program = value;
    else if (key == "r" || key == "a" || key == "x") journal.changes.push_back({key[0], value});
    else return {};
  }
  return journal;
}

// `from` takes the place of `to` in one step.
inline void Replace(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
  // An antivirus or the search index may hold a fresh file for a moment.
  for (int attempt = 0;; ++attempt) {
    if (MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
    const auto error = GetLastError();
    if ((error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED) || attempt == 50)
      throw std::runtime_error("Could not replace " + U8Text(to.filename()) + " (" + std::to_string(error) + ").");
    Sleep(100);
  }
#else
  fs::rename(from, to);
  std::error_code ignored;
  fs::remove(from, ignored);  // two names of one file: rename leaves both
#endif
}
inline void KeepPrevious(const fs::path& installed, const fs::path& previous) {
  fs::create_directories(previous.parent_path());
  std::error_code error;
  fs::create_hard_link(installed, previous, error);
  if (!error) return;
  auto temporary = previous;
  temporary += ".tmp";
  fs::copy_file(installed, temporary, fs::copy_options::overwrite_existing);
  fs::rename(temporary, previous);
}

inline void Swap(const fs::path& update, const fs::path& root, Journal& journal) {
  fs::remove_all(update / "previous");
  journal.phase = "swapping";
  Save(update, journal);
  for (const auto& [kind, name] : journal.changes) {
    const auto path = U8Path(name), installed = root / path;
    if (kind != 'a') KeepPrevious(installed, update / "previous" / path);
    if (kind == 'x') {
      fs::remove(installed);
      continue;
    }
    fs::create_directories(installed.parent_path());
    Replace(update / "new" / path, installed);
  }
}
// From any point of Swap, or long after it. Can be cut short and run again.
inline void Restore(const fs::path& update, const fs::path& root, Journal& journal, const char* phase) {
  for (const auto& [kind, name] : journal.changes) {
    const auto path = U8Path(name), installed = root / path, previous = update / "previous" / path;
    if (kind != 'a') {
      if (fs::exists(previous)) Replace(previous, installed);
    } else if (!fs::exists(update / "new" / path)) {
      fs::remove(installed);
    }
  }
  journal.phase = phase;
  Save(update, journal);
}

inline bool CutShort(const Journal& journal) { return journal.phase == "swapping" || journal.phase == "trial"; }
// Before opening the game: an update that the power, or the player, cut short.
inline void Recover(const fs::path& update, const fs::path& root) {
  auto journal = Load(update);
  if (!CutShort(journal) || instance::Try(update, true) != instance::State::Free) return;
  Restore(update, root, journal, "failed");
}

inline bool WaitForExit(unsigned long process, std::chrono::milliseconds limit) {
#ifdef _WIN32
  const HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, process);
  if (!handle) return true;
  const bool gone = WaitForSingleObject(handle, DWORD(limit.count())) == WAIT_OBJECT_0;
  CloseHandle(handle);
  return gone;
#else
  return config::Retry([&] { return kill(pid_t(process), 0) != 0 && errno == ESRCH; }, limit);
#endif
}
inline void Open(const fs::path& root, const Journal& journal) {
  detail::Child child;
  const auto program = root / U8Path(journal.program);
  child.Start(program, {"--ht_import_on_start=true"}, program.parent_path(), {});
}

// The front program, after the launcher that asked for it closes. `back`: to the version kept from the last update.
inline int Apply(const fs::path& update, const fs::path& root, const fs::path& user_data, unsigned long launcher, bool back,
                 std::chrono::milliseconds limit = std::chrono::seconds(90)) {
  if (instance::Acquire(update) != instance::State::Free) return 1;
  auto journal = Load(update);
  if (journal.phase != (back ? "confirmed" : "ready")) return 1;
  if (!WaitForExit(launcher, std::chrono::seconds(60))) return 1;
  if (instance::Running(user_data)) {
    Open(root, journal);
    return 1;
  }
  if (back) {
    try {
      Restore(update, root, journal, "restored");
    } catch (const std::exception&) {}  // what was not put back is still in previous/
    Open(root, journal);
    return 0;
  }
  bool good = false;
  try {
    Swap(update, root, journal);
    journal.phase = "trial";
    Save(update, journal);
    const auto program = root / U8Path(journal.program);
    good = RunTrial(program, {"--ht_import_on_start=true"}, program.parent_path(), update, journal.to, limit) == Trial::Ready;
    if (good) {
      journal.phase = "confirmed";
      Save(update, journal);
    }
  } catch (const std::exception&) {}
  if (good) return 0;
  Restore(update, root, journal, "failed");
  Open(root, journal);
  return 2;
}
}  // namespace ht::update
