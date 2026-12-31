// NativeXRenderer - NVIDIA DLSS Super Resolution on DiligentCore's Vulkan device (internal, UFC3MONS). See
// upscale_provider.h. DiligentCore's own DLSS module is not built with MinGW: NVIDIA's NGX library is used directly
// (nvsdk_ngx_s.lib and its headers, github.com/NVIDIA/DLSS; msvc_runtime.cpp). The launcher installs both DLLs in the player's ngx folder.

#include "upscale_provider.h"

#include <rex/logging.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdlib>

#if NATIVE_X_RENDERER_NGX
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
#include "camera_vote.h"
#include "framegen.h"
#include "vulkan_image.h"

#if NATIVE_X_RENDERER_NGX
#include "nvsdk_ngx_vk.h"
#include "nvsdk_ngx_helpers.h"
#include "nvsdk_ngx_helpers_vk.h"
#include "nvsdk_ngx_helpers_dlssg_vk.h"
#endif

namespace native_x_renderer {

#if NATIVE_X_RENDERER_NGX
namespace {

constexpr char kProjectId[] = "7f3b2c1d-5a64-4e0f-9b7e-2d1c3f4a5b60";  // UFC3MONS's own, made at random

NVSDK_NGX_PerfQuality_Value Quality(int quality) {
  static constexpr NVSDK_NGX_PerfQuality_Value kValues[] = {
      NVSDK_NGX_PerfQuality_Value_DLAA, NVSDK_NGX_PerfQuality_Value_MaxQuality, NVSDK_NGX_PerfQuality_Value_Balanced,
      NVSDK_NGX_PerfQuality_Value_MaxPerf, NVSDK_NGX_PerfQuality_Value_UltraPerformance};
  return kValues[std::clamp(quality, 0, 4)];
}

NVSDK_NGX_Resource_VK Image(ITexture* texture, TEXTURE_VIEW_TYPE type) {
  const VulkanImage image = GetVulkanImage(texture, type);
  return NVSDK_NGX_Create_ImageView_Resource_VK(image.view, image.image, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
                                                image.format, image.width, image.height,
                                                type == TEXTURE_VIEW_UNORDERED_ACCESS);
}

// NGX, started once for DLSS and its frame generation: what this GPU and driver can do, nullptr if it cannot start.
NVSDK_NGX_Parameter* StartNgx(IRenderDevice* device, HMODULE runtime) {
  static const NVSDK_NGX_Result started = [&] {
    HMODULE vulkan = GetModuleHandleW(L"vulkan-1.dll");
    RefCntAutoPtr<IRenderDeviceVk> vk(device, IID_RenderDeviceVk);
    if (!vulkan || !vk) return NVSDK_NGX_Result_Fail;
    wchar_t temp[MAX_PATH] = {}, folder[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    // NGX searches for its features independently, even after LoadLibraryW succeeds.
    // Use the actual DLL directory for both DLSS and DLSSG, including managed installs.
    DWORD length = GetModuleFileNameW(runtime, folder, MAX_PATH);
    if (!length || length >= MAX_PATH) return NVSDK_NGX_Result_Fail;
    while (length && folder[length - 1] != L'\\') --length;
    if (!length) return NVSDK_NGX_Result_Fail;
    folder[length] = 0;
    const wchar_t* paths[] = {folder};
    NVSDK_NGX_FeatureCommonInfo common{};
    common.PathListInfo.Path = paths;
    common.PathListInfo.Length = 1;
    return NVSDK_NGX_VULKAN_Init_with_ProjectID(
        kProjectId, NVSDK_NGX_ENGINE_TYPE_CUSTOM, "1.0", temp, vk->GetVkInstance(), vk->GetVkPhysicalDevice(),
        vk->GetVkDevice(), reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(vulkan, "vkGetInstanceProcAddr")),
        reinterpret_cast<PFN_vkGetDeviceProcAddr>(GetProcAddress(vulkan, "vkGetDeviceProcAddr")), &common);
  }();
  NVSDK_NGX_Parameter* parameters = nullptr;
  if (NVSDK_NGX_SUCCEED(started)) NVSDK_NGX_VULKAN_GetCapabilityParameters(&parameters);
  if (!parameters) REXLOG_WARN("[native_x_renderer] NVIDIA NGX could not start (result {:08X})", uint32_t(started));
  return parameters;
}

class Dlss final : public UpscaleProvider {
 public:
  bool Load(IRenderDevice* device) override {
    device_ = device;
    if (device->GetAdapterInfo().Vendor != ADAPTER_VENDOR_NVIDIA) {
      REXLOG_WARN("[native_x_renderer] DLSS: needs an NVIDIA RTX graphics card");
      return false;
    }
    auto runtime = static_cast<HMODULE>(LoadGameLibrary(L"nvngx_dlss.dll"));
    if (!runtime) {
      REXLOG_WARN("[native_x_renderer] DLSS: nvngx_dlss.dll could not be loaded");
      return false;
    }
    parameters_ = StartNgx(device, runtime);
    int available = 0;
    if (parameters_) {
      NVSDK_NGX_Parameter_GetI(parameters_, NVSDK_NGX_Parameter_SuperSampling_Available, &available);
    }
    if (!available) {
      REXLOG_WARN("[native_x_renderer] DLSS: not available on this GPU or driver");
      return false;
    }
    return true;
  }

  void RenderSize(uint32_t output_width, uint32_t output_height, int quality, uint32_t& width,
                  uint32_t& height) override {
    unsigned int best_width = 0, best_height = 0, unused = 0;
    float sharpness = 0.0f;
    NVSDK_NGX_Result result =
        NGX_DLSS_GET_OPTIMAL_SETTINGS(parameters_, output_width, output_height, Quality(quality), &best_width,
                                      &best_height, &unused, &unused, &unused, &unused, &sharpness);
    bool ok = quality > 0 && NVSDK_NGX_SUCCEED(result) && best_width && best_height;
    width = ok ? best_width : output_width;
    height = ok ? best_height : output_height;
  }

  bool Dispatch(IDeviceContext* context, const UpscaleInputs& in) override {
    const TextureDesc& color = in.color->GetDesc();
    const TextureDesc& output = in.output->GetDesc();
    const bool hdr = IsFloatColor(color.Format);
    const uint32_t key[] = {color.Width, color.Height, output.Width, output.Height, uint32_t(in.quality), hdr};
    PrepareUpscale(context, in);
    RefCntAutoPtr<IDeviceContextVk> context_vk(context, IID_DeviceContextVk);
    if (!context_vk) return false;
    bool reset = in.reset;
    if (!feature_ || !std::equal(std::begin(key), std::end(key), key_)) {
      if (feature_) {
        device_->IdleGPU();  // it may still be in use by frames in flight
        NVSDK_NGX_VULKAN_ReleaseFeature(feature_);
        feature_ = nullptr;
      }
      NVSDK_NGX_DLSS_Create_Params create{};
      create.Feature.InWidth = color.Width;
      create.Feature.InHeight = color.Height;
      create.Feature.InTargetWidth = output.Width;
      create.Feature.InTargetHeight = output.Height;
      create.Feature.InPerfQualityValue = Quality(in.quality);
      create.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
      if (hdr) {
        create.InFeatureCreateFlags |= NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
      }
      NVSDK_NGX_Result result =
          NGX_VULKAN_CREATE_DLSS_EXT(context_vk->GetVkCommandBuffer(), 1, 1, &feature_, parameters_, &create);
      if (NVSDK_NGX_FAILED(result) || !feature_) {
        REXLOG_ERROR("[native_x_renderer] DLSS: could not be set up (NGX result {:08X})", uint32_t(result));
        feature_ = nullptr;
        return false;
      }
      std::copy(std::begin(key), std::end(key), key_);
      reset = true;
    }
    NVSDK_NGX_Resource_VK color_image = Image(in.color, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK depth_image = Image(in.depth, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK motion_image = Image(in.motion, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK output_image = Image(in.output, TEXTURE_VIEW_UNORDERED_ACCESS);
    NVSDK_NGX_VK_DLSS_Eval_Params eval{};
    eval.Feature.pInColor = &color_image;
    eval.Feature.pInOutput = &output_image;
    eval.pInDepth = &depth_image;
    eval.pInMotionVectors = &motion_image;
    eval.InJitterOffsetX = in.jitter_x;
    eval.InJitterOffsetY = in.jitter_y;
    eval.InRenderSubrectDimensions = {color.Width, color.Height};
    eval.InReset = reset;
    eval.InMVScaleX = eval.InMVScaleY = 1.0f;
    eval.InPreExposure = eval.InExposureScale = 1.0f;
    NVSDK_NGX_Result result =
        NGX_VULKAN_EVALUATE_DLSS_EXT(context_vk->GetVkCommandBuffer(), feature_, parameters_, &eval);
    if (NVSDK_NGX_FAILED(result)) {
      REXLOG_ERROR("[native_x_renderer] DLSS: the upscale failed (NGX result {:08X})", uint32_t(result));
      return false;
    }
    if (!reported_) {
      reported_ = true;
      if (std::getenv("HT_BOOT_TEST")) {
        REXLOG_WARN("[ht-test] DLSS evaluated successfully: {}x{} -> {}x{}, quality {}", color.Width, color.Height,
                    output.Width, output.Height, in.quality);
      }
    }
    return true;
  }

 private:
  bool reported_ = false;
  IRenderDevice* device_ = nullptr;
  // They go with the process, as the device may be gone first.
  NVSDK_NGX_Parameter* parameters_ = nullptr;
  NVSDK_NGX_Handle* feature_ = nullptr;
  uint32_t key_[6] = {};
};

class DlssG final : public DlssGeneration {
 public:
  bool Load(IRenderDevice* device) override {
    device_ = device;
    if (device->GetAdapterInfo().Vendor != ADAPTER_VENDOR_NVIDIA) {
      REXLOG_WARN("[native_x_renderer] DLSS Frame Generation: needs a GeForce RTX 40 series card or newer");
      return false;
    }
    auto runtime = static_cast<HMODULE>(LoadGameLibrary(L"nvngx_dlssg.dll"));
    if (!runtime) {
      REXLOG_WARN("[native_x_renderer] DLSS Frame Generation: nvngx_dlssg.dll could not be loaded");
      return false;
    }
    parameters_ = StartNgx(device, runtime);
    int available = 0, result = 0;
    if (parameters_) {
      NVSDK_NGX_Parameter_GetI(parameters_, NVSDK_NGX_Parameter_FrameGeneration_Available, &available);
      NVSDK_NGX_Parameter_GetI(parameters_, NVSDK_NGX_Parameter_FrameGeneration_FeatureInitResult, &result);
    }
    if (!available) {
      REXLOG_WARN("[native_x_renderer] DLSS Frame Generation: not available on this GPU or driver (NGX result {:08X})",
                  uint32_t(result));
    }
    return available != 0;
  }

  bool Dispatch(IDeviceContext* context, const FrameGeneration::View& view, ITexture* current, ITexture* hudless,
                ITexture* output, const int32_t area[4], bool reset) override {
    const TextureDesc& picture = current->GetDesc();
    const TextureDesc& depth = view.depth->GetDesc();
    StateTransitionDesc barriers[] = {
        {current, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE, STATE_TRANSITION_FLAG_UPDATE_STATE},
        {view.depth, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE, STATE_TRANSITION_FLAG_UPDATE_STATE},
        {view.motion, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE, STATE_TRANSITION_FLAG_UPDATE_STATE},
        {output, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_UNORDERED_ACCESS, STATE_TRANSITION_FLAG_UPDATE_STATE},
        {hudless, RESOURCE_STATE_UNKNOWN, RESOURCE_STATE_SHADER_RESOURCE, STATE_TRANSITION_FLAG_UPDATE_STATE},
    };
    context->TransitionResourceStates(hudless ? 5u : 4u, barriers);
    RefCntAutoPtr<IDeviceContextVk> context_vk(context, IID_DeviceContextVk);
    if (!context_vk || failed_) return false;
    const uint32_t key[] = {picture.Width, picture.Height, depth.Width, depth.Height};
    NVSDK_NGX_Result result = NVSDK_NGX_Result_Success;
    if (!feature_ || !std::equal(std::begin(key), std::end(key), key_)) {
      if (feature_) {
        device_->IdleGPU();  // it may still be in use by frames in flight
        NVSDK_NGX_VULKAN_ReleaseFeature(feature_);
        feature_ = nullptr;
      }
      NVSDK_NGX_DLSSG_Create_Params create{};
      create.Width = picture.Width;
      create.Height = picture.Height;
      create.NativeBackbufferFormat = VulkanFormat(picture.Format);
      create.RenderWidth = depth.Width;
      create.RenderHeight = depth.Height;
      result = NGX_VK_CREATE_DLSSG(context_vk->GetVkCommandBuffer(), 1, 1, &feature_, parameters_, &create);
      if (NVSDK_NGX_FAILED(result) || !feature_) return Fail("could not be set up", result);
      std::copy(std::begin(key), std::end(key), key_);
      reset = true;
      REXLOG_INFO("[native_x_renderer] frame generation: NVIDIA DLSS, the view {}x{}, the picture {}x{}", depth.Width,
                  depth.Height, picture.Width, picture.Height);
    }
    NVSDK_NGX_Resource_VK current_image = Image(current, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK depth_image = Image(view.depth, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK motion_image = Image(view.motion, TEXTURE_VIEW_SHADER_RESOURCE);
    NVSDK_NGX_Resource_VK output_image = Image(output, TEXTURE_VIEW_UNORDERED_ACCESS);
    NVSDK_NGX_Resource_VK hudless_image{};
    NVSDK_NGX_VK_DLSSG_Eval_Params eval{};
    eval.pBackbuffer = &current_image;
    eval.pDepth = &depth_image;
    eval.pMVecs = &motion_image;
    eval.pOutputInterpFrame = &output_image;
    if (hudless) {
      hudless_image = Image(hudless, TEXTURE_VIEW_SHADER_RESOURCE);
      eval.pHudless = &hudless_image;
    }
    NVSDK_NGX_DLSSG_Opt_Eval_Params options{};
    // The camera: rows for a row vector, depth 0 at the near plane. Its place in the world is not known, and is not
    // needed: the reprojection has its motion.
    const float n = view.camera_near, f = std::max(view.camera_far, view.camera_near * 2.0f);
    const float aspect = float(area[2]) / float(std::max(area[3], 1));
    const float y = 1.0f / std::tan(view.fov_y * 0.5f), x = y / aspect, a = f / (f - n), b = -n * a;
    options.cameraViewToClip[0][0] = x;
    options.cameraViewToClip[1][1] = y;
    options.cameraViewToClip[2][2] = a;
    options.cameraViewToClip[2][3] = 1.0f;
    options.cameraViewToClip[3][2] = b;
    options.clipToCameraView[0][0] = 1.0f / x;
    options.clipToCameraView[1][1] = 1.0f / y;
    options.clipToCameraView[2][3] = 1.0f / b;
    options.clipToCameraView[3][2] = 1.0f;
    options.clipToCameraView[3][3] = -a / b;
    Mat4d forward, backward;
    for (int i = 0; i < 16; ++i) forward[i] = view.reprojection[i];
    if (!Mat4dInvert(forward, backward)) backward = forward;
    for (int i = 0; i < 16; ++i) {
      options.clipToLensClip[i / 4][i % 4] = i % 5 == 0 ? 1.0f : 0.0f;
      options.clipToPrevClip[i / 4][i % 4] = float(forward[i]);
      options.prevClipToClip[i / 4][i % 4] = float(backward[i]);
    }
    options.jitterOffset[0] = view.jitter_x;
    options.jitterOffset[1] = view.jitter_y;
    options.mvecScale[0] = 1.0f / float(depth.Width);
    options.mvecScale[1] = 1.0f / float(depth.Height);
    options.cameraUp[1] = options.cameraRight[0] = options.cameraFwd[2] = 1.0f;
    options.cameraNear = n;
    options.cameraFar = f;
    options.cameraFOV = view.fov_y;
    options.cameraAspectRatio = aspect;
    options.cameraMotionIncluded = true;
    options.reset = reset;
    options.motionVectorsInvalidValue = std::numeric_limits<float>::max();
    options.backbufferSubrectBase = options.hudLessSubrectBase = options.outputInterpSubrectBase = {
        uint32_t(area[0]), uint32_t(area[1])};
    options.backbufferSubrectSize = options.hudLessSubrectSize = options.outputInterpSubrectSize = {
        uint32_t(area[2]), uint32_t(area[3])};
    options.depthSubrectSize = options.mvecsSubrectSize = {depth.Width, depth.Height};
    result = NGX_VK_EVALUATE_DLSSG(context_vk->GetVkCommandBuffer(), feature_, parameters_, &eval, &options);
    context->InvalidateState();  // it recorded its own pipelines and bindings
    if (NVSDK_NGX_FAILED(result)) return Fail("failed", result);
    return true;
  }

 private:
  bool Fail(const char* what, NVSDK_NGX_Result result) {
    REXLOG_ERROR("[native_x_renderer] DLSS Frame Generation {} (NGX result {:08X}): off", what, uint32_t(result));
    failed_ = true;
    return false;
  }

  IRenderDevice* device_ = nullptr;
  // They go with the process, as the device may be gone first.
  NVSDK_NGX_Parameter* parameters_ = nullptr;
  NVSDK_NGX_Handle* feature_ = nullptr;
  uint32_t key_[4] = {};
  bool failed_ = false;
};

}  // namespace

std::unique_ptr<UpscaleProvider> CreateDlss() { return std::make_unique<Dlss>(); }
std::unique_ptr<DlssGeneration> CreateDlssGeneration() { return std::make_unique<DlssG>(); }
#else
std::unique_ptr<DlssGeneration> CreateDlssGeneration() { return nullptr; }
std::unique_ptr<UpscaleProvider> CreateDlss() { return nullptr; }
#endif

}  // namespace native_x_renderer
