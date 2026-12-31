// Test: every frame shown, in small, one after the other in a file, without making the GPU wait: what lasts a single frame at speed is in
// no screenshot, and stopping for each picture would change how late things come back from the GPU.
// The file: frames of kWidth x kHeight x 4 bytes. Included by renderer.cpp, in its namespace.
#pragma once
REXCVAR_DEFINE_STRING(native_x_renderer_film, "", "NativeXRenderer", "Diagnostic: a file every frame shown is written to, 480x270 and raw, while this is set");
REXCVAR_DEFINE_INT32(native_x_renderer_film_keep, 0, "NativeXRenderer", "Diagnostic: how many of the last frames shown are kept in memory, for native_x_renderer_film_save; 0: none");
REXCVAR_DEFINE_STRING(native_x_renderer_film_save, "", "NativeXRenderer", "Diagnostic: a file the frames kept are written to, once for each name, 480x270 with 2 bytes for a point (5 6 5)");

struct Film {
  static constexpr uint32_t kWidth = 480, kHeight = 270;
  static constexpr const char* kSmaller = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  vec2 cell = 1.0 / v[0].xy, at = gl_FragCoord.xy * cell;
  vec4 sum = vec4(0.0);
  for (int y = 0; y < 3; ++y) for (int x = 0; x < 3; ++x) sum += textureLod(colorTex, at + (vec2(x, y) - 1.0) / 3.0 * cell, 0.0);
  outColor = vec4(sum.rgb / 9.0, 1.0);
}
)";
  struct Slot { RefCntAutoPtr<ITexture> staging; uint64_t fence = 0; };
  std::array<Slot, 8> slots;
  RefCntAutoPtr<ITexture> small;
  uint64_t sent = 0, written = 0, missed = 0;
  std::string path, saved;
  std::ofstream file;
  std::unique_ptr<uint16_t[]> kept;  // a ring; not zeroed: filling 155 MB at once held a frame up for as long as 167 ms
  uint32_t keep = 0;                 // its length
  uint64_t keeps = 0;
} g_film;

void FilmFrame(ITexture* front) {
  auto& f = g_film;
  const std::string path = REXCVAR_GET(native_x_renderer_film);
  if (path != f.path && f.sent == f.written) {
    if (f.file.is_open()) {
      REXLOG_INFO("[nxr-film] {} frames, {} missed", f.written, f.missed);
      f.file.close();
    }
    if (f.path = path; !path.empty()) f.file.open(path, std::ios::binary);
    f.sent = f.written = f.missed = 0;
  }
  constexpr size_t kPoints = size_t(f.kWidth) * f.kHeight;
  const uint32_t keep = uint32_t(std::clamp(REXCVAR_GET(native_x_renderer_film_keep), 0, 1200));
  const auto fresh = [&] { f.kept = keep ? std::make_unique_for_overwrite<uint16_t[]>(keep * kPoints) : nullptr, f.keep = keep, f.keeps = 0; };
  if (f.keep != keep) fresh();
  if (const std::string save = REXCVAR_GET(native_x_renderer_film_save); save != f.saved) {
    f.saved = save;
    if (!save.empty() && keep && f.keeps) {
      std::thread([save, keep, from = f.keeps > keep ? f.keeps - keep : 0, to = f.keeps, all = std::move(f.kept)] {
        std::ofstream file(save, std::ios::binary);
        for (uint64_t i = from; i < to; ++i) file.write(reinterpret_cast<const char*>(&all[(i % keep) * kPoints]), std::streamsize(kPoints * 2));
      }).detach();
      REXLOG_INFO("[nxr-film] the last {} frames go to {}", std::min<uint64_t>(f.keeps, keep), save);
      fresh();
    }
  }
  if (!f.file.is_open() && !keep) return;
  auto* context = g_device->context();
  while (f.written < f.sent) {
    auto& slot = f.slots[f.written % f.slots.size()];
    if (g_device->frames_completed() < slot.fence) break;
    MappedTextureSubresource mapped;
    context->MapTextureSubresource(slot.staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
    for (uint32_t y = 0; mapped.pData && y < f.kHeight; ++y) {
      const auto* row = static_cast<const uint8_t*>(mapped.pData) + y * mapped.Stride;
      if (f.file.is_open()) f.file.write(reinterpret_cast<const char*>(row), f.kWidth * 4);
      if (!keep) continue;
      uint16_t* to = &f.kept[(f.keeps % keep) * kPoints + size_t(y) * f.kWidth];
      for (uint32_t x = 0; x < f.kWidth; ++x, row += 4) to[x] = uint16_t((row[0] >> 3) << 11 | (row[1] >> 2) << 5 | row[2] >> 3);
    }
    if (mapped.pData && keep) ++f.keeps;
    if (mapped.pData) context->UnmapTextureSubresource(slot.staging, 0, 0);
    ++f.written;
  }
  if (path != f.path || !front) return;
  if (f.sent - f.written >= f.slots.size()) { ++f.missed; return; }
  auto& slot = f.slots[f.sent % f.slots.size()];
  if (!slot.staging) {
    TextureDesc d;
    d.Name = "film"; d.Type = RESOURCE_DIM_TEX_2D; d.Width = f.kWidth; d.Height = f.kHeight; d.Format = TEX_FORMAT_RGBA8_UNORM;
    d.Usage = USAGE_STAGING; d.BindFlags = BIND_NONE; d.CPUAccessFlags = CPU_ACCESS_READ;
    g_device->device()->CreateTexture(d, nullptr, &slot.staging);
  }
  if (!slot.staging || !g_photo_effect.Fit(f.small, f.kWidth, f.kHeight, TEX_FORMAT_RGBA8_UNORM, "film") ||
      !g_effects.Run(f.kSmaller, Effects::Out(f.small), {{"colorTex", Effects::In(front)}}, {})) return;
  CopyTextureAttribs copy{f.small, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, slot.staging, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
  context->CopyTexture(copy);
  slot.fence = g_device->next_frame();
  ++f.sent;
  if (g_draw) g_draw->TargetsChanged();
}
