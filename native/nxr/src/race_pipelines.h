// NativeXRenderer - Hydro Thunder: the stored pipelines that stay after their compilation (PipelineCache::Park).
//
// The ones the game first draws with during a race, not while it loads: a burst of them made again from the cache took
// 11 ms at a start. RacePipelineKey of each, collected on the 11 tracks with native_x_renderer_log_race_pipelines.

#pragma once

#include <algorithm>
#include <cstdint>
#include <iterator>

#include <xxhash.h>

#include "storage.h"

namespace native_x_renderer {

inline constexpr uint64_t kRacePipelines[] = {
#include "race_pipelines.inc"
};

// The record's hash, the same for every antialiasing.
inline uint64_t RacePipelineKey(PipelineStorage::PipelineRecord record) {
  record.state.vertex_shader = nullptr;
  record.state.pixel_shader = nullptr;
  record.state.samples = 0;
  return XXH3_64bits(&record, sizeof(record));
}

inline bool IsRacePipeline(const PipelineStorage::PipelineRecord& record) {
  return std::binary_search(std::begin(kRacePipelines), std::end(kRacePipelines), RacePipelineKey(record));
}

}  // namespace native_x_renderer
