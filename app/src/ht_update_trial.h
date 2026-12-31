#pragma once

// First start of a new version, watched by the front program (ht_update_swap.h), which keeps the new version only on
// Trial::Ready. Anything else brings the previous one back.

#include <chrono>
#include <random>
#include <thread>
#include <vector>

#include "ht_update_reply.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace ht::update {
enum class Trial { Ready, NotStarted, Exited, TimedOut, WrongReply };

inline std::string NewNonce() {
  std::random_device device;
  std::string nonce;
  for (int i = 0; i < 32; ++i) nonce += "0123456789abcdef"[device() & 15];
  return nonce;
}

namespace detail {
// One child process. Only this process is ever ended, by its handle or while it is still our unreaped child.
class Child {
 public:
  Child() = default;
  Child(const Child&) = delete;
  Child& operator=(const Child&) = delete;
#ifdef _WIN32
  ~Child() {
    if (process_) CloseHandle(process_);
  }
  bool Start(const std::filesystem::path& program, const std::vector<std::string>& arguments,
             const std::filesystem::path& folder, const ReplyRequest& reply) {
    std::wstring command = L"\"" + program.wstring() + L"\"";
    // Options of ours only: letters, digits, '-', '_' and '='. Nothing that would need quoting.
    for (const auto& argument : arguments) command += L" " + std::wstring(argument.begin(), argument.end());
    std::wstring environment;
    wchar_t* own = GetEnvironmentStringsW();
    if (!own) return false;
    for (const wchar_t* at = own; *at; at += wcslen(at) + 1)
      if (_wcsnicmp(at, L"HT_UPDATE_", 10)) environment.append(at).push_back(L'\0');
    FreeEnvironmentStringsW(own);
    if (reply) {
      environment.append(L"HT_UPDATE_REPLY=" + reply.file.wstring()).push_back(L'\0');
      environment.append(L"HT_UPDATE_NONCE=" + std::wstring(reply.nonce.begin(), reply.nonce.end())).push_back(L'\0');
    }
    environment.push_back(L'\0');
    STARTUPINFOW start{};
    start.cb = sizeof(start);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT,
                        environment.data(), folder.c_str(), &start, &info))
      return false;
    CloseHandle(info.hThread);
    process_ = info.hProcess;
    return true;
  }
  bool Running() { return WaitForSingleObject(process_, 0) == WAIT_TIMEOUT; }
  void End() {
    TerminateProcess(process_, 1);
    WaitForSingleObject(process_, 10000);
  }

 private:
  HANDLE process_ = nullptr;
#else
  bool Start(const std::filesystem::path& program, const std::vector<std::string>& arguments,
             const std::filesystem::path& folder, const ReplyRequest& reply) {
    std::vector<std::string> words{program.string()}, variables;
    words.insert(words.end(), arguments.begin(), arguments.end());
    for (char** at = environ; *at; ++at)
      if (std::string_view(*at).substr(0, 10) != "HT_UPDATE_") variables.emplace_back(*at);
    if (reply) {
      variables.push_back("HT_UPDATE_REPLY=" + reply.file.string());
      variables.push_back("HT_UPDATE_NONCE=" + reply.nonce);
    }
    std::vector<char*> argv, envp;
    for (auto& word : words) argv.push_back(word.data());
    for (auto& variable : variables) envp.push_back(variable.data());
    argv.push_back(nullptr);
    envp.push_back(nullptr);
    // The pipe closes by itself on a successful exec and carries one byte otherwise.
    int failed[2];
    if (pipe2(failed, O_CLOEXEC)) return false;
    process_ = fork();
    if (process_ == 0) {
      setpgid(0, 0);  // an AppImage is several processes: they end together
      if (chdir(folder.c_str()) == 0) execve(argv[0], argv.data(), envp.data());
      const char byte = 1;
      [[maybe_unused]] const auto written = write(failed[1], &byte, 1);
      _exit(127);
    }
    close(failed[1]);
    char byte;
    const bool started = process_ > 0 && read(failed[0], &byte, 1) == 0;
    close(failed[0]);
    if (!started && process_ > 0) waitpid(process_, nullptr, 0);
    if (!started) process_ = -1;
    return started;
  }
  bool Running() {
    if (process_ > 0 && waitpid(process_, nullptr, WNOHANG) == process_) process_ = -1;
    return process_ > 0;
  }
  void End() {
    if (process_ <= 0) return;
    if (kill(-process_, SIGKILL) != 0) kill(process_, SIGKILL);
    waitpid(process_, nullptr, 0);
    process_ = -1;
  }

 private:
  pid_t process_ = -1;
#endif
};
}  // namespace detail

// Waits for the reply and leaves the game open on success. Ends it when it neither replies nor closes in time.
inline Trial RunTrial(const std::filesystem::path& program, const std::vector<std::string>& arguments,
                      const std::filesystem::path& folder, const std::filesystem::path& replies, std::string_view version,
                      std::chrono::milliseconds limit) {
  namespace fs = std::filesystem;
  const ReplyRequest reply{replies / ("reply-" + NewNonce() + ".txt"), NewNonce()};
  if (!program.is_absolute() || !reply.file.is_absolute()) return Trial::NotStarted;
  detail::Child child;
  if (!child.Start(program, arguments, folder, reply)) return Trial::NotStarted;
  const auto end = std::chrono::steady_clock::now() + limit;
  std::error_code error;
  for (;;) {
    // Asked before reading the file, so a reply sent just before closing is not taken for a running game.
    const bool running = child.Running();
    if (fs::is_regular_file(fs::symlink_status(reply.file, error))) {
      std::string line;
      {
        std::ifstream in(reply.file, std::ios::binary);
        char buffer[256];
        in.read(buffer, sizeof(buffer));
        line.assign(buffer, size_t(in.gcount()));
      }
      fs::remove(reply.file, error);
      if (line == ReplyLine(version, reply.nonce)) return running && child.Running() ? Trial::Ready : Trial::Exited;
      child.End();
      return Trial::WrongReply;
    }
    if (!running) return Trial::Exited;
    if (std::chrono::steady_clock::now() >= end) {
      child.End();
      return Trial::TimedOut;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}
}  // namespace ht::update
