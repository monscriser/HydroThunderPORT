// NativeXRenderer - Intel XeSS Super Resolution on DiligentCore's Vulkan device (internal, UFC3MONS). See
// upscale_provider.h. libxess.dll 3.0.2 and its headers come from github.com/intel/xess. Runs on any GPU with the
// features device.cpp asks for.

#include "upscale_provider.h"

#include <rex/logging.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
// DiligentCore's Vulkan interfaces need the Vulkan types first.
#include <vulkan/vulkan.h>

#include "DeviceContextVk.h"
#include "RefCntAutoPtr.hpp"
#include "RenderDeviceVk.h"
#include "vulkan_image.h"

#if NATIVE_X_RENDERER_XESS
#include "xess/xess_vk.h"
#endif

namespace native_x_renderer {

using namespace Diligent;

#if NATIVE_X_RENDERER_XESS
namespace {

xess_vk_image_view_info Image(ITexture* texture, TEXTURE_VIEW_TYPE type) {
  const VulkanImage image = GetVulkanImage(texture, type);
  return {image.view, image.image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}, image.format, image.width, image.height};
}

xess_quality_settings_t Quality(int quality) {
  static constexpr xess_quality_settings_t kSettings[] = {
      XESS_QUALITY_SETTING_AA, XESS_QUALITY_SETTING_QUALITY, XESS_QUALITY_SETTING_BALANCED,
      XESS_QUALITY_SETTING_PERFORMANCE, XESS_QUALITY_SETTING_ULTRA_PERFORMANCE};
  return kSettings[std::clamp(quality, 0, 4)];
}

void Log(const char* message, xess_logging_level_t level) {
  if (level >= XESS_LOGGING_LEVEL_WARNING) REXLOG_WARN("[native_x_renderer] XeSS: {}", message);
}

class Xess final : public UpscaleProvider {
 public:
  bool Load(IRenderDevice* device) override {
    device_ = device;
    HMODULE module = reinterpret_cast<HMODULE>(LoadGameLibrary(L"libxess.dll"));
    if (!module) {
      REXLOG_WARN("[native_x_renderer] XeSS: libxess.dll is not next to the game's executable");
      return false;
    }
    auto get = [&](auto& function, const char* name) {
      function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(GetProcAddress(module, name));
      return function != nullptr;
    };
    if (!get(create_, "xessVKCreateContext") || !get(init_, "xessVKInit") || !get(execute_, "xessVKExecute") ||
        !get(logging_, "xessSetLoggingCallback") || !get(resolution_, "xessGetOptimalInputResolution")) {
      REXLOG_WARN("[native_x_renderer] XeSS: libxess.dll lacks an entry point");
      return false;
    }
    RefCntAutoPtr<IRenderDeviceVk> vk(device, IID_RenderDeviceVk);
    if (!vk) return false;
    xess_result_t result =
        create_(vk->GetVkInstance(), vk->GetVkPhysicalDevice(), vk->GetVkDevice(), &context_);
    if (result < 0 || !context_) {
      REXLOG_WARN("[native_x_renderer] XeSS: not available on this GPU or driver (XeSS error {})", int(result));
      return false;
    }
    logging_(context_, XESS_LOGGING_LEVEL_WARNING, Log);
    return true;
  }

  void RenderSize(uint32_t output_width, uint32_t output_height, int quality, uint32_t& width,
                  uint32_t& height) override {
    xess_2d_t output{output_width, output_height}, optimal{}, min{}, max{};
    width = output_width;
    height = output_height;
    if (quality > 0 && resolution_(context_, &output, Quality(quality), &optimal, &min, &max) >= 0 && optimal.x) {
      width = optimal.x;
      height = optimal.y;
    }
  }

  bool Dispatch(IDeviceContext* context, const UpscaleInputs& in) override {
    const TextureDesc& color = in.color->GetDesc();
    const TextureDesc& output = in.output->GetDesc();
    uint32_t flags =
        IsFloatColor(color.Format) ? XESS_INIT_FLAG_ENABLE_AUTOEXPOSURE : XESS_INIT_FLAG_LDR_INPUT_COLOR;
    bool reset = in.reset;
    if (size_[0] != output.Width || size_[1] != output.Height || quality_ != in.quality || flags_ != flags) {
      device_->IdleGPU();  // what XeSS made for the other size may still be in use
      xess_vk_init_params_t params{};
      params.outputResolution = {output.Width, output.Height};
      params.qualitySetting = Quality(in.quality);
      params.initFlags = flags;
      xess_result_t result = init_(context_, &params);
      if (result < 0) {
        REXLOG_ERROR("[native_x_renderer] XeSS: could not be set up (XeSS error {})", int(result));
        return false;
      }
      size_[0] = output.Width;
      size_[1] = output.Height;
      quality_ = in.quality;
      flags_ = flags;
      reset = true;
    }
    PrepareUpscale(context, in);
    RefCntAutoPtr<IDeviceContextVk> context_vk(context, IID_DeviceContextVk);
    if (!context_vk) return false;
    xess_vk_execute_params_t params{};
    params.colorTexture = Image(in.color, TEXTURE_VIEW_SHADER_RESOURCE);
    params.velocityTexture = Image(in.motion, TEXTURE_VIEW_SHADER_RESOURCE);
    params.depthTexture = Image(in.depth, TEXTURE_VIEW_SHADER_RESOURCE);
    params.outputTexture = Image(in.output, TEXTURE_VIEW_UNORDERED_ACCESS);
    params.jitterOffsetX = in.jitter_x;
    params.jitterOffsetY = in.jitter_y;
    params.exposureScale = 1.0f;
    params.resetHistory = reset;
    params.inputWidth = color.Width;
    params.inputHeight = color.Height;
    xess_result_t result = execute_(context_, context_vk->GetVkCommandBuffer(), &params);
    if (result < 0) {
      REXLOG_ERROR("[native_x_renderer] XeSS: the upscale failed (XeSS error {})", int(result));
      return false;
    }
    return true;
  }

 private:
  IRenderDevice* device_ = nullptr;
  xess_context_handle_t context_ = nullptr;  // goes with the process, as the device may be gone first
  decltype(&xessVKCreateContext) create_ = nullptr;
  decltype(&xessVKInit) init_ = nullptr;
  decltype(&xessVKExecute) execute_ = nullptr;
  decltype(&xessSetLoggingCallback) logging_ = nullptr;
  decltype(&xessGetOptimalInputResolution) resolution_ = nullptr;
  uint32_t size_[2] = {}, flags_ = 0;
  int quality_ = -1;
};

}  // namespace

std::unique_ptr<UpscaleProvider> CreateXess() { return std::make_unique<Xess>(); }
#else
std::unique_ptr<UpscaleProvider> CreateXess() { return nullptr; }
#endif

}  // namespace native_x_renderer
