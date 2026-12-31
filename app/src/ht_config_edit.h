#pragma once
// hydrothunder.toml has one owner format and several writers: the launcher and the menus of a running game are
// separate processes. A commit locks the file, reads it again and replaces only the keys it was given, in one step.
#include "ht_library_paths.h"
#include <atomic>
#include <chrono>
#include <map>
#include <thread>
#if !defined(_WIN32)
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
namespace ht {
namespace config {
// Another process holds the file for milliseconds only; antivirus software may take a little longer.
template <class Step>
inline bool Retry(Step&& step, std::chrono::milliseconds limit = std::chrono::seconds(2)) {
  const auto deadline = std::chrono::steady_clock::now() + limit;
  while (!step()) {
    if (std::chrono::steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

// Released by the system even when the process dies. The lock file itself stays.
class Lock {
 public:
  explicit Lock(const std::filesystem::path& path) {
#if defined(_WIN32)
    Retry([&] {
      handle_ = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      return handle_ != INVALID_HANDLE_VALUE || GetLastError() != ERROR_SHARING_VIOLATION;
    });
    if (handle_ != INVALID_HANDLE_VALUE) return;
#else
    file_ = open(path.c_str(), O_CREAT | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (file_ >= 0) {
      if (Retry([&] { return flock(file_, LOCK_EX | LOCK_NB) == 0; })) return;
      close(file_);
    }
#endif
    throw std::runtime_error("Could not lock the game settings.");
  }
  ~Lock() {
#if defined(_WIN32)
    CloseHandle(handle_);
#else
    close(file_);
#endif
  }
  Lock(const Lock&) = delete;
  Lock& operator=(const Lock&) = delete;

 private:
#if defined(_WIN32)
  HANDLE handle_ = INVALID_HANDLE_VALUE;
#else
  int file_ = -1;
#endif
};

inline std::string Trim(const std::string& text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

// Throws when the file exists and cannot be read: an empty text here would replace the player's whole file.
inline std::string ReadText(const std::filesystem::path& path) {
  std::string text;
  char buffer[4096];
#if defined(_WIN32)
  // Shared for deletion too: a reader must not stop the other process from replacing the file.
  HANDLE file = INVALID_HANDLE_VALUE;
  DWORD error = 0;
  Retry([&] {
    file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                       OPEN_EXISTING, 0, nullptr);
    error = file == INVALID_HANDLE_VALUE ? GetLastError() : 0;
    return error != ERROR_SHARING_VIOLATION && error != ERROR_ACCESS_DENIED;
  });
  if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return {};
  if (error) throw std::runtime_error("Could not read the game settings.");
  DWORD size = 0;
  BOOL good;
  while ((good = ReadFile(file, buffer, sizeof(buffer), &size, nullptr)) && size) text.append(buffer, size);
  CloseHandle(file);
  if (!good) throw std::runtime_error("Could not read the game settings.");
#else
  std::error_code error;
  if (!std::filesystem::exists(path, error) && !error) return {};
  std::ifstream in(path, std::ios::binary);
  while (in.read(buffer, sizeof(buffer))) text.append(buffer, sizeof(buffer));
  if (!in.is_open() || in.bad() || !in.eof()) throw std::runtime_error("Could not read the game settings.");
  text.append(buffer, size_t(in.gcount()));
#endif
  return text;
}

// Calls use(name, start, length) for each assignment before the first [section], until it returns false.
template <class Use>
inline void ForEachKey(const std::string& text, Use&& use) {
  for (size_t start = 0; start < text.size();) {
    const auto end = std::min(text.find('\n', start), text.size());
    const auto line = text.substr(start, end - start);
    const auto content = Trim(line);
    if (!content.empty() && content[0] == '[') return;
    const auto eq = line.find('=');
    if (!content.empty() && content[0] != '#' && eq != std::string::npos && !use(Trim(line.substr(0, eq)), start, end - start))
      return;
    start = end + 1;
  }
}

using Values = std::map<std::string, std::string>;

// The values as written, quotes included, without a comment after them.
inline Values Parse(const std::string& text) {
  Values values;
  ForEachKey(text, [&](const std::string& name, size_t start, size_t length) {
    const auto line = text.substr(start, length);
    auto value = line.substr(line.find('=') + 1);
    char quote = 0;
    for (size_t i = 0; i < value.size(); ++i) {
      const char c = value[i];
      if (quote) {
        if (c == '\\' && quote == '"') ++i;
        else if (c == quote) quote = 0;
      } else if (c == '"' || c == '\'') {
        quote = c;
      } else if (c == '#') {
        value.resize(i);
        break;
      }
    }
    values.emplace(name, Trim(value));
    return true;
  });
  return values;
}
inline Values Read(const std::filesystem::path& path) { return Parse(ReadText(path)); }

inline std::string Unquoted(const std::string& value) {
  if (value.size() < 2 || (value[0] != '"' && value[0] != '\'') || value.back() != value[0]) return value;
  std::string text;
  for (size_t i = 1; i + 1 < value.size(); ++i) {
    if (value[0] == '"' && value[i] == '\\' && i + 2 < value.size()) ++i;
    text += value[i];
  }
  return text;
}

// 60, 60.0 and 60.000000 are the same setting.
inline bool Same(const std::string& a, const std::string& b) {
  if (a == b) return true;
  char *end_a, *end_b;
  const double x = std::strtod(a.c_str(), &end_a), y = std::strtod(b.c_str(), &end_b);
  return !a.empty() && !b.empty() && !*end_a && !*end_b && x == y;
}
}  // namespace config

class ConfigEdit {
 public:
  explicit ConfigEdit(std::filesystem::path path) : path_(std::move(path)) {}
  void Set(const std::string& key, const std::string& value) { values_[key] = value; }
  // Only when the file has no such key.
  void SetDefault(const std::string& key, const std::string& value) { added_[key] = value; }
  // Returns what the file holds afterwards.
  config::Values Commit() {
    if (path_.has_parent_path()) std::filesystem::create_directories(path_.parent_path());
    auto lock_path = path_;
    lock_path += ".lock";
    const config::Lock lock(lock_path);
    const std::string original = config::ReadText(path_);
    std::string text = original;
    const auto present = config::Parse(original);
    for (const auto& [key, value] : added_)
      if (!present.count(key)) values_.emplace(key, value);
    for (const auto& [key, value] : values_) {
      const auto current = present.find(key);
      if (current != present.end() && config::Same(current->second, value)) continue;
      const auto assignment = key + " = " + value;
      bool found = false;
      config::ForEachKey(text, [&](const std::string& name, size_t start, size_t length) {
        if (name != key) return true;
        if (length && text[start + length - 1] == '\r') --length;
        text.replace(start, length, assignment);
        found = true;
        return false;
      });
      if (!found) text = assignment + "\n" + text;
    }
    if (text != original) Replace(text);
    return config::Parse(text);
  }

 private:
  void Replace(const std::string& text) {
    auto temp = path_;
    temp += ".new";  // safe: only the holder of the lock writes it
    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      out << text;
      out.close();
      if (!out) throw std::runtime_error("Could not save game settings.");
    }
#if defined(_WIN32)
    if (!config::Retry([&] { return MoveFileExW(temp.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0; }))
      throw std::runtime_error("Could not replace game settings.");
#else
    std::filesystem::rename(temp, path_);
#endif
  }

  std::filesystem::path path_;
  config::Values values_, added_;
};

// The player's settings start as the package's. RecompLauncher may write the file first, with only the options chosen
// there, so under it the others are added; elsewhere an existing file is the player's and stays as it is.
inline void SeedSettings(const std::filesystem::path& settings, const std::filesystem::path& packaged) {
  if (!std::filesystem::exists(packaged)) return;
  if (!std::filesystem::exists(settings)) {
    std::filesystem::copy_file(packaged, settings);
    return;
  }
  const char* managed = std::getenv("RECOMPLAUNCHER_DATA");
  if (!managed || !*managed) return;
  ConfigEdit edit(settings);
  for (const auto& [key, value] : config::Read(packaged)) edit.SetDefault(key, value);
  edit.Commit();
}
}  // namespace ht
