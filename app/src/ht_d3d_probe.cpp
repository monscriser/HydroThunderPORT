#include <atomic>
#include <cstdint>

#include <rex/hook.h>
#include <rex/logging.h>
#if HT_D3D_OBSERVER_PROBE
#include <rex/system/interfaces/graphics.h>
#include "ht_d3d_probe.h"
#endif

#include "hydrothunder_init.h"

namespace {

constexpr std::uint32_t kReportInterval = 120;
std::atomic<std::uint32_t> presents{};
std::atomic<std::uint64_t> inline_vertices{};
std::atomic<std::uint64_t> inline_indexed{};
std::atomic<std::uint64_t> buffered_vertices{};
std::atomic<std::uint64_t> buffered_indexed{};
#if HT_D3D_OBSERVER_PROBE
std::atomic<std::uint64_t> observed_draws{};
std::atomic<std::uint64_t> issued_draws{};

void CountDraw(void*, const rex::system::GpuDrawInfo& info) {
  observed_draws.fetch_add(1, std::memory_order_relaxed);
  if (info.issued) {
    issued_draws.fetch_add(1, std::memory_order_relaxed);
  }
}
#endif

}  // namespace

// These hooks count entry points while the Xenos plugin executes the original
// code. Inline draw arguments and completion are verified by the later observer.
#define HT_COUNT_D3D_CALL(address, counter)                     \
  REX_EXTERN(rex_original_sub_##address);                       \
  REX_HOOK_RAW(sub_##address) {                                  \
    counter.fetch_add(1, std::memory_order_relaxed);             \
    rex_original_sub_##address(ctx, base);                      \
  }

HT_COUNT_D3D_CALL(822D6010, inline_vertices)
HT_COUNT_D3D_CALL(822D64A8, inline_indexed)
HT_COUNT_D3D_CALL(822D69C0, buffered_vertices)
HT_COUNT_D3D_CALL(822D6DB0, buffered_indexed)

#undef HT_COUNT_D3D_CALL

REX_EXTERN(rex_original_sub_822D2298);
REX_HOOK_RAW(sub_822D2298) {
  rex_original_sub_822D2298(ctx, base);
  const auto count = presents.fetch_add(1, std::memory_order_relaxed) + 1;
  if (count % kReportInterval != 0) {
    return;
  }
  REXLOG_WARN("[ht-d3d-probe] presents={} inline_vertices={} inline_indexed={} "
              "buffered_vertices={} buffered_indexed={}",
              count, inline_vertices.load(std::memory_order_relaxed),
              inline_indexed.load(std::memory_order_relaxed),
              buffered_vertices.load(std::memory_order_relaxed),
              buffered_indexed.load(std::memory_order_relaxed));
#if HT_D3D_OBSERVER_PROBE
  REXLOG_WARN("[ht-d3d-observer] presents={} packets={} issued={}", count,
              observed_draws.load(std::memory_order_relaxed),
              issued_draws.load(std::memory_order_relaxed));
#endif
}

#if HT_D3D_OBSERVER_PROBE
void ht::AttachD3dObserverProbe(rex::system::IGraphicsSystem* graphics) {
  const bool attached = graphics && graphics->SetDrawObserver(&CountDraw, nullptr);
  REXLOG_WARN("[ht-d3d-observer] attached={}", attached);
}
#endif
