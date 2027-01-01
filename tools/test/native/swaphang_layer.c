// Vulkan layer for the bench of Linux: what a compositor did to a full-screen game on NVIDIA and Wayland (issue 18), made by hand.
// gcc -shared -fPIC -O2 swaphang_layer.c -o libswaphang.so; see wayland_fullscreen.sh. Never shipped.
// SWAPHANG_AFTER=<presents>: so many after the third swap chain (the launcher's, the renderer's and the one in FIFO) Present answers
// VK_SUBOPTIMAL_KHR until another is made;
// the swap chain made because of it never has an image free (VK_NOT_READY), the ones after it do. SWAPHANG_NVIDIA=1: the card says it is NVIDIA's.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vk_layer.h>
static PFN_vkGetInstanceProcAddr next_instance; static PFN_vkGetDeviceProcAddr next_device; static VkInstance instance_;
static int presents, made, bad, since; static VkSwapchainKHR stuck;
static VKAPI_ATTR VkResult VKAPI_CALL CreateInstance(const VkInstanceCreateInfo* info, const VkAllocationCallbacks* a, VkInstance* out) {
  VkLayerInstanceCreateInfo* link = (VkLayerInstanceCreateInfo*)info->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO)) link = (VkLayerInstanceCreateInfo*)link->pNext;
  if (!link) return VK_ERROR_INITIALIZATION_FAILED;
  next_instance = link->u.pLayerInfo->pfnNextGetInstanceProcAddr; link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  const VkResult r = ((PFN_vkCreateInstance)next_instance(NULL, "vkCreateInstance"))(info, a, out); if (!r) instance_ = *out; return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL CreateDevice(VkPhysicalDevice p, const VkDeviceCreateInfo* info, const VkAllocationCallbacks* a, VkDevice* out) {
  VkLayerDeviceCreateInfo* link = (VkLayerDeviceCreateInfo*)info->pNext;
  while (link && !(link->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && link->function == VK_LAYER_LINK_INFO)) link = (VkLayerDeviceCreateInfo*)link->pNext;
  if (!link) return VK_ERROR_INITIALIZATION_FAILED;
  PFN_vkGetInstanceProcAddr get = link->u.pLayerInfo->pfnNextGetInstanceProcAddr; next_device = link->u.pLayerInfo->pfnNextGetDeviceProcAddr; link->u.pLayerInfo = link->u.pLayerInfo->pNext;
  return ((PFN_vkCreateDevice)get(instance_, "vkCreateDevice"))(p, info, a, out);
}
static VkDevice dev;
#define D(f) ((PFN_##f)next_device(dev, #f))
static VKAPI_ATTR VkResult VKAPI_CALL CreateSwapchain(VkDevice d, const VkSwapchainCreateInfoKHR* i, const VkAllocationCallbacks* a, VkSwapchainKHR* out) {
  dev = d; const VkResult r = D(vkCreateSwapchainKHR)(d, i, a, out); ++made; since = 0;
  if (bad == 1) { stuck = *out; bad = 2; } else stuck = VK_NULL_HANDLE;
  fprintf(stderr, "[swaphang] swap chain %d, after %d presents%s\n", made, presents, stuck ? ": no image will be free" : ""); return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL Acquire(VkDevice d, VkSwapchainKHR s, uint64_t t, VkSemaphore m, VkFence f, uint32_t* i) {
  dev = d; if (stuck && s == stuck) return VK_NOT_READY; return D(vkAcquireNextImageKHR)(d, s, t, m, f, i);
}
static VKAPI_ATTR VkResult VKAPI_CALL Present(VkQueue q, const VkPresentInfoKHR* i) {
  VkResult r = D(vkQueuePresentKHR)(q, i); const char* after = getenv("SWAPHANG_AFTER");
  ++since; if (++presents % 50 == 0) fprintf(stderr, "[swaphang] %d presents\n", presents);
  if (r == VK_SUCCESS && after && made >= 3 && since > atoi(after) && bad < 2) { bad = 1; r = VK_SUBOPTIMAL_KHR; if (i->pResults) i->pResults[0] = r; }
  return r;
}
static VKAPI_ATTR void VKAPI_CALL Properties(VkPhysicalDevice p, VkPhysicalDeviceProperties* o) {
  ((PFN_vkGetPhysicalDeviceProperties)next_instance(instance_, "vkGetPhysicalDeviceProperties"))(p, o); if (getenv("SWAPHANG_NVIDIA")) o->vendorID = 0x10DE;
}
static VKAPI_ATTR void VKAPI_CALL Properties2(VkPhysicalDevice p, VkPhysicalDeviceProperties2* o) {
  ((PFN_vkGetPhysicalDeviceProperties2)next_instance(instance_, "vkGetPhysicalDeviceProperties2"))(p, o); if (getenv("SWAPHANG_NVIDIA")) o->properties.vendorID = 0x10DE;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL swaphang_GetInstanceProcAddr(VkInstance i, const char* n);
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL swaphang_GetDeviceProcAddr(VkDevice d, const char* n) {
  if (!strcmp(n, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)swaphang_GetDeviceProcAddr;
  if (!strcmp(n, "vkCreateSwapchainKHR")) return (PFN_vkVoidFunction)CreateSwapchain;
  if (!strcmp(n, "vkAcquireNextImageKHR")) return (PFN_vkVoidFunction)Acquire;
  if (!strcmp(n, "vkQueuePresentKHR")) return (PFN_vkVoidFunction)Present;
  return d ? next_device(d, n) : NULL;
}
VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL swaphang_GetInstanceProcAddr(VkInstance i, const char* n) {
  if (!strcmp(n, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)swaphang_GetInstanceProcAddr;
  if (!strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)CreateInstance;
  if (!strcmp(n, "vkCreateDevice")) return (PFN_vkVoidFunction)CreateDevice;
  if (!strcmp(n, "vkGetPhysicalDeviceProperties")) return (PFN_vkVoidFunction)Properties;
  if (!strcmp(n, "vkGetPhysicalDeviceProperties2") || !strcmp(n, "vkGetPhysicalDeviceProperties2KHR")) return (PFN_vkVoidFunction)Properties2;
  PFN_vkVoidFunction own = !strcmp(n, "vkGetDeviceProcAddr") || !strcmp(n, "vkCreateSwapchainKHR") || !strcmp(n, "vkAcquireNextImageKHR") || !strcmp(n, "vkQueuePresentKHR") ? swaphang_GetDeviceProcAddr(NULL, n) : NULL;
  return own ? own : next_instance ? next_instance(i, n) : NULL;
}
