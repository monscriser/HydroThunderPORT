// NativeXRenderer - what a temporal upscaler (AMD FSR 3.1, NVIDIA DLSS, Intel XeSS) does for upscaler.h (internal).
//
// Each one is the vendor's own signed library next to the game's executable, loaded when its mode is chosen. It records
// its compute passes into DiligentCore's command buffer.

#pragma once

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>

#include "DeviceContext.h"
#include "RenderDevice.h"
#include "Texture.h"

namespace native_x_renderer {

struct UpscaleInputs {
  Diligent::ITexture* color = nullptr;   // the input size
  Diligent::ITexture* depth = nullptr;   // R32_FLOAT, the input size, 0 at the near plane
  Diligent::ITexture* motion = nullptr;  // RG16F, input pixels, from this frame's position to the last's
  Diligent::ITexture* output = nullptr;  // the output size, an unordered access texture
  int quality = 0;                       // Upscaler::Mode's order
  float jitter_x = 0.0f, jitter_y = 0.0f;  // input pixels, the picture's shift (x right, y down)
  bool reset = false;
  float camera_near = 0.1f, camera_far = 1000.0f, fov_y = 1.0f;
};

class UpscaleProvider {
 public:
  virtual ~UpscaleProvider() = default;
  // Loads the library. False (logged, with the reason) when it is missing or this GPU or driver cannot run it.
  virtual bool Load(Diligent::IRenderDevice* device) = 0;
  // The input size for an output and a quality mode (0 native, 1 quality, 2 balanced, 3 performance, 4 ultra
  // performance).
  virtual void RenderSize(uint32_t output_width, uint32_t output_height, int quality, uint32_t& width,
                          uint32_t& height) {
    static constexpr float kRatios[] = {1.0f, 1.5f, 1.7f, 2.0f, 3.0f};
    float ratio = kRatios[std::clamp(quality, 0, 4)];
    width = std::max(1u, uint32_t(float(output_width) / ratio));
    height = std::max(1u, uint32_t(float(output_height) / ratio));
  }
  // Records the upscale into `context`'s command buffer (no render pass open). What the vendor's library keeps is made
  // on the first call and again when the sizes or the color's range change. False when it failed (logged).
  virtual bool Dispatch(Diligent::IDeviceContext* context, const UpscaleInputs& in) = 0;
};

std::unique_ptr<UpscaleProvider> CreateDlss();
std::unique_ptr<UpscaleProvider> CreateXess();

// Shared by the providers (fsr.cpp).
// A library next to the game's executable.
void* LoadGameLibrary(const wchar_t* name);
// AMD's FidelityFX library, next to the game too: amd_fidelityfx_vk.dll, or libamd_fidelityfx_vk.so built for Linux from
// the same SDK (UFC3MONS).
void* LoadFidelityFx();
void* LibraryFunction(void* library, const char* name);
bool IsFloatColor(Diligent::TEXTURE_FORMAT format);
// DiligentCore puts the inputs in the state compute shaders read, the output in the one they write.
void PrepareUpscale(Diligent::IDeviceContext* context, const UpscaleInputs& in);

}  // namespace native_x_renderer
