// NativeXRenderer - see device.h.

#include "device.h"
#include "gpu_passes.h"

#include "queries.h"

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/ui/window.h>
#ifdef __linux__
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <rex/ui/surface_gnulinux.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_video.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "EngineFactoryVk.h"
#include "ThreadPool.hpp"
#include "CommandQueue.h"
#include "Fence.h"
#include "NativeWindow.h"
// DiligentCore's Vulkan interfaces take Vulkan's types from the includer (its functions are loaded by volk).
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan_core.h>
#include "RenderDeviceVk.h"
#include "SwapChainVk.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <dlfcn.h>
#endif

REXCVAR_DECLARE(std::string, native_x_renderer_antialiasing);
REXCVAR_DECLARE(std::string, native_x_renderer_frame_generation);
REXCVAR_DECLARE(std::string, native_x_renderer_frame_generation_by);
REXCVAR_DEFINE_INT32(native_x_renderer_own_page_mb, 4, "NativeXRenderer",
                     "Resources of video memory from this size, in MB, get a reservation of their own, of exactly their size: "
                     "it is given back whole when they go. 0: all share common pages (read when the renderer starts)");
REXCVAR_DEFINE_INT32(native_x_renderer_upload_reserve_mb, 64, "NativeXRenderer",
                     "Empty pages of memory the processor writes that are kept for the next uploads, in MB (read when the renderer starts)");
REXCVAR_DEFINE_INT32(native_x_renderer_dynamic_heap_mb, 96, "NativeXRenderer",
                     "Host memory for the constants of the frames in flight, in MB (read when the renderer starts)");
REXCVAR_DEFINE_BOOL(native_x_renderer_thread_priority, true, "NativeXRenderer",
                    "Windows: the renderer's thread runs above normal priority, and shader and pipeline compilation "
                    "below it (read at startup)");
REXCVAR_DEFINE_BOOL(native_x_renderer_validation, false, "NativeXRenderer",
                    "UFC3MONS diagnostic: DiligentCore and Vulkan validation (needs the Vulkan SDK's validation layer); "
                    "messages go to the log");
REXCVAR_DECLARE(int32_t, native_x_renderer_picture_turn);
REXCVAR_DEFINE_INT32(native_x_renderer_display_hz, 0, "NativeXRenderer",
                     "HydroThunderPORT: the Hz of the window's screen, told by the program: only its main thread may ask");
REXCVAR_DEFINE_STRING(native_x_renderer_present_mode, "", "NativeXRenderer",
                      "How frames reach the screen (D106, D107): empty = MAILBOX (no tearing, no wait for the "
                      "display), else IMMEDIATE (tearing); \"vsync\" = FIFO, each frame shown once, never torn; "
                      "\"mailbox\" = MAILBOX, else FIFO; \"immediate\" = IMMEDIATE (tearing, or a variable refresh "
                      "rate display following the game), else MAILBOX. FIFO where the driver offers none of them");

REXCVAR_DEFINE_BOOL(native_x_renderer_dynamic_rendering, true, "NativeXRenderer",
                    "Draw with Vulkan's dynamic rendering (VK_KHR_dynamic_rendering, core in 1.3) where the device has "
                    "it, without render pass objects (D130): a pipeline names its targets' formats only, the first "
                    "step to pipelines linked from parts. False: DiligentCore's render passes, as before. Read at "
                    "startup");

REXCVAR_DEFINE_STRING(native_x_renderer_pipeline_library, "auto", "NativeXRenderer",
                      "Game pipelines linked from parts (Vulkan's graphics pipeline libraries, D132): a draw whose "
                      "pipeline is new gets one linked from parts in microseconds, and the whole pipeline, compiled "
                      "behind it, replaces it. auto = on an NVIDIA GPU (an AMD one lost its device with it in King Kong "
                      "Recompiled), on, off. Needs dynamic rendering (D130) and the resource signature (D131). Read at "
                      "startup")
    .allowed({"auto", "on", "off"});

namespace native_x_renderer {

void SetThreadRole(bool background) {
#ifdef _WIN32
  if (REXCVAR_GET(native_x_renderer_thread_priority)) {
    SetThreadPriority(GetCurrentThread(), background ? THREAD_PRIORITY_BELOW_NORMAL : THREAD_PRIORITY_ABOVE_NORMAL);
  }
#else
  if (background && REXCVAR_GET(native_x_renderer_thread_priority)) setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
}

using namespace Diligent;

void* VulkanFunction(const char* name) {
#ifdef _WIN32
  static const HMODULE loader = LoadLibraryW(L"vulkan-1.dll");
  return loader ? reinterpret_cast<void*>(GetProcAddress(loader, name)) : nullptr;
#elif defined(__linux__)
  static void* const loader = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
  return loader ? dlsym(loader, name) : nullptr;
#else
  (void)name;
  return nullptr;
#endif
}

namespace {

// DiligentCore's messages, in the game's log.
void DILIGENT_CALL_TYPE OnDiligentMessage(DEBUG_MESSAGE_SEVERITY severity, const Char* message, const Char* function,
                                          const Char* file, int line) {
  (void)file, (void)line;
  const char* text = message ? message : "";
  const char* where = function ? function : "";
  if (severity != DEBUG_MESSAGE_SEVERITY_INFO) {
    // UFC3MONS: validation repeats the same message every draw: each one (by its first 160 characters) 4 times.
    static std::mutex mutex;
    static std::unordered_map<std::string, uint32_t> seen;
    std::lock_guard lock(mutex);
    if (seen[std::string(text, std::min<size_t>(std::strlen(text), 160))]++ >= 4) return;
  }
  switch (severity) {
    case DEBUG_MESSAGE_SEVERITY_INFO:
      REXLOG_INFO("[native_x_renderer] DiligentCore: {}", text);
      break;
    case DEBUG_MESSAGE_SEVERITY_WARNING:
      REXLOG_WARN("[native_x_renderer] DiligentCore: {} ({})", text, where);
      break;
    default:
      REXLOG_ERROR("[native_x_renderer] DiligentCore: {} ({})", text, where);
      break;
  }
}

}  // namespace

namespace {

// The GPU Vulkan picks, asked through the Vulkan loader before DiligentCore creates its device (an extension or a feature
// it does not have would fail the device).
struct GpuQuery {
  VkPhysicalDeviceProperties properties{};
  VkPhysicalDeviceFeatures core_features{};
  std::vector<std::string> extensions;
  std::function<void(void*)> features;         // fills a chain of feature structures
  std::function<void(void*)> more_properties;  // fills a chain of property structures
  bool Has(const char* extension) const {
    return std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
  }
};

// Whether `accept` takes one of the GPUs (the discrete ones, where there are several); `reason` says why not.
bool FindGpu(std::string& reason, const std::function<bool(const GpuQuery&, std::string&)>& accept,
             bool require_all = false) {
  const auto get = VulkanFunction;
  auto create_instance = reinterpret_cast<PFN_vkCreateInstance>(get("vkCreateInstance"));
  auto destroy_instance = reinterpret_cast<PFN_vkDestroyInstance>(get("vkDestroyInstance"));
  auto enumerate_devices = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(get("vkEnumeratePhysicalDevices"));
  auto properties = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(get("vkGetPhysicalDeviceProperties"));
  auto properties2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(get("vkGetPhysicalDeviceProperties2"));
  auto features2 = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures2>(get("vkGetPhysicalDeviceFeatures2"));
  auto extensions = reinterpret_cast<PFN_vkEnumerateDeviceExtensionProperties>(get("vkEnumerateDeviceExtensionProperties"));
  if (!create_instance || !destroy_instance || !enumerate_devices || !properties || !properties2 || !features2 ||
      !extensions) {
    reason = "an old Vulkan loader";
    return false;
  }
  VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  application.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &application;
  VkInstance instance = VK_NULL_HANDLE;
  if (create_instance(&info, nullptr, &instance) != VK_SUCCESS) {
    reason = "no Vulkan 1.3 instance";
    return false;
  }
  bool found = false;
  reason = "no GPU";
  uint32_t count = 0;
  enumerate_devices(instance, &count, nullptr);
  std::vector<VkPhysicalDevice> devices(count);
  if (count) enumerate_devices(instance, &count, devices.data());
  for (VkPhysicalDevice device : devices) {
    GpuQuery gpu;
    properties(device, &gpu.properties);
    if (!require_all && gpu.properties.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU && devices.size() > 1) {
      continue;
    }
    if (!require_all && gpu.properties.apiVersion < VK_API_VERSION_1_3) {
      reason = "Vulkan 1.3 missing";
      continue;
    }
    uint32_t extension_count = 0;
    extensions(device, nullptr, &extension_count, nullptr);
    std::vector<VkExtensionProperties> list(extension_count);
    if (extension_count) extensions(device, nullptr, &extension_count, list.data());
    for (const VkExtensionProperties& e : list) gpu.extensions.emplace_back(e.extensionName);
    if (require_all) {
      VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
      features2(device, &all);
      gpu.core_features = all.features;
    }
    gpu.features = [&](void* chain) {
      VkPhysicalDeviceFeatures2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, chain};
      features2(device, &all);
    };
    gpu.more_properties = [&](void* chain) {
      VkPhysicalDeviceProperties2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, chain};
      properties2(device, &all);
    };
    const bool accepted = accept(gpu, reason);
    found |= accepted;
    if (!require_all && accepted) break;
    if (require_all && !accepted) {
      found = false;
      break;
    }
  }
  destroy_instance(instance, nullptr);
  return found;
}

// Graphics pipeline libraries with fast linking (D132), on an NVIDIA GPU when `nvidia_only`.
bool PipelineLibrarySupported(bool nvidia_only, std::string& reason) {
  return FindGpu(reason, [&](const GpuQuery& gpu, std::string& why) {
    if (nvidia_only && gpu.properties.vendorID != 0x10DE) {
      why = "no NVIDIA GPU";
      return false;
    }
    if (!gpu.Has(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME) || !gpu.Has(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME)) {
      why = "the driver has no graphics pipeline libraries";
      return false;
    }
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
    gpu.features(&f);
    VkPhysicalDeviceGraphicsPipelineLibraryPropertiesEXT p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_PROPERTIES_EXT};
    gpu.more_properties(&p);
    if (!f.graphicsPipelineLibrary || !p.graphicsPipelineLibraryFastLinking) {
      why = "the driver's graphics pipeline libraries have no fast linking";
      return false;
    }
    return true;
  });
}

// Whether an upscaler's library is beside the program (or in the managed ngx folder for NVIDIA DLSS).
bool HasLibrary(const char* name) {
#ifdef _WIN32
  std::error_code error;
  if (std::strncmp(name, "nvngx_", 6) == 0) {
    if (const wchar_t* rl = _wgetenv(L"RECOMPLAUNCHER_DATA"); rl && *rl &&
        std::filesystem::is_regular_file(std::filesystem::path(rl) / "ngx" / name, error))
      return true;
    if (const wchar_t* sr = _wgetenv(L"HT_SETTINGS_ROOT"); sr && *sr &&
        std::filesystem::is_regular_file(std::filesystem::path(sr) / "ngx" / name, error))
      return true;
    if (const wchar_t* ad = _wgetenv(L"APPDATA"); ad && *ad &&
        std::filesystem::is_regular_file(std::filesystem::path(ad) / "HydroThunderRecompiled" / "ngx" / name, error))
      return true;
    if (std::filesystem::is_regular_file(rex::filesystem::GetExecutableFolder() / "ngx" / name, error))
      return true;
  }
  return std::filesystem::is_regular_file(rex::filesystem::GetExecutableFolder() / name, error);
#else
  return false;
#endif
}

// What DLSS and XeSS need from the device beyond what DiligentCore enables; one chain each.
struct UpscalerFeatures {
  // DLSS (DiligentCore enables its extensions but this one).
  VkPhysicalDeviceBufferDeviceAddressFeatures address{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_BUFFER_DEVICE_ADDRESS_FEATURES};
  // XeSS (xessVKGetRequiredDeviceFeatures; 8-bit integers are asked for as a DiligentCore feature).
  VkPhysicalDeviceScalarBlockLayoutFeatures scalar{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SCALAR_BLOCK_LAYOUT_FEATURES};
  VkPhysicalDeviceShaderIntegerDotProductFeatures dot{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_FEATURES};
  VkPhysicalDeviceMutableDescriptorTypeFeaturesEXT descriptor{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MUTABLE_DESCRIPTOR_TYPE_FEATURES_EXT};

  // The chain and the extension for the mode, when the GPU has them all.
  // `generation`: DLSS Frame Generation, which needs DLSS's whatever the mode.
  void* Prepare(const std::string& mode, bool generation, const char*& extension, std::string& reason) {
    const bool xess = mode.rfind("xess", 0) == 0;
    if (!xess && !generation && mode != "dlaa" && mode.rfind("dlss", 0) != 0) return nullptr;
    extension = xess ? VK_EXT_MUTABLE_DESCRIPTOR_TYPE_EXTENSION_NAME : VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME;
    void* chain = xess ? static_cast<void*>(&scalar) : &address;
    scalar.pNext = &dot;
    dot.pNext = &descriptor;
    if (xess && generation) descriptor.pNext = &address;
    const bool supported = FindGpu(reason, [&](const GpuQuery& gpu, std::string& why) {
      if (gpu.Has(extension)) gpu.features(chain);
      why = "the graphics card or its driver lacks a feature it needs";
      return xess ? scalar.scalarBlockLayout && dot.shaderIntegerDotProduct && descriptor.mutableDescriptorType
                  : bool(address.bufferDeviceAddress);
    });
    address.bufferDeviceAddressCaptureReplay = address.bufferDeviceAddressMultiDevice = VK_FALSE;
    return supported ? chain : nullptr;
  }
};

}  // namespace

std::array<uint32_t, 5> Device::PipelineLibraryStats() const {
  std::array<uint32_t, 5> counts{};
  RefCntAutoPtr<IRenderDeviceVk> vk(device_, IID_RenderDeviceVk);
  if (vk) vk->GetPipelineLibraryStats(counts.data());
  return counts;
}

bool Device::Create(rex::ui::Window* game_window, uint32_t compile_threads) {
  IEngineFactoryVk* factory = GetEngineFactoryVk();
  if (!factory) {
    REXLOG_ERROR("[native_x_renderer] no DiligentCore Vulkan factory");
    return false;
  }
  factory->SetMessageCallback(OnDiligentMessage);

  EngineVkCreateInfo create_info;
  create_info.EnableValidation = REXCVAR_GET(native_x_renderer_validation);
  // What guest draws need: independent blending per render target, depth clamp (PA_CL_CLIP_CNTL
  // clip_disable), wireframe (polygon modes), BC textures. Optional ones are used when present.
  create_info.Features.IndependentBlend = DEVICE_FEATURE_STATE_ENABLED;
  // UFC3MONS: memory export from pixel shaders (the translated shaders write the guest memory buffer).
  create_info.Features.PixelUAVWritesAndAtomics = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.DepthClamp = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.DepthBiasClamp = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.WireframeFill = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.TextureCompressionBC = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.OcclusionQueries = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.QueryPoolSizes[QUERY_TYPE_OCCLUSION] = OcclusionQueries::kPoolSize;  // the guest's (D62)
  create_info.QueryPoolSizes[QUERY_TYPE_DURATION] += 2 * gpu_passes::QueryCount();
  create_info.QueryPoolSizes[QUERY_TYPE_PIPELINE_STATISTICS] = gpu_passes::QueryCount();
  if (gpu_passes::QueryCount()) create_info.Features.PipelineStatisticsQueries = DEVICE_FEATURE_STATE_OPTIONAL;
  create_info.Features.DurationQueries = DEVICE_FEATURE_STATE_OPTIONAL;  // GPU time per frame, for the log
  create_info.Features.SparseResources = DEVICE_FEATURE_STATE_OPTIONAL;  // UFC3MONS: the guest memory buffer
  create_info.Features.NativeFence = DEVICE_FEATURE_STATE_OPTIONAL;  // its binds, waited for by the GPU
  // Pipelines compile in DiligentCore's thread pool (D28). A few threads: new pipelines come in bursts
  // (a level, a new effect), and the game's own threads need the CPU.
  create_info.Features.AsyncShaderCompilation = DEVICE_FEATURE_STATE_OPTIONAL;
  // The temporal upscaler's needs, only with its mode: FSR 3.1 picks 16-bit shaders where the GPU has them (D116).
  const std::string& antialiasing = REXCVAR_GET(native_x_renderer_antialiasing);
  // They are asked for whatever the choice is now: it can change while the game runs.
  {
    create_info.Features.ShaderFloat16 = DEVICE_FEATURE_STATE_OPTIONAL;
    // This Diligent build enables shaderInt16 with its 16-bit buffer feature.
    // Check every adapter because Diligent chooses the device later.
    std::string reason;
    if (FindGpu(reason, [](const GpuQuery& gpu, std::string&) { return bool(gpu.core_features.shaderInt16); }, true)) {
      create_info.Features.ResourceBuffer16BitAccess = DEVICE_FEATURE_STATE_OPTIONAL;
    }
  }
  if (antialiasing.rfind("xess", 0) == 0 || HasLibrary("libxess.dll")) create_info.Features.ShaderInt8 = DEVICE_FEATURE_STATE_OPTIONAL;
  ThreadPoolCreateInfo pool_info;
  pool_info.NumThreads = compile_threads ? compile_threads : std::clamp(std::thread::hardware_concurrency() / 2, 4u, 8u);
  pool_info.OnThreadStarted = [](Uint32) { SetThreadRole(true); };
  const RefCntAutoPtr<IThreadPool> compile_pool = CreateThreadPool(pool_info);
  create_info.pAsyncShaderCompilationThreadPool = compile_pool;
  // D130: no render pass or framebuffer objects; DiligentCore begins and ends rendering itself (vkCmdBeginRendering).
  if (REXCVAR_GET(native_x_renderer_dynamic_rendering)) {
    create_info.FeaturesVk.DynamicRendering = DEVICE_FEATURE_STATE_OPTIONAL;
  }
  // D132: the two extensions and the feature, asked for only where the GPU has them (DiligentCore fails a device whose
  // extension is missing).
  std::vector<const char*> extensions;
  VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT library_features{
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
  library_features.graphicsPipelineLibrary = VK_TRUE;
  const std::string& library_mode = REXCVAR_GET(native_x_renderer_pipeline_library);
  std::string library_reason = "native_x_renderer_pipeline_library off";
  bool library = false;
  if (library_mode != "off") {
    if (!REXCVAR_GET(native_x_renderer_dynamic_rendering)) {
      library_reason = "dynamic rendering off (D130)";
    } else {
      library = PipelineLibrarySupported(library_mode == "auto", library_reason);
    }
  }
  if (library) {
    extensions = {VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME};
    create_info.pDeviceExtensionFeatures = &library_features;
  }
  UpscalerFeatures upscaler_features;
  const bool dlss_generation = (REXCVAR_GET(native_x_renderer_frame_generation) != "off" &&
                                REXCVAR_GET(native_x_renderer_frame_generation_by) == "dlss") ||
                               HasLibrary("nvngx_dlss.dll");
  const char* upscaler_extension = nullptr;
  std::string upscaler_reason;
  // XeSS's and DLSS's together where the GPU has both; else those of the choice of now.
  bool with_xess = antialiasing.rfind("xess", 0) == 0;
  void* chain = nullptr;
  if (!with_xess && HasLibrary("libxess.dll")) {
    chain = upscaler_features.Prepare("xess", dlss_generation, upscaler_extension, upscaler_reason);
    with_xess = chain != nullptr;
  }
  if (!chain) chain = upscaler_features.Prepare(antialiasing, dlss_generation, upscaler_extension, upscaler_reason);
  if (chain) {
    extensions.push_back(upscaler_extension);
    if (dlss_generation && with_xess) {
      extensions.push_back(VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME);
    }
    if (library) {
      library_features.pNext = chain;
    } else {
      create_info.pDeviceExtensionFeatures = chain;
    }
  } else if (upscaler_extension) {
    REXLOG_WARN("[native_x_renderer] antialiasing {}: {}", antialiasing, upscaler_reason);
  }
  create_info.DeviceExtensionCount = uint32_t(extensions.size());
  create_info.ppDeviceExtensionNames = extensions.data();
  // Every draw maps its constant buffers from the dynamic heap (system, bool/loop and fetch constants:
  // 1.4 KB, plus the float constants its shaders use), with several frames in flight.
  create_info.DynamicHeapSize = uint32_t(std::clamp(REXCVAR_GET(native_x_renderer_dynamic_heap_mb), 32, 512)) << 20;
  create_info.DynamicHeapPageSize = 1 << 20;
  create_info.DeviceLocalMemoryOwnPageMinSize = uint32_t(std::clamp(REXCVAR_GET(native_x_renderer_own_page_mb), 0, 1024)) << 20;
  create_info.HostVisibleMemoryReserveSize = uint32_t(std::clamp(REXCVAR_GET(native_x_renderer_upload_reserve_mb), 0, 256)) << 20;
  IDeviceContext* contexts[1] = {};
  factory->CreateDeviceAndContextsVk(create_info, &device_, contexts);
  context_.Attach(contexts[0]);
  if (!device_ || !context_) {
    REXLOG_ERROR("[native_x_renderer] could not create the Vulkan device");
    return false;
  }

  FenceDesc fence_desc;
  fence_desc.Name = "NativeXRenderer frames";
  fence_desc.Type = FENCE_TYPE_CPU_WAIT_ONLY;
  device_->CreateFence(fence_desc, &frame_fence_);
  if (!frame_fence_) {
    REXLOG_ERROR("[native_x_renderer] could not create the frame fence");
    return false;
  }

  {
    RefCntAutoPtr<IRenderDeviceVk> vk(device_, IID_RenderDeviceVk);
    DeviceFeaturesVk features_vk;
    if (vk) vk->GetDeviceFeaturesVk(features_vk);
    dynamic_rendering_ = features_vk.DynamicRendering == DEVICE_FEATURE_STATE_ENABLED;
    pipeline_library_ = library && dynamic_rendering_;
    if (library && !dynamic_rendering_) library_reason = "the device has no dynamic rendering (D130)";
    REXLOG_INFO("[native_x_renderer] game pipelines linked from parts (graphics pipeline libraries, D132): {}",
                pipeline_library_ ? std::string("on") : "off: " + library_reason);
    REXLOG_INFO("[native_x_renderer] drawing with {} (D130)",
                dynamic_rendering_ ? "dynamic rendering"
                : REXCVAR_GET(native_x_renderer_dynamic_rendering) ? "render passes: the device has no dynamic rendering"
                                                                   : "render passes (native_x_renderer_dynamic_rendering off)");
    // D134: the draws' viewports are kept within it (draw.cpp).
    auto get_properties =
        reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(VulkanFunction("vkGetPhysicalDeviceProperties"));
    if (vk && get_properties) {
      VkPhysicalDeviceProperties properties{};
      get_properties(vk->GetVkPhysicalDevice(), &properties);
      for (int i = 0; i < 2; ++i) {
        if (properties.limits.maxViewportDimensions[i] >= 4096) {  // Vulkan's required minimum
          max_viewport_[i] = properties.limits.maxViewportDimensions[i];
        }
      }
    }
    REXLOG_INFO("[native_x_renderer] viewports up to {}x{} host pixels (D134)", max_viewport_[0], max_viewport_[1]);
  }
  if (!game_window) {
    REXLOG_INFO("[native_x_renderer] Vulkan device on {}, without a window", device_->GetAdapterInfo().Description);
    return true;
  }

  SwapChainDesc swap_chain_desc;
  // The guest's front buffer is 8-bit RGBA, already gamma-corrected by the game: no sRGB conversion
  // on the way out.
  swap_chain_desc.ColorBufferFormat = TEX_FORMAT_RGBA8_UNORM;
  swap_chain_desc.DepthBufferFormat = TEX_FORMAT_UNKNOWN;
  swap_chain_desc.BufferCount = 3;
#ifdef _WIN32
  window_ = game_window->GetNativeWindowHandle();
  if (!window_) return false;
  Win32NativeWindow window{static_cast<HWND>(window_)};
#elif defined(__linux__)
  using rex::ui::Surface;
  surface_ = game_window->CreatePresentationSurface(Surface::kTypeFlag_WaylandSurface | Surface::kTypeFlag_XcbWindow);
  if (!surface_) {
    REXLOG_ERROR("[native_x_renderer] could not get an XCB or Wayland surface from the game window");
    return false;
  }
  // Wayland can report an undefined Vulkan surface extent. Use the actual SDL window size.
  if (!surface_->GetSize(swap_chain_desc.Width, swap_chain_desc.Height)) {
    REXLOG_ERROR("[native_x_renderer] the game window has no drawable area");
    return false;
  }
  NativeWindow window{};
  if (surface_->GetType() == Surface::kTypeIndex_WaylandSurface) {
    const auto& surface = static_cast<const rex::ui::WaylandSurface&>(*surface_);
    window.pDisplay = surface.display();
    window.pWaylandSurface = surface.surface();
  } else {
    const auto& surface = static_cast<const rex::ui::XcbWindowSurface&>(*surface_);
    window.WindowId = surface.window();
    window.pXCBConnection = surface.connection();
  }
#else
  NativeWindow window{};
#endif
  factory->CreateSwapChainVk(device_, context_, swap_chain_desc, window, &swap_chain_);
  if (!swap_chain_) {
    REXLOG_ERROR("[native_x_renderer] could not create the swap chain on the game window");
    return false;
  }

  const auto& adapter = device_->GetAdapterInfo();
  const auto& desc = swap_chain_->GetDesc();
  REXLOG_INFO("[native_x_renderer] Vulkan device on {}; swap chain {}x{}", adapter.Description, desc.Width,
              desc.Height);
  return true;
}

static VkPhysicalDeviceFeatures DeviceFeaturesOf(IRenderDevice* device) {
  RefCntAutoPtr<IRenderDeviceVk> vk(device, IID_RenderDeviceVk);
  auto get_features = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(VulkanFunction("vkGetPhysicalDeviceFeatures"));
  VkPhysicalDeviceFeatures features{};
  if (vk && get_features) get_features(vk->GetVkPhysicalDevice(), &features);
  return features;
}

bool SampleRateShadingEnabled(IRenderDevice* device) { return DeviceFeaturesOf(device).sampleRateShading == VK_TRUE; }

bool ClipDistanceEnabled(IRenderDevice* device) { return DeviceFeaturesOf(device).shaderClipDistance == VK_TRUE; }

std::string Device::DriverIdentity() const {
  RefCntAutoPtr<IRenderDeviceVk> vk(device_, IID_RenderDeviceVk);
  auto get_properties =
      reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(VulkanFunction("vkGetPhysicalDeviceProperties"));
  if (!vk || !get_properties) return {};
  VkPhysicalDeviceProperties properties{};
  get_properties(vk->GetVkPhysicalDevice(), &properties);
  char text[96];
  int length = std::snprintf(text, sizeof(text), "%04x %04x %08x ", properties.vendorID, properties.deviceID,
                             properties.driverVersion);
  std::string identity(text, size_t(std::max(length, 0)));
  for (uint8_t b : properties.pipelineCacheUUID) {
    std::snprintf(text, sizeof(text), "%02x", b);
    identity += text;
  }
  return identity;
}

bool Device::NvidiaDriver() const {
  RefCntAutoPtr<IRenderDeviceVk> vk(device_, IID_RenderDeviceVk);
  auto get_properties =
      reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(VulkanFunction("vkGetPhysicalDeviceProperties2"));
  if (!vk || !get_properties) return false;
  VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
  VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
  get_properties(vk->GetVkPhysicalDevice(), &properties);
  return driver.driverID == VK_DRIVER_ID_NVIDIA_PROPRIETARY;
}

uint32_t Device::RefreshRate() const {
#ifdef _WIN32
  MONITORINFOEXW monitor{};
  monitor.cbSize = sizeof(monitor);
  DEVMODEW mode{};
  mode.dmSize = sizeof(mode);
  if (GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(window_), MONITOR_DEFAULTTONEAREST), &monitor) &&
      EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode)) {
    return mode.dmDisplayFrequency;
  }
#elif defined(__linux__)
  // Use the SDL window backing this swap chain, including secondary monitors.
  // An unknown refresh must leave synchronized generation off.
  if (!surface_) return 0;
  if (!SDL_IsMainThread()) return uint32_t(std::max(REXCVAR_GET(native_x_renderer_display_hz), 0));  // after a change
  int count = 0;
  SDL_Window** windows = SDL_GetWindows(&count);
  if (!windows) return 0;
  uint32_t hz = 0;
  for (int i = 0; i < count; ++i) {
    const SDL_PropertiesID props = SDL_GetWindowProperties(windows[i]);
    if (!props) continue;
    if (surface_->GetType() == rex::ui::Surface::kTypeIndex_WaylandSurface) {
      const auto& wayland = static_cast<const rex::ui::WaylandSurface&>(*surface_);
      if (SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr) != wayland.surface())
        continue;
    } else if (surface_->GetType() == rex::ui::Surface::kTypeIndex_XcbWindow) {
      const auto& xcb = static_cast<const rex::ui::XcbWindowSurface&>(*surface_);
      if (SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0) != xcb.window()) continue;
    } else {
      break;
    }
    const SDL_DisplayID display = SDL_GetDisplayForWindow(windows[i]);
    const SDL_DisplayMode* mode = display ? SDL_GetCurrentDisplayMode(display) : nullptr;
    if (mode && mode->refresh_rate >= 1.0f && mode->refresh_rate <= 10000.0f)
      hz = static_cast<uint32_t>(mode->refresh_rate + 0.5f);
    break;
  }
  SDL_free(windows);
  return hz;
#endif
  return 0;
}

bool Device::UpdateSize() {
#ifdef _WIN32
  RECT rect{};
  if (!GetClientRect(static_cast<HWND>(window_), &rect)) return false;
  uint32_t width = uint32_t(rect.right - rect.left), height = uint32_t(rect.bottom - rect.top);
#elif defined(__linux__)
  uint32_t width, height;
  if (!surface_ || !surface_->GetSize(width, height)) return false;
#else
  uint32_t width = swap_chain_->GetDesc().Width, height = swap_chain_->GetDesc().Height;
#endif
  if (!width || !height) return false;
  const auto& desc = swap_chain_->GetDesc();
  if (desc.Width != width || desc.Height != height) swap_chain_->Resize(width, height);
  return true;
}

Device::FenceState Device::GetFenceState() {
  FenceState state{frame_, frame_fence_->GetCompletedValue(), 0, 0};
  if (ICommandQueue* queue = context_->LockCommandQueue()) {
    state.queue_next = queue->GetNextFenceValue();
    state.queue_completed = queue->GetCompletedFenceValue();
    context_->UnlockCommandQueue();
  }
  return state;
}

void Device::ApplyPresentMode() {
  // Read when the program says so: it may be writing it on another thread.
  const int32_t turn = REXCVAR_GET(native_x_renderer_picture_turn);
  if (present_mode_applied_ && (turn == present_turn_ || turn == -1)) return;
  if (turn != -1) present_turn_ = turn;
  const std::string& mode = force_vsync_ ? std::string("vsync") : REXCVAR_GET(native_x_renderer_present_mode);
  if (present_mode_applied_ && mode == present_mode_) return;
  present_mode_applied_ = true;
  present_mode_ = mode;
  RefCntAutoPtr<ISwapChainVk> swap_chain_vk(swap_chain_, IID_SwapChainVk);
  if (!swap_chain_vk) return;
  // D107: V-Sync is FIFO, which every driver offers. NVIDIA's MAILBOX queued three frames whenever the game ran at the
  // display's rate (16-19 ms from present to display at 160 Hz, FIFO 5.8 ms).
  static constexpr VkPresentModeKHR kVsync[] = {VK_PRESENT_MODE_FIFO_KHR};
  static constexpr VkPresentModeKHR kMailbox[] = {VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_FIFO_KHR};
  static constexpr VkPresentModeKHR kImmediate[] = {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR,
                                                    VK_PRESENT_MODE_FIFO_KHR};
  if (mode == "vsync") {
    swap_chain_vk->SetPresentModes(kVsync, Uint32(std::size(kVsync)));
  } else if (mode == "mailbox") {
    swap_chain_vk->SetPresentModes(kMailbox, Uint32(std::size(kMailbox)));
  } else if (mode == "immediate") {
    swap_chain_vk->SetPresentModes(kImmediate, Uint32(std::size(kImmediate)));
  } else {
    if (!mode.empty()) {
      REXLOG_WARN("[native_x_renderer] native_x_renderer_present_mode \"{}\" is not one: the default", mode);
    }
    swap_chain_vk->SetPresentModes(nullptr, 0);
  }
  REXLOG_INFO("[native_x_renderer] present mode: {}", mode == "vsync"       ? "vsync (FIFO)"
                                                      : mode == "mailbox"   ? "mailbox (MAILBOX, else FIFO)"
                                                      : mode == "immediate" ? "immediate (IMMEDIATE, else MAILBOX)"
                                                                            : "default (MAILBOX, else IMMEDIATE)");
}

double Device::Present() {
  ApplyPresentMode();
  context_->EnqueueSignal(frame_fence_, ++frame_);
  swap_chain_->Present(0);
  return WaitForFramesInFlight();
}

double Device::FinishHiddenFrame() {
  context_->EnqueueSignal(frame_fence_, ++frame_);
  context_->Flush();
  context_->FinishFrame();
  device_->ReleaseStaleResources();
  return WaitForFramesInFlight();
}

double Device::WaitForFramesInFlight() {
  if (frame_ <= kMaxFramesInFlight) return 0.0;
  auto start = std::chrono::steady_clock::now();
  frame_fence_->Wait(frame_ - kMaxFramesInFlight);
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

}  // namespace native_x_renderer
