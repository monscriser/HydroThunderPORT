#pragma once

#include <array>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string_view>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <algorithm>
#include <cstring>
#include <unistd.h>
#endif

namespace ht::update {
using Version = std::array<uint32_t, 3>;
using Digest = std::array<unsigned char, 32>;

inline std::optional<Version> ParseStable(std::string_view text) {
  if (text.starts_with('v')) text.remove_prefix(1);
  Version v{};
  for (size_t i = 0; i < v.size(); ++i) {
    const auto stop = text.find('.');
    if ((stop == text.npos) != (i == 2)) return {};
    const auto part = text.substr(0, stop);
    if (part.empty() || (part.size() > 1 && part.front() == '0')) return {};
    const auto end = part.data() + part.size();
    auto [ptr, ec] = std::from_chars(part.data(), end, v[i]);
    if (ptr != end || ec != std::errc{}) return {};
    if (i != 2) text.remove_prefix(stop + 1);
  }
  return v;
}

namespace detail {
struct Sha256 {
  Sha256() = default;
  Sha256(const Sha256&) = delete;
  Sha256& operator=(const Sha256&) = delete;
#ifdef _WIN32
  BCRYPT_ALG_HANDLE algorithm{};
  BCRYPT_HASH_HANDLE hash{};
  ~Sha256() {
    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
  }
  bool Open() {
    return BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
           BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
  }
  bool Add(unsigned char* bytes, unsigned count) {
    return BCryptHashData(hash, bytes, count, 0) >= 0;
  }
  bool Finish(Digest& result) {
    return BCryptFinishHash(hash, result.data(), result.size(), 0) >= 0;
  }
#else
  // Written out here (FIPS 180-4): the kernel's own (AF_ALG) is missing in some systems, among them recent CachyOS.
  bool Open() { return true; }
  bool Add(const unsigned char* bytes, unsigned count) {
    total += count;
    while (count) {
      if (!used && count >= 64) {
        Block(bytes);
        bytes += 64;
        count -= 64;
        continue;
      }
      const unsigned part = std::min(count, 64 - used);
      std::memcpy(buffer + used, bytes, part);
      used += part;
      bytes += part;
      count -= part;
      if (used == 64) {
        Block(buffer);
        used = 0;
      }
    }
    return true;
  }
  bool Finish(Digest& result) {
    const uint64_t bits = total * 8;
    buffer[used++] = 0x80;
    if (used > 56) {
      std::memset(buffer + used, 0, 64 - used);
      Block(buffer);
      used = 0;
    }
    std::memset(buffer + used, 0, 56 - used);
    for (int i = 0; i < 8; ++i) buffer[56 + i] = static_cast<unsigned char>(bits >> (56 - 8 * i));
    Block(buffer);
    for (size_t i = 0; i < result.size(); ++i) result[i] = static_cast<unsigned char>(state[i / 4] >> (24 - 8 * (i % 4)));
    return true;
  }

 private:
  static uint32_t Turn(uint32_t x, int n) { return x >> n | x << (32 - n); }
  void Block(const unsigned char* p) {
    static constexpr uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64], v[8];
    for (int i = 0; i < 16; ++i) w[i] = uint32_t(p[4 * i]) << 24 | uint32_t(p[4 * i + 1]) << 16 | uint32_t(p[4 * i + 2]) << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; ++i)
      w[i] = w[i - 16] + (Turn(w[i - 15], 7) ^ Turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] +
             (Turn(w[i - 2], 17) ^ Turn(w[i - 2], 19) ^ w[i - 2] >> 10);
    std::memcpy(v, state, sizeof(v));
    for (int i = 0; i < 64; ++i) {
      const uint32_t a = v[7] + (Turn(v[4], 6) ^ Turn(v[4], 11) ^ Turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
      const uint32_t b = (Turn(v[0], 2) ^ Turn(v[0], 13) ^ Turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
      std::memmove(v + 1, v, 28);
      v[4] += a;
      v[0] = a + b;
    }
    for (int i = 0; i < 8; ++i) state[i] += v[i];
  }
  uint32_t state[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  unsigned char buffer[64];
  unsigned used = 0;
  uint64_t total = 0;
#endif
};
}  // namespace detail

// The caller must authenticate the release metadata separately. Never use
// a filename from the release to choose the local staging path.
struct Candidate {
  std::string_view tag, target, sha256;
  uint64_t bytes;
  bool draft, prerelease;
};
enum class Check { Ready, InvalidVersion, NotNewer, Unstable, WrongTarget, BadMetadata,
                   NoSpace, InvalidFile, WrongSize, HashUnavailable, ReadError, Corrupt };

inline Check Verify(const Candidate& release, Version installed, std::string_view local_target,
                    const std::filesystem::path& staged, uint64_t available,
                    uint64_t unpacked, uint64_t rollback) {
  if (release.draft || release.prerelease) return Check::Unstable;
  const auto version = ParseStable(release.tag);
  if (!version) return Check::InvalidVersion;
  if (*version <= installed) return Check::NotNewer;
  if (local_target.empty() || release.target != local_target) return Check::WrongTarget;
  Digest expected{};
  if (!release.bytes || !unpacked || release.sha256.size() != 64) return Check::BadMetadata;
  for (size_t i = 0; i < expected.size(); ++i) {
    auto start = release.sha256.data() + i * 2;
    auto [end, ec] = std::from_chars(start, start + 2, expected[i], 16);
    if (ec != std::errc{} || end != start + 2) return Check::BadMetadata;
  }
  // Available space measured after staging, on the installation volume.
  if (unpacked > available || rollback > available - unpacked) return Check::NoSpace;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(staged, ec)) || ec)
    return Check::InvalidFile;
  if (std::filesystem::file_size(staged, ec) != release.bytes || ec) return Check::WrongSize;
  std::ifstream file(staged, std::ios::binary);
  if (!file) return Check::ReadError;
  detail::Sha256 hash;
  if (!hash.Open()) return Check::HashUnavailable;
  std::array<unsigned char, 65536> buffer;
  uint64_t left = release.bytes;
  while (left) {
    const unsigned n = left < buffer.size() ? static_cast<unsigned>(left) : buffer.size();
    if (!file.read(reinterpret_cast<char*>(buffer.data()), n)) return Check::ReadError;
    if (!hash.Add(buffer.data(), n)) return Check::HashUnavailable;
    left -= n;
  }
  if (file.peek() != std::char_traits<char>::eof() || file.bad()) return Check::ReadError;
  Digest actual{};
  if (!hash.Finish(actual)) return Check::HashUnavailable;
  return actual == expected ? Check::Ready : Check::Corrupt;
}
}  // namespace ht::update
