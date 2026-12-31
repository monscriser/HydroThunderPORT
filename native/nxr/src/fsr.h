// NativeXRenderer - AMD FidelityFX Super Resolution 3.1 on DiligentCore's Vulkan device (internal, D116).
//
// The temporal upscaler beside DLSS (upscaler.h), for the GPUs DLSS does not run on: AMD, Intel, NVIDIA GTX. AMD's
// FidelityFX API: its headers (thirdparty/ffx_api, MIT) and its signed amd_fidelityfx_vk.dll from the FidelityFX SDK
// 1.1.4, fetched when configuring and copied next to the game's executable, loaded at run time. FSR records its compute
// passes into DiligentCore's command buffer; the inputs are put in the states it is told they are in, and it puts them
// back in those states when it is done (the FidelityFX Vulkan backend's UnregisterResourcesVK).

#pragma once

#include <chrono>
#include <cstdint>

#include "upscale_provider.h"

namespace native_x_renderer {

class Fsr final : public UpscaleProvider {
 public:
  ~Fsr() override;
  bool Load(Diligent::IRenderDevice* device) override;
  bool Dispatch(Diligent::IDeviceContext* context, const UpscaleInputs& in) override;

 private:
  bool CreateContext(uint32_t render_width, uint32_t render_height, uint32_t output_width, uint32_t output_height,
                     uint32_t flags);
  void DestroyContext();

  Diligent::IRenderDevice* device_ = nullptr;
  void* module_ = nullptr;  // amd_fidelityfx_vk.dll (never unloaded)
  void* create_context_ = nullptr;
  void* destroy_context_ = nullptr;
  void* dispatch_ = nullptr;
  void* query_ = nullptr;
  void* context_ = nullptr;  // ffxContext
  uint32_t context_size_[4] = {};
  uint32_t context_flags_ = 0;
  std::chrono::steady_clock::time_point last_dispatch_{};
  bool logged_version_ = false;
};

}  // namespace native_x_renderer
