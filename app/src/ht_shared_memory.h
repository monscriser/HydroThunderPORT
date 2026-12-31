// The memory of the game is a file of /dev/shm in Linux (xmemory.cpp), and the host leaves by _Exit, without the
// destructor that takes its name away: every session kept some 500 MB of RAM until the next restart of the machine.
#pragma once
#if defined(__linux__)
#include <filesystem>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <rex/logging.h>

namespace ht {
// Takes the names away once the memory is open: who has it open keeps it, and the system frees it when the last one
// leaves, however it leaves. So the names left by earlier versions can go too, even with another game running.
inline void ReleaseMemoryNames() {
  std::error_code ec;
  int count = 0;
  for (std::filesystem::directory_iterator it("/dev/shm", ec), end; !ec && it != end; it.increment(ec)) {
    const auto name = it->path().filename().string();
    struct stat info{};
    if (!name.starts_with("xenia_memory_") || lstat(it->path().c_str(), &info) || !S_ISREG(info.st_mode) || info.st_uid != geteuid()) continue;
    count += shm_unlink(("/" + name).c_str()) == 0;
  }
  REXLOG_INFO("[ht-memory] {} names of shared memory released", count);
}
}  // namespace ht
#else
namespace ht { inline void ReleaseMemoryNames() {} }
#endif
