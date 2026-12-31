// NativeXRenderer - guest shaders, translated to SPIR-V by the SDK and loaded as DiligentCore shaders (internal).
//
// A guest shader is its microcode, as the last IM_LOAD before a draw gave it to the GPU (state.h). It is
// identified by a hash of the microcode, analyzed once (the SDK's Shader::AnalyzeUcode), and translated
// once per modification: the bits the draw state adds to the microcode (host vertex shader type,
// interpolators, user clip planes, depth mode...), which the SDK's SpirvShaderTranslator turns into
// different SPIR-V. The SPIR-V's resources are bound by name (draw.cpp).
//
// Analysis happens on the render thread, when a draw first uses the microcode: it is quick, and the draw
// needs its results to choose the modification. Translation and the DiligentCore shader are made on
// worker threads, each with its own translator (D34): a draw whose shader is not ready yet is skipped, as
// one whose pipeline is still compiling (D28).

#pragma once

#include <rex/graphics/pipeline/shader/spirv.h>
#include <rex/graphics/pipeline/shader/spirv_translator.h>
#include <rex/string/buffer.h>

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <unordered_set>
#include <utility>
#include <vector>

#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "SPIRVPack.hpp"
#include "Shader.h"
#include "internal.h"
#include "scale.h"
#include "spirv_patch.h"

namespace native_x_renderer {

class PipelineStorage;

class ShaderCache {
 public:
  ShaderCache();
  ~ShaderCache();

  // `scale_in_constants`: the translations read the scale they revert from the system constants (D128), so one
  // translation serves every render scale and each draw gives its own (DrawPath::FillSystemConstants); otherwise
  // `scale`, the render scale (D37), is written into each translation. `worker_count`: the translating threads
  // (0: the game's two; the pipeline preparation tool, D129, takes more).
  bool Initialize(Diligent::IRenderDevice* device, const RenderScale& scale, bool scale_in_constants,
                  unsigned worker_count = 0);

  // The render thread's translator, for the default modifications (it translates nothing).
  rex::graphics::SpirvShaderTranslator& translator() { return *translator_; }
  bool clip_distance() const { return features_.clip_distance; }
  const rex::graphics::SpirvShaderTranslator::Features& features() const { return features_; }

  // The guest shader with this microcode (big-endian dwords, as in guest memory), analyzed. Created on
  // first use. nullptr if the SDK could not analyze it (logged once); `new_failure` (optional) is set when
  // that happened in this call.
  rex::graphics::SpirvShader* Get(rex::graphics::xenos::ShaderType type, const uint32_t* ucode, uint32_t dwords,
                                  bool* new_failure = nullptr);
  // The same, with the microcode's XXH3 already known (the state tracker hashes a program once per load; the
  // draws then skip it, D68).
  rex::graphics::SpirvShader* Get(rex::graphics::xenos::ShaderType type, const uint32_t* ucode, uint32_t dwords,
                                  uint64_t hash, bool* new_failure);

  // The host shader of one translation of a guest shader. The first call queues the translation for a
  // worker thread. nullptr with `pending` set until the worker finished; nullptr without it if the
  // translation or the shader creation failed (logged once).
  // A pixel shader of the port's own (MarkOwn): the one with the values SetOwnValues gave written into it. While that
  // is not ready and `old` is given, the last one that was, and `old` set.
  Diligent::IShader* GetHostShader(rex::graphics::SpirvShader& shader, uint64_t modification, bool& pending, bool* old = nullptr);
  // c224 and c225 of the port's own shaders, but for the seconds in c224.w, which are still read. True when they changed.
  bool SetOwnValues(const std::array<float, 8>& values);
  // `fixed`: the constants its text has the numbers of, five words each: which one, and its four floats.
  void MarkOwn(uint64_t hash, const std::vector<uint32_t>& fixed) { own_hashes_.emplace(hash, fixed); }
  const std::vector<uint32_t>* Fixed(uint64_t hash) const {
    const auto own = own_hashes_.find(hash);
    return own == own_hashes_.end() ? nullptr : &own->second;
  }
  bool IsOwn(const rex::graphics::SpirvShader& shader) const;
  static constexpr uint8_t kOwnType = 0x80;  // with the type of a stored shader: it is one of those
  // A pixel shader with the answers to what it asks the draw's constants (spirv::AskedWords) written into it, for one that is ready.
  // What it asks: null when it asks nothing, or is not one of these.
  const std::vector<spirv::AskedWord>* Asked(const Diligent::IShader* shader) const;
  Diligent::IShader* Answered(const Diligent::IShader* shader, const std::vector<uint32_t>& answers, bool& pending);
  // The host shaders of an own one with other values, the newest first: to draw with until the pipeline of the new values is there.
  void OlderOwn(rex::graphics::SpirvShader& shader, uint64_t modification, std::vector<Diligent::IShader*>& older) const;
  // Hydro Thunder: those with values that are not today's, and what was made of them; then, with nothing pointing to them any more,
  // destroyed. Each text is in memory twice, 540 MB for a change of the effects. Empty while one of them is still being made.
  std::unordered_set<const Diligent::IShader*> Outdated() const;
  void DropOutdated();
  // Of those with answers, the ones no pipeline was made of or is left of: destroyed, and how many.
  uint32_t DropUnused(const std::unordered_set<const Diligent::IShader*>& used);
  // The SPIR-V kept for shaders with today's values or none, and with others: bytes.
  std::pair<uint64_t, uint64_t> TextBytes() const;
  // The motion vertex shader of a translation whose host shader is ready (spirv::MakeMotionVertexShader,
  // D48), made on a worker thread the same way. Its motion outputs are at these locations.
  static constexpr uint32_t kMotionPreviousLocation = 30, kMotionCurrentLocation = 31;
  Diligent::IShader* GetMotionShader(rex::graphics::SpirvShader& shader, uint64_t modification, bool& pending);

  // An analyzed shader already in the cache, nullptr if not (or if its analysis failed).
  rex::graphics::SpirvShader* Find(rex::graphics::xenos::ShaderType type, uint64_t hash) const;
  // New shaders are recorded there (D42).
  void SetStorage(PipelineStorage* storage) { storage_ = storage; }

  size_t count() const { return shaders_.size(); }

  // Analyses (render thread), and translations with their DiligentCore shaders (worker threads), since
  // the last call.
  struct Times {
    internal::CreationTime analysis, translation;
  };
  Times TakeTimes();

 private:
  enum : uint32_t { kPending, kReady, kFailed };
  struct HostShader {
    std::atomic<uint32_t> state{kPending};
    Diligent::RefCntAutoPtr<Diligent::IShader> shader;  // written by the worker before state
    std::vector<spirv::AskedWord> asked;                // so is this: of a pixel shader that asks something
    uint64_t bytes = 0;                                 // and this: its text, which DiligentCore keeps packed
  };
  struct AnsweredShader : HostShader {
    const HostShader* source;
    std::vector<uint32_t> answers;
  };
  std::vector<std::unique_ptr<AnsweredShader>> answered_;
  const HostShader* HostOf(const Diligent::IShader* shader) const;
  struct Job {
    rex::graphics::Shader::Translation* translation;
    HostShader* host;
    bool motion;  // the motion vertex shader of a translation already made
    const std::array<float, 8>* fold = nullptr;  // the values of c224 and c225 to write into it, with
    const std::vector<uint32_t>* fixed = nullptr;  // those of its text (MarkOwn)
    bool translated = false;                     // the translation's SPIR-V is there already
    AnsweredShader* answered = nullptr;          // no translation: this one made from its source
  };

  void Worker();
  void Translate(rex::graphics::SpirvShaderTranslator& translator, const Job& job);
  void MakeMotionShader(const Job& job);
  void MakeAnswered(AnsweredShader& shader);
  // On the workers: a translation's SPIR-V that is read again later, packed meanwhile.
  void KeepText(rex::graphics::Shader::Translation* translation);
  std::vector<uint32_t> KeptText(const rex::graphics::Shader::Translation* translation);
  // The scale the translations revert, as Initialize was told (D128).
  void ConfigureScale(rex::graphics::SpirvShaderTranslator& translator) const;

  Diligent::IRenderDevice* device_ = nullptr;
  rex::graphics::SpirvShaderTranslator::Features features_;
  RenderScale scale_;
  bool scale_in_constants_ = true;
  PipelineStorage* storage_ = nullptr;
  std::unique_ptr<rex::graphics::SpirvShaderTranslator> translator_;
  rex::string::StringBuffer disassembly_buffer_;
  // nullptr for a shader the analysis failed on. Render thread only; a worker reads only the analysis of
  // the shader its translation belongs to, which no longer changes.
  std::map<std::pair<uint64_t, uint32_t>, std::unique_ptr<rex::graphics::SpirvShader>> shaders_;
  // By translation. Render thread only; a worker writes the HostShader of its job.
  std::unordered_map<const rex::graphics::Shader::Translation*, std::unique_ptr<HostShader>> host_shaders_;
  std::unordered_map<const rex::graphics::Shader::Translation*, std::unique_ptr<HostShader>> motion_shaders_;
  // The port's own: by translation, one for each set of values it was drawn with, the last used at the end.
  std::unordered_map<uint64_t, std::vector<uint32_t>> own_hashes_;
  struct Own { const std::array<float, 8>* values; std::unique_ptr<HostShader> host; };
  std::unordered_map<const rex::graphics::Shader::Translation*, std::vector<Own>> own_shaders_;
  std::mutex texts_mutex_;
  std::unordered_map<const rex::graphics::Shader::Translation*, Diligent::SPIRVPack> texts_;
  std::deque<std::array<float, 8>> own_values_;  // the workers read them: they stay where they are
  const std::array<float, 8>* own_now_ = nullptr;

  // The workers. The destructor takes no lock (at process exit a worker may have been terminated holding
  // one): workers wake up on their own to see `shutdown_`.
  std::vector<std::thread> workers_;
  std::mutex jobs_mutex_;
  std::condition_variable jobs_cv_;
  std::deque<Job> jobs_;
  std::atomic<bool> shutdown_{false};

  std::mutex times_mutex_;
  Times times_;
};

}  // namespace native_x_renderer
