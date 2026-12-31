#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
namespace ht {
enum Source { kSourceGame, kSourceDlc, kSourceUpdate };
// Shared with the thread that imports. `total` is 0 while the size of the current step is unknown.
struct ImportControl {
  std::atomic<bool> cancel{false};
  std::atomic<uint64_t> done{0}, total{0};
};
bool ReadyForLaunch(const std::filesystem::path& root);
// Empty when the file or folder can be imported; otherwise the reason (a key of ht_error_text.h). Only reads.
std::string CheckSource(int source, const std::filesystem::path& path);
void PrepareContent(const std::filesystem::path& root,
                    const std::array<std::filesystem::path, 3>& sources,
                    const std::function<void(std::string)>& progress, ImportControl* control = nullptr);
}
