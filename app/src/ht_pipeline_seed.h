#pragma once
// The first run with Vulkan Native. The renderer keeps the shaders and pipelines a player met and prepares them at the
// next start (its "XNPS" file); the first time anywhere it skips what is not ready yet, or waits for it. The package
// brings the records of our own tests on the 11 tracks, and what the player's file lacks is added to it before the
// renderer opens it. They describe what to compile: the compiling is done here, by this computer's driver.
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>

namespace ht::pipeline_seed {

inline constexpr const char* kFile = "5841096A.pipelines";
inline constexpr size_t kHeader = 16;  // magic, version, size of a pipeline's state, 0

// The identity of the record at `at` (a shader: its type and hash, without the code; the others: everything), moving
// `at` past it. Empty at the end, and at a record cut short, where the renderer stops reading too.
inline std::string_view Next(std::string_view data, size_t& at, uint32_t state_size) {
  const size_t left = data.size() - at;
  if (!left) return {};
  size_t size = 0, key = 0;
  if (data[at] == 'S' && left >= 14) {
    uint32_t dwords;
    std::memcpy(&dwords, data.data() + at + 2, 4);
    key = 14;
    size = 14 + size_t(dwords) * 4;
  } else if (data[at] == 'T') {
    key = size = 18;
  } else if (data[at] == 'P') {
    key = size = 33 + size_t(state_size);
  }
  if (!size || left < size) return {};
  const auto record = data.substr(at, key);
  at += size;
  return record;
}

inline std::string Read(const std::filesystem::path& path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), {}};
}

// How many records the player's file gained; -1 if the two files are of different versions (nothing is changed).
inline int Merge(const std::filesystem::path& seed, const std::filesystem::path& mine) {
  const std::string from = Read(seed);
  if (from.size() < kHeader || std::string_view(from).substr(0, 4) != "XNPS") return 0;
  std::string own = Read(mine);
  if (own.size() < kHeader) own = from.substr(0, kHeader);
  if (own.compare(0, kHeader, from, 0, kHeader)) return -1;
  uint32_t state_size;
  std::memcpy(&state_size, from.data() + 8, 4);

  std::unordered_set<std::string_view> known;
  size_t end = kHeader;
  for (std::string_view record; !(record = Next(own, end, state_size)).empty();) known.insert(record);
  std::string added;
  int count = 0;
  size_t at = kHeader;
  for (size_t start = at; !Next(from, at, state_size).empty(); start = at) {
    size_t same = start;
    if (!known.insert(Next(from, same, state_size)).second) continue;
    added.append(from, start, at - start);
    ++count;
  }
  if (!count) return 0;
  std::filesystem::create_directories(mine.parent_path());
  auto temporary = mine;
  temporary += ".new";
  std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
  file.write(own.data(), std::streamsize(end));
  file.write(added.data(), std::streamsize(added.size()));
  file.close();
  std::error_code error;
  if (!file) {
    std::filesystem::remove(temporary, error);
    throw std::filesystem::filesystem_error("pipeline list", temporary, std::make_error_code(std::errc::io_error));
  }
  std::filesystem::rename(temporary, mine);
  return count;
}

}  // namespace ht::pipeline_seed
