#pragma once
// One game at a time over the same user_data folder: two would write the same save. The system releases the lock when
// the process ends, whatever the reason. Copies with a user_data of their own do not affect each other.
#include "ht_config_edit.h"

namespace ht::instance {
inline constexpr const char* kFile = ".hydro-thunder-running";
enum class State { Free, Taken, Unknown };

// Keeps the lock for the life of the process when `keep`. Unknown: the folder cannot be locked (read-only, some network
// disks), which must not stop the game.
inline State Try(const std::filesystem::path& user_data, bool keep) {
  std::error_code error;
  if (keep) std::filesystem::create_directories(user_data, error);
  const auto path = user_data / kFile;
#if defined(_WIN32)
  const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, keep ? OPEN_ALWAYS : OPEN_EXISTING,
                                  FILE_ATTRIBUTE_HIDDEN, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    const auto code = GetLastError();
    return code == ERROR_SHARING_VIOLATION ? State::Taken
           : code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND ? State::Free : State::Unknown;
  }
  if (!keep) CloseHandle(file);
#else
  const int file = open(path.c_str(), (keep ? O_CREAT : 0) | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (file < 0) return errno == ENOENT ? State::Free : State::Unknown;
  if (flock(file, LOCK_EX | LOCK_NB) != 0) {
    const bool taken = errno == EWOULDBLOCK;
    close(file);
    return taken ? State::Taken : State::Unknown;
  }
  if (!keep) close(file);
#endif
  return State::Free;
}

// A game that is closing, or restarting itself, needs a moment.
inline State Acquire(const std::filesystem::path& user_data, std::chrono::milliseconds wait = std::chrono::seconds(5)) {
  State state = State::Taken;
  config::Retry([&] { return (state = Try(user_data, true)) != State::Taken; }, wait);
  return state;
}
inline bool Running(const std::filesystem::path& user_data) { return Try(user_data, false) == State::Taken; }
}  // namespace ht::instance
