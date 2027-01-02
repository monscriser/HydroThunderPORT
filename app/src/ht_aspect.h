#pragma once
// Screens that are not 16:9: the renderer fills them (Profile::widens_cameras) and the game is told the real ratio.
//   - Its own "how wide is the screen?" (AkD3d9GfxXbox360, made for the 4:3 TVs of the console) places the HUD at the edges.
//   - Its cameras see more to the sides on a wide screen, and more above and below on a tall one; never less than in 16:9.
//   - Its pages (menus, results) stay as they were drawn, 16:9, in the middle.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"
#include "ht_nxr_trace.h"

namespace ht::aspect {
inline float Read(uint8_t* base, uint32_t at) { const uint32_t bits = REX_LOAD_U32(at); float v; std::memcpy(&v, &bits, 4); return v; }
inline void Write(uint8_t* base, uint32_t at, double value) { const float v = float(value); uint32_t bits; std::memcpy(&bits, &v, 4); REX_STORE_U32(at, bits); }
// How much of the screen a 16:9 page takes from side to side and from top to bottom.
inline double Across() { return 1.0 / std::max(ht::AspectFactor(), 1.0); }
inline double Down() { return std::min(ht::AspectFactor(), 1.0); }
inline thread_local bool g_page = false, g_place = false, g_size = false;  // drawing a page; its matrix and its size of letters come next
// Moves what a matrix places on the screen (0 to 1): each axis times "by", plus "add".
inline void Move(uint8_t* base, uint32_t matrix, const double (&by)[2], const double (&add)[2]) {
  for (uint32_t axis = 0; axis < 2; ++axis)
    for (uint32_t row = 0; row < 4; ++row) {
      const uint32_t at = matrix + row * 16 + axis * 4;
      Write(base, at, Read(base, at) * by[axis] + (row == 3 ? add[axis] : 0.0));
    }
}
struct Kept {  // a matrix of the game's, put back as it was
  uint8_t* base;
  uint32_t matrix, words[16];
  Kept(uint8_t* b, uint32_t m) : base(b), matrix(m) { for (uint32_t i = 0; i < 16; ++i) words[i] = REX_LOAD_U32(matrix + i * 4); }
  ~Kept() { for (uint32_t i = 0; i < 16; ++i) REX_STORE_U32(matrix + i * 4, words[i]); }
};
}  // namespace ht::aspect

// "Width by height": (graphics, which target; 0 is the screen).
REX_EXTERN(rex_original_sub_82133F48);
REX_HOOK_RAW(sub_82133F48) {
  rex_original_sub_82133F48(ctx, base);
  ctx.f1.f64 = float(ctx.f1.f64 * ht::AspectFactor());
}

// "The lens of this camera": (camera, angle from side to side, width by height, near, far).
REX_EXTERN(rex_original_sub_8216AEB0);
REX_HOOK_RAW(sub_8216AEB0) {
  const double factor = ht::AspectFactor();
  const uint32_t from = uint32_t(ctx.lr);
  if (static const bool tell = std::getenv("HT_CAMERA_LOG"); tell) {
    static thread_local double far_before = 0;
    if (ctx.f4.f64 != far_before) REXLOG_INFO("[ht-camera] {:08X} from {:08X}: near {} far {}", ctx.r3.u32, from, ctx.f3.f64, far_before = ctx.f4.f64);
  }
  // The race's and the menus', when they are made; the others give a camera what it already has.
  if (factor != 1.0 && (from == 0x821FFB28 || from == 0x822548F8)) {
    if (factor > 1.0) ctx.f1.f64 = float(2.0 * std::atan(std::tan(ctx.f1.f64 * 0.5) * factor));
    ctx.f2.f64 = float(ctx.f2.f64 * factor);
  }
  rex_original_sub_8216AEB0(ctx, base);
}

// "Draw this page": it sets its matrix, the size of its letters, and draws what it has.
REX_EXTERN(rex_original_sub_822E9E50);
REX_HOOK_RAW(sub_822E9E50) {
  ht::aspect::g_page = ht::aspect::g_place = ht::aspect::g_size = ht::AspectFactor() != 1.0;
  rex_original_sub_822E9E50(ctx, base);
  ht::aspect::g_page = false;
}
// "One more matrix": (stack, matrix). A page goes from 0 to 1 over the screen.
REX_EXTERN(rex_original_sub_8213A028);
REX_HOOK_RAW(sub_8213A028) {
  if (!std::exchange(ht::aspect::g_place, false)) return rex_original_sub_8213A028(ctx, base);
  const ht::aspect::Kept kept(base, ctx.r4.u32);
  const double across = ht::aspect::Across(), down = ht::aspect::Down();
  ht::aspect::Move(base, kept.matrix, {across, down}, {(1.0 - across) * 0.5, (1.0 - down) * 0.5});
  rex_original_sub_8213A028(ctx, base);
}
// "Draw this picture of the page": where it is at +140 (left, top, width, height; 0 is the picture's own size).
// One that is the whole page covers the whole screen, cut and not stretched. The ribbon of the menus and the word under its
// logo go to the left edge, as tall as the screen.
REX_EXTERN(sub_82136770);  // "the matrix in use"
REX_EXTERN(rex_original_sub_822EB6E0);
REX_EXTERN(sub_822EB6E0);
REX_HOOK_RAW(sub_822EB6E0) {
  using namespace ht::aspect;
  const uint32_t picture = ctx.r3.u32;
  auto is = [&](float left, float top, float width, float height) {
    return Read(base, picture + 140) == left && Read(base, picture + 144) == top && Read(base, picture + 148) == width && Read(base, picture + 152) == height;
  };
  // The background of the tutorial is the 1280 x 720 corner of a 2048 x 1024 picture: what is beyond, black, was off a 16:9 screen.
  if (g_page && is(0, 0, 2048, 1024)) {
    const float across = Read(base, picture + 164), down = Read(base, picture + 168);  // how much of the picture (from 0 to 1)
    Write(base, picture + 148, 1280), Write(base, picture + 152, 720), Write(base, picture + 164, across * 0.625), Write(base, picture + 168, down * 0.703125);
    sub_822EB6E0(ctx, base);
    Write(base, picture + 148, 2048), Write(base, picture + 152, 1024), Write(base, picture + 164, across), Write(base, picture + 168, down);
    return;
  }
  const bool all = g_page && is(0, 0, 1280, 720), ribbon = g_page && (is(0, 0, 0, 0) || is(266, 163, 150, 27));
  if (!all && !ribbon) return rex_original_sub_822EB6E0(ctx, base);
  const auto r4 = ctx.r4;
  const auto lr = ctx.lr;
  ctx.r3.u64 = REX_LOAD_U32(0x82961810);
  sub_82136770(ctx, base);
  const Kept kept(base, ctx.r3.u32);
  const double by = 1.0 / (all ? std::min(Across(), Down()) : Down()), middle = (1.0 - by) * 0.5;
  Move(base, kept.matrix, {by, by}, {all ? middle : (Across() - 1.0) * 0.5 * by, middle});
  ctx.r3.u64 = picture, ctx.r4 = r4, ctx.lr = lr;
  rex_original_sub_822EB6E0(ctx, base);
}
// "One more size of letters": (stack, size).
REX_EXTERN(rex_original_sub_8213A100);
REX_HOOK_RAW(sub_8213A100) {
  if (std::exchange(ht::aspect::g_size, false)) ht::aspect::Write(base, ctx.r4.u32, ht::aspect::Read(base, ctx.r4.u32) * ht::aspect::Down());
  rex_original_sub_8213A100(ctx, base);
}
// "A text for this frame": (font, color, words, size, box as left, top, width, height from 0 to 1, how, shadow). A page
// keeps some beyond its right and bottom edges, where a 16:9 screen ends.
REX_EXTERN(rex_original_sub_821746C0);
REX_HOOK_RAW(sub_821746C0) {
  if (ht::aspect::g_page && (ht::aspect::Read(base, ctx.r8.u32) >= 1.0f || ht::aspect::Read(base, ctx.r8.u32 + 4) >= 1.0f)) return;
  rex_original_sub_821746C0(ctx, base);
}
// "Write this text": (font, what and how, the letters). How wide a letter is supposes a 16:9 screen.
REX_EXTERN(rex_original_sub_82174CF8);
REX_HOOK_RAW(sub_82174CF8) {
  const uint32_t width = ctx.r4.u32 + 40, kept = REX_LOAD_U32(width);
  ht::aspect::Write(base, width, ht::aspect::Read(base, width) / ht::AspectFactor());
  rex_original_sub_82174CF8(ctx, base);
  REX_STORE_U32(width, kept);
}
// "A color" here and "a picture" in ht_reworked.h: (graphics, ..., box as left, top, width, height). The bar of the menus
// waits right below a 16:9 screen, where a taller one would show it.
namespace ht::aspect {
inline bool Below(PPCContext& ctx, uint8_t* base, uint32_t box) {
  if (!g_page || Down() >= 1.0) return false;
  PPCContext in = ctx;
  in.r3.u64 = REX_LOAD_U32(0x82961810);
  sub_82136770(in, base);
  const double top = Read(base, in.r3.u32 + 52) + Read(base, in.r3.u32 + 20) * Read(base, box + 4);
  return top > (1.0 + Down()) * 0.5 - 0.005;
}
}  // namespace ht::aspect
REX_EXTERN(rex_original_sub_82136F50);
REX_HOOK_RAW(sub_82136F50) { if (!ht::aspect::Below(ctx, base, ctx.r6.u32)) rex_original_sub_82136F50(ctx, base); }
