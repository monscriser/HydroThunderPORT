// E02 — rexgpu-native plugin entrypoints (rexgpu-native.dll / librexgpu-native.so).
//
// Hosts NativeXRenderer + DiligentCore outside hydrothunder.exe. Delegates
// command-buffer synchronization to rexgpu-xenos while NativeXRenderer takes
// over all Vulkan rendering and presentation.

#include "ht_native_bridge.h"

#include <native_x_renderer/hooks.h>
#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/gpu_plugin.h>

#include <string>
#include <string_view>

namespace {

void BridgeInitialize(const native_x_renderer::Profile& profile,
                      rex::system::IGraphicsSystem* graphics,
                      rex::ui::Window* window,
                      const std::filesystem::path& cache_root) {
  native_x_renderer::Initialize(profile, graphics, window, cache_root);
}

void BridgeEnter(uint8_t call, PPCContext& ctx, uint8_t* base) {
  native_x_renderer::detail::Enter(static_cast<native_x_renderer::Call>(call), ctx, base);
}

void BridgeLeave(uint8_t call, PPCContext& ctx, uint8_t* base) {
  native_x_renderer::detail::Leave(static_cast<native_x_renderer::Call>(call), ctx, base);
}

bool BridgeRequestCapture(const char* path, uint32_t count) {
  return path && native_x_renderer::RequestCapture(std::string(path), count);
}

const ht_native::Bridge kBridge = {
    ht_native::kBridgeVersion,
    &native_x_renderer::Describe,
    &BridgeInitialize,
    &native_x_renderer::detail::g_hooks_active,
    &BridgeEnter,
    &BridgeLeave,
    &BridgeRequestCapture,
    &native_x_renderer::SetPhoto,
    &native_x_renderer::AskPhoto,
    &native_x_renderer::PhotoProgress,
    &native_x_renderer::TakePhoto,
    &native_x_renderer::PhotoMostLines,
    &native_x_renderer::OwnShader,
    &native_x_renderer::HoldOwnShaders,
    &native_x_renderer::WatchFrames,
    &native_x_renderer::AspectFactor,
    &native_x_renderer::HdAhead,
    &native_x_renderer::HdWait,
    &native_x_renderer::WatchShadows,
};

}  // namespace

extern "C" REX_GPU_PLUGIN_EXPORT uint32_t rex_gpu_abi_version(void) {
  return rex::system::kGpuPluginAbiVersion;
}

extern "C" REX_GPU_PLUGIN_EXPORT rex::system::IGraphicsSystem* rex_gpu_create(
    uint32_t abi_version, const rex::system::GpuCreateInfo* info) {
  if (abi_version != rex::system::kGpuPluginAbiVersion) {
    REXLOG_ERROR("rexgpu-native: host requested ABI {}, plugin is ABI {}", abi_version,
                 rex::system::kGpuPluginAbiVersion);
    return nullptr;
  }
  if (!info || info->struct_size < sizeof(rex::system::GpuCreateInfo)) {
    REXLOG_ERROR("rexgpu-native: invalid GpuCreateInfo");
    return nullptr;
  }
  std::string_view backend = info->backend ? info->backend : "vulkan";
  auto sync_gpu = rex::system::LoadGpuPlugin("xenos", backend);
  if (!sync_gpu) {
    REXLOG_ERROR("rexgpu-native: failed to load command-buffer sync backend (xenos)");
    return nullptr;
  }
  REXLOG_INFO("[ht-native] rexgpu-native plugin created (sync backend=xenos, renderer=NativeXRenderer)");
  return sync_gpu.release();
}

extern "C" REX_GPU_PLUGIN_EXPORT const ht_native::Bridge* ht_native_bridge(void) {
  return &kBridge;
}
