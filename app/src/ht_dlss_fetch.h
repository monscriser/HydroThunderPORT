#pragma once
// Optional NVIDIA DLSS runtime files (nvngx_dlss.dll, nvngx_dlssg.dll): downloaded straight from
// NVIDIA's official DLSS repository on GitHub only after the player accepts the NVIDIA RTX SDKs
// license. Stored under {data}/ngx (or SettingsDirectory()/ngx) so updates never erase them.
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>
#include <vector>

#include "ht_library_paths.h"
#include "ht_update_check.h"
#include "ht_update_fetch.h"

namespace ht::dlss {

struct FileSpec {
  const char* name;
  const char* url;
  uint64_t bytes;
  const char* sha256;
};

inline constexpr const char* kLicenseUrl = "https://github.com/NVIDIA/DLSS/blob/v310.9.16/LICENSE.txt";
inline constexpr FileSpec kFiles[] = {
    {"nvngx_dlss.dll",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll",
     58956912ull,
     "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"},
    {"nvngx_dlssg.dll",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlssg.dll",
     7506544ull,
     "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7"},
};

// Where downloaded NVIDIA DLLs live: inside {data}/ngx under RecompLauncher, or SettingsDirectory()/ngx otherwise.
inline std::filesystem::path InstallDir() {
  if (auto managed = ht::RecompLauncherData(); !managed.empty()) return managed / "ngx";
  return ht::SettingsDirectory() / "ngx";
}

// All places the game and launcher check for a DLSS DLL, in priority order.
inline std::vector<std::filesystem::path> SearchDirs(const std::filesystem::path& exe_dir) {
  std::vector<std::filesystem::path> dirs;
  auto add = [&](const std::filesystem::path& p) {
    if (!p.empty() && std::find(dirs.begin(), dirs.end(), p) == dirs.end()) dirs.push_back(p);
  };
  if (auto managed = ht::RecompLauncherData(); !managed.empty()) add(managed / "ngx");
  try { add(ht::SettingsDirectory() / "ngx"); } catch (...) {}
  if (!exe_dir.empty()) {
    add(exe_dir / "ngx");
    add(exe_dir);
  }
  return dirs;
}

inline std::filesystem::path FindLibrary(const char* name, const std::filesystem::path& exe_dir) {
  std::error_code ec;
  for (const auto& dir : SearchDirs(exe_dir)) {
    const auto p = dir / name;
    if (std::filesystem::is_regular_file(p, ec)) return p;
  }
  return {};
}

inline bool Installed(const std::filesystem::path& exe_dir = {}) {
  return !FindLibrary("nvngx_dlss.dll", exe_dir).empty() && !FindLibrary("nvngx_dlssg.dll", exe_dir).empty();
}

inline std::string FileSha256(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  ht::update::detail::Sha256 hash;
  if (!hash.Open()) return {};
  char buf[65536];
  while (in) {
    in.read(buf, sizeof(buf));
    const auto n = in.gcount();
    if (n > 0) hash.Add(reinterpret_cast<unsigned char*>(buf), size_t(n));
  }
  ht::update::Digest digest{};
  if (!hash.Finish(digest)) return {};
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out(64, '0');
  for (size_t i = 0; i < 32; ++i) {
    out[i * 2] = kHex[digest[i] >> 4];
    out[i * 2 + 1] = kHex[digest[i] & 0xF];
  }
  return out;
}

inline bool ValidFile(const std::filesystem::path& path, const FileSpec& spec) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return false;
  if (std::filesystem::file_size(path, ec) != spec.bytes) return false;
  return FileSha256(path) == spec.sha256;
}

// Downloads both DLLs into `target_dir` (default InstallDir()). `on_progress(fraction 0..1, label)` is optional.
// Throws std::runtime_error with a plain English message on failure.
inline void Download(const std::filesystem::path& target_dir,
                     const std::function<void(double, const std::string&)>& on_progress = {},
                     const std::atomic<bool>* stop = nullptr) {
#if !defined(_WIN32)
  (void)target_dir; (void)on_progress; (void)stop;
  throw std::runtime_error("NVIDIA DLSS is only available on Windows.");
#else
  std::error_code ec;
  std::filesystem::create_directories(target_dir, ec);
  if (ec) throw std::runtime_error("Could not create the ngx folder for NVIDIA DLSS.");

  const char* test_base = std::getenv("HT_TEST_DLSS_URL");
  const uint64_t grand_total = kFiles[0].bytes + kFiles[1].bytes;
  uint64_t done_before = 0;

  for (const auto& spec : kFiles) {
    if (stop && stop->load()) throw std::runtime_error("Download cancelled.");
    const auto dest = target_dir / spec.name;
    if (ValidFile(dest, spec)) {
      done_before += spec.bytes;
      if (on_progress) on_progress(double(done_before) / double(grand_total), std::string("Verified ") + spec.name);
      continue;
    }

    std::string url = spec.url;
    if (test_base && ht::update::LocalTest(test_base)) {
      url = std::string(test_base);
      if (!url.empty() && url.back() != '/') url += '/';
      url += spec.name;
    }

    const auto tmp = target_dir / (std::string(spec.name) + ".tmp");
    std::filesystem::remove(tmp, ec);
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error(std::string("Could not write ") + spec.name + " to disk.");

    ht::update::detail::Sha256 hash;
    if (!hash.Open()) {
      out.close();
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error("Could not initialize SHA-256 verification.");
    }

    uint64_t got = 0;
    char head[2] = {};
    uint64_t last_report = 0;
    if (on_progress) on_progress(double(done_before) / double(grand_total), std::string("Downloading ") + spec.name);

    bool ok = false;
    try {
      ok = ht::update::Fetch(url, [&](const char* data, size_t len) {
        if (stop && stop->load()) return false;
        if (got < 2) {
          for (size_t i = 0; i < len && got + i < 2; ++i) head[got + i] = data[i];
        }
        out.write(data, std::streamsize(len));
        if (!out) return false;
        hash.Add(reinterpret_cast<unsigned char*>(const_cast<char*>(data)), len);
        got += len;
        if (on_progress && (got - last_report >= 512 * 1024 || got >= spec.bytes)) {
          last_report = got;
          const double frac = std::min(1.0, double(done_before + got) / double(grand_total));
          on_progress(frac, std::string("Downloading ") + spec.name);
        }
        return true;
      });
    } catch (const std::exception&) {
      out.close();
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error(std::string("Could not download ") + spec.name + " from NVIDIA (check your internet connection).");
    }
    out.close();
    if (!ok) {
      std::filesystem::remove(tmp, ec);
      if (stop && stop->load()) throw std::runtime_error("Download cancelled.");
      throw std::runtime_error(std::string("Failed while writing ") + spec.name + ".");
    }
    if (got != spec.bytes || head[0] != 'M' || head[1] != 'Z') {
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error(std::string("Downloaded ") + spec.name + " has an unexpected size or format.");
    }
    ht::update::Digest digest{};
    if (!hash.Finish(digest)) {
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error("Could not finish SHA-256 verification.");
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex(64, '0');
    for (size_t i = 0; i < 32; ++i) {
      hex[i * 2] = kHex[digest[i] >> 4];
      hex[i * 2 + 1] = kHex[digest[i] & 0xF];
    }
    if (hex != spec.sha256) {
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error(std::string("Downloaded ") + spec.name + " failed integrity check (SHA-256 mismatch).");
    }
    std::filesystem::rename(tmp, dest, ec);
    if (ec) {
      std::filesystem::remove(dest, ec);
      ec.clear();
      std::filesystem::rename(tmp, dest, ec);
    }
    if (ec) {
      std::filesystem::remove(tmp, ec);
      throw std::runtime_error(std::string("Could not place ") + spec.name + " in the ngx folder.");
    }
    done_before += spec.bytes;
  }
  if (on_progress) on_progress(1.0, "NVIDIA DLSS ready");
#endif
}

inline void Remove(const std::filesystem::path& target_dir = InstallDir()) {
  std::error_code ec;
  for (const auto& spec : kFiles) std::filesystem::remove(target_dir / spec.name, ec);
}

}  // namespace ht::dlss
