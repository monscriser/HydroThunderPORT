// NativeXRenderer - see guest_memory.h.

#include "guest_memory.h"

#include "device.h"
#include "draw.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/xmemory.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <pthread.h>
#include <sys/uio.h>
#include <unistd.h>
#endif

#ifdef __linux__
#include <dlfcn.h>
#endif

#include <xxhash.h>

#include <string>

// DiligentCore's Vulkan interfaces take Vulkan's types from the includer (its functions are loaded by volk).
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan_core.h>
#include "BufferVk.h"
#include "CommandQueueVk.h"
#include "FenceVk.h"
#include "RenderDeviceVk.h"

REXCVAR_DEFINE_BOOL(native_x_renderer_unwatch_rewritten, true, "NativeXRenderer",
                    "Guest memory pages the game rewrites every frame are compared by hash at each use instead of "
                    "being watched for writes (D97)");
REXCVAR_DEFINE_BOOL(native_x_renderer_map_guest_memory, true, "NativeXRenderer",
                    "Every guest memory page read once on a thread of its own when the draw path starts, so that the "
                    "renderer's copies of new data (a screen's textures) do not map each page as they read it (D108)");
REXCVAR_DEFINE_BOOL(native_x_renderer_compare_unwatched, true, "NativeXRenderer",
                    "Pages left unwatched (D97) are compared with a copy of what the mirror holds, kept on the CPU, "
                    "instead of by hash (D110)");

REXCVAR_DEFINE_BOOL(native_x_renderer_sparse_guest_memory, true, "NativeXRenderer",
                    "Device memory for the guest memory buffer is bound as the game's draws and textures use it, instead "
                    "of 512 MB at the start (read when the renderer starts; needs sparse buffers)");

REXCVAR_DEFINE_BOOL(native_x_renderer_sparse_bind_ahead_of_gpu, true, "NativeXRenderer",
                    "Memory bound to the guest memory buffer is waited for by the GPU, in the commands submitted next, "
                    "and not by the renderer's thread, which waited there for everything the queue still had: about "
                    "20 ms on a handheld, some twenty times in the first race of a track (needs timeline semaphores)");

REXCVAR_DEFINE_BOOL(native_x_renderer_sparse_bind_at_load, true, "NativeXRenderer",
                    "At the end of a track's load, device memory is bound for all the memory the game holds, so that the "
                    "race binds none. Left out where the graphics card has less than 1 GB to spare");

REXCVAR_DEFINE_STRING(native_x_renderer_trace_address, "", "NativeXRenderer",
                      "Diagnostic: \"start[,length]\" (hex, guest physical; length 0x1000 by default): the "
                      "invalidations, uploads and texture loads of that range are logged");

namespace native_x_renderer {

namespace {
uint32_t g_trace_start = 0, g_trace_end = 0;  // [start, end); empty when equal
uint32_t g_trace_frame = 0;
std::string g_trace_text;

void ReadTraceCvar() {
  const std::string& text = REXCVAR_GET(native_x_renderer_trace_address);
  if (text == g_trace_text) return;
  g_trace_text = text;
  g_trace_start = g_trace_end = 0;
  if (text.empty()) return;
  try {
    size_t comma = text.find(',');
    uint32_t start = uint32_t(std::stoul(text.substr(0, comma), nullptr, 16)) & 0x1FFFFFFFu;
    uint32_t length = comma == std::string::npos ? 0x1000u : uint32_t(std::stoul(text.substr(comma + 1), nullptr, 16));
    g_trace_start = start;
    g_trace_end = start + std::max(length, 1u);
    REXLOG_INFO("[nxr-trace] tracing guest physical {:#010x}..{:#010x}", g_trace_start, g_trace_end);
  } catch (...) {
    REXLOG_WARN("[nxr-trace] native_x_renderer_trace_address \"{}\" is not \"start[,length]\" in hex", text);
  }
}

std::pair<uint32_t, uint32_t> TraceInvalidation(void*, uint32_t start, uint32_t length, bool exact_range) {
  if (TraceOverlaps(start, length)) {
    REXLOG_INFO("[nxr-trace] frame {} invalidation {:#010x} +{:#x}{}", g_trace_frame, start, length,
                exact_range ? " exact" : "");
  }
  return {0, UINT32_MAX};  // no say in what is unwatched
}
}  // namespace

bool TraceOverlaps(uint32_t start, uint32_t length) {
  return g_trace_start != g_trace_end && start < g_trace_end && start + length > g_trace_start;
}
uint32_t TraceFrame() { return g_trace_frame; }

using namespace Diligent;
using rex::memory::AllocationType;
using rex::memory::DeallocationType;
using rex::memory::PageAccess;

namespace {
// Times a page must be found written again, each within kWrittenAgainWithin frames of the last, to be left unwatched;
// frames unchanged before it is watched again (D97). Both are 60 FPS's, scaled by the frame rate (D109).
constexpr uint8_t kUnwatchAfter = 8;
// A ring buffer of the game's (about 18 MB in GH Metallica's songs) rewrites each page every 10 frames or so.
constexpr uint32_t kWrittenAgainWithin = 16;
constexpr uint32_t kWatchAgainAfter = 120;
// The unwatched pages' copy is committed in blocks of this size (D110).
constexpr uint32_t kCopyCommitSize = 0x10000;
// Device memory is bound to the sparse mirror in blocks of this size (1 MB).
constexpr uint32_t kSparseGranularityLog2 = 20;
}  // namespace

// UFC3MONS: the sparse mirror's device memory and the Vulkan functions that bind it.
struct GuestMemory::Sparse {
  VkDevice device = VK_NULL_HANDLE;
  VkBuffer buffer = VK_NULL_HANDLE;
  uint32_t memory_type = 0;
  VkFence fence = VK_NULL_HANDLE;
  RefCntAutoPtr<IFence> bound;  // a timeline semaphore the GPU waits for, null where the device has none
  uint64_t bound_value = 0;
  std::vector<VkDeviceMemory> memory;
  std::vector<bool> bound_blocks;  // the SDK keeps its own, that BindHeld cannot tell of what it bound
  uint64_t bytes = 0;
  uint32_t binds = 0;
  double bind_ms = 0.0, bind_max_ms = 0.0;
  PFN_vkAllocateMemory allocate = nullptr;
  PFN_vkFreeMemory free = nullptr;
  PFN_vkQueueBindSparse bind = nullptr;
  PFN_vkWaitForFences wait = nullptr;
  PFN_vkResetFences reset = nullptr;
  PFN_vkCreateFence create_fence = nullptr;
  PFN_vkDestroyFence destroy_fence = nullptr;
};

bool GuestMemory::InitializeSparse() {
  if (!REXCVAR_GET(native_x_renderer_sparse_guest_memory)) return false;
  const auto& adapter = device_->GetAdapterInfo();
  if (device_->GetDeviceInfo().Features.SparseResources != DEVICE_FEATURE_STATE_ENABLED ||
      !(adapter.SparseResources.CapFlags & SPARSE_RESOURCE_CAP_FLAG_BUFFER) ||
      adapter.SparseResources.ResourceSpaceSize < uint64_t(kBufferSize) + kExtraSize) {
    return false;
  }
  const uint32_t queue_id = context_->GetDesc().QueueId;
  if (queue_id >= adapter.NumQueues || !(adapter.Queues[queue_id].QueueType & COMMAND_QUEUE_TYPE_SPARSE_BINDING)) {
    return false;
  }
  RefCntAutoPtr<IRenderDeviceVk> vulkan(device_, IID_RenderDeviceVk);
  auto sparse = std::make_unique<Sparse>();
  auto load = [](auto& function, const char* name) {
    function = reinterpret_cast<std::decay_t<decltype(function)>>(VulkanFunction(name));
    return function != nullptr;
  };
  PFN_vkGetBufferMemoryRequirements get_requirements = nullptr;
  PFN_vkGetPhysicalDeviceMemoryProperties get_properties = nullptr;
  if (!vulkan || !load(sparse->allocate, "vkAllocateMemory") || !load(sparse->free, "vkFreeMemory") ||
      !load(sparse->bind, "vkQueueBindSparse") || !load(sparse->wait, "vkWaitForFences") ||
      !load(sparse->reset, "vkResetFences") || !load(sparse->create_fence, "vkCreateFence") ||
      !load(sparse->destroy_fence, "vkDestroyFence") || !load(get_requirements, "vkGetBufferMemoryRequirements") ||
      !load(get_properties, "vkGetPhysicalDeviceMemoryProperties")) {
    return false;
  }
  BufferDesc desc;
  desc.Name = "NativeXRenderer guest memory";
  desc.Size = uint64_t(kBufferSize) + kExtraSize;
  desc.Usage = USAGE_SPARSE;
  desc.BindFlags = BIND_SHADER_RESOURCE | BIND_UNORDERED_ACCESS | BIND_INDEX_BUFFER;
  desc.Mode = BUFFER_MODE_RAW;
  RefCntAutoPtr<IBuffer> buffer;
  device_->CreateBuffer(desc, nullptr, &buffer);
  RefCntAutoPtr<IBufferVk> buffer_vk(buffer, IID_BufferVk);
  if (!buffer_vk) return false;
  sparse->device = vulkan->GetVkDevice();
  sparse->buffer = buffer_vk->GetVkBuffer();
  VkMemoryRequirements requirements{};
  get_requirements(sparse->device, sparse->buffer, &requirements);
  VkPhysicalDeviceMemoryProperties properties{};
  get_properties(vulkan->GetVkPhysicalDevice(), &properties);
  uint32_t type = 0;
  while (type < properties.memoryTypeCount &&
         !((requirements.memoryTypeBits >> type & 1) &&
           (properties.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))) {
    ++type;
  }
  const uint64_t granularity = UINT64_C(1) << kSparseGranularityLog2;
  if (type == properties.memoryTypeCount || requirements.alignment > granularity) return false;
  sparse->memory_type = type;
  VkFenceCreateInfo fence_info{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
  if (sparse->create_fence(sparse->device, &fence_info, nullptr, &sparse->fence) != VK_SUCCESS) return false;
  if (device_->GetDeviceInfo().Features.NativeFence == DEVICE_FEATURE_STATE_ENABLED) {
    FenceDesc fence_desc;
    fence_desc.Name = "NativeXRenderer guest memory bound";
    fence_desc.Type = FENCE_TYPE_GENERAL;
    device_->CreateFence(fence_desc, &sparse->bound);
  }
  buffer_ = buffer;
  sparse_ = std::move(sparse);
  InitializeSparseHostGpuMemory(kSparseGranularityLog2);
  return true;
}

bool GuestMemory::AllocateSparseHostGpuMemoryRange(uint32_t offset_allocations, uint32_t length_allocations) {
  std::vector<bool>& bound = sparse_->bound_blocks;
  const uint32_t last = offset_allocations + length_allocations;
  if (bound.size() < last) bound.resize(last);
  for (uint32_t block = offset_allocations; block < last;) {
    uint32_t end = block;
    while (end < last && !bound[end]) ++end;
    if (end > block) {
      if (!Bind(block, end - block)) return false;
      std::fill(bound.begin() + block, bound.begin() + end, true);
    }
    block = end + 1;
  }
  return true;
}

bool GuestMemory::Bind(uint32_t offset_allocations, uint32_t length_allocations) {
  const auto start = std::chrono::steady_clock::now();
  Sparse& s = *sparse_;
  VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
  info.allocationSize = VkDeviceSize(length_allocations) << kSparseGranularityLog2;
  info.memoryTypeIndex = s.memory_type;
  VkDeviceMemory memory = VK_NULL_HANDLE;
  if (const VkResult result = s.allocate(s.device, &info, nullptr, &memory); result != VK_SUCCESS) {
    // Thousands of draws ask again: the first ones tell the story (-4: the device is lost).
    if (static int told = 0; told++ < 10) {
      REXLOG_ERROR("[native_x_renderer] could not allocate {} KB for the guest memory buffer: VkResult {}, {} MB in {} pieces so far", info.allocationSize >> 10, int(result), s.bytes >> 20, s.memory.size());
    }
    return false;
  }
  VkSparseMemoryBind bind{};
  bind.resourceOffset = VkDeviceSize(offset_allocations) << kSparseGranularityLog2;
  bind.size = info.allocationSize;
  bind.memory = memory;
  VkSparseBufferMemoryBindInfo buffer_bind{s.buffer, 1, &bind};
  VkBindSparseInfo bind_info{VK_STRUCTURE_TYPE_BIND_SPARSE_INFO};
  bind_info.bufferBindCount = 1;
  bind_info.pBufferBinds = &buffer_bind;
  // Nothing submitted yet uses the range: the commands being recorded are the first that may, and they wait for the
  // bind on the GPU. Without a timeline semaphore the thread waits here instead, before they are submitted.
  VkSemaphore bound = VK_NULL_HANDLE;
  if (REXCVAR_GET(native_x_renderer_sparse_bind_ahead_of_gpu)) {
    if (RefCntAutoPtr<IFenceVk> fence_vk{s.bound, IID_FenceVk}) bound = fence_vk->GetVkSemaphore();
  }
  const uint64_t value = s.bound_value + 1;
  VkTimelineSemaphoreSubmitInfo timeline{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO};
  if (bound) {
    timeline.signalSemaphoreValueCount = 1;
    timeline.pSignalSemaphoreValues = &value;
    bind_info.pNext = &timeline;
    bind_info.signalSemaphoreCount = 1;
    bind_info.pSignalSemaphores = &bound;
  }
  VkResult result = VK_ERROR_UNKNOWN;
  if (ICommandQueue* queue = context_->LockCommandQueue()) {
    RefCntAutoPtr<ICommandQueueVk> queue_vk(queue, IID_CommandQueueVk);
    if (queue_vk) result = s.bind(queue_vk->GetVkQueue(), 1, &bind_info, bound ? VK_NULL_HANDLE : s.fence);
    context_->UnlockCommandQueue();
  }
  if (result == VK_SUCCESS && bound) {
    s.bound_value = value;
    context_->DeviceWaitForFence(s.bound, value);
  } else if (result == VK_SUCCESS) result = s.wait(s.device, 1, &s.fence, VK_TRUE, UINT64_C(5000000000));
  if (result != VK_SUCCESS) {
    // The memory stays allocated: the queue may still bind it.
    REXLOG_ERROR("[native_x_renderer] could not bind memory to the guest memory buffer ({})", int(result));
    return false;
  }
  if (!bound) s.reset(s.device, 1, &s.fence);
  s.memory.push_back(memory);
  s.bytes += info.allocationSize;
  ++s.binds;
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  s.bind_ms += ms;
  s.bind_max_ms = std::max(s.bind_max_ms, ms);
  if (OwnShadersHeld()) {  // a race
    REXLOG_INFO("[nxr-bind] {} MB at {:#010x} took {:.2f} ms ({})", length_allocations,
                uint64_t(offset_allocations) << kSparseGranularityLog2, ms, bound ? "the GPU waits" : "waited here");
  }
  return true;
}

void GuestMemory::BindHeld() {
  if (!sparse_ || !REXCVAR_GET(native_x_renderer_sparse_bind_at_load)) return;
  RefCntAutoPtr<IRenderDeviceVk> vulkan(device_, IID_RenderDeviceVk);
  const auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(VulkanFunction("vkGetPhysicalDeviceMemoryProperties2"));
  if (!vulkan || !query) return;
  VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
  VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &budget};
  query(vulkan->GetVkPhysicalDevice(), &properties);
  const uint32_t heap = properties.memoryProperties.memoryTypes[sparse_->memory_type].heapIndex;
  // 0 where the driver does not tell.
  const uint64_t most = budget.heapBudget[heap], used = budget.heapUsage[heap], spare = most > used ? most - used : 0;
  if (spare < UINT64_C(1) << 30) {
    REXLOG_INFO("[nxr-bind] the track's memory is bound as it is used: {} MB to spare", spare >> 20);
    return;
  }
  const auto start = std::chrono::steady_clock::now();
  const uint64_t before = sparse_->bytes;
  const uint32_t blocks = kBufferSize >> kSparseGranularityLog2;
  constexpr uint32_t kStep = 0x10000;  // the smallest piece the game's physical memory is given in
  auto held = [&](uint32_t block) {
    for (uint32_t at = 0; at < UINT32_C(1) << kSparseGranularityLog2; at += kStep) {
      if (Allocated((block << kSparseGranularityLog2) + at, 1)) return true;
    }
    return false;
  };
  for (uint32_t block = 0; block < blocks; ++block) {
    uint32_t end = block;
    while (end < blocks && held(end)) ++end;
    if (end == block) continue;
    if (!AllocateSparseHostGpuMemoryRange(block, end - block)) break;
    block = end;
  }
  REXLOG_INFO("[nxr-bind] the track's memory is ready: {} MB more, {} MB in all, {:.1f} ms; {} MB to spare",
              (sparse_->bytes - before) >> 20, sparse_->bytes >> 20,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(), spare >> 20);
}

GuestMemory::GuestMemory(rex::memory::Memory& memory, IRenderDevice* device, IDeviceContext* context)
    : SharedMemory(memory), device_(device), context_(context) {}

GuestMemory::~GuestMemory() {
  stop_mapping_ = true;
  if (map_thread_.joinable()) map_thread_.join();
  if (trace_callback_) memory().UnregisterPhysicalMemoryInvalidationCallback(trace_callback_);
  if (copy_) rex::memory::DeallocFixed(copy_, kBufferSize, DeallocationType::kRelease);
  if (sparse_) {
    context_->WaitForIdle();
    buffer_.Release();
    for (VkDeviceMemory memory : sparse_->memory) sparse_->free(sparse_->device, memory, nullptr);
    sparse_->destroy_fence(sparse_->device, sparse_->fence, nullptr);
  }
}

bool GuestMemory::Initialize() {
  InitializeCommon();
  ReadTraceCvar();
  trace_callback_ = memory().RegisterPhysicalMemoryInvalidationCallback(TraceInvalidation, this);
  page_hashes_.assign(kBufferSize >> page_size_log2(), 0);
  page_writes_.assign(kBufferSize >> page_size_log2(), PageWrites{});
  checked_window_.assign(kBufferSize >> page_size_log2(), 0);
  page_uses_.assign(kBufferSize >> page_size_log2(), 0);
  copied_drawn_.assign(kBufferSize >> page_size_log2(), 0);
  if (!InitializeSparse()) {
    BufferDesc desc;
    desc.Name = "NativeXRenderer guest memory";
    desc.Size = uint64_t(kBufferSize) + kExtraSize;
    desc.Usage = USAGE_DEFAULT;
    desc.BindFlags = BIND_SHADER_RESOURCE | BIND_UNORDERED_ACCESS | BIND_INDEX_BUFFER;
    desc.Mode = BUFFER_MODE_RAW;
    device_->CreateBuffer(desc, nullptr, &buffer_);
  }
  REXLOG_INFO("[native_x_renderer] guest memory buffer: {}",
              sparse_ ? "device memory bound as it is used" : "512 MB of device memory");
  if (!buffer_) {
    REXLOG_ERROR("[native_x_renderer] could not create the {} MB guest memory buffer", kBufferSize >> 20);
    return false;
  }
  srv_ = buffer_->GetDefaultView(BUFFER_VIEW_SHADER_RESOURCE);
  uav_ = buffer_->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS);
  if (REXCVAR_GET(native_x_renderer_map_guest_memory)) MapAhead();
  // D110: address space only; the blocks the unwatched pages fall in are committed as they are first copied.
  copy_ = static_cast<uint8_t*>(
      rex::memory::AllocFixed(nullptr, kBufferSize, AllocationType::kReserve, PageAccess::kNoAccess));
  if (!copy_) {
    REXLOG_WARN("[native_x_renderer] could not reserve {} MB for the unwatched pages' copy: they are compared by hash",
                kBufferSize >> 20);
  }
  copy_committed_.assign(kBufferSize / kCopyCommitSize, false);
  copy_valid_.assign(kBufferSize >> page_size_log2(), false);
  compare_unwatched_ = copy_ && REXCVAR_GET(native_x_renderer_compare_unwatched);
  return true;
}

void GuestMemory::MapAhead() {
  // The first read of a page through this view costs about 1.1 us (the system maps it there, though the game wrote
  // it through another view): GH5's venue textures, 37.6 MB uploaded in one frame, spent 10.9 ms on it. Read here
  // once, 64 KB at a time, through a platform API: a page the SDK keeps without access (a range whose data comes
  // from the GPU) fails the read instead of raising the exception its handlers would take for the game's access;
  // a 64 KB block that fails is read page by page. Below normal priority, about 130 ms for 512 MB.
#if defined(_WIN32) || defined(__linux__)
  const uint8_t* base = memory().TranslatePhysical<const uint8_t*>(0);
  map_thread_ = std::thread([this, base] {
#ifdef _WIN32
    SetThreadDescription(GetCurrentThread(), L"NativeXRenderer guest memory mapping");
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    const HANDLE process = GetCurrentProcess();
    auto read = [process](const uint8_t* source, uint8_t* destination, size_t size) {
      SIZE_T bytes_read = 0;
      return ReadProcessMemory(process, source, destination, size, &bytes_read);
    };
#else
    pthread_setname_np(pthread_self(), "nxr-guest-map");
    const pid_t process = getpid();
    auto read = [process](const uint8_t* source, uint8_t* destination, size_t size) {
      iovec local{destination, size};
      iovec remote{const_cast<uint8_t*>(source), size};
      return process_vm_readv(process, &local, 1, &remote, 1, 0) == static_cast<ssize_t>(size);
    };
#endif
    const auto start = std::chrono::steady_clock::now();
    std::vector<uint8_t> block(0x10000);
    uint32_t unreadable = 0;
    for (uint32_t offset = 0; offset < kBufferSize && !stop_mapping_; offset += uint32_t(block.size())) {
      if (read(base + offset, block.data(), block.size())) continue;
      for (uint32_t page = 0; page < block.size(); page += UINT32_C(1) << page_size_log2()) {
        if (!read(base + offset + page, block.data(), 1)) ++unreadable;
      }
    }
    REXLOG_INFO("[native_x_renderer] guest memory mapped ahead in {:.0f} ms ({} pages without access) (D108)",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
                unreadable);
  });
#endif
}

bool GuestMemory::UploadRanges(const std::vector<std::pair<uint32_t, uint32_t>>& upload_page_ranges) {
  const uint32_t page_shift = page_size_log2();
  const uint32_t page_size = UINT32_C(1) << page_shift;
  // Diagnostic (native_x_renderer_trace_address): per traced page, what this request did: '.' not requested (valid),
  // 'U' copied, 'h' unchanged by hash, 'c' unchanged by the copy, 'w' checked in this window already.
  std::string trace_pages;
  uint32_t trace_first = 0;
  if (g_trace_start != g_trace_end) {
    trace_first = g_trace_start >> page_shift;
    trace_pages.assign(std::min<uint32_t>((g_trace_end - g_trace_start + page_size - 1) >> page_shift, 512), '.');
  }
  auto trace_mark = [&](uint32_t page, char c) {
    if (page >= trace_first && page - trace_first < trace_pages.size()) trace_pages[page - trace_first] = c;
  };
  for (const auto& [page_first, page_count] : upload_page_ranges) {
    for (uint32_t page = page_first; page < page_first + page_count; ++page) {
      page_uses_[page] |= texture_requests_ > 0 ? 1 : 2;
    }
    // Valid before the data is read, as the SDK does: a CPU write from now on invalidates the pages again. The
    // pages rewritten every frame are left invalid instead, unwatched (D97): every request hashes them.
    uint32_t valid_first = 0, valid_count = 0;
    bool valid_always = false;
    // Released memory is left invalid, as nothing would tell of the next write there.
    const bool allocated = Allocated(page_first << page_shift, page_count << page_shift);
    for (uint32_t page = page_first; page < page_first + page_count; ++page) {
      bool unwatched = KeepUnwatched(page) || (!allocated && !Allocated(page << page_shift, page_size));
      bool always = page_writes_[page].watching == Watching::kAlways;
      if (valid_count && (unwatched || always != valid_always)) {
        MakeValid(valid_first, valid_count, valid_always);
        valid_count = 0;
      }
      if (unwatched) continue;
      if (!valid_count) {
        valid_first = page;
        valid_always = always;
      }
      ++valid_count;
    }
    if (valid_count) MakeValid(valid_first, valid_count, valid_always);
    // The pages whose data is what the mirror holds are skipped; the others are copied in runs, the unwatched ones
    // through their copy on the CPU (D110). A CPU write while a page is checked invalidates it again, so a page
    // skipped here is checked again at its next use.
    uint32_t run_first = 0, run_count = 0;
    bool run_unwatched = false;
    auto upload_run = [&] {
      if (run_count && !(run_unwatched && UploadUnwatched(run_first, run_count))) Upload(run_first, run_count);
      run_count = 0;
    };
    for (uint32_t page = page_first; page < page_first + page_count; ++page) {
      PageWrites& writes = page_writes_[page];
      const bool unwatched = writes.watching == Watching::kUnwatched;
      if (unwatched && window_open_) {
        if (checked_window_[page] == window_) {  // checked in this window already (D98)
          trace_mark(page, 'w');
          upload_run();
          continue;
        }
        checked_window_[page] = window_;
      }
      const bool compared = unwatched && compare_unwatched_;
      bool unchanged;
      if (compared) {
        unchanged = UnwatchedUnchanged(page);
      } else {
        // A page never copied (or dropped) differs whatever its data: not hashed (D108).
        uint64_t hash = page_hashes_[page]
                            ? XXH3_64bits(memory().TranslatePhysical<const uint8_t*>(page << page_shift), page_size)
                            : 0;
        unchanged = hash && hash == page_hashes_[page];
      }
      if (unwatched) {
        unwatched_hashed_bytes_ += page_size;
        if (!unchanged) {
          writes.changed_frame = frame_;
        } else if (frame_ - writes.changed_frame >= watch_again_after_) {
          Watch(page);  // made valid at its next request
        }
      }
      trace_mark(page, unchanged ? (compared ? 'c' : 'h') : 'U');
      if (unchanged) {
        unchanged_bytes_ += page_size;
        upload_run();
        continue;
      }
      if (run_count && compared != run_unwatched) upload_run();
      if (!run_count) {
        run_first = page;
        run_unwatched = compared;
      }
      ++run_count;
    }
    upload_run();
  }
  if (!trace_pages.empty() && trace_pages.find_first_not_of('.') != std::string::npos) {
    REXLOG_INFO("[nxr-trace] frame {} upload{} {:#010x}: {}", frame_, texture_requests_ > 0 ? " (texture)" : "",
                trace_first << page_shift, trace_pages);
  }
  return true;
}

bool GuestMemory::UnwatchedUnchanged(uint32_t page) const {
  if (!copy_valid_[page]) return false;
  const uint32_t page_shift = page_size_log2();
  const uint32_t start = page << page_shift;
  return !std::memcmp(memory().TranslatePhysical<const uint8_t*>(start), copy_ + start, size_t(1) << page_shift);
}

bool GuestMemory::UploadUnwatched(uint32_t page_first, uint32_t page_count) {
  const uint32_t page_shift = page_size_log2();
  const uint32_t start = page_first << page_shift, length = page_count << page_shift;
  for (uint32_t block = start / kCopyCommitSize; block <= (start + length - 1) / kCopyCommitSize; ++block) {
    if (copy_committed_[block]) continue;
    if (!rex::memory::AllocFixed(copy_ + size_t(block) * kCopyCommitSize, kCopyCommitSize,
                                AllocationType::kCommit, PageAccess::kReadWrite)) {
      REXLOG_WARN("[native_x_renderer] could not commit memory for the unwatched pages' copy: they are compared by "
                  "hash from now on");
      rex::memory::DeallocFixed(copy_, kBufferSize, DeallocationType::kRelease);
      copy_ = nullptr;
      copy_committed_bytes_ = 0;
      compare_unwatched_ = false;
      return false;
    }
    copy_committed_[block] = true;
    copy_committed_bytes_ += kCopyCommitSize;
  }
  // As Upload's snapshot: the CPU may write the pages at any time, so the copy is what the mirror receives.
  std::memcpy(copy_ + start, memory().TranslatePhysical(start), length);
  context_->UpdateBuffer(buffer_, start, length, copy_ + start, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  for (uint32_t page = page_first; page < page_first + page_count; ++page) {
    copy_valid_[page] = true;
    copied_drawn_[page] = drawn_;
    // No hash of what the mirror holds now: once watched again, the page is copied at its first request.
    page_hashes_[page] = 0;
  }
  uploaded_bytes_ += length;
  ++copies_;
  ++total_copies_;
  in_read_state_ = false;
  return true;
}

bool GuestMemory::KeepUnwatched(uint32_t page) {
  PageWrites& writes = page_writes_[page];
  if (writes.watching == Watching::kAlways) return false;
  if (texture_requests_ > 0 || !unwatch_) {
    if (writes.watching == Watching::kUnwatched) {
      // The game's writes while it was unwatched told no watch: told now, for a texture there.
      Watch(page);
      MemoryInvalidationCallback(page << page_size_log2(), UINT32_C(1) << page_size_log2(), true);
    }
    if (texture_requests_ > 0) writes.watching = Watching::kAlways;
    return false;
  }
  if (writes.watching == Watching::kUnwatched) return true;
  // Invalid again within a few frames of being made valid: written again.
  bool again = writes.validated_frame && frame_ + 1 - writes.validated_frame <= written_again_within_;
  writes.in_a_row = again ? uint8_t(std::min(writes.in_a_row + 1, 255)) : 1;
  writes.validated_frame = frame_ + 1;
  if (writes.in_a_row < kUnwatchAfter) return false;
  writes.watching = Watching::kUnwatched;
  writes.changed_frame = frame_;
  ++unwatched_pages_;
  return true;
}

void GuestMemory::MakeValid(uint32_t page_first, uint32_t page_count, bool always_watched) {
  // The SDK widens the invalidation around a CPU write up to 256 KB (one fault for a buffer written from start to
  // end), but not across pages written by the GPU. Texture data and resolve destinations are marked so, though they
  // hold what guest memory does: the game rewrites single pages of a few small textures every frame, and their
  // widened invalidations made hundreds of texture pages around them be protected again and hashed every frame
  // (D97). The flag has no other use in the SDK.
  MakeRangeValid(page_first << page_size_log2(), page_count << page_size_log2(), always_watched);
}

void GuestMemory::Watch(uint32_t page) {
  PageWrites& writes = page_writes_[page];
  if (writes.watching == Watching::kUnwatched) --unwatched_pages_;
  writes.watching = Watching::kWatched;
  writes.in_a_row = 0;
  writes.validated_frame = 0;
  copy_valid_[page] = false;  // the mirror's data there is copied by Upload from now on (D110)
}

bool GuestMemory::Allocated(uint32_t start, uint32_t length) const {
  return length && start < kBufferSize &&
         memory().GetPhysicalHeap()->QueryRangeAccess(start, start + std::min(length, kBufferSize - start) - 1) !=
             PageAccess::kNoAccess;
}

void GuestMemory::ResolveWritten(uint32_t start, uint32_t length) {
  if (TraceOverlaps(start, length)) {
    REXLOG_INFO("[nxr-trace] frame {} resolve marked valid {:#010x} +{:#x}", frame_, start, length);
  }
  if (length && start < kBufferSize) {
    const uint32_t page_shift = page_size_log2();
    uint32_t last = std::min(start + (length - 1), kBufferSize - 1);
    for (uint32_t page = start >> page_shift; page <= last >> page_shift; ++page) {
      Watch(page);
      page_writes_[page].watching = Watching::kAlways;
    }
  }
  MakeRangeValid(start, length, true);
}

void GuestMemory::MemExportWritten(uint32_t start, uint32_t length) {
  if (!length || start >= kBufferSize) return;
  length = std::min(length, kBufferSize - start);
  if (TraceOverlaps(start, length)) {
    REXLOG_INFO("[nxr-trace] frame {} memexport wrote the mirror {:#010x} +{:#x}", frame_, start, length);
  }
  const uint32_t page_shift = page_size_log2();
  for (uint32_t page = start >> page_shift; page <= (start + length - 1) >> page_shift; ++page) {
    Watch(page);
    page_writes_[page].watching = Watching::kAlways;
    if (page < copy_valid_.size()) copy_valid_[page] = false;  // the CPU copy no longer matches
    // UFC3MONS 1.10: the hash recorded is of what the mirror held before the export. Kept, a later CPU write of that
    // same data (UFC 3's Career intro reloading pmov_ufn_pre's atlas where the created fighter's DXT compressor had
    // exported) found the page "unchanged" and left the export's data in the mirror: the tale of the tape in stripes.
    page_hashes_[page] = 0;
    checked_window_[page] = 0;
  }
  RangeWrittenByGpu(start, length);
}

void GuestMemory::EndFrame() {
  ++frame_;
  g_trace_frame = frame_;
  if (frame_ % 1800 == 0) {
    uint32_t textures = 0, other = 0, both = 0;
    for (uint8_t use : page_uses_) {
      textures += use == 1;
      other += use == 2;
      both += use == 3;
    }
    const uint32_t shift = 20 - page_size_log2();
    REXLOG_INFO("[native_x_renderer] guest memory buffer: frame {}: {} MB bound in {} binds ({:.1f} ms, max {:.2f}); "
                "uploaded so far: textures only {} MB, other only {} MB, both {} MB",
                frame_, sparse_ ? sparse_->bytes >> 20 : kBufferSize >> 20, sparse_ ? sparse_->binds : 0,
                sparse_ ? sparse_->bind_ms : 0.0, sparse_ ? sparse_->bind_max_ms : 0.0, textures >> shift,
                other >> shift, both >> shift);
  }
  ReadTraceCvar();
  unwatch_ = REXCVAR_GET(native_x_renderer_unwatch_rewritten);
  // D97's frame counts are 60 FPS's (D109): at 160 FPS GH5 rewrites most of its ring buffer's pages every 17 to 32
  // frames, which at 16 were never left unwatched. The frame's time, smoothed over about 64 frames, scales them (from
  // 1 to 4 times, 60 to 240 FPS).
  const auto now = std::chrono::steady_clock::now();
  if (last_frame_end_ != std::chrono::steady_clock::time_point{}) {
    const double ms = std::chrono::duration<double, std::milli>(now - last_frame_end_).count();
    if (ms > 0.0 && ms < 100.0) frame_ms_ += (ms - frame_ms_) / 64.0;
  }
  last_frame_end_ = now;
  const double scale = std::clamp(1000.0 / 60.0 / frame_ms_, 1.0, 4.0);
  written_again_within_ = uint32_t(std::lround(kWrittenAgainWithin * scale));
  watch_again_after_ = uint32_t(std::lround(kWatchAgainAfter * scale));
  compare_unwatched_ = copy_ && REXCVAR_GET(native_x_renderer_compare_unwatched);
}

bool GuestMemory::WriteIfChanged(IDeviceContext* context, uint32_t address, const uint8_t* data, uint32_t size) {
  if (!size || address >= kBufferSize || size > kBufferSize - address) return false;
  if (!std::memcmp(memory().TranslatePhysical(address), data, size)) return false;
  context->UpdateBuffer(buffer_, address, size, data, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  uploaded_bytes_ += size;
  ++copies_;
  ++total_copies_;
  in_read_state_ = false;
  // The mirror holds the old data there now: the next request copies the pages from guest memory again, hashes
  // or not.
  const uint32_t page_shift = page_size_log2();
  for (uint32_t page = address >> page_shift; page <= (address + size - 1) >> page_shift; ++page) {
    page_hashes_[page] = 0;
    copy_valid_[page] = false;
    checked_window_[page] = 0;
  }
  if (TraceOverlaps(address, size)) {
    REXLOG_INFO("[nxr-trace] frame {} inline draw restore wrote the mirror {:#010x} +{:#x}", frame_, address, size);
  }
  MemoryInvalidationCallback(address, size, true);
  return true;
}

void GuestMemory::Upload(uint32_t page_first, uint32_t page_count) {
  // The recorded hashes must be of the bytes the mirror receives, and the CPU may write the pages at any
  // time: copy them once, then hash and upload that copy.
  const uint32_t page_shift = page_size_log2();
  const uint32_t page_size = UINT32_C(1) << page_shift;
  uint32_t start = page_first << page_shift, length = page_count << page_shift;
  snapshot_.resize(length);
  std::memcpy(snapshot_.data(), memory().TranslatePhysical(start), length);
  for (uint32_t i = 0; i < page_count; ++i) {
    page_hashes_[page_first + i] = XXH3_64bits(snapshot_.data() + (size_t(i) << page_shift), page_size);
    copied_drawn_[page_first + i] = drawn_;
    copy_valid_[page_first + i] = false;  // the unwatched pages' copy no longer holds what the mirror does (D110)
  }
  context_->UpdateBuffer(buffer_, start, length, snapshot_.data(), RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  uploaded_bytes_ += length;
  ++copies_;
  ++total_copies_;
  in_read_state_ = false;
}

bool GuestMemory::WriteExtra(IDeviceContext* context, const uint8_t* data, uint32_t size) {
  if (extra_failed_ || size > kExtraSize) return false;
  if (!extra_bound_) {
    extra_bound_ = !sparse_ || AllocateSparseHostGpuMemoryRange(kBufferSize >> kSparseGranularityLog2,
                                                                kExtraSize >> kSparseGranularityLog2);
    extra_failed_ = !extra_bound_;
    if (extra_failed_) return false;
  }
  context->UpdateBuffer(buffer_, kBufferSize, size, data, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  in_read_state_ = false;
  return true;
}

bool GuestMemory::CopiedSinceDrawn(uint32_t address, uint32_t size, uint32_t frames) const {
  if (!size || address >= kBufferSize || size > kBufferSize - address) return false;
  const uint32_t page_shift = page_size_log2();
  for (uint32_t page = address >> page_shift; page <= (address + size - 1) >> page_shift; ++page) {
    if (drawn_ - copied_drawn_[page] <= frames) return true;
  }
  return false;
}

void GuestMemory::AppendMirrored(uint32_t address, uint32_t size, std::vector<uint8_t>& out) const {
  const uint32_t page_size = UINT32_C(1) << page_size_log2();
  for (const uint32_t end = address + size; address < end;) {
    const uint32_t length = std::min(end, (address & ~(page_size - 1)) + page_size) - address;
    const uint8_t* data = copy_ && copy_valid_[address >> page_size_log2()]
                              ? copy_ + address
                              : memory().TranslatePhysical<const uint8_t*>(address);
    out.insert(out.end(), data, data + length);
    address += length;
  }
}

void GuestMemory::PrepareForRead(IDeviceContext* context) {
  if (in_read_state_) return;
  StateTransitionDesc barrier{buffer_, RESOURCE_STATE_UNKNOWN,
                              RESOURCE_STATE_SHADER_RESOURCE | RESOURCE_STATE_INDEX_BUFFER,
                              STATE_TRANSITION_FLAG_UPDATE_STATE};
  context->TransitionResourceStates(1, &barrier);
  in_read_state_ = true;
}

}  // namespace native_x_renderer
