// Hydro Thunder: what the sun's shadow maps already have in front.
// Under a roof, in a cave or in a closed hall the game draws every object into the sun's maps, and none of it ends up in them: the roof
// is nearer to the sun. The app knows the boxes of the objects and the matrices of the maps; from here it gets each map in small, every
// cell the farthest of the points it stands for. What lies behind that in all its cells cannot change the map, and is not drawn.
// Which matrices a map was drawn with is asked of the app (ShadowWatch::match) with the pixel constants of the draws that read it.
// One map of the scene and one of the water's mirror per frame, read back when the GPU is done with them.
// Included by renderer.cpp, in its namespace.
#pragma once

struct ShadowCover {
  static constexpr uint32_t kCells = ShadowWatch::kCells;
  static constexpr const char* kFarthest = R"(
layout(binding = 1) uniform sampler2D depthTex;
void main() {
  ivec2 size = textureSize(depthTex, 0), cell = ivec2(gl_FragCoord.xy), cells = ivec2(v[0].xy);
  ivec2 from = cell * size / cells, to = ((cell + 1) * size + cells - 1) / cells;
  float far = 0.0;
  // Four points at a time; at an odd edge one more row than needed.
  for (int y = from.y; y < to.y; y += 2) for (int x = from.x; x < to.x; x += 2) {
    vec4 four = textureGather(depthTex, vec2(min(ivec2(x, y) + 1, size - 1)) / vec2(size));
    if (v[1].x > 0.5) four = 1.0 - four;  // the nearest, for the test
    far = max(far, max(max(four.x, four.y), max(four.z, four.w)));
  }
  outColor = vec4(v[1].x > 0.5 ? 1.0 - far : far, 0.0, 0.0, 1.0);
}
)";
  struct Slot {
    RefCntAutoPtr<ITexture> staging;
    uint64_t fence = 0;  // 0: free
    uint32_t mirror = 0, map = 0, id = 0;
  };
  struct Kind { uint32_t maps[8] = {}, count = 0, id = 0, tries = 0, turn = 0; } kinds[2];
  RefCntAutoPtr<ITexture> small[3], middle[3];
  std::array<Slot, 18> slots;
  std::vector<float> cells;
  uint64_t given = 0, unmatched = 0;
} g_shadow_cover;
std::atomic<const ShadowWatch*> g_shadow_watch{nullptr};

// A map was drawn and copied to where the scene reads it: the four of the scene are 1024 wide, the two of the mirror 512.
void ShadowCoverMap(uint32_t address, uint32_t width) {
  if (!g_shadow_watch.load(std::memory_order_relaxed)) return;
  auto& kind = g_shadow_cover.kinds[width == 512];
  if (kind.count < 8) kind.maps[kind.count] = address;
  ++kind.count;
}

// After a draw of the scene or of the mirror.
void ShadowCoverDraw(const Command& c) {
  const auto* watch = g_shadow_watch.load(std::memory_order_relaxed);
  if (!watch) return;
  const GuestSurface color = Tiled(c.surfaces[0]);
  if (!color || color.format() == 14) return;  // a depth pass
  for (uint32_t mirror = 0; mirror < 2; ++mirror) {
    auto& kind = g_shadow_cover.kinds[mirror];
    if (kind.id || kind.count != (mirror ? 2u : 4u) || kind.tries >= 1500) continue;
    ++kind.tries;
    kind.id = watch->match(mirror, reinterpret_cast<const float*>(&g_registers->values[rex::graphics::XE_GPU_REG_SHADER_CONSTANT_256_X]), 96);
  }
}

// Between two frames, before Present.
void ShadowCoverFrame() {
  auto& s = g_shadow_cover;
  const auto* watch = g_shadow_watch.load(std::memory_order_relaxed);
  if (!watch) return;
  auto* context = g_device->context();
  // Diagnostic, for comparing the maps with and without what is left out: every point of them, as it is.
  if (const auto folder = REXCVAR_GET(native_x_renderer_dump_shadow_maps); g_frame_log && !folder.empty()) {
    for (uint32_t mirror = 0; mirror < 2; ++mirror) for (uint32_t map = 0; map < std::min(s.kinds[mirror].count, 8u); ++map) {
      ResolvedTexture* texture = g_resolved.FindNewest(s.kinds[mirror].maps[map]);
      if (!texture) continue;
      Flatten(*texture);
      const auto texels = ReadTexels(texture->texture);
      std::ofstream(fmt::format("{}/cover-{}-{}-{}.raw", folder, g_frames_presented, mirror, map), std::ios::binary).write(reinterpret_cast<const char*>(texels.data()), std::streamsize(texels.size()));
    }
    g_draw->TargetsChanged();
  }
  for (auto& slot : s.slots) {
    if (!slot.fence || g_device->frames_completed() < slot.fence) continue;
    slot.fence = 0;
    MappedTextureSubresource mapped;
    context->MapTextureSubresource(slot.staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
    if (!mapped.pData) continue;
    s.cells.resize(size_t(s.kCells) * s.kCells);
    for (uint32_t y = 0; y < s.kCells; ++y)
      std::memcpy(&s.cells[size_t(y) * s.kCells], static_cast<const uint8_t*>(mapped.pData) + y * mapped.Stride, s.kCells * sizeof(float));
    context->UnmapTextureSubresource(slot.staging, 0, 0);
    watch->give(slot.mirror, slot.map, slot.id, s.cells.data());
    ++s.given;
  }
  bool drew = false;
  const auto Send = [&](ITextureView* from, uint32_t mirror, uint32_t map, uint32_t id) {
    const float nearest = map & 8 ? 1.0f : 0.0f;
    const auto free = std::find_if(s.slots.begin(), s.slots.end(), [](const auto& slot) { return !slot.fence; });
    if (!from || free == s.slots.end() || !g_photo_effect.Fit(s.small[mirror], s.kCells, s.kCells, TEX_FORMAT_R32_FLOAT, "shadow cover")) return;
    if (!free->staging) {
      TextureDesc d;
      d.Name = "shadow cover read-back"; d.Type = RESOURCE_DIM_TEX_2D; d.Width = d.Height = s.kCells; d.Format = TEX_FORMAT_R32_FLOAT;
      d.Usage = USAGE_STAGING; d.BindFlags = BIND_NONE; d.CPUAccessFlags = CPU_ACCESS_READ;
      g_device->device()->CreateTexture(d, nullptr, &free->staging);
      if (!free->staging) return;
    }
    // In two steps: a point of 128 read 256 of the map one after the other, and so few of them left the graphics card of the Ally waiting
    // for its memory, up to 1.7 ms a frame.
    constexpr uint32_t kMiddle = 512;
    const auto& map_size = from->GetTexture()->GetDesc();
    if (REXCVAR_GET(native_x_renderer_cover_steps) && map_size.Width > kMiddle && map_size.Height > kMiddle) {
      if (!g_photo_effect.Fit(s.middle[mirror], kMiddle, kMiddle, TEX_FORMAT_R32_FLOAT, "shadow cover") ||
          !g_effects.Run(s.kFarthest, Effects::Out(s.middle[mirror]), {{"depthTex", from}}, {nearest})) return;
      from = Effects::In(s.middle[mirror]);
    }
    if (!g_effects.Run(s.kFarthest, Effects::Out(s.small[mirror]), {{"depthTex", from}}, {nearest})) return;
    drew = true;
    CopyTextureAttribs copy{s.small[mirror], RESOURCE_STATE_TRANSITION_MODE_TRANSITION, free->staging, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
    context->CopyTexture(copy);
    free->fence = g_device->next_frame();
    free->mirror = mirror;
    free->map = map;
    free->id = id;
  };
  // What the camera saw of the solid world, as the game's own distance picture has it. With two views on the screen there are more maps
  // than four, and nothing is asked of either.
  // One of the two in each frame, the camera's or one of the sun's maps.
  static bool sun = false;
  const bool turns = REXCVAR_GET(native_x_renderer_cover_turns) && !REXCVAR_GET(native_x_renderer_cover_near), camera_now = !turns || !sun, sun_now = !turns || sun;
  sun = !sun;
  if (camera_now && s.kinds[0].id && g_effects.linear) Send(Effects::In(g_effects.linear), ShadowWatch::kCamera, 0, s.kinds[0].id);
  for (uint32_t mirror = 0; mirror < 2; ++mirror) {
    auto& kind = s.kinds[mirror];
    const uint32_t count = kind.count, id = kind.id, turn = sun_now ? kind.turn++ : 0;
    if (count && !id) ++s.unmatched;
    kind.count = kind.id = kind.tries = 0;
    if (!id || !sun_now) continue;
    if ((turn & 1) != mirror) continue;  // one of the two in each frame
    const uint32_t map = (turn >> 1) % count;
    if (ResolvedTexture* texture = g_resolved.FindNewest(kind.maps[map])) {
      if (REXCVAR_GET(native_x_renderer_cover_near)) Send(texture->srv, mirror, map | 8, id);  // before the other: they come in this order
      Send(texture->srv, mirror, map, id);
    }
  }
  if (drew && g_draw) g_draw->TargetsChanged();
  if (static uint32_t frames = 0; ++frames % 2400 == 600) REXLOG_INFO("[nxr-cover] {} shadow maps given, {} not recognized", s.given, s.unmatched);
}
