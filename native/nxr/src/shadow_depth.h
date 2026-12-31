// Hydro Thunder: the sun's shadow maps, drawn once.
// The game draws each map twice at the same time: into a depth surface, and the same distance as a color into a k_32_FLOAT one,
// which is what it keeps. Its shader also tests the texture's alpha, solid objects or not (b128), so that the graphics card can
// leave nothing out before it runs. Here a map is only its depth: solid objects need no pixel shader, the others no color.
// The resolve then gives the texture the depth itself to be read from, and the depth surface the texture's old one, which the
// next map's clear covers. Whatever does not fit gets its color written from the depth first, and goes on as before.
// Included by renderer.cpp, in its namespace, after resolve_swap.h.
#pragma once

struct ShadowDepth {
  HostTarget* color = nullptr;  // its picture is only in `depth`
  HostTarget* depth = nullptr;
  uint64_t given = 0, written = 0, restored = 0;
} g_shadow_depth;

// The color surface gets the picture its depth has.
void WriteShadowColor() {
  auto& s = g_shadow_depth;
  if (!s.color) return;
  const Blitter::Rect all{0, 0, s.color->width, s.color->height};
  g_blit.Copy(g_device->context(), s.depth->srv, Blitter::Source::kDepth, all, s.color->view, all);
  s.color = s.depth = nullptr;
  ++s.written;
  if (g_draw) g_draw->TargetsChanged();
}

// Before a draw: whether it may leave the color out.
bool ShadowDepthDraw(const Command& c, const std::array<HostTarget*, 5>& targets) {
  namespace rg = rex::graphics;
  auto& s = g_shadow_depth;
  HostTarget *color = targets[0], *depth = targets[4];
  const uint32_t* r = g_registers->values;
  const auto real = [&](uint32_t index) { return std::bit_cast<float>(r[index]); };
  const bool map = color && depth && color->shadow && depth->shadow && color->format == TEX_FORMAT_R32_FLOAT && !g_photo_scaled && c.programs[1];
  if (s.color && s.color != color && s.depth != depth) return false;  // another surface: this one's turn comes with its resolve
  const uint32_t control = r[rg::XE_GPU_REG_RB_DEPTHCONTROL], function = (control >> 4) & 7;
  const bool fits =
      map && c.programs[1]->hash == g_profile->shadow_map_shader && REXCVAR_GET(native_x_renderer_shadow_depth) &&
      color->width == depth->width && color->height == depth->height && color->samples == 1 && depth->samples == 1 &&
      !(control & 1) && (control & 6) == 6 && (function == 1 || function == 3) &&  // tested and written, the nearest stays
      r[rg::XE_GPU_REG_RB_BLENDCONTROL0] == 0x10001 && (r[rg::XE_GPU_REG_RB_COLOR_MASK] & 1) &&
      !(r[rg::XE_GPU_REG_RB_COLORCONTROL] & 0x18) &&                                // neither alpha test nor alpha to coverage
      !(r[rg::XE_GPU_REG_PA_SU_SC_MODE_CNTL] & 0x3800) &&                           // no polygon offset
      (!(r[rg::XE_GPU_REG_PA_CL_VTE_CNTL] & 0x10) || real(rg::XE_GPU_REG_PA_CL_VPORT_ZSCALE) == 1.0f) &&
      (!(r[rg::XE_GPU_REG_PA_CL_VTE_CNTL] & 0x20) || real(rg::XE_GPU_REG_PA_CL_VPORT_ZOFFSET) == 0.0f);
  if (s.color) {
    if (fits && s.color == color && s.depth == depth) return true;
    WriteShadowColor();
    return false;
  }
  // From the clear of both, whole and to the same distance, on.
  if (!fits || !color->cleared || color->written != color->cleared || depth->written != depth->cleared || !color->cleared_whole ||
      !depth->cleared_whole || color->cleared_to != depth->cleared_to) {
    if (map) {
      static uint32_t told = 0;
      if (told++ < 6 && REXCVAR_GET(native_x_renderer_shadow_depth)) {
        REXLOG_INFO("[nxr-shadow-depth] a map with its color: shader {:016x}, depth control {:x}, blend {:x}, mask {:x}, color control {:x}, mode {:x}, "
                    "transform {:x} {} {}, cleared {} {} to {} {}", c.programs[1]->hash, control, r[rg::XE_GPU_REG_RB_BLENDCONTROL0],
                    r[rg::XE_GPU_REG_RB_COLOR_MASK], r[rg::XE_GPU_REG_RB_COLORCONTROL], r[rg::XE_GPU_REG_PA_SU_SC_MODE_CNTL],
                    r[rg::XE_GPU_REG_PA_CL_VTE_CNTL], real(rg::XE_GPU_REG_PA_CL_VPORT_ZSCALE), real(rg::XE_GPU_REG_PA_CL_VPORT_ZOFFSET),
                    color->written == color->cleared, depth->written == depth->cleared, color->cleared_to, depth->cleared_to);
      }
    }
    return false;
  }
  s.color = color;
  s.depth = depth;
  return true;
}

// At the resolve of a map drawn so, whole and as it is: the texture is read from the depth.
void GiveShadowDepth(ResolvedTexture& texture) {
  auto& s = g_shadow_depth;
  HostTarget *color = s.color, *depth = s.depth;
  s.color = s.depth = nullptr;
  auto* context = g_device->context();
  for (size_t i = g_depth_lent.size(); i-- > 0;) if (g_depth_lent[i].resolved == &texture) SettleDepth(g_depth_lent[i].host);
  if (!texture.TakeDepth(g_device->device(), *depth)) {
    s.color = color;
    s.depth = depth;
    WriteShadowColor();
    const Blitter::Rect all{0, 0, texture.width, texture.height};
    g_blit.Copy(context, color->srv, Blitter::Source::kColor, all, texture.SliceView(0), all);
    return;
  }
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  g_resolved.TexturesChanged();
  g_lent.push_back({color, &texture});
  g_depth_lent.push_back({depth, &texture});
  ++s.given;
  // What Direct3D 9's pixel centers leave undrawn at a scale takes the texels after it, as the copies do; through the color surface,
  // which holds nothing now.
  const auto [gx, gy] = HalfPixelGap(*color, Blitter::Source::kColor, {0, 0, color->width, color->height}, false);
  if (gx || gy) {
    const uint32_t w = color->width, h = color->height;
    const Blitter::Rect column{int32_t(gx), int32_t(gy), 1, h - gy}, row{int32_t(gx), int32_t(gy), w - gx, 1};
    g_blit.Copy(context, texture.srv, Blitter::Source::kDepth, column, color->view, column);
    g_blit.Copy(context, texture.srv, Blitter::Source::kDepth, row, color->view, row);
    const auto fill = [&](const Blitter::Rect& from, const Blitter::Rect& to) {
      if (to.width && to.height) g_blit.Copy(context, color->srv, Blitter::Source::kDepthToDepth, from, texture.depth_target, to);
    };
    fill(column, {0, int32_t(gy), gx, h - gy});
    fill(row, {int32_t(gx), 0, w - gx, gy});
    fill({int32_t(gx), int32_t(gy), 1, 1}, {0, 0, gx, gy});
  }
}
