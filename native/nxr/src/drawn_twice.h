// Hydro Thunder: a draw made twice in a row.
// The game draws the sky twice, one right after the other, with the same data and no depth test, over the whole screen; and once more so
// in the mirror of the water. A draw that covers what it covers opaquely and is the same as the one before it in everything the console
// was told leaves the same pixels: it is left out (native_x_renderer_skip_twice).
// Included by renderer.cpp, in its namespace.
#pragma once

struct DrawnTwiceState {
  std::vector<uint32_t> registers;  // all of them, at the last draw that could be repeated
  uint64_t programs[2] = {}, writes = 0, skipped = 0, compared = 0, wrong = 0;
  std::array<HostTarget*, 5> targets{};
  uint32_t frame = 0;
  bool candidate = false, valid = false;
} g_drawn_twice;

bool TwiceCheckNow() { return REXCVAR_GET(native_x_renderer_once_check) > 0 && g_frames_presented % 60 == 0; }

// The two ways, byte for byte.
void CheckSame(const std::vector<uint8_t>& expected, std::vector<uint8_t> found, const char* what, bool break_it) {
  auto& d = g_drawn_twice;
  if (break_it && !found.empty()) found[found.size() / 2] ^= 1;
  ++d.compared;
  if (expected.empty() || found != expected) {
    size_t different = 0;
    for (size_t i = 0; i < std::min(found.size(), expected.size()); ++i) different += found[i] != expected[i];
    if (++d.wrong <= 20) REXLOG_WARN("[nxr-once] {}: {} of {} bytes differ", what, different, expected.size());
  }
  if (d.compared <= 2 || d.compared % 20 == 0) REXLOG_INFO("[nxr-once] {} compared, {} different ({}, {} bytes)", d.compared, d.wrong, what, expected.size());
}

// Before a draw: whether it is the last one over again. Remembers it otherwise, for the next.
bool DrawnTwice(const Command& c, const std::array<HostTarget*, 5>& targets) {
  namespace rg = rex::graphics;
  auto& d = g_drawn_twice;
  d.candidate = false;
  const auto& values = g_registers->values;
  // One colour target of 32 bits, neither blended nor tested, no query to count its samples.
  if (!REXCVAR_GET(native_x_renderer_skip_twice) || g_temporal || c.copy_count || !c.programs[0] || !c.programs[1] || !targets[0] || targets[1] || targets[2] ||
      targets[3] || (values[rg::XE_GPU_REG_RB_DEPTHCONTROL] & 7) || values[rg::XE_GPU_REG_RB_BLENDCONTROL0] != 0x10001 ||
      (g_queries_on && g_queries.open())) {
    d.valid = false;
    return false;
  }
  const auto format = targets[0]->texture->GetDesc().Format;
  if (format != TEX_FORMAT_RGBA8_UNORM && format != TEX_FORMAT_BGRA8_UNORM && format != TEX_FORMAT_RGB10A2_UNORM) {
    d.valid = false;
    return false;
  }
  const size_t count = std::size(values);
  uint64_t bound = 0;  // each of them counted as written before this
  for (auto* target : targets) bound += target != nullptr;
  const bool same = d.valid && d.frame == g_frames_presented && d.targets == targets && d.programs[0] == c.programs[0]->hash &&
                    d.programs[1] == c.programs[1]->hash && g_target_writes == d.writes + bound && d.registers.size() == count &&
                    !std::memcmp(d.registers.data(), &values[0], count * sizeof(uint32_t));
  if (same) {
    d.writes = g_target_writes;
    if (!(d.skipped++ % 20000)) REXLOG_INFO("[nxr-once] {} draws were the one before them again (shader {:016x})", d.skipped, c.programs[1]->hash);
    return true;
  }
  d.registers.assign(&values[0], &values[0] + count);
  d.programs[0] = c.programs[0]->hash;
  d.programs[1] = c.programs[1]->hash;
  d.targets = targets;
  d.frame = g_frames_presented;
  d.writes = g_target_writes;
  d.candidate = true;
  return false;
}

// After a draw: only one that was drawn can be repeated.
void DrawnOnce(bool drawn) {
  auto& d = g_drawn_twice;
  if (d.candidate) d.valid = drawn;
  d.candidate = false;
}
