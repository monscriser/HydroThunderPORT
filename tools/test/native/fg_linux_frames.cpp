// Headless Linux smoke test: use the same Vulkan backend and context type as Hydro.
#include <cstdio>
#include <dlfcn.h>
#include <string>
#include <vector>
#include "ffx_framegeneration.h"
#include "vk/ffx_api_vk.h"

static PFN_vkVoidFunction VKAPI_CALL lookup(VkDevice device, const char* name) {
  if (auto fn = vkGetDeviceProcAddr(device, name)) return fn;
  std::string core(name);
  if (!core.ends_with("KHR") && !core.ends_with("EXT")) return nullptr;
  core.resize(core.size() - 3);
  return vkGetDeviceProcAddr(device, core.c_str());
}

// A textured strip travels four pixels to the right per real frame.
// A generated image should be closer to the two-pixel midpoint than either endpoint.
static bool check_frames(VkPhysicalDevice gpu, VkDevice dev, uint32_t family, void* lib, ffxContext ctx) {
  constexpr uint32_t w = 800, h = 450, bytes = w * h * 4;
  auto dispatch = reinterpret_cast<PfnFfxDispatch>(dlsym(lib, "ffxDispatch"));
  auto configure = reinterpret_cast<PfnFfxConfigure>(dlsym(lib, "ffxConfigure"));
  if (!dispatch || !configure) return false;
  VkQueue queue{};
  vkGetDeviceQueue(dev, family, 0, &queue);
  VkCommandPoolCreateInfo pool_info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
  pool_info.queueFamilyIndex = family;
  pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VkCommandPool pool{};
  if (vkCreateCommandPool(dev, &pool_info, nullptr, &pool)) return false;
  VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
  ai.commandPool = pool;
  ai.commandBufferCount = 1;
  VkCommandBuffer cmd{};
  if (vkAllocateCommandBuffers(dev, &ai, &cmd)) return false;
  VkPhysicalDeviceMemoryProperties props{};
  vkGetPhysicalDeviceMemoryProperties(gpu, &props);
  auto allocate = [&](VkMemoryRequirements r, VkMemoryPropertyFlags flags) {
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.allocationSize = r.size;
    VkDeviceMemory mem{};
    for (uint32_t j = 0; j < props.memoryTypeCount; ++j) {
      if ((r.memoryTypeBits & (1u << j)) && (props.memoryTypes[j].propertyFlags & flags) == flags) {
        alloc.memoryTypeIndex = j;
        if (!vkAllocateMemory(dev, &alloc, nullptr, &mem)) return mem;
      }
    }
    return mem;
  };
  VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
  bi.size = 2 * bytes;
  bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  VkBuffer buf{};
  if (vkCreateBuffer(dev, &bi, nullptr, &buf)) return false;
  VkMemoryRequirements req{};
  vkGetBufferMemoryRequirements(dev, buf, &req);
  auto host = allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
  if (!host || vkBindBufferMemory(dev, buf, host, 0)) return false;
  void* mapped{};
  if (vkMapMemory(dev, host, 0, bi.size, 0, &mapped)) return false;
  auto pixels = static_cast<unsigned char*>(mapped);
  VkImage images[4]{};
  VkDeviceMemory memory[4]{};
  FfxApiResource resources[4]{};
  VkFormat formats[] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R32_SFLOAT, VK_FORMAT_R16G16_SFLOAT,
                        VK_FORMAT_R8G8B8A8_UNORM};
  VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  for (int j = 0; j < 4; ++j) {
    VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    info.imageType = VK_IMAGE_TYPE_2D;
    info.format = formats[j];
    info.extent = {w, h, 1};
    info.mipLevels = info.arrayLayers = 1;
    info.samples = VK_SAMPLE_COUNT_1_BIT;
    info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                 VK_IMAGE_USAGE_SAMPLED_BIT | (j == 3 ? VK_IMAGE_USAGE_STORAGE_BIT : 0);
    if (vkCreateImage(dev, &info, nullptr, &images[j])) return false;
    vkGetImageMemoryRequirements(dev, images[j], &req);
    memory[j] = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (!memory[j] || vkBindImageMemory(dev, images[j], memory[j], 0)) return false;
    auto desc = ffxApiGetImageResourceDescriptionVK(images[j], info, 0);
    resources[j] = ffxApiGetResourceVK(images[j], desc,
        j == 3 ? FFX_API_RESOURCE_STATE_UNORDERED_ACCESS : FFX_API_RESOURCE_STATE_COMPUTE_READ);
  }
  auto barrier = [&](int j, VkImageLayout before, VkImageLayout after) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = before == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_MEMORY_READ_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = before;
    b.newLayout = after;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = images[j];
    b.subresourceRange = range;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &b);
  };
  auto color = [](int x, int y) { return 30 + (x / 13 * 47 + y / 17 * 83 + x / 51 * 29) % 190; };
  bool ok = true;
  for (int frame = 1; frame <= 4; ++frame) {
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    if (vkBeginCommandBuffer(cmd, &begin)) return false;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
      auto p = pixels + 4 * (y * w + x);
      p[0] = p[1] = p[2] = color(x + 100 - 4 * frame, y);
      p[3] = 255;
    }
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {w, h, 1};
    for (int j = 0; j < 4; ++j) {
      barrier(j, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      if (j == 0) {
        vkCmdCopyBufferToImage(cmd, buf, images[j], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
      } else {
        VkClearColorValue fill{};
        fill.float32[0] = j == 1 ? 0.5f : j == 2 ? -4.0f : 0.0f;
        vkCmdClearColorImage(cmd, images[j], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &fill, 1, &range);
      }
      barrier(j, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
              j == 3 ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    ffxDispatchDescFrameGenerationPrepare prep{};
    prep.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION_PREPARE;
    prep.frameID = frame;
    prep.commandList = cmd;
    prep.renderSize = {w, h};
    prep.motionVectorScale = {1,1};
    prep.frameTimeDelta = 33.33f;
    prep.cameraNear = 1;
    prep.cameraFar = 400;
    prep.cameraFovAngleVertical = 1.2f;
    prep.viewSpaceToMetersFactor = 1;
    prep.depth = resources[1];
    prep.motionVectors = resources[2];
    if (dispatch(&ctx, &prep.header)) return false;
    ffxConfigureDescFrameGeneration config{};
    config.header.type = FFX_API_CONFIGURE_DESC_TYPE_FRAMEGENERATION;
    config.frameGenerationEnabled = true;
    config.flags = FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY;
    config.generationRect = {0, 0, w, h};
    config.frameID = frame;
    if (configure(&ctx, &config.header)) return false;
    ffxDispatchDescFrameGeneration gen{};
    gen.header.type = FFX_API_DISPATCH_DESC_TYPE_FRAMEGENERATION;
    gen.commandList = cmd;
    gen.presentColor = resources[0];
    gen.outputs[0] = resources[3];
    gen.numGeneratedFrames = 1;
    gen.reset = frame == 1;
    gen.backbufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    gen.minMaxLuminance[1] = 1;
    gen.generationRect = config.generationRect;
    gen.frameID = frame;
    if (dispatch(&ctx, &gen.header)) return false;
    barrier(3, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    copy.bufferOffset = bytes;
    vkCmdCopyImageToBuffer(cmd, images[3], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &copy);
    VkMemoryBarrier read{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    read.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    read.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &read, 0, nullptr, 0, nullptr);
    if (vkEndCommandBuffer(cmd)) return false;
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    if (vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE) || vkQueueWaitIdle(queue)) return false;
    if (frame == 1) continue;
    double err[3]{};
    for (int y = 32; y < h-32; ++y) for (int x = 32; x < w-32; ++x) {
      for (int j = 0; j < 3; ++j)
        err[j] += std::abs(pixels[bytes + 4 * (y * w + x)] - color(x + 100 - 4 * frame + 2*j, y));
    }
    for (auto& v : err) v /= (w-64)*(h-64);
    printf("frame %d errors current=%.3f midpoint=%.3f previous=%.3f\n", frame, err[0], err[1], err[2]);
    ok &= err[1] < err[0] && err[1] < err[2];
  }
  vkDestroyCommandPool(dev, pool, nullptr);
  for (int j = 0; j < 4; ++j) {
    vkDestroyImage(dev, images[j], nullptr);
    vkFreeMemory(dev, memory[j], nullptr);
  }
  vkUnmapMemory(dev, host);
  vkDestroyBuffer(dev, buf, nullptr);
  vkFreeMemory(dev, host, nullptr);
  return ok;
}

int main(int argc, char** argv) {
  if (argc != 2) return 1;
  auto lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) { puts(dlerror()); return 2; }
  auto create = reinterpret_cast<PfnFfxCreateContext>(dlsym(lib, "ffxCreateContext"));
  auto destroy = reinterpret_cast<PfnFfxDestroyContext>(dlsym(lib, "ffxDestroyContext"));
  if (!create || !destroy) return 3;
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_2;
  VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  ci.pApplicationInfo = &app;
  VkInstance instance{};
  if (vkCreateInstance(&ci, nullptr, &instance)) return 4;
  uint32_t n = 0;
  if (vkEnumeratePhysicalDevices(instance, &n, nullptr) || !n) return 5;
  std::vector<VkPhysicalDevice> devices(n);
  if (vkEnumeratePhysicalDevices(instance, &n, devices.data())) return 6;
  auto gpu = devices[0];
  VkPhysicalDeviceProperties props{};
  vkGetPhysicalDeviceProperties(gpu, &props);
  printf("Vulkan: %s\n", props.deviceName);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
  std::vector<VkQueueFamilyProperties> queues(n);
  vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, queues.data());
  uint32_t i = 0;
  while (i < n && !(queues[i].queueFlags & VK_QUEUE_COMPUTE_BIT)) ++i;
  if (i == n) return 7;
  float priority = 1;
  VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
  q.queueFamilyIndex = i;
  q.queueCount = 1;
  q.pQueuePriorities = &priority;
  VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &v12};
  vkGetPhysicalDeviceFeatures2(gpu, &features);
  VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &features};
  dc.queueCreateInfoCount = 1;
  dc.pQueueCreateInfos = &q;
  VkDevice device{};
  if (vkCreateDevice(gpu, &dc, nullptr, &device)) return 8;
  ffxCreateBackendVKDesc vk{};
  vk.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_BACKEND_VK;
  vk.vkDevice = device;
  vk.vkPhysicalDevice = gpu;
  vk.vkDeviceProcAddr = lookup;
  ffxCreateContextDescFrameGeneration desc{};
  desc.header.type = FFX_API_CREATE_CONTEXT_DESC_TYPE_FRAMEGENERATION;
  desc.header.pNext = &vk.header;
  desc.displaySize = {800, 450};
  desc.maxRenderSize = {800, 450};
  desc.backBufferFormat = FFX_API_SURFACE_FORMAT_R8G8B8A8_UNORM;
  ffxContext ctx = nullptr;
  auto status = create(&ctx, &desc.header, nullptr);
  printf("create=%u context=%d\n", status, ctx != nullptr);
  bool ok = status == FFX_API_RETURN_OK && ctx;
  if (ok) {
    ok = check_frames(gpu, device, i, lib, ctx);
    vkDeviceWaitIdle(device);
    auto result = destroy(&ctx, nullptr);
    printf("destroy=%u\n", result);
    ok = ok && result == FFX_API_RETURN_OK;
  }
  vkDestroyDevice(device, nullptr);
  vkDestroyInstance(instance, nullptr);
  dlclose(lib);
  return ok ? 0 : 9;
}
