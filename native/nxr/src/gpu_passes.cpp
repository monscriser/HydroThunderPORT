// NativeXRenderer - see gpu_passes.h.

#include "gpu_passes.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <fmt/format.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "GraphicsAccessories.hpp"
#include "Query.h"
#include "RefCntAutoPtr.hpp"
#include "Texture.h"

REXCVAR_DEFINE_BOOL(native_x_renderer_gpu_passes, false, "NativeXRenderer",
                    "Diagnostic: the GPU time of each kind of pass is logged every 600 frames (read when the renderer "
                    "starts)");

REXCVAR_DEFINE_INT32(native_x_renderer_gpu_passes_by_shader, 0, "NativeXRenderer",
                     "Diagnostic: native_x_renderer_gpu_passes measures the draws of each pixel shader apart: 1 always, 2 in every "
                     "other 600 frames, logged as nxr-gpu-shaders");

namespace native_x_renderer::gpu_passes {

using namespace Diligent;

namespace {
constexpr uint32_t kMaxPasses = 2400;
struct Pending {
  const char* kind;
  TextureDesc desc;
};
struct Total {
  double ms = 0.0;
  uint32_t passes = 0;
  uint64_t pixels = 0, vertices = 0, triangles = 0;
};
std::vector<RefCntAutoPtr<IQuery>> g_queries, g_counts;
std::vector<Pending> g_passes;
std::map<std::string, Total> g_totals;
uint32_t g_frame = 0, g_sampled = 0, g_counted = 0, g_dropped = 0;
bool g_by_shader = false;
bool g_recording = false, g_waiting = false, g_counting = false;
const char* g_kind = nullptr;
ITextureView* g_target = nullptr;

void Read() {
  for (size_t i = 0; i < g_passes.size(); ++i) {
    IQuery* query = g_counting ? g_counts[i] : g_queries[i];
    QueryDataDuration data;
    QueryDataPipelineStatistics count;
    if (!(g_counting ? query->GetData(&count, sizeof(count), true) : query->GetData(&data, sizeof(data), true) && data.Frequency)) {
      query->Invalidate();
      ++g_dropped;
      continue;
    }
    const TextureDesc& d = g_passes[i].desc;
    Total& total = g_totals[fmt::format("{} {}x{} {} {}x", g_passes[i].kind, d.Width, d.Height,
                                        GetTextureFormatAttribs(d.Format).Name, d.SampleCount)];
    if (g_counting) {
      total.pixels += count.PSInvocations;
      total.vertices += count.VSInvocations;
      total.triangles += count.ClippingPrimitives;
      continue;
    }
    total.ms += double(data.Duration) * 1000.0 / double(data.Frequency);
    ++total.passes;
  }
  g_passes.clear();
  g_waiting = false;
  ++(g_counting ? g_counted : g_sampled);
}

void Log() {
  if (!g_sampled) return;
  std::vector<std::pair<std::string, Total>> sorted(g_totals.begin(), g_totals.end());
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });
  double sum = 0.0;
  const char* const tag = g_by_shader ? "shaders" : "passes";  // the sums of the two are not to be mixed: more passes cost more
  for (const auto& [name, total] : sorted) sum += total.ms;
  REXLOG_INFO("[nxr-gpu-{}] frame {}: {:.3f} ms per frame over {} frames, {} passes unread", tag, g_frame,
              sum / g_sampled, g_sampled, g_dropped);
  for (size_t i = 0; i < std::min<size_t>(sorted.size(), 60); ++i) {
    REXLOG_INFO("[nxr-gpu-{}]   {:.3f} ms in {:.1f} passes: {}", tag, sorted[i].second.ms / g_sampled,
                double(sorted[i].second.passes) / g_sampled, sorted[i].first);
  }
  std::erase_if(sorted, [](const auto& s) { return !s.second.vertices; });
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.second.pixels > b.second.pixels; });
  for (size_t i = 0; g_counted && i < std::min<size_t>(sorted.size(), 60); ++i) {
    const Total& t = sorted[i].second;
    REXLOG_INFO("[nxr-gpu-{}] counted: {:.3f} million pixels, {:.1f} thousand vertices, {:.1f} thousand triangles: {}",
                tag, double(t.pixels) / 1e6 / g_counted, double(t.vertices) / 1e3 / g_counted, double(t.triangles) / 1e3 / g_counted, sorted[i].first);
  }
  g_totals.clear();
  g_sampled = g_counted = g_dropped = 0;
}
}  // namespace

bool ByShader() { return g_by_shader; }

uint32_t QueryCount() { return REXCVAR_GET(native_x_renderer_gpu_passes) ? kMaxPasses : 0; }

void BeginFrame(IRenderDevice* device, IDeviceContext* context) {
  static const bool enabled = QueryCount() != 0;
  if (!enabled) return;
  ++g_frame;
  if (g_waiting && g_frame % 30 == 15) Read();
  if (g_frame % 600 == 0) Log();
  const int32_t apart = REXCVAR_GET(native_x_renderer_gpu_passes_by_shader);
  if (g_frame % 600 == 0 || g_frame == 1) g_by_shader = apart == 1 || (apart == 2 && g_frame / 600 % 2 == 1);
  if (g_frame % 30 || g_waiting) return;
  if (g_queries.empty()) {
    g_queries.resize(kMaxPasses);
    for (auto& query : g_queries) {
      QueryDesc desc;
      desc.Name = "NativeXRenderer pass time";
      desc.Type = QUERY_TYPE_DURATION;
      device->CreateQuery(desc, &query);
      if (!query) return;
    }
    if (device->GetDeviceInfo().Features.PipelineStatisticsQueries) {
      g_counts.resize(kMaxPasses);
      for (auto& query : g_counts) {
        QueryDesc desc;
        desc.Name = "NativeXRenderer pass counts";
        desc.Type = QUERY_TYPE_PIPELINE_STATISTICS;
        device->CreateQuery(desc, &query);
        if (!query) break;
      }
    }
    REXLOG_INFO("[nxr-gpu-passes] pixel counts: {}", g_counts.empty() ? "not on this graphics card" : g_counts.back() ? "on" : "refused");
  }
  if (!g_queries.back()) return;
  g_counting = g_frame % 60 == 30;
  if (g_counting && (g_counts.empty() || !g_counts.back())) return;
  g_recording = true;
  g_kind = nullptr;
  g_target = nullptr;
}

void EndFrame(IDeviceContext* context) {
  if (!g_recording) return;
  if (g_counting) context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  if (!g_passes.empty()) context->EndQuery((g_counting ? g_counts : g_queries)[g_passes.size() - 1]);
  g_recording = false;
  g_waiting = true;
}

bool Pass(IDeviceContext* context, const char* kind, ITextureView* target) {
  if (!g_recording || !target || (kind == g_kind && target == g_target) || g_passes.size() >= kMaxPasses) return false;
  auto& queries = g_counting ? g_counts : g_queries;
  if (g_counting) context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  if (!g_passes.empty()) context->EndQuery(queries[g_passes.size() - 1]);
  g_kind = kind;
  g_target = target;
  g_passes.push_back({kind, target->GetTexture()->GetDesc()});
  context->BeginQuery(queries[g_passes.size() - 1]);
  return g_counting;
}

}  // namespace native_x_renderer::gpu_passes
