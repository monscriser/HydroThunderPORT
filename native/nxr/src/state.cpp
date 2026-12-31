// NativeXRenderer - see state.h.

#include "state.h"

#include <rex/cvar.h>

#include "internal.h"

#include <rex/graphics/register_file.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include <fmt/format.h>
#include <xxhash.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cstring>
#include <iterator>
#include <string>

REXCVAR_DEFINE_BOOL(native_x_renderer_bin_predication, true, "NativeXRenderer",
                    "UFC3MONS: skip bin-predicated packets the GPU would skip (BIN_SELECT & BIN_MASK == 0), as the SDK's "
                    "command processor does");
REXCVAR_DEFINE_BOOL(native_x_renderer_gap_across_kicks, true, "NativeXRenderer",
                    "UFC3MONS (D147): the game's own packets between tracked calls (its prebuilt command buffers) are "
                    "read across a segment change outside any tracked call: up to the kick, then from where the kick "
                    "left the write pointer");

namespace native_x_renderer {
namespace {

using namespace internal;

// Xenos register file.
constexpr uint32_t kFloatConstants = 0x4000;  // 512 vec4
constexpr uint32_t kFloatDwords = 2048;
constexpr uint32_t kFetchConstants = 0x4800;  // 32 slots x 6 dwords
constexpr uint32_t kFetchDwords = 192;
constexpr uint32_t kBoolLoopConstants = 0x4900;  // 8 bool dwords, then 32 loop dwords
constexpr uint32_t kBoolLoopDwords = 40;
// The XDK's constant windows: the shadow's VS constants go to vec4 0-255, the PS constants to 256-511.
constexpr uint32_t kPixelConstantsDword = 4 * 256;

// Registers the library writes only into the command buffer.
constexpr uint32_t kPacketRegisters[] = {0x2180, 0x2181, 0x2182, 0x2102};

// Registers a draw packet carries in its payload.
constexpr uint32_t kVgtDmaBase = 0x21FA;
constexpr uint32_t kVgtDmaSize = 0x21FB;
constexpr uint32_t kVgtDrawInitiator = 0x21FC;

bool IsPacketRegister(uint32_t reg) {
  return std::find(std::begin(kPacketRegisters), std::end(kPacketRegisters), reg) != std::end(kPacketRegisters);
}

// Physical address -> the guest's 0xA0000000 view of physical memory.
uint32_t PhysicalToVirtual(uint32_t physical) { return 0xA0000000u | (physical & 0x1FFFFFFFu); }

// GPU packet operands refer to physical memory as seen by the command processor.
const uint32_t* PhysicalWords(uint32_t address, uint32_t count) {
  address &= 0x1FFFFFFFu;
  auto* kernel = rex::system::kernel_state();
  if (!kernel || !kernel->memory() || count > (0x20000000u - address) / sizeof(uint32_t)) {
    return nullptr;
  }
  return kernel->memory()->TranslatePhysical<const uint32_t*>(address);
}

uint32_t ConstantBase(uint32_t type) {
  switch (type) {
    case 0: return kFloatConstants;
    case 1: return kFetchConstants;
    case 2: return kBoolLoopConstants;
    case 3: return kBoolLoopConstants + 8;
    case 4: return 0x2000;
    default: return 0;
  }
}

// DRAW_INDX (viz query token, then as DRAW_INDX_2) and DRAW_INDX_2 (VGT_DRAW_INITIATOR, then VGT_DMA_BASE
// and VGT_DMA_SIZE for DMA indices): the command processor writes these registers from the packet
// (ExecutePacketType3Draw). `p` is the first payload dword, `count` the payload size.
void ScanDraw(const uint8_t* base, uint32_t opcode, uint32_t p, uint32_t count, PacketScan& out) {
  uint32_t q = p + (opcode == 0x22 ? 4 : 0), q_end = p + 4 * count;
  if (q + 4 <= q_end) {
    uint32_t initiator = Load32(base, q);
    out.writes.emplace_back(kVgtDrawInitiator, initiator);
    if (((initiator >> 6) & 3) == 0 && q + 12 <= q_end) {  // source_select kDMA
      out.writes.emplace_back(kVgtDmaBase, Load32(base, q + 4));
      out.writes.emplace_back(kVgtDmaSize, Load32(base, q + 8));
    }
  }
  out.draw_marks.push_back({uint32_t(out.writes.size()), uint32_t(out.loads.size()), uint32_t(out.shader_loads.size())});
  ++out.draws;
}

// A draw's flush writes its dirty float constant groups and the bool and loop constants as packets; the tracker
// takes those from the shadow instead (Apply). With `skip_constants` (a draw's scan) they are left out: in GRAW about
// 165 of a draw's 200 register writes, mostly the bone matrices (D72).
bool SkippedConstants(bool skip_constants, uint32_t reg, uint32_t count) {
  return skip_constants && ((reg >= kFloatConstants && reg + count <= kFloatConstants + kFloatDwords) ||
                            (reg >= kBoolLoopConstants && reg + count <= kBoolLoopConstants + kBoolLoopDwords));
}

// UFC3MONS: the PFP's BIN_SELECT and BIN_MASK (SET_BIN_SELECT/SET_BIN_MASK and their _LO/_HI forms), kept across calls in
// command buffer order, as the SDK's command processor keeps them. A type 3 packet with the predicate bit runs only when
// BIN_SELECT & BIN_MASK != 0 (CommandProcessor::ExecutePacketType3). UFC 3 writes BIN_MASK_LO with SetPredication's mask
// (dev+12956) and predicates every draw: in a fight 1109 of ~1535 draw calls a frame never reach the GPU; drawn anyway,
// unlit duplicates covered the shaded floor and fighters (no floor shadow, flat lighting on the ground).
uint64_t g_bin_select = 0xFFFFFFFFull, g_bin_mask = 0xFFFFFFFFull;
}  // namespace
uint64_t TrackerBinSelect() { return g_bin_select; }
uint64_t TrackerBinMask() { return g_bin_mask; }
namespace {

// `copy_microcode`: a shader load's microcode is copied (a scan when a segment ends: the library may reuse its
// memory before the call returns); otherwise it is read where it is, before the call returns (D72).
void ScanPackets(const uint8_t* base, uint32_t begin, uint32_t end, PacketScan& out, int depth,
                 bool skip_constants, bool copy_microcode) {
  uint32_t p = begin;
  while (p + 4 <= end) {
    uint32_t header = Load32(base, p);
    p += 4;
    if (!header) continue;
    switch (header >> 30) {
      case 0: {
        uint32_t count = ((header >> 16) & 0x3FFF) + 1;
        uint32_t reg = header & 0x7FFF;
        bool one = (header >> 15) & 1;
        if (p + 4 * count > end) return void(out.complete = false);
        if (!SkippedConstants(skip_constants, reg, one ? 1 : count)) {
          for (uint32_t i = 0; i < count; ++i) out.writes.emplace_back(one ? reg : reg + i, Load32(base, p + 4 * i));
        }
        p += 4 * count;
        break;
      }
      case 1:
        if (p + 8 > end) return void(out.complete = false);
        out.writes.emplace_back(header & 0x7FF, Load32(base, p));
        out.writes.emplace_back((header >> 11) & 0x7FF, Load32(base, p + 4));
        p += 8;
        break;
      case 2:
        break;
      case 3: {
        uint32_t opcode = (header >> 8) & 0x7F;
        uint32_t count = ((header >> 16) & 0x3FFF) + 1;
        if (p + 4 * count > end) return void(out.complete = false);
        if (REXCVAR_GET(native_x_renderer_bin_predication)) {
          // UFC3MONS: the bin registers, and packets the GPU skips by them (see g_bin_select).
          switch (opcode) {
            case 0x50:  // SET_BIN_MASK (hi, lo)
              if (count >= 2) g_bin_mask = (uint64_t(Load32(base, p)) << 32) | Load32(base, p + 4);
              break;
            case 0x51:  // SET_BIN_SELECT (hi, lo)
              if (count >= 2) g_bin_select = (uint64_t(Load32(base, p)) << 32) | Load32(base, p + 4);
              break;
            case 0x60:
              g_bin_mask = (g_bin_mask & 0xFFFFFFFF00000000ull) | Load32(base, p);
              break;
            case 0x61:
              g_bin_mask = (g_bin_mask & 0xFFFFFFFFull) | (uint64_t(Load32(base, p)) << 32);
              break;
            case 0x62:
              g_bin_select = (g_bin_select & 0xFFFFFFFF00000000ull) | Load32(base, p);
              break;
            case 0x63:
              g_bin_select = (g_bin_select & 0xFFFFFFFFull) | (uint64_t(Load32(base, p)) << 32);
              break;
            default:
              break;
          }
          if ((header & 1) && !(g_bin_select & g_bin_mask)) {
            ++out.bin_skipped;
            p += 4 * count;
            break;
          }
        }
        if ((header & 1) && (opcode == 0x22 || opcode == 0x36)) {
          // The XDK bin-predicates every draw packet, tiled or not (the GPU runs it in each bin it
          // touches); the draw is the same in every bin.
          ++out.predicated;
          ScanDraw(base, opcode, p, count, out);
        } else if (header & 1) {
          ++out.predicated;  // bin-predicated: per tile
          if (opcode == 0x2D) {  // SET_CONSTANT
            uint32_t ot = Load32(base, p);
            uint32_t reg = ConstantBase((ot >> 16) & 0xFF) + (ot & 0x7FF);
            for (uint32_t i = 1; i < count; ++i) out.predicated_writes.emplace_back(reg + i - 1, Load32(base, p + 4 * i));
          }
        } else {
          switch (opcode) {
            case 0x2D: {  // SET_CONSTANT
              uint32_t ot = Load32(base, p);
              uint32_t reg = ConstantBase((ot >> 16) & 0xFF) + (ot & 0x7FF);
              if (SkippedConstants(skip_constants, reg, count - 1)) break;
              for (uint32_t i = 1; i < count; ++i) out.writes.emplace_back(reg + i - 1, Load32(base, p + 4 * i));
              break;
            }
            case 0x55:    // SET_CONSTANT2
            case 0x56: {  // SET_SHADER_CONSTANTS
              uint32_t reg = Load32(base, p) & 0xFFFF;
              if (SkippedConstants(skip_constants, reg, count - 1)) break;
              for (uint32_t i = 1; i < count; ++i) out.writes.emplace_back(reg + i - 1, Load32(base, p + 4 * i));
              break;
            }
            case 0x2F: {  // LOAD_ALU_CONSTANT
              if (count < 3) return void(out.complete = false);
              const uint32_t address = Load32(base, p) & 0x1FFFFFFF;
              const uint32_t ot = Load32(base, p + 4);
              const uint32_t size = Load32(base, p + 8) & 0xFFF;
              const uint32_t reg = ConstantBase((ot >> 16) & 0xFF) + (ot & 0x7FF);
              const auto* values = PhysicalWords(address, size);
              if (!values) return void(out.complete = false);
              for (uint32_t i = 0; i < size; ++i) {
                out.loads.emplace_back(reg + i, std::byteswap(values[i]));
              }
              break;
            }
            case 0x27:    // IM_LOAD
            case 0x2B: {  // IM_LOAD_IMMEDIATE: the microcode follows in the packet
              if (count < 2) return void(out.complete = false);
              uint32_t type = Load32(base, p);
              uint32_t start_size = Load32(base, p + 4);
              bool immediate = opcode == 0x2B;
              uint32_t address = immediate ? p + 8 : PhysicalToVirtual(type & ~3u);
              uint32_t dwords = start_size & 0xFFFF;
              if (immediate && dwords > count - 2) dwords = count - 2;
              if (copy_microcode) {
                const auto* ucode = immediate ? reinterpret_cast<const uint32_t*>(GuestPointer(base, address))
                                             : PhysicalWords(address, dwords);
                if (!ucode) return void(out.complete = false);
                out.shader_loads.push_back(
                    {type & 3, address, dwords, p - 4, immediate, uint32_t(out.shader_ucode.size())});
                out.shader_ucode.insert(out.shader_ucode.end(), ucode, ucode + dwords);
              } else {
                out.shader_loads.push_back({type & 3, address, dwords, p - 4, immediate, PacketScan::kInGuestMemory});
              }
              break;
            }
            case 0x3F: {  // INDIRECT_BUFFER: the library's prebuilt buffers
              uint32_t target = PhysicalToVirtual(Load32(base, p));
              uint32_t length = Load32(base, p + 4) & 0xFFFFF;
              ++out.indirect;
              if (depth == 0) {
                ScanPackets(base, target, target + 4 * length, out, depth + 1, skip_constants, copy_microcode);
              }
              break;
            }
            case 0x22:  // DRAW_INDX
            case 0x36:  // DRAW_INDX_2
              ScanDraw(base, opcode, p, count, out);
              break;
            default:
              break;
          }
        }
        p += 4 * count;
        break;
      }
    }
  }
}

// Float constant group g is bit 63 - g of its dirty mask: reversed, bit g.
uint64_t BitReverse(uint64_t v) {
#if defined(__clang__)
  return __builtin_bitreverse64(v);
#else
  uint64_t r = 0;
  for (int i = 0; i < 64; ++i, v >>= 1) r = (r << 1) | (v & 1);
  return r;
#endif
}

// The dirty fetch slots as bits by slot (bit s = slot s): slot s is bit slot0_bit - s of the mask.
uint32_t DirtySlots(uint64_t mask, uint32_t slot0_bit) { return uint32_t(BitReverse(mask << (63 - slot0_bit))); }

}  // namespace

bool DeviceLayoutComplete(const DeviceLayout& d, const char* feature) {
  std::string missing;
  auto need = [&](uint32_t offset, const char* name) {
    if (offset == kUnknown) missing += fmt::format("{}{}", missing.empty() ? "" : ", ", name);
  };
  need(d.command_buffer_write, "command_buffer_write");
  need(d.vs_constants_dirty, "vs_constants_dirty");
  need(d.ps_constants_dirty, "ps_constants_dirty");
  need(d.fetch_constants_dirty, "fetch_constants_dirty");
  if (d.fetch_dirty_slot0_bit < 31 || d.fetch_dirty_slot0_bit > 63) need(kUnknown, "fetch_dirty_slot0_bit");
  need(d.fetch_constants, "fetch_constants");
  need(d.vs_float_constants, "vs_float_constants");
  need(d.ps_float_constants, "ps_float_constants");
  need(d.bool_loop_constants, "bool_loop_constants");
  if (missing.empty()) return true;
  REXLOG_WARN("[native_x_renderer] {}: the profile's device layout lacks {}; off", feature, missing);
  return false;
}

void PacketScan::Clear() {
  writes.clear();
  predicated_writes.clear();
  loads.clear();
  shader_loads.clear();
  bin_skipped = 0;
  shader_ucode.clear();
  draws = indirect = predicated = 0;
  draw_marks.clear();
  complete = true;
}

const StateTracker::Program StateTracker::kNoProgram{};

StateTracker::StateTracker(const Profile& profile)
    : profile_(profile), registers_(std::make_unique<rex::graphics::RegisterFile>()) {
  for (const auto& g : profile_.device.register_groups) {
    uint32_t run = 0;
    for (uint32_t i = 0; i <= g.count; ++i) {
      if (i < g.count && !IsPacketRegister(g.first_register + i)) continue;
      if (i > run) shadow_runs_.push_back({g.first_register + run, g.offset + 4 * run, i - run});
      run = i + 1;
    }
  }
  // Runs close together in device memory share a span (D140).
  for (size_t i = 0; i < shadow_runs_.size(); ++i) {
    const ShadowRun& run = shadow_runs_[i];
    ShadowSpan* span = run_spans_.empty() ? nullptr : &run_spans_.back();
    if (!span || run.offset < span->offset + span->size || run.offset - (span->offset + span->size) > 64) {
      span = &run_spans_.emplace_back();
      span->offset = run.offset;
      span->first_run = i;
    }
    span->size = run.offset + 4 * run.count - span->offset;
    ++span->run_count;
  }
  for (ShadowSpan& span : run_spans_) span.seen.assign(span.size, 0);
  bool_loop_seen_.assign(4 * kBoolLoopDwords, 0);
  in_shadow_run_.assign((rex::graphics::RegisterFile::kRegisterCount + 63) / 64, 0);
  for (const ShadowRun& run : shadow_runs_) {
    for (uint32_t r = run.first_register; r < run.first_register + run.count; ++r) {
      if (r < rex::graphics::RegisterFile::kRegisterCount) in_shadow_run_[r >> 6] |= uint64_t(1) << (r & 63);
    }
  }
  image_ = std::make_unique<uint32_t[]>(rex::graphics::RegisterFile::kRegisterCount);
  Reset();
}

StateTracker::~StateTracker() = default;

const uint32_t* StateTracker::values() const { return registers_->values; }

void StateTracker::Reset() {
  std::fill(std::begin(registers_->values), std::end(registers_->values), 0u);
  // Both files start zeroed: the tracker's and the renderer's, which the records build (D73).
  std::fill_n(image_.get(), rex::graphics::RegisterFile::kRegisterCount, 0u);
  initialized_ = false;
  fetch_overridden_ = {};
  programs_ = {};
  loaded_at_ = {};
  record_.Clear();
  applied_to_ = 0;
  inline_begin_ = {};
}

void StateTracker::Enter(Call call, uint32_t device, const uint8_t* base, bool nested) {
  Pending& p = stack_.emplace_back();
  const DeviceLayout& d = profile_.device;
  if (nested) {
    // A new command buffer segment inside the tracked call: read the finished segment's packets now (the
    // library may reuse its memory before the call returns); the call's packets continue elsewhere. The
    // library moves to a new segment in KickSegment, and in NewSegment, which KickSegment calls and the
    // library's reservation may call again: whatever comes first reads up to the write pointer. A segment
    // change inside another one reads nothing: what the outer one wrote is its own bookkeeping (POTCAWE: the
    // segment's fence; GRAW: the fence and a submission record past the submitted range, not packets).
    Pending& outer = stack_.front();
    if ((call == Call::kKickSegment || call == Call::kNewSegment) && outer.active) {
      p.kick = true;
      bool inside_segment_change = false;
      for (size_t i = 1; i + 1 < stack_.size(); ++i) inside_segment_change |= stack_[i].kick;
      if (inside_segment_change) return;
      uint32_t segment_end = Load32(base, outer.device + d.command_buffer_write) + 4;
      if (segment_end >= outer.scan_from && segment_end - outer.scan_from < 0x400000) {
        ScanPackets(base, outer.scan_from, segment_end, scan_, 0, outer.draw, true);
        outer.scan_from = segment_end;
      } else {
        scan_.complete = false;
      }
    }
    return;
  }
  bool device_call = Info(call).device;
  if (!device_call && !((Info(call).flags & kPackets) && last_device_)) return;
  if (device_call) last_device_ = device;
  // A segment change outside any tracked call reads nothing either: it writes only the old segment's bookkeeping
  // (GH Aerosmith: INVALIDATE_STATE and two EVENT_WRITE_SHD marks), and the write pointer then stands past padding to
  // the next 32 bytes that was never written: packets from the ring's last lap, which the GPU does not execute. Read
  // as packets, they set registers to old values, now and then a whole frame's window scissor (D102).
  if (call == Call::kKickSegment || call == Call::kNewSegment) {
    if (REXCVAR_GET(native_x_renderer_gap_across_kicks) && last_device_) {
      // UFC3MONS (D147): what the game wrote since the last tracked call, up to the write pointer as the kick finds
      // it, is real packets (UFC 3's prebuilt command buffers: the gym's walls, ceiling and banners); read now. The
      // kick's own dwords and its padding (D102) come after it and are skipped: the gap resumes where the kick
      // leaves the write pointer (Leave).
      p.outer_kick = true;
      p.device = last_device_;
      ScanGap(Load32(base, last_device_ + d.command_buffer_write) + 4, base, call);  // p is not used after it
    }
    gap_from_ = 0;
    return;
  }
  device = device_call ? device : last_device_;
  // The dirty masks matter to draws, and to an inline draw's begin, whose flush its end draws with.
  bool draw = Info(call).flags & kDraw;
  uint64_t vs_dirty = 0, ps_dirty = 0, fetch_dirty = 0;
  if (draw || (Info(call).flags & kInlineBegin)) {
    vs_dirty = Load64(base, device + d.vs_constants_dirty);
    ps_dirty = Load64(base, device + d.ps_constants_dirty);
    fetch_dirty = Load64(base, device + d.fetch_constants_dirty);
  }
  if (Info(call).flags & kInlineBegin) {
    // Its flush commits its packets (state, programs) as usual, and this call reads them; its fetch constant
    // and draw packets stay after the write pointer until EndVertices commits them. EndVertices is the draw,
    // with the dirty masks this call's flush sees now.
    inline_begin_ = {true, vs_dirty, ps_dirty, fetch_dirty, device, 0};
  }
  if ((Info(call).flags & kInlineEnd) && inline_begin_.pending) {
    vs_dirty = inline_begin_.vs_dirty;
    ps_dirty = inline_begin_.ps_dirty;
    fetch_dirty = inline_begin_.fetch_dirty;
    inline_begin_.pending = false;
  }
  p.active = true;
  p.draw = draw;
  p.device = device;
  // The write pointer holds the address of the last dword written (the library writes with stwu): the
  // call's packets start right after it.
  p.begin = Load32(base, p.device + d.command_buffer_write) + 4;
  ScanGap(p.begin, base, call);
  p.scan_from = p.begin;
  p.vs_dirty = vs_dirty;
  p.ps_dirty = ps_dirty;
  p.fetch_dirty = fetch_dirty;
  scan_.Clear();
}

uint32_t StateTracker::EnterLean(uint32_t device, const uint8_t* base) {
  last_device_ = device;
  uint32_t begin = Load32(base, device + profile_.device.command_buffer_write) + 4;
  ScanGap(begin, base, Call::kCount);
  return begin;
}

// UFC3MONS: packets between the last tracked call's end and this call's start were written by code that is not hooked.
// UFC 3 runs prebuilt command buffers there (INDIRECT_BUFFER: in the fighters' intro a 45-draw and a 9-draw buffer with
// about 4400 register writes, three 24-draw ones every frame): the gym's walls and ceiling, with their lights in float
// constants the next draw's flush no longer marks dirty. Unread, the walls were missing (black) and the draws after
// them kept stale lights. They are applied before the call as the GPU runs them, and each draw goes to the renderer
// with the state set for it. Only within one segment and a short gap: a segment change resets it (past the write
// pointer stand the ring's old packets, D102).
void StateTracker::ScanGap(uint32_t begin, const uint8_t* base, Call call) {
  uint32_t from = gap_from_;
  gap_from_ = 0;
  if (!from || !initialized_ || begin <= from || begin - from >= 0x10000) return;
  gap_scan_.Clear();
  ScanPackets(base, from, begin, gap_scan_, 0, false, false);
  // In order: each draw's writes, loads and programs, then the draw; then what follows the last draw.
  size_t w = 0, l = 0, programs = 0;
  auto apply_to = [&](size_t w_end, size_t l_end, size_t programs_end) {
    for (; w < w_end; ++w) ApplyPacketWrite(gap_scan_.writes[w].first, gap_scan_.writes[w].second);
    for (; l < l_end; ++l) {
      if (gap_scan_.loads[l].first < rex::graphics::RegisterFile::kRegisterCount) {
        SendValue(gap_scan_.loads[l].first, gap_scan_.loads[l].second);
      }
    }
    ApplyShaderLoads(gap_scan_, programs, programs_end, call, base);
    programs = programs_end;
  };
  if (gap_draw_handler_) {
    for (const PacketScan::DrawMark& mark : gap_scan_.draw_marks) {
      apply_to(mark.writes, mark.loads, mark.shader_loads);
      FinishRecord();
      TrackedCall draw;
      draw.call = Call::kDrawIndexedVertices;
      draw.draw = true;
      draw.device = last_device_;
      draw.begin = GpuAddress(from);
      draw.end = GpuAddress(begin);
      draw.scan = &gap_scan_;
      gap_draw_handler_(draw, *this, base);
    }
  }
  apply_to(gap_scan_.writes.size(), gap_scan_.loads.size(), gap_scan_.shader_loads.size());
  FinishRecord();
}

void StateTracker::PromoteLean(uint32_t device, uint32_t begin) {
  Pending& p = stack_.emplace_back();
  p.active = true;
  p.device = device;
  p.begin = begin;
  p.scan_from = begin;
  scan_.Clear();
}

const TrackedCall* StateTracker::LeaveLean(Call call, uint32_t device, uint32_t begin, const uint8_t* base) {
  uint32_t end = Load32(base, device + profile_.device.command_buffer_write) + 4;
  if (end == begin && initialized_) {
    gap_from_ = end;
    return nullptr;
  }
  PromoteLean(device, begin);
  return Leave(call, base, false);
}

const TrackedCall* StateTracker::TakeCommittedInlineDraw(const uint8_t* base) {
  InlineBegin& b = inline_begin_;
  if (!b.pending || !b.end) return nullptr;
  uint32_t end = b.end;
  b.pending = false;
  b.end = 0;
  uint32_t write = Load32(base, b.device + profile_.device.command_buffer_write);
  if (write > end && write - end < 0x10000) {
    // The game committed the draw and wrote packets of its own after it, before this call: the write pointer is
    // past the draw's end, in the same segment (D88; Kameo: an inlined cache coherency sequence for a buffer the
    // CPU wrote, COHER_SIZE / COHER_BASE / COHER_STATUS and a WAIT_REG_MEM). Those packets are not read.
    static std::atomic<bool> logged_after{false};
    if (!logged_after.exchange(true)) {
      REXLOG_INFO("[native_x_renderer] an inline draw was followed by {} bytes of the game's own packets before the "
                  "next device call: drawn (D88)", write - end);
    }
  } else if (write != end) {
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true)) {
      REXLOG_WARN("[native_x_renderer] an inline draw was not committed before the next device call: dropped (D77)");
    }
    return nullptr;
  }
  last_.call = Call::kEndVertices;
  return &last_;
}

const TrackedCall* StateTracker::Leave(Call call, const uint8_t* base, bool nested) {
  Pending p = std::move(stack_.back());
  stack_.pop_back();
  const DeviceLayout& d = profile_.device;
  if (p.kick && !stack_.empty()) {
    // The new segment: the call's next packets start after the write pointer.
    Pending& outer = stack_.front();
    outer.scan_from = Load32(base, outer.device + d.command_buffer_write) + 4;
    return nullptr;
  }
  if (p.outer_kick && stack_.empty()) {
    // UFC3MONS (D147): the game's packets after the kick start past the write pointer it left (aligned, D102).
    gap_from_ = Load32(base, p.device + d.command_buffer_write) + 4;
    return nullptr;
  }
  if (nested || !p.active) return nullptr;

  // The packets of the call's last segment (the earlier ones were read when the segments ended).
  uint32_t end = Load32(base, p.device + d.command_buffer_write) + 4;
  bool draw = p.draw;
  bool held = false;
  if ((Info(call).flags & kInlineBegin) && d.inline_draw_end != kUnknown && inline_begin_.pending) {
    // A game that commits its inline draws itself (an inlined EndVertices, D77): the begin is the draw, tracked
    // now with the state its flush uploaded and its fetch constant and draw packets, which follow the write
    // pointer up to the dword it saved for EndVertices; it is handed on once the game commits it
    // (TakeCommittedInlineDraw), its vertices filled by then.
    uint32_t inline_end = Load32(base, p.device + d.inline_draw_end);
    if (inline_end >= end && inline_end - end < 0x10000) {
      inline_begin_.end = inline_end;
      end = inline_end + 4;
      draw = true;
      held = true;
    }
  }
  gap_from_ = end;
  // A setter that only wrote the shadow (D72): nothing to read or apply. One that moved to another segment wrote
  // packets (begin != scan_from).
  if (skip_empty_calls_ && !draw && end == p.begin && p.scan_from == p.begin && initialized_) return nullptr;
  if (end >= p.scan_from && end - p.scan_from < 0x400000) {
    ScanPackets(base, p.scan_from, end, scan_, 0, draw, false);
  } else {
    scan_.complete = false;
  }

  Gather(p, call, draw, base);

  last_.call = call;
  last_.draw = draw;
  last_.device = p.device;
  last_.begin = GpuAddress(p.begin);
  last_.end = GpuAddress(end);
  last_.scan = &scan_;
  return held ? nullptr : &last_;
}

void RegisterRecord::Value(uint32_t reg, uint32_t value) {
  if (values_at_ < data.size()) {
    uint32_t count = data[values_at_] & 0xFFFFFF;
    if (data[values_at_ + 1] + count == reg && values_at_ + 2 + count == data.size()) {
      ++data[values_at_];
      data.push_back(value);
      return;
    }
  }
  values_at_ = data.size();
  data.push_back((uint32_t(kValues) << 24) | 1);
  data.push_back(reg);
  data.push_back(value);
}

void ApplyRecord(const uint32_t* record, size_t size, uint32_t* registers, uint64_t* constants_version) {
  for (const uint32_t *p = record, *end = record + size; p + 2 <= end;) {
    uint32_t kind = p[0] >> 24, count = p[0] & 0xFFFFFF;
    uint32_t* dst = registers + p[1];
    if (constants_version && count) {
      constexpr uint32_t kVertex = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_000_X,
                         kPixel = rex::graphics::XE_GPU_REG_SHADER_CONSTANT_256_X, kEnd = kPixel + 1024;
      const uint32_t first = p[1], end_register = first + count;
      if (first < kPixel && end_register > kVertex) ++constants_version[0];
      if (first < kEnd && end_register > kPixel) ++constants_version[1];
      if (first < kVertex || end_register > kEnd) {
        bool other = false;
        for (uint32_t i = 0; i < count && !other; ++i) {
          const uint32_t reg = first + i, value = kind == RegisterRecord::kShadow ? std::byteswap(p[2 + i]) : p[2 + i];
          other = dst[i] != value && !IsDrawRange(reg) && (reg < kVertex || reg >= kEnd);
        }
        constants_version[2] += other;
      }
    }
    p += 2;
    if (kind == RegisterRecord::kShadow) {
      for (uint32_t i = 0; i < count; ++i) dst[i] = std::byteswap(p[i]);
    } else {
      std::memcpy(dst, p, size_t(count) * sizeof(uint32_t));
    }
    p += count;
  }
}

bool StateTracker::LastWrite(uint32_t reg, uint32_t& value) const {
  for (auto it = scan_.writes.rbegin(); it != scan_.writes.rend(); ++it) {
    if (it->first == reg) {
      value = it->second;
      return true;
    }
  }
  return false;
}

void StateTracker::Send(uint32_t first_register, const uint8_t* source, uint32_t count) {
  const uint32_t* src = reinterpret_cast<const uint32_t*>(source);
  uint32_t* image = image_.get() + first_register;
  // Blocks of up to 16 dwords, compared without a call (most are a few dwords: render state runs, fetch slots). A
  // whole block as eight 64-bit words (D139: the generic loop's bounds and tails were most of its time).
  auto same = [&](uint32_t i, uint32_t n) {
    if (n == 16) {
      uint64_t a[8], b[8];
      std::memcpy(a, src + i, sizeof(a));
      std::memcpy(b, image + i, sizeof(b));
      uint64_t difference = 0;
      for (size_t k = 0; k < 8; ++k) difference |= a[k] ^ b[k];
      return difference == 0;
    }
    uint32_t difference = 0;
    for (size_t k = 0; k < n; ++k) difference |= src[i + k] ^ image[i + k];
    return difference == 0;
  };
  for (uint32_t i = 0; i < count;) {
    uint32_t n = std::min(16u, count - i);
    if (same(i, n)) {
      i += n;
      continue;
    }
    uint32_t start = i;
    for (i += n; i < count; i += n) {
      n = std::min(16u, count - i);
      if (same(i, n)) break;
    }
    std::memcpy(image + start, src + start, 4 * size_t(i - start));
    record_.Shadow(first_register + start, src + start, i - start);
  }
}

void StateTracker::SendValue(uint32_t reg, uint32_t value) {
  uint32_t big_endian = std::byteswap(value);
  if (image_[reg] == big_endian) return;
  image_[reg] = big_endian;
  record_.Value(reg, value);
  // The image of a register a draw takes from the shadow no longer matches what the draws saw (D140).
  if ((in_shadow_run_[reg >> 6] >> (reg & 63)) & 1) runs_stale_ = true;
  if (reg - kBoolLoopConstants < kBoolLoopDwords) bool_loop_stale_ = true;
}

bool StateTracker::SameAsSeen(const uint8_t* source, std::vector<uint8_t>& seen) {
  const size_t size = seen.size();
  uint8_t* dst = seen.data();
  size_t i = 0;
  auto differ = [&](size_t n) {
    uint64_t a[8], b[8], difference = 0;
    std::memcpy(a, source + i, n);
    std::memcpy(b, dst + i, n);
    for (size_t k = 0; k < n / 8; ++k) difference |= a[k] ^ b[k];
    return difference != 0;
  };
  bool same = true;
  for (; i + 64 <= size; i += 64) {
    if (differ(64)) {
      same = false;
      break;
    }
  }
  for (; same && i + 8 <= size; i += 8) {
    if (differ(8)) same = false;
    if (!same) break;
  }
  if (same && i < size && std::memcmp(source + i, dst + i, size - i) != 0) same = false;
  if (!same) std::memcpy(dst + i, source + i, size - i);
  return same;
}

void StateTracker::Gather(const Pending& p, Call call, bool draw, const uint8_t* base) {
  const DeviceLayout& d = profile_.device;
  const uint8_t* device = GuestPointer(base, p.device);
  auto shadow = [&](uint32_t offset) { return Load32(base, p.device + offset); };

  if (!initialized_) {
    // The first call: start from the shadow. Literal constants loaded before are unknown until the
    // shaders that use them are bound again.
    for (const auto& g : d.register_groups) {
      if (g.count) Send(g.first_register, device + g.offset, g.count);
    }
    Send(kFetchConstants, device + d.fetch_constants, kFetchDwords);
    Send(kFloatConstants, device + d.vs_float_constants, 1024);
    Send(kFloatConstants + kPixelConstantsDword, device + d.ps_float_constants, 1024);
    Send(kBoolLoopConstants, device + d.bool_loop_constants, kBoolLoopDwords);
    fetch_overridden_ = {};
    runs_stale_ = bool_loop_stale_ = true;
    initialized_ = true;
  }

  if (draw) {
    // The flush uploads the dirty float constant groups (4 vec4 each) from the shadow, before the program
    // flush loads the literals. Group g is bit 63 - g; consecutive groups go together.
    auto send_groups = [&](uint64_t dirty, uint32_t first_register, uint32_t offset) {
      for (uint64_t groups = BitReverse(dirty); groups;) {
        uint32_t g = uint32_t(std::countr_zero(groups));
        uint32_t n = uint32_t(std::countr_one(groups >> g));
        Send(first_register + 16 * g, device + offset + 64 * g, 16 * n);
        groups = n + g >= 64 ? 0 : groups & (~uint64_t(0) << (g + n));
      }
    };
    send_groups(p.vs_dirty, kFloatConstants, d.vs_float_constants);
    send_groups(p.ps_dirty, kFloatConstants + kPixelConstantsDword, d.ps_float_constants);
    // A fetch slot flushed from the shadow loses what packets wrote there before.
    for (uint32_t slots = DirtySlots(p.fetch_dirty, d.fetch_dirty_slot0_bit); slots; slots &= slots - 1) {
      uint32_t slot = uint32_t(std::countr_zero(slots));
      for (uint32_t i = 0; i < 6; ++i) SetOverridden(6 * slot + i, false);
    }
  }

  for (const auto& [reg, value] : scan_.writes) {
    if (reg >= rex::graphics::RegisterFile::kRegisterCount) continue;
    // A draw's render state is the shadow's, sent below over whatever its packets wrote (D139: those writes were
    // compared and recorded first, for nothing).
    if (draw && ((in_shadow_run_[reg >> 6] >> (reg & 63)) & 1)) continue;
    if (reg >= kFloatConstants && reg < kFloatConstants + kFloatDwords) {
      // A draw's float constant writes are its flush, taken from the shadow above (and left out of its scan).
      if (!draw) SendValue(reg, value);
    } else if (reg >= kFetchConstants && reg < kFetchConstants + kFetchDwords) {
      uint32_t dw = reg - kFetchConstants;
      if (!draw || value != shadow(d.fetch_constants + 4 * dw)) {
        fetch_override_[dw] = value;
        SetOverridden(dw, true);
      } else {
        // The draw's flush wrote the shadow's value: the slot comes from the shadow again, even if its dirty
        // bit was set during the flush (GRAW's flush writes the stream fetch constants and marks them then).
        SetOverridden(dw, false);
      }
      SendValue(reg, value);
    } else {
      SendValue(reg, value);
    }
  }
  for (const auto& [reg, value] : scan_.loads) {
    if (reg < rex::graphics::RegisterFile::kRegisterCount) SendValue(reg, value);
  }
  ApplyShaderLoads(scan_, 0, scan_.shader_loads.size(), call, base);

  if (draw) {
    // Render state, bool and loop constants: the shadow, as the draw left it.
    // Unchanged since the last draw, with the image as that draw left it: nothing to send (D140).
    for (ShadowSpan& span : run_spans_) {
      if (SameAsSeen(device + span.offset, span.seen) && !runs_stale_) continue;
      for (size_t i = span.first_run; i < span.first_run + span.run_count; ++i) {
        const ShadowRun& run = shadow_runs_[i];
        Send(run.first_register, device + run.offset, run.count);
      }
    }
    runs_stale_ = false;
    // Fetch constants: the slots the draw's flush uploads (dirty when the call started) take the shadow's
    // values; the others keep what the GPU has, which is what the shadow held when they were last flushed (D72).
    // A slot the flush dirties as it goes (GRAW's streams) is in the draw's packets, applied above. Then what
    // packets wrote outside the flush.
    for (uint32_t slots = DirtySlots(p.fetch_dirty, d.fetch_dirty_slot0_bit); slots;) {
      uint32_t slot = uint32_t(std::countr_zero(slots));
      uint32_t n = uint32_t(std::countr_one(slots >> slot));
      Send(kFetchConstants + 6 * slot, device + d.fetch_constants + 24 * slot, 6 * n);
      slots = slot + n >= 32 ? 0 : slots & (~uint32_t(0) << (slot + n));
    }
    for (uint32_t word = 0; word < 3; ++word) {
      for (uint64_t bits = fetch_overridden_[word]; bits; bits &= bits - 1) {
        uint32_t i = 64 * word + uint32_t(std::countr_zero(bits));
        SendValue(kFetchConstants + i, fetch_override_[i]);
      }
    }
    if (!SameAsSeen(device + d.bool_loop_constants, bool_loop_seen_) || bool_loop_stale_) {
      Send(kBoolLoopConstants, device + d.bool_loop_constants, kBoolLoopDwords);
    }
    bool_loop_stale_ = false;
  }

  FinishRecord();
}

void StateTracker::FinishRecord() {
  if (apply_locally_) {
    ApplyRecord(record_.data.data() + applied_to_, record_.data.size() - applied_to_, registers_->values);
    applied_to_ = record_.data.size();
  }
  if (!keep_record_) {
    record_.Clear();
    applied_to_ = 0;
  }
}

// A register write from packets outside a draw's flush, as Gather applies a call's (not a draw's).
void StateTracker::ApplyPacketWrite(uint32_t reg, uint32_t value) {
  if (reg >= rex::graphics::RegisterFile::kRegisterCount) return;
  if (reg >= kFetchConstants && reg < kFetchConstants + kFetchDwords) {
    uint32_t dw = reg - kFetchConstants;
    fetch_override_[dw] = value;
    SetOverridden(dw, true);
  }
  SendValue(reg, value);
}

void StateTracker::ApplyShaderLoads(const PacketScan& scan, size_t from, size_t to, Call call, const uint8_t* base) {
  for (size_t i = from; i < to; ++i) {
    const auto& load = scan.shader_loads[i];
    if (load.type >= 2) continue;
    // One shared copy per program: the renderer's thread may still draw with the one before (D71). A program
    // loaded before is taken from the cache, without a copy.
    const uint32_t* ucode = scan.shader_ucode.data();
    if (load.ucode_offset == PacketScan::kInGuestMemory) {
      ucode = load.immediate ? reinterpret_cast<const uint32_t*>(GuestPointer(base, load.address))
                             : PhysicalWords(load.address, load.dwords);
    } else if (ucode) {
      ucode += load.ucode_offset;
    }
    if (!ucode) {
      programs_[load.type] = nullptr;
      continue;
    }
    LoadedAt* at = load.immediate ? nullptr : &loaded_at_[((load.address >> 4) ^ (load.address >> 12)) & 255];
    if (at && at->program && at->address == load.address && at->dwords == load.dwords &&
        !std::memcmp(at->program->ucode.data(), ucode, size_t(load.dwords) * sizeof(uint32_t))) {
      programs_[load.type] = at->program;
      continue;
    }
    uint64_t hash = XXH3_64bits(ucode, size_t(load.dwords) * sizeof(uint32_t));
    const Program*& recent = recent_programs_[hash & 255];
    if (recent && recent->hash == hash && recent->ucode.size() == load.dwords && recent->immediate == load.immediate) {
      programs_[load.type] = recent;
      if (at) *at = {load.address, load.dwords, recent};
      continue;
    }
    std::shared_ptr<const Program>& cached = program_cache_[hash];
    if (!cached || cached->ucode.size() != load.dwords || cached->immediate != load.immediate) {
      // One it replaces stays alive: a command may still point at it (D72).
      if (cached) replaced_programs_.push_back(std::move(cached));
      auto program = std::make_shared<Program>();
      program->address = load.address;
      program->ucode.assign(ucode, ucode + load.dwords);
      program->hash = hash;
      program->loaded_by = call;
      program->packet = load.packet;
      program->immediate = load.immediate;
      cached = std::move(program);
    }
    programs_[load.type] = recent = cached.get();
    if (at) *at = {load.address, load.dwords, recent};
  }
}

}  // namespace native_x_renderer
