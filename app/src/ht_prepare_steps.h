#pragma once

// The parts of a setup that may be stopped at any moment (ht_import_main.cpp): one run at a time, folders put in place
// whole, and the list of the files used. From the RecompLauncher work of Xarishark (pull request 9), fitted to ht-import.
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <system_error>
#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace ht::prepare {
namespace fs = std::filesystem;
inline constexpr const char* kFolders[] = {"game_data", "imports"};

// Held for the whole run. The system drops it when the process ends, however it ends.
class Lock {
 public:
  explicit Lock(const fs::path& path) {
#if defined(_WIN32)
    handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
#else
    file_ = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (file_ >= 0 && flock(file_, LOCK_EX | LOCK_NB) != 0) { close(file_); file_ = -1; }
#endif
  }
  ~Lock() {
#if defined(_WIN32)
    if (*this) CloseHandle(handle_);
#else
    if (*this) close(file_);
#endif
  }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;
#if defined(_WIN32)
  explicit operator bool() const { return handle_ != INVALID_HANDLE_VALUE; }
 private:
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
  explicit operator bool() const { return file_ >= 0; }
 private:
  int file_ = -1;
#endif
};

inline std::string Text(const fs::path& path) { const auto text = path.u8string(); return {text.begin(), text.end()}; }

// Which file a step used: size, time and path.
inline std::string Identity(const fs::path& path) {
  std::error_code ec;
  auto whole = fs::weakly_canonical(path, ec);
  if (ec) whole = path;
  const uint64_t size = fs::is_regular_file(path, ec) ? fs::file_size(path, ec) : 0;
  const auto time = fs::last_write_time(path, ec);
  if (ec) return {};
  return std::to_string(size) + ' ' + std::to_string((long long)(time.time_since_epoch().count())) + ' ' + Text(whole);
}

using List = std::map<std::string, std::string>;
inline List ReadList(const fs::path& file) {
  List list;
  std::ifstream in(file, std::ios::binary);
  std::string line;
  if (!std::getline(in, line) || line != "HTH-PREPARED-1") return list;
  while (std::getline(in, line))
    if (const auto space = line.find(' '); space != line.npos) list[line.substr(0, space)] = line.substr(space + 1);
  return list;
}
inline void WriteList(const fs::path& file, const List& list) {
  auto temp = file;
  temp += ".new";
  std::ofstream out(temp, std::ios::binary);
  out << "HTH-PREPARED-1\n";
  for (const auto& [id, value] : list)
    if (!value.empty()) out << id << ' ' << value << '\n';
  out.close();
  if (!out) throw std::runtime_error("Nao foi possivel copiar os arquivos. Confira o espaco livre e a permissao de escrita.");
  fs::rename(temp, file);
}

inline fs::path Old(fs::path live) { return live += ".old"; }
// What only the old folder has (copies of the saves, caches) goes on to the new one, and the rest of it leaves.
inline void Finish(const fs::path& live) {
  const auto old = Old(live);
  for (const auto& entry : fs::directory_iterator(old))
    if (const auto to = live / entry.path().filename(); !fs::exists(to)) fs::rename(entry.path(), to);
  fs::remove_all(old);
}
// After a run that was stopped: the folder is always a whole one, the old or the new.
inline void Recover(const fs::path& live) {
  if (!fs::exists(Old(live))) return;
  if (fs::exists(live)) Finish(live);
  else fs::rename(Old(live), live);
}
// `ready` is on the same disk.
inline void SwapIn(const fs::path& ready, const fs::path& live) {
  fs::create_directories(live.parent_path());
  const bool replace = fs::exists(live);
  if (replace) fs::rename(live, Old(live));
  fs::rename(ready, live);
  if (replace) Finish(live);
}
}  // namespace ht::prepare
