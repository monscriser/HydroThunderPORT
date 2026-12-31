// Launcher view (E09). See ht_launcher_view.h.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "ht_launcher_view.h"
#include "ht_touch_scroll.h"
#include <imgui_internal.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace ht::launcher_view {
namespace {

using theme::PushSize;
inline ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
inline ImU32 WithAlpha(ImU32 c, float alpha) {
  const int a = int(float((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(alpha, 0.f, 1.f));
  return (c & ~IM_COL32_A_MASK) | (ImU32(a) << IM_COL32_A_SHIFT);
}
inline float Hash(float x) {
  const float s = std::sin(x * 12.9898f) * 43758.5453f;
  return s - std::floor(s);
}
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline ImU32 Mix(ImU32 a, ImU32 b, float t) {
  auto ch = [&](int shift) {
    return int(Lerp(float((a >> shift) & 0xFF), float((b >> shift) & 0xFF), t));
  };
  return IM_COL32(ch(IM_COL32_R_SHIFT), ch(IM_COL32_G_SHIFT), ch(IM_COL32_B_SHIFT), ch(IM_COL32_A_SHIFT));
}
// Slanted button outline (the right and left edges lean, like a race-boat bow).
void Slant(ImVec2 out[4], ImVec2 a, ImVec2 b, float skew) {
  out[0] = ImVec2(a.x + skew, a.y);
  out[1] = ImVec2(b.x, a.y);
  out[2] = ImVec2(b.x - skew, b.y);
  out[3] = ImVec2(a.x, b.y);
}
// Filled slanted shape with a smooth top-to-bottom gradient.
void FillSlant(ImDrawList* d, const ImVec2 poly[4], ImU32 top, ImU32 bottom) {
  const int first = d->VtxBuffer.Size;
  d->AddConvexPolyFilled(poly, 4, IM_COL32_WHITE);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(d, first, d->VtxBuffer.Size, poly[0], ImVec2(poly[0].x, poly[2].y), top, bottom);
}
std::string Elide(const std::string& text, float max_w) {
  if (ImGui::CalcTextSize(text.c_str()).x <= max_w) return text;
  std::string shown = text;
  while (shown.size() > 1) {
    do shown.pop_back();
    while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80);
    if (ImGui::CalcTextSize((shown + "...").c_str()).x <= max_w) break;
  }
  return shown + "...";
}

}  // namespace

// ---- Icons ------------------------------------------------------------------------------------
void DrawIcon(ImDrawList* d, Icon icon, ImVec2 c, float r, ImU32 col) {
  const float t = std::max(1.3f, r * .16f);
  switch (icon) {
    case Icon::Home: {
      ImVec2 roof[3] = {ImVec2(c.x - r, c.y - r * .02f), ImVec2(c.x, c.y - r * .95f), ImVec2(c.x + r, c.y - r * .02f)};
      d->AddPolyline(roof, 3, col, ImDrawFlags_None, t);
      d->AddRect(ImVec2(c.x - r * .66f, c.y - r * .3f), ImVec2(c.x + r * .66f, c.y + r * .9f), col, r * .08f, 0, t);
      d->AddRectFilled(ImVec2(c.x - r * .2f, c.y + r * .28f), ImVec2(c.x + r * .2f, c.y + r * .9f), col);
      break;
    }
    case Icon::Graphics:
    case Icon::Monitor:
      d->AddRect(ImVec2(c.x - r, c.y - r * .78f), ImVec2(c.x + r, c.y + r * .45f), col, r * .15f, 0, t);
      d->AddLine(ImVec2(c.x, c.y + r * .45f), ImVec2(c.x, c.y + r * .85f), col, t);
      d->AddLine(ImVec2(c.x - r * .5f, c.y + r * .88f), ImVec2(c.x + r * .5f, c.y + r * .88f), col, t);
      break;
    case Icon::Performance: {  // gauge
      d->PathArcTo(c, r * .95f, 2.4f, 6.88f);
      d->PathStroke(col, ImDrawFlags_None, t);
      d->AddLine(c, ImVec2(c.x + r * .5f, c.y - r * .5f), col, t);
      d->AddCircleFilled(c, r * .14f, col);
      break;
    }
    case Icon::Controls:
      d->AddRect(ImVec2(c.x - r, c.y - r * .55f), ImVec2(c.x + r, c.y + r * .62f), col, r * .5f, 0, t);
      d->AddLine(ImVec2(c.x - r * .66f, c.y + r * .03f), ImVec2(c.x - r * .2f, c.y + r * .03f), col, t);
      d->AddLine(ImVec2(c.x - r * .43f, c.y - r * .2f), ImVec2(c.x - r * .43f, c.y + r * .26f), col, t);
      d->AddCircleFilled(ImVec2(c.x + r * .3f, c.y + r * .15f), r * .12f, col);
      d->AddCircleFilled(ImVec2(c.x + r * .56f, c.y - r * .1f), r * .12f, col);
      break;
    case Icon::Trophy: {
      ImVec2 cup[4] = {ImVec2(c.x - r * .6f, c.y - r * .85f), ImVec2(c.x + r * .6f, c.y - r * .85f),
                       ImVec2(c.x + r * .5f, c.y + r * .05f), ImVec2(c.x - r * .5f, c.y + r * .05f)};
      d->AddPolyline(cup, 4, col, ImDrawFlags_Closed, t);
      d->AddLine(ImVec2(c.x, c.y + r * .05f), ImVec2(c.x, c.y + r * .6f), col, t);
      d->AddLine(ImVec2(c.x - r * .45f, c.y + r * .88f), ImVec2(c.x + r * .45f, c.y + r * .88f), col, t);
      d->AddCircle(ImVec2(c.x - r * .78f, c.y - r * .5f), r * .26f, col, 12, t);
      d->AddCircle(ImVec2(c.x + r * .78f, c.y - r * .5f), r * .26f, col, 12, t);
      break;
    }
    case Icon::Mods: {  // stacked layers
      for (int i = 0; i < 3; ++i) {
        const float y = c.y + r * (.55f - .5f * float(i));
        ImVec2 diamond[4] = {ImVec2(c.x, y - r * .4f), ImVec2(c.x + r, y), ImVec2(c.x, y + r * .4f), ImVec2(c.x - r, y)};
        if (i == 2) d->AddPolyline(diamond, 4, col, ImDrawFlags_Closed, t);
        else {
          d->AddLine(diamond[3], diamond[2], col, t);
          d->AddLine(diamond[2], diamond[1], col, t);
        }
      }
      break;
    }
    case Icon::Settings: {
      d->AddCircle(c, r * .38f, col, 16, t);
      for (int i = 0; i < 8; ++i) {
        const float a = float(i) * 0.7853982f;
        d->AddLine(ImVec2(c.x + std::cos(a) * r * .62f, c.y + std::sin(a) * r * .62f),
                   ImVec2(c.x + std::cos(a) * r * .96f, c.y + std::sin(a) * r * .96f), col, t * 1.7f);
      }
      d->AddCircle(c, r * .66f, col, 24, t);
      break;
    }
    case Icon::Diagnostics: {  // pulse line
      ImVec2 pts[7] = {ImVec2(c.x - r, c.y), ImVec2(c.x - r * .45f, c.y), ImVec2(c.x - r * .25f, c.y - r * .75f),
                       ImVec2(c.x + r * .05f, c.y + r * .8f), ImVec2(c.x + r * .27f, c.y), ImVec2(c.x + r * .45f, c.y),
                       ImVec2(c.x + r, c.y)};
      d->AddPolyline(pts, 7, col, ImDrawFlags_None, t);
      break;
    }
    case Icon::Play: {
      ImVec2 tri[3] = {ImVec2(c.x - r * .6f, c.y - r * .85f), ImVec2(c.x + r * .9f, c.y), ImVec2(c.x - r * .6f, c.y + r * .85f)};
      d->AddConvexPolyFilled(tri, 3, col);
      break;
    }
    case Icon::Pause:
      d->AddRectFilled(ImVec2(c.x - r * .6f, c.y - r * .8f), ImVec2(c.x - r * .18f, c.y + r * .8f), col, r * .08f);
      d->AddRectFilled(ImVec2(c.x + r * .18f, c.y - r * .8f), ImVec2(c.x + r * .6f, c.y + r * .8f), col, r * .08f);
      break;
    case Icon::Sound: {
      ImVec2 box[4] = {ImVec2(c.x - r * .9f, c.y - r * .3f), ImVec2(c.x - r * .5f, c.y - r * .3f),
                       ImVec2(c.x - r * .5f, c.y + r * .3f), ImVec2(c.x - r * .9f, c.y + r * .3f)};
      ImVec2 horn[4] = {ImVec2(c.x - r * .5f, c.y - r * .3f), ImVec2(c.x, c.y - r * .8f), ImVec2(c.x, c.y + r * .8f),
                        ImVec2(c.x - r * .5f, c.y + r * .3f)};
      d->AddConvexPolyFilled(box, 4, col);
      d->AddConvexPolyFilled(horn, 4, col);
      for (const float wave : {.45f, .85f}) {
        d->PathArcTo(ImVec2(c.x + r * .1f, c.y), r * wave, -.8f, .8f);
        d->PathStroke(col, ImDrawFlags_None, t);
      }
      break;
    }
    case Icon::Backend: {  // two stacked chevrons
      for (int i = 0; i < 2; ++i) {
        const float y = c.y + r * (.3f - .6f * float(i));
        ImVec2 v[3] = {ImVec2(c.x - r * .9f, y), ImVec2(c.x, y + r * .5f), ImVec2(c.x + r * .9f, y)};
        d->AddPolyline(v, 3, col, ImDrawFlags_None, t);
      }
      d->AddLine(ImVec2(c.x - r * .9f, c.y - r * .9f), ImVec2(c.x + r * .9f, c.y - r * .9f), col, t);
      break;
    }
    case Icon::Gpu:
      d->AddRect(ImVec2(c.x - r * .75f, c.y - r * .55f), ImVec2(c.x + r * .75f, c.y + r * .55f), col, r * .12f, 0, t);
      d->AddCircle(ImVec2(c.x - r * .2f, c.y), r * .28f, col, 14, t);
      for (int i = -1; i <= 1; ++i) {
        const float x = c.x + r * .5f * float(i);
        d->AddLine(ImVec2(x, c.y - r * .55f), ImVec2(x, c.y - r * .95f), col, t);
        d->AddLine(ImVec2(x, c.y + r * .55f), ImVec2(x, c.y + r * .95f), col, t);
      }
      break;
    case Icon::Edit: {  // pencil
      const ImVec2 tip(c.x - r * .85f, c.y + r * .85f);
      d->AddTriangleFilled(tip, ImVec2(c.x - r * .62f, c.y + r * .12f), ImVec2(c.x - r * .12f, c.y + r * .62f), col);
      d->AddLine(ImVec2(c.x - r * .22f, c.y + r * .22f), ImVec2(c.x + r * .38f, c.y - r * .38f), col, r * .62f);
      d->AddLine(ImVec2(c.x + r * .52f, c.y - r * .52f), ImVec2(c.x + r * .72f, c.y - r * .72f), col, r * .62f);
      break;
    }
    case Icon::News: {
      ImVec2 pts[10];
      for (int i = 0; i < 10; ++i) {
        const float a = -1.5707963f + float(i) * 0.6283185f, rad = (i & 1) ? r * .44f : r;
        pts[i] = ImVec2(c.x + std::cos(a) * rad, c.y + std::sin(a) * rad + r * .06f);
      }
      d->AddPolyline(pts, 10, col, ImDrawFlags_Closed, t);
      break;
    }
  }
}

// ---- Scene --------------------------------------------------------------------------------
bool WindowActive() {
  bool active = true;
  int count = 0;
  if (SDL_Window** windows = SDL_GetWindows(&count)) {
    if (count > 0) {
      const SDL_WindowFlags flags = SDL_GetWindowFlags(windows[0]);
      active = !(flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)) && (flags & SDL_WINDOW_INPUT_FOCUS);
    }
    SDL_free(windows);
  }
  return active;
}

void Backdrop::Advance(bool animate, float dt, bool covered) {
  dt = std::clamp(dt, 0.f, 0.1f);
  if (animate) time_ += dt;
  const float to = covered ? 1.f : 0.f;
  if (rise_ < 0 || !animate) rise_ = to;  // the first page, or a still background: no movement
  else rise_ = to > rise_ ? std::min(to, rise_ + dt / 0.30f) : std::max(to, rise_ - dt / 0.30f);
}

// The water over the scene: darker as it goes down, with a slow swell on its edge.
void Backdrop::Water(ImDrawList* d, ImVec2 a, ImVec2 b, float top, float scale) const {
  const float w = b.x - a.x, depth[4] = {0, 70 * scale, 240 * scale, std::max(241 * scale, b.y - top)};
  const ImU32 colour[4] = {Rgba(10, 67, 115), Rgba(7, 48, 85), Rgba(5, 32, 56), Rgba(3, 20, 37)};
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  constexpr int kSteps = 160;
  d->PrimReserve(kSteps * 3 * 6, (kSteps + 1) * 4);
  const unsigned base = d->_VtxCurrentIdx;
  for (int i = 0; i <= kSteps; ++i) {
    const float x = a.x + w * float(i) / kSteps, p = (x - a.x) / (133 * scale) * 6.2831853f, q = p * 1.89f;
    const float wave = (3.4f * std::sin(p + time_ * 1.3f) + 1.7f * std::sin(q - time_ * 0.9f)) * scale;
    for (int k = 0; k < 4; ++k) d->PrimWriteVtx(ImVec2(x, top + depth[k] + (k ? 0 : wave)), white, colour[k]);
  }
  for (int i = 0; i < kSteps; ++i)
    for (int k = 0; k < 3; ++k) {
      const unsigned q = base + unsigned(i * 4 + k);
      for (const unsigned v : {q, q + 4, q + 5, q, q + 5, q + 1}) d->PrimWriteIdx(ImDrawIdx(v));
    }
}

namespace {
// Places in the picture, as fractions of its size.
constexpr float kArtAspect = 16.f / 9.f, kArtHorizon = 0.4870f;
struct Fall { float u0, v0, u1, v1; };
constexpr Fall kFalls[] = {{0.232f, 0.222f, 0.288f, 0.484f}, {0.304f, 0.258f, 0.344f, 0.484f}};

// A grid of the picture whose texture coordinates and color come from `at(u, v, uv, alpha)`.
template <class F>
void Mesh(ImDrawList* d, int cols, int rows, F&& at) {
  d->PrimReserve(cols * rows * 6, (cols + 1) * (rows + 1));
  const unsigned base = d->_VtxCurrentIdx;
  for (int j = 0; j <= rows; ++j)
    for (int i = 0; i <= cols; ++i) {
      ImVec2 pos, uv;
      ImU32 col;
      at(float(i) / float(cols), float(j) / float(rows), pos, uv, col);
      d->PrimWriteVtx(pos, uv, col);
    }
  for (int j = 0; j < rows; ++j)
    for (int i = 0; i < cols; ++i) {
      const unsigned q = base + unsigned(j * (cols + 1) + i), n = q + unsigned(cols + 1);
      d->PrimWriteIdx(ImDrawIdx(q)); d->PrimWriteIdx(ImDrawIdx(q + 1)); d->PrimWriteIdx(ImDrawIdx(n + 1));
      d->PrimWriteIdx(ImDrawIdx(q)); d->PrimWriteIdx(ImDrawIdx(n + 1)); d->PrimWriteIdx(ImDrawIdx(n));
    }
}
}  // namespace

void Backdrop::Draw(ImDrawList* d, ImVec2 a, ImVec2 b, ImTextureID tex, bool moving, float scale) const {
  const float w = b.x - a.x, h = b.y - a.y, t = time_;
  const float rise = std::max(0.f, rise_), eased = 1.f - (1.f - rise) * (1.f - rise) * (1.f - rise);
  const float water = Lerp(b.y + 12 * scale, a.y + 77 * scale, eased);  // its edge
  if (rise > 0) moving = moving && rise < 1;  // nothing that moves is left in sight
  if (!tex || w <= 0 || h <= 0) {
    const ImU32 top = Rgba(2, 14, 32), low = Rgba(4, 44, 82), near_ = Rgba(0, 24, 44);
    const float mid = a.y + h * kArtHorizon;
    d->AddRectFilledMultiColor(a, ImVec2(b.x, mid), top, top, low, low);
    d->AddRectFilledMultiColor(ImVec2(a.x, mid), b, low, low, near_, near_);
    if (rise > 0) Water(d, a, b, water, scale);
    return;
  }
  // Cover: the whole window, cropping what does not fit (sides when narrow, top and bottom when wide).
  ImVec2 size(std::max(w, h * kArtAspect), 0);
  size.y = size.x / kArtAspect;
  const ImVec2 p0(a.x - (size.x - w), a.y);
  const auto at = [&](float u, float v) { return ImVec2(p0.x + u * size.x, p0.y + v * size.y); };
  d->PushClipRect(a, b, true);
  d->AddImage(tex, p0, ImVec2(p0.x + size.x, p0.y + size.y));
  if (moving) {
    d->PushTexture(tex);
    // Sea, twice: each copy of the water is bent by its own swell, so the crests cross and the light on
    // them runs. Rows get closer towards the horizon, where the bend ends so the coast stays still.
    for (int layer = 0; layer < 2; ++layer) {
      const float dir = layer ? -1.f : 1.f;
      Mesh(d, 56, 48, [&](float i, float j, ImVec2& pos, ImVec2& uv, ImU32& col) {
        const float p = std::pow(j, 1.7f), v = kArtHorizon + (1.f - kArtHorizon) * p;
        const float far_ = 9.f * std::log(p + 0.045f);  // wave count grows with the distance
        const float amp = 0.0006f + 0.0105f * p;
        const float s1 = std::sin(far_ * 2.1f - t * 1.15f + dir * i * 9.f + layer * 2.f);
        const float s2 = std::sin(far_ * 3.7f - t * 1.75f - dir * i * 17.f);
        const float s3 = std::sin(i * 23.f * dir + far_ * 1.3f + t * 0.8f);
        pos = at(i, v);
        uv.x = std::clamp(i + amp * 0.55f * (s2 + 0.7f * s3), 0.f, 1.f);
        uv.y = std::clamp(v + amp * std::min(1.f, j * 6.f) * (s1 + 0.55f * s2), kArtHorizon + 0.002f * std::min(1.f, j * 8.f), 1.f);
        // A slow swell of light coming towards the viewer.
        const int light = int(255.f * (1.f - 0.15f * std::min(1.f, j * 4.f) * (0.5f + 0.5f * s1)));
        col = Rgba(light, light, light, layer ? int(118 * std::min(1.f, j * 8.f)) : 255);
      });
    }
    // Waterfalls: the same water slides down in two copies that fade in and out of each other.
    for (const Fall& f : kFalls)
      for (int layer = 0; layer < 2; ++layer) {
        const float phase = std::fmod(t * 0.55f + 0.5f * float(layer), 1.f);
        const float strength = 1.f - std::abs(2.f * phase - 1.f);
        Mesh(d, 6, 10, [&](float i, float j, ImVec2& pos, ImVec2& uv, ImU32& col) {
          const float u = Lerp(f.u0, f.u1, i), v = Lerp(f.v0, f.v1, j);
          pos = at(u, v);
          // The falls lean a little to the right on the way down.
          uv = ImVec2(u - 0.10f * 0.045f * phase, v - 0.045f * phase);
          const float edge = std::min(1.f, std::min(i, 1.f - i) * 4.f) * std::min(1.f, std::min(j * 3.f, (1.f - j) * 8.f));
          col = Rgba(255, 255, 255, int(190.f * strength * edge));
        });
      }
    d->PopTexture();
  }
  d->PopClipRect();
  if (rise > 0) Water(d, a, b, water, scale);
}

std::string Shorten(const std::string& text, float width) { return Elide(text, width); }

// ---- Logo ---------------------------------------------------------------------------------------
float DrawLogo(ImDrawList* d, ImVec2 pos, float max_w, float max_h, float scale, ImTextureID tex, int tex_w, int tex_h) {
  if (tex && tex_w > 0 && tex_h > 0) {
    float lw = max_w, lh = lw * float(tex_h) / float(tex_w);
    if (lh > max_h) {
      lh = max_h;
      lw = lh * float(tex_w) / float(tex_h);
    }
    d->AddImage(tex, pos, ImVec2(pos.x + lw, pos.y + lh));
    return pos.y + lh;
  }
  PushSize(kFontHero);
  const float big = ImGui::GetFontSize() * 1.15f;
  ImGui::PopFont();
  d->AddText(theme::FontFor(kFontHero), big, ImVec2(pos.x + 2, pos.y + 2), Rgba(0, 0, 0, 160), "HYDRO THUNDER");
  d->AddText(theme::FontFor(kFontHero), big, pos, Rgba(244, 250, 255), "HYDRO THUNDER");
  PushSize(kFontTitle);
  const float small = ImGui::GetFontSize();
  ImGui::PopFont();
  d->AddText(ImGui::GetFont(), small, ImVec2(pos.x + 2 * scale, pos.y + big + 2 * scale), Rgba(60, 200, 250), "HURRICANE");
  return pos.y + big + small + 6 * scale;
}

// ---- Pictures ----------------------------------------------------------------------------------
float WindowDensity() {
  int count = 0;
  float scale = 1;
  if (SDL_Window** windows = SDL_GetWindows(&count)) {
    if (count > 0) {
      const float s = SDL_GetWindowDisplayScale(windows[0]);
      if (s > 0) scale = s;
    }
    SDL_free(windows);
  }
  return scale;
}

std::vector<unsigned char> Downsize(const unsigned char* src, int src_w, int src_h, float max_w, float max_h, int& w, int& h) {
  const float fit = std::min({1.f, max_w / float(src_w), max_h / float(src_h)});
  w = std::max(1, int(src_w * fit));
  h = std::max(1, int(src_h * fit));
  std::vector<unsigned char> out(size_t(w) * h * 4);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const int x0 = int(int64_t(x) * src_w / w), x1 = std::max(x0 + 1, int(int64_t(x + 1) * src_w / w));
      const int y0 = int(int64_t(y) * src_h / h), y1 = std::max(y0 + 1, int(int64_t(y + 1) * src_h / h));
      uint32_t sum[3] = {}, alpha = 0;
      for (int v = y0; v < y1; ++v)
        for (int u = x0; u < x1; ++u) {
          const auto* p = src + (size_t(v) * src_w + u) * 4;
          for (int c = 0; c < 3; ++c) sum[c] += p[c] * p[3];
          alpha += p[3];
        }
      auto* q = out.data() + (size_t(y) * w + x) * 4;
      for (int c = 0; c < 3; ++c) q[c] = alpha ? uint8_t(sum[c] / alpha) : 0;
      q[3] = uint8_t(alpha / uint32_t((x1 - x0) * (y1 - y0)));
    }
  return out;
}

// ---- Focus and slanted buttons ---------------------------------------------------------------
namespace {
constexpr float kLean = 0.25f;  // of the height, on every slanted shape
struct Look { bool hovered, held, focused; ImVec2 a, b; };
Look LastItem(bool enabled = true) {
  return {ImGui::IsItemHovered() && enabled, ImGui::IsItemActive() && enabled, Focused(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
}
// The part of a label that is read: "Name###id" shows only the name.
const char* LabelEnd(const char* label) { return ImGui::FindRenderedTextEnd(label); }
}  // namespace

bool Focused() { return ImGui::IsItemFocused() && ImGui::GetCurrentContext()->NavCursorVisible; }

void FocusSlant(ImDrawList* d, ImVec2 a, ImVec2 b, float scale) {
  const float skew = (b.y - a.y) * kLean;
  const auto ring = [&](float grow, float width, ImU32 col) {
    ImVec2 f[4];
    Slant(f, ImVec2(a.x - grow * 1.25f, a.y - grow), ImVec2(b.x + grow * 1.25f, b.y + grow), skew + grow * 0.5f);
    d->AddPolyline(f, 4, col, ImDrawFlags_Closed, width);
  };
  ring(1.5f * scale, 3 * scale, Rgba(3, 20, 37));
  ring(4 * scale, std::max(2.f, 2.8f * scale), Rgba(255, 255, 255));
}
void FocusRect(ImDrawList* d, ImVec2 a, ImVec2 b, float scale, float round) {
  const auto ring = [&](float grow, float width, ImU32 col) {
    d->AddRect(ImVec2(a.x - grow, a.y - grow), ImVec2(b.x + grow, b.y + grow), col, round + grow, 0, width);
  };
  ring(1.2f * scale, 2.4f * scale, Rgba(3, 20, 37));
  ring(3.4f * scale, std::max(2.f, 2.6f * scale), Rgba(255, 255, 255));
}

bool HitArea(const char* id, ImVec2 size) {
  ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));
  const bool pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
  ImGui::PopStyleColor();
  return pressed;
}

float SlantWidth(const char* label, float scale, const SlantLook& look) {
  PushSize(look.size);
  const float w = ImGui::CalcTextSize(label, LabelEnd(label)).x + (look.pad * 2 + look.lead) * scale;
  ImGui::PopFont();
  return w;
}

bool SlantButton(const char* label, ImVec2 size, float scale, const SlantLook& look) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  if (size.x <= 0) size.x = SlantWidth(label, scale, look);
  ImGui::BeginDisabled(!look.enabled);
  const bool pressed = HitArea(label, size);
  ImGui::EndDisabled();
  const bool enabled = look.enabled && !(ImGui::GetItemFlags() & ImGuiItemFlags_Disabled);
  const Look it = LastItem(enabled);
  const float fade = enabled ? 1.f : 0.42f;
  ImVec2 poly[4];
  Slant(poly, it.a, it.b, size.y * kLean);
  const ImU32 fill = look.on ? it.held ? Rgba(10, 88, 160) : it.hovered ? Rgba(24, 132, 222) : Rgba(15, 112, 198)
                             : it.held ? Rgba(8, 46, 80) : it.hovered ? Rgba(16, 72, 118) : Rgba(6, 35, 63, 236);
  d->AddConvexPolyFilled(poly, 4, WithAlpha(fill, fade));
  d->AddPolyline(poly, 4, WithAlpha(look.on ? Rgba(143, 211, 255) : Rgba(111, 183, 230, 170), fade), ImDrawFlags_Closed, std::max(1.f, scale));
  if (look.shine && enabled) {
    const float time = float(std::fmod(ImGui::GetTime(), 2.4)), breath = 0.5f + 0.5f * std::sin(time * (2 * 3.14159265f / 1.2f));
    for (int ring = 3; ring > 0; --ring)
      d->AddPolyline(poly, 4, Rgba(255, 201, 31, int((26 + 40 * breath) / ring)), ImDrawFlags_Closed, (1.5f + ring * 2.5f) * scale);
    d->AddPolyline(poly, 4, Rgba(255, 214, 84, int(150 + 105 * breath)), ImDrawFlags_Closed, std::max(1.5f, 1.8f * scale));
    // The light: a slanted band, bright in the middle, that crosses the button in the first half of the time.
    const float lean = size.y * kLean, band = size.y * 0.55f, x = it.a.x - band + (size.x - lean + band * 2) * (time / 1.2f);
    for (int side = 0; side < 2 && time < 1.2f; ++side) {
      const float from = std::max(side ? x : x - band, it.a.x), to = std::min(side ? x + band : x, it.b.x - lean);
      if (to <= from) continue;
      const auto lit = [&](float at) { return Rgba(255, 240, 200, int(150 * std::max(0.f, 1 - std::abs(at - x) / band))); };
      d->PrimReserve(6, 4);
      const auto at = d->_VtxCurrentIdx;
      const ImVec2 uv = d->_Data->TexUvWhitePixel;
      for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) d->PrimWriteIdx(ImDrawIdx(at + k));
      d->PrimWriteVtx(ImVec2(from + lean, it.a.y), uv, lit(from));
      d->PrimWriteVtx(ImVec2(to + lean, it.a.y), uv, lit(to));
      d->PrimWriteVtx(ImVec2(to, it.b.y), uv, lit(to));
      d->PrimWriteVtx(ImVec2(from, it.b.y), uv, lit(from));
    }
  }
  if (it.focused) FocusSlant(d, it.a, it.b, scale);
  PushSize(look.size);
  const float font = ImGui::GetFontSize(), room = size.x - size.y * kLean - (look.lead + 6) * scale;
  const char* end = LabelEnd(label);
  const float full = ImGui::CalcTextSize(label, end).x, shown = full > room ? std::max(font * 0.78f, font * room / full) : font, w = full * shown / font;
  const float cy = (it.a.y + it.b.y) * 0.5f, x = (it.a.x + it.b.x - w - look.lead * scale) * 0.5f;
  if (look.draw) look.draw(d, ImVec2(x + (look.lead * 0.5f - 4) * scale, cy), scale, look.value);
  d->AddText(ImGui::GetFont(), shown, ImVec2(x + look.lead * scale, cy - shown * 0.5f), WithAlpha(Rgba(240, 248, 255), fade), label, end);
  ImGui::PopFont();
  return pressed;
}

void FocusNext() {
  auto& g = *ImGui::GetCurrentContext();
  if (!g.NavWindow) ImGui::FocusWindow(ImGui::GetCurrentWindow());
  ImGui::NavMoveRequestCancel();
  g.NavLayer = ImGuiNavLayer_Main;
  g.NavAnyRequest = g.NavInitRequest = g.NavInitRequestFromMove = true;
  g.NavInitResult.ID = 0;
}
// Dear ImGui would keep the window of before, and with it a wrong place, when the item is in a column.
void FocusFound() {
  auto& g = *ImGui::GetCurrentContext();
  const auto found = g.NavInitResult;
  if (!g.NavInitRequest || !g.NavInitRequestFromMove || !found.ID || !found.Window) return;
  g.NavInitRequest = false;
  g.NavInitResult.ID = 0;
  g.NavWindow = found.Window;
  ImGui::SetNavID(found.ID, g.NavLayer, found.FocusScopeId, found.RectRel);
  ImGui::SetNavCursorVisibleAfterMove();
}
bool PlayButton(const char* id, const char* label, ImVec2 pos, ImVec2 size, float scale, bool enabled, bool first) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  ImGui::SetCursorScreenPos(pos);
  ImGui::BeginDisabled(!enabled);
  const bool pressed = HitArea(id, size);
  if (first) ImGui::SetItemDefaultFocus();  // on Home the keyboard and the controller start here
  ImGui::EndDisabled();
  const Look it = LastItem(enabled);
  ImVec2 poly[4];
  Slant(poly, it.a, it.b, size.y * kLean);
  const float lift = it.held ? 0.82f : it.hovered ? 1.12f : 1.f;
  const auto lit = [&](int r, int g, int b) { return Rgba(std::min(255, int(r * lift)), std::min(255, int(g * lift)), std::min(255, int(b * lift))); };
  FillSlant(d, poly, enabled ? lit(24, 118, 204) : Rgba(20, 52, 82), enabled ? lit(11, 87, 173) : Rgba(12, 36, 60));
  d->AddPolyline(poly, 4, enabled ? Rgba(166, 220, 255) : Rgba(84, 118, 148), ImDrawFlags_Closed, std::max(1.f, scale));
  if (it.focused) FocusSlant(d, it.a, it.b, scale);
  PushSize(kFontPlay);
  const float font = ImGui::GetFontSize(), tw = ImGui::CalcTextSize(label).x, icon = font * 0.36f, gap = 11 * scale;
  const float x = (it.a.x + it.b.x - tw - gap - icon * 2) * 0.5f, cy = (it.a.y + it.b.y) * 0.5f;
  const ImU32 ink = enabled ? Rgba(255, 255, 255) : Rgba(150, 172, 192);
  DrawIcon(d, Icon::Play, ImVec2(x + icon, cy), icon, ink);
  d->AddText(ImGui::GetFont(), font, ImVec2(x + icon * 2 + gap, cy - font * 0.5f), ink, label);
  ImGui::PopFont();
  return pressed;
}

// ---- Bottom menu ---------------------------------------------------------------------------------
int DrawMenu(ImDrawList* d, ImVec2 origin, float width, float height, const MenuItem* items, int count, int selected, float scale,
             const char* previous, const char* next) {
  const ImVec2 end(origin.x + width, origin.y + height);
  const float line = std::max(1.f, scale), icon_r = 10 * scale;
  ImVec2 frame[4];
  Slant(frame, origin, end, height * kLean);
  d->AddConvexPolyFilled(frame, 4, Rgba(4, 27, 48, 244));
  d->AddPolyline(frame, 4, Rgba(111, 183, 230, 85), ImDrawFlags_Closed, line);
  ImGui::PushFont(theme::GetFonts().controls, theme::kSizeSmall);
  const float fs = ImGui::GetFontSize();
  float names = 0;
  for (int i = 0; i < count; ++i) names += ImGui::CalcTextSize(items[i].label).x;
  // Every name gets the same air around it. The keys at the ends show up when that air is left.
  float cap = 46 * scale, left = height * kLean * 0.5f;
  if (width - names - 2 * (cap + left) < count * 18 * scale) cap = 0;
  const float air = (width - names - 2 * (cap + left)) / float(count);
  if (cap > 0)
    for (int k = 0; k < 2; ++k) {
      const char* text = k ? next : previous;
      const float tw = ImGui::CalcTextSize(text).x, w = std::max(34 * scale, tw + 14 * scale), h = 27 * scale;
      const ImVec2 c(k ? end.x - left - cap * 0.5f : origin.x + left + cap * 0.5f, (origin.y + end.y) * 0.5f);
      d->AddRect(ImVec2(c.x - w * 0.5f, c.y - h * 0.5f), ImVec2(c.x + w * 0.5f, c.y + h * 0.5f), Rgba(179, 202, 221), 5 * scale, 0, std::max(1.f, 1.4f * scale));
      d->AddText(ImGui::GetFont(), fs, ImVec2(c.x - tw * 0.5f, c.y - fs * 0.5f), Rgba(179, 202, 221), text);
    }
  int pressed = -1;
  float x = origin.x + left + cap;
  for (int i = 0; i < count; ++i) {
    const char* label = items[i].label;
    const float tw = ImGui::CalcTextSize(label).x, w = tw + air;
    ImGui::PushID(i);
    ImGui::SetCursorScreenPos(ImVec2(x, origin.y));
    if (HitArea("##menu", ImVec2(w, height))) pressed = i;
    const Look it = LastItem();
    const bool sel = i == selected;
    // The shape leans over its neighbours, as the frame does.
    const float lean = height * kLean * 0.5f;
    const ImVec2 a(it.a.x - lean, it.a.y), b(it.b.x + lean, it.b.y);
    if (sel || it.hovered) {
      ImVec2 poly[4];
      Slant(poly, a, b, height * kLean);
      d->AddConvexPolyFilled(poly, 4, sel ? Rgba(13, 63, 107) : Rgba(40, 110, 170, 80));
      if (sel) {
        const float thick = 3 * scale;
        ImVec2 top[4] = {poly[0], poly[1], ImVec2(poly[1].x - thick * kLean, a.y + thick), ImVec2(poly[0].x - thick * kLean, a.y + thick)};
        d->AddConvexPolyFilled(top, 4, Rgba(76, 195, 247));
      }
    }
    if (it.focused) FocusSlant(d, ImVec2(a.x + 6 * scale, a.y + 5 * scale), ImVec2(b.x - 6 * scale, b.y - 5 * scale), scale);
    const ImU32 col = sel ? Rgba(255, 255, 255) : it.hovered ? Rgba(236, 245, 255) : Rgba(207, 226, 241);
    const float cx = (it.a.x + it.b.x) * 0.5f, top = it.a.y + (height - icon_r * 2 - 5 * scale - fs) * 0.5f;
    DrawIcon(d, items[i].icon, ImVec2(cx, top + icon_r), icon_r * 0.92f, col);
    d->AddText(ImGui::GetFont(), fs, ImVec2(cx - tw * 0.5f, top + icon_r * 2 + 5 * scale), col, label);
    ImGui::PopID();
    x += w;
  }
  ImGui::PopFont();
  return pressed;
}

int SubTabs(const char* id, const char* const* labels, int count, int selected, float scale, float room) {
  ImGui::PushID(id);
  SlantLook look;
  const bool top = room > 0;
  const auto all = [&] { float w = 0; for (int i = 0; i < count; ++i) w += SlantWidth(labels[i], scale, look) + 3 * scale; return w; };
  for (look.pad = top ? 18.f : 14.f; top && look.pad > 6 && all() > room; look.pad -= 1) {}
  for (; top && look.size > 13 && all() > room; look.size -= 1) {}
  const float h = (top ? 40 : 34) * scale, gap = 3 * scale;
  const ImVec2 start = ImGui::GetCursorScreenPos();
  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  int result = selected;
  float x = start.x, y = start.y;
  for (int i = 0; i < count; ++i) {
    const float w = SlantWidth(labels[i], scale, look);
    if (!top && x + w > right + scale && x > start.x) { x = start.x; y += h + 7 * scale; }
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    ImGui::PushID(i);
    look.on = i == selected;
    if (SlantButton(labels[i], ImVec2(w, h), scale, look)) result = i;
    ImGui::PopID();
    x += w + gap;
  }
  ImGui::SetCursorScreenPos(ImVec2(start.x, y + h + 12 * scale));
  ImGui::Dummy(ImVec2(1, 1));
  ImGui::PopID();
  return result;
}

// ---- Option rows ------------------------------------------------------------------------------
namespace {
constexpr float kRowH = 46, kRowPad = 14;
void Chevron(ImDrawList* d, ImVec2 c, float r, bool right, ImU32 col, float scale) {
  const float s = right ? 1.f : -1.f;
  const ImVec2 v[3] = {ImVec2(c.x - s * r * 0.5f, c.y - r), ImVec2(c.x + s * r * 0.5f, c.y), ImVec2(c.x - s * r * 0.5f, c.y + r)};
  d->AddPolyline(v, 3, col, ImDrawFlags_None, std::max(1.5f, 2.1f * scale));
}
// Left and right belong to the focused row, not to the navigation.
int SideKeys(ImGuiID id) {
  int step = 0;
  if (!ImGui::IsItemFocused() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) return 0;
  const std::pair<ImGuiKey, int> keys[] = {{ImGuiKey_LeftArrow, -1}, {ImGuiKey_RightArrow, 1}, {ImGuiKey_GamepadDpadLeft, -1},
                                           {ImGuiKey_GamepadDpadRight, 1}, {ImGuiKey_GamepadLStickLeft, -1}, {ImGuiKey_GamepadLStickRight, 1}};
  for (const auto& [key, way] : keys) {
    if (ImGui::IsKeyPressed(key, ImGuiInputFlags_Repeat, id)) step = way;
    ImGui::SetKeyOwner(key, id);
  }
  return step;
}
struct RowBase { Row row; bool pressed, enabled; float cy, side; };
RowBase BeginRow(const char* id, const char* label, float scale) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  RowBase r{};
  r.pressed = HitArea(id, ImVec2(std::max(1.f, ImGui::GetContentRegionAvail().x), kRowH * scale));
  r.enabled = !(ImGui::GetItemFlags() & ImGuiItemFlags_Disabled);
  const Look it = LastItem(r.enabled);
  r.row.a = it.a; r.row.b = it.b; r.row.lit = it.hovered || it.focused;
  r.cy = (it.a.y + it.b.y) * 0.5f;
  const float line = std::max(1.f, std::floor(scale)), round = 4 * scale;
  if (it.focused) {
    d->AddRectFilled(it.a, it.b, Rgba(15, 79, 134), round);
    FocusRect(d, it.a, it.b, scale, round);
  } else {
    if (it.hovered) d->AddRectFilled(it.a, it.b, Rgba(255, 255, 255, 14), round);
    d->AddLine(ImVec2(it.a.x, it.b.y), ImVec2(it.b.x, it.b.y), Rgba(255, 255, 255, 38), line);
  }
  d->AddText(ImVec2(it.a.x + kRowPad * scale, r.cy - ImGui::GetFontSize() * 0.5f), WithAlpha(Rgba(240, 248, 255), r.enabled ? 1.f : .45f), label);
  return r;
}
// The arrows at both ends of the value; which one the mouse is on.
int Arrows(const RowBase& r, float x0, float x1, float scale) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  const float mx = ImGui::GetIO().MousePos.x, reach = 16 * scale;
  const int at = !ImGui::IsItemHovered() ? 0 : std::abs(mx - x0) < reach ? -1 : std::abs(mx - x1) < reach ? 1 : 0;
  const ImU32 col = WithAlpha(Rgba(76, 195, 247), r.enabled ? 1.f : .4f);
  Chevron(d, ImVec2(x0, r.cy), 6 * scale, false, at < 0 ? Rgba(255, 255, 255) : col, scale);
  Chevron(d, ImVec2(x1, r.cy), 6 * scale, true, at > 0 ? Rgba(255, 255, 255) : col, scale);
  return at;
}
}  // namespace

Row OptionRow(const char* id, const char* label, const char* value, float scale, bool arrows) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  RowBase r = BeginRow(id, label, scale);
  const ImGuiID item = ImGui::GetItemID();
  const float x1 = r.row.b.x - 22 * scale, name = r.row.a.x + (kRowPad + 14) * scale + ImGui::CalcTextSize(label).x;
  const float widest = std::max(40 * scale, x1 - 18 * scale - (name + 18 * scale));
  const std::string shown = Elide(value, widest);
  const float tw = ImGui::CalcTextSize(shown.c_str()).x, field = std::min(widest, std::max(tw, 150 * scale)), x0 = x1 - field - 36 * scale;
  d->AddText(ImVec2(x1 - 18 * scale - (field + tw) * 0.5f, r.cy - ImGui::GetFontSize() * 0.5f), WithAlpha(Rgba(255, 255, 255), r.enabled ? 1.f : .45f), shown.c_str());
  if (arrows) {
    const int at = Arrows(r, x0, x1, scale), key = r.enabled ? SideKeys(item) : 0;
    if (r.pressed && at) r.row.step = at;
    else if (r.pressed) r.row.open = true;
    if (key) r.row.step = key;
  } else r.row.open = r.pressed;
  r.row.a.x = std::max(r.row.a.x, x0 - 12 * scale);  // where the list goes
  return r.row;
}

bool SliderRow(const char* id, const char* label, int* value, int low, int high, float scale, Row* row) {
  ImDrawList* d = ImGui::GetWindowDrawList();
  RowBase r = BeginRow(id, label, scale);
  const ImGuiID item = ImGui::GetItemID();
  const float x1 = r.row.b.x - 22 * scale, x0 = x1 - 186 * scale, b0 = x0 + 20 * scale, b1 = b0 + 118 * scale;
  const int before = *value, at = Arrows(r, x0, x1, scale), key = SideKeys(item);
  const float mx = ImGui::GetIO().MousePos.x;
  if (ImGui::IsItemActive() && ImGui::IsMouseDown(0) && ImGui::GetIO().MouseClickedPos[0].x > b0 - 10 * scale && ImGui::GetIO().MouseClickedPos[0].x < b1 + 10 * scale)
    touch::Keep(), *value = int(std::lround(low + (high - low) * std::clamp((mx - b0) / (b1 - b0), 0.f, 1.f)));
  else if (r.pressed && at) *value += at;
  *value = std::clamp(*value + key, low, high);
  const float t = float(*value - low) / float(high - low), x = b0 + (b1 - b0) * t, thick = 4 * scale;
  d->AddRectFilled(ImVec2(b0, r.cy - thick), ImVec2(b1, r.cy + thick), Rgba(29, 74, 110), thick);
  if (t > 0) d->AddRectFilled(ImVec2(b0, r.cy - thick), ImVec2(x, r.cy + thick), Rgba(76, 195, 247), thick);
  d->AddCircleFilled(ImVec2(x, r.cy), 8 * scale, Rgba(76, 195, 247), 24);
  char text[16];
  std::snprintf(text, sizeof text, "%d", *value);
  d->AddText(ImVec2(b1 + 25 * scale - ImGui::CalcTextSize(text).x * 0.5f, r.cy - ImGui::GetFontSize() * 0.5f), Rgba(255, 255, 255), text);
  if (row) *row = r.row;
  return *value != before;
}

// ---- Controller --------------------------------------------------------------------------------
Gamepad::~Gamepad() {
  if (pad_) SDL_CloseGamepad(pad_);
}

void Gamepad::Poll(ImGuiIO& io) {
  if (!init_) {
    init_ = true;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
  }
  const double now = ImGui::GetTime();
  if (pad_ && !SDL_GamepadConnected(pad_)) {
    SDL_CloseGamepad(pad_);
    pad_ = nullptr;
    io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad;
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
  }
  if (!pad_ && now >= next_scan_) {
    next_scan_ = now + 2.0;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
      if (count > 0) pad_ = SDL_OpenGamepad(ids[0]);
      SDL_free(ids);
    }
    if (pad_) {
      io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
      io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    }
  }
  if (!pad_) return;
  struct Map {
    SDL_GamepadButton button;
    ImGuiKey key;
  };
  static const Map map[] = {
      {SDL_GAMEPAD_BUTTON_DPAD_UP, ImGuiKey_GamepadDpadUp},     {SDL_GAMEPAD_BUTTON_DPAD_DOWN, ImGuiKey_GamepadDpadDown},
      {SDL_GAMEPAD_BUTTON_DPAD_LEFT, ImGuiKey_GamepadDpadLeft}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, ImGuiKey_GamepadDpadRight},
      {SDL_GAMEPAD_BUTTON_SOUTH, ImGuiKey_GamepadFaceDown},     {SDL_GAMEPAD_BUTTON_EAST, ImGuiKey_GamepadFaceRight},
      {SDL_GAMEPAD_BUTTON_WEST, ImGuiKey_GamepadFaceLeft},      {SDL_GAMEPAD_BUTTON_NORTH, ImGuiKey_GamepadFaceUp},
      {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, ImGuiKey_GamepadL1},   {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, ImGuiKey_GamepadR1}};
  for (unsigned i = 0; i < std::size(map); ++i) {
    const bool down = SDL_GetGamepadButton(pad_, map[i].button);
    const bool was = (held_ >> i) & 1u;
    if (down != was) {
      io.AddKeyEvent(map[i].key, down);
      held_ = down ? (held_ | (1u << i)) : (held_ & ~(1u << i));
    }
  }
  // Left stick as four analog directions.
  const float lx = float(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTX)) / 32767.f;
  const float ly = float(SDL_GetGamepadAxis(pad_, SDL_GAMEPAD_AXIS_LEFTY)) / 32767.f;
  const float dirs[4] = {std::max(0.f, -lx), std::max(0.f, lx), std::max(0.f, -ly), std::max(0.f, ly)};
  const ImGuiKey keys[4] = {ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight, ImGuiKey_GamepadLStickUp, ImGuiKey_GamepadLStickDown};
  for (int i = 0; i < 4; ++i) {
    const float v = dirs[i] > 0.25f ? dirs[i] : 0.f;
    if (v != stick_[i]) {
      io.AddKeyAnalogEvent(keys[i], v > 0.f, v);
      stick_[i] = v;
    }
  }
}

// ---- GPU name ------------------------------------------------------------------------------------
namespace {
std::string QueryGpu(int preferred) {
#if defined(_WIN32)
  HMODULE lib = LoadLibraryA("vulkan-1.dll");
  if (!lib) return {};
  auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(lib, "vkGetInstanceProcAddr")));
#else
  void* lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!lib) return {};
  auto get = reinterpret_cast<PFN_vkGetInstanceProcAddr>(dlsym(lib, "vkGetInstanceProcAddr"));
#endif
  std::string name;
  if (get) {
    auto create = reinterpret_cast<PFN_vkCreateInstance>(get(nullptr, "vkCreateInstance"));
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_0;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    VkInstance instance = VK_NULL_HANDLE;
    if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
      auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(get(instance, "vkDestroyInstance"));
      auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get(instance, "vkEnumeratePhysicalDevices"));
      auto props = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get(instance, "vkGetPhysicalDeviceProperties"));
      uint32_t count = 0;
      if (enumerate && props && enumerate(instance, &count, nullptr) == VK_SUCCESS && count > 0) {
        std::vector<VkPhysicalDevice> devices(count);
        if (enumerate(instance, &count, devices.data()) == VK_SUCCESS && count > 0) {
          const uint32_t pick = preferred >= 0 && uint32_t(preferred) < count ? uint32_t(preferred) : 0;
          VkPhysicalDeviceProperties p{};
          props(devices[pick], &p);
          name = p.deviceName;
        }
      }
      if (destroy) destroy(instance, nullptr);
    }
  }
  // The loader stays loaded: the game process uses it too, and unloading drivers is not worth the risk.
  return name;
}
}  // namespace

GpuProbe::~GpuProbe() {
  if (thread_.joinable()) thread_.join();
}

void GpuProbe::Start(int preferred_index) {
  if (thread_.joinable()) return;
  thread_ = std::thread([this, preferred_index] {
    std::string name = QueryGpu(preferred_index);
    std::lock_guard lock(mutex_);
    name_ = std::move(name);
  });
}

std::string GpuProbe::Name() {
  std::lock_guard lock(mutex_);
  return name_;
}

}  // namespace ht::launcher_view
