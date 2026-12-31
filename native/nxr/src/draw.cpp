// NativeXRenderer - see draw.h.

#include "draw.h"
#include "commands.h"

#include "race_pipelines.h"
#include "gpu_passes.h"

#include "device.h"
#include "glsl.h"
#include "guest_memory.h"
#include "guest_textures.h"
#include "pipelines.h"
#include "primitives.h"
#include "shaders.h"
#include "state.h"
#include "storage.h"
#include "targets.h"
#include "textures.h"

#include "GraphicsAccessories.hpp"

#include <rex/bit.h>
#include <rex/types.h>
#include <rex/cvar.h>
#include <rex/graphics/register_file.h>
#include <rex/graphics/registers.h>
#include <rex/graphics/util/draw.h>
#include <rex/logging.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <atomic>
#include <mutex>
#include <unordered_map>

#include <xxhash.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

REXCVAR_DECLARE(int32_t, native_x_renderer_answered);
REXCVAR_DECLARE(int32_t, native_x_renderer_answered_at_once);
REXCVAR_DECLARE(int32_t, native_x_renderer_keep_tracks);
REXCVAR_DECLARE(bool, gpu_allow_invalid_fetch_constants);
  // the SDK's (rex/graphics/flags.h)

REXCVAR_DEFINE_BOOL(native_x_renderer_shadow_anisotropic, false, "NativeXRenderer", "Measuring: the forced anisotropic filter in the shadow maps too");
REXCVAR_DEFINE_STRING(native_x_renderer_dump_memexport, "", "NativeXRenderer",
                      "UFC3MONS diagnostic: an existing folder; the first 8 draws with memory export save their color "
                      "target (raw texels, me-NN-<w>x<h>-f<host format>.bin) and the exported memory (me-NN-export.bin)");
REXCVAR_DEFINE_INT32(native_x_renderer_pipeline_file, -1, "NativeXRenderer",
                     "Compiled pipelines: 0 kept by the driver alone, 1 also in memory, 2 also in a file; -1: the file, but with NVIDIA's own driver, which cannot read it back");
REXCVAR_DEFINE_BOOL(native_x_renderer_lean_draws, true, "NativeXRenderer",
                    "Hydro Thunder: float constants uploaded only when they changed, the index buffer bound once, fewer fences");
REXCVAR_DEFINE_INT32(native_x_renderer_lean_check, 0, "NativeXRenderer",
                     "Test: 1 compares the float constants of every upload saved with the last one made; 2 with one wrong on purpose");
REXCVAR_DEFINE_DOUBLE(native_x_renderer_soft_trails, 0.22, "NativeXRenderer",
                      "Hydro Thunder: the wind trails of a falling boat fade in over this part of their length instead of starting with a "
                      "hard edge beside the boat; 0: as the game draws them");
REXCVAR_DEFINE_BOOL(native_x_renderer_draw_again, true, "NativeXRenderer",
                    "Hydro Thunder: a draw that differs from the last one only in its indices and float constants skips the work already done");
REXCVAR_DEFINE_INT32(native_x_renderer_draw_again_check, 0, "NativeXRenderer",
                     "Test: 1 draws those the long way and compares what they would have used; 2 with one wrong on purpose");
REXCVAR_DEFINE_BOOL(native_x_renderer_fx_fold_verify, false, "NativeXRenderer",
                    "Test: at each draw, the numbers written into our shaders against the constants the game gave");
REXCVAR_DEFINE_BOOL(native_x_renderer_msaa_centroid, true, "NativeXRenderer",
                    "With msaa2 or msaa4, interpolate at covered samples: no bright rim on silhouettes (D151)");
REXCVAR_DEFINE_BOOL(native_x_renderer_shorts_normal_map, true, "NativeXRenderer",
                    "UFC3MONS: shorts without a second normal map use none, instead of the last draw's texture");
REXCVAR_DEFINE_STRING(native_x_renderer_depth_pull,
                      "21f00be57aeca1d7=0.006,679048461106eea8+1f791a050b347bea=0.012", "NativeXRenderer",
                      "UFC3MONS: pixel shader hash[+vertex shader hash]=fraction, comma separated: the draws are tested and "
                      "written as if nearer to the camera by that fraction of their distance (the fighters' cloth shorts "
                      "over the legs and cloth shirts over the shorts, which the cloth simulation lets through; empty = "
                      "off)");
REXCVAR_DEFINE_STRING(native_x_renderer_draw_digest, "", "NativeXRenderer",
                      "UFC3MONS diagnostic: a file; one line per frame with every draw (pixel shader, count, outcome, "
                      "target base, texture look-ups by kind, fetch constants 0-2's base pages), to compare a wrong "
                      "frame with its neighbours");
namespace native_x_renderer {
namespace {
std::mutex g_own_lock;
std::unordered_map<uint64_t, uint32_t> g_own_shaders;
std::atomic<uint32_t> g_own_version{0};
struct OwnPair {
  uint64_t game;
  std::vector<uint32_t> ucode;
  bool urgent;
};
std::vector<OwnPair> g_own_pairs;  // not seen by the renderer's thread yet
std::atomic<bool> g_own_waiting{false}, g_own_held{false};
std::atomic<uint32_t> g_own_track{0};  // one more each time a race ended
std::atomic<uint32_t> g_own_left{0}, g_own_looks{0};  // pipelines of the track's shaders not ready yet, and how often they were counted
std::atomic<bool> g_own_wait{false}, g_bind_held{false};
}  // namespace
bool OwnShadersHeld() { return g_own_held.load(std::memory_order_relaxed); }
void HoldOwnShaders(bool hold) {
  if (g_own_held.exchange(hold, std::memory_order_relaxed) && !hold) g_own_track.fetch_add(1, std::memory_order_relaxed);
}
// The driver compiles a track's pipelines the first time it is loaded, and the draws of those not ready are left out: with an empty
// cache a race began without its rocks for two seconds. The game's thread stops here, so no
// frame comes: the renderer's makes them with nothing else to do (PrepareWhileWaited).
void WaitOwnShaders(uint32_t most_ms) {
  using namespace std::chrono;
  const auto start = steady_clock::now();
  auto seen = start;
  g_bind_held.store(true, std::memory_order_release);
  g_own_wait.store(true, std::memory_order_release);
  const uint32_t first = g_own_looks.load(std::memory_order_acquire);
  uint32_t looks = first, left = 0;
  for (auto now = start; now - start < milliseconds(most_ms) && now - seen < milliseconds(1500); now = steady_clock::now()) {
    if (const uint32_t n = g_own_looks.load(std::memory_order_acquire); n != looks) looks = n, seen = now;
    left = g_own_left.load(std::memory_order_acquire);
    if (looks - first >= 2 && !left && !g_own_waiting.load(std::memory_order_acquire)) break;  // two: one may have counted before the last shader
    std::this_thread::sleep_for(milliseconds(2));
  }
  g_own_wait.store(false, std::memory_order_release);
  REXLOG_INFO("[native_x_renderer] the track waited {} ms for the pipelines of its shaders: {} left, {} looks", duration_cast<milliseconds>(steady_clock::now() - start).count(),
              left, looks - first);
}
std::unordered_map<uint64_t, std::vector<uint32_t>> g_own_fixed;
void OwnShader(const void* microcode, uint32_t bytes, bool water, uint64_t game, bool urgent, const uint32_t* fixed, uint32_t fixed_count) {
  std::lock_guard guard(g_own_lock);
  if (game) {
    OwnPair& pair = g_own_pairs.emplace_back(OwnPair{game, std::vector<uint32_t>(bytes / 4), urgent});
    std::memcpy(pair.ucode.data(), microcode, pair.ucode.size() * 4);
    g_own_waiting.store(true, std::memory_order_release);
  }
  const uint64_t hash = XXH3_64bits(microcode, bytes);
  if (fixed_count) g_own_fixed.try_emplace(hash, fixed, fixed + size_t(fixed_count) * 5);
  if (g_own_shaders.emplace(hash, water ? 2 : 1).second) g_own_version.fetch_add(1, std::memory_order_release);
}
std::string g_draw_digest;  // UFC3MONS: native_x_renderer_draw_digest's line for the frame being drawn
void FlushDrawDigest(uint32_t frame) {
  const std::string& path = REXCVAR_GET(native_x_renderer_draw_digest);
  if (path.empty()) return;
  static std::ofstream out;
  static std::string open_path;
  if (open_path != path) {
    out.close();
    out.open(path, std::ios::app);
    open_path = path;
  }
  out << "F " << frame << g_draw_digest << '\n';
  g_draw_digest.clear();
}
}  // namespace native_x_renderer

REXCVAR_DEFINE_BOOL(native_x_renderer_clip_planes, true, "NativeXRenderer",
                    "Cut draws at the game's user clip planes (reflections at the water level)");
REXCVAR_DEFINE_BOOL(native_x_renderer_log_race_pipelines, false, "NativeXRenderer",
                    "Log the key of each pipeline a draw makes while the game is not loading (race_pipelines.h)");
REXCVAR_DEFINE_INT32(native_x_renderer_draw_log, 0, "NativeXRenderer",
                     "Bring-up: log the first N draws NativeXRenderer processes (primitive, indices, shaders)");
REXCVAR_DEFINE_STRING(native_x_renderer_alpha_to_coverage, "auto", "NativeXRenderer",
                      "Alpha to coverage on targets without MSAA (D69, D114, D138): auto (blend on surfaces the game "
                      "draws with MSAA, dither on those it draws at 1x), blend (the color blended by its alpha, depth "
                      "written where the alpha is at least 0.5: close to the game's MSAA) or dither (the shader's 2x2 "
                      "pattern, as on the console without MSAA; it needs the GPU's sample rate shading, without which "
                      "alpha to coverage is off there)");
REXCVAR_DEFINE_BOOL(native_x_renderer_scale_in_constants, true, "NativeXRenderer",
                    "The translated shaders read the render scale they revert from each draw's constants (read at "
                    "startup, D128): one translation, and so one driver pipeline cache, for every window size and "
                    "internal resolution, and a draw at another scale (reduced, a shadow map, a native copy of the "
                    "screen) reads its pixel position right; false: the scale is written into each translation");

namespace native_x_renderer {
uint64_t TrackerBinSelect();  // UFC3MONS: state.cpp (scan time, not draw time)
uint64_t TrackerBinMask();

using namespace Diligent;
namespace rg = rex::graphics;
namespace xenos = rex::graphics::xenos;
namespace reg = rex::graphics::reg;
namespace draw_util = rex::graphics::draw_util;
using Translator = rg::SpirvShaderTranslator;

// What one draw computed, for the system constants.
struct DrawContext {
  const rg::RegisterFile* regs;
  const rg::PrimitiveProcessor::ProcessingResult* primitives;
  const draw_util::ViewportInfo* viewport;
  bool polygonal;
  uint32_t used_texture_mask;
  bool alpha_to_coverage_blended;  // D69: no dither; a depth-writing draw tests alpha against 0.5
  bool depth_write;
  uint32_t samples;          // of the host target
  RenderScale target_scale;  // the scale of the draw's own target: its pixel position reverts it (D128)
  bool textures_kept;        // the last draw's texture look-ups hold (D139): its swizzles, signs and scales too
};

namespace {

// Registers one draw changes for itself, restored when it returns.
class ScopedRegisters {
 public:
  explicit ScopedRegisters(rg::RegisterFile& registers) : registers_(registers) {}
  ~ScopedRegisters() {
    for (uint32_t i = count_; i-- > 0;) registers_[saved_[i].first] = saved_[i].second;
  }
  void Set(uint32_t index, uint32_t value) {
    saved_[count_++] = {index, registers_[index]};
    registers_[index] = value;
  }

 private:
  rg::RegisterFile& registers_;
  std::array<std::pair<uint32_t, uint32_t>, 8> saved_{};
  uint32_t count_ = 0;
};

// Xenos blend factors to DiligentCore, as the SDK's D3D12 backend maps them: there are no constant alpha
// factors (the constant color is used), and the alpha channel takes the alpha version of color factors.
BLEND_FACTOR BlendFactor(xenos::BlendFactor factor, bool alpha) {
  switch (uint32_t(factor)) {
    case 1: return BLEND_FACTOR_ONE;
    case 4: return alpha ? BLEND_FACTOR_SRC_ALPHA : BLEND_FACTOR_SRC_COLOR;
    case 5: return alpha ? BLEND_FACTOR_INV_SRC_ALPHA : BLEND_FACTOR_INV_SRC_COLOR;
    case 6: return BLEND_FACTOR_SRC_ALPHA;
    case 7: return BLEND_FACTOR_INV_SRC_ALPHA;
    case 8: return alpha ? BLEND_FACTOR_DEST_ALPHA : BLEND_FACTOR_DEST_COLOR;
    case 9: return alpha ? BLEND_FACTOR_INV_DEST_ALPHA : BLEND_FACTOR_INV_DEST_COLOR;
    case 10: return BLEND_FACTOR_DEST_ALPHA;
    case 11: return BLEND_FACTOR_INV_DEST_ALPHA;
    case 12: case 14: return BLEND_FACTOR_BLEND_FACTOR;
    case 13: case 15: return BLEND_FACTOR_INV_BLEND_FACTOR;
    case 16: return BLEND_FACTOR_SRC_ALPHA_SAT;
    default: return BLEND_FACTOR_ZERO;
  }
}

BLEND_OPERATION BlendOp(xenos::BlendOp op) {
  switch (op) {
    case xenos::BlendOp::kSubtract: return BLEND_OPERATION_SUBTRACT;
    case xenos::BlendOp::kMin: return BLEND_OPERATION_MIN;
    case xenos::BlendOp::kMax: return BLEND_OPERATION_MAX;
    case xenos::BlendOp::kRevSubtract: return BLEND_OPERATION_REV_SUBTRACT;
    default: return BLEND_OPERATION_ADD;
  }
}

// Xenos compare functions and stencil operations are DiligentCore's, minus one.
uint8_t Compare(xenos::CompareFunction function) { return uint8_t(uint32_t(function) + 1); }
uint8_t Stencil(xenos::StencilOp op) { return uint8_t(uint32_t(op) + 1); }

// The longest a draw into an offscreen target waits for its translations and pipeline before it is skipped after all
// (D101): a pipeline the driver has never seen takes up to a few hundred milliseconds.
constexpr std::chrono::milliseconds kPipelineWaitLimit{3000};
constexpr double kLongPipelineWaitMs = 50.0;

constexpr uint32_t kBoolLoopConstantsSize = (8 + 32) * 4;
constexpr uint32_t kFetchConstantsSize = 32 * 6 * 4;

RefCntAutoPtr<IBuffer> CreateConstantBuffer(IRenderDevice* device, const char* name, uint32_t size) {
  BufferDesc desc;
  desc.Name = name;
  desc.Size = size;
  desc.Usage = USAGE_DYNAMIC;
  desc.BindFlags = BIND_UNIFORM_BUFFER;
  desc.CPUAccessFlags = CPU_ACCESS_WRITE;
  RefCntAutoPtr<IBuffer> buffer;
  device->CreateBuffer(desc, nullptr, &buffer);
  return buffer;
}

// A dynamic buffer mapped for writing (new memory each time) until the end of the scope.
class MappedBuffer {
 public:
  MappedBuffer(IDeviceContext* context, IBuffer* buffer) : context_(context), buffer_(buffer) {
    context->MapBuffer(buffer, MAP_WRITE, MAP_FLAG_DISCARD, data_);
    mapped_bytes_ += buffer->GetDesc().Size;
  }
  ~MappedBuffer() {
    if (data_) context_->UnmapBuffer(buffer_, MAP_WRITE);
  }
  uint8_t* data() const { return static_cast<uint8_t*>(data_); }
  // UFC3MONS: bytes mapped since the last call, all on the renderer's thread (the dynamic heap's use per frame).
  static uint64_t TakeMappedBytes() { return std::exchange(mapped_bytes_, 0); }

 private:
  static inline uint64_t mapped_bytes_ = 0;
  IDeviceContext* context_;
  IBuffer* buffer_;
  void* data_ = nullptr;
};

// The motion pixel shader (D48): the two positions the motion vertex shader writes, in clip space, to host
// pixels with the viewport's scale (NDC Y up, pixels Y down), from this frame's position to the last frame's.
RefCntAutoPtr<IShader> CreateMotionPixelShader(IRenderDevice* device) {
  std::string source =
      "#version 450\n"
      "layout(set = 0, binding = 0) uniform XeMotionConstants {\n"
      "  vec4 ndc_to_pixels;  // half the viewport's width, minus half its height\n"
      "};\n"
      "layout(location = " + std::to_string(ShaderCache::kMotionPreviousLocation) + ") in vec4 previous_position;\n"
      "layout(location = " + std::to_string(ShaderCache::kMotionCurrentLocation) + ") in vec4 current_position;\n"
      "layout(location = 0) out vec2 out_motion;\n"
      "void main() {\n"
      "  out_motion = (previous_position.xy / previous_position.w - current_position.xy / current_position.w) *\n"
      "               ndc_to_pixels.xy;\n"
      "}\n";
  RefCntAutoPtr<IShader> shader;
  std::vector<uint32_t> spirv = CompileGlsl(GlslStage::kPixel, source, "NativeXRenderer motion PS");
  if (spirv.empty()) return shader;
  ShaderCreateInfo info;
  info.Desc.Name = "NativeXRenderer motion PS";
  info.Desc.ShaderType = SHADER_TYPE_PIXEL;
  info.Desc.UseCombinedTextureSamplers = true;
  info.ByteCode = spirv.data();
  info.ByteCodeSize = spirv.size() * sizeof(uint32_t);
  device->CreateShader(info, &shader);
  return shader;
}

// Whether every texture a pipeline's variables hold can be sampled in the state it is in (D82): what
// CommitShaderResources would otherwise transition, a texture loaded, copied or drawn into since its last commit.
// The test is DiligentCore's (ShaderResourceCacheVk::TransitionResources): depth textures are read as depth.
// UFC3MONS: with gpu_allow_invalid_fetch_constants (UFC3MONS sets it), a vertex fetch constant of the "invalid vertex"
// type (1) is used as one, as the SDK's command processors do. UFC 3's screen-space shadow passes (the floor quad
// projected into a 256x256 target) fetch their vertices through such a constant: its data was never uploaded, the quad
// collapsed, and the fighters cast no shadow on the octagon.
bool VertexFetchUsable(const xenos::xe_gpu_vertex_fetch_t& fetch) {
  return fetch.type == xenos::FetchConstantType::kVertex ||
         (fetch.type == xenos::FetchConstantType::kInvalidVertex && REXCVAR_GET(gpu_allow_invalid_fetch_constants));
}

bool TextureReadable(ITextureView* view) {
  ITexture* texture = view->GetTexture();
  RESOURCE_STATE state = texture->GetState();
  RESOURCE_STATE required = (texture->GetDesc().BindFlags & BIND_DEPTH_STENCIL) ? RESOURCE_STATE_DEPTH_READ
                                                                                 : RESOURCE_STATE_SHADER_RESOURCE;
  return state == RESOURCE_STATE_UNKNOWN || (state & required) == required;
}

bool TexturesReadable(const Pipeline& pipeline) {
  for (const auto& objects : pipeline.texture_objects) {
    for (IDeviceObject* object : objects) {
      if (object && !TextureReadable(static_cast<ITextureView*>(object))) return false;
    }
  }
  return true;
}

// The same for a binding set's textures (D111).
bool TexturesReadable(const BindingSet& set) {
  for (ITextureView* view : set.views) {
    if (!TextureReadable(view)) return false;
  }
  return true;
}

// A warning logged the first time only (per call site).
#define NATIVE_X_RENDERER_WARN_ONCE(...)   do {                                  static bool logged = false;         if (!logged) {                        logged = true;                      REXLOG_WARN(__VA_ARGS__);         }                                 } while (false)

// A draw whose reprojection is the camera's within this many pixels of the game's frame moved with the camera only
// (D120): the camera's motion is its own, and it needs no motion draw. During the frame the vote's leader stands for
// the camera once this many draws agree on it and they are half of the offers or more.
constexpr double kCameraMotionPx = 0.1;
constexpr uint32_t kLeaderVotes = 8;

}  // namespace

// A main view draw that moved, kept for DrawObjectMotion (D48).
struct DrawPath::MotionDraw {
  Pipeline* pipeline;
  // In motion_data_: the vertex shader's float constants of this frame, those of the last frame, then the
  // system, bool/loop and fetch constants.
  size_t data;
  uint32_t constants_size;
  Viewport viewport;
  Rect scissor;
  IBuffer* index_buffer;  // null: not indexed
  uint64_t index_offset;
  VALUE_TYPE index_type;
  uint32_t vertex_count;
  // Its own reprojection from its perspective matrix (D120), when it has one: left to the camera's motion if that is
  // the camera vote's winner.
  bool has_reprojection;
  Mat4d reprojection;
};

DrawPath::DrawPath() = default;
DrawPath::~DrawPath() {
  if (save_thread_.joinable()) save_thread_.join();
  if (resolved_) resolved_->Watch(nullptr);  // before the guest memory mirror goes
}

bool DrawPath::Initialize(Device& device, rg::RegisterFile& registers, rex::memory::Memory& memory,
                          ResolvedTextures& resolved, const RenderScale& scale,
                          const std::filesystem::path& storage) {
  device_ = &device;
  registers_ = &registers;
  scale_ = scale;
  IRenderDevice* render_device = device.device();
  IDeviceContext* context = device.context();

  memory_ = std::make_unique<GuestMemory>(memory, render_device, context);
  if (!memory_->Initialize()) return false;
  // Resolved textures are invalidated when their guest memory changes, which the mirror's watches report (D70).
  resolved_ = &resolved;
  resolved.Watch(memory_.get());
  primitives_ = std::make_unique<Primitives>(registers, memory, *memory_, render_device, context);
  if (!primitives_->Initialize()) {
    REXLOG_ERROR("[native_x_renderer] could not initialize primitive processing");
    return false;
  }
  shaders_ = std::make_unique<ShaderCache>();
  if (!shaders_->Initialize(render_device, scale_, REXCVAR_GET(native_x_renderer_scale_in_constants))) return false;
  guest_textures_ = std::make_unique<GuestTextures>(registers, *memory_, resolved, render_device, context);
  if (!guest_textures_->Initialize()) return false;
  // Frame numbers are the device's: frame N is recorded after N - 1 presents and complete when the device's
  // frame fence reaches N.
  guest_textures_->BeginFrame(device.frames_presented() + 1, device.frames_completed());
  textures_ = std::make_unique<Textures>();
  if (!textures_->Initialize(render_device, resolved, *guest_textures_)) return false;

  system_constants_buffer_ =
      CreateConstantBuffer(render_device, "NativeXRenderer system constants", sizeof(Translator::SystemConstants));
  bool_loop_constants_buffer_ =
      CreateConstantBuffer(render_device, "NativeXRenderer bool/loop constants", kBoolLoopConstantsSize);
  fetch_constants_buffer_ = CreateConstantBuffer(render_device, "NativeXRenderer fetch constants", kFetchConstantsSize);
  previous_fetch_constants_buffer_ =
      CreateConstantBuffer(render_device, "NativeXRenderer fetch constants, last frame", kFetchConstantsSize);
  motion_constants_buffer_ = CreateConstantBuffer(render_device, "NativeXRenderer motion constants", 16);
  if (!system_constants_buffer_ || !bool_loop_constants_buffer_ || !fetch_constants_buffer_ ||
      !previous_fetch_constants_buffer_ ||
      !motion_constants_buffer_) {
    return false;
  }

  PipelineBuffers buffers;
  buffers.shared_memory = memory_->view();
  buffers.shared_memory_writable = memory_->uav();
  buffers.system_constants = system_constants_buffer_;
  buffers.bool_loop_constants = bool_loop_constants_buffer_;
  buffers.fetch_constants = fetch_constants_buffer_;
  buffers.previous_fetch_constants = previous_fetch_constants_buffer_;
  buffers.motion_constants = motion_constants_buffer_;
  pipelines_ = std::make_unique<PipelineCache>();
  pipelines_->Initialize(render_device, buffers, device.pipeline_library());
  if (!storage.empty()) OpenStorage(storage);
  const std::string& alpha_to_coverage = REXCVAR_GET(native_x_renderer_alpha_to_coverage);
  alpha_to_coverage_blend_.msaa = alpha_to_coverage != "dither";
  alpha_to_coverage_blend_.one = alpha_to_coverage == "blend";
  REXLOG_INFO("[native_x_renderer] alpha to coverage: {}",
              alpha_to_coverage_blend_.one    ? "blended by alpha, depth where alpha >= 0.5 (D69)"
              : alpha_to_coverage_blend_.msaa ? "blended by alpha on surfaces with MSAA in the game (D69), the shader's "
                                                "2x2 dither at 1x as on the console (D114)"
                                              : "the shader's 2x2 dither, as at 1x on the console");
  return true;
}

void DrawPath::OpenStorage(const std::filesystem::path& storage) {
  IRenderDevice* render_device = device_->device();
  // DiligentCore's pipeline cache: the driver's binaries of the pipelines compiled before. Vulkan ignores
  // data from another device or driver.
  pipeline_cache_path_ = storage;
  pipeline_cache_path_ += ".vkcache";
  // NVIDIA's own driver packs what it puts in the cache with a dictionary, and a later run cannot unpack it: of 1432 pipelines
  // none but the first few hundred was ever taken from a file that grew to 750 MB, read whole at every start. Its own
  // cache, on the disk too, is what makes the next start fast (X44).
  int kept = REXCVAR_GET(native_x_renderer_pipeline_file);
  if (kept < 0) kept = device_->NvidiaDriver() ? 0 : 2;
  pipeline_file_ = kept >= 2;
  std::vector<uint8_t> blob;
  if (pipeline_file_) {
    std::ifstream file(pipeline_cache_path_, std::ios::binary);
    if (file) blob.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }
  PipelineStateCacheCreateInfo cache_info;
  cache_info.Desc.Name = "NativeXRenderer pipeline cache";
  cache_info.Desc.Mode = PSO_CACHE_MODE_LOAD_STORE;
  cache_info.pCacheData = blob.empty() ? nullptr : blob.data();
  cache_info.CacheDataSize = uint32_t(blob.size());
  if (kept) render_device->CreatePipelineStateCache(cache_info, &pipeline_cache_);
  std::error_code no_file;
  if (!pipeline_file_) std::filesystem::remove(pipeline_cache_path_, no_file);  // the one of an earlier version
  if (pipeline_cache_) pipelines_->SetCache(pipeline_cache_);

  // The shaders and pipelines of earlier runs: analyzed now, translated by the workers, and the pipelines
  // created as their shaders get ready (PrepareStored, every frame).
  std::filesystem::path records = storage;
  records += ".pipelines";
  storage_ = std::make_unique<PipelineStorage>();
  std::vector<PipelineStorage::Shader> shaders;
  std::vector<PipelineStorage::Translation> translations;
  std::vector<PipelineStorage::PipelineRecord> pipelines;
  if (!storage_->Open(records, shaders, translations, pipelines)) {
    storage_.reset();
    return;
  }
  for (const auto& shader : shaders) {
    const bool own = shader.type & ShaderCache::kOwnType;
    if (own) stored_own_.insert(shader.hash);
    shaders_->Get(xenos::ShaderType(shader.type & ~ShaderCache::kOwnType), shader.ucode.data(), uint32_t(shader.ucode.size()));
  }
  bool pending = false;
  // Every stored translation, also those of draws that make no pipeline (no target, for one).
  for (const auto& translation : translations) {
    if (rg::SpirvShader* shader = shaders_->Find(xenos::ShaderType(translation.type), translation.hash); shader && !stored_own_.count(translation.hash)) {
      shaders_->GetHostShader(*shader, translation.modification, pending);
    }
  }
  // Records from a device with D24_UNORM_S8_UINT depth, on one without it: its draws ask for the fallback (D103).
  const bool depth_unorm24 = DepthUnorm24Supported(render_device);
  for (const auto& record : pipelines) {
    Stored stored{shaders_->Find(xenos::ShaderType::kVertex, record.vertex_hash), record.vertex_modification,
                  record.pixel_hash ? shaders_->Find(xenos::ShaderType::kPixel, record.pixel_hash) : nullptr,
                  record.pixel_modification, record.state, IsRacePipeline(record)};
    if (!depth_unorm24 && stored.state.dsv_format == TEX_FORMAT_D24_UNORM_S8_UINT) {
      stored.state.dsv_format = TEX_FORMAT_D32_FLOAT_S8X24_UINT;
    }
    if (!stored.vertex_shader || (record.pixel_hash && !stored.pixel_shader)) continue;
    if (stored.pixel_shader && with_pixel_keys_.insert(RacePipelineKey(record) + record.state.samples).second) with_pixel_[record.pixel_hash].push_back(stored);
    // The port's own wait for the app to name their shader (PrepareOwn): the first picture does not wait for them, and those
    // of an older version are never made again.
    if (stored.pixel_shader && stored_own_.count(record.pixel_hash)) continue;
    // Queue the translations now; the workers start on them right away.
    shaders_->GetHostShader(*stored.vertex_shader, stored.vertex_modification, pending);
    if (stored.pixel_shader) shaders_->GetHostShader(*stored.pixel_shader, stored.pixel_modification, pending);
    stored_.push_back(stored);
  }
  shaders_->SetStorage(storage_.get());
  stored_total_ = uint32_t(stored_.size());
  stored_start_ = std::chrono::steady_clock::now();
  REXLOG_INFO("[native_x_renderer] pipeline storage: {} of the pipelines stay after their compilation (race_pipelines.h)",
              std::count_if(stored_.begin(), stored_.end(), [](const Stored& stored) { return stored.keep; }));
  REXLOG_INFO("[native_x_renderer] pipeline storage {}: {} shaders, {} translations and {} pipelines from earlier runs; "
              "pipeline cache {} KB",
              records.string(), shaders.size(), translations.size(), pipelines.size(), blob.size() >> 10);
}

void DrawPath::PrepareStored() {
  if (stored_.empty()) return;
  // A bounded number per frame: each creation is quick (DiligentCore compiles them on its threads).
  constexpr uint32_t kPerFrame = 64;
  // And a bounded number at a time: each compiled one is let go (SettleStored).
  constexpr size_t kAtOnce = 192;
  uint32_t created = 0;
  for (size_t i = 0; i < stored_.size() && created < kPerFrame && compiling_.size() < kAtOnce;) {
    Stored& s = stored_[i];
    bool vertex_pending = false, pixel_pending = false;
    IShader* vertex = shaders_->GetHostShader(*s.vertex_shader, s.vertex_modification, vertex_pending);
    IShader* pixel =
        s.pixel_shader ? shaders_->GetHostShader(*s.pixel_shader, s.pixel_modification, pixel_pending) : nullptr;
    if (vertex_pending || pixel_pending) {
      ++i;
      continue;
    }
    if (vertex && (pixel || !s.pixel_shader)) {
      s.state.vertex_shader = vertex;
      s.state.pixel_shader = pixel;
      if (!pipelines_->WasParked(s.state)) {  // two records may give one state
        bool made_now = false;
        pipelines_->SetStoring(true);
        Pipeline* made = pipelines_->Get(s.state, *s.vertex_shader, s.pixel_shader, &made_now);
        pipelines_->SetStoring(false);
        if (made && made_now) compiling_.push_back({s.state, made, s.keep});
      }
      ++created;
    }
    s = stored_.back();
    stored_.pop_back();
  }
  if (stored_.empty()) {
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - stored_start_).count();
    REXLOG_INFO("[native_x_renderer] pipeline storage: the {} stored pipelines created in {:.0f} ms after the first draw "
                "(their compilation continues on DiligentCore's threads); {} pipelines with the resource signature, {} "
                "with their own layout (D131)",
                stored_total_, ms, pipelines_->signature_count(), pipelines_->own_layout_count());
  }
}

// A shader of ours takes the place of one of the game in every draw with it: same vertex shader, same state. So each stored pipeline
// of the game's one tells a pipeline ours will need. Compiled one by one as the draws came, those of a track took 30 s at its start.
void DrawPath::SetEffectConstants(const std::array<float, 8>& values) {
  effect_constants_ = values;
  if (!shaders_ || !shaders_->SetOwnValues(values)) return;
  REXLOG_INFO("[native_x_renderer] effects in the shaders: shadows {} water {} materials {} fog {} caustics {} shore {}", values[0], values[1],
              values[2], values[4], values[5], values[6]);
  host_shader_entries_.fill({});
  values_changed_ = std::max<uint64_t>(device_ ? device_->frames_presented() : 0, 1);
  // Those of the track first, in a race too: what comes into view next would be missing until its pipeline is there.
  own_urgent_.clear();
  own_later_.clear();
  for (const Stored& known : own_known_) (own_track_.count(known.pixel_shader->ucode_data_hash()) ? own_urgent_ : own_later_).push_back(known);
}

void DrawPath::KnowOwn() {
  std::lock_guard guard(g_own_lock);
  own_shaders_ = g_own_shaders;
  own_version_ = g_own_version.load(std::memory_order_relaxed);
  for (const auto& [hash, kind] : own_shaders_) shaders_->MarkOwn(hash, g_own_fixed[hash]);
}

void DrawPath::PrepareOwn() {
  if (g_own_version.load(std::memory_order_acquire) != own_version_) KnowOwn();
  if (g_own_waiting.exchange(false, std::memory_order_acquire)) {
    std::vector<OwnPair> pairs;
    {
      std::lock_guard guard(g_own_lock);
      pairs.swap(g_own_pairs);
    }
    // Not written to the storage before a draw uses them: what is there is made again before the first picture of every start.
    shaders_->SetStorage(nullptr);
    for (OwnPair& pair : pairs) {
      rg::SpirvShader* ours = shaders_->Get(xenos::ShaderType::kPixel, pair.ucode.data(), uint32_t(pair.ucode.size()));
      if (!ours) continue;
      auto& wanted = pair.urgent ? own_urgent_ : own_later_;
      if (pair.urgent) {
        if (const uint32_t track = g_own_track.load(std::memory_order_relaxed); track != own_track_number_) own_track_number_ = track, own_track_.clear();
        own_track_.insert(ours->ucode_data_hash());
      }
      // What earlier runs drew with it.
      if (const auto drawn = with_pixel_.find(ours->ucode_data_hash()); drawn != with_pixel_.end()) {
        if (own_paired_.insert(ours->ucode_data_hash()).second) own_known_.insert(own_known_.end(), drawn->second.begin(), drawn->second.end());
        wanted.insert(wanted.end(), drawn->second.begin(), drawn->second.end());
      }
      const auto records = with_pixel_.find(pair.game);
      if (records == with_pixel_.end()) {
        own_ucode_.insert_or_assign(ours->ucode_data_hash(), std::move(pair.ucode));
        continue;
      }
      const bool first_time = own_paired_.insert(ours->ucode_data_hash() ^ std::rotl(pair.game, 1)).second;
      for (Stored twin : records->second) {
        Translator::Modification vertex(twin.vertex_modification), pixel(twin.pixel_modification);
        const uint32_t before = pixel.pixel.interpolator_mask;
        uint32_t mask = twin.vertex_shader->writes_interpolators() &
                        ((1u << std::min(xenos::kMaxInterpolators, ours->register_static_address_bound())) - 1);
        if (pixel.pixel.param_gen_enable) mask &= ~(1u << pixel.pixel.param_gen_interpolator);
        pixel.pixel.interpolators_centroid = pixel.pixel.interpolators_centroid == before ? mask : pixel.pixel.interpolators_centroid & mask;
        pixel.pixel.interpolator_mask = mask;
        vertex.vertex.interpolator_mask = mask;
        if (!ours->implicit_early_z_write_allowed()) {
          pixel.pixel.depth_stencil_mode = Translator::Modification::DepthStencilMode::kNoModifiers;
        }
        twin.vertex_modification = vertex.value;
        twin.pixel_modification = pixel.value;
        twin.pixel_shader = ours;
        if (first_time) own_known_.push_back(twin);
        wanted.push_back(twin);
      }
      own_ucode_.insert_or_assign(ours->ucode_data_hash(), std::move(pair.ucode));
    }
    shaders_->SetStorage(storage_.get());
  }
  if (!stored_.empty() || (own_urgent_.empty() && own_later_.empty())) return;
  shaders_->SetStorage(nullptr);
  // The compiler takes its work in order: with more than its threads given to it (device.cpp), a draw that waits would be behind
  // all of them, longer than kPipelineWaitLimit on a slow computer. One is left for it, two from what is not urgent.
  const size_t threads = std::clamp(std::thread::hardware_concurrency() / 2, 4u, 8u);
  // With the game waiting (WaitOwnShaders) only the ones still to be made count: a track's list has up to 14,000 records, nearly all
  // made already, and looking at 32 of them every 5 ms took two seconds and a half of a loading that had nothing left to load.
  const bool waited = g_own_wait.load(std::memory_order_acquire);
  auto make = [&](std::deque<Stored>& from, size_t at_once) {
    // A window of them: their translations are made on the workers, in order.
    for (size_t i = 0, looked = 0; i < from.size() && looked < (waited ? 128 : 32) && compiling_.size() < at_once; looked += !waited) {
      Stored& s = from[i];
      if (s.state.samples > 1 && samples_drawn_ > 1 && !(samples_drawn_ & s.state.samples)) {  // another antialiasing than the player's
        from.erase(from.begin() + i);
        continue;
      }
      bool vertex_pending = false, pixel_pending = false;
      IShader* vertex = shaders_->GetHostShader(*s.vertex_shader, s.vertex_modification, vertex_pending);
      IShader* pixel = shaders_->GetHostShader(*s.pixel_shader, s.pixel_modification, pixel_pending);
      if (vertex_pending || pixel_pending) {
        ++i;
        looked += waited;
        continue;
      }
      if (vertex && pixel) {
        s.state.vertex_shader = vertex;
        s.state.pixel_shader = pixel;
        if (!pipelines_->WasParked(s.state)) {
          bool made_now = false;
          pipelines_->SetStoring(true);
          Pipeline* made = pipelines_->Get(s.state, *s.vertex_shader, s.pixel_shader, &made_now);
          pipelines_->SetStoring(false);
          if (made && made_now) {
            compiling_.push_back({s.state, made, s.keep});
            ++pipelines_unsaved_;
            frames_since_created_ = 0;
            ++own_made_;
          }
        }
      }
      from.erase(from.begin() + i);
    }
  };
  if (!own_urgent_.empty()) own_urgent_told_ = false;
  make(own_urgent_, threads - 1);
  if (own_urgent_.empty() && !own_urgent_told_) {
    own_urgent_told_ = true;
    REXLOG_INFO("[native_x_renderer] pipelines of this track's shaders made ahead of their draws: {} so far, {} more when no race is on", own_made_,
                own_later_.size());
  }
  if (own_urgent_.empty() && !g_own_held.load(std::memory_order_relaxed)) make(own_later_, threads - 2);
  shaders_->SetStorage(storage_.get());
  if (own_urgent_.empty() && own_later_.empty()) {
    REXLOG_INFO("[native_x_renderer] pipelines of our shaders made ahead of their draws: {}", own_made_);
  }
}

void DrawPath::SettleStored(const Pipeline* in_use) {
  std::erase_if(compiling_, [this, in_use](const Compiling& made) {
    if (made.pipeline->pso->GetStatus() == PIPELINE_STATE_STATUS_COMPILING) return false;
    if (made.keep || made.pipeline == in_use) return true;
    if (made.pipeline == last_pipeline_) last_pipeline_ = nullptr;
    pipelines_->Park(made.state);
    return true;
  });
}

bool DrawPath::Prepare(uint32_t& done, uint32_t& total) {
  SettleStored();
  PrepareStored();
  total = stored_total_;
  done = stored_total_ - uint32_t(stored_.size() + compiling_.size());
  prepared_ = stored_.empty() && compiling_.empty();
  return !prepared_;
}

bool DrawPath::PreparedBefore() const {
  std::error_code error;
  if (pipeline_cache_path_.empty()) return false;
  if (pipeline_file_ && (!std::filesystem::file_size(pipeline_cache_path_, error) || error)) return false;
  std::filesystem::path mark = pipeline_cache_path_;
  mark += ".made";
  std::ifstream file(mark);
  std::string line;
  return std::getline(file, line) && !line.empty() && line == device_->DriverIdentity();
}

void DrawPath::RememberPrepared() const {
  if (pipeline_cache_path_.empty()) return;
  std::filesystem::path mark = pipeline_cache_path_;
  mark += ".made";
  std::ofstream(mark, std::ios::trunc) << device_->DriverIdentity() << '\n';
}

void DrawPath::SavePipelineCache() {
  if (!pipeline_cache_ || !pipeline_file_ || saving_) return;
  if (save_thread_.joinable()) save_thread_.join();  // the last save, finished
  // On a thread of its own (D45): the driver's serialization and the write. Vulkan's pipeline cache is
  // synchronized internally, so pipelines can be created meanwhile; if one is added between GetData's two
  // calls, GetData returns nothing and the save is tried again later. The file is written next to the
  // cache and renamed over it, so a process killed while writing leaves the last complete cache.
  saving_ = true;
  save_thread_ = std::thread([cache = pipeline_cache_, path = pipeline_cache_path_, created = pipelines_unsaved_,
                              this]() {
    auto start = std::chrono::steady_clock::now();
    RefCntAutoPtr<IDataBlob> blob;
    cache->GetData(&blob);
    bool saved = false;
    if (blob) {
      std::filesystem::path temporary = path;
      temporary += ".tmp";
      {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(static_cast<const char*>(blob->GetConstDataPtr()), std::streamsize(blob->GetSize()));
        saved = bool(file);
      }
      std::error_code error;
      if (saved) std::filesystem::rename(temporary, path, error);
      saved = saved && !error;
    }
    if (saved) {
      double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
      REXLOG_INFO("[native_x_renderer] pipeline cache saved: {} KB, {} new pipelines, in {:.0f} ms on its own thread",
                  blob->GetSize() >> 10, created, ms);
    } else {
      save_failed_ = true;
    }
    saving_ = false;
  });
  pipelines_unsaved_ = 0;
}

rg::SpirvShader* DrawPath::FindShader(xenos::ShaderType type, const StateTracker::Program& program,
                                      bool* new_failure) {
  if (new_failure) *new_failure = false;
  if (g_own_version.load(std::memory_order_acquire) != own_version_) KnowOwn();
  ShaderEntry& entry = shader_entries_[(program.hash + uint32_t(type)) & (shader_entries_.size() - 1)];
  if (entry.shader && entry.hash == program.hash && entry.type == uint32_t(type)) return entry.shader;
  rg::SpirvShader* shader =
      shaders_->Get(type, program.ucode.data(), uint32_t(program.ucode.size()), program.hash, new_failure);
  if (shader) entry = {program.hash, uint32_t(type), shader};
  return shader;
}

IShader* DrawPath::FindHostShader(rg::SpirvShader& shader, uint64_t modification, bool& pending) {
  uint64_t key = reinterpret_cast<uintptr_t>(&shader) ^ (modification * 0x9E3779B97F4A7C15ull);
  HostShaderEntry& entry = host_shader_entries_[(key ^ (key >> 29)) & (host_shader_entries_.size() - 1)];
  if (entry.host && entry.shader == &shader && entry.modification == modification) {
    pending = false;
    return entry.host;
  }
  bool old = false;
  IShader* host = shaders_->GetHostShader(shader, modification, pending, &old);
  if (host && !old) entry = {&shader, modification, host};
  return host;
}

void DrawPath::AddDrawRanges(const StateTracker::Program& vertex_program, const rg::RegisterFile& regs,
                             std::vector<std::pair<uint32_t, uint32_t>>& ranges) {
  if (vertex_program.ucode.empty()) return;
  const uint32_t type = uint32_t(xenos::ShaderType::kVertex);
  const ShaderEntry& entry = shader_entries_[(vertex_program.hash + type) & (shader_entries_.size() - 1)];
  rg::SpirvShader* shader = entry.shader && entry.hash == vertex_program.hash && entry.type == type
                                ? entry.shader
                                : shaders_->Find(xenos::ShaderType::kVertex, vertex_program.hash);
  if (!shader) return;
  // RequestRanges refuses the whole request for one range out of guest memory.
  auto add = [&ranges](uint32_t start, uint32_t length) {
    if (length && start < rg::SharedMemory::kBufferSize && length <= rg::SharedMemory::kBufferSize - start) {
      ranges.emplace_back(start, length);
    }
  };
  // Vertices: as DrawInternal requests them.
  const rg::Shader::ConstantRegisterMap& constants = shader->constant_register_map();
  for (uint32_t i = 0; i < std::size(constants.vertex_fetch_bitmap); ++i) {
    uint32_t bits = constants.vertex_fetch_bitmap[i];
    uint32_t bit;
    while (rex::bit_scan_forward(bits, &bit)) {
      bits &= ~(1u << bit);
      xenos::xe_gpu_vertex_fetch_t fetch = regs.GetVertexFetch(i * 32 + bit);
      if (VertexFetchUsable(fetch)) {
        add(fetch.address << 2, fetch.size << 2);
      } else {
        add((fetch.address << 2) & 0x1FFFFFFFu, std::min<uint32_t>(fetch.size << 2, 4096));  // UFC3MONS (DrawInternal)
      }
    }
  }
  // Indices from memory: the range the primitive processor requests for them.
  auto initiator = regs.Get<reg::VGT_DRAW_INITIATOR>();
  if (initiator.source_select == xenos::SourceSelect::kDMA && initiator.num_indices) {
    uint32_t size_log2 = initiator.index_size == xenos::IndexFormat::kInt16 ? 1 : 2;
    uint32_t base = regs[rg::XE_GPU_REG_VGT_DMA_BASE] & ~((UINT32_C(1) << size_log2) - 1);
    add(base, uint32_t(initiator.num_indices) << size_log2);
  }
}

DrawPath::DepthKeys DrawPath::DepthKey(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                                       const HostTarget& depth, bool tiled) {
  const rg::RegisterFile& regs = *registers_;
  const uint32_t color_control = regs[rg::XE_GPU_REG_RB_COLORCONTROL];
  if (((color_control & 8) && (color_control & 7) != 7) || (color_control & 0x10)) return {};  // alpha test, alpha to coverage
  const auto find = [&](const StateTracker::Program& program, xenos::ShaderType kind) {
    const uint32_t type = uint32_t(kind);
    const ShaderEntry& entry = shader_entries_[(program.hash + type) & (shader_entries_.size() - 1)];
    return entry.shader && entry.hash == program.hash && entry.type == type ? entry.shader : shaders_->Find(kind, program.hash);
  };
  rg::SpirvShader* shader = vertex_program.ucode.empty() ? nullptr : find(vertex_program, xenos::ShaderType::kVertex);
  if (!shader || !shader->is_ucode_analyzed() || !shader->texture_bindings().empty()) return {};
  // The game's depth shader leaves pixels out by its texture's alpha when b128 is on, and does not read it otherwise.
  bool cut_out = false;
  if (!pixel_program.ucode.empty()) {
    rg::SpirvShader* pixel = find(pixel_program, xenos::ShaderType::kPixel);
    if (!pixel || !pixel->is_ucode_analyzed() || pixel->writes_depth()) return {};
    if (pixel->kills_pixels()) {
      if (pixel_program.hash != 0x7481BB9E9F84C4FAull) return {};
      cut_out = regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031 + 4] & 1;
    }
  }
  const auto initiator = regs.Get<reg::VGT_DRAW_INITIATOR>();
  if (initiator.source_select == xenos::SourceSelect::kImmediate || regs[rg::XE_GPU_REG_VGT_OUTPUT_PATH_CNTL] & 3) return {};
  std::array<uint32_t, 256 * 4 + 256> data;
  size_t n = 0;
  const auto add = [&](uint32_t index, uint32_t count = 1) {
    std::memcpy(&data[n], &regs[index], count * 4);
    n += count;
  };
  for (uint32_t index : {uint32_t(rg::XE_GPU_REG_VGT_DRAW_INITIATOR), uint32_t(rg::XE_GPU_REG_VGT_INDX_OFFSET),
                         uint32_t(rg::XE_GPU_REG_VGT_MIN_VTX_INDX), uint32_t(rg::XE_GPU_REG_VGT_MAX_VTX_INDX),
                         uint32_t(rg::XE_GPU_REG_VGT_MULTI_PRIM_IB_RESET_INDX), uint32_t(rg::XE_GPU_REG_PA_SU_SC_MODE_CNTL),
                         uint32_t(rg::XE_GPU_REG_PA_CL_VTE_CNTL), uint32_t(rg::XE_GPU_REG_PA_CL_CLIP_CNTL),
                         uint32_t(rg::XE_GPU_REG_PA_SU_VTX_CNTL), uint32_t(rg::XE_GPU_REG_RB_DEPTHCONTROL),
                         uint32_t(rg::XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_SCALE),
                         uint32_t(rg::XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_OFFSET), uint32_t(rg::XE_GPU_REG_PA_SU_POLY_OFFSET_BACK_SCALE),
                         uint32_t(rg::XE_GPU_REG_PA_SU_POLY_OFFSET_BACK_OFFSET)}) {
    add(index);
  }
  // Every tile at once: the whole target, as Draw has it.
  for (uint32_t word : {tiled ? 0u : regs[rg::XE_GPU_REG_PA_SC_WINDOW_OFFSET], tiled ? 0u : regs[rg::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL],
                        tiled ? depth.guest_height << 16 | depth.guest_width : regs[rg::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR]}) {
    data[n++] = word;
  }
  add(rg::XE_GPU_REG_PA_CL_VPORT_XSCALE, 6);
  if (cut_out) {
    add(rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, 6);
    add(rg::XE_GPU_REG_SHADER_CONSTANT_000_X + (256 + 255) * 4, 4);
  }
  if (initiator.source_select == xenos::SourceSelect::kDMA) add(rg::XE_GPU_REG_VGT_DMA_BASE, 2);
  const rg::Shader::ConstantRegisterMap& constants = shader->constant_register_map();
  for (uint32_t i = 0; i < std::size(constants.float_bitmap); ++i) {
    if (constants.float_dynamic_addressing) {
      add(rg::XE_GPU_REG_SHADER_CONSTANT_000_X + i * 256, 256);
      continue;
    }
    for (uint64_t bits = constants.float_bitmap[i]; bits; bits &= bits - 1) {
      add(rg::XE_GPU_REG_SHADER_CONSTANT_000_X + (i * 64 + uint32_t(std::countr_zero(bits))) * 4, 4);
    }
  }
  for (uint32_t i = 0; i < 4; ++i) data[n++] = regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031 + i] & constants.bool_bitmap[i];
  for (uint32_t bits = constants.loop_bitmap; bits; bits &= bits - 1) {
    add(rg::XE_GPU_REG_SHADER_CONSTANT_LOOP_00 + uint32_t(std::countr_zero(bits)));
  }
  const size_t streams = n;
  for (uint32_t i = 0; i < std::size(constants.vertex_fetch_bitmap); ++i) {
    for (uint32_t bits = constants.vertex_fetch_bitmap[i]; bits; bits &= bits - 1) {
      if (n + 2 > data.size()) return {};
      const uint32_t slot = i * 32 + uint32_t(std::countr_zero(bits));
      add(rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + slot * 2, 2);
    }
  }
  std::array<uint32_t, 4> mesh{data[0], initiator.source_select == xenos::SourceSelect::kDMA ? regs[rg::XE_GPU_REG_VGT_DMA_BASE] : 0};
  if (n >= streams + 2) std::memcpy(&mesh[2], &data[streams], 8);
  return {XXH3_64bits_withSeed(data.data(), n * 4, vertex_program.hash) | 1, XXH3_64bits_withSeed(mesh.data(), sizeof(mesh), vertex_program.hash)};
}

void DrawPath::UploadAhead(const std::vector<std::pair<uint32_t, uint32_t>>& ranges, uint32_t draws) {
  memory_->BeginWindow();
  if (ranges.empty()) return;
  memory_->RequestRanges(ranges.data(), ranges.size());
  ++stats_.ahead_batches;
  stats_.ahead_draws += draws;
}

void DrawPath::EndAheadWindow() {
  if (memory_) memory_->EndWindow();
}

bool DrawPath::Draw(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                    std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets, bool tiled, bool occlusion_query_open) {
  if (!again_checking_) {
    again_checking_ = true;
    const bool again = DrawAgain(vertex_program, pixel_program, copies, targets, tiled, occlusion_query_open);
    again_checking_ = false;
    if (again) return !again_check_ || again_drawn_from_check_;
  }
  const uint64_t registers_version = constants_version[2];
  again_.on = false;
  ++stats_.draws;
  ScopedRegisters overrides(*registers_);
  rg::RegisterFile& regs = *registers_;
  // Host targets have one sample (D60): the translated shaders (alpha to coverage) and the interpolation
  // are those of a surface without MSAA.
  uint32_t surface_info = regs[rg::XE_GPU_REG_RB_SURFACE_INFO] & ~(3u << 16);
  if (tiled) {
    // Horizontal tiling (e.g. 2x 512x576 -> 1024x576) sets RB_SURFACE_INFO.surface_pitch to one tile's
    // width, which would clamp GetScissor horizontally; widen pitch to the combined tiled target width.
    uint32_t tiled_w = surface_info & 0x3FFFu;
    for (HostTarget* t : targets) {
      if (t) tiled_w = std::max(tiled_w, t->guest_width);
    }
    surface_info = (surface_info & ~0x3FFFu) | (tiled_w & 0x3FFFu);
    // The tile's window offset and scissor are in bin-predicated packets, which the tracker skips. The
    // host target holds every tile (D60): no offset, no window scissor (the screen scissor still applies).
    overrides.Set(rg::XE_GPU_REG_PA_SC_WINDOW_OFFSET, 0);
    overrides.Set(rg::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, regs[rg::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL] & 0x80000000u);
    overrides.Set(rg::XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, 0x2000u | (0x2000u << 16));
    overrides.Set(rg::XE_GPU_REG_PA_SC_SCREEN_SCISSOR_TL, 0);
    overrides.Set(rg::XE_GPU_REG_PA_SC_SCREEN_SCISSOR_BR, 0x2000u | (0x2000u << 16));
  }
  overrides.Set(rg::XE_GPU_REG_RB_SURFACE_INFO, surface_info);
  const Stats before = g_frame_log ? stats_ : Stats{};
  if (g_frame_log) g_frame_log_textures.clear();
  const bool drawn = DrawInternal(vertex_program, pixel_program, copies, targets, occlusion_query_open);
  if (drawn) {
    ++stats_.drawn;
  }
  if (again_.on) {
    again_.tiled = tiled;
    again_.query = occlusion_query_open;
    again_.targets = targets;
    again_.registers = registers_version;
    again_.vertex_hash = vertex_program.hash;
    again_.pixel_hash = pixel_program.hash;
  }
  if (!REXCVAR_GET(native_x_renderer_draw_digest).empty()) {
    // UFC3MONS diagnostic: the draw digest (native_x_renderer_draw_digest), written at the frame's end.
    const auto& counts = textures_->record().counts;
    fmt::format_to(std::back_inserter(g_draw_digest), " {:08x}:{}:{}:{:x}:{}/{}/{}/{}",
                   uint32_t(pixel_program.hash), regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR] >> 16, drawn ? 'd' : 'x',
                   regs[rg::XE_GPU_REG_RB_SURFACE_INFO] & 0xFFFu, counts[0], counts[1], counts[2], counts[3]);
    for (uint32_t i = 0; i < 3; ++i) {
      const xenos::xe_gpu_texture_fetch_t fetch = regs.GetTextureFetch(i);
      fmt::format_to(std::back_inserter(g_draw_digest), ":{:x}",
                     fetch.type == xenos::FetchConstantType::kTexture ? fetch.base_address : 0u);
    }
  }
  if (g_frame_log) {
    // UFC3MONS: the frame log: the draw's outcome, shaders, targets and texture look-ups.
    const char* outcome = drawn                                     ? "drawn"
                          : stats_.failed != before.failed           ? "FAILED"
                          : stats_.translating != before.translating ? "translating"
                          : stats_.compiling != before.compiling     ? "compiling"
                          : stats_.no_targets != before.no_targets   ? "no-targets"
                                                                     : "skipped";
    std::string inline_data;
    for (const Copy& copy : copies) {
      // Inline vertices (big-endian floats): the first 24 dwords of each copy.
      inline_data += fmt::format(" [copy {:#x} {}B:", copy.address, copy.size);
      for (uint32_t i = 0; i < (vertex_program.hash == 0xF5EB9C3AC7FA7A61ull ? 240u : 24u) && 4 * (i + 1) <= copy.size; ++i) {
        uint32_t word;
        std::memcpy(&word, static_cast<const uint8_t*>(copy.data) + 4 * i, 4);
        word = rex::byte_swap(word);
        float f;
        std::memcpy(&f, &word, 4);
        inline_data += fmt::format(" {:.4g}", f);
      }
      inline_data += "]";
    }
    // The first vertex fetch constants of type vertex, with the first floats in guest memory (big-endian).
    for (uint32_t slot = 0; slot < 3; ++slot) {
      xenos::xe_gpu_vertex_fetch_t vf = regs.GetVertexFetch(slot);
      if (!VertexFetchUsable(vf) || !vf.size) continue;
      inline_data += fmt::format(" [vf{} {:#x} {}B endian{}:", slot, vf.address << 2, vf.size << 2, uint32_t(vf.endian));
      const uint8_t* p = memory_->memory().TranslatePhysical<const uint8_t*>(vf.address << 2);
      for (uint32_t i = 0; i < 12 && i < vf.size; ++i) {
        uint32_t word;
        std::memcpy(&word, p + 4 * i, 4);
        word = rex::byte_swap(word);
        float f;
        std::memcpy(&f, &word, 4);
        inline_data += fmt::format(" {:.4g}", f);
      }
      inline_data += "]";
    }
    // A few vertex shader float constants (c33, c36-c40, c255), as the register file holds them for the draw.
    for (uint32_t c : {33u, 36u, 37u, 38u, 39u, 40u, 255u}) {
      inline_data += fmt::format(" c{}=(", c);
      for (uint32_t i = 0; i < 4; ++i) {
        inline_data += fmt::format("{}{:.4g}", i ? " " : "",
                                   regs.Get<float>(rg::XE_GPU_REG_SHADER_CONSTANT_000_X + 4 * c + i));
      }
      inline_data += ")";
    }
    // The pixel shader's float constants that are not zero, and a hash of each vertex buffer (FNV-1a).
    inline_data += " pc:";
    for (uint32_t c = 0; c < 64; ++c) {
      float v[4];
      for (uint32_t i = 0; i < 4; ++i) v[i] = regs.Get<float>(rg::XE_GPU_REG_SHADER_CONSTANT_256_X + 4 * c + i);
      if (v[0] || v[1] || v[2] || v[3]) {
        inline_data += fmt::format(" p{}=({:.9g} {:.9g} {:.9g} {:.9g})", c, v[0], v[1], v[2], v[3]);
      }
    }
    for (uint32_t slot : {0u, 93u, 94u, 95u}) {
      xenos::xe_gpu_vertex_fetch_t vf = regs.GetVertexFetch(slot);
      if (!VertexFetchUsable(vf) || !vf.size || vf.size > 0x40000) continue;
      const uint8_t* p = memory_->memory().TranslatePhysical<const uint8_t*>(vf.address << 2);
      uint32_t hash = 2166136261u;
      for (uint32_t i = 0; i < (vf.size << 2); ++i) hash = (hash ^ p[i]) * 16777619u;
      inline_data += fmt::format(" vh{}={:08x}", slot, hash);
    }
    // The viewport (PA_CL_VPORT_*) and window offset the draw sets.
    std::string viewport = fmt::format(
        " vp(xs {:.4g} xo {:.4g} ys {:.4g} yo {:.4g}) vte {:#x} winofs {:#x} depthctl {:#x} surfinfo {:#x} viz {:#x}",
        regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_XSCALE), regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_XOFFSET),
        regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_YSCALE), regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_YOFFSET),
        regs[rg::XE_GPU_REG_PA_CL_VTE_CNTL], regs[rg::XE_GPU_REG_PA_SC_WINDOW_OFFSET],
        regs[rg::XE_GPU_REG_RB_DEPTHCONTROL], regs[rg::XE_GPU_REG_RB_SURFACE_INFO],
        regs[rg::XE_GPU_REG_PA_SC_VIZ_QUERY]);
    viewport += fmt::format(" bins(scan) {:016x}/{:016x}", TrackerBinSelect(), TrackerBinMask());
    viewport += fmt::format(" colorctl {:#x} blend0 {:#x} alpharef {:.3g}", regs[rg::XE_GPU_REG_RB_COLORCONTROL],
                            regs[rg::XE_GPU_REG_RB_BLENDCONTROL0], regs.Get<float>(rg::XE_GPU_REG_RB_ALPHA_REF));
    REXLOG_INFO("[nxr-frame] draw {} vs={:016x} ps={:016x} prim={} count={}{} | {} |{}{}", outcome, vertex_program.hash,
                pixel_program.hash, regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR] & 0x3F,
                regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR] >> 16, viewport, g_frame_log_targets, g_frame_log_textures,
                inline_data);
  }
  if (memexport_forced_log_) {  // UFC3MONS: the diagnostic frame log of a memory export draw ends with it
    g_frame_log = false;
    memexport_forced_log_ = false;
  }
  return drawn;
}

// The fighters' cloth shorts (pixel shader 21f00be57aeca1d7) add two normal maps. Those without a second one draw with
// fetch constant 1 unset (type 0), still holding whatever the last draw left there: the other fighter's skin, whose
// relief lit the shorts and jumped when that fighter was loading. Black adds no relief (the shader scales it by red).
static bool LeftoverNormalMap(uint64_t pixel_shader, const rg::RegisterFile& regs, uint32_t fetch_constant) {
  return pixel_shader == 0x21f00be57aeca1d7ull && fetch_constant == 1 &&
         regs.GetTextureFetch(1).type == xenos::FetchConstantType::kInvalidTexture &&
         REXCVAR_GET(native_x_renderer_shorts_normal_map);
}

// Hydro: a wind trail is a strip of pairs of vertices (position, texture coordinates, ARGB; big-endian), from the boat to its
// tail. The game fades the tail out and starts at the boat with the most opaque pair, which shows as a cut: this fades that
// end in as well. Empty: not such a strip, drawn as it is.
static std::vector<uint8_t> SoftTrail(const uint8_t* data, uint32_t size, float part) {
  constexpr uint32_t kPair = 48, kAlpha = 20;
  const uint32_t pairs = size / kPair;
  if (size % kPair || pairs < 3 || data[kAlpha] < data[(pairs - 1) * kPair + kAlpha]) return {};
  std::vector<float> along(pairs, 0.0f);
  auto position = [&](uint32_t pair, uint32_t axis) {
    uint32_t word;
    std::memcpy(&word, data + pair * kPair + axis * 4, 4);
    return std::bit_cast<float>(rex::byte_swap(word));
  };
  for (uint32_t i = 1; i < pairs; ++i) {
    float squared = 0;
    for (uint32_t axis = 0; axis < 3; ++axis) {
      const float step = position(i, axis) - position(i - 1, axis);
      squared += step * step;
    }
    along[i] = along[i - 1] + std::sqrt(squared);
  }
  const float reach = along.back() * std::min(part, 1.0f);
  if (!(reach > 0) || !std::isfinite(reach)) return {};
  std::vector<uint8_t> out(data, data + size);
  for (uint32_t i = 0; i < pairs && along[i] < reach; ++i) {
    const float t = along[i] / reach, opacity = t * t * (3 - 2 * t);
    for (uint32_t vertex = 0; vertex < 2; ++vertex) {
      uint8_t& alpha = out[i * kPair + vertex * 24 + kAlpha];
      alpha = uint8_t(float(alpha) * opacity + 0.5f);
    }
  }
  return out;
}

// The fraction native_x_renderer_depth_pull gives a draw's shaders, 0 if none. The renderer's thread only.
static float DepthPull(uint64_t vertex_shader, uint64_t pixel_shader) {
  struct Pull {
    uint64_t pixel_shader, vertex_shader;  // any vertex shader: 0
    float fraction;
  };
  static std::vector<Pull> pulls;
  static std::string parsed;
  static uint32_t calls = 0;
  if (!(calls++ & 0x3FF)) {
    if (const std::string& text = REXCVAR_GET(native_x_renderer_depth_pull); text != parsed || calls == 1) {
      parsed = text;
      pulls.clear();
      for (const char* at = parsed.c_str(); *at;) {
        char* end = nullptr;
        const uint64_t hash = std::strtoull(at, &end, 16);
        const uint64_t vertex = *end == '+' ? std::strtoull(end + 1, &end, 16) : 0;
        if (end == at || *end != '=') break;
        pulls.emplace_back(hash, vertex, std::clamp(std::strtof(end + 1, &end), 0.0f, 0.1f));
        at = *end == ',' ? end + 1 : end;
        if (*end && *end != ',') break;
      }
    }
  }
  for (const Pull& pull : pulls) {
    if (pull.pixel_shader == pixel_shader && (!pull.vertex_shader || pull.vertex_shader == vertex_shader)) {
      return pull.fraction;
    }
  }
  return 0.0f;
}

void DrawPath::UploadFloats(Pipeline* pipeline, const rg::SpirvShader* const (&stage_shaders)[2], uint64_t pixel_hash, uint32_t own,
                            bool textures_kept) {
  const rg::RegisterFile& regs = *registers_;
  IDeviceContext* context = device_->context();
  const uint64_t frame = device_->frames_presented();
  static int lean_check = 0;
  if (uploaded_frame_ != frame) lean_check = REXCVAR_GET(native_x_renderer_lean_check);
  auto constants_hash = [&](uint32_t stage) {  // FNV-1a over the registers the shader reads
    uint64_t hash = 14695981039346656037ull;
    const auto& map = stage_shaders[stage]->constant_register_map();
    const uint32_t* values = &regs[stage ? rg::XE_GPU_REG_SHADER_CONSTANT_256_X : rg::XE_GPU_REG_SHADER_CONSTANT_000_X];
    for (uint32_t c = 0; c < 1024; ++c) {
      if ((map.float_bitmap[c >> 8] >> ((c >> 2) & 63)) & 1) hash = (hash ^ values[c]) * 1099511628211ull;
    }
    return hash;
  };
  for (uint32_t stage = 0; stage < 2; ++stage) {
    const rg::SpirvShader* shader = stage_shaders[stage];
    if (!shader || !shader->constant_register_map().float_count) continue;
    // This pipeline's are still those of its last draw of this frame. The sizes of textures written into them below
    // come from the textures: only with the last draw's, or where there are none to write.
    // Not the water's: they are read below, for its camera and its map. Two waters in a row with the same ones, and the second was no
    // water: when it was the one before the boat, every reflection went out, on any track.
    if (lean_ && pipeline->uploaded_frame[stage] == frame && pipeline->uploaded_version[stage] == constants_version[stage] &&
        !(!stage && (object_motion_on_ || camera_vote_on_ || camera_size_[0] || own == 2)) &&
        (textures_kept || (texture_size_constants_.empty() && !(stage == 1 && shadow_filter_sizes_)))) {
      if (lean_check) {
        static uint64_t saved = 0, wrong = 0;
        ++saved;
        if (constants_hash(stage) + (lean_check == 2 && saved % 100000 == 7) != pipeline->checked[stage]) ++wrong;
        if (saved % 500000 == 0) REXLOG_INFO("[nxr-lean] {} uploads saved compared, {} different", saved, wrong);
      }
      continue;
    }
    if (lean_check) pipeline->checked[stage] = constants_hash(stage);
    pipeline->uploaded_frame[stage] = frame;
    pipeline->uploaded_version[stage] = constants_version[stage];
    MappedBuffer map(context, pipeline->float_constants[stage]);
    uint8_t* out = map.data();
    const rg::Shader::ConstantRegisterMap& constants = shader->constant_register_map();
    uint32_t first = stage ? rg::XE_GPU_REG_SHADER_CONSTANT_256_X : rg::XE_GPU_REG_SHADER_CONSTANT_000_X;
    bool keep = !stage && (object_motion_on_ || camera_vote_on_ || camera_size_[0] || own == 2);
    // A constant that holds the size of a resolved texture the shader samples, as the game wrote it for the guest
    // texture: its host size instead (D93).
    uint32_t sized_constant = UINT32_MAX;
    float host_size[4];
    for (const Profile::TextureSizeConstant& entry : texture_size_constants_) {
      if (entry.pixel_shader != (stage == 1) || entry.constant >= 256 || entry.fetch_constant >= 32 ||
          !(constants.float_bitmap[entry.constant >> 6] & (uint64_t(1) << (entry.constant & 63))) ||
          !(shader->GetUsedTextureMaskAfterTranslation() & (1u << entry.fetch_constant))) {
        continue;
      }
      const ResolvedTexture* texture = textures_->Resolved(regs.GetTextureFetch(entry.fetch_constant));
      if (!texture || (texture->width == texture->guest_width && texture->height == texture->guest_height)) continue;
      float game[4];
      std::memcpy(game, &regs[first + (entry.constant << 2)], sizeof(game));
      auto equal = [](float a, float b) { return std::abs(a - b) <= std::abs(b) * 1e-5f; };
      float guest_width = float(texture->guest_width), guest_height = float(texture->guest_height);
      if (!equal(game[0], guest_width) || !equal(game[1], guest_height) || !equal(game[2], 1.0f / guest_width) ||
          !equal(game[3], 1.0f / guest_height)) {
        continue;
      }
      sized_constant = entry.constant;
      host_size[0] = float(texture->width);
      host_size[1] = float(texture->height);
      host_size[2] = 1.0f / host_size[0];
      host_size[3] = 1.0f / host_size[1];
      static bool logged = false;
      if (!logged) {
        logged = true;
        REXLOG_INFO("[native_x_renderer] the {} shader's c{} holds the size of the texture at fetch constant {}: its "
                    "host size {}x{} instead of the game's {}x{} (D93)",
                    stage ? "pixel" : "vertex", entry.constant, entry.fetch_constant, texture->width, texture->height,
                    texture->guest_width, texture->guest_height);
      }
      break;
    }
    std::array<std::pair<uint32_t, float>, 4> filter_sizes;  // a constant, and its x for the host's map
    uint32_t filter_size_count = 0;
    if (stage == 1 && shadow_filter_sizes_) {
      const ResolvedTexture* map_texture = nullptr;
      for (uint32_t used = shader->GetUsedTextureMaskAfterTranslation(); used && !map_texture; used &= used - 1) {
        const ResolvedTexture* texture = textures_->Resolved(regs.GetTextureFetch(uint32_t(std::countr_zero(used))));
        if (texture && texture->guest_width == texture->guest_height && texture->width != texture->guest_width) {
          map_texture = texture;
        }
      }
      if (map_texture) {
        const float size = float(map_texture->guest_width), host = float(map_texture->width);
        auto uses = [&](uint32_t c) { return c < 256 && (constants.float_bitmap[c >> 6] >> (c & 63)) & 1; };
        auto x = [&](uint32_t c) {
          float value;
          std::memcpy(&value, &regs[first + (c << 2)], sizeof(value));
          return value;
        };
        for (uint32_t i = 0; i < 4 && filter_size_count < 4; ++i) {
          for (uint64_t bits = constants.float_bitmap[i]; bits && filter_size_count < 4; bits &= bits - 1) {
            const uint32_t c = (i << 6) + uint32_t(std::countr_zero(bits));
            if (x(c) != size || !uses(c + 1) || std::abs(x(c + 1) * size - 1.0f) > 1e-5f) continue;
            filter_sizes[filter_size_count++] = {c, host};
            filter_sizes[filter_size_count++] = {c + 1, 1.0f / host};
          }
        }
        static bool logged = false;
        if (filter_size_count && !logged) {
          logged = true;
          REXLOG_INFO("[native_x_renderer] the game's shadow filter works on the host's texels: {}x{} instead of "
                      "{}x{} (pixel shader {:016x}, c{})",
                      map_texture->width, map_texture->height, map_texture->guest_width, map_texture->guest_height,
                      pixel_hash, filter_sizes[0].first);
        }
      }
    }
    // A run of consecutive constants at a time (the register file holds them in order): a shader's constants are
    // mostly whole ranges (matrices, bones, lights), and one copy per constant was a tenth of the renderer thread's
    // time in Kameo (D100).
    for (uint32_t i = 0; i < 4; ++i) {
      uint64_t bits = constants.float_bitmap[i];
      while (bits) {
        uint32_t start = uint32_t(std::countr_zero(bits));
        uint32_t count = uint32_t(std::countr_zero(~(bits >> start)));
        bits &= count >= 64 ? 0 : ~(((uint64_t(1) << count) - 1) << start);
        uint32_t first_register = (i << 6) + start;
        size_t bytes = size_t(count) * 16;
        std::memcpy(out, &regs[first + (first_register << 2)], bytes);
        if (own && stage == 1 && i == 3 && first_register < 226 && first_register + count > 224) {
          for (uint32_t k = 224; k < 226; ++k) {
            if (k >= first_register && k < first_register + count) std::memcpy(out + size_t(k - first_register) * 16, &effect_constants_[(k - 224) * 4], 16);
          }
        }
        if (sized_constant >= first_register && sized_constant < first_register + count) {
          std::memcpy(out + size_t(sized_constant - first_register) * 16, host_size, 16);
        }
        for (uint32_t k = 0; k < filter_size_count; ++k) {
          if (filter_sizes[k].first >= first_register && filter_sizes[k].first < first_register + count) {
            std::memcpy(out + size_t(filter_sizes[k].first - first_register) * 16, &filter_sizes[k].second,
                        sizeof(float));
          }
        }
        if (keep) {
          // From the register file, not from `out`: the mapped buffer is write-combined memory, slow to read back
          // (with DLAA in a GH Metallica song, a sixth of the renderer thread's time, D120).
          size_t kept = vertex_constants_.size();
          const auto* source = reinterpret_cast<const uint8_t*>(&regs[first + (first_register << 2)]);
          vertex_constants_.insert(vertex_constants_.end(), source, source + bytes);
          if (sized_constant >= first_register && sized_constant < first_register + count) {
            std::memcpy(vertex_constants_.data() + kept + size_t(sized_constant - first_register) * 16, host_size, 16);
          }
          for (uint32_t k = 0; k < count; ++k) vertex_registers_.push_back(uint8_t(first_register + k));
        }
        out += bytes;
      }
    }
  }
}

bool DrawPath::DrawAgain(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                         std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets, bool tiled, bool occlusion_query_open) {
  const Again& a = again_;
  const rg::RegisterFile& regs = *registers_;
  if (!a.on || !again_wanted_ || a.registers != constants_version[2] || a.vertex_hash != vertex_program.hash ||
      a.pixel_hash != pixel_program.hash || a.targets != targets || a.tiled != tiled || a.query != occlusion_query_open ||
      !copies.empty() || a.frame != device_->frames_presented() || a.aspect_box != aspect_box_ || a.depth_only != depth_only_ || !bound_valid_ || !viewport_valid_ ||
      committed_ != a.set || g_frame_log || jitter_on_ || object_motion_on_ || camera_vote_on_ || waiting_for_scene_ || camera_size_[0]) {
    return false;
  }
  const uint32_t initiator = regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR];
  if ((initiator ^ a.initiator) & 0xFFFF) return false;  // the high half is the number of indices
  if (texture_memo_.set != a.set || texture_memo_.pipeline != a.pipeline) return false;
  // Its data, asked for as the long way does: the game may have written it since. Anything copied or loaded ends the render pass.
  const uint64_t copies_before = memory_->copies();
  rg::PrimitiveProcessor::ProcessingResult primitives;
  again_copies_ = copies_before;
  if (!primitives_->Process(primitives) || !primitives.host_draw_vertex_count ||
      primitives.index_buffer_type != rg::PrimitiveProcessor::ProcessedIndexBufferType::kGuestDMA ||
      primitives.host_primitive_type != a.primitives.host_primitive_type ||
      primitives.host_vertex_shader_type != a.primitives.host_vertex_shader_type ||
      primitives.host_index_format != a.primitives.host_index_format ||
      primitives.host_shader_index_endian != a.primitives.host_shader_index_endian ||
      primitives.line_loop_closing_index != a.primitives.line_loop_closing_index ||
      primitives.host_primitive_reset_enabled != a.primitives.host_primitive_reset_enabled) {
    return false;
  }
  const uint32_t index_shift = a.index_type == VT_UINT16 ? 1 : 2;
  if (primitives.guest_index_base & ((1u << index_shift) - 1)) return false;
  guest_textures_->RequestTextures(a.used_textures);
  for (const auto& [address, size] : a.vertices) memory_->RequestRange(address, size);
  if (memory_->copies() != copies_before || textures_->Generation() != a.textures || !TexturesReadable(*a.set)) return false;

  rg::SpirvShaderTranslator::SystemConstants system = system_constants_;
  // Kept as the long way has it; only the shaders that fetch their own indices read it, and those are not drawn here (kVertex).
  if (system.flags & rg::SpirvShaderTranslator::kSysFlag_ComputeOrPrimitiveVertexIndexLoad) system.vertex_index_load_address = primitives.guest_index_base;
  system.vertex_base_index = regs.Get<int32_t>(rg::XE_GPU_REG_VGT_INDX_OFFSET);
  system.vertex_index_min = regs.Get<uint32_t>(rg::XE_GPU_REG_VGT_MIN_VTX_INDX);
  system.vertex_index_max = regs.Get<uint32_t>(rg::XE_GPU_REG_VGT_MAX_VTX_INDX);
  const uint32_t first_index = primitives.guest_index_base >> index_shift;
  if (again_check_) {
    // What it would use, against what the long way works out.
    const Pipeline* pipeline = a.pipeline;
    const BindingSet* set = a.set;
    const Viewport viewport = viewport_;
    const Rect scissor = scissor_;
    const auto shaders = std::pair(a.shaders[0], a.shaders[1]);
    const auto vertices = a.vertices;
    const uint32_t own = a.own;
    if (again_check_ == 2 && again_tried_ % 100000 == 7) ++system.vertex_index_min;
    ++again_tried_;
    const bool drawn = Draw(vertex_program, pixel_program, copies, targets, tiled, occlusion_query_open);
    const bool same = drawn && again_.on && again_.pipeline == pipeline && again_.set == set && last_first_index_ == first_index &&
                      again_.vertex_count == primitives.host_draw_vertex_count && !std::memcmp(&viewport, &viewport_, sizeof(viewport)) &&
                      scissor == scissor_ && shaders == std::pair(again_.shaders[0], again_.shaders[1]) && vertices == again_.vertices &&
                      own == again_.own && !std::memcmp(&system, &system_constants_, sizeof(system));
    if (!same && ++again_wrong_ <= 10) {
      REXLOG_WARN("[nxr-again] a draw differs: drawn {}, followed {}, pipeline {}, set {}, first index {}, count {}, viewport {}, system {}",
                  drawn, again_.on, again_.pipeline == pipeline, again_.set == set, last_first_index_ == first_index,
                  again_.vertex_count == primitives.host_draw_vertex_count, !std::memcmp(&viewport, &viewport_, sizeof(viewport)),
                  !std::memcmp(&system, &system_constants_, sizeof(system)));
    }
    if (!(again_tried_ % 500000)) REXLOG_INFO("[nxr-again] {} draws compared, {} different", again_tried_, again_wrong_);
    again_drawn_from_check_ = drawn;
    return true;
  }
  IDeviceContext* context = device_->context();
  memory_->PrepareForRead(context);
  const bool moved = system.vertex_base_index != system_constants_.vertex_base_index ||
                     system.vertex_index_min != system_constants_.vertex_index_min ||
                     system.vertex_index_max != system_constants_.vertex_index_max;
  system_constants_ = system;
  if (moved) {
    MappedBuffer map(context, system_constants_buffer_);
    std::memcpy(map.data(), &system_constants_, sizeof(system_constants_));
  }
  textures_->Replay(texture_memo_.record);
  UploadFloats(a.pipeline, a.shaders, a.pixel_hash, a.own, true);
  last_first_index_ = first_index;
  context->DrawIndexed({primitives.host_draw_vertex_count, a.index_type, DRAW_FLAG_NONE, 1, first_index});
  again_copies_ = UINT64_MAX;
  ++stats_.draws;
  ++stats_.drawn;
  if (!(++again_drawn_ % 5000000)) REXLOG_INFO("[nxr-again] {} draws took the short way", again_drawn_);
  return true;
}

bool DrawPath::DrawInternal(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                            std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets,
                            bool occlusion_query_open) {
  const rg::RegisterFile& regs = *registers_;
  IDeviceContext* context = device_->context();
  const uint64_t copies_at_start = std::min(std::exchange(again_copies_, UINT64_MAX), memory_->copies());  // D98

  xenos::EdramMode edram_mode = regs.Get<reg::RB_MODECONTROL>().edram_mode;
  if (edram_mode != xenos::EdramMode::kColorDepth && edram_mode != xenos::EdramMode::kDepthOnly) return false;

  // Shaders.
  // A program the SDK cannot analyze: where it came from, once (bring-up diagnostics).
  auto log_bad_program = [](const char* stage, const StateTracker::Program& program) {
    std::string dwords;
    for (size_t i = 0; i < program.ucode.size() && i < 512; ++i) {
      dwords += fmt::format(" {:08X}", rex::byte_swap(program.ucode[i]));
    }
    REXLOG_ERROR("[native_x_renderer] the {} program came from {} at {:#x} (packet {:#x}) in {}:{}", stage,
                 program.immediate ? "IM_LOAD_IMMEDIATE" : "IM_LOAD", program.address, program.packet,
                 CallName(program.loaded_by), dwords);
  };
  if (vertex_program.ucode.empty()) return false;
  bool new_failure = false;
  rg::SpirvShader* vertex_shader = FindShader(xenos::ShaderType::kVertex, vertex_program, &new_failure);
  if (!vertex_shader) {
    if (new_failure) log_bad_program("vertex", vertex_program);
    ++stats_.failed;
    return false;
  }
  if (vertex_shader->memexport_eM_written()) {
    NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] a vertex shader uses memory export: not supported yet");
    return false;
  }
  bool polygonal = draw_util::IsPrimitivePolygonal(regs);
  if (!draw_util::IsRasterizationPotentiallyDone(regs, polygonal)) return false;
  rg::SpirvShader* pixel_shader = nullptr;
  if (edram_mode == xenos::EdramMode::kColorDepth) {
    if (!pixel_program.ucode.empty()) {
      pixel_shader = FindShader(xenos::ShaderType::kPixel, pixel_program, &new_failure);
      if (!pixel_shader) {
        if (new_failure) log_bad_program("pixel", pixel_program);
        ++stats_.failed;
        return false;
      }
      // UFC3MONS: memory export from the pixel shader (UFC 3 compresses its created fighters' textures to DXT this
      // way and reads the result on the CPU): the destinations from the stream constants, read back after the draw.
      memexport_ranges_.clear();
      if (pixel_shader->memexport_eM_written()) {
        rex::graphics::draw_util::AddMemExportRanges(regs, *pixel_shader, memexport_ranges_);
        if (memexport_draws_ < 16 && !g_frame_log) {  // UFC3MONS diagnostic: the texture look-ups of the first ones
          g_frame_log = true;
          memexport_forced_log_ = true;
        }
        if (memexport_ranges_.empty()) {
          NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] a pixel shader exports to memory with no valid stream "
                                      "constant: skipped");
          return false;
        }
      }
      if (!draw_util::IsPixelShaderNeededWithRasterization(*pixel_shader, regs)) pixel_shader = nullptr;
      if (depth_only_ && !(regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_128_159] & 1)) pixel_shader = nullptr;
    }
  }
  reg::RB_DEPTHCONTROL depth_control = draw_util::GetNormalizedDepthControl(regs);
  uint32_t param_gen_position = UINT32_MAX;
  uint32_t interpolator_mask =
      pixel_shader ? vertex_shader->writes_interpolators() &
                         pixel_shader->GetInterpolatorInputMask(regs.Get<reg::SQ_PROGRAM_CNTL>(),
                                                                regs.Get<reg::SQ_CONTEXT_MISC>(), param_gen_position)
                   : 0;

  // Primitives and indices (this may upload the index range).
  rg::PrimitiveProcessor::ProcessingResult primitives;
  if (!primitives_->Process(primitives)) {
    NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] primitive processing failed (primitive type {})",
            uint32_t(regs.Get<reg::VGT_DRAW_INITIATOR>().prim_type));
    ++stats_.failed;
    return false;
  }
  static int32_t logged_draws = 0;
  if (logged_draws < REXCVAR_GET(native_x_renderer_draw_log)) {
    ++logged_draws;
    REXLOG_INFO("[native_x_renderer] draw {}: VGT_DRAW_INITIATOR {:08X} DMA base {:08X} size {:08X}; guest {} x{} -> host {} x{}, "
                "index buffer type {}, VS type {}, VS {:016X} PS {:016X}",
                logged_draws, regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR], regs[rg::XE_GPU_REG_VGT_DMA_BASE],
                regs[rg::XE_GPU_REG_VGT_DMA_SIZE], uint32_t(primitives.guest_primitive_type),
                primitives.guest_draw_vertex_count, uint32_t(primitives.host_primitive_type),
                primitives.host_draw_vertex_count, uint32_t(primitives.index_buffer_type),
                uint32_t(primitives.host_vertex_shader_type), vertex_shader->ucode_data_hash(),
                pixel_shader ? pixel_shader->ucode_data_hash() : 0);
  }
  if (!primitives.host_draw_vertex_count) return false;
  PRIMITIVE_TOPOLOGY topology;
  switch (primitives.host_primitive_type) {
    case xenos::PrimitiveType::kPointList: topology = PRIMITIVE_TOPOLOGY_POINT_LIST; break;
    case xenos::PrimitiveType::kLineList: topology = PRIMITIVE_TOPOLOGY_LINE_LIST; break;
    case xenos::PrimitiveType::kLineStrip: topology = PRIMITIVE_TOPOLOGY_LINE_STRIP; break;
    case xenos::PrimitiveType::kTriangleList: topology = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST; break;
    case xenos::PrimitiveType::kTriangleStrip: topology = PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; break;
    default:
      NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] host primitive type {} not supported",
              uint32_t(primitives.host_primitive_type));
      ++stats_.failed;
      return false;
  }

  // Shader modifications (VulkanPipelineCache::GetCurrent*ShaderModification, for a device without cull
  // distances).
  Translator& translator = shaders_->translator();
  auto program_cntl = regs.Get<reg::SQ_PROGRAM_CNTL>();
  auto clip_cntl = regs.Get<reg::PA_CL_CLIP_CNTL>();
  xenos::PrimitiveType guest_primitive_type = regs.Get<reg::VGT_DRAW_INITIATOR>().prim_type;
  Translator::Modification vertex_modification(translator.GetDefaultVertexShaderModification(
      vertex_shader->GetDynamicAddressableRegisterCount(program_cntl.vs_num_reg), primitives.host_vertex_shader_type));
  vertex_modification.vertex.interpolator_mask = interpolator_mask;
  vertex_modification.vertex.tessellation_mode = 0;
  // The planes themselves go with the system constants (FillSystemConstants), packed in the same order.
  const uint32_t clip_planes = !clip_cntl.clip_disable && shaders_->clip_distance() &&
                                       REXCVAR_GET(native_x_renderer_clip_planes)
                                   ? uint32_t(clip_cntl.ucp_ena)
                                   : 0;
  vertex_modification.vertex.user_clip_plane_count = rex::bit_count(clip_planes);
  vertex_modification.vertex.user_clip_plane_cull = 0;
  if (clip_planes) NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] user clip planes in use: {:06b}", clip_planes);
  vertex_modification.vertex.point_ps_ucp_mode = clip_cntl.ps_ucp_mode;
  if (primitives.host_vertex_shader_type == rg::Shader::HostVertexShaderType::kPointListAsTriangleStrip) {
    vertex_modification.vertex.output_point_parameters = uint32_t(param_gen_position != UINT32_MAX);
  } else {
    vertex_modification.vertex.output_point_parameters =
        uint32_t((vertex_shader->writes_point_size_edge_flag_kill_vertex() & 0b001) &&
                 guest_primitive_type == xenos::PrimitiveType::kPointList);
  }
  vertex_modification.vertex.vertex_kill_and = 0;
  // Translated on a worker thread (D34): until then the draw is skipped.
  bool translating = false;
  IShader* host_vertex_shader = FindHostShader(*vertex_shader, vertex_modification.value, translating);
  if (!host_vertex_shader && !translating) {
    ++stats_.failed;
    return false;
  }
  IShader* host_pixel_shader = nullptr;
  uint64_t pixel_modification_value = 0;  // for the storage (D42)
  if (pixel_shader) {
    Translator::Modification pixel_modification(translator.GetDefaultPixelShaderModification(
        pixel_shader->GetDynamicAddressableRegisterCount(program_cntl.ps_num_reg)));
    pixel_modification.pixel.interpolator_mask = interpolator_mask;
    // UFC3MONS (D151): the game samples its interpolators at pixel centers when it draws without MSAA. With the
    // player's MSAA the samples at a triangle's edge then take values from outside it: a bright rim on silhouettes.
    // With host samples, interpolate at centroids as the guest's own MSAA would.
    xenos::MsaaSamples interpolation_samples = regs.Get<reg::RB_SURFACE_INFO>().msaa_samples;
    xenos::SampleControl sample_control = regs.Get<reg::SQ_CONTEXT_MISC>().sc_sample_cntl;
    uint32_t host_samples = 1;
    for (const HostTarget* target : targets) {
      if (target) host_samples = std::max(host_samples, target->samples);
    }
    if (host_samples > 1 && REXCVAR_GET(native_x_renderer_msaa_centroid)) {
      if (interpolation_samples == xenos::MsaaSamples::k1X) {
        interpolation_samples = host_samples >= 4 ? xenos::MsaaSamples::k4X : xenos::MsaaSamples::k2X;
      }
      if (sample_control == xenos::SampleControl::kCentersOnly) sample_control = xenos::SampleControl::kCentroidsOnly;
    }
    pixel_modification.pixel.interpolators_centroid =
        interpolator_mask & ~xenos::GetInterpolatorSamplingPattern(interpolation_samples, sample_control,
                                                                   regs.Get<reg::SQ_INTERPOLATOR_CNTL>().sampling_pattern);
    if (param_gen_position < xenos::kMaxInterpolators) {
      pixel_modification.pixel.param_gen_enable = 1;
      pixel_modification.pixel.param_gen_interpolator = param_gen_position;
      pixel_modification.pixel.param_gen_point = uint32_t(guest_primitive_type == xenos::PrimitiveType::kPointList);
    } else {
      pixel_modification.pixel.param_gen_enable = 0;
      pixel_modification.pixel.param_gen_interpolator = 0;
      pixel_modification.pixel.param_gen_point = 0;
    }
    using DepthStencilMode = Translator::Modification::DepthStencilMode;
    pixel_modification.pixel.depth_stencil_mode =
        pixel_shader->implicit_early_z_write_allowed() &&
                (!pixel_shader->writes_color_target(0) ||
                 !draw_util::DoesCoverageDependOnAlpha(regs.Get<reg::RB_COLORCONTROL>()))
            ? DepthStencilMode::kEarlyHint
            : DepthStencilMode::kNoModifiers;
    bool pixel_translating = false;
    pixel_modification_value = pixel_modification.value;
    host_pixel_shader = FindHostShader(*pixel_shader, pixel_modification.value, pixel_translating);
    if (!host_pixel_shader && !pixel_translating) {
      ++stats_.failed;
      return false;
    }
    translating |= pixel_translating;
  }
  // D101: a draw into an offscreen target waits for its translations (the workers finish them on their own).
  // The clock is read only for a draw that waits (D139: once per draw, it was 1 % of the renderer thread).
  std::chrono::steady_clock::time_point wait_start{};
  auto waited_for = [&wait_start] {
    auto now = std::chrono::steady_clock::now();
    if (wait_start == std::chrono::steady_clock::time_point{}) wait_start = now;
    return now - wait_start;
  };
  bool waited = false;
  while (translating && wait_for_pipelines_ && waited_for() < kPipelineWaitLimit) {
    waited = true;
    std::this_thread::sleep_for(std::chrono::microseconds(200));
    translating = false;
    if (!host_vertex_shader) {
      host_vertex_shader = FindHostShader(*vertex_shader, vertex_modification.value, translating);
      if (!host_vertex_shader && !translating) {
        ++stats_.failed;
        return false;
      }
    }
    if (pixel_shader && !host_pixel_shader) {
      bool pixel_translating = false;
      host_pixel_shader = FindHostShader(*pixel_shader, pixel_modification_value, pixel_translating);
      if (!host_pixel_shader && !pixel_translating) {
        ++stats_.failed;
        return false;
      }
      translating |= pixel_translating;
    }
  }
  if (translating) {
    ++stats_.translating;
    if (steady_pass_) ++stats_.steady_skipped;
    return false;
  }

  // Render targets: the colors the pixel shader writes with a non-empty mask, depth if tested.
  uint32_t color_mask = pixel_shader && !depth_only_ ? draw_util::GetNormalizedColorMask(regs, pixel_shader->writes_color_targets()) : 0;
  ITextureView* render_target_views[4] = {};
  uint32_t render_target_count = 0, samples = 0;
  PipelineState state;
  state.Reset();
  for (uint32_t i = 0; i < 4; ++i) {
    if (!((color_mask >> (4 * i)) & 0xF)) continue;
    HostTarget* target = targets[i];
    if (!target) {
      color_mask &= ~(0xFu << (4 * i));
      continue;
    }
    render_target_views[i] = target->view;
    state.rtv_formats[i] = uint16_t(target->format);
    render_target_count = i + 1;
    samples = target->samples;
  }
  HostTarget* depth = (depth_control.z_enable || depth_control.stencil_enable) ? targets[4] : nullptr;
  samples_drawn_ |= samples;
  if (!render_target_count && !depth && occlusion_query_open && targets[4]) {
    // Hydro Thunder Hurricane issues a second occlusion query with z_enable=0 and color_mask=0 to
    // count total unoccluded samples (denominator for lamp glow/flare visibility). Bind the depth
    // target so Vulkan rasterizes the query volume with DepthEnable=False and DepthWrite=False.
    depth = targets[4];
  }
  if (!render_target_count && !depth) {
    ++stats_.no_targets;
    return false;
  }
  if (depth) {
    if (samples && depth->samples != samples) {
      NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] color and depth targets with different sample counts");
      ++stats_.failed;
      return false;
    }
    samples = depth->samples;
    state.dsv_format = uint16_t(depth->format);
  }
  // The target the draw's size and scale are taken from: the first color target, else depth.
  const HostTarget* sized = depth;
  for (uint32_t i = 0; i < render_target_count; ++i) {
    if (render_target_views[i]) {
      sized = targets[i];
      break;
    }
  }
  if (depth && (depth->reduced != sized->reduced || depth->shadow != sized->shadow || depth->native != sized->native)) {
    NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] color and depth targets at different scales (one reduced, D49, a "
                                "shadow map, D92, or a native reduced copy of the screen, D127)");
    ++stats_.failed;
    return false;
  }
  // A pixel shader that reads its pixel position reverts the scale of this target (D128, FillSystemConstants): the
  // render scale, the reduced one (D49), the shadow maps' (D92) or 1 for a native reduced copy of the screen (D127).
  // With native_x_renderer_scale_in_constants off, the render scale written into the translation, whatever the target.

  // Pipeline state (VulkanPipelineCache::GetCurrentStateDescription, in DiligentCore terms).
  state.vertex_shader = host_vertex_shader;
  state.pixel_shader = host_pixel_shader;
  state.render_target_count = uint8_t(render_target_count);
  state.samples = uint8_t(samples);
  state.topology = uint8_t(topology);
  auto mode_cntl = regs.Get<reg::PA_SU_SC_MODE_CNTL>();
  state.cull_mode = uint8_t(CULL_MODE_NONE);
  if (polygonal) {
    if (mode_cntl.cull_front) state.cull_mode = uint8_t(CULL_MODE_FRONT);
    if (mode_cntl.cull_back) state.cull_mode = uint8_t(CULL_MODE_BACK);
    xenos::PolygonType polygon_type = xenos::PolygonType::kTriangles;
    if (mode_cntl.poly_mode == xenos::PolygonModeEnable::kDualMode) {
      if (!mode_cntl.cull_front) polygon_type = std::min(polygon_type, mode_cntl.polymode_front_ptype);
      if (!mode_cntl.cull_back) polygon_type = std::min(polygon_type, mode_cntl.polymode_back_ptype);
    }
    state.wireframe = polygon_type != xenos::PolygonType::kTriangles &&
                      device_->device()->GetDeviceInfo().Features.WireframeFill == DEVICE_FEATURE_STATE_ENABLED;
    // The final pixels are the SDK Vulkan path's (see the viewport below), so its winding rule holds.
    state.front_counter_clockwise = mode_cntl.face ? 0 : 1;
  }
  state.depth_clip = !(clip_cntl.clip_disable &&
                       device_->device()->GetDeviceInfo().Features.DepthClamp == DEVICE_FEATURE_STATE_ENABLED);
  uint8_t stencil_reference = 0;
  if (depth) {
    state.depth_enable = depth_control.z_enable;
    state.depth_write = depth_control.z_enable && depth_control.z_write_enable;
    state.depth_func = depth_control.z_enable ? Compare(depth_control.zfunc) : Compare(xenos::CompareFunction::kAlways);
    if (depth_control.stencil_enable) {
      state.stencil_enable = 1;
      state.stencil_front[0] = Stencil(depth_control.stencilfail);
      state.stencil_front[1] = Stencil(depth_control.stencilzfail);
      state.stencil_front[2] = Stencil(depth_control.stencilzpass);
      state.stencil_front[3] = Compare(depth_control.stencilfunc);
      bool back = polygonal && depth_control.backface_enable;
      state.stencil_back[0] = back ? Stencil(depth_control.stencilfail_bf) : state.stencil_front[0];
      state.stencil_back[1] = back ? Stencil(depth_control.stencilzfail_bf) : state.stencil_front[1];
      state.stencil_back[2] = back ? Stencil(depth_control.stencilzpass_bf) : state.stencil_front[2];
      state.stencil_back[3] = back ? Compare(depth_control.stencilfunc_bf) : state.stencil_front[3];
      // One mask and reference for both faces: the back face's only when drawing back faces only (the
      // SDK's fallback for devices without separate masks).
      auto ref_mask = regs.Get<reg::RB_STENCILREFMASK>(back && mode_cntl.cull_front ? rg::XE_GPU_REG_RB_STENCILREFMASK_BF
                                                                                    : rg::XE_GPU_REG_RB_STENCILREFMASK);
      state.stencil_read_mask = uint8_t(ref_mask.stencilmask);
      state.stencil_write_mask = uint8_t(ref_mask.stencilwritemask);
      stencil_reference = uint8_t(ref_mask.stencilref);
    }
    float slope = 0.0f, constant = 0.0f;
    draw_util::GetPreferredFacePolygonOffset(regs, polygonal, slope, constant);
    state.depth_bias = draw_util::GetD3D10IntegerPolygonOffset(regs.Get<reg::RB_DEPTH_INFO>().depth_format, constant);
    // The slope is per host pixel, smaller at a higher scale: the factor grows with the target's scale, as on the
    // Xenos path (the larger axis, for more bias rather than less), so the bias stays what the game asked (D92).
    state.slope_scaled_depth_bias =
        slope * xenos::kPolygonOffsetScaleSubpixelUnit * std::max(sized->scale.x, sized->scale.y);
  } else {
    state.depth_func = Compare(xenos::CompareFunction::kAlways);
  }
  for (uint32_t i = 0; i < render_target_count; ++i) {
    PipelineState::Target& target = state.targets[i];
    target.write_mask = uint8_t((color_mask >> (4 * i)) & 0xF);
    if (!target.write_mask) continue;
    auto blend = regs.Get<reg::RB_BLENDCONTROL>(reg::RB_BLENDCONTROL::rt_register_indices[i]);
    target.src = uint8_t(BlendFactor(blend.color_srcblend, false));
    target.dst = uint8_t(BlendFactor(blend.color_destblend, false));
    target.op = uint8_t(BlendOp(blend.color_comb_fcn));
    target.src_alpha = uint8_t(BlendFactor(blend.alpha_srcblend, true));
    target.dst_alpha = uint8_t(BlendFactor(blend.alpha_destblend, true));
    target.op_alpha = uint8_t(BlendOp(blend.alpha_comb_fcn));
    target.blend_enable = !(target.src == BLEND_FACTOR_ONE && target.dst == BLEND_FACTOR_ZERO &&
                            target.op == BLEND_OPERATION_ADD && target.src_alpha == BLEND_FACTOR_ONE &&
                            target.dst_alpha == BLEND_FACTOR_ZERO && target.op_alpha == BLEND_OPERATION_ADD);
    if (!target.blend_enable) target.src = target.dst = target.op = target.src_alpha = target.dst_alpha = target.op_alpha = 0;
  }
  // Alpha to coverage on host targets with one sample (D69). With the game's MSAA it covers a fraction of
  // each pixel's samples equal to the alpha, and the resolve blends them with what is behind; the shader's
  // dither does it in 2x2 pixels instead, which shows as dots. So the dither is off, a target that does not
  // blend blends by the alpha, and a draw that writes depth writes it where the alpha is at least 0.5
  // (FillSystemConstants): mostly covered pixels still hide what is drawn behind them later. A target that
  // blends already (GRAW fades objects with alpha blending and alpha to coverage together) keeps its blend:
  // somewhat more opaque than the game's MSAA where the alpha is between 0 and 1. On a surface the game draws at 1x,
  // the console dithers too, and its objects are solid there: the dither stays (D114; blending made GH Metallica's
  // hair and Kameo's grass see-through). The translated shader dithers through its sample mask, which needs the
  // GPU's sample rate shading (D138): without it alpha to coverage is off on such a surface.
  bool guest_msaa = regs.Get<reg::RB_SURFACE_INFO>().msaa_samples != xenos::MsaaSamples::k1X;
  bool alpha_to_coverage_blended = (guest_msaa ? alpha_to_coverage_blend_.msaa : alpha_to_coverage_blend_.one) &&
                                   pixel_shader && regs.Get<reg::RB_COLORCONTROL>().alpha_to_mask_enable;
  if (alpha_to_coverage_blended) {
    for (uint32_t i = 0; i < render_target_count; ++i) {
      PipelineState::Target& target = state.targets[i];
      if (!target.write_mask || target.blend_enable) continue;
      target.blend_enable = 1;
      target.src = target.src_alpha = uint8_t(BLEND_FACTOR_SRC_ALPHA);
      target.dst = target.dst_alpha = uint8_t(BLEND_FACTOR_INV_SRC_ALPHA);
      target.op = target.op_alpha = uint8_t(BLEND_OPERATION_ADD);
    }
  }
  bool created = false;
  Pipeline* pipeline = last_pipeline_;
  if (!pipeline || !(state == last_state_)) {
    pipeline = pipelines_->Get(state, *vertex_shader, pixel_shader, &created);
    last_state_ = state;
    last_pipeline_ = pipeline;
  }
  if (created) {
    // And known from now on in this one: with another effect chosen, or the track loaded again, it is made ahead of its draws. What
    // was first seen since the start was not, and the objects with it were missing for seconds of the race while they compiled.
    if (pixel_shader) {
      const uint64_t hash = pixel_shader->ucode_data_hash();
      const PipelineStorage::PipelineRecord record{vertex_shader->ucode_data_hash(), vertex_modification.value, hash, pixel_modification_value, state};
      if (with_pixel_keys_.insert(RacePipelineKey(record) + state.samples).second) {
        const Stored drawn{vertex_shader, vertex_modification.value, pixel_shader, pixel_modification_value, state, false};
        with_pixel_[hash].push_back(drawn);
        if (shaders_->IsOwn(*pixel_shader)) own_known_.push_back(drawn);
      }
    }
    // Kept for the next run (D42).
    if (storage_) {
      if (const auto own = pixel_shader ? own_ucode_.find(pixel_shader->ucode_data_hash()) : own_ucode_.end(); own != own_ucode_.end()) {
        storage_->AddShader(uint8_t(xenos::ShaderType::kPixel) | ShaderCache::kOwnType, own->first, own->second.data(), uint32_t(own->second.size()));
        storage_->AddTranslation(uint8_t(xenos::ShaderType::kPixel), own->first, pixel_modification_value);
        storage_->AddTranslation(uint8_t(xenos::ShaderType::kVertex), vertex_shader->ucode_data_hash(), vertex_modification.value);
      }
      storage_->AddPipeline({vertex_shader->ucode_data_hash(), vertex_modification.value,
                             pixel_shader ? pixel_shader->ucode_data_hash() : 0,
                             pixel_modification_value, state});
    }
    if (REXCVAR_GET(native_x_renderer_log_race_pipelines) && steady_frames_ >= 30) {
      REXLOG_INFO("[nxr-race] {:016X}",
                  RacePipelineKey({vertex_shader->ucode_data_hash(), vertex_modification.value,
                                   pixel_shader ? pixel_shader->ucode_data_hash() : 0, pixel_modification_value, state}));
    }
    if (!pipelines_->WasParked(state)) {
      ++pipelines_unsaved_;
      frames_since_created_ = 0;
    }
  }
  if (!pipeline) {
    NATIVE_X_RENDERER_WARN_ONCE("[native_x_renderer] pipeline creation failed (more failures are not logged)");
    ++stats_.failed;
    return false;
  }
  // The player changed an effect: drawn as it was until its pipeline with the new values is there.
  if (pixel_shader && !pipeline->failed && !pipelines_->Ready(*pipeline) && shaders_->IsOwn(*pixel_shader)) {
    shaders_->OlderOwn(*pixel_shader, pixel_modification_value, older_);
    for (IShader* older : older_) {
      PipelineState before = state;
      before.pixel_shader = older;
      Pipeline* was = pipelines_->Find(before);
      // One made ahead and let go: from the driver's cache, at once.
      if (!was && pipelines_->WasParked(before)) was = pipelines_->Get(before, *vertex_shader, pixel_shader);
      if (was && pipelines_->Ready(*was)) {
        pipeline = was;
        break;
      }
    }
  }
  // D101: a draw into an offscreen target waits for its pipeline (DiligentCore's threads compile it).
  while (wait_for_pipelines_ && !pipeline->failed && !pipelines_->Ready(*pipeline) &&
         waited_for() < kPipelineWaitLimit) {
    waited = true;
    // Meanwhile the pipelines the next draws need go on being made: one after the other, a scene's first picture took 20 s.
    if (!own_urgent_.empty() || !own_later_.empty()) {
      SettleStored(pipeline);
      PrepareOwn();
    }
    std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  if (waited) {
    double ms = std::chrono::duration<double, std::milli>(waited_for()).count();
    ++stats_.waited;
    stats_.waited_ms += ms;
    stats_.max_waited_ms = std::max(stats_.max_waited_ms, ms);
    // A wait the player feels (D126): which pass it was.
    if (ms >= kLongPipelineWaitMs) {
      const HostTarget* target = nullptr;
      for (const HostTarget* candidate : targets) {
        if (candidate && !target) target = candidate;
      }
      if (target) {
        REXLOG_INFO("[native_x_renderer] a draw waited {:.0f} ms for its pipeline (D101): target {}x{}{}, drawn on {} frames", ms,
                    target->guest_width, target->guest_height, target->depth ? " depth" : "", target->drawn_frames);
      }
    }
  }
  if (!pipelines_->Ready(*pipeline)) {
    // Still compiling (D28), or failed (logged): the draw is skipped.
    ++(pipeline->failed ? stats_.failed : stats_.compiling);
    if (steady_pass_ && !pipeline->failed) ++stats_.steady_skipped;
    return false;
  }

  // Viewport and scissor. DiligentCore's Vulkan backend flips Y with a negative viewport height, as
  // Direct3D does, so the translated shaders produce bottom-left-origin NDC (the SDK's D3D12 setting).
  // Both are computed in guest pixels and scaled when they are set (D37): the viewport's NDC transform is
  // relative to it, and Vulkan takes a fractional viewport.
  // Float24 depth keeps the guest's values (full_float24_in_0_to_1 false): the SDK halves it to move EDRAM
  // data through depth and doubles it back in its resolves, but here resolves copy host depth as it is,
  // and shaders compare sampled depth with depth they compute (shadow maps).
  // The viewport stays within the device's maxViewportDimensions once scaled (D134): a draw without clipping gets a
  // viewport of 8192 guest pixels, 22016 host pixels at 3440x1440, past AMD's 16384. The bound is given in guest
  // pixels, and the SDK moves what does not fit into the NDC scale and offset, as its own Vulkan path does.
  const uint32_t viewport_max[2] = {
      std::clamp(uint32_t(float(device_->max_viewport_width()) / std::max(sized->scale.x, 1.0f)), 1u, 16384u),
      std::clamp(uint32_t(float(device_->max_viewport_height()) / std::max(sized->scale.y, 1.0f)), 1u, 16384u)};
  draw_util::ViewportInfo viewport_info;
  draw_util::GetHostViewportInfo(regs, 1, 1, true, viewport_max[0], viewport_max[1], true, depth_control, false, false,
                                 pixel_shader && pixel_shader->writes_depth(), viewport_info);
  if (!viewport_info.xy_extent[0] || !viewport_info.xy_extent[1]) return false;
  draw_util::Scissor scissor;
  draw_util::GetScissor(regs, scissor);
  if (!scissor.extent[0] || !scissor.extent[1]) return false;

  // Textures: loaded (or found up to date) before the vertex data, as the SDK does; the loads upload the
  // guest memory they read.
  uint32_t used_texture_mask = vertex_shader->GetUsedTextureMaskAfterTranslation() |
                               (pixel_shader ? pixel_shader->GetUsedTextureMaskAfterTranslation() : 0);
  guest_textures_->RequestTextures(used_texture_mask);
  // D139: whether the last draw's texture look-ups hold for this one (see DrawPath::TextureMemo).
  const float lod_bias = sized->reduced ? std::log2(sized->scale.x / scale_.x) : 0.0f;
  // Not in a shadow map: only the holes of a leaf are read there, and the forced 16x was most of what the leaves of the monsters' island
  // cost, 1 ms of a handheld's frame. The game's own filter.
  const int32_t anisotropic = depth_only_ && !REXCVAR_GET(native_x_renderer_shadow_anisotropic) ? -1 : textures_->AnisotropicOverride();
  const uint64_t texture_generation = textures_->Generation();
  const uint32_t* fetch_words = &regs[rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0];
  bool textures_kept = pipeline->binding_sets_on && texture_memo_.set && texture_memo_.pipeline == pipeline &&
                       texture_memo_.generation == texture_generation && texture_memo_.used_mask == used_texture_mask &&
                       texture_memo_.lod_bias == lod_bias && texture_memo_.anisotropic == anisotropic &&
                       !g_frame_log;  // UFC3MONS: the frame log lists every draw's look-ups
  for (uint32_t used = used_texture_mask, index; textures_kept && rex::bit_scan_forward(used, &index);) {
    used &= ~(1u << index);
    const uint32_t* words = fetch_words + 6 * index;
    const std::array<uint32_t, 6>& kept = texture_memo_.fetch[index];
    textures_kept = ((words[0] ^ kept[0]) | (words[1] ^ kept[1]) | (words[2] ^ kept[2]) | (words[3] ^ kept[3]) |
                     (words[4] ^ kept[4]) | (words[5] ^ kept[5])) == 0;
  }
  // A draw that looks its textures up again writes their values into the system constants: the memo holds only once
  // the same draw has kept its own (below).
  if (!textures_kept) texture_memo_.set = nullptr;

  // Vertex data: every vertex fetch constant the vertex shader uses.
  const rg::Shader::ConstantRegisterMap& vertex_constants = vertex_shader->constant_register_map();
  uint32_t first_vertex_address = 0;  // for the object motion's key (D48)
  vertex_ranges_.clear();
  again_.vertices.clear();
  bool plain_vertices = true;
  for (uint32_t i = 0; i < std::size(vertex_constants.vertex_fetch_bitmap); ++i) {
    uint32_t bits = vertex_constants.vertex_fetch_bitmap[i];
    uint32_t bit;
    while (rex::bit_scan_forward(bits, &bit)) {
      bits &= ~(1u << bit);
      xenos::xe_gpu_vertex_fetch_t fetch = regs.GetVertexFetch(i * 32 + bit);
      if (!VertexFetchUsable(fetch)) {
        // UFC3MONS: the GPU ignores the type: a vertex fetch through a constant of another kind (UFC 3's screen-space
        // shadow passes fetch their quad through texture constant 0) reads the memory its dwords point at, which the
        // SDK's shared memory holds. Uploaded too, a few KB at most (the dwords' "size" is a texture's fields).
        plain_vertices = false;
        uint32_t address = (fetch.address << 2) & 0x1FFFFFFFu;
        memory_->RequestRange(address, std::min<uint32_t>(fetch.size << 2, 4096));
        continue;
      }
      if (!first_vertex_address) first_vertex_address = fetch.address;
      memory_->RequestRange(fetch.address << 2, fetch.size << 2);
      again_.vertices.emplace_back(uint32_t(fetch.address) << 2, uint32_t(fetch.size) << 2);
      if (object_motion_on_) vertex_ranges_.push_back({i * 32 + bit, uint32_t(fetch.address) << 2, uint32_t(fetch.size) << 2});
    }
  }
  if (pipeline->memexport) {
    // The shader may touch only part of a stream. Readback copies the whole declared range,
    // so seed the destination from guest memory to preserve the bytes the shader leaves alone.
    for (const auto& range : memexport_ranges_) {
      const uint32_t address = range.base_address_dwords << 2;
      if (!memory_->RequestRange(address, range.size_bytes)) {
        REXLOG_ERROR("[native_x_renderer] could not synchronize memexport stream at {:#x} ({} bytes)",
                     address, range.size_bytes);
        ++stats_.failed;
        return false;
      }
    }
  }
  // An inline draw's data, if the game reused its memory since the draw was captured (D71).
  const float soft_trails = float(REXCVAR_GET(native_x_renderer_soft_trails));
  const bool trail = soft_trails > 0 && vertex_program.hash == 0xF5EB9C3AC7FA7A61ull && pixel_program.hash == 0x5469CC95CEDCD70Cull;
  for (const Copy& copy : copies) {
    std::vector<uint8_t> softened;
    if (trail) softened = SoftTrail(copy.data, copy.size, soft_trails);
    if (memory_->WriteIfChanged(context, copy.address, softened.empty() ? copy.data : softened.data(), copy.size)) ++stats_.inline_restored;
  }
  if (primitives_->UploadConverted()) ++stats_.copies;
  // This draw's own data or textures copied, ending the render pass: the queued draws' data copied now too (D98).
  if (upload_ahead_ && memory_->copies() != copies_at_start) upload_ahead_();
  stats_.copies += memory_->TakeCopies();
  stats_.uploaded_bytes += memory_->TakeUploadedBytes();
  stats_.unchanged_bytes += memory_->TakeUnchangedBytes();
  stats_.unwatched_hashed_bytes += memory_->TakeUnwatchedHashedBytes();
  memory_->PrepareForRead(context);

  // Constants.
  DrawContext draw{&regs,
                   &primitives,
                   &viewport_info,
                   polygonal,
                   used_texture_mask,
                   alpha_to_coverage_blended,
                   state.depth_enable && state.depth_write,
                   sized->samples,
                   sized->scale,
                   textures_kept};
  FillSystemConstants(draw);
  // UFC3MONS: native_x_renderer_depth_pull: 1 - z is proportional to 1 / w, so it is scaled for a nearer w.
  if (const float pull = DepthPull(vertex_program.hash, pixel_program.hash); pull > 0.0f && depth) {
    system_constants_.ndc_scale[2] *= 1.0f + pull;
    system_constants_.ndc_offset[2] = system_constants_.ndc_offset[2] * (1.0f + pull) - pull;
  }
  const uint64_t frame = device_->frames_presented();
  if (uploaded_frame_ != frame) {
    lean_ = REXCVAR_GET(native_x_renderer_lean_draws);
    g_lean_draws.store(lean_, std::memory_order_relaxed);
    again_wanted_ = lean_ && REXCVAR_GET(native_x_renderer_draw_again) && REXCVAR_GET(native_x_renderer_draw_digest).empty();
    again_check_ = REXCVAR_GET(native_x_renderer_draw_again_check);
  }
  {
    MappedBuffer map(context, system_constants_buffer_);
    std::memcpy(map.data(), &system_constants_, sizeof(system_constants_));
  }
  const rg::SpirvShader* stage_shaders[2] = {vertex_shader, pixel_shader};
  // The vertex shader's are also kept for the object motion (D48).
  vertex_constants_.clear();
  vertex_registers_.clear();
  const auto own_shader = own_shaders_.find(pixel_program.hash);
  const uint32_t own = own_shader == own_shaders_.end() ? 0 : own_shader->second;
  if (own && REXCVAR_GET(native_x_renderer_fx_fold_verify)) {
    if (const auto* fixed = shaders_->Fixed(pixel_program.hash)) {
      for (size_t i = 0; i + 5 <= fixed->size(); i += 5) {
        ++own_fixed_checked_;
        if (std::memcmp(&regs[rg::XE_GPU_REG_SHADER_CONSTANT_256_X + ((*fixed)[i] << 2)], &(*fixed)[i + 1], 16) && ++own_fixed_wrong_ <= 5)
          REXLOG_WARN("[nxr-fx-fold] {:016X}: c{} is not what its text says", pixel_program.hash, (*fixed)[i]);
      }
      if (own_fixed_checked_ >> 18 != (own_fixed_checked_ - fixed->size() / 5) >> 18)
        REXLOG_INFO("[nxr-fx-fold] {} numbers checked, {} different", own_fixed_checked_, own_fixed_wrong_);
    }
  }
  scene_view_draw_ = own == 2;
  UploadFloats(pipeline, stage_shaders, pixel_program.hash, own, textures_kept);
  // The bool/loop constants: uploaded when they differ from the last upload of this frame (D81); they rarely
  // change. The fetch constants change with nearly every draw (its textures): compared, they cost more than the
  // upload they would save.
  const auto* bool_loop = reinterpret_cast<const uint8_t*>(&regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031]);
  if (uploaded_frame_ != frame || std::memcmp(uploaded_bool_loop_.data(), bool_loop, kBoolLoopConstantsSize)) {
    MappedBuffer map(context, bool_loop_constants_buffer_);
    std::memcpy(map.data(), bool_loop, kBoolLoopConstantsSize);
    std::memcpy(uploaded_bool_loop_.data(), bool_loop, kBoolLoopConstantsSize);
    uploaded_frame_ = frame;
  }
  {
    MappedBuffer map(context, fetch_constants_buffer_);
    std::memcpy(map.data(), &regs[rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0], kFetchConstantsSize);
  }

  // Textures and samplers. Drawn at the reduced scale (D49), the samplers take the mip bias for it: log2 of
  // the reduced scale over the render scale (NVIDIA's DLSS guide), for the detail the upscaler brings back.
  // Each variable set only when its object changes (D82): in Kameo's first level 2 % of them do. With binding sets
  // (D111) the objects are listed instead, per stage the textures then the samplers, and the set for them found.
  // The last draw's set when its look-ups hold (D139), their side effects repeated.
  bool bindings_changed = false;
  const bool binding_sets = pipeline->binding_sets_on;
  if (binding_sets) binding_objects_.clear();
  if (textures_kept) {
    textures_->Replay(texture_memo_.record);
  } else {
    textures_->BeginDraw();
    point_sampled_.clear();
  }
  for (uint32_t stage = 0; stage < 2 && !textures_kept; ++stage) {
    const rg::SpirvShader* shader = stage_shaders[stage];
    if (!shader) continue;
    const auto& texture_bindings = shader->GetTextureBindingsAfterTranslation();
    if (g_frame_log && !texture_bindings.empty()) g_frame_log_textures += stage ? " PS:" : " VS:";  // UFC3MONS
    for (size_t i = 0; i < texture_bindings.size() && i < pipeline->textures[stage].size(); ++i) {
      if (binding_sets) {
        IDeviceObject* view = nullptr;
        if (pipeline->textures[stage][i]) {
          const auto& binding = texture_bindings[i];
          view = textures_->View(binding.fetch_constant, regs.GetTextureFetch(binding.fetch_constant),
                                 binding.dimension, binding.is_signed);
          if (stage && LeftoverNormalMap(pixel_program.hash, regs, binding.fetch_constant)) view = textures_->Black2D();
        }
        binding_objects_.push_back(view);
        continue;
      }
      if (IShaderResourceVariable* variable = pipeline->textures[stage][i]) {
        const auto& binding = texture_bindings[i];
        IDeviceObject* view = textures_->View(binding.fetch_constant, regs.GetTextureFetch(binding.fetch_constant),
                                              binding.dimension, binding.is_signed);
        if (stage && LeftoverNormalMap(pixel_program.hash, regs, binding.fetch_constant)) view = textures_->Black2D();
        if (pipeline->texture_objects[stage][i] != view) {
          variable->Set(view);
          pipeline->texture_objects[stage][i] = view;
          ++stats_.bindings_set;
          bindings_changed = true;
        }
        pipeline->textures_set = true;
      }
    }
    const auto& sampler_bindings = shader->GetSamplerBindingsAfterTranslation();
    if (stage == 1) {  // UFC3MONS: point-sampled textures of the pixel shader (feedback rule)
      for (const auto& binding : sampler_bindings) {
        xenos::xe_gpu_texture_fetch_t fetch = regs.GetTextureFetch(binding.fetch_constant);
        auto pick = [](xenos::TextureFilter b, xenos::TextureFilter f) {
          return b == xenos::TextureFilter::kUseFetchConst ? f : b;
        };
        if (pick(binding.mag_filter, fetch.mag_filter) == xenos::TextureFilter::kPoint &&
            pick(binding.min_filter, fetch.min_filter) == xenos::TextureFilter::kPoint) {
          point_sampled_.push_back(fetch.base_address << 12);
        }
      }
    }
    for (size_t i = 0; i < sampler_bindings.size() && i < pipeline->samplers[stage].size(); ++i) {
      if (binding_sets) {
        binding_objects_.push_back(
            pipeline->samplers[stage][i]
                ? textures_->Sampler(regs.GetTextureFetch(sampler_bindings[i].fetch_constant), sampler_bindings[i],
                                     lod_bias, anisotropic)
                : nullptr);
        continue;
      }
      if (IShaderResourceVariable* variable = pipeline->samplers[stage][i]) {
        IDeviceObject* sampler =
            textures_->Sampler(regs.GetTextureFetch(sampler_bindings[i].fetch_constant), sampler_bindings[i], lod_bias, anisotropic);
        if (pipeline->sampler_objects[stage][i] != sampler) {
          variable->Set(sampler);
          pipeline->sampler_objects[stage][i] = sampler;
          ++stats_.bindings_set;
          bindings_changed = true;
        }
      }
    }
  }

  // D111: the pipeline's binding set for these objects, created on first use.
  BindingSet* set = nullptr;
  if (textures_kept) {
    set = texture_memo_.set;
  } else if (binding_sets) {
    bool created = false;
    set = pipelines_->FindSet(*pipeline, binding_objects_, device_->frames_presented(), &created);
    if (!set) {
      ++stats_.failed;
      texture_memo_.set = nullptr;
      return false;
    }
    if (created) ++stats_.binding_sets_created;
    // Kept for the next draw if no look-up changed the generation meanwhile (an invalidation applied).
    if (textures_->Generation() == texture_generation) {
      texture_memo_.pipeline = pipeline;
      texture_memo_.set = set;
      texture_memo_.generation = texture_generation;
      texture_memo_.used_mask = used_texture_mask;
      texture_memo_.lod_bias = lod_bias;
      texture_memo_.anisotropic = anisotropic;
      for (uint32_t used = used_texture_mask, index; rex::bit_scan_forward(used, &index);) {
        used &= ~(1u << index);
        std::memcpy(texture_memo_.fetch[index].data(), fetch_words + 6 * index, 6 * sizeof(uint32_t));
      }
      texture_memo_.record = textures_->record();
    } else {
      texture_memo_.set = nullptr;
    }
  }

  // Record the draw. The targets are bound only when they change (D30).
  std::array<ITextureView*, 5> views{render_target_views[0], render_target_views[1], render_target_views[2],
                                     render_target_views[3], depth ? depth->view : nullptr};
  const char* kind = own == 2 ? "water" : render_target_count && state.targets[0].blend_enable ? "blended" : own ? "ours" : "draws";
  if (gpu_passes::ByShader()) {
    static std::unordered_map<uint64_t, std::string> names;
    const uint64_t hash = pixel_shader ? pixel_shader->ucode_data_hash() : 0;
    std::string& name = names[hash ^ uintptr_t(kind)];
    if (name.empty()) name = fmt::format("{} {:016X} z{}{}", kind, hash, state.depth_enable ? state.depth_func : 0, state.depth_write ? "w" : "");
    kind = name.c_str();
  }
  if (gpu_passes::Pass(context, kind, render_target_count ? render_target_views[0] : views[4])) bound_valid_ = false;
  if (!bound_valid_ || bound_count_ != render_target_count || bound_ != views) {
    context->SetRenderTargets(render_target_count, render_target_views, views[4],
                              RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    bound_ = views;
    bound_count_ = render_target_count;
    bound_valid_ = true;
    viewport_valid_ = false;  // DiligentCore sets the viewport to the targets' size (D81)
    committed_ = nullptr;     // and the shader resources are committed again, transitioning what was a target (D82)
  }
  context->SetPipelineState(pipeline == last_pipeline_ && pixel_shader && pipeline->signature ? Answered(*pipeline, state, regs).pso : pipeline->pso);
  // The shader resources are committed when something changed since the last draw committed them (D82): another
  // pipeline, a texture or sampler, the render targets, or a texture no longer readable (loaded, copied or drawn
  // into since). DiligentCore allocates and writes a descriptor set for the textures and samplers on every
  // commit; in Kameo's first level three draws in four have the last draw's pipeline and resources.
  // The commit transitions only when a texture needs it (D131): the guest memory is made readable before the draw
  // (GuestMemory::PrepareForRead) and the constant buffers are dynamic, so with every texture readable DiligentCore's
  // walk over the binding's resources, every slot of the resource signature, finds nothing to do.
  if (set) {
    // D111: the set's binding, its variables written when it was created; committed when it is not the last
    // committed one, or one of its textures is no longer readable.
    const bool readable = TexturesReadable(*set);
    if (committed_ != set || !readable) {
      context->CommitShaderResources(
          set->srb, readable ? RESOURCE_STATE_TRANSITION_MODE_NONE : RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      committed_ = set;
      ++stats_.committed;
    }
  } else {
    const bool readable = TexturesReadable(*pipeline) && !pipeline->memexport;
    if (bindings_changed || committed_ != pipeline || !readable) {
      context->CommitShaderResources(
          pipeline->srb, readable ? RESOURCE_STATE_TRANSITION_MODE_NONE : RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      committed_ = pipeline;
      ++stats_.committed;
    }
  }
  pipeline->last_drawn = device_->frames_presented();
  // Guest pixels to host pixels: the target's scale per axis (the render scale, D37, D38; the reduced one,
  // D49); in a 2D layer kept at the game's aspect ratio (D43), the smaller of the two on both axes, and an
  // offset that centers the target's guest area in its host size.
  const RenderScale& target_scale = sized->scale;
  float scale_x = target_scale.x, scale_y = target_scale.y, offset_x = 0.0f, offset_y = 0.0f;
  if (aspect_box_ && target_scale.x != target_scale.y) {
    float uniform = std::min(target_scale.x, target_scale.y);
    offset_x = float(sized->guest_width) * (target_scale.x - uniform) * 0.5f;
    offset_y = float(sized->guest_height) * (target_scale.y - uniform) * 0.5f;
    scale_x = scale_y = uniform;
  }
  // As RenderScale::HostX/HostY outside a box.
  auto host_x = [&](int64_t x) { return int32_t(std::floor(double(offset_x) + double(x) * scale_x + 0.5)); };
  auto host_y = [&](int64_t y) { return int32_t(std::floor(double(offset_y) + double(y) * scale_y + 0.5)); };
  Viewport viewport;
  viewport.TopLeftX = offset_x + float(viewport_info.xy_offset[0]) * scale_x;
  viewport.TopLeftY = offset_y + float(viewport_info.xy_offset[1]) * scale_y;
  viewport.Width = float(viewport_info.xy_extent[0]) * scale_x;
  viewport.Height = float(viewport_info.xy_extent[1]) * scale_y;
  viewport.MinDepth = viewport_info.z_min;
  viewport.MaxDepth = viewport_info.z_max;
  // The temporal antialiasing's jitter (D47): the main 3D view's image is shifted by a sub-pixel offset,
  // different every frame. The scissor stays. A view found from the draws (D119) starts at its first depth-writing
  // draw of that size with a perspective matrix.
  bool output_sized = sized->guest_width == jitter_size_[0] && sized->guest_height == jitter_size_[1];
  if (waiting_for_scene_ && !jitter_on_ && output_sized && state.depth_write && !vertex_registers_.empty()) {
    uint32_t matrix = 0;
    bool transposed = false;
    if (CameraVote::FindMatrix(vertex_constants_.data(), vertex_registers_.data(), uint32_t(vertex_registers_.size()),
                               matrix, transposed)) {
      jitter_on_ = jitter_scene_;
      waiting_for_scene_ = false;
      scene_started_ = true;
      scene_start_matrix_ = CameraVote::MatrixAt(vertex_constants_.data(), matrix, transposed);
    }
  }
  if (camera_size_[0] && sized->guest_width == camera_size_[0] && sized->guest_height == camera_size_[1] && state.depth_write &&
      !vertex_registers_.empty()) {
    uint32_t matrix = 0;
    bool transposed = false;
    if (CameraVote::FindMatrix(vertex_constants_.data(), vertex_registers_.data(), uint32_t(vertex_registers_.size()),
                               matrix, transposed)) {
      camera_matrix_ = CameraVote::MatrixAt(vertex_constants_.data(), matrix, transposed);
      camera_found_ = true;
      camera_size_[0] = 0;
    }
  }
  bool water_seen = false;
  // Where the mirror of the water shows other water (Area 51, by the alien ship), that one is drawn with the camera turned over: two
  // cameras in a picture, and all our reflections went out for seconds. Only the scene's own counts.
  if (std::exchange(scene_view_draw_, false) && !vertex_registers_.empty() && (output_sized || !jitter_size_[0])) {
    uint32_t matrix = 0;
    bool transposed = false;
    if (CameraVote::FindMatrix(vertex_constants_.data(), vertex_registers_.data(), uint32_t(vertex_registers_.size()), matrix, transposed)) {
      const Mat4d m = CameraVote::MatrixAt(vertex_constants_.data(), matrix, transposed);
      std::array<float, 8> view;
      std::memcpy(view.data(), &regs[rg::XE_GPU_REG_SHADER_CONSTANT_256_X + (226 << 2)], sizeof(view));
      const auto at = [&](int r) { return m[r * 4] * view[4] + m[r * 4 + 1] * view[5] + m[r * 4 + 2] * view[6] + m[r * 4 + 3]; };
      // The camera's: it has the eye where the shader is told it is.
      if (const double w = std::hypot(m[12], m[13], m[14]); w > 0 && std::abs(at(0)) + std::abs(at(1)) + std::abs(at(3)) < 0.2 * w) {
        // One camera makes the picture, however its waters write it down: their eyes differ in the last digits, and that counted as two
        // cameras, with every reflection gone while the two were in sight (Paris, in and out of the tunnels). Of two that really are
        // apart, the one next to where the last picture's was.
        const auto apart = [](const float* a, const float* b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); };
        const bool same = !scene_views_ || apart(&view[4], &scene_view_[4]) < 1.0f;
        const bool nearer = !same && scene_eye_known_ && apart(&view[4], scene_eye_before_.data()) < apart(&scene_view_[4], scene_eye_before_.data());
        if (nearer) water_map_drawn_ = false;  // the other's water goes from the map
        if (!same) ++scene_views_other_;
        if (same || nearer) {
          scene_views_ = 1;
          scene_view_ = view;
          scene_view_matrix_ = m;
          water_seen = water_map_on_;
        }
      }
    }
  }
  bool jittered = jitter_on_ && output_sized;
  if (jittered) {
    viewport.TopLeftX += jitter_[0];
    viewport.TopLeftY += jitter_[1];
    jittered_z_[0] = viewport_info.z_min;
    jittered_z_[1] = viewport_info.z_max;
  }
  Rect scissor_rect{host_x(scissor.offset[0]), host_y(scissor.offset[1]),
                    host_x(int64_t(scissor.offset[0]) + scissor.extent[0]),
                    host_y(int64_t(scissor.offset[1]) + scissor.extent[1])};
  if (g_frame_log) {
    g_frame_log_targets += fmt::format(" host viewport {}x{} origin {} {}",
                                      viewport.Width, viewport.Height, viewport.TopLeftX, viewport.TopLeftY);
  }
  // Set when they change (D81): DiligentCore records them on every call.
  if (!viewport_valid_ || std::memcmp(&viewport, &viewport_, sizeof(viewport))) {
    context->SetViewports(1, &viewport, 0, 0);
    viewport_ = viewport;
  }
  if (!viewport_valid_ || scissor_rect != scissor_) {
    context->SetScissorRects(1, &scissor_rect, 0, 0);
    scissor_ = scissor_rect;
  }
  viewport_valid_ = true;
  if (state.stencil_enable) context->SetStencilRef(stencil_reference);
  const float blend_factors[4] = {regs.Get<float>(rg::XE_GPU_REG_RB_BLEND_RED), regs.Get<float>(rg::XE_GPU_REG_RB_BLEND_GREEN),
                                  regs.Get<float>(rg::XE_GPU_REG_RB_BLEND_BLUE), regs.Get<float>(rg::XE_GPU_REG_RB_BLEND_ALPHA)};
  context->SetBlendFactors(blend_factors);

  IBuffer* index_buffer = nullptr;
  uint64_t index_offset = 0;
  VALUE_TYPE index_type = primitives.host_index_format == xenos::IndexFormat::kInt16 ? VT_UINT16 : VT_UINT32;
  switch (primitives.index_buffer_type) {
    case rg::PrimitiveProcessor::ProcessedIndexBufferType::kNone:
      break;
    case rg::PrimitiveProcessor::ProcessedIndexBufferType::kGuestDMA:
      index_buffer = memory_->buffer();
      index_offset = primitives.guest_index_base;
      break;
    case rg::PrimitiveProcessor::ProcessedIndexBufferType::kHostConverted:
      index_buffer = primitives_->converted_buffer();
      index_offset = primitives_->ConvertedOffset(primitives.host_index_buffer_handle);
      break;
    case rg::PrimitiveProcessor::ProcessedIndexBufferType::kHostBuiltinForAuto:
    case rg::PrimitiveProcessor::ProcessedIndexBufferType::kHostBuiltinForDMA:
      index_buffer = primitives_->builtin_buffer();
      index_offset = Primitives::BuiltinOffset(primitives.host_index_buffer_handle);
      break;
    default:
      ++stats_.failed;
      return false;
  }
  last_first_index_ = 0;
  if (index_buffer) {
    DrawIndexedAttribs attribs{primitives.host_draw_vertex_count, index_type, DRAW_FLAG_NONE};
    const uint32_t index_shift = index_type == VT_UINT16 ? 1 : 2;
    if (lean_ && !(index_offset & ((1u << index_shift) - 1))) {  // the same binding for every draw of the buffer
      attribs.FirstIndexLocation = uint32_t(index_offset >> index_shift);
      last_first_index_ = attribs.FirstIndexLocation;
      index_offset = 0;
    }
    context->SetIndexBuffer(index_buffer, index_offset, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    context->DrawIndexed(attribs);
  } else {
    DrawAttribs attribs{primitives.host_draw_vertex_count, DRAW_FLAG_NONE};
    context->Draw(attribs);
  }
  // What the next draw may take over (DrawAgain).
  if (again_wanted_ && set && pipeline == last_pipeline_ && !pipeline->memexport && own != 2 && plain_vertices && copies.empty() &&
      index_buffer && !index_offset && primitives.index_buffer_type == rg::PrimitiveProcessor::ProcessedIndexBufferType::kGuestDMA &&
      primitives.host_vertex_shader_type == rg::Shader::HostVertexShaderType::kVertex && texture_memo_.set == set) {
    again_.on = true;
    again_.aspect_box = aspect_box_;
    again_.depth_only = depth_only_;
    again_.frame = frame;
    again_.textures = textures_->Generation();
    again_.pipeline = pipeline;
    again_.set = set;
    again_.shaders[0] = vertex_shader;
    again_.shaders[1] = pixel_shader;
    again_.used_textures = used_texture_mask;
    again_.own = own;
    again_.initiator = regs[rg::XE_GPU_REG_VGT_DRAW_INITIATOR];
    again_.vertex_count = primitives.host_draw_vertex_count;
    again_.primitives = primitives;
    again_.index_type = index_type;
  }
  if (water_seen) {
    DrawWaterMap(state, *vertex_shader, *sized, viewport, primitives.host_draw_vertex_count, index_buffer != nullptr, index_type);
  }
  if (pipeline->memexport && !memexport_ranges_.empty()) {
    static uint32_t logged_draws = 0;
    if (!REXCVAR_GET(native_x_renderer_dump_memexport).empty() && logged_draws++ < 16) {
      REXLOG_INFO("[native_x_renderer] memexport draw: PS {:016X} VS {:016X} prim {} vertices {} host {} colors {} mask {:x} "
                  "depth {} target {}x{} vp(xs {:.4g} xo {:.4g} ys {:.4g} yo {:.4g}) vte {:#x}",
                  pixel_shader->ucode_data_hash(), vertex_shader->ucode_data_hash(), uint32_t(primitives.guest_primitive_type),
                  primitives.guest_draw_vertex_count, primitives.host_draw_vertex_count, render_target_count, color_mask,
                  depth != nullptr, sized ? sized->width : 0, sized ? sized->height : 0,
                  regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_XSCALE), regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_XOFFSET),
                  regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_YSCALE), regs.Get<float>(rg::XE_GPU_REG_PA_CL_VPORT_YOFFSET),
                  regs[rg::XE_GPU_REG_PA_CL_VTE_CNTL]);
      REXLOG_INFO("[native_x_renderer] memexport draw textures:{}", g_frame_log_textures);
      {  // the vertex fetch the vertex shader reads (slot from its bindings), and its first 21 dwords in guest memory
        for (const auto& binding : vertex_shader->vertex_bindings()) {
          xenos::xe_gpu_vertex_fetch_t vf = regs.GetVertexFetch(binding.fetch_constant);
          std::string words;
          const uint8_t* g = memory_->memory().TranslatePhysical<const uint8_t*>(vf.address << 2);
          for (uint32_t i = 0; i < 21 && i < vf.size; ++i) {
            uint32_t w;
            std::memcpy(&w, g + 4 * i, 4);
            w = rex::byte_swap(w);
            float f;
            std::memcpy(&f, &w, 4);
            words += fmt::format(" {:.4g}", f);
          }
          REXLOG_INFO("[native_x_renderer] memexport draw vf{} type {} address {:#x} size {} endian {} stride {}:{}",
                      binding.fetch_constant, uint32_t(vf.type), vf.address << 2, vf.size << 2, uint32_t(vf.endian),
                      binding.stride_words, words);
          // The same words in the guest memory buffer (what the vertex shader reads).
          BufferDesc desc;
          desc.Name = "NativeXRenderer vertex probe";
          desc.Size = 256;
          desc.Usage = USAGE_STAGING;
          desc.CPUAccessFlags = CPU_ACCESS_READ;
          RefCntAutoPtr<IBuffer> probe;
          device_->device()->CreateBuffer(desc, nullptr, &probe);
          if (probe) {
            context->CopyBuffer(memory_->buffer(), vf.address << 2, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, probe, 0,
                               84, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
            context->WaitForIdle();
            bound_valid_ = false;
            committed_ = nullptr;
            memory_->LeftReadState();
            void* m = nullptr;
            context->MapBuffer(probe, MAP_READ, MAP_FLAG_DO_NOT_WAIT, m);
            if (m) {
              std::string mirror;
              for (uint32_t i = 0; i < 21; ++i) {
                uint32_t w;
                std::memcpy(&w, static_cast<const uint8_t*>(m) + 4 * i, 4);
                w = rex::byte_swap(w);
                float f;
                std::memcpy(&f, &w, 4);
                mirror += fmt::format(" {:.4g}", f);
              }
              REXLOG_INFO("[native_x_renderer] memexport draw vf{} in the buffer:{}", binding.fetch_constant, mirror);
              context->UnmapBuffer(probe, MAP_READ);
            }
          }
        }
      }
      // The first texture the pixel shader samples, probed at its center (level 0).
      const auto& bindings = pixel_shader->GetTextureBindingsAfterTranslation();
      if (!bindings.empty()) {
        ITextureView* view = textures_->View(bindings[0].fetch_constant, regs.GetTextureFetch(bindings[0].fetch_constant),
                                             bindings[0].dimension, false);
        if (view) ProbeTexture(context, view->GetTexture(), "memexport source");
      }
      // UFC3MONS diagnostic: every texture binding's fetch constant words and its first guest words, and its host
      // format; with native_x_renderer_dump_memexport, the host texture's level 0 (raw) too.
      for (const auto& binding : bindings) {
        xenos::xe_gpu_texture_fetch_t tf = regs.GetTextureFetch(binding.fetch_constant);
        const uint8_t* g = memory_->memory().TranslatePhysical<const uint8_t*>(tf.base_address << 12);
        std::string words;
        for (uint32_t i = 0; i < 16; ++i) words += fmt::format(" {:02x}", g[i]);
        ITextureView* view = textures_->View(binding.fetch_constant, tf, binding.dimension, false);
        ITexture* texture = view ? view->GetTexture() : nullptr;
        REXLOG_INFO("[native_x_renderer] memexport draw t{} format {} num_format {} host {} {}x{}; guest bytes{}",
                    binding.fetch_constant, uint32_t(tf.format), uint32_t(tf.num_format),
                    texture ? int(texture->GetDesc().Format) : -1, texture ? texture->GetDesc().Width : 0,
                    texture ? texture->GetDesc().Height : 0, words);
        const std::string& dump_dir = REXCVAR_GET(native_x_renderer_dump_memexport);
        if (texture && !dump_dir.empty() && texture->GetDesc().Width <= 64 && logged_draws <= 1) {
          const TextureDesc& src = texture->GetDesc();
          TextureDesc d;
          d.Name = "NativeXRenderer memexport texture dump";
          d.Type = RESOURCE_DIM_TEX_2D;
          d.Width = src.Width;
          d.Height = src.Height;
          d.Format = src.Format;
          d.Usage = USAGE_STAGING;
          d.CPUAccessFlags = CPU_ACCESS_READ;
          RefCntAutoPtr<ITexture> staging;
          device_->device()->CreateTexture(d, nullptr, &staging);
          if (staging) {
            CopyTextureAttribs copy;
            copy.pSrcTexture = texture;
            copy.SrcTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
            copy.pDstTexture = staging;
            copy.DstTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
            context->CopyTexture(copy);
            context->WaitForIdle();
            bound_valid_ = false;
            committed_ = nullptr;
            MappedTextureSubresource mapped;
            context->MapTextureSubresource(staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
            if (mapped.pData) {
              const uint32_t texel = GetTextureFormatAttribs(src.Format).GetElementSize();
              std::ofstream f(fmt::format("{}/tex-t{}-{}x{}-f{}.bin", dump_dir, binding.fetch_constant, src.Width,
                                          src.Height, int(src.Format)),
                              std::ios::binary);
              for (uint32_t y = 0; y < src.Height; ++y) {
                f.write(static_cast<const char*>(mapped.pData) + size_t(y) * mapped.Stride,
                        std::streamsize(size_t(src.Width) * texel));
              }
              context->UnmapTextureSubresource(staging, 0, 0);
            }
          }
        }
      }
    }
    ReadBackMemExport(context, sized);
  }

  // Object motion (D48): the main view's draws that write depth, matched with the last frame's; those that
  // moved are kept to draw their motion. A vertex shader that samples textures is left to the camera's
  // motion (the motion pipeline binds none). The camera vote (D118): each matched draw with a perspective matrix in
  // its constants offers this frame's and the last frame's.
  if (jittered && (object_motion_on_ || camera_vote_on_) && state.depth_write && !vertex_registers_.empty()) {
    struct {
      uint64_t vertex_shader;
      uint32_t vertex_address, index_address, vertex_count, index_type;
    } key{vertex_shader->ucode_data_hash(), first_vertex_address, regs[rg::XE_GPU_REG_VGT_DMA_BASE],
          primitives.guest_draw_vertex_count, uint32_t(primitives.index_buffer_type)};
    const uint8_t* matched = nullptr;
    uint32_t count = uint32_t(vertex_registers_.size());
    // UFC3MONS: a character's draws (bones in over a hundred registers) are known without their vertex address: UFC 3
    // writes the shorts' cloth into two vertex buffers in turns. Two with the same indices are told apart by the bones.
    if (count >= 128) key.vertex_address = 0;
    std::vector<VertexRange>& ranges = vertex_range_log_[vertex_history_current_];
    const uint32_t ranges_at = uint32_t(ranges.size());
    ranges.insert(ranges.end(), vertex_ranges_.begin(), vertex_ranges_.end());
    previous_ranges_ = UINT32_MAX;
    const uint8_t* previous = object_motion_.Match(XXH3_64bits_withSeed(&key, sizeof(key), motion_view_), vertex_constants_.data(),
                                                   vertex_registers_.data(), count, &matched, ranges_at,
                                                   &previous_ranges_);
    const std::vector<VertexRange>& last_ranges = vertex_range_log_[vertex_history_current_ ^ 1];
    if (!matched || previous_ranges_ + vertex_ranges_.size() > last_ranges.size()) previous_ranges_ = UINT32_MAX;
    bool elsewhere = false;
    for (size_t i = 0; i < vertex_ranges_.size() && previous_ranges_ != UINT32_MAX; ++i) {
      const VertexRange& last = last_ranges[previous_ranges_ + i];
      elsewhere |= last.address != vertex_ranges_[i].address;
      // Another mesh (its streams differ): its last vertices are not this one's.
      if (last.slot != vertex_ranges_[i].slot || last.size != vertex_ranges_[i].size) previous_ranges_ = UINT32_MAX;
    }
    if (previous_ranges_ == UINT32_MAX) elsewhere = false;
    if (g_frame_log) {
      REXLOG_INFO("[nxr-motion] vs={:016x} n={} first={:#x} idx={:#x} regs={} matched={} previous={} textures={}",
                  vertex_shader->ucode_data_hash(), primitives.guest_draw_vertex_count, first_vertex_address,
                  regs[rg::XE_GPU_REG_VGT_DMA_BASE], count, matched != nullptr, previous != nullptr,
                  vertex_shader->GetTextureBindingsAfterTranslation().size());
    }
    // Vertices rewritten in place moved whatever the constants say.
    const bool rewritten = object_motion_on_ && (KeepVertices() || elsewhere) && matched;
    if (rewritten) previous = matched;
    uint32_t matrix = 0;
    bool transposed = false;
    const Mat4d* reprojection = nullptr;
    if (camera_vote_on_ && matched &&
        CameraVote::FindMatrix(vertex_constants_.data(), vertex_registers_.data(), count, matrix, transposed)) {
      reprojection = camera_vote_.Offer(CameraVote::MatrixAt(vertex_constants_.data(), matrix, transposed),
                                        CameraVote::MatrixAt(matched, matrix, transposed));
    }
    if (object_motion_on_ && previous && vertex_shader->GetTextureBindingsAfterTranslation().empty()) {
      // D120: a draw that moved with the camera only (each object's own world-view-projection changes with the camera:
      // GH Metallica's) needs no motion draw: its constants changed only in its matrix (and the view's shared ones, not
      // in bones), and its matrix's reprojection is the camera's. Against the vote's leader now; the others against its
      // winner when drawn.
      if (reprojection &&
          (rewritten || !object_motion_.ChangedOnlyIn(vertex_constants_.data(), previous, matrix, matrix + 4))) {
        reprojection = nullptr;
      }
      Mat4d leader;
      uint32_t votes = 0, offers = 0;
      if (reprojection && camera_vote_.Result(leader, votes, offers) && votes >= kLeaderVotes && votes * 2 >= offers &&
          CameraVote::WithinPx(*reprojection, leader, jitter_size_[0], jitter_size_[1], kCameraMotionPx)) {
        ++stats_.motion_camera;
      } else {
        KeepMotionDraw(*vertex_shader, vertex_modification.value, state, previous, viewport, scissor_rect,
                       index_buffer, index_offset, index_type, primitives.host_draw_vertex_count, reprojection);
      }
    }
  }
  return true;
}

constexpr uint32_t kVertexHistoryFrames = 30;

bool DrawPath::KeepVertices() {
  VertexHistory& current = vertex_history_[vertex_history_current_];
  const VertexHistory& last = vertex_history_[vertex_history_current_ ^ 1];
  bool found = false;
  for (const VertexRange& range : vertex_ranges_) {
    // Kept for some frames after the last change too: cloth that stood still in one frame moves in the next.
    if (!memory_->CopiedSinceDrawn(range.address, range.size, kVertexHistoryFrames)) continue;
    const uint64_t key = uint64_t(range.address) << 32 | range.size;
    found |= last.offsets.count(key) != 0 && memory_->CopiedSinceDrawn(range.address, range.size);
    if (current.offsets.count(key) || current.data.size() + range.size > GuestMemory::kExtraSize) continue;
    const uint32_t offset = uint32_t(current.data.size());
    memory_->AppendMirrored(range.address, range.size, current.data);
    current.offsets.emplace(key, offset);
  }
  return found;
}

void DrawPath::KeepMotionDraw(rg::SpirvShader& vertex_shader, uint64_t vertex_modification, const PipelineState& state,
                              const uint8_t* previous_constants, const Viewport& viewport, const Rect& scissor,
                              IBuffer* index_buffer, uint64_t index_offset, VALUE_TYPE index_type,
                              uint32_t vertex_count, const Mat4d* reprojection) {
  if (!motion_pixel_shader_) {
    if (motion_pixel_shader_failed_) return;
    motion_pixel_shader_ = CreateMotionPixelShader(device_->device());
    if (!motion_pixel_shader_) {
      motion_pixel_shader_failed_ = true;
      REXLOG_ERROR("[native_x_renderer] object motion: the motion pixel shader could not be created");
      return;
    }
  }
  // Made on a worker thread once the draw's own vertex shader is ready; until then, and for a shader it
  // cannot be made for, the draw keeps the camera's motion.
  bool pending = false;
  IShader* motion_vertex_shader = shaders_->GetMotionShader(vertex_shader, vertex_modification, pending);
  if (!motion_vertex_shader) return;
  // The draw's state, into the motion vectors: depth tested equal to what the draw wrote, not written; no
  // stencil, no blending.
  PipelineState motion = state;
  motion.vertex_shader = motion_vertex_shader;
  motion.pixel_shader = motion_pixel_shader_.RawPtr();
  std::fill(std::begin(motion.rtv_formats), std::end(motion.rtv_formats), uint16_t(0));
  motion.rtv_formats[0] = uint16_t(kMotionVectorFormat);
  motion.render_target_count = 1;
  motion.depth_write = 0;
  motion.depth_func = uint8_t(COMPARISON_FUNC_EQUAL);
  motion.stencil_enable = 0;
  motion.stencil_read_mask = motion.stencil_write_mask = 0;
  std::memset(motion.stencil_front, 0, sizeof(motion.stencil_front));
  std::memset(motion.stencil_back, 0, sizeof(motion.stencil_back));
  std::memset(motion.targets, 0, sizeof(motion.targets));
  motion.targets[0].write_mask = uint8_t(COLOR_MASK_RED | COLOR_MASK_GREEN);
  bool created = false;
  Pipeline* pipeline = pipelines_->Get(motion, vertex_shader, nullptr, &created, true);
  if (created) {
    // In DiligentCore's pipeline cache with the others (D42); not in the stored records.
    ++pipelines_unsaved_;
    frames_since_created_ = 0;
  }
  if (!pipeline || !pipelines_->Ready(*pipeline)) return;
  MotionDraw draw{pipeline, motion_data_.size(), uint32_t(vertex_constants_.size()), viewport, scissor,
                  index_buffer, index_offset, index_type, vertex_count, reprojection != nullptr,
                  reprojection ? *reprojection : Mat4d{}};
  const rg::RegisterFile& regs = *registers_;
  const auto* system = reinterpret_cast<const uint8_t*>(&system_constants_);
  const auto* bool_loop = reinterpret_cast<const uint8_t*>(&regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031]);
  const auto* fetch = reinterpret_cast<const uint8_t*>(&regs[rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0]);
  motion_data_.insert(motion_data_.end(), vertex_constants_.begin(), vertex_constants_.end());
  motion_data_.insert(motion_data_.end(), previous_constants, previous_constants + vertex_constants_.size());
  motion_data_.insert(motion_data_.end(), system, system + sizeof(system_constants_));
  motion_data_.insert(motion_data_.end(), bool_loop, bool_loop + kBoolLoopConstantsSize);
  motion_data_.insert(motion_data_.end(), fetch, fetch + kFetchConstantsSize);
  // The last frame's: the same, with the vertices rewritten since then where WriteExtra puts them.
  const size_t previous_fetch = motion_data_.size();
  motion_data_.insert(motion_data_.end(), fetch, fetch + kFetchConstantsSize);
  const VertexHistory& last = vertex_history_[vertex_history_current_ ^ 1];
  for (size_t i = 0; i < vertex_ranges_.size(); ++i) {
    const VertexRange& range = vertex_ranges_[i];
    const uint32_t address = previous_ranges_ == UINT32_MAX
                                 ? range.address
                                 : vertex_range_log_[vertex_history_current_ ^ 1][previous_ranges_ + i].address;
    auto it = last.offsets.find(uint64_t(address) << 32 | range.size);
    const bool kept = it != last.offsets.end() && memory_->CopiedSinceDrawn(address, range.size);
    if (!kept && address == range.address) continue;
    uint32_t word;  // the type in the low two bits, then the address in dwords
    uint8_t* constant = motion_data_.data() + previous_fetch + 8 * size_t(range.slot);
    std::memcpy(&word, constant, 4);
    word = (word & 3) | (kept ? GuestMemory::kBufferSize + it->second : address);
    std::memcpy(constant, &word, 4);
  }
  motion_draws_.push_back(draw);
}

void DrawPath::DrawWaterMap(const PipelineState& state, const rg::SpirvShader& vertex_shader, const HostTarget& target,
                            const Viewport& viewport, uint32_t vertex_count, bool indexed, VALUE_TYPE index_type) {
  constexpr TEXTURE_FORMAT kFormat = TEX_FORMAT_R16_FLOAT;
  IRenderDevice* device = device_->device();
  IDeviceContext* context = device_->context();
  const uint32_t width = std::max(1u, target.width / 2), height = std::max(1u, target.height / 2);
  if (!water_map_ || water_map_->GetDesc().Width != width || water_map_->GetDesc().Height != height) {
    TextureDesc desc;
    desc.Name = "water distance"; desc.Type = RESOURCE_DIM_TEX_2D; desc.Width = width; desc.Height = height; desc.Format = kFormat;
    desc.BindFlags = BIND_RENDER_TARGET | BIND_SHADER_RESOURCE;
    water_map_.Release();
    device->CreateTexture(desc, nullptr, &water_map_);
    water_map_drawn_ = false;
  }
  if (!water_map_shader_) {
    const std::vector<uint32_t> spirv = CompileGlsl(GlslStage::kPixel,
        "#version 450\nlayout(location = 0) out vec4 away;\nvoid main() { away = vec4(1.0 / gl_FragCoord.w); }\n", "NativeXRenderer water distance PS");
    if (spirv.empty()) { water_map_on_ = false; return; }
    ShaderCreateInfo info;
    info.Desc.Name = "NativeXRenderer water distance PS"; info.Desc.ShaderType = SHADER_TYPE_PIXEL; info.Desc.UseCombinedTextureSamplers = true;
    info.ByteCode = spirv.data(); info.ByteCodeSize = spirv.size() * sizeof(uint32_t);
    device->CreateShader(info, &water_map_shader_);
  }
  if (!water_map_ || !water_map_shader_) return;
  // The draw's own state, with no depth and one sample: of two waters in one place, the nearer.
  PipelineState map = state;
  map.pixel_shader = water_map_shader_.RawPtr();
  std::fill(std::begin(map.rtv_formats), std::end(map.rtv_formats), uint16_t(0));
  map.rtv_formats[0] = uint16_t(kFormat);
  map.dsv_format = 0;
  map.render_target_count = map.samples = 1;
  map.depth_enable = map.depth_write = map.stencil_enable = map.stencil_read_mask = map.stencil_write_mask = 0;
  map.depth_func = 0;
  std::memset(map.stencil_front, 0, sizeof(map.stencil_front));
  std::memset(map.stencil_back, 0, sizeof(map.stencil_back));
  std::memset(map.targets, 0, sizeof(map.targets));
  map.targets[0] = {1, uint8_t(BLEND_FACTOR_ONE), uint8_t(BLEND_FACTOR_ONE), uint8_t(BLEND_OPERATION_MIN),
                    uint8_t(BLEND_FACTOR_ONE), uint8_t(BLEND_FACTOR_ONE), uint8_t(BLEND_OPERATION_MIN), uint8_t(COLOR_MASK_RED)};
  bool created = false;
  Pipeline* pipeline = pipelines_->Get(map, vertex_shader, nullptr, &created, true);
  if (created) { ++pipelines_unsaved_; frames_since_created_ = 0; }
  if (!pipeline || !pipelines_->Ready(*pipeline)) return;
  {
    MappedBuffer constants(context, pipeline->float_constants[0]);
    std::memcpy(constants.data(), vertex_constants_.data(), vertex_constants_.size());
  }
  ITextureView* view = water_map_->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  gpu_passes::Pass(context, "water distance", view);
  context->SetRenderTargets(1, &view, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  if (!water_map_drawn_) {
    const float none[4] = {kNoWater, kNoWater, kNoWater, kNoWater};
    context->ClearRenderTarget(view, none, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    water_map_drawn_ = true;
  }
  const float x = float(width) / float(target.width), y = float(height) / float(target.height);
  const Viewport smaller{viewport.TopLeftX * x, viewport.TopLeftY * y, viewport.Width * x, viewport.Height * y, viewport.MinDepth, viewport.MaxDepth};
  const Rect whole{0, 0, int32_t(width), int32_t(height)};
  context->SetViewports(1, &smaller, 0, 0);
  context->SetScissorRects(1, &whole, 0, 0);
  context->SetPipelineState(pipeline->pso);
  context->CommitShaderResources(pipeline->srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  if (indexed) context->DrawIndexed({vertex_count, index_type, DRAW_FLAG_NONE, 1, last_first_index_});
  else context->Draw({vertex_count, DRAW_FLAG_NONE});
  uploaded_frame_ = pipeline->uploaded_frame[0] = UINT64_MAX;
  TargetsChanged();
}

uint32_t DrawPath::DrawObjectMotion(ITextureView* motion, ITextureView* depth) {
  uint32_t drawn = 0;
  if (motion && depth && !motion_draws_.empty()) {
    IDeviceContext* context = device_->context();
    context->SetRenderTargets(1, &motion, depth, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    TargetsChanged();
    uploaded_frame_ = UINT64_MAX;  // its own bool/loop and fetch constants go into the draws' buffers (D81)
    const VertexHistory& last = vertex_history_[vertex_history_current_ ^ 1];
    if (!last.data.empty()) memory_->WriteExtra(context, last.data.data(), uint32_t(last.data.size()));
    memory_->PrepareForRead(context);
    for (const MotionDraw& draw : motion_draws_) {
      // D120: it moved with the camera only, the vote's winner.
      if (draw.has_reprojection && camera_winner_valid_ &&
          CameraVote::WithinPx(draw.reprojection, camera_winner_, jitter_size_[0], jitter_size_[1], kCameraMotionPx)) {
        ++stats_.motion_camera;
        continue;
      }
      const uint8_t* data = motion_data_.data() + draw.data;
      Pipeline& pipeline = *draw.pipeline;
      auto upload = [&](IBuffer* buffer, size_t size) {
        MappedBuffer map(context, buffer);
        std::memcpy(map.data(), data, size);
        data += size;
      };
      upload(pipeline.float_constants[0], draw.constants_size);
      upload(pipeline.previous_float_constants, draw.constants_size);
      uploaded_frame_ = pipeline.uploaded_frame[0] = UINT64_MAX;  // not the draws' any more
      upload(system_constants_buffer_, sizeof(system_constants_));
      upload(bool_loop_constants_buffer_, kBoolLoopConstantsSize);
      upload(fetch_constants_buffer_, kFetchConstantsSize);
      upload(previous_fetch_constants_buffer_, kFetchConstantsSize);
      {
        const float ndc_to_pixels[4] = {0.5f * draw.viewport.Width, -0.5f * draw.viewport.Height, 0.0f, 0.0f};
        MappedBuffer map(context, motion_constants_buffer_);
        std::memcpy(map.data(), ndc_to_pixels, sizeof(ndc_to_pixels));
      }
      context->SetPipelineState(pipeline.pso);
      context->CommitShaderResources(pipeline.srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      context->SetViewports(1, &draw.viewport, 0, 0);
      context->SetScissorRects(1, &draw.scissor, 0, 0);
      if (draw.index_buffer) {
        context->SetIndexBuffer(draw.index_buffer, draw.index_offset, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        DrawIndexedAttribs attribs{draw.vertex_count, draw.index_type, DRAW_FLAG_NONE};
        context->DrawIndexed(attribs);
      } else {
        DrawAttribs attribs{draw.vertex_count, DRAW_FLAG_NONE};
        context->Draw(attribs);
      }
      ++drawn;
    }
  }
  stats_.motion_drawn += drawn;
  motion_draws_.clear();
  motion_data_.clear();
  return drawn;
}

// VulkanCommandProcessor::UpdateSystemConstantValues, for the host render target path (no fragment shader
// interlock) at resolution scale 1. Fields that do not apply to a draw keep their last value, as there.
Pipeline& DrawPath::Answered(Pipeline& p, const PipelineState& state, const rg::RegisterFile& regs) {
  const int32_t on = REXCVAR_GET(native_x_renderer_answered);
  if (!on) return p;
  if (!p.asked_known) {
    p.asked_known = true;
    p.questions = shaders_->Asked(state.pixel_shader);
  }
  if (!p.questions) return p;
  const uint32_t* blocks[3] = {reinterpret_cast<const uint32_t*>(&system_constants_), &regs[rg::XE_GPU_REG_SHADER_CONSTANT_BOOL_000_031],
                               &regs[rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0]};
  auto same = [&](const Pipeline::Variant& v) {
    for (size_t i = 0; i < v.answers.size(); ++i) {
      const spirv::AskedWord& a = (*p.questions)[i];
      if ((blocks[a.block][a.word] & a.bits) != v.answers[i]) return false;
    }
    return true;
  };
  if (p.variants.empty() || !same(p.variants[p.variant])) {
    const auto it = std::find_if(p.variants.begin(), p.variants.end(), same);
    p.variant = size_t(it - p.variants.begin());
    if (it == p.variants.end()) {
      constexpr size_t kMost = 4;
      if (p.variants.size() == kMost) return ++answered_not_, p.variant = 0, p;
      Pipeline::Variant& v = p.variants.emplace_back();
      for (const spirv::AskedWord& a : *p.questions) v.answers.push_back(blocks[a.block][a.word] & a.bits);
    }
  }
  Pipeline::Variant& v = p.variants[p.variant];
  if (!v.pipeline) {
    // A few draws first: what is drawn once is not worth a compilation.
    if (v.failed || ++v.draws < 16) return ++answered_not_, p;
    bool pending = false;
    if (!v.shader) v.shader = shaders_->Answered(state.pixel_shader, v.answers, pending);
    if (!v.shader) return v.failed = !pending, ++answered_not_, p;
    // A few at a time: the draw has its pipeline without them, and eight compilers in a race took the power of the graphics card of a
    // handheld (the Ally at 20 W, entering a hall of Area 51: 20 ms a frame instead of 14 for six seconds).
    std::erase_if(answering_, [this](Pipeline* made) { return made->failed || pipelines_->Ready(*made); });
    if (const int32_t most = REXCVAR_GET(native_x_renderer_answered_at_once); most && answering_.size() >= size_t(most)) return ++answered_not_, p;
    PipelineState with = state;
    with.pixel_shader = v.shader;
    pipelines_->SetStoring(true);
    v.pipeline = pipelines_->Get(with, *p.shaders[0], p.shaders[1]);
    pipelines_->SetStoring(false);
    if (!v.pipeline) return v.failed = true, p;
    v.pipeline->answers = true;
    answering_.push_back(v.pipeline);
    ++answered_made_;
    ++pipelines_unsaved_;
    frames_since_created_ = 0;
  }
  if (!pipelines_->Ready(*v.pipeline)) return ++answered_not_, p;
  if (!(++answered_draws_ & 0xFFFFF)) {
    REXLOG_INFO("[nxr-answered] {} pipelines, {} draws with them, {} without", answered_made_, answered_draws_, answered_not_);
  }
  v.pipeline->last_drawn = device_->frames_presented();
  return *v.pipeline;
}

void DrawPath::FillSystemConstants(const DrawContext& draw) {
  const rg::RegisterFile& regs = *draw.regs;
  const auto& primitives = *draw.primitives;
  const auto& viewport = *draw.viewport;
  Translator::SystemConstants& c = system_constants_;
  using PIBT = rg::PrimitiveProcessor::ProcessedIndexBufferType;

  auto vte_cntl = regs.Get<reg::PA_CL_VTE_CNTL>();
  auto clip_cntl = regs.Get<reg::PA_CL_CLIP_CNTL>();
  auto colorcontrol = regs.Get<reg::RB_COLORCONTROL>();
  auto draw_initiator = regs.Get<reg::VGT_DRAW_INITIATOR>();

  uint32_t flags = 0;
  if (primitives.index_buffer_type == PIBT::kHostBuiltinForDMA || primitives.index_buffer_type == PIBT::kGuestDMA ||
      primitives.index_buffer_type == PIBT::kHostConverted) {
    flags |= Translator::kSysFlag_ComputeOrPrimitiveVertexIndexLoad;
    if (draw_initiator.index_size == xenos::IndexFormat::kInt32) {
      flags |= Translator::kSysFlag_ComputeOrPrimitiveVertexIndexLoad32Bit;
    }
    if (primitives.host_primitive_reset_enabled &&
        primitives.host_vertex_shader_type != rg::Shader::HostVertexShaderType::kPointListAsTriangleStrip &&
        primitives.host_vertex_shader_type != rg::Shader::HostVertexShaderType::kRectangleListAsTriangleStrip) {
      flags |= Translator::kSysFlag_ComputeOrPrimitiveVertexIndexReset;
    }
  }
  if (!clip_cntl.clip_disable && clip_cntl.ucp_ena) {
    float* plane = c.user_clip_planes[0];
    for (uint32_t i = 0; i < 6; ++i) {
      if (!(clip_cntl.ucp_ena & (1u << i))) continue;
      std::memcpy(plane, &regs[rg::XE_GPU_REG_PA_CL_UCP_0_X + i * 4], 4 * sizeof(float));
      plane += 4;
    }
  }
  if (vte_cntl.vtx_xy_fmt) flags |= Translator::kSysFlag_XYDividedByW;
  if (vte_cntl.vtx_z_fmt) flags |= Translator::kSysFlag_ZDividedByW;
  if (vte_cntl.vtx_w0_fmt) flags |= Translator::kSysFlag_WNotReciprocal;
  if (draw.polygonal) flags |= Translator::kSysFlag_PrimitivePolygonal;
  if (draw_util::IsPrimitiveLine(regs)) flags |= Translator::kSysFlag_PrimitiveLine;
  // UFC3MONS: with host MSAA, the translated shader's alpha to coverage writes the host's samples.
  const xenos::MsaaSamples samples = draw.samples >= 4   ? xenos::MsaaSamples::k4X
                                     : draw.samples == 2 ? xenos::MsaaSamples::k2X
                                                         : regs.Get<reg::RB_SURFACE_INFO>().msaa_samples;
  flags |= uint32_t(samples) << Translator::kSysFlag_MsaaSamples_Shift;
  if (regs.Get<reg::RB_DEPTH_INFO>().depth_format == xenos::DepthRenderTargetFormat::kD24FS8) {
    flags |= Translator::kSysFlag_DepthFloat24;
  }
  xenos::CompareFunction alpha_test =
      colorcontrol.alpha_test_enable ? colorcontrol.alpha_func : xenos::CompareFunction::kAlways;
  float alpha_reference = regs.Get<float>(rg::XE_GPU_REG_RB_ALPHA_REF);
  if (draw.alpha_to_coverage_blended && draw.depth_write) {
    // D69: depth where the alpha is at least 0.5, or where the game's own test is stricter.
    if (alpha_test == xenos::CompareFunction::kAlways) {
      alpha_test = xenos::CompareFunction::kGreaterEqual;
      alpha_reference = 0.5f;
    } else if (alpha_test == xenos::CompareFunction::kGreater || alpha_test == xenos::CompareFunction::kGreaterEqual) {
      alpha_reference = std::max(alpha_reference, 0.5f);
    }
  }
  flags |= uint32_t(alpha_test) << Translator::kSysFlag_AlphaPassIfLess_Shift;
  // Gamma render targets are 8-bit here (targets.cpp): the shader writes gamma-encoded values.
  reg::RB_COLOR_INFO color_infos[4];
  for (uint32_t i = 0; i < 4; ++i) {
    color_infos[i] = regs.Get<reg::RB_COLOR_INFO>(reg::RB_COLOR_INFO::rt_register_indices[i]);
    if (color_infos[i].color_format == xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA) {
      flags |= Translator::kSysFlag_ConvertColor0ToGamma << i;
    }
  }
  c.flags = flags;

  if (flags & Translator::kSysFlag_ComputeOrPrimitiveVertexIndexLoad) {
    c.vertex_index_load_address = primitives.guest_index_base;
  }
  c.vertex_index_reset = (flags & Translator::kSysFlag_ComputeOrPrimitiveVertexIndexReset)
                             ? regs.Get<reg::VGT_MULTI_PRIM_IB_RESET_INDX>().reset_indx
                             : 0;
  c.compute_memexport_vertex_count = 0;
  // The endian the processed indices need (the SDK uses the guest's whenever the shader may load indices,
  // which differs only for pre-swapped converted indices).
  c.vertex_index_endian = primitives.host_shader_index_endian;
  c.line_loop_closing_index = primitives.line_loop_closing_index;
  c.vertex_base_index = regs.Get<int32_t>(rg::XE_GPU_REG_VGT_INDX_OFFSET);
  c.vertex_index_min = regs.Get<uint32_t>(rg::XE_GPU_REG_VGT_MIN_VTX_INDX);
  c.vertex_index_max = regs.Get<uint32_t>(rg::XE_GPU_REG_VGT_MAX_VTX_INDX);

  // User clip planes: none on this device (the modification says 0 planes).
  (void)clip_cntl;

  c.tessellation_factor_range_min = regs.Get<float>(rg::XE_GPU_REG_VGT_HOS_MIN_TESS_LEVEL) + 1.0f;
  c.tessellation_factor_range_max = regs.Get<float>(rg::XE_GPU_REG_VGT_HOS_MAX_TESS_LEVEL) + 1.0f;

  for (uint32_t i = 0; i < 3; ++i) {
    c.ndc_scale[i] = viewport.ndc_scale[i];
    c.ndc_offset[i] = viewport.ndc_offset[i];
  }

  if (draw_initiator.prim_type == xenos::PrimitiveType::kPointList) {
    auto point_minmax = regs.Get<reg::PA_SU_POINT_MINMAX>();
    auto point_size = regs.Get<reg::PA_SU_POINT_SIZE>();
    c.point_vertex_diameter_min = float(point_minmax.min_size) * (2.0f / 16.0f);
    c.point_vertex_diameter_max = float(point_minmax.max_size) * (2.0f / 16.0f);
    c.point_constant_diameter[0] = float(point_size.width) * (2.0f / 16.0f);
    c.point_constant_diameter[1] = float(point_size.height) * (2.0f / 16.0f);
    c.point_screen_diameter_to_ndc_radius[0] = 1.0f / float(std::max(viewport.xy_extent[0], uint32_t(1)));
    c.point_screen_diameter_to_ndc_radius[1] = 1.0f / float(std::max(viewport.xy_extent[1], uint32_t(1)));
  }

  // Texture signs and swizzles (the swizzle is applied in the shader: the views are RGBA). With the last draw's
  // texture look-ups (D139), its values, still in the constants for the same fetch constants.
  uint32_t remaining = draw.textures_kept ? 0 : draw.used_texture_mask;
  if (g_frame_log && draw.textures_kept) g_frame_log_textures += " [textures kept]";  // UFC3MONS
  uint32_t index;
  while (rex::bit_scan_forward(remaining, &index)) {
    remaining &= ~(1u << index);
    uint32_t swizzle;
    uint8_t signs;
    textures_->HostSwizzle(index, regs.GetTextureFetch(index), swizzle, signs);
    uint32_t& signs_word = c.texture_swizzled_signs[index >> 2];
    uint32_t signs_shift = 8 * (index & 3);
    signs_word = (signs_word & ~(0xFFu << signs_shift)) | (uint32_t(signs) << signs_shift);
    uint32_t& swizzle_word = c.texture_swizzles[index >> 1];
    uint32_t swizzle_shift = 12 * (index & 1);
    swizzle_word = (swizzle_word & ~(0xFFFu << swizzle_shift)) | (swizzle << swizzle_shift);
    if (g_frame_log) g_frame_log_textures += fmt::format(" [sw t{} {:03x} signs {:02x}]", index, swizzle, signs);  // UFC3MONS
  }
  // Resolve results are at the render scale: the shaders revert it in texel offsets and weights (D37). Not the
  // native ones, at scale 1 (D127).
  if (!draw.textures_kept) c.textures_resolution_scaled = 0, texture_scale_ = scale_;
  bool scene_read = false;
  if ((scale_.scaled() || scene_scaled_) && !draw.textures_kept) {
    uint32_t used = draw.used_texture_mask;
    while (rex::bit_scan_forward(used, &index)) {
      used &= ~(1u << index);
      if (textures_->IsResolutionScaled(index, regs.GetTextureFetch(index))) {
        c.textures_resolution_scaled |= 1u << index;
        // Hydro: the 3D scene's copies have a scale of their own (scale.h).
        if (scene_scaled_) {
          if (const ResolvedTexture* resolved = textures_->Resolved(regs.GetTextureFetch(index))) {
            // UFC 3's D150: images made at one scale and read at another do not meet. The shaders take one scale per
            // draw, so a draw that reads two is reported.
            if (!resolved->shadow) {
              static uint32_t reported = 0;
              if (scene_read && texture_scale_.x != resolved->scale.x && reported < 8) {
                ++reported;
                REXLOG_WARN("[native_x_renderer] a draw reads resolves of two scales: {:.4f} and {:.4f} ({:#x}, {}x{})",
                            texture_scale_.x, resolved->scale.x, resolved->address, resolved->guest_width,
                            resolved->guest_height);
              }
              if (!scene_read || resolved->scale.x > texture_scale_.x) texture_scale_ = resolved->scale;
              scene_read = true;
            }
          }
        }
      }
    }
  }
  // The scales the shaders revert, constants of the draw rather than of the translation (D128): the textures marked
  // above are at the render scale; the pixel position is the draw's own target's. The reciprocals as the
  // translator computed them when the scale was a constant, so a draw at the render scale computes what it did.
  c.texture_resolution_scale[0] = texture_scale_.x;
  c.texture_resolution_scale[1] = texture_scale_.y;
  c.texture_resolution_scale[2] = 1.0f / texture_scale_.x;
  c.texture_resolution_scale[3] = 1.0f / texture_scale_.y;
  c.pixel_position_scale_reciprocal[0] = 1.0f / draw.target_scale.x;
  c.pixel_position_scale_reciprocal[1] = 1.0f / draw.target_scale.y;

  c.alpha_test_reference = alpha_reference;
  c.alpha_to_mask = colorcontrol.alpha_to_mask_enable && !draw.alpha_to_coverage_blended
                        ? (colorcontrol.value >> 24) | (1u << 8)
                        : 0;

  // Color exponent bias. 16-bit fixed-point targets are SNORM here, truncated to -1...1: no extra bias.
  for (uint32_t i = 0; i < 4; ++i) {
    int32_t bias = color_infos[i].color_exp_bias;
    uint32_t bits = 0x3F800000u + (uint32_t(bias) << 23);
    std::memcpy(&c.color_exp_bias[i], &bits, sizeof(bits));
  }
}

uint32_t DrawPath::TakePackedRead() { return textures_->TakePackedRead(); }

void DrawPath::CountOwn() {
  g_own_left.store(uint32_t(own_urgent_.size() + compiling_.size()), std::memory_order_release);
  g_own_looks.fetch_add(1, std::memory_order_release);
}

void DrawPath::PrepareWhileWaited() {
  // The queue comes here every 5 ms: it stays while the wait lasts, or the compiler's threads would be idle in between.
  const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(8);
  if (g_bind_held.exchange(false, std::memory_order_acq_rel) && memory_) memory_->BindHeld();
  while (g_own_wait.load(std::memory_order_acquire)) {
    SettleStored();
    PrepareOwn();
    CountOwn();
    if (std::chrono::steady_clock::now() >= until) break;
    std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
}

void DrawPath::ForgetLast() {
  last_pipeline_ = nullptr;
  committed_ = nullptr;
  again_.on = false;
  texture_memo_ = {};
}

// What was freed between two races stays with the allocator of the C library on Linux, in pieces, and was 600 MB of the Ally's memory.
// On a thread of its own: the pages are looked at one by one.
static void GiveBackMemory() {
#if defined(__GLIBC__)
  std::thread([] { malloc_trim(0); }).detach();
#endif
}

void DrawPath::LetGoOld(uint64_t frame) {
  const int32_t keep = REXCVAR_GET(native_x_renderer_keep_tracks);
  const int32_t keep_answers = std::min(keep, 3);
  if (keep <= 0 || !pipelines_ || !shaders_) return;
  // Between races only: nothing of this may come in the middle of one.
  if (const uint32_t ended = g_own_track.load(std::memory_order_relaxed); ended != races_ended_) {
    races_ended_ = ended;
    race_ends_.push_back(frame);
    while (race_ends_.size() > size_t(keep) + 1) race_ends_.pop_front();
    if (race_ends_.size() > size_t(keep_answers)) {
      let_go_answers_ = race_ends_[race_ends_.size() - 1 - keep_answers];
      let_go_since_ = race_ends_.size() == size_t(keep) + 1 ? race_ends_.front() : 0;
      let_go_ = 0;
    }
  }
  if (g_own_held.load(std::memory_order_relaxed)) return;
  std::erase_if(answering_, [this](Pipeline* made) { return made->failed || pipelines_->Ready(*made); });
  if (let_go_answers_) {
    const uint32_t went = pipelines_->LetGo(let_go_since_, let_go_answers_, 24, [this](const Pipeline* p) {
      return std::any_of(compiling_.begin(), compiling_.end(), [p](const Compiling& c) { return c.pipeline == p; }) ||
             std::find(answering_.begin(), answering_.end(), p) != answering_.end();
    });
    if (went) ForgetLast(), let_go_ += went;
    else {
      const uint32_t unused = shaders_->DropUnused(pipelines_->PixelShaders());
      const auto text = shaders_->TextBytes();
      GiveBackMemory();
      REXLOG_INFO("[nxr-memory] {} pipelines and {} shaders with answers let go (not drawn in the last {} races, or {} for those with answers), {} held; shader texts {} MB, {} MB of them with older values",
                  let_go_, unused, keep, keep_answers, pipelines_->count(), (text.first + text.second) >> 20, text.second >> 20);
      let_go_answers_ = 0;
    }
  }
  // The effects changed a while ago and everything is made with the new values: the older ones, which drew meanwhile, go.
  if (values_changed_ && frame > values_changed_ + 1200 && frame % 60 == 0 && compiling_.empty() && own_urgent_.empty() && own_later_.empty()) {
    const auto old = shaders_->Outdated();
    if (old.empty()) return;
    const uint64_t bytes = shaders_->TextBytes().second;
    const size_t before = pipelines_->count();
    if (!pipelines_->Forget(old)) return;
    ForgetLast();
    answering_.clear();
    shaders_->DropOutdated();
    host_shader_entries_.fill({});
    values_changed_ = 0;
    REXLOG_INFO("[nxr-memory] {} shaders with the values the effects had before let go ({} MB of text), and {} pipelines", old.size(), bytes >> 20, before - pipelines_->count());
  }
}

void DrawPath::EndFrame(bool drawn) {
  // The stored pipelines (D42): created as their shaders get ready; new records written; the pipeline
  // cache saved, on a thread of its own (D45), once nothing new was compiled for 10 s (at 60 FPS), and at
  // most every 5 minutes (D52): new areas bring pipelines every few seconds, and each save writes tens of
  // MB. What is not saved yet is in the records, compiled again at the next start.
  const auto now = std::chrono::steady_clock::now();
  steady_frames_ = now - last_frame_end_ > std::chrono::milliseconds(100) ? 0 : steady_frames_ + 1;
  last_frame_end_ = now;
  if (!compiling_.empty()) SettleStored();
  PrepareStored();
  PrepareOwn();
  CountOwn();
  if (storage_) storage_->Flush();
  if (save_failed_.exchange(false)) {
    pipelines_unsaved_ = std::max(pipelines_unsaved_, 1u);  // try again in 600 frames
    frames_since_created_ = 0;
    frames_since_saved_ = UINT32_MAX / 2;
  }
  ++frames_since_saved_;
  if (pipelines_unsaved_ && ++frames_since_created_ >= 600 && frames_since_saved_ >= 18000 && stored_.empty()) {
    SavePipelineCache();
    frames_since_saved_ = 0;
  }
  if (primitives_) primitives_->EndFrame();
  if (memory_) memory_->EndFrame();
  {
    // UFC3MONS: what the dynamic heap (native_x_renderer_dynamic_heap_mb) needs, times the frames in flight.
    static uint64_t most = 0;
    static uint32_t frames = 0;
    most = std::max(most, MappedBuffer::TakeMappedBytes());
    if (++frames % 1800 == 0) {
      REXLOG_INFO("[native_x_renderer] constants: at most {} KB in a frame since the start", most >> 10);
    }
  }
  if (guest_textures_) guest_textures_->BeginFrame(device_->frames_presented() + 1, device_->frames_completed());
  if (textures_) textures_->BeginFrame();
  // Object motion (D48): what DLAA did not draw (no main view this frame) is dropped.
  if (drawn) {
    object_motion_.EndFrame();
    if (g_frame_log) {
      const VertexHistory& kept = vertex_history_[vertex_history_current_];
      REXLOG_INFO("[nxr-motion] rewritten vertices: {} ranges, {} KB", kept.offsets.size(), kept.data.size() >> 10);
    }
    vertex_history_current_ ^= 1;
    vertex_history_[vertex_history_current_].offsets.clear();
    vertex_history_[vertex_history_current_].data.clear();
    vertex_range_log_[vertex_history_current_].clear();
    memory_->MarkDrawn();
  }
  motion_draws_.clear();
  motion_data_.clear();
  LetGoOld(device_->frames_presented());
  // Every 600 frames, the pipelines not drawn in the last 600 let go of their textures (D55), now that the
  // motion draws, which commit the bindings of the frame's draws again, are done.
  uint64_t frame = device_->frames_presented();
  // D111: a game making new texture views all the time would make new binding sets as fast, each holding its
  // textures: past 16384 sets, those not used in the last 8 frames are dropped at once (the frames in flight
  // release their descriptor sets in DiligentCore).
  if (pipelines_ && pipelines_->binding_set_count() > 16384) {
    uint32_t dropped = pipelines_->ReleaseSets(frame, 8);
    committed_ = nullptr;
    if (dropped && !many_sets_logged_) {
      many_sets_logged_ = true;
      REXLOG_WARN("[native_x_renderer] frame {}: over 16384 binding sets kept; {} not used in 8 frames dropped (D111, "
                  "logged once)",
                  frame, dropped);
    }
  }
  if (pipelines_ && frame % 600 == 0) {
    if (const internal::CreationTime& again = pipelines_->parked_time(); again.count != parked_logged_) {
      parked_logged_ = again.count;
      REXLOG_INFO("[native_x_renderer] frame {}: {} of the {} pipelines let go after their compilation were drawn with, "
                  "made again from the cache in {:.1f} ms in all, {:.2f} ms at most; {} pipelines held",
                  frame, again.count, pipelines_->parked_count(), again.ms, again.max_ms, pipelines_->count());
    }
    PipelineCache::Released released = pipelines_->ReleaseTextures(frame, 600);
    if (released.sets) committed_ = nullptr;  // the last committed set may be gone (D111)
    if (released.pipelines || released.sets) {
      REXLOG_INFO("[native_x_renderer] frame {}: {} pipelines not drawn in 600 frames let go of their textures, {} "
                  "binding sets not used in 600 frames dropped (D111); {} textures only they held freed ({} MB)",
                  frame, released.pipelines, released.sets, released.textures, released.bytes >> 20);
    }
  }
}

DrawPath::Stats DrawPath::TakeStats() {
  Stats stats = stats_;
  stats_ = {};
  if (memory_) {
    stats.unwatched_pages = memory_->unwatched_pages();
    stats.unwatched_copy_bytes = memory_->copy_committed_bytes();
  }
  if (pipelines_) {
    stats.bindings_set += pipelines_->TakeSetVariables();
    stats.binding_sets_kept = pipelines_->binding_set_count();
  }
  if (textures_) {
    Textures::Stats textures = textures_->TakeStats();
    stats.textures_resolved = textures.resolved;
    stats.textures_guest = textures.guest;
    stats.textures_other_dimension = textures.other_dimension;
    stats.textures_placeholder = textures.placeholders;
  }
  if (shaders_) {
    ShaderCache::Times times = shaders_->TakeTimes();
    stats.analyses = times.analysis;
    stats.translations = times.translation;
  }
  if (pipelines_) stats.pipelines = pipelines_->TakeTime();
  ObjectMotion::Stats motion = object_motion_.TakeStats();
  stats.motion_matched = motion.matched;
  stats.motion_moved = motion.moved;
  return stats;
}

size_t DrawPath::shader_count() const { return shaders_ ? shaders_->count() : 0; }
size_t DrawPath::pipeline_count() const { return pipelines_ ? pipelines_->count() : 0; }
uint64_t DrawPath::texture_loads() const { return guest_textures_ ? guest_textures_->stats().loads : 0; }
uint64_t DrawPath::texture_loaded_bytes() const { return guest_textures_ ? guest_textures_->stats().loaded_bytes : 0; }
uint64_t DrawPath::texture_loads_unchanged() const {
  return guest_textures_ ? guest_textures_->stats().unchanged : 0;
}
uint64_t DrawPath::texture_loads_written() const {
  return guest_textures_ ? guest_textures_->stats().written_while_loaded : 0;
}
uint64_t DrawPath::textures_unsupported() const { return guest_textures_ ? guest_textures_->stats().unsupported : 0; }
uint64_t DrawPath::texture_count() const { return guest_textures_ ? guest_textures_->stats().textures : 0; }
uint64_t DrawPath::texture_host_bytes() const { return guest_textures_ ? guest_textures_->stats().host_bytes : 0; }

// UFC3MONS: the memory a pixel shader exported to (memexport), copied from the guest memory buffer back into guest
// memory, synchronously as the resolve write-back: the command processor's signal gate waits for this command, so
// the game's CPU, which waits for the GPU before reading the result (UFC 3's created-fighter DXT compressor), reads
// it. Textures over that memory are loaded again (GuestMemory::MemExportWritten).
void DrawPath::ReadBackMemExport(IDeviceContext* context, const HostTarget* color) {
  uint64_t total = 0;
  for (const auto& range : memexport_ranges_) total += range.size_bytes;
  if (!total || total > (64u << 20)) return;
  if (!memexport_staging_ || memexport_staging_->GetDesc().Size < total) {
    memexport_staging_.Release();
    BufferDesc desc;
    desc.Name = "NativeXRenderer memexport readback";
    desc.Size = std::max<uint64_t>(total, 1u << 20);
    desc.Usage = USAGE_STAGING;
    desc.CPUAccessFlags = CPU_ACCESS_READ;
    device_->device()->CreateBuffer(desc, nullptr, &memexport_staging_);
    if (!memexport_staging_) return;
  }
  uint64_t offset = 0;
  for (const auto& range : memexport_ranges_) {
    context->CopyBuffer(memory_->buffer(), uint64_t(range.base_address_dwords) << 2,
                       RESOURCE_STATE_TRANSITION_MODE_TRANSITION, memexport_staging_, offset, range.size_bytes,
                       RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    offset += range.size_bytes;
  }
  memory_->LeftReadState();
  committed_ = nullptr;  // the next draw commits again, transitioning the guest memory back to readable
  bound_valid_ = false;
  context->WaitForIdle();
  void* data = nullptr;
  context->MapBuffer(memexport_staging_, MAP_READ, MAP_FLAG_DO_NOT_WAIT, data);
  if (!data) return;
  // The diagnostics below copy and compare tens of megabytes on the render thread (hitches of 100 to 180 ms when a
  // created fighter is built), so they run only with native_x_renderer_dump_memexport.
  const std::string& dump_dir = REXCVAR_GET(native_x_renderer_dump_memexport);
  const bool diagnose = !dump_dir.empty();
  if (diagnose && memexport_draws_ < 8) {
    std::ofstream f(fmt::format("{}/me-{:02d}-export.bin", dump_dir, memexport_draws_), std::ios::binary);
    f.write(static_cast<const char*>(data), std::streamsize(total));
  }
  offset = 0;
  for (const auto& range : memexport_ranges_) {
    uint32_t address = range.base_address_dwords << 2;
    std::memcpy(memory_->memory().TranslatePhysical<uint8_t*>(address), static_cast<const uint8_t*>(data) + offset,
                range.size_bytes);
    memory_->MemExportWritten(address, range.size_bytes);
    offset += range.size_bytes;
  }
  context->UnmapBuffer(memexport_staging_, MAP_READ);
  // UFC3MONS diagnostic (first 2 draws): where in a 32 MB window around the destination the buffer differs from guest
  // memory (the export landed elsewhere?).
  if (diagnose && memexport_draws_ < 2) {
    const uint32_t window = 32u << 20, base = (memexport_ranges_[0].base_address_dwords << 2) & ~(window - 1);
    BufferDesc desc;
    desc.Name = "NativeXRenderer memexport probe";
    desc.Size = window;
    desc.Usage = USAGE_STAGING;
    desc.CPUAccessFlags = CPU_ACCESS_READ;
    RefCntAutoPtr<IBuffer> probe;
    device_->device()->CreateBuffer(desc, nullptr, &probe);
    if (probe) {
      context->CopyBuffer(memory_->buffer(), base, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, probe, 0, window,
                         RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      context->WaitForIdle();
      void* p = nullptr;
      context->MapBuffer(probe, MAP_READ, MAP_FLAG_DO_NOT_WAIT, p);
      if (p) {
        const uint8_t* gpu = static_cast<const uint8_t*>(p);
        const uint8_t* cpu = memory_->memory().TranslatePhysical<const uint8_t*>(base);
        uint64_t differ = 0, nonzero = 0;
        uint32_t first = UINT32_MAX, last = 0;
        for (uint32_t i = 0; i < window; ++i) {
          nonzero += gpu[i] != 0;
          if (gpu[i] != cpu[i]) {
            ++differ;
            first = std::min(first, i);
            last = i;
          }
        }
        REXLOG_INFO("[native_x_renderer] memexport probe {:#x}+32MB: {} non-zero bytes in the buffer, {} differ from guest "
                    "memory, from {:#x} to {:#x}", base, nonzero, differ, first == UINT32_MAX ? 0 : base + first, base + last);
        context->UnmapBuffer(probe, MAP_READ);
      }
    }
  }
  if (diagnose && color && color->texture && memexport_draws_ < 4) {
    // UFC3MONS diagnostic: the first texels of the draw's color target (with ufc_spirv_debug_store mode 300, the
    // memory export address checks).
    TextureDesc d;
    d.Name = "NativeXRenderer memexport color probe";
    d.Type = RESOURCE_DIM_TEX_2D;
    d.Width = 4;
    d.Height = 1;
    d.Format = color->texture->GetDesc().Format;
    d.Usage = USAGE_STAGING;
    d.CPUAccessFlags = CPU_ACCESS_READ;
    RefCntAutoPtr<ITexture> probe;
    device_->device()->CreateTexture(d, nullptr, &probe);
    if (probe) {
      CopyTextureAttribs copy;
      copy.pSrcTexture = color->texture;
      Box box(color->width / 2, color->width / 2 + 4, color->height / 2, color->height / 2 + 1);
      copy.pSrcBox = &box;
      copy.SrcTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
      copy.pDstTexture = probe;
      copy.DstTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
      context->CopyTexture(copy);
      context->WaitForIdle();
      MappedTextureSubresource mapped;
      context->MapTextureSubresource(probe, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
      if (mapped.pData) {
        const uint8_t* b = static_cast<const uint8_t*>(mapped.pData);
        REXLOG_INFO("[native_x_renderer] memexport color probe (format {}, {}x{}): {:02x} {:02x} {:02x} {:02x} {:02x} {:02x} {:02x} {:02x}",
                    int(d.Format), color->width, color->height, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
        context->UnmapTextureSubresource(probe, 0, 0);
      }
    }
  }
  if (diagnose && color && color->texture && memexport_draws_ < 8) {
    // UFC3MONS diagnostic: the whole color target, raw (with ufc_spirv_debug_store mode 400+i, interpolator i).
    const TextureDesc& src = color->texture->GetDesc();
    TextureDesc d;
    d.Name = "NativeXRenderer memexport target dump";
    d.Type = RESOURCE_DIM_TEX_2D;
    d.Width = src.Width;
    d.Height = src.Height;
    d.Format = src.Format;
    d.Usage = USAGE_STAGING;
    d.CPUAccessFlags = CPU_ACCESS_READ;
    RefCntAutoPtr<ITexture> staging;
    device_->device()->CreateTexture(d, nullptr, &staging);
    if (staging) {
      CopyTextureAttribs copy;
      copy.pSrcTexture = color->texture;
      copy.SrcTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
      copy.pDstTexture = staging;
      copy.DstTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
      context->CopyTexture(copy);
      context->WaitForIdle();
      bound_valid_ = false;
      committed_ = nullptr;
      MappedTextureSubresource mapped;
      context->MapTextureSubresource(staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
      if (mapped.pData) {
        const uint32_t texel = GetTextureFormatAttribs(src.Format).GetElementSize();
        std::ofstream f(fmt::format("{}/me-{:02d}-{}x{}-f{}.bin", dump_dir, memexport_draws_, src.Width, src.Height,
                                    int(src.Format)),
                        std::ios::binary);
        for (uint32_t y = 0; y < src.Height; ++y) {
          f.write(static_cast<const char*>(mapped.pData) + size_t(y) * mapped.Stride,
                  std::streamsize(size_t(src.Width) * texel));
        }
        context->UnmapTextureSubresource(staging, 0, 0);
      }
    }
  }
  ++memexport_draws_;
  memexport_bytes_ += total;
  static uint32_t logged = 0;
  if (logged++ < 64) {
    REXLOG_INFO("[native_x_renderer] memory export: {} range(s), {} bytes from {:#x} read back into guest memory",
                memexport_ranges_.size(), total, memexport_ranges_[0].base_address_dwords << 2);
  }
}

// UFC3MONS diagnostic: 4 texels at the center of level 0, slice 0 of a texture, logged as bytes.
void DrawPath::ProbeTexture(IDeviceContext* context, ITexture* texture, const char* label) {
  if (!texture) return;
  const TextureDesc& src = texture->GetDesc();
  TextureDesc d;
  d.Name = "NativeXRenderer probe";
  d.Type = RESOURCE_DIM_TEX_2D;
  d.Width = 4;
  d.Height = 1;
  d.Format = src.Format;
  d.Usage = USAGE_STAGING;
  d.CPUAccessFlags = CPU_ACCESS_READ;
  RefCntAutoPtr<ITexture> probe;
  device_->device()->CreateTexture(d, nullptr, &probe);
  if (!probe) return;
  CopyTextureAttribs copy;
  copy.pSrcTexture = texture;
  Box box(src.Width / 2, src.Width / 2 + 4, src.Height / 2, src.Height / 2 + 1);
  copy.pSrcBox = &box;
  copy.SrcTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  copy.pDstTexture = probe;
  copy.DstTextureTransitionMode = RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
  context->CopyTexture(copy);
  context->WaitForIdle();
  bound_valid_ = false;
  committed_ = nullptr;
  MappedTextureSubresource mapped;
  context->MapTextureSubresource(probe, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
  if (!mapped.pData) return;
  const uint8_t* b = static_cast<const uint8_t*>(mapped.pData);
  REXLOG_INFO("[native_x_renderer] {} probe ({}x{} format {}): {:02x}{:02x}{:02x}{:02x} {:02x}{:02x}{:02x}{:02x} {:02x}{:02x}{:02x}{:02x}",
              label, src.Width, src.Height, int(src.Format), b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11]);
  context->UnmapTextureSubresource(probe, 0, 0);
}

}  // namespace native_x_renderer
