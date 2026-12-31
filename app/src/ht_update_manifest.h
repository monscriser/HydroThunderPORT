#pragma once

// Authenticated update list. Text signed with Ed25519 (RFC 8032): nothing in it is used before the signature passes.
//
//   hydrothunder-update 1
//   version 2.1.0
//   file windows-x64 <bytes> <sha256>
//   file linux-x64 <bytes> <sha256>
//
// The public key is built into the program. The private key never belongs in the repository, in the program or on a server.
// The curve arithmetic follows TweetNaCl (Bernstein, Janssen, Lange and Schwabe, public domain). It only verifies, so it
// handles no secret and does not need to run in constant time.

#include <cstring>
#include <string>
#include <vector>

#include "ht_update_check.h"

namespace ht::update {
namespace ed25519 {
using Field = std::array<int64_t, 16>;
using Point = std::array<Field, 4>;

inline constexpr Field kZero{}, kOne{1};
inline constexpr Field kD{0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
                          0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203};
inline constexpr Field kD2{0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
                           0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406};
inline constexpr Field kX{0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
                          0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169};
inline constexpr Field kY{0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
                          0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666};
inline constexpr Field kI{0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
                          0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83};
// The order of the base point, little endian.
inline constexpr std::array<int64_t, 32> kOrder{0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7,
                                                0xa2, 0xde, 0xf9, 0xde, 0x14, 0,    0,    0,    0,    0,    0,
                                                0,    0,    0,    0,    0,    0,    0,    0,    0,    0x10};

inline void Carry(Field& o) {
  for (int i = 0; i < 16; ++i) {
    o[i] += int64_t(1) << 16;
    const int64_t c = o[i] >> 16;
    o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
    o[i] -= c * 65536;
  }
}
inline Field Add(const Field& a, const Field& b) {
  Field o;
  for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
  return o;
}
inline Field Sub(const Field& a, const Field& b) {
  Field o;
  for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
  return o;
}
inline Field Mul(const Field& a, const Field& b) {
  std::array<int64_t, 31> t{};
  for (int i = 0; i < 16; ++i)
    for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
  for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
  Field o;
  for (int i = 0; i < 16; ++i) o[i] = t[i];
  Carry(o);
  Carry(o);
  return o;
}
inline Digest Pack(const Field& n) {
  Field t = n;
  Carry(t);
  Carry(t);
  Carry(t);
  for (int j = 0; j < 2; ++j) {
    Field m{};
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; ++i) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    const bool below = (m[15] >> 16) & 1;
    m[14] &= 0xffff;
    if (!below) t = m;
  }
  Digest o{};
  for (int i = 0; i < 16; ++i) {
    o[2 * i] = static_cast<unsigned char>(t[i] & 0xff);
    o[2 * i + 1] = static_cast<unsigned char>((t[i] >> 8) & 0xff);
  }
  return o;
}
inline Field Unpack(const Digest& n) {
  Field o;
  for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + (int64_t(n[2 * i + 1]) << 8);
  o[15] &= 0x7fff;
  return o;
}
inline Field Invert(const Field& i) {
  Field c = i;
  for (int a = 253; a >= 0; --a) {
    c = Mul(c, c);
    if (a != 2 && a != 4) c = Mul(c, i);
  }
  return c;
}
inline Field Power2523(const Field& i) {
  Field c = i;
  for (int a = 250; a >= 0; --a) {
    c = Mul(c, c);
    if (a != 1) c = Mul(c, i);
  }
  return c;
}
inline void Accumulate(Point& p, const Point& q) {
  const Field a = Mul(Sub(p[1], p[0]), Sub(q[1], q[0]));
  const Field b = Mul(Add(p[0], p[1]), Add(q[0], q[1]));
  const Field c = Mul(Mul(p[3], q[3]), kD2);
  Field d = Mul(p[2], q[2]);
  d = Add(d, d);
  const Field e = Sub(b, a), f = Sub(d, c), g = Add(d, c), h = Add(b, a);
  p = {Mul(e, f), Mul(h, g), Mul(g, f), Mul(e, h)};
}
inline Point Scale(Point q, const unsigned char* scalar) {
  Point p{kZero, kOne, kOne, kZero};
  for (int i = 255; i >= 0; --i) {
    const bool bit = (scalar[i / 8] >> (i & 7)) & 1;
    if (bit) std::swap(p, q);
    Accumulate(q, p);
    Accumulate(p, Point(p));
    if (bit) std::swap(p, q);
  }
  return p;
}
inline Digest PackPoint(const Point& p) {
  const Field inverse = Invert(p[2]);
  Digest r = Pack(Mul(p[1], inverse));
  r[31] ^= static_cast<unsigned char>((Pack(Mul(p[0], inverse))[0] & 1) << 7);
  return r;
}
// The point with its X negated, as the check needs it.
inline bool UnpackNegative(Point& r, const Digest& key) {
  r[2] = kOne;
  r[1] = Unpack(key);
  Field num = Mul(r[1], r[1]);
  const Field den = Add(Mul(num, kD), r[2]);
  num = Sub(num, r[2]);
  const Field den2 = Mul(den, den), den4 = Mul(den2, den2), den6 = Mul(den4, den2);
  Field t = Mul(Mul(den6, num), den);
  t = Power2523(t);
  r[0] = Mul(Mul(Mul(Mul(t, num), den), den), den);
  Field check = Mul(Mul(r[0], r[0]), den);
  if (Pack(check) != Pack(num)) r[0] = Mul(r[0], kI);
  check = Mul(Mul(r[0], r[0]), den);
  if (Pack(check) != Pack(num)) return false;
  if ((Pack(r[0])[0] & 1) == (key[31] >> 7)) r[0] = Sub(kZero, r[0]);
  r[3] = Mul(r[0], r[1]);
  return true;
}

using Hash = std::array<unsigned char, 64>;
inline Hash Sha512(const std::vector<unsigned char>& message) {
  static constexpr uint64_t k[80] = {
      0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc, 0x3956c25bf348b538,
      0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118, 0xd807aa98a3030242, 0x12835b0145706fbe,
      0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2, 0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235,
      0xc19bf174cf692694, 0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
      0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5, 0x983e5152ee66dfab,
      0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4, 0xc6e00bf33da88fc2, 0xd5a79147930aa725,
      0x06ca6351e003826f, 0x142929670a0e6e70, 0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed,
      0x53380d139d95b3df, 0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
      0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30, 0xd192e819d6ef5218,
      0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8, 0x19a4c116b8d2d0c8, 0x1e376c085141ab53,
      0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8, 0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373,
      0x682e6ff3d6b2b8a3, 0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
      0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b, 0xca273eceea26619c,
      0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178, 0x06f067aa72176fba, 0x0a637dc5a2c898a6,
      0x113f9804bef90dae, 0x1b710b35131c471b, 0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc,
      0x431d67c49c100d4c, 0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817};
  uint64_t h[8] = {0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
                   0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179};
  auto data = message;
  data.push_back(0x80);
  while (data.size() % 128 != 112) data.push_back(0);
  data.resize(data.size() + 8);
  for (int i = 7; i >= 0; --i) data.push_back(static_cast<unsigned char>((uint64_t(message.size()) * 8) >> (8 * i)));
  const auto rotate = [](uint64_t x, int n) { return (x >> n) | (x << (64 - n)); };
  for (size_t at = 0; at < data.size(); at += 128) {
    uint64_t w[80];
    for (int i = 0; i < 16; ++i) {
      w[i] = 0;
      for (int b = 0; b < 8; ++b) w[i] = (w[i] << 8) | data[at + i * 8 + b];
    }
    for (int i = 16; i < 80; ++i)
      w[i] = w[i - 16] + (rotate(w[i - 15], 1) ^ rotate(w[i - 15], 8) ^ (w[i - 15] >> 7)) + w[i - 7] +
             (rotate(w[i - 2], 19) ^ rotate(w[i - 2], 61) ^ (w[i - 2] >> 6));
    uint64_t s[8];
    std::memcpy(s, h, sizeof(s));
    for (int i = 0; i < 80; ++i) {
      const uint64_t t1 = s[7] + (rotate(s[4], 14) ^ rotate(s[4], 18) ^ rotate(s[4], 41)) +
                          ((s[4] & s[5]) ^ (~s[4] & s[6])) + k[i] + w[i];
      const uint64_t t2 = (rotate(s[0], 28) ^ rotate(s[0], 34) ^ rotate(s[0], 39)) +
                          ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
      for (int j = 7; j > 0; --j) s[j] = s[j - 1];
      s[4] += t1;
      s[0] = t1 + t2;
    }
    for (int i = 0; i < 8; ++i) h[i] += s[i];
  }
  Hash out;
  for (int i = 0; i < 64; ++i) out[i] = static_cast<unsigned char>(h[i / 8] >> (56 - 8 * (i % 8)));
  return out;
}
inline Digest Reduce(const Hash& hash) {
  std::array<int64_t, 64> x;
  for (int i = 0; i < 64; ++i) x[i] = hash[i];
  for (int i = 63; i >= 32; --i) {
    int64_t carry = 0;
    int j = i - 32;
    for (; j < i - 12; ++j) {
      x[j] += carry - 16 * x[i] * kOrder[j - (i - 32)];
      carry = (x[j] + 128) >> 8;
      x[j] -= carry * 256;
    }
    x[j] += carry;
    x[i] = 0;
  }
  int64_t carry = 0;
  for (int j = 0; j < 32; ++j) {
    x[j] += carry - (x[31] >> 4) * kOrder[j];
    carry = x[j] >> 8;
    x[j] &= 255;
  }
  for (int j = 0; j < 32; ++j) x[j] -= carry * kOrder[j];
  Digest out;
  for (int i = 0; i < 32; ++i) {
    x[i + 1] += x[i] >> 8;
    out[i] = static_cast<unsigned char>(x[i] & 255);
  }
  return out;
}

inline bool Verify(const Digest& key, const Hash& signature, std::string_view message) {
  // Only the canonical S is accepted, so one message has one signature.
  for (int i = 31;; --i) {
    if (signature[32 + i] < kOrder[i]) break;
    if (signature[32 + i] > kOrder[i] || i == 0) return false;
  }
  Point negative;
  if (!UnpackNegative(negative, key)) return false;
  std::vector<unsigned char> data(signature.begin(), signature.begin() + 32);
  data.insert(data.end(), key.begin(), key.end());
  data.insert(data.end(), message.begin(), message.end());
  const Digest challenge = Reduce(Sha512(data));
  Point p = Scale(negative, challenge.data());
  Accumulate(p, Scale({kX, kY, kOne, Mul(kX, kY)}, signature.data() + 32));
  const Digest expected = PackPoint(p);
  return std::equal(expected.begin(), expected.end(), signature.begin());
}
}  // namespace ed25519

// Owns the text its candidates point into: keep it alive while they are in use.
class Manifest {
 public:
  // Nothing on a wrong signature, an unknown line or anything out of place. Never a partial list.
  static std::optional<Manifest> Open(std::string text, std::string_view signature_hex, const Digest& key) {
    if (key == Digest{} || text.empty() || text.size() > 65536) return {};
    while (!signature_hex.empty() && (signature_hex.back() == '\n' || signature_hex.back() == '\r'))
      signature_hex.remove_suffix(1);
    ed25519::Hash signature;
    if (signature_hex.size() != signature.size() * 2) return {};
    for (size_t i = 0; i < signature.size(); ++i) {
      const char* at = signature_hex.data() + i * 2;
      const auto [end, error] = std::from_chars(at, at + 2, signature[i], 16);
      if (error != std::errc{} || end != at + 2) return {};
    }
    if (!ed25519::Verify(key, signature, text)) return {};
    Manifest result;
    result.text_ = std::make_unique<std::string>(std::move(text));
    if (!result.Read()) return {};
    return result;
  }

  std::string_view version() const { return version_; }

  std::optional<Candidate> For(std::string_view target) const {
    for (const auto& file : files_)
      if (file.target == target) return file;
    return {};
  }

 private:
  bool Read() {
    std::string_view left = *text_;
    for (int line_number = 0; !left.empty(); ++line_number) {
      const auto stop = left.find('\n');
      if (stop == left.npos) return false;
      auto line = left.substr(0, stop);
      left.remove_prefix(stop + 1);
      if (line_number == 0) {
        if (line != "hydrothunder-update 1") return false;
        continue;
      }
      const auto word = [&line] {
        const auto space = line.find(' ');
        const auto result = line.substr(0, space);
        line.remove_prefix(space == line.npos ? line.size() : space + 1);
        return result;
      };
      const auto kind = word();
      if (line_number == 1) {
        version_ = word();
        if (kind != "version" || !ParseStable(version_) || version_.starts_with('v') || !line.empty()) return false;
        continue;
      }
      Candidate file{version_, word(), {}, 0, false, false};
      const auto bytes = word();
      file.sha256 = word();
      const auto [end, error] = std::from_chars(bytes.data(), bytes.data() + bytes.size(), file.bytes);
      if (kind != "file" || file.target.empty() || For(file.target) || bytes.empty() || error != std::errc{} ||
          end != bytes.data() + bytes.size() || !file.bytes || file.sha256.size() != 64 ||
          file.sha256.find_first_not_of("0123456789abcdef") != file.sha256.npos || !line.empty())
        return false;
      files_.push_back(file);
    }
    return !files_.empty();
  }

  std::unique_ptr<std::string> text_;
  std::string_view version_;
  std::vector<Candidate> files_;
};
}  // namespace ht::update
