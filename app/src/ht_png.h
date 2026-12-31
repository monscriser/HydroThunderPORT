#pragma once
// Writes PNG files: the pictures of the paints and of the photo mode. RGB or RGBA, filtered by row, packed with fixed
// codes. In parts, so a big photo needs no second copy in memory.
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace ht::png {
using Out = std::function<bool(const uint8_t*, size_t)>;  // false: it could not be written
inline uint32_t Crc(uint32_t c, const uint8_t* p, size_t n) {
  static const auto table = [] { std::array<uint32_t, 256> t{}; for (uint32_t i = 0; i < 256; ++i) { uint32_t v = i; for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ v >> 1 : v >> 1; t[i] = v; } return t; }();
  c = ~c;
  while (n--) c = table[(c ^ *p++) & 255] ^ c >> 8;
  return ~c;
}
class Packer {  // zlib, one block with the fixed codes
 public:
  explicit Packer(std::vector<uint8_t>& out) : out_(out), head_(kHash, -1) { out_.push_back(0x78); out_.push_back(0x5E); Bits(1, 1); Bits(1, 2); }
  void Add(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n;) {  // the sum, in runs that cannot overflow
      const size_t stop = std::min(n, i + 5000);
      for (; i < stop; ++i) { a_ += p[i]; b_ += a_; }
      a_ %= 65521; b_ %= 65521;
    }
    data_.insert(data_.end(), p, p + n);
    Pack(false);
  }
  void Done() {
    Pack(true);
    Code(256);
    if (count_) Bits(0, 8 - count_ % 8 == 8 ? 0 : 8 - count_ % 8);
    for (int s : {8, 0}) out_.push_back(uint8_t(b_ >> s));
    for (int s : {8, 0}) out_.push_back(uint8_t(a_ >> s));
  }
 private:
  static constexpr int kHash = 1 << 15, kWindow = 32768, kLongest = 258;
  void Bits(uint32_t v, int n) { hold_ |= uint64_t(v) << count_; count_ += n; while (count_ >= 8) { out_.push_back(uint8_t(hold_)); hold_ >>= 8; count_ -= 8; } }
  void Turned(uint32_t v, int n) { uint32_t r = 0; for (int i = 0; i < n; ++i) r |= (v >> i & 1) << (n - 1 - i); Bits(r, n); }
  void Code(int s) { s < 144 ? Turned(uint32_t(0x30 + s), 8) : s < 256 ? Turned(uint32_t(0x190 + s - 144), 9) : s < 280 ? Turned(uint32_t(s - 256), 7) : Turned(uint32_t(0xC0 + s - 280), 8); }
  void Match(int length, int back) {
    static constexpr int kL[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static constexpr int kLx[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    int k = 28; while (kL[k] > length) --k;
    Code(257 + k); Bits(uint32_t(length - kL[k]), kLx[k]);
    int d = 0, extra = 0, base = 1;  // the distances: 1 2 3 4, then pairs that double
    for (;; ++d) { extra = d < 4 ? 0 : d / 2 - 1; if (back < base + (1 << extra)) break; base += 1 << extra; }
    Turned(uint32_t(d), 5); Bits(uint32_t(back - base), extra);
  }
  void Pack(bool last) {
    const size_t end = data_.size();
    while (at_ < end && (last || end - at_ > size_t(kLongest))) {
      int length = 0, back = 0;
      if (end - at_ >= 4) {
        uint32_t v; std::memcpy(&v, &data_[at_], 4);
        auto& head = head_[v * 2654435761u >> 17];
        const int64_t here = int64_t(gone_ + at_);
        if (head >= 0 && here - head <= kWindow - 300 && head >= int64_t(gone_)) {
          const size_t from = size_t(head) - gone_;
          const int most = int(std::min<size_t>(kLongest, end - at_));
          while (length < most && data_[from + length] == data_[at_ + length]) ++length;
          back = int(at_ - from);
        }
        head = here;
      }
      if (length >= 4) { Match(length, back); at_ += size_t(length); }
      else Code(data_[at_++]);
    }
    if (at_ > 4u * kWindow) { const size_t cut = at_ - kWindow; data_.erase(data_.begin(), data_.begin() + ptrdiff_t(cut)); gone_ += cut; at_ = kWindow; }
  }
  std::vector<uint8_t>& out_;
  std::vector<uint8_t> data_;
  std::vector<int64_t> head_;
  uint64_t gone_ = 0, hold_ = 0;
  size_t at_ = 0;
  int count_ = 0;
  uint32_t a_ = 1, b_ = 0;
};
// `row(y)`: the pixels of a line, RGBA. False when it could not be written.
inline bool Write(int width, int height, bool clear, const std::function<const uint8_t*(int)>& row, const Out& out) {
  if (width < 1 || height < 1) return false;
  const auto chunk = [&](const char* name, const std::vector<uint8_t>& data) {
    std::vector<uint8_t> h(8), t(4);
    for (int i = 0; i < 4; ++i) h[size_t(i)] = uint8_t(data.size() >> (24 - i * 8)), h[size_t(i + 4)] = uint8_t(name[i]);
    const uint32_t c = Crc(Crc(0, &h[4], 4), data.data(), data.size());
    for (int i = 0; i < 4; ++i) t[size_t(i)] = uint8_t(c >> (24 - i * 8));
    return out(h.data(), 8) && (data.empty() || out(data.data(), data.size())) && out(t.data(), 4);
  };
  std::vector<uint8_t> head(13);
  for (int i = 0; i < 4; ++i) head[size_t(i)] = uint8_t(width >> (24 - i * 8)), head[size_t(i + 4)] = uint8_t(height >> (24 - i * 8));
  head[8] = 8; head[9] = clear ? 6 : 2;
  if (!out(reinterpret_cast<const uint8_t*>("\x89PNG\r\n\x1a\n"), 8) || !chunk("IHDR", head)) return false;
  const size_t n = clear ? 4 : 3, bytes = size_t(width) * n;
  std::vector<uint8_t> now(bytes), before(bytes), line(bytes + 1), packed;
  Packer packer(packed);
  for (int y = 0; y < height; ++y) {
    const uint8_t* p = row(y);
    if (!p) return false;
    if (clear) std::memcpy(now.data(), p, bytes); else for (int x = 0; x < width; ++x) std::memcpy(&now[size_t(x) * 3], p + size_t(x) * 4, 3);
    // The filter of the smallest sum among the plain ones: left, up, their average.
    uint64_t least = ~0ull;
    int best = 1;
    for (int f = 1; f <= 3; ++f) {
      uint64_t sum = 0;
      for (size_t i = 0; i < bytes; i += 3) { const int l = i >= n ? now[i - n] : 0, u = before[i]; sum += uint64_t(std::abs(int(int8_t(now[i] - (f == 1 ? l : f == 2 ? u : (l + u) / 2))))); }
      if (sum < least) least = sum, best = f;
    }
    line[0] = uint8_t(best);
    for (size_t i = 0; i < bytes; ++i) { const int l = i >= n ? now[i - n] : 0, u = before[i]; line[i + 1] = uint8_t(now[i] - (best == 1 ? l : best == 2 ? u : (l + u) / 2)); }
    packer.Add(line.data(), line.size());
    if (packed.size() > 1u << 20) { if (!chunk("IDAT", packed)) return false; packed.clear(); }
    now.swap(before);
  }
  packer.Done();
  return chunk("IDAT", packed) && chunk("IEND", {});
}
}  // namespace ht::png
