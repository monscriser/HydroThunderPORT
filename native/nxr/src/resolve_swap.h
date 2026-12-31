// Hydro Thunder: resolves without a copy.
// A resolve of a surface nothing was written to since the same resolve before it copies the same pixels again: skipped
// (the game resolves the scene's depth four times in a frame, with nothing drawn into it in between).
// A resolve of a whole surface into a texture of its size and format trades the two textures instead: the texture gets
// the surface's picture, and the surface the texture's old one, which a clear (the shadow maps) or a picture of the whole
// screen (CoversTarget) covers. A surface used again without either gets its picture back with the copy the trade saved.
// Where the resolve exchanges red and blue, the texture is read with them exchanged instead.
// Included by renderer.cpp, in its namespace.
#pragma once

struct Lent {
  HostTarget* host;
  ResolvedTexture* resolved;
};
std::vector<Lent> g_lent;  // surfaces whose picture is only in the texture they were resolved to
struct SwapStats {
  uint64_t swapped = 0, repeated = 0, restored = 0, checked = 0, wrong = 0;
} g_swap_stats;

void DropLent(HostTarget* host) {
  std::erase_if(g_lent, [&](const Lent& l) { return l.host == host; });
}

// The surface gets its picture back, if it lent it.
void Settle(HostTarget* host, bool used = true) {  // used: by the game, not by this renderer's own housekeeping
  if (g_lent.empty() || !host) return;
  const auto it = std::find_if(g_lent.begin(), g_lent.end(), [&](const Lent& l) { return l.host == host; });
  if (it == g_lent.end()) return;
  const Blitter::Rect all{0, 0, host->width, host->height};
  Blitter::Options options;
  options.swap_red_blue = it->resolved->red_blue;  // read exchanged: exchanged back
  g_blit.Copy(g_device->context(), it->resolved->srv, Blitter::Source::kColor, all, host->view, all, options);
  g_lent.erase(it);
  if (used) {
    ++host->restored;
    host->restored_frame = g_frames_presented;
  }
  ++g_swap_stats.restored;
  if (g_draw) g_draw->TargetsChanged();
}

// The depth surfaces whose texture a shadow map took (shadow_depth.h), until their next clear.
std::vector<Lent> g_depth_lent;

void SettleDepth(HostTarget* host) {
  const auto it = std::find_if(g_depth_lent.begin(), g_depth_lent.end(), [&](const Lent& l) { return l.host == host; });
  if (it == g_depth_lent.end()) return;
  auto* context = g_device->context();
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  CopyTextureAttribs copy{it->resolved->depth_texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, host->texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
  context->CopyTexture(copy);
  g_depth_lent.erase(it);
  ++g_swap_stats.restored;
  if (g_draw) g_draw->TargetsChanged();
}

// A shadow map read from its depth gets its own texture written, for what takes the texture itself.
void Flatten(ResolvedTexture& texture) {
  if (!texture.by_depth) return;
  const Blitter::Rect all{0, 0, texture.width, texture.height};
  g_blit.Copy(g_device->context(), texture.srv, Blitter::Source::kDepth, all, texture.own.target, all);
  texture.ReadAs(false);
  g_resolved.TexturesChanged();
  if (g_draw) g_draw->TargetsChanged();
}

void WriteShadowColor();

void SettleAll() {
  WriteShadowColor();
  while (!g_depth_lent.empty()) SettleDepth(g_depth_lent.back().host);
  while (!g_lent.empty()) Settle(g_lent.back().host, false);
}

// The surface gets its picture back from a texture that is not read again before it is written whole.
void GiveBack(HostTarget* host, ResolvedTexture& texture) {
  g_device->context()->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  texture.Trade(*host);
  DropLent(host);
  g_resolved.TexturesChanged();
  if (g_draw) g_draw->TargetsChanged();
}

// Before the textures at a guest address are written or made again. `whole`: the texture of that size and format is
// written whole now.
void SettleAddress(uint32_t address, bool whole, uint32_t format, uint32_t width, uint32_t height) {
  for (size_t i = g_lent.size(); i-- > 0;) {
    if (i >= g_lent.size() || g_lent[i].resolved->address != address) continue;
    ResolvedTexture& texture = *g_lent[i].resolved;
    if (whole && texture.guest_format == format && texture.guest_width == width && texture.guest_height == height && !texture.by_depth) {
      GiveBack(g_lent[i].host, texture);
    } else {
      Settle(g_lent[i].host);
    }
  }
}

// A texture read with red and blue exchanged, made one that is not, for what takes the texture itself.
void Straighten(ResolvedTexture& texture) {
  if (!texture.red_blue) return;
  TextureDesc desc = texture.texture->GetDesc();
  desc.Name = "NativeXRenderer straightened";
  RefCntAutoPtr<ITexture> old;
  g_device->device()->CreateTexture(desc, nullptr, &old);
  if (!old) return;
  auto* context = g_device->context();
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  CopyTextureAttribs copy{texture.texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, old, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
  context->CopyTexture(copy);
  const Blitter::Rect all{0, 0, texture.width, texture.height};
  Blitter::Options options;
  options.swap_red_blue = true;
  g_blit.Copy(context, old->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE), Blitter::Source::kColor, all, texture.own.target, all, options);
  texture.ReadAs(false);
  g_resolved.TexturesChanged();
  if (g_draw) g_draw->TargetsChanged();
}

// Before all the textures are put aside or made again.
void SettleTextures() {
  SettleAll();
  g_resolved.Each(Flatten);
  g_resolved.Each(Straighten);
}

// Whether a draw writes every pixel of its color surface, whatever that held: the game's pictures of the whole screen.
bool CoversTarget(const Command& c, const HostTarget& target) {
  if (!c.programs[1] || c.copy_count != 1 || c.copies[0].size < 64) return false;
  const uint64_t shader = c.programs[1]->hash;
  if (shader != g_profile->occlusion_shader && shader != g_profile->hudless_composite_shader &&
      std::find(g_profile->whole_picture_shaders.begin(), g_profile->whole_picture_shaders.end(), shader) == g_profile->whole_picture_shaders.end()) {
    return false;
  }
  const uint32_t* r = g_registers->values;
  const auto real = [&](uint32_t index) { return std::bit_cast<float>(r[index]); };
  const uint32_t scissor = r[rex::graphics::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR], corner = r[rex::graphics::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL];
  if ((r[rex::graphics::XE_GPU_REG_RB_DEPTHCONTROL] & 3) || r[rex::graphics::XE_GPU_REG_RB_BLENDCONTROL0] != 0x10001 ||
      (r[rex::graphics::XE_GPU_REG_RB_COLORCONTROL] & 8) || (r[rex::graphics::XE_GPU_REG_RB_COLOR_MASK] & 0xF) != 0xF ||
      (corner & 0x7FFF7FFF) || (scissor & 0x7FFF) < target.guest_width || ((scissor >> 16) & 0x7FFF) < target.guest_height ||
      real(rex::graphics::XE_GPU_REG_PA_CL_VPORT_XSCALE) * 2 != float(target.guest_width) || real(rex::graphics::XE_GPU_REG_PA_CL_VPORT_XOFFSET) * 2 != float(target.guest_width) ||
      real(rex::graphics::XE_GPU_REG_PA_CL_VPORT_YSCALE) * -2 != float(target.guest_height) || real(rex::graphics::XE_GPU_REG_PA_CL_VPORT_YOFFSET) * 2 != float(target.guest_height)) {
    return false;
  }
  static constexpr float kCorners[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
  const size_t stride = c.copies[0].size / 4;
  for (size_t v = 0; v < 4; ++v) {
    for (size_t i = 0; i < 2; ++i) {
      uint32_t word;
      std::memcpy(&word, c.copies[0].data + v * stride + i * 4, 4);
      if (std::bit_cast<float>(rex::byte_swap(word)) != kCorners[v][i]) return false;
    }
  }
  return true;
}

bool CanSwap(const HostTarget& host, const ResolvedTexture& texture, const Blitter::Rect& from, const Blitter::Rect& to) {
  if (!REXCVAR_GET(native_x_renderer_resolve_swap) || !host.own || !texture.own || host.depth || host.samples != 1 ||
      (host.restored > 2 && g_frames_presented - host.restored_frame < 120) ||
      texture.slices != 1 || texture.mips != 1 || texture.cube || host.format != texture.format ||
      host.width != texture.width || host.height != texture.height || g_photo_scaled) {
    return false;
  }
  // A small one costs less copied than the passes that fill its half pixel gap after a trade.
  if (uint64_t(host.width) * host.height < 800 * 800 && host.scale.x > 1.0f) return false;
  const auto whole = [&](const Blitter::Rect& r) { return !r.x && !r.y && r.width == host.width && r.height == host.height; };
  return whole(from) && whole(to);
}

std::vector<uint8_t> ReadTexels(ITexture* texture) {
  auto* context = g_device->context();
  TextureDesc desc = texture->GetDesc();
  desc.Name = "NativeXRenderer resolve check";
  desc.Type = RESOURCE_DIM_TEX_2D;
  desc.ArraySize = 1;
  desc.MipLevels = 1;
  desc.Usage = USAGE_STAGING;
  desc.BindFlags = BIND_NONE;
  desc.CPUAccessFlags = CPU_ACCESS_READ;
  RefCntAutoPtr<ITexture> staging;
  g_device->device()->CreateTexture(desc, nullptr, &staging);
  if (!staging) return {};
  CopyTextureAttribs copy;
  copy.pSrcTexture = texture;
  copy.SrcTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  copy.pDstTexture = staging;
  copy.DstTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  context->CopyTexture(copy);
  context->WaitForIdle();
  MappedTextureSubresource mapped;
  context->MapTextureSubresource(staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
  std::vector<uint8_t> out;
  if (!mapped.pData) return out;
  const size_t row = size_t(desc.Width) * 4;  // every format traded or repeated has 32 bits
  for (uint32_t y = 0; y < desc.Height; ++y) {
    const auto* line = static_cast<const uint8_t*>(mapped.pData) + y * mapped.Stride;
    out.insert(out.end(), line, line + row);
  }
  context->UnmapTextureSubresource(staging, 0, 0);
  return out;
}

// The copy a resolve would have made, into a texture of its own, for the check. Empty when it is not this one's turn.
std::vector<uint8_t> CheckedCopy(HostTarget* source, Blitter::Source kind, const Blitter::Rect& from, const ResolvedTexture& texture,
                                 const Blitter::Rect& to, const Blitter::Options& options, bool scaled) {
  const int32_t every = REXCVAR_GET(native_x_renderer_resolve_check);
  static uint64_t turn = 0;
  if (every <= 0 || (every < (1 << 30) && ++turn % uint64_t(every))) return {};
  TextureDesc desc = texture.texture->GetDesc();
  desc.Name = "NativeXRenderer resolve check";
  desc.Type = RESOURCE_DIM_TEX_2D;
  desc.ArraySize = 1;
  RefCntAutoPtr<ITexture> copy;
  g_device->device()->CreateTexture(desc, nullptr, &copy);
  if (!copy) return {};
  auto* view = copy->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  g_blit.Copy(g_device->context(), source->srv, kind, from, view, to, options);
  FillHalfPixelOffsetGap(source, kind, from, view, to, options, scaled);
  return ReadTexels(copy);
}

void Check(const std::vector<uint8_t>& expected, const ResolvedTexture& texture, const char* what) {
  if (expected.empty()) return;
  auto found = ReadTexels(texture.texture);
  if (texture.red_blue) for (size_t i = 0; i + 3 < found.size(); i += 4) std::swap(found[i], found[i + 2]);
  if (REXCVAR_GET(native_x_renderer_resolve_check) >= (1 << 30) && !found.empty()) found[found.size() / 2] ^= 1;
  ++g_swap_stats.checked;
  if (found != expected) {
    size_t different = 0;
    for (size_t i = 0; i < std::min(found.size(), expected.size()); ++i) different += found[i] != expected[i];
    if (g_swap_stats.wrong++ < 20) REXLOG_WARN("[nxr-swap] {} {:#x} {}x{}: {} bytes differ", what, texture.address, texture.width, texture.height, different);
  }
}

// The same pixels as FillHalfPixelOffsetGap, once the surface's picture is in `texture`: a texture cannot be read into
// itself, so the first covered row and column go through the surface's, which holds nothing now.
void FillGapInPlace(HostTarget* scratch, ResolvedTexture& texture) {
  if (!REXCVAR_GET(half_pixel_offset) || !REXCVAR_GET(resolve_resolution_scale_fill_half_pixel_offset)) return;
  if (g_registers->values[rex::graphics::XE_GPU_REG_PA_SU_VTX_CNTL] & 1) return;
  auto gap = [](float scale) { return scale > 1.0f ? uint32_t(std::ceil((double(scale) - 1.0) * 0.5)) : 0u; };
  const uint32_t w = texture.width, h = texture.height;
  const uint32_t gx = std::min(gap(scratch->scale.x), w > 1 ? w - 1 : 0u), gy = std::min(gap(scratch->scale.y), h > 1 ? h - 1 : 0u);
  if (!gx && !gy) return;
  ITextureView* target = texture.SliceView(0, 0);
  if (REXCVAR_GET(native_x_renderer_fill_gap_once)) {  // each side in one pass, not each line and corner
    const Blitter::Rect all{0, 0, w, h};
    const Blitter::Rect lines[] = {{int32_t(gx), int32_t(gy), 1, h - gy}, {int32_t(gx) + 1, int32_t(gy), w - gx - 1, 1}};
    const Blitter::Rect edges[] = {{0, 0, gx, h}, {int32_t(gx), 0, w - gx, gy}};
    g_blit.CopyParts(g_device->context(), texture.own.srv, Blitter::Source::kColor, all, scratch->view, all, {}, lines, 2);
    Blitter::Options options;
    options.gap_x = gx;
    options.gap_y = gy;
    g_blit.CopyParts(g_device->context(), scratch->srv, Blitter::Source::kColor, all, target, all, options, edges, 2);
    return;
  }
  auto copy = [&](ITextureView* from, ITextureView* to, uint32_t sx, uint32_t sy, uint32_t cw, uint32_t ch, uint32_t dx, uint32_t dy) {
    if (cw && ch) g_blit.Copy(g_device->context(), from, Blitter::Source::kColor, {int32_t(sx), int32_t(sy), cw, ch}, to, {int32_t(dx), int32_t(dy), cw, ch});
  };
  copy(texture.own.srv, scratch->view, gx, gy, 1, h - gy, gx, gy);  // as it is, not as it is read
  copy(texture.own.srv, scratch->view, gx, gy, w - gx, 1, gx, gy);
  for (uint32_t i = 0; i < gx; ++i) copy(scratch->srv, target, gx, gy, 1, h - gy, i, gy);
  for (uint32_t j = 0; j < gy; ++j) copy(scratch->srv, target, gx, gy, w - gx, 1, gx, j);
  for (uint32_t j = 0; j < gy; ++j) {
    for (uint32_t i = 0; i < gx; ++i) copy(scratch->srv, target, gx, gy, 1, 1, i, j);
  }
}

void Swap(HostTarget* host, ResolvedTexture& texture, const Blitter::Rect& all, bool red_blue) {
  Blitter::Options options;
  options.swap_red_blue = red_blue;
  auto expected = CheckedCopy(host, Blitter::Source::kColor, all, texture, all, options, false);
  g_device->context()->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  texture.Trade(*host, red_blue);
  g_resolved.TexturesChanged();
  g_lent.push_back({host, &texture});
  FillGapInPlace(host, texture);
  ++g_swap_stats.swapped;
  Check(expected, texture, "traded");
}
