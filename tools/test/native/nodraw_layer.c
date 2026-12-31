// Vulkan layer for CPU benches on Linux without a GPU: draws and dispatches are dropped, everything else goes on as usual.
// gcc -shared -fPIC -O2 nodraw_layer.c -o libnodraw.so; see cpu_threads_linux.sh. Never shipped.
// NOPIPE=1: the graphics pipelines are not made either (llvmpipe keeps 3 MB for each), and what the game makes and gives back is
// counted;
// MIRROR=<libvulkan_radeon.so> and RADV_FORCE_FAMILY=phoenix: they are made by that driver, which compiles without its card, and what it
// keeps is in the program's memory: `$NOPIPE_OUT` has, every 5 seconds, how many of each are alive and how many there were.
#include <string.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <dlfcn.h>
#include <pthread.h>
#include <malloc.h>
#include <vulkan/vk_layer.h>
static PFN_vkGetInstanceProcAddr next_instance;
static PFN_vkGetDeviceProcAddr next_device;
static VKAPI_ATTR void VKAPI_CALL Draw(VkCommandBuffer c, uint32_t v, uint32_t i, uint32_t f, uint32_t g) {}
static VKAPI_ATTR void VKAPI_CALL DrawIndexed(VkCommandBuffer c, uint32_t n, uint32_t i, uint32_t f, int32_t v, uint32_t g) {}
static VKAPI_ATTR void VKAPI_CALL Dispatch(VkCommandBuffer c, uint32_t x, uint32_t y, uint32_t z) {}
static VKAPI_ATTR VkResult VKAPI_CALL CreateInstance(const VkInstanceCreateInfo* info, const VkAllocationCallbacks* a, VkInstance* out) {
  VkLayerInstanceCreateInfo* link = (VkLayerInstanceCreateInfo*)info->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO)) link = (VkLayerInstanceCreateInfo*)link->pNext;
  if (!link) return VK_ERROR_INITIALIZATION_FAILED;
  next_instance = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  return ((PFN_vkCreateInstance)next_instance(NULL, "vkCreateInstance"))(info, a, out);
}
static void Mirror(void);
static VkInstance instance_;
static VKAPI_ATTR VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo* info, const VkAllocationCallbacks* a, VkDevice* out) {
  VkLayerDeviceCreateInfo* link = (VkLayerDeviceCreateInfo*)info->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO)) link = (VkLayerDeviceCreateInfo*)link->pNext;
  if (!link) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr get = link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  next_device = link->u.pLayerInfo->pfnNextGetDeviceProcAddr;
  link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  if (getenv("NOPIPE")) Mirror();
  return ((PFN_vkCreateDevice)get(instance_, "vkCreateDevice"))(p, info, a, out);
}
// The second driver, and which of its objects stands for each of the first's.
static VkDevice mirror; static PFN_vkGetDeviceProcAddr mirror_get;
static struct { uint64_t from, to; } pairs[1 << 17]; static pthread_mutex_t pairs_lock = PTHREAD_MUTEX_INITIALIZER;
static void Pair(uint64_t from, uint64_t to) {
  pthread_mutex_lock(&pairs_lock);
  size_t i = (from * 0x9E3779B97F4A7C15ull) >> 47; while (pairs[i].from && pairs[i].from != from) i = (i + 1) & 0x1FFFF;
  pairs[i].from = from; pairs[i].to = to; pthread_mutex_unlock(&pairs_lock);
}
static uint64_t Other(uint64_t from) {
  if (!from) return 0;
  pthread_mutex_lock(&pairs_lock);
  size_t i = (from * 0x9E3779B97F4A7C15ull) >> 47; while (pairs[i].from && pairs[i].from != from) i = (i + 1) & 0x1FFFF;
  const uint64_t to = pairs[i].from ? pairs[i].to : 0; pthread_mutex_unlock(&pairs_lock); return to;
}
#define M(f) ((PFN_##f)mirror_get(mirror, #f))
static void Mirror(void) {
  const char* path = getenv("MIRROR"); if (!path || mirror) return;
  void* so = dlopen(path, RTLD_NOW | RTLD_LOCAL); if (!so) { fprintf(stderr, "[mirror] %s\n", dlerror()); return; }
  PFN_vkGetInstanceProcAddr get = (PFN_vkGetInstanceProcAddr)dlsym(so, "vk_icdGetInstanceProcAddr");
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3};
  VkInstanceCreateInfo ii = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app}; VkInstance in; uint32_t n = 1; VkPhysicalDevice card;
  if (((PFN_vkCreateInstance)get(NULL, "vkCreateInstance"))(&ii, NULL, &in)) return;
  ((PFN_vkEnumeratePhysicalDevices)get(in, "vkEnumeratePhysicalDevices"))(in, &n, &card);
  // Everything it can do of what a game may ask, for all the devices of the program.
  static const char* const wanted[] = {"VK_KHR_pipeline_library", "VK_EXT_graphics_pipeline_library", "VK_KHR_push_descriptor", "VK_EXT_vertex_attribute_divisor",
    "VK_EXT_custom_border_color", "VK_EXT_depth_clip_enable", "VK_EXT_robustness2", "VK_EXT_conservative_rasterization", "VK_EXT_fragment_shader_interlock",
    "VK_EXT_shader_stencil_export", "VK_EXT_shader_demote_to_helper_invocation", "VK_KHR_shader_float_controls", "VK_EXT_non_seamless_cube_map"};
  const char* names[32]; uint32_t kept = 0; static VkExtensionProperties has[512]; uint32_t count = 512;
  ((PFN_vkEnumerateDeviceExtensionProperties)get(in, "vkEnumerateDeviceExtensionProperties"))(card, NULL, &count, has);
  for (size_t i = 0; i < sizeof wanted / sizeof *wanted; ++i)
    for (uint32_t k = 0; k < count; ++k) if (!strcmp(has[k].extensionName, wanted[i])) names[kept++] = wanted[i];
  VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT gpl = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT};
  VkPhysicalDeviceVulkan13Features f13 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES, &gpl};
  VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
  VkPhysicalDeviceVulkan11Features f11 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12};
  VkPhysicalDeviceFeatures2 all = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11};
  ((PFN_vkGetPhysicalDeviceFeatures2)get(in, "vkGetPhysicalDeviceFeatures2"))(card, &all);
  float first = 1; VkDeviceQueueCreateInfo queue = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueCount = 1, .pQueuePriorities = &first};
  VkDeviceCreateInfo d = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &all, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue, .enabledExtensionCount = kept, .ppEnabledExtensionNames = names};
  const VkResult made = ((PFN_vkCreateDevice)get(in, "vkCreateDevice"))(card, &d, NULL, &mirror);
  mirror_get = (PFN_vkGetDeviceProcAddr)get(in, "vkGetDeviceProcAddr");
  fprintf(stderr, "[mirror] device %d, %u extensions, libraries %u\n", made, kept, gpl.graphicsPipelineLibrary); if (made) mirror = NULL;
}
static void MirrorSetLayout(const VkDescriptorSetLayoutCreateInfo* i, VkDescriptorSetLayout made) {
  VkDescriptorSetLayoutCreateInfo c = *i; VkDescriptorSetLayoutBinding b[256]; VkSampler s[1024]; uint32_t at = 0; VkDescriptorSetLayout o;
  for (uint32_t k = 0; k < i->bindingCount && k < 256; ++k) {
    b[k] = i->pBindings[k];
    if (b[k].pImmutableSamplers) { VkSampler* first = s + at; for (uint32_t j = 0; j < b[k].descriptorCount; ++j) s[at++] = (VkSampler)Other((uint64_t)i->pBindings[k].pImmutableSamplers[j]); b[k].pImmutableSamplers = first; }
  }
  c.pBindings = b; if (!M(vkCreateDescriptorSetLayout)(mirror, &c, NULL, &o)) Pair((uint64_t)made, (uint64_t)o);
}
static void MirrorPipelineLayout(const VkPipelineLayoutCreateInfo* i, VkPipelineLayout made) {
  VkPipelineLayoutCreateInfo c = *i; VkDescriptorSetLayout s[16]; VkPipelineLayout o;
  for (uint32_t k = 0; k < i->setLayoutCount && k < 16; ++k) s[k] = (VkDescriptorSetLayout)Other((uint64_t)i->pSetLayouts[k]);
  c.pSetLayouts = s; if (!M(vkCreatePipelineLayout)(mirror, &c, NULL, &o)) Pair((uint64_t)made, (uint64_t)o);
}
#define SAME(K) static void Mirror##K(const Vk##K##CreateInfo* i, Vk##K made) { Vk##K o; if (!M(vkCreate##K)(mirror, i, NULL, &o)) Pair((uint64_t)made, (uint64_t)o); }
SAME(Sampler) SAME(RenderPass) SAME(ShaderModule)
#define DROP(K) static void Unmirror##K(Vk##K made) { M(vkDestroy##K)(mirror, (Vk##K)Other((uint64_t)made), NULL); Pair((uint64_t)made, 0); }
DROP(Sampler) DROP(RenderPass) DROP(ShaderModule) DROP(DescriptorSetLayout) DROP(PipelineLayout)
#define MirrorDescriptorSetLayout MirrorSetLayout
#define KINDS(X) X(Image, x) X(ImageView, x) X(Buffer, x) X(BufferView, x) X(Sampler, m) X(DescriptorSetLayout, m) X(PipelineLayout, m) \
  X(DescriptorPool, x) X(Framebuffer, x) X(RenderPass, m) X(Semaphore, x) X(Fence, x) X(QueryPool, x) X(CommandPool, x) X(Event, x) X(ShaderModule, m)
#define AFTER_x(K, i, o)
#define BEFORE_x(K, o)
#define AFTER_m(K, i, o) Mirror##K(i, o)
#define BEFORE_m(K, o) Unmirror##K(o)
#define COUNT(K, x) static atomic_long made_##K, gone_##K; static PFN_vkCreate##K next_create_##K; static PFN_vkDestroy##K next_destroy_##K; \
  static VKAPI_ATTR VkResult VKAPI_CALL Create##K(VkDevice d, const Vk##K##CreateInfo* i, const VkAllocationCallbacks* a, Vk##K* o) { ++made_##K; const VkResult r = next_create_##K(d, i, a, o); if (!r && mirror) AFTER_##x(K, i, *o); return r; } \
  static VKAPI_ATTR void VKAPI_CALL Destroy##K(VkDevice d, Vk##K o, const VkAllocationCallbacks* a) { if (o) ++gone_##K; if (o && mirror) BEFORE_##x(K, o); next_destroy_##K(d, o, a); }
KINDS(COUNT)
static PFN_vkDestroyPipeline next_destroy_pipeline; static PFN_vkCmdBindPipeline next_bind;
static atomic_long made_Pipeline, gone_Pipeline, made_Memory, gone_Memory, next_fake = 0x1000;
static PFN_vkAllocateMemory next_allocate; static PFN_vkFreeMemory next_free;
static VKAPI_ATTR VkResult VKAPI_CALL Allocate(VkDevice d, const VkMemoryAllocateInfo* i, const VkAllocationCallbacks* a, VkDeviceMemory* o) { ++made_Memory; return next_allocate(d, i, a, o); }
static VKAPI_ATTR void VKAPI_CALL Free(VkDevice d, VkDeviceMemory o, const VkAllocationCallbacks* a) { if (o) ++gone_Memory; next_free(d, o, a); }
static VKAPI_ATTR VkResult VKAPI_CALL Graphics(VkDevice d, VkPipelineCache c, uint32_t n, const VkGraphicsPipelineCreateInfo* i, const VkAllocationCallbacks* a, VkPipeline* o) {
  for (uint32_t k = 0; k < n; ++k) {
    o[k] = (VkPipeline)(uintptr_t)(next_fake += 16); ++made_Pipeline;
    if (!mirror) continue;
    VkGraphicsPipelineCreateInfo g = i[k]; VkPipelineShaderStageCreateInfo stages[6]; VkPipeline made = VK_NULL_HANDLE, parts[8]; VkPipelineLibraryCreateInfoKHR library;
    for (uint32_t j = 0; j < g.stageCount; ++j) stages[j] = i[k].pStages[j], stages[j].module = (VkShaderModule)Other((uint64_t)stages[j].module);
    g.pStages = stages; g.layout = (VkPipelineLayout)Other((uint64_t)g.layout); g.renderPass = (VkRenderPass)Other((uint64_t)g.renderPass); g.basePipelineHandle = VK_NULL_HANDLE;
    const VkBaseInStructure* next = g.pNext;  // the parts, when they are the first of the chain
    if (next && next->sType == VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR) {
      library = *(const VkPipelineLibraryCreateInfoKHR*)next;
      for (uint32_t j = 0; j < library.libraryCount && j < 8; ++j) parts[j] = (VkPipeline)Other((uint64_t)library.pLibraries[j]);
      library.pLibraries = parts; g.pNext = &library;
    }
    const VkResult r = M(vkCreateGraphicsPipelines)(mirror, (VkPipelineCache)Other((uint64_t)c), 1, &g, NULL, &made);
    if (r) { static atomic_int said; if (said++ < 8) fprintf(stderr, "[mirror] a pipeline: %d\n", r); }
    Pair((uint64_t)o[k], (uint64_t)made);
  }
  return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL NoPipeline(VkDevice d, VkPipeline o, const VkAllocationCallbacks* a) {
  if (!o) return;
  if ((uintptr_t)o < 0x10000000) { ++gone_Pipeline; if (mirror) M(vkDestroyPipeline)(mirror, (VkPipeline)Other((uint64_t)o), NULL), Pair((uint64_t)o, 0); } else next_destroy_pipeline(d, o, a);
}
static PFN_vkCreatePipelineCache next_create_cache; static PFN_vkDestroyPipelineCache next_destroy_cache;
static VKAPI_ATTR VkResult VKAPI_CALL CreateCache(VkDevice d, const VkPipelineCacheCreateInfo* i, const VkAllocationCallbacks* a, VkPipelineCache* o) {
  VkPipelineCacheCreateInfo none = *i; none.initialDataSize = 0;
  const VkResult r = next_create_cache(d, &none, a, o); VkPipelineCache made;
  if (!r && !M(vkCreatePipelineCache)(mirror, i, NULL, &made)) Pair((uint64_t)*o, (uint64_t)made);
  return r;
}
static VKAPI_ATTR void VKAPI_CALL DestroyCache(VkDevice d, VkPipelineCache o, const VkAllocationCallbacks* a) {
  if (o) M(vkDestroyPipelineCache)(mirror, (VkPipelineCache)Other((uint64_t)o), NULL), Pair((uint64_t)o, 0);
  next_destroy_cache(d, o, a);
}
static VKAPI_ATTR VkResult VKAPI_CALL CacheData(VkDevice d, VkPipelineCache o, size_t* size, void* data) {
  return M(vkGetPipelineCacheData)(mirror, (VkPipelineCache)Other((uint64_t)o), size, data);
}
static VKAPI_ATTR void VKAPI_CALL Bind(VkCommandBuffer c, VkPipelineBindPoint b, VkPipeline p) { if ((uintptr_t)p >= 0x10000000) next_bind(c, b, p); }
static PFN_vkQueuePresentKHR next_present;
static VKAPI_ATTR VkResult VKAPI_CALL Present(VkQueue q, const VkPresentInfoKHR* i) {
  static time_t last; const time_t now = time(NULL); const char* path = getenv("NOPIPE_OUT");
  if (path && now >= last + 5) {
    FILE* f = fopen(path, "a"); last = now;
    if (f) {
      fprintf(f, "%ld", (long)now);
#define SAY(K, x) fprintf(f, " " #K " %ld/%ld", made_##K - gone_##K, (long)made_##K);
      KINDS(SAY) SAY(Pipeline, x) SAY(Memory, x)
      fputc('\n', f); fclose(f);
    }
  }
  return next_present(q, i);
}
static PFN_vkVoidFunction NoPipe(VkDevice d, const char* n) {
#define FIND(K, x) if (!strcmp(n, "vkCreate" #K)) { next_create_##K = (PFN_vkCreate##K)next_device(d, n); return (PFN_vkVoidFunction)Create##K; } \
  if (!strcmp(n, "vkDestroy" #K)) { next_destroy_##K = (PFN_vkDestroy##K)next_device(d, n); return (PFN_vkVoidFunction)Destroy##K; }
  KINDS(FIND)
  if (!strcmp(n, "vkAllocateMemory")) { next_allocate = (PFN_vkAllocateMemory)next_device(d, n); return (PFN_vkVoidFunction)Allocate; }
  if (!strcmp(n, "vkFreeMemory")) { next_free = (PFN_vkFreeMemory)next_device(d, n); return (PFN_vkVoidFunction)Free; }
  if (!strcmp(n, "vkQueuePresentKHR")) { next_present = (PFN_vkQueuePresentKHR)next_device(d, n); return (PFN_vkVoidFunction)Present; }
  if (mirror && !strcmp(n, "vkCreatePipelineCache")) { next_create_cache = (PFN_vkCreatePipelineCache)next_device(d, n); return (PFN_vkVoidFunction)CreateCache; }
  if (mirror && !strcmp(n, "vkDestroyPipelineCache")) { next_destroy_cache = (PFN_vkDestroyPipelineCache)next_device(d, n); return (PFN_vkVoidFunction)DestroyCache; }
  if (mirror && !strcmp(n, "vkGetPipelineCacheData")) return (PFN_vkVoidFunction)CacheData;
  if (!strcmp(n, "vkCreateGraphicsPipelines")) return (PFN_vkVoidFunction)Graphics;
  if (!strcmp(n, "vkDestroyPipeline")) return next_destroy_pipeline = (PFN_vkDestroyPipeline)next_device(d, n), (PFN_vkVoidFunction)NoPipeline;
  if (!strcmp(n, "vkCmdBindPipeline")) return next_bind = (PFN_vkCmdBindPipeline)next_device(d, n), (PFN_vkVoidFunction)Bind;
  return NULL;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL nodraw_GetDeviceProcAddr(VkDevice d, const char* n) {
  if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)nodraw_GetDeviceProcAddr;
  if (getenv("NOPIPE") && d) { PFN_vkVoidFunction f = NoPipe(d, n); if (f) return f; }
  if (!getenv("NODRAW_OFF")) {
    if (!strcmp(n, "vkCmdDraw")) return (PFN_vkVoidFunction)Draw;
    if (!strcmp(n, "vkCmdDrawIndexed")) return (PFN_vkVoidFunction)DrawIndexed;
    if (!strcmp(n, "vkCmdDispatch")) return (PFN_vkVoidFunction)Dispatch;
  }
  return next_device(d, n);
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL nodraw_GetInstanceProcAddr(VkInstance i, const char* n) {
  if (i) instance_ = i;
  if (!strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)nodraw_GetInstanceProcAddr;
  if (!strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)CreateInstance;
  if (!strcmp(n, "vkCreateDevice")) return (PFN_vkVoidFunction)CreateDevice;
  if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)nodraw_GetDeviceProcAddr;
  if (!getenv("NODRAW_OFF") && (!strcmp(n, "vkCmdDraw") || !strcmp(n, "vkCmdDrawIndexed") || !strcmp(n, "vkCmdDispatch"))) return nodraw_GetDeviceProcAddr(NULL, n);
  return next_instance ? next_instance(i, n) : NULL;
}
