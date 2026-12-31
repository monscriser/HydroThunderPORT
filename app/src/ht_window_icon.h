#pragma once
// The symbol of the window on Linux: Windows takes it from the program, X11 and Wayland show a general one unless the
// window is given its own.
#if !defined(_WIN32)
#include <SDL3/SDL.h>

#include <rex/logging.h>
#include <rex/ui/image_decode.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

namespace ht {
inline void SetWindowIcons(const std::filesystem::path& picture) {
  std::ifstream in(picture, std::ios::binary);
  const std::vector<uint8_t> data{std::istreambuf_iterator<char>(in), {}};
  int w = 0, h = 0, count = 0;
  auto rgba = rex::ui::DecodeImageRGBA(data.data(), data.size(), w, h);
  if (w < 1 || h < 1 || rgba.size() < size_t(w) * h * 4) { REXLOG_WARN("[ht-icon] {} could not be read", picture.string()); return; }
  SDL_Surface* large = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32, rgba.data(), w * 4);
  if (!large) return;
  SDL_Surface* icon = SDL_ScaleSurface(large, 128, 128, SDL_SCALEMODE_LINEAR);
  if (SDL_Window** windows = SDL_GetWindows(&count)) {
    for (int i = 0; i < count; ++i)
      if (!SDL_SetWindowIcon(windows[i], icon ? icon : large)) REXLOG_WARN("[ht-icon] {}", SDL_GetError());
    SDL_free(windows);
  }
  SDL_DestroySurface(icon);
  SDL_DestroySurface(large);
  REXLOG_INFO("[ht-icon] set on {} window(s)", count);
}
}  // namespace ht
#endif
