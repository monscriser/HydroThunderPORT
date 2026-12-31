#pragma once
// E02 — bridge between hydrothunder executable and the separate Vulkan Native
// GPU plugin (rexgpu-native.dll / librexgpu-native.so).
//
// The executable keeps only the D3D hooks and game Profile (ht_nxr_trace.cpp).
// NativeXRenderer and DiligentCore live exclusively inside rexgpu-native.
// When --gpu_plugin=xenos (Legacy), rexgpu-native is never loaded and every
// hook costs a single predicted null-pointer branch.

#include <cstdint>
#include <filesystem>

struct PPCContext;
namespace rex::system {
class IGraphicsSystem;
}
namespace rex::ui {
class Window;
}
namespace native_x_renderer {
struct Profile;
struct PhotoView;
struct FrameStats;
struct ShadowWatch;
enum class PhotoState : uint32_t;
}

namespace ht_native {

inline constexpr uint32_t kBridgeVersion = 10;
inline constexpr const char* kGetBridgeSymbol = "ht_native_bridge";

struct Bridge {
  uint32_t version = kBridgeVersion;
  const char* (*describe)() = nullptr;
  void (*initialize)(const native_x_renderer::Profile& profile,
                     rex::system::IGraphicsSystem* graphics,
                     rex::ui::Window* window,
                     const std::filesystem::path& cache_root) = nullptr;
  const bool* hooks_active = nullptr;
  void (*enter)(uint8_t call, PPCContext& ctx, uint8_t* base) = nullptr;
  void (*leave)(uint8_t call, PPCContext& ctx, uint8_t* base) = nullptr;
  bool (*request_capture)(const char* path, uint32_t count) = nullptr;
  // The photo mode: see native_x_renderer::PhotoView.
  void (*set_photo)(const native_x_renderer::PhotoView& view) = nullptr;
  bool (*ask_photo)(uint32_t lines) = nullptr;
  native_x_renderer::PhotoState (*photo_progress)() = nullptr;
  bool (*take_photo)(void (*give)(void* user, const uint8_t* rgba, uint32_t width, uint32_t height), void* user) = nullptr;
  uint32_t (*photo_most_lines)() = nullptr;
  // The enhanced graphics: see native_x_renderer::OwnShader.
  void (*own_shader)(const void* microcode, uint32_t bytes, bool water, uint64_t game, bool urgent, const uint32_t* fixed, uint32_t fixed_count) = nullptr;
  void (*hold_own_shaders)(bool hold) = nullptr;
  // The performance analyzer: see native_x_renderer::WatchFrames.
  void (*watch_frames)(void (*give)(const native_x_renderer::FrameStats& stats)) = nullptr;
  // How much wider than 16:9 the picture is: see native_x_renderer::AspectFactor.
  double (*aspect_factor)() = nullptr;
  // The game read this texture file: see native_x_renderer::HdAhead.
  void (*hd_ahead)(const void* file, uint32_t bytes, bool cube) = nullptr;
  void (*hd_wait)(uint32_t most_ms) = nullptr;
  // The shadow maps in small: see native_x_renderer::ShadowWatch.
  void (*watch_shadows)(const native_x_renderer::ShadowWatch* watch) = nullptr;
};

using GetBridgeFn = const Bridge* (*)();

}  // namespace ht_native
