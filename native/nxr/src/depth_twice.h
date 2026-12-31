// Hydro Thunder: the scene's depth, drawn once.
// The game draws the whole scene's depth twice in a frame: with a k_32_FLOAT picture of it, which its occlusion reads,
// then again, a few draws more, into the depth surface the scene is drawn on. The second pass starts from the depth of
// the first instead of a cleared one, and leaves out each draw the first one made with the same data. The depth test of
// both keeps the nearest, so their order does not matter. The first pass's surface shares its EDRAM with the second's:
// the game clears it before it uses it again.
// Included by renderer.cpp, in its namespace.
#pragma once

struct DepthTwice {
  HostTarget* first = nullptr;   // the depth target of the first pass, since its clear
  HostTarget* second = nullptr;  // the one that got its picture
  uint32_t frame = 0, off_until = 0;
  float cleared_to = 0;
  size_t left = 0;               // meshes of the first pass the second one has not drawn
  std::unordered_map<uint64_t, uint32_t> draws, meshes;
  uint64_t skipped = 0, passes = 0, missed = 0;
} g_depth_twice;

bool DepthTwiceOn() {
  return REXCVAR_GET(native_x_renderer_depth_once) && !g_temporal && !g_split_current && !g_photo_scaled &&
         g_frames_presented >= g_depth_twice.off_until;
}

// Whether the clear is done: the target got the first pass's depth.
bool DepthTwiceClear(const Command& c, HostTarget* target, const Blitter::Rect& r, float z, uint8_t stencil) {
  auto& d = g_depth_twice;
  const uint32_t flags = c.r[1];
  const bool whole = !r.x && !r.y && r.width >= target->guest_width && r.height >= target->guest_height;
  const GuestSurface color = Tiled(c.surfaces[0]), depth = Tiled(c.surfaces[4]);
  HostTarget* first = d.first;
  d.first = d.second = nullptr;
  if (!(flags & 0x10) || !whole || !IsSceneSize(depth) || !IsSceneSize(color) || !DepthTwiceOn()) return false;
  if (color.format() == uint32_t(rex::graphics::xenos::ColorRenderTargetFormat::k_32_FLOAT)) {
    d.first = target;
    d.frame = g_frames_presented;
    d.cleared_to = z;
    d.draws.clear();
    d.meshes.clear();
    d.left = 0;
    return false;
  }
  if (!first || first == target || d.frame != g_frames_presented || !d.left || d.cleared_to != z || !(flags & 0x20) ||
      first->format != target->format || first->width != target->width || first->height != target->height ||
      first->samples != 1 || target->samples != 1 || first->depth_float24 != target->depth_float24) {
    return false;
  }
  g_device->context()->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  std::swap(first->texture, target->texture);
  std::swap(first->view, target->view);
  std::swap(first->srv, target->srv);
  std::swap(first->stencil_srv, target->stencil_srv);
  std::swap(first->depth_views, target->depth_views);
  std::swap(first->fresh, target->fresh);
  ClearDepthStencilRect(target, r, false, z, true, stencil);
  d.second = target;
  ++d.passes;
  return true;
}

// Before a draw: whether the first pass made it already. `key` gets what to remember it by once it is drawn.
bool DepthTwiceDraw(const Command& c, const std::array<HostTarget*, 5>& targets, DrawPath::DepthKeys& key) {
  auto& d = g_depth_twice;
  key = {};
  if ((!d.first && !d.second) || !targets[4] || (targets[4] != d.first && targets[4] != d.second)) return false;
  const uint32_t* r = g_registers->values;
  const uint32_t control = r[rex::graphics::XE_GPU_REG_RB_DEPTHCONTROL];
  const bool colors = r[rex::graphics::XE_GPU_REG_RB_COLOR_MASK] & 0xF;
  // Depth tested as nearer (or as near) and written, no stencil.
  const uint32_t test = (control >> 4) & 7;
  const bool plain = (control & 7) == 6 && (test == 1 || test == 3) && !c.copy_count && c.programs[0] && !(g_queries_on && g_queries.open());
  if (plain && (targets[4] == d.first || !colors)) key = g_draw->DepthKey(*c.programs[0], c.programs[1] ? *c.programs[1] : StateTracker::kNoProgram, *targets[4], g_tiling);
  if (targets[4] == d.first) {
    if (!key && (control & 4)) d.first = nullptr;  // depth the second pass cannot be told to have
    return false;
  }
  if (colors) {  // the second pass is over
    if (d.left) {
      ++d.missed;
      d.off_until = g_frames_presented + 600;
      if (d.missed <= 20) REXLOG_WARN("[nxr-depth] {} draws of the first depth pass were not in the second: both are drawn for a while", d.left);
    }
    d.second = nullptr;
    return false;
  }
  if (!key) return false;
  // Data the shader does not read can differ (what it indexes is not known): such a draw is made again.
  if (const auto mesh = d.meshes.find(key.mesh); mesh != d.meshes.end() && mesh->second) {
    --mesh->second;
    --d.left;
  }
  const auto it = d.draws.find(key.all);
  if (it == d.draws.end() || !it->second) return false;
  --it->second;
  ++d.skipped;
  return true;
}

void DepthTwiceDrawn(HostTarget* depth, DrawPath::DepthKeys key, bool drawn) {
  auto& d = g_depth_twice;
  if (!d.first || depth != d.first || !key || !drawn) return;
  ++d.draws[key.all];
  ++d.meshes[key.mesh];
  ++d.left;
}
