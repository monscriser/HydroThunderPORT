#pragma once

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#endif
#include <stdexcept>
#include <string>
#include <string_view>

#include "ht_version.h"

namespace ht::diagnostic {
namespace fs = std::filesystem;

// Build from a fixed set of flags. Never include raw configuration, paths, logs or profiles.
// last_crash: the note of ht_crash_report.h, which follows the same rule.
template <typename Read>
std::string Report(Read read, const std::string& last_crash = {}) {
  std::string text = "HydroThunderPORT 2.0 internal\nbuild=" HT_BUILD_STAMP "\n";
#ifdef _WIN32
  text += "platform=Windows\n";
#else
  text += "platform=Linux\n";
#endif
  for (const char* name : {"fps_limit", "ht_output_width", "ht_internal_resolution",
                           "ht_antialiasing", "ht_upscale_mode", "vsync", "ht_show_fps",
                           "ht_shader_precompile", "native_x_renderer_frame_generation",
                           "native_x_renderer_antialiasing", "native_x_renderer_frame_generation_unsynced"}) {
    const std::string raw = read(name);
    std::string value = "unknown";
    unsigned number = 0;
    auto parsed = std::from_chars(raw.data(), raw.data() + raw.size(), number);
    if (parsed.ec == std::errc{} && parsed.ptr == raw.data() + raw.size() && number <= 32768)
      value = std::to_string(number);
    for (auto token : {"true", "false", "off", "double", "fsr_native", "msaa2", "msaa4",
                       "smaa", "fxaa", "xess_native", "dlss_native"})
      if (raw == token) value = token;
    text += std::string(name) + "=" + value + "\n";
  }
  if (!last_crash.empty()) text += "\nlast crash:\n" + last_crash;
  return text;
}

// One small uncompressed ZIP member. Fixed name, DOS epoch, no metadata or comments.
inline std::string Archive(std::string_view report) {
  if (report.size() > 65535) throw std::length_error("Unexpected diagnostic size");
  constexpr std::string_view name = "diagnostic.txt";
  uint32_t crc = 0xffffffffu;
  for (unsigned char byte : report) {
    crc ^= byte;
    for (int bit = 0; bit < 8; ++bit)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
  }
  std::string zip;
  auto word = [&](uint32_t v) { zip += char(v & 255); zip += char((v >> 8) & 255); };
  auto dword = [&](uint32_t v) { word(v); word(v >> 16); };
  auto fields = [&] {
    word(10); word(0); word(0); word(0); word(33);
    dword(~crc); dword(uint32_t(report.size())); dword(uint32_t(report.size()));
    word(uint32_t(name.size())); word(0);
  };
  dword(0x04034b50); fields(); zip += name; zip += report;
  auto offset = uint32_t(zip.size());
  dword(0x02014b50); word(20); fields();
  word(0); word(0); word(0); dword(0); dword(0); zip += name;
  auto size = uint32_t(zip.size()) - offset;
  dword(0x06054b50); word(0); word(0); word(1); word(1); dword(size); dword(offset); word(0);
  return zip;
}

inline void WriteNew(const fs::path& path, const std::string& bytes) {
#ifdef _WIN32
  auto* file = _wfopen(path.c_str(), L"wbx");
#else
  auto* file = std::fopen(path.c_str(), "wbx");
#endif
  if (!file) throw std::runtime_error("Cannot create diagnostic");
  bool complete = std::fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size();
  if (std::fclose(file) != 0 || !complete) throw std::runtime_error("Incomplete diagnostic");
}

inline std::string LastFolder(const fs::path& settings) {
  std::ifstream in(settings / "diagnostic-folder.txt", std::ios::binary);
  std::string folder;
  if (!std::getline(in, folder) || folder.empty() || folder.size() > 32768 ||
      folder.find(char(0)) != std::string::npos || !fs::u8path(folder).is_absolute()) return {};
  return folder;
}

inline void Remember(const fs::path& settings, const std::string& folder) {
  fs::create_directories(settings);
  const auto file = settings / "diagnostic-folder.txt";
  if (folder.find_first_of("\r\n") != std::string::npos)
    throw std::runtime_error("Unsupported folder");
  auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  auto temp = settings / ("diagnostic-folder-" + suffix + ".new");
  WriteNew(temp, folder + "\n");
#ifdef _WIN32
  if (!MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    throw std::runtime_error("Cannot save destination");
#else
  fs::rename(temp, file);
#endif
}
}  // namespace ht::diagnostic
