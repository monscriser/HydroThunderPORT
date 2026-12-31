#include "ht_frame_times.h"
#include "ht_diag.h"
#include "ht_nxr_trace.h"
#include "ht_rest.h"
#include "ht_native_bridge.h"
namespace ht::cover { const native_x_renderer::ShadowWatch& Watch(); void Ask(bool on); }  // ht_shadow_cover.h

#include <native_x_renderer/native_x_renderer.h>

#include "ht_game_icons.h"
#include "ht_fx_options.h"
#include "ht_pipeline_seed.h"
#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include <atomic>
#include <cstdlib>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

REXCVAR_DEFINE_INT32(ht_rest_fps, 60, "Hydro Thunder", "The most frames a second in a paused race and in the photo mode (0: as many as in a race)");
namespace {

std::atomic<const ht_native::Bridge*> g_bridge{nullptr};

native_x_renderer::Profile MakeHydroProfile() {
  native_x_renderer::Profile result;
  result.game = "Hydro Thunder Hurricane 0.0.2.1";
  result.xdk_version = "2.0.11164";
  result.title_id = 0x5841096A;
  result.widens_cameras = true;  // ht_aspect.h
  auto& device = result.device;
  device.command_buffer_write = 0x30;
  device.inline_draw_end = 0x3554;
  device.vs_constants_dirty = 0x00;
  device.ps_constants_dirty = 0x08;
  device.fetch_constants_dirty = 0x18;
  device.fetch_dirty_slot0_bit = 31;
  device.fetch_constants = 0x480;
  device.vs_float_constants = 0x780;
  device.ps_float_constants = 0x1780;
  device.bool_loop_constants = 0x2780;
  device.register_groups = {{{10368, 0x2000, 16},
                             {10444, 0x2100, 21},
                             {10528, 0x2180, 5},
                             {10548, 0x2200, 12},
                             {10596, 0x2280, 21},
                             {10680, 0x2300, 38},
                             {10832, 0x2380, 8}}};
  device.index_buffer = 12612;
  device.render_targets = 12616;
  device.depth_stencil = 12632;
  device.vertex_buffers = 12636;
  device.textures = 12720;
  device.pixel_shader = 12868;
  device.vertex_shader = 12872;
  device.predication_mask = 12884;
  device.tile_count = 12924;
  device.tile_rects = 12928;
  device.write_back_block = 10896;
  device.fence_counter = 10908;

  auto& objects = result.objects;
  objects.surface_info = 24;
  objects.surface_color_depth_info = 28;
  objects.texture_fetch = 28;
  objects.surface_size = 36;
  objects.surface_width_minus_one = {18, 14};
  objects.surface_height_minus_one = {3, 15};
  objects.buffer_address = 24;
  objects.buffer_size = 28;

  // Hydro Thunder Hurricane resolves the main 3D scene (1024x576) at 0x82135B20
  // before raindrop post-processing and the 1280x720 HUD pass (0x82134B80).
  result.scene_resolve_caller = 0x82135B20;
  result.upscale_resolve_caller = 0x82135B20;
  result.hudless_composite_shader = 0x6e57a6e305d5d69bULL;
  result.occlusion_shader = 0x9895c800754993acULL;
  result.whole_picture_shaders = {0x16b8135ca6a1cd92ULL, 0x3195a542ee4bc75eULL};  // the blur and the tones
  result.scene_width = 1024;
  result.scene_height = 576;
  result.r32f_shadow_maps = true;
  result.shadow_map_shader = 0xFD2F6689022F7BA7;
  return result;
}

}  // namespace

// Draws the button icons chosen and tells the renderer where they are; `running`: the game is on, they change at once.
void HtDrawButtonIcons(bool running) {
  static int turn = 0;
  try {
    const int choice = ht::buttons::Choice(rex::cvar::GetFlagByName("ht_button_icons"));
    const auto found = choice ? ht::buttons::kAutomatic : ht::game_icons::Connected();
    const auto icons = ht::game_icons::Prepare(
        ht::buttons::Resolve(choice, found, found != ht::buttons::kAutomatic),
        [](const char* name) { return rex::cvar::GetFlagByName(name); },
        rex::filesystem::GetExecutableFolder() / "ui/Barlow-SemiBold.ttf", ht::SettingsDirectory() / "button_icons");
    rex::cvar::SetFlagByName("native_x_renderer_button_icons", rex::path_to_utf8(icons));
    if (running) rex::cvar::SetFlagByName("native_x_renderer_button_icons_turn", std::to_string(++turn));
    REXLOG_INFO("[ht-icons] choice={} found={} folder={}", choice, int(found), rex::path_to_utf8(icons));
  } catch (const std::exception& error) {  // the game's own icons stay
    REXLOG_WARN("[ht-icons] {}", error.what());
  }
}

namespace ht {
void cover::Ask(bool on) { if (const auto* bridge = g_bridge.load(std::memory_order_acquire)) bridge->watch_shadows(on ? &cover::Watch() : nullptr); }

bool IsNativePluginSelected() {
  return rex::cvar::GetFlagByName("gpu_plugin") == "native";
}

void InitializeNxrTrace(rex::Runtime& runtime, rex::ui::Window* window) {
  const std::string plugin = rex::cvar::GetFlagByName("gpu_plugin");
  if (plugin != "native") {
    REXLOG_INFO("[ht-native] gpu_plugin={} (Legacy Xenos active; rexgpu-native not loaded)",
                plugin.empty() ? "xenos" : plugin);
    return;
  }

#ifdef _WIN32
  HMODULE module = GetModuleHandleW(L"rexgpu-native.dll");
  auto get = module ? reinterpret_cast<ht_native::GetBridgeFn>(
                          GetProcAddress(module, ht_native::kGetBridgeSymbol))
                    : nullptr;
#else
  void* module = dlopen("librexgpu-native.so", RTLD_NOW | RTLD_NOLOAD);
  auto get = module ? reinterpret_cast<ht_native::GetBridgeFn>(
                          dlsym(module, ht_native::kGetBridgeSymbol))
                    : nullptr;
#endif
  const ht_native::Bridge* bridge = get ? get() : nullptr;
  if (!bridge || bridge->version != ht_native::kBridgeVersion) {
    REXLOG_ERROR("[ht-native] backend=native bridge=unavailable version={} (no silent fallback to Legacy)",
                 bridge ? bridge->version : 0);
    std::exit(1);
  }

  // When --gpu_plugin=native is selected, enable Vulkan Native rendering unless
  // trace/verify explicitly requested Legacy rendering with native_x_renderer=false.
  if (rex::cvar::GetFlagByName("native_x_renderer_verify") != "true" &&
      rex::cvar::GetFlagByName("native_x_renderer") != "true") {
    rex::cvar::SetFlagByName("native_x_renderer", "true");
  }
  // Before the graphics card is opened: what it counts is asked for there.
  if (std::atoi(rex::cvar::GetFlagByName("ht_analyzer").c_str()) == 2) rex::cvar::SetFlagByName("native_x_renderer_gpu_passes", "true"), rex::cvar::SetFlagByName("native_x_renderer_gpu_passes_by_shader", "2");

  ht::image::Apply();
  ht::fx::Apply();
  HtDrawButtonIcons(false);
  if (!runtime.cache_root().empty()) {
    try {
      const int added = ht::pipeline_seed::Merge(rex::filesystem::GetExecutableFolder() / ht::pipeline_seed::kFile,
                                                 runtime.cache_root() / "native_x_renderer" / ht::pipeline_seed::kFile);
      if (added) REXLOG_INFO("[ht-shaders] {}", added < 0 ? "the list is of another version" : std::to_string(added) + " records added from the package");
    } catch (const std::exception& error) {  // compiled as the game meets them, as before
      REXLOG_WARN("[ht-shaders] {}", error.what());
    }
  }
  static const native_x_renderer::Profile profile = MakeHydroProfile();
  bridge->initialize(profile, runtime.graphics_system(), window, runtime.cache_root());
  if (!bridge->hooks_active || !*bridge->hooks_active) {
    REXLOG_ERROR("[ht-native] Vulkan Native failed to initialize (no silent fallback to Legacy)");
    std::exit(1);
  }
  ht::diag::Telemetry::Get().Start();
  if (ht::diag::Telemetry::On()) bridge->watch_frames(&ht::diag::Telemetry::Drawn);
  g_bridge.store(bridge, std::memory_order_release);
  REXLOG_INFO("[ht-native] backend=native plugin=rexgpu-native bridge=v{} {}",
              bridge->version, bridge->describe ? bridge->describe() : "");
}

void SetPhotoView(const PhotoLook& l) {
  if (const auto* b = g_bridge.load(std::memory_order_acquire)) b->set_photo({l.on, l.clean, l.exposure, l.aperture, l.focus, l.camera_near, l.camera_far});
}
bool AskPhoto(uint32_t lines) { const auto* b = g_bridge.load(std::memory_order_acquire); return b && b->ask_photo(lines); }
int PhotoState() { const auto* b = g_bridge.load(std::memory_order_acquire); return b ? int(b->photo_progress()) : 0; }
bool TakePhoto(std::vector<uint8_t>& rgba, int& width, int& height) {
  struct Out { std::vector<uint8_t>& rgba; int &width, &height; } out{rgba, width, height};
  const auto* b = g_bridge.load(std::memory_order_acquire);
  return b && b->take_photo([](void* user, const uint8_t* p, uint32_t w, uint32_t h) { auto& o = *static_cast<Out*>(user); o.rgba.assign(p, p + size_t(w) * h * 4); o.width = int(w); o.height = int(h); }, &out);
}
uint32_t PhotoMost() { const auto* b = g_bridge.load(std::memory_order_acquire); return b ? b->photo_most_lines() : 0; }

void OwnShader(const void* microcode, uint32_t bytes, bool water, uint64_t game, bool urgent, const uint32_t* fixed, uint32_t fixed_count) {
  if (const auto* b = g_bridge.load(std::memory_order_acquire)) b->own_shader(microcode, bytes, water, game, urgent, fixed, fixed_count);
}
void HoldOwnShaders(bool hold) {
  if (const auto* b = g_bridge.load(std::memory_order_acquire)) b->hold_own_shaders(hold);
}
double AspectFactor() { const auto* b = g_bridge.load(std::memory_order_acquire); return b ? b->aspect_factor() : 1.0; }
void HdAhead(const void* file, uint32_t bytes, bool cube) {
  if (const auto* b = g_bridge.load(std::memory_order_acquire)) b->hd_ahead(file, bytes, cube);
}
void HdWait(uint32_t most_ms) { if (const auto* b = g_bridge.load(std::memory_order_acquire)) b->hd_wait(most_ms); }
bool RequestNativeCapture(const char* path, unsigned int count) {
  const auto* b = g_bridge.load(std::memory_order_acquire);
  return b && b->request_capture && b->request_capture(path, count);
}

}  // namespace ht

// This revision of ReXGlue names original bodies rex_original_sub_*.
// With Legacy (--gpu_plugin=xenos), g_bridge stays null: one check per call.
// With Vulkan Native, g_bridge is published only after hooks_active becomes true,
// avoiding the extra indirect load through *b->hooks_active on ~5,000 D3D calls/frame.
#define HT_NXR_HOOK(address, call)                                                    \
  REX_EXTERN(rex_original_sub_##address);                                             \
  REX_HOOK_RAW(sub_##address) {                                                       \
    const ht_native::Bridge* b = g_bridge.load(std::memory_order_relaxed);            \
    if (!b) {                                                                         \
      rex_original_sub_##address(ctx, base);                                          \
      return;                                                                         \
    }                                                                                 \
    b->enter(static_cast<uint8_t>(native_x_renderer::Call::k##call), ctx, base);      \
    rex_original_sub_##address(ctx, base);                                            \
    b->leave(static_cast<uint8_t>(native_x_renderer::Call::k##call), ctx, base);      \
  }

// Every file the game opens goes through the kernel's two functions, which the runtime exports: these stand in front of
// them. They tell which track is loaded and when the save is written.
using KernelCall = void (*)(PPCContext&, uint8_t*);
static KernelCall RuntimeCall(const char* name) {
#if defined(_WIN32)
  return reinterpret_cast<KernelCall>(GetProcAddress(GetModuleHandleW(L"librexruntime.dll"), name));
#else
  return reinterpret_cast<KernelCall>(dlsym(RTLD_NEXT, name));
#endif
}
static void ReportOpened(const PPCContext& ctx, const uint8_t* base) {
  if (!ht::diag::Telemetry::On()) return;
  const auto word = [&](uint32_t at) { return __builtin_bswap32(*reinterpret_cast<const uint32_t*>(base + at)); };
  const uint32_t attributes = ctx.r5.u32, name = attributes ? word(attributes + 4) : 0;
  if (!name) return;
  const uint32_t length = word(name) >> 16, text = word(name + 4);
  if (text && length) ht::diag::Telemetry::Opened({reinterpret_cast<const char*>(base + text), length});
}
REX_HOOK_RAW(rex_original_NtCreateFile) {
  static const KernelCall original = RuntimeCall("rex_original_NtCreateFile");
  ReportOpened(ctx, base);
  original(ctx, base);
}
REX_HOOK_RAW(rex_original_NtOpenFile) {
  static const KernelCall original = RuntimeCall("rex_original_NtOpenFile");
  ReportOpened(ctx, base);
  original(ctx, base);
}

REX_EXTERN(rex_original_sub_822D2298);
REX_HOOK_RAW(sub_822D2298) {
  ht::RecordFrameTime();
  ht::diag::Telemetry::Frame();
  ht::rest::Present();
  const ht_native::Bridge* b = g_bridge.load(std::memory_order_relaxed);
  if (b) b->enter(static_cast<uint8_t>(native_x_renderer::Call::kPresent), ctx, base);
  rex_original_sub_822D2298(ctx, base);
  if (b) b->leave(static_cast<uint8_t>(native_x_renderer::Call::kPresent), ctx, base);
}
HT_NXR_HOOK(822D6010, BeginVertices)
HT_NXR_HOOK(822D64A8, BeginIndexedVertices)
HT_NXR_HOOK(822D69C0, DrawVertices)
HT_NXR_HOOK(822D6DB0, DrawIndexedVertices)
HT_NXR_HOOK(822D3CE0, Clear)
HT_NXR_HOOK(822D3DA0, ClearF)

// LTCG in Hydro Thunder Hurricane (XDK 2.0.11164) eliminated the constant-zero
// DestLevel and DestSliceOrFace parameters of D3DDevice::Resolve (sub_822C9B20):
//   r3=dev, r4=flags, r5=srcRect, r6=destTexture, r7=destPoint,
//   r8=pClearColor, f1=clearZ (r9 unused), r10=clearStencil.
REX_EXTERN(rex_original_sub_822C9B20);
REX_HOOK_RAW(sub_822C9B20) {
  const ht_native::Bridge* b = g_bridge.load(std::memory_order_relaxed);
  if (!b) {
    rex_original_sub_822C9B20(ctx, base);
    return;
  }
  PPCContext nxr_ctx = ctx;
  nxr_ctx.r8.u64 = 0;    // DestLevel = 0
  nxr_ctx.r9.u64 = 0;    // DestSliceOrFace = 0
  nxr_ctx.r10 = ctx.r8;  // pClearColor
  b->enter(static_cast<uint8_t>(native_x_renderer::Call::kResolve), nxr_ctx, base);
  rex_original_sub_822C9B20(ctx, base);
  b->leave(static_cast<uint8_t>(native_x_renderer::Call::kResolve), nxr_ctx, base);
}

// LTCG eliminated the constant-zero flags parameter of BeginTiling (sub_822CABB0):
//   r3=dev, r4=count, r5=tileRects, r6=clearColor, f1=clearZ (r7 unused), r8=clearStencil.
REX_EXTERN(rex_original_sub_822CABB0);
REX_HOOK_RAW(sub_822CABB0) {
  const ht_native::Bridge* b = g_bridge.load(std::memory_order_relaxed);
  if (!b) {
    rex_original_sub_822CABB0(ctx, base);
    return;
  }
  PPCContext nxr_ctx = ctx;
  nxr_ctx.r4.u64 = 0;     // flags = 0
  nxr_ctx.r5 = ctx.r4;    // count
  nxr_ctx.r6 = ctx.r5;    // tileRects
  nxr_ctx.r7 = ctx.r6;    // clearColor
  nxr_ctx.r9 = ctx.r8;    // clearStencil
  b->enter(static_cast<uint8_t>(native_x_renderer::Call::kBeginTiling), nxr_ctx, base);
  rex_original_sub_822CABB0(ctx, base);
  b->leave(static_cast<uint8_t>(native_x_renderer::Call::kBeginTiling), nxr_ctx, base);
}

// LTCG eliminated all constant arguments of EndTiling (sub_822CAEF8) except destTexture:
//   r3=dev, r4=destTexture.
REX_EXTERN(rex_original_sub_822CAEF8);
REX_HOOK_RAW(sub_822CAEF8) {
  const ht_native::Bridge* b = g_bridge.load(std::memory_order_relaxed);
  if (!b) {
    rex_original_sub_822CAEF8(ctx, base);
    return;
  }
  PPCContext nxr_ctx = ctx;
  nxr_ctx.r4.u64 = 0;     // resolveFlags = 0
  nxr_ctx.r5.u64 = 0;     // resolveRects = nullptr
  nxr_ctx.r6 = ctx.r4;    // destTexture
  nxr_ctx.r7.u64 = 0;     // clearColor = nullptr
  nxr_ctx.r9.u64 = 0;     // clearStencil = 0
  nxr_ctx.r10.u64 = 0;    // params = nullptr
  b->enter(static_cast<uint8_t>(native_x_renderer::Call::kEndTiling), nxr_ctx, base);
  rex_original_sub_822CAEF8(ctx, base);
  b->leave(static_cast<uint8_t>(native_x_renderer::Call::kEndTiling), nxr_ctx, base);
}

HT_NXR_HOOK(822CAA40, SetPredication)
HT_NXR_HOOK(822C71E0, SetRenderTarget)
HT_NXR_HOOK(822C7530, SetDepthStencilSurface)
HT_NXR_HOOK(822C6F28, SetViewport)
HT_NXR_HOOK(822C6E30, SetScissorRect)
HT_NXR_HOOK(822C6FA8, SetStreamSource)
HT_NXR_HOOK(822C7150, SetIndices)
HT_NXR_HOOK(822D5E80, SetTexture)
HT_NXR_HOOK(822CC020, SetVertexShader)
HT_NXR_HOOK(822CBC78, SetPixelShader)
HT_NXR_HOOK(822CB7E0, SetVertexShaderConstantF)
HT_NXR_HOOK(822CB8B8, SetPixelShaderConstantF)
HT_NXR_HOOK(822D8470, NewSegment)
HT_NXR_HOOK(822D7990, KickSegment)
HT_NXR_HOOK(822D93A8, QueryIssue)
HT_NXR_HOOK(822D9630, QueryGetData)

#undef HT_NXR_HOOK
