// UFC3MONS (D144): the resolve write-back's store into guest memory, row by row.
//
// A row of host texels is converted to guest texels (packed to 16 bits for 4:4:4:4 / 5:6:5 / 1:5:5:5), byte swapped
// in bulk by the copy's endianness, and stored: linear rows with one copy, tiled rows in runs of 16 bytes. In the
// Xenos 2D tiling the low 4 bits of a texel's offset are its x bits inside the 16-byte group (x & 7 shifted by the
// texel size, before the bit mix, which keeps bits 0-5), so an aligned group of 16 / texel_bytes texels (at most 8) is contiguous.
// The rest of a row (unaligned ends, texels near the end of the address space) goes texel by texel as before.
// Rows are independent, so large rectangles are split across threads.
#pragma once

#include <rex/graphics/pipeline/texture/util.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

namespace nxr_resolve_store {

struct Layout {
  uint8_t* guest = nullptr;  // guest physical memory, address 0
  uint32_t base = 0;         // destination physical address
  uint32_t pitch = 0;        // texels
  bool tiled = false;
  uint32_t texel_bytes = 0;  // guest bytes per texel: 1, 2, 4, 8 or 16
  uint32_t endian = 0;       // RB_COPY_DEST_INFO bits 0-2
  // 4:4:4:4 / 5:6:5 / 1:5:5:5 from 8-bit RGBA host texels (texel_bytes 2, host 4); 0 = copy host texels as they are.
  uint16_t (*pack16)(const uint8_t* t, uint32_t format) = nullptr;
  uint32_t format = 0;
};

constexpr uint32_t kAddressLimit = 0x20000000u - 16;

inline void SwapRow(uint8_t* row, size_t bytes, uint32_t texel_bytes, uint32_t endian) {
  switch (endian) {
    case 1:  // 8in16
      if (texel_bytes < 2) return;
      for (size_t i = 0; i + 1 < bytes; i += 2) std::swap(row[i], row[i + 1]);
      return;
    case 2:  // 8in32
      if (texel_bytes < 4) return;
      for (size_t i = 0; i + 3 < bytes; i += 4) {
        uint32_t v;
        std::memcpy(&v, row + i, 4);
        v = __builtin_bswap32(v);
        std::memcpy(row + i, &v, 4);
      }
      return;
    case 3:  // 16in32
      if (texel_bytes < 4) return;
      for (size_t i = 0; i + 3 < bytes; i += 4) {
        uint32_t v;
        std::memcpy(&v, row + i, 4);
        v = (v >> 16) | (v << 16);
        std::memcpy(row + i, &v, 4);
      }
      return;
    case 4:  // 8in64
      if (texel_bytes < 8) return;
      for (size_t i = 0; i + 7 < bytes; i += 8) {
        uint64_t v;
        std::memcpy(&v, row + i, 8);
        v = __builtin_bswap64(v);
        std::memcpy(row + i, &v, 8);
      }
      return;
    default:
      return;
  }
}

// Rows [y0, y1) of the rectangle at (x, y) of the destination, `width` texels wide; host row r at
// host + r * host_stride, host_bytes per texel.
inline void StoreRows(const Layout& l, int32_t x, int32_t y, uint32_t width, const uint8_t* host, size_t host_stride,
                      uint32_t host_bytes, uint32_t y0, uint32_t y1) {
  const uint32_t tb = l.texel_bytes;
  const uint32_t bpb_log2 = uint32_t(__builtin_ctz(tb));
  // Texels per contiguous run when tiled: 16 bytes, and at most the 8 of x & 7.
  const uint32_t group = tb >= 16 ? 1 : std::min<uint32_t>(16 / tb, 8);
  std::vector<uint8_t> row(size_t(width) * tb);
  for (uint32_t r = y0; r < y1; ++r) {
    const uint8_t* src = host + size_t(r) * host_stride;
    if (l.pack16) {
      for (uint32_t i = 0; i < width; ++i) {
        uint16_t v = l.pack16(src + size_t(i) * host_bytes, l.format);
        std::memcpy(row.data() + size_t(i) * 2, &v, 2);
      }
    } else if (host_bytes == tb) {
      std::memcpy(row.data(), src, row.size());
    } else {
      for (uint32_t i = 0; i < width; ++i) std::memcpy(row.data() + size_t(i) * tb, src + size_t(i) * host_bytes, tb);
    }
    SwapRow(row.data(), row.size(), tb, l.endian);
    const int32_t gy = y + int32_t(r);
    auto offset_of = [&](int32_t gx) {
      return l.tiled ? uint32_t(rex::graphics::texture_util::GetTiledOffset2D(gx, gy, l.pitch, bpb_log2))
                     : (uint32_t(gy) * l.pitch + uint32_t(gx)) * tb;
    };
    auto store_one = [&](uint32_t i) {
      uint32_t address = l.base + offset_of(x + int32_t(i));
      if (address >= kAddressLimit) return;
      std::memcpy(l.guest + address, row.data() + size_t(i) * tb, tb);
    };
    if (!l.tiled) {
      uint32_t address = l.base + offset_of(x);
      if (uint64_t(address) + row.size() <= kAddressLimit) {
        std::memcpy(l.guest + address, row.data(), row.size());
      } else {
        for (uint32_t i = 0; i < width; ++i) store_one(i);
      }
      continue;
    }
    uint32_t i = 0;
    // Head: up to the first group boundary of the destination x.
    while (i < width && (uint32_t(x + int32_t(i)) % group) != 0) store_one(i++);
    for (; i + group <= width; i += group) {
      uint32_t address = l.base + offset_of(x + int32_t(i));
      if (uint64_t(address) + 16 > kAddressLimit) {
        for (uint32_t k = 0; k < group; ++k) store_one(i + k);
        continue;
      }
      std::memcpy(l.guest + address, row.data() + size_t(i) * tb, size_t(group) * tb);
    }
    while (i < width) store_one(i++);
  }
}

inline void Store(const Layout& l, int32_t x, int32_t y, uint32_t width, uint32_t height, const uint8_t* host,
                  size_t host_stride, uint32_t host_bytes) {
  const uint64_t texels = uint64_t(width) * height;
  uint32_t threads = 1;
  if (texels >= 128 * 1024) {
    threads = std::clamp<uint32_t>(std::thread::hardware_concurrency() / 2, 1, 4);
  }
  if (threads <= 1 || height < threads * 8) {
    StoreRows(l, x, y, width, host, host_stride, host_bytes, 0, height);
    return;
  }
  std::vector<std::thread> pool;
  const uint32_t step = (height + threads - 1) / threads;
  for (uint32_t t = 1; t < threads; ++t) {
    uint32_t y0 = t * step, y1 = std::min(height, y0 + step);
    if (y0 >= y1) break;
    pool.emplace_back([=, &l] { StoreRows(l, x, y, width, host, host_stride, host_bytes, y0, y1); });
  }
  StoreRows(l, x, y, width, host, host_stride, host_bytes, 0, std::min(height, step));
  for (auto& t : pool) t.join();
}

}  // namespace nxr_resolve_store
