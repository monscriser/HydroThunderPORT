// NativeXRenderer - see shaders.h.

#include "shaders.h"

#include "device.h"
#include "pipelines.h"
#include "spirv_patch.h"
#include "storage.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <fmt/format.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <exception>
#include <fstream>
#include <string>
#include <vector>

#include <xxhash.h>

REXCVAR_DEFINE_BOOL(native_x_renderer_fx_fold, true, "NativeXRenderer", "The levels of the effects written into the shaders that have them, so that what is off costs nothing");
REXCVAR_DEFINE_STRING(native_x_renderer_dump_spirv, "", "NativeXRenderer",
                      "UFC3MONS diagnostic: an existing folder to write each translated shader's SPIR-V into");

REXCVAR_DEFINE_INT32(native_x_renderer_keep_tracks, 3, "NativeXRenderer",
                     "The pipelines of the last races kept in memory; older ones are let go in the menus and made again from the driver's cache. 0: all of them, for good");
REXCVAR_DEFINE_INT32(native_x_renderer_answered_at_once, 2, "NativeXRenderer",
                     "How many pipelines of native_x_renderer_answered compile at a time, 0 no limit").range(0, 64);
REXCVAR_DEFINE_BOOL(native_x_renderer_known_products, true, "NativeXRenderer",
                    "The guest's products (0 times anything is 0) in the form the drivers have one instruction for");
REXCVAR_DEFINE_STRING(native_x_renderer_dump_answered, "", "NativeXRenderer",
                      "Diagnostic: an existing folder for the SPIR-V of native_x_renderer_answered, to be weighed by tools/shaders/amd");
REXCVAR_DEFINE_INT32(native_x_renderer_answered, 2, "NativeXRenderer",
                     "Pixel shaders with what is the same for the whole draw written into them (texture formats, swizzles, bools): "
                     "0 off, 1 on, 2 with plain texture reads too").range(0, 2);

namespace native_x_renderer {

using namespace Diligent;
namespace rg = rex::graphics;

namespace {

// The SDK's analysis throws on some invalid microcode and dereferences null on other (a texture fetch
// whose filter has no name): the access violation becomes a failure here, like the exceptions (which
// the filter lets through to the caller's catch).
bool AnalyzeProtected(rg::Shader& shader, rex::string::StringBuffer& disassembly) {
#if defined(_WIN32) && defined(_MSC_VER)  // UFC3MONS: MinGW clang has no __try/__except
  __try {
    shader.AnalyzeUcode(disassembly);
    return true;
  } __except (_exception_code() == 0xC0000005u ? 1 /* EXCEPTION_EXECUTE_HANDLER */
                                                : 0 /* EXCEPTION_CONTINUE_SEARCH */) {
    return false;
  }
#else
  shader.AnalyzeUcode(disassembly);
  return true;
#endif
}

}  // namespace

ShaderCache::ShaderCache() = default;

ShaderCache::~ShaderCache() {
  shutdown_.store(true, std::memory_order_release);
  jobs_cv_.notify_all();
  for (std::thread& worker : workers_) {
    if (worker.joinable()) worker.join();
  }
}

bool ShaderCache::Initialize(IRenderDevice* device, const RenderScale& scale, bool scale_in_constants,
                             unsigned worker_count) {
  device_ = device;
  scale_ = scale;
  scale_in_constants_ = scale_in_constants;
  // What the device created by device.cpp has. DiligentCore enables no cull distances, and NativeXRenderer sets texture swizzles in the shader (system constants) rather
  // than in image views. Memory export (vertex and pixel stores) is not used by POTCAWE; off for now.
  features_ = rg::SpirvShaderTranslator::Features(false);
  const auto& info = device->GetDeviceInfo();
  if (info.APIVersion >= Version{1, 2}) {
    features_.spirv_version = spv::Spv_1_5;
  } else if (info.APIVersion >= Version{1, 1}) {
    features_.spirv_version = spv::Spv_1_3;
  }
  features_.max_storage_buffer_range = UINT32_MAX;  // one binding for the whole 512 MB
  features_.full_draw_index_uint32 = true;
  features_.image_view_format_swizzle = false;
  // UFC3MONS: memory export from pixel shaders (UFC 3's created-fighter DXT compressor), when the device enables
  // pixel shader stores (device.cpp asks for them); vertex shader stores stay off.
  features_.fragment_stores_and_atomics = info.Features.PixelUAVWritesAndAtomics == DEVICE_FEATURE_STATE_ENABLED;
  // Alpha to coverage on targets with one sample: the translator applies its 2x2 dither through the shader's sample
  // mask, which it writes only with sample rate shading (D138).
  features_.sample_rate_shading = SampleRateShadingEnabled(device);
  // User clip planes: the game cuts what it draws for a reflection at the water level.
  features_.clip_distance = ClipDistanceEnabled(device);
  REXLOG_INFO("[native_x_renderer] user clip planes {}", features_.clip_distance ? "on" : "off: the device has no clip distances");
  REXLOG_INFO("[native_x_renderer] sample rate shading {}: alpha to coverage on 1x targets {}",
              features_.sample_rate_shading ? "on" : "off",
              features_.sample_rate_shading ? "dithers in 2x2 as on the console (D138)" : "is off");
  translator_ = std::make_unique<rg::SpirvShaderTranslator>(features_, true, true, false);
  ConfigureScale(*translator_);
  // Two workers: a level load translates about a hundred shaders at up to 2.7 ms each, and the game's
  // threads and DiligentCore's four pipeline compilation threads (D28) need the cores at the same time.
  if (!worker_count) worker_count = std::thread::hardware_concurrency() >= 4 ? 2 : 1;
  for (unsigned i = 0; i < worker_count; ++i) workers_.emplace_back([this] { Worker(); });
  return true;
}

void ShaderCache::ConfigureScale(rg::SpirvShaderTranslator& translator) const {
  if (scale_in_constants_) {
    // Read from the system constants (the SDK's recomp change 73, D128): the translation is the same at every scale.
    translator.SetDynamicResolutionScale(true);
  } else {
    // Written into the translation, where the shaders read pixel positions and resolved textures (change 30).
    translator.SetFractionalResolutionScale(scale_.x, scale_.y);
  }
}

ShaderCache::Times ShaderCache::TakeTimes() {
  std::lock_guard<std::mutex> lock(times_mutex_);
  Times times = times_;
  times_ = {};
  return times;
}

rg::SpirvShader* ShaderCache::Get(rg::xenos::ShaderType type, const uint32_t* ucode, uint32_t dwords,
                                  bool* new_failure) {
  return Get(type, ucode, dwords, XXH3_64bits(ucode, size_t(dwords) * sizeof(uint32_t)), new_failure);
}

rg::SpirvShader* ShaderCache::Get(rg::xenos::ShaderType type, const uint32_t* ucode, uint32_t dwords, uint64_t hash,
                                  bool* new_failure) {
  if (new_failure) *new_failure = false;
  auto key = std::make_pair(hash, uint32_t(type));
  auto it = shaders_.find(key);
  if (it != shaders_.end()) return it->second.get();
  auto start = std::chrono::steady_clock::now();
  auto shader = std::make_unique<rg::SpirvShader>(type, hash, ucode, dwords);
  std::string error;
  try {
    if (!AnalyzeProtected(*shader, disassembly_buffer_)) error = "access violation";
  } catch (const std::exception& e) {
    // The SDK's disassembly throws on what it cannot name (an unknown vertex format, for one).
    error = e.what();
  }
  // UFC3MONS: microcode with an unknown texture fetch opcode (the SDK names it tfetch_invalid instead of crashing
  // in its disassembly, which AnalyzeProtected does not catch without MSVC's __try): not a program, a failure.
  if (error.empty() && shader->ucode_disassembly().find("tfetch_invalid") != std::string::npos) {
    error = "malformed microcode (unknown texture fetch opcode)";
  }
  // UFC3MONS: an exec past the end of the microcode (the analysis stopped there instead of reading past it).
  if (error.empty() && shader->is_ucode_malformed()) {
    error = "malformed microcode (instructions past its end)";
  }
  if (!error.empty()) {
    REXLOG_ERROR("[native_x_renderer] {} shader {:016X} ({} dwords): analysis failed: {}",
                 type == rg::xenos::ShaderType::kVertex ? "vertex" : "pixel", hash, dwords, error);
    disassembly_buffer_.Reset();
    shader.reset();
    if (new_failure) *new_failure = true;
  }
  {
    std::lock_guard<std::mutex> lock(times_mutex_);
    times_.analysis.Add(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }
  if (shader && storage_) storage_->AddShader(uint8_t(uint8_t(type) | (type == rg::xenos::ShaderType::kPixel && own_hashes_.count(hash) ? kOwnType : 0)), hash, ucode, dwords);
  return shaders_.emplace(key, std::move(shader)).first->second.get();
}

rg::SpirvShader* ShaderCache::Find(rg::xenos::ShaderType type, uint64_t hash) const {
  auto it = shaders_.find(std::make_pair(hash, uint32_t(type)));
  return it != shaders_.end() ? it->second.get() : nullptr;
}

bool ShaderCache::IsOwn(const rg::SpirvShader& shader) const {
  return !own_hashes_.empty() && shader.type() == rg::xenos::ShaderType::kPixel && own_hashes_.count(shader.ucode_data_hash());
}

bool ShaderCache::SetOwnValues(const std::array<float, 8>& values) {
  std::array<float, 8> now = values;
  now[3] = 0;
  if (own_now_ && *own_now_ == now) return false;
  auto known = std::find(own_values_.begin(), own_values_.end(), now);
  if (known == own_values_.end()) known = own_values_.insert(own_values_.end(), now);
  own_now_ = &*known;
  return true;
}

void ShaderCache::OlderOwn(rg::SpirvShader& shader, uint64_t modification, std::vector<IShader*>& older) const {
  older.clear();
  const auto all = own_shaders_.find(shader.GetOrCreateTranslation(modification));
  if (all == own_shaders_.end()) return;
  for (auto own = all->second.rbegin(); own != all->second.rend(); ++own) {
    if (own->values != own_now_ && own->host->state.load(std::memory_order_acquire) == kReady) older.push_back(own->host->shader.RawPtr());
  }
}

std::unordered_set<const IShader*> ShaderCache::Outdated() const {
  std::unordered_set<const IShader*> old;
  std::unordered_set<const HostShader*> hosts;
  for (const auto& [translation, all] : own_shaders_) {
    const bool there = std::any_of(all.begin(), all.end(), [this](const Own& o) { return o.values == own_now_ && o.host->state.load(std::memory_order_acquire) == kReady; });
    for (const Own& own : all) {
      const uint32_t state = own.host->state.load(std::memory_order_acquire);
      if (state == kPending) return {};
      if (!there || own.values == own_now_ || state != kReady) continue;
      old.insert(own.host->shader.RawPtr());
      hosts.insert(own.host.get());
    }
  }
  for (const auto& answered : answered_) {
    if (!hosts.count(answered->source)) continue;
    const uint32_t state = answered->state.load(std::memory_order_acquire);
    if (state == kPending) return {};
    if (state == kReady) old.insert(answered->shader.RawPtr());
  }
  return old;
}

void ShaderCache::DropOutdated() {
  std::unordered_set<const HostShader*> hosts;
  for (auto& [translation, all] : own_shaders_) {
    const bool there = std::any_of(all.begin(), all.end(), [this](const Own& o) { return o.values == own_now_ && o.host->state.load(std::memory_order_acquire) == kReady; });
    if (!there) continue;
    for (const Own& own : all) if (own.values != own_now_ && own.host->state.load(std::memory_order_acquire) == kReady) hosts.insert(own.host.get());
  }
  std::erase_if(answered_, [&](const auto& answered) { return hosts.count(answered->source) != 0; });
  for (auto& [translation, all] : own_shaders_) std::erase_if(all, [&](const Own& own) { return hosts.count(own.host.get()) != 0; });
}

uint32_t ShaderCache::DropUnused(const std::unordered_set<const IShader*>& used) {
  return uint32_t(std::erase_if(answered_, [&](const auto& answered) {
    return answered->state.load(std::memory_order_acquire) == kReady && !used.count(answered->shader.RawPtr());
  }));
}

void ShaderCache::KeepText(rg::Shader::Translation* translation) {
  const std::vector<uint8_t>& binary = translation->translated_binary();
  SPIRVPack pack = SPIRVPack::Make(reinterpret_cast<const uint32_t*>(binary.data()), binary.size() / 4);
  translation->ReleaseTranslatedBinary();
  std::lock_guard<std::mutex> lock(texts_mutex_);
  texts_[translation] = std::move(pack);
}

std::vector<uint32_t> ShaderCache::KeptText(const rg::Shader::Translation* translation) {
  const SPIRVPack* pack;
  {
    std::lock_guard<std::mutex> lock(texts_mutex_);
    pack = &texts_[translation];  // it stays where it is, and does not change
  }
  return pack->Open();
}

std::pair<uint64_t, uint64_t> ShaderCache::TextBytes() const {
  std::pair<uint64_t, uint64_t> bytes{};
  const auto of = [](const HostShader& host) { return host.state.load(std::memory_order_acquire) == kReady ? host.bytes : 0; };
  for (const auto& [translation, host] : host_shaders_) bytes.first += of(*host);
  for (const auto& answered : answered_) bytes.first += of(*answered);
  for (const auto& [translation, all] : own_shaders_) for (const Own& own : all) (own.values == own_now_ ? bytes.first : bytes.second) += of(*own.host);
  return bytes;
}

IShader* ShaderCache::GetHostShader(rg::SpirvShader& shader, uint64_t modification, bool& pending, bool* old) {
  rg::Shader::Translation* translation = shader.GetOrCreateTranslation(modification);
  if (own_now_ && IsOwn(shader) && REXCVAR_GET(native_x_renderer_fx_fold)) {
    auto& all = own_shaders_[translation];
    pending = false;
    auto own = std::find_if(all.begin(), all.end(), [this](const Own& o) { return o.values == own_now_; });
    if (own == all.end()) {
      const uint32_t first = all.empty() ? uint32_t(kReady) : all.front().host->state.load(std::memory_order_acquire);
      if (first == kFailed) return nullptr;
      // The first one makes the translation the others start from: none before it is done.
      if (first == kPending) {
        pending = true;
        return nullptr;
      }
      if (all.empty() && storage_) storage_->AddTranslation(uint8_t(shader.type()), shader.ucode_data_hash(), modification);
      const bool translated = !all.empty();
      all.push_back({own_now_, std::make_unique<HostShader>()});
      own = all.end() - 1;
      {
        std::lock_guard<std::mutex> lock(jobs_mutex_);
        jobs_.push_back({translation, own->host.get(), false, own_now_, Fixed(shader.ucode_data_hash()), translated});
      }
      jobs_cv_.notify_one();
    }
    const uint32_t state = own->host->state.load(std::memory_order_acquire);
    if (state == kReady) return own->host->shader.RawPtr();
    if (old) {
      for (auto other = all.rbegin(); other != all.rend(); ++other) {
        if (other->host->state.load(std::memory_order_acquire) != kReady) continue;
        *old = true;
        return other->host->shader.RawPtr();
      }
    }
    pending = state == kPending;
    return nullptr;
  }
  auto it = host_shaders_.find(translation);
  if (it == host_shaders_.end()) {
    // New: to a worker. The translation's shader is analyzed and stays as it is; the queue's lock makes
    // the analysis visible to the worker.
    it = host_shaders_.emplace(translation, std::make_unique<HostShader>()).first;
    if (storage_) storage_->AddTranslation(uint8_t(shader.type()), shader.ucode_data_hash(), modification);
    {
      std::lock_guard<std::mutex> lock(jobs_mutex_);
      jobs_.push_back({translation, it->second.get(), false});
    }
    jobs_cv_.notify_one();
  }
  uint32_t state = it->second->state.load(std::memory_order_acquire);
  pending = state == kPending;
  return state == kReady ? it->second->shader.RawPtr() : nullptr;
}

const ShaderCache::HostShader* ShaderCache::HostOf(const IShader* shader) const {
  for (const auto& [translation, host] : host_shaders_) {
    if (host->state.load(std::memory_order_acquire) == kReady && host->shader.RawPtr() == shader) return host.get();
  }
  for (const auto& [translation, all] : own_shaders_) {
    for (const Own& own : all) if (own.host->state.load(std::memory_order_acquire) == kReady && own.host->shader.RawPtr() == shader) return own.host.get();
  }
  return nullptr;
}

const std::vector<spirv::AskedWord>* ShaderCache::Asked(const IShader* shader) const {
  const HostShader* host = HostOf(shader);
  return host && !host->asked.empty() ? &host->asked : nullptr;
}

IShader* ShaderCache::Answered(const IShader* shader, const std::vector<uint32_t>& answers, bool& pending) {
  const HostShader* source = HostOf(shader);
  pending = false;
  if (!source) return nullptr;
  auto it = std::find_if(answered_.begin(), answered_.end(), [&](const auto& a) { return a->source == source && a->answers == answers; });
  if (it == answered_.end()) {
    answered_.push_back(std::make_unique<AnsweredShader>());
    it = answered_.end() - 1;
    (*it)->source = source;
    (*it)->answers = answers;
    {
      std::lock_guard<std::mutex> lock(jobs_mutex_);
      jobs_.push_back({nullptr, nullptr, false, nullptr, nullptr, false, it->get()});
    }
    jobs_cv_.notify_one();
  }
  const uint32_t state = (*it)->state.load(std::memory_order_acquire);
  pending = state == kPending;
  return state == kReady ? (*it)->shader.RawPtr() : nullptr;
}

IShader* ShaderCache::GetMotionShader(rg::SpirvShader& shader, uint64_t modification, bool& pending) {
  pending = false;
  rg::Shader::Translation* translation = shader.GetOrCreateTranslation(modification);
  auto host = host_shaders_.find(translation);
  if (host == host_shaders_.end() || host->second->state.load(std::memory_order_acquire) != kReady) return nullptr;
  auto it = motion_shaders_.find(translation);
  if (it == motion_shaders_.end()) {
    // The translation is finished (its host shader is ready): the worker only reads its SPIR-V.
    it = motion_shaders_.emplace(translation, std::make_unique<HostShader>()).first;
    {
      std::lock_guard<std::mutex> lock(jobs_mutex_);
      jobs_.push_back({translation, it->second.get(), true});
    }
    jobs_cv_.notify_one();
  }
  uint32_t state = it->second->state.load(std::memory_order_acquire);
  pending = state == kPending;
  return state == kReady ? it->second->shader.RawPtr() : nullptr;
}

void ShaderCache::Worker() {
  SetThreadRole(true);
  rg::SpirvShaderTranslator translator(features_, true, true, false);
  ConfigureScale(translator);
  while (!shutdown_.load(std::memory_order_acquire)) {
    Job job;
    {
      std::unique_lock<std::mutex> lock(jobs_mutex_);
      // Woken by new jobs, and every 50 ms to see a shutdown (the destructor does not lock).
      jobs_cv_.wait_for(lock, std::chrono::milliseconds(50),
                        [this] { return !jobs_.empty() || shutdown_.load(std::memory_order_acquire); });
      if (jobs_.empty()) continue;
      job = jobs_.front();
      jobs_.pop_front();
    }
    auto start = std::chrono::steady_clock::now();
    if (job.answered) {
      MakeAnswered(*job.answered);
    } else if (job.motion) {
      MakeMotionShader(job);
    } else {
      Translate(translator, job);
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::lock_guard<std::mutex> lock(times_mutex_);
    times_.translation.Add(ms);
  }
}

// On a worker thread: the translation's SPIR-V, then its DiligentCore shader (DiligentCore creates device
// objects from any thread).
void ShaderCache::Translate(rg::SpirvShaderTranslator& translator, const Job& job) {
  rg::Shader::Translation* translation = job.translation;
  const rg::Shader& shader = translation->shader();
  uint64_t modification = translation->modification();
  bool vertex = shader.type() == rg::xenos::ShaderType::kVertex;
  auto finish = [&](uint32_t state) { job.host->state.store(state, std::memory_order_release); };
  bool translated = false;
  if (job.translated) translated = true;
  else try {
    translated = translator.TranslateAnalyzedShader(*translation);
  } catch (const std::exception& e) {
    REXLOG_ERROR("[native_x_renderer] translation threw: {}", e.what());
  }
  if (!translated) {
    REXLOG_ERROR("[native_x_renderer] {} shader {:016X} (modification {:016X}): translation failed",
                 vertex ? "vertex" : "pixel", shader.ucode_data_hash(), modification);
    return finish(kFailed);
  }
  if (!translation->is_valid()) return finish(kFailed);
  // The translator writes no OpSource, which DiligentCore requires (D18).
  std::vector<uint32_t> kept;
  if (job.translated) kept = KeptText(translation);
  const std::vector<uint8_t>& binary = translation->translated_binary();
  const uint32_t* words = job.translated ? kept.data() : reinterpret_cast<const uint32_t*>(binary.data());
  size_t word_count = job.translated ? kept.size() : binary.size() / 4;
  std::vector<uint32_t> folded;
  if (job.fold) {
    const auto& map = shader.constant_register_map();
    std::vector<spirv::KnownConstant> known;
    auto add = [&](uint32_t constant, const void* values, uint32_t keep) {
      const uint32_t place = map.GetPackedFloatConstantIndex(constant);
      if (place == UINT32_MAX) return;
      std::memcpy(known.emplace_back(spirv::KnownConstant{place, {}, keep}).values, values, 16);
    };
    add(224, job.fold->data(), 8);  // the seconds go on
    add(225, job.fold->data() + 4, 0);
    for (size_t i = 0; job.fixed && i + 5 <= job.fixed->size(); i += 5) add((*job.fixed)[i], &(*job.fixed)[i + 1], 0);
    folded = spirv::FoldFloatConstants(words, word_count, known);
    if (!folded.empty()) words = folded.data(), word_count = folded.size();
  }
  std::vector<uint32_t> spirv = spirv::PrepareForDiligent(words, word_count);
  if (REXCVAR_GET(native_x_renderer_known_products)) {
    uint32_t changed = 0;
    if (std::vector<uint32_t> known = spirv::KnownProducts(spirv.data(), spirv.size(), changed); !known.empty()) spirv = std::move(known);
    if (static std::atomic<int> told{0}; told.fetch_add(1) == 0) REXLOG_INFO("[nxr-products] {} products of the first shader in the form the drivers know", changed);
  }
  // D131: the textures and samplers named by their place, for the game pipelines' one resource signature (a shader
  // with more than it has keeps the translator's names, and its pipelines their own layout).
  if (ResourceSignatureOn()) {
    const uint32_t stage = vertex ? 0 : 1;
    spirv::NamePositionally(spirv, kTexturesSet[stage], kSignaturePrefix[stage], kSignatureTextures[stage],
                            kSignatureSamplers[stage]);
  }

  if (!vertex && REXCVAR_GET(native_x_renderer_answered)) {
    job.host->asked = spirv::AskedWords(spirv.data(), spirv.size());
  }

  if (const std::string& dir = REXCVAR_GET(native_x_renderer_dump_spirv); !dir.empty()) {
    // UFC3MONS diagnostic: the SPIR-V handed to the driver, as <dir>/<VS|PS>_<ucode hash>_<modification>.spv.
    std::ofstream out(fmt::format("{}/{}_{:016X}_{:016X}.spv", dir, vertex ? "VS" : "PS", shader.ucode_data_hash(),
                                  modification),
                      std::ios::binary);
    out.write(reinterpret_cast<const char*>(spirv.data()), std::streamsize(spirv.size() * 4));
  }
  std::string name = std::string(vertex ? "VS " : "PS ") + std::to_string(shader.ucode_data_hash()) + " mod " +
                     std::to_string(modification);
  ShaderCreateInfo create_info;
  create_info.Desc.Name = name.c_str();
  create_info.Desc.ShaderType = vertex ? SHADER_TYPE_VERTEX : SHADER_TYPE_PIXEL;
  create_info.Desc.UseCombinedTextureSamplers = false;
  create_info.EntryPoint = "main";
  create_info.ByteCode = spirv.data();
  create_info.ByteCodeSize = spirv.size() * 4;
  device_->CreateShader(create_info, &job.host->shader);
  if (!job.host->shader) {
    REXLOG_ERROR("[native_x_renderer] {}: DiligentCore did not accept the SPIR-V ({} bytes)", name, spirv.size() * 4);
    return finish(kFailed);
  }
  job.host->bytes = spirv.size() * 4;
  // DiligentCore keeps the SPIR-V; the translator's is only read again for a motion vertex shader, or for other values.
  if (!job.translated) {
    if (vertex || job.fold) KeepText(translation);
    else translation->ReleaseTranslatedBinary();
  }
  finish(kReady);
}

// On a worker thread.
void ShaderCache::MakeAnswered(AnsweredShader& shader) {
  const HostShader& source = *shader.source;
  // The text DiligentCore keeps, word for word that of a pixel shader (it writes in vertex shaders only): no second one of ours.
  // Opened for this thread, until it asks for another.
  const void* text = nullptr;
  Uint64 size = 0;
  source.shader->GetBytecode(&text, size);
  const std::vector<uint32_t> spirv = spirv::AnswerWords(static_cast<const uint32_t*>(text), size_t(size / 4), source.asked, shader.answers,
                                                         REXCVAR_GET(native_x_renderer_answered) > 1);
  const std::string name = std::string(source.shader->GetDesc().Name) + " answered";
  if (const std::string folder = REXCVAR_GET(native_x_renderer_dump_answered); !folder.empty() && !spirv.empty()) {
    static std::atomic<uint32_t> count{0};
    std::string file = source.shader->GetDesc().Name;
    for (char& c : file) if (!std::isalnum(uint8_t(c))) c = '_';
    std::ofstream(folder + "/" + file + "-" + std::to_string(count++) + ".spv", std::ios::binary).write(reinterpret_cast<const char*>(spirv.data()), std::streamsize(spirv.size() * 4));
  }
  if (!spirv.empty()) {
    ShaderCreateInfo create_info;
    create_info.Desc.Name = name.c_str();
    create_info.Desc.ShaderType = SHADER_TYPE_PIXEL;
    create_info.Desc.UseCombinedTextureSamplers = false;
    create_info.EntryPoint = "main";
    create_info.ByteCode = spirv.data();
    create_info.ByteCodeSize = spirv.size() * 4;
    device_->CreateShader(create_info, &shader.shader);
    shader.bytes = spirv.size() * 4;
  }
  if (!shader.shader) REXLOG_ERROR("[native_x_renderer] {}: not made", name);
  shader.state.store(shader.shader ? kReady : kFailed, std::memory_order_release);
}

// On a worker thread: the motion vertex shader from a finished translation's SPIR-V (D48).
void ShaderCache::MakeMotionShader(const Job& job) {
  const rg::Shader::Translation* translation = job.translation;
  auto finish = [&](uint32_t state) { job.host->state.store(state, std::memory_order_release); };
  const std::vector<uint32_t> text = KeptText(translation);
  std::vector<uint32_t> motion =
      spirv::MakeMotionVertexShader(text.data(), text.size(),
                                    kMotionPreviousLocation, kMotionCurrentLocation);
  if (motion.empty()) {
    // Not an error: the shader has no float constants, for one. Its draws get the camera's motion.
    REXLOG_DEBUG("[native_x_renderer] VS {:016X} (modification {:016X}): no motion vertex shader",
                 translation->shader().ucode_data_hash(), translation->modification());
    return finish(kFailed);
  }
  std::vector<uint32_t> spirv = spirv::PrepareForDiligent(motion.data(), motion.size());
  std::string name = "Motion VS " + std::to_string(translation->shader().ucode_data_hash()) + " mod " +
                     std::to_string(translation->modification());
  ShaderCreateInfo create_info;
  create_info.Desc.Name = name.c_str();
  create_info.Desc.ShaderType = SHADER_TYPE_VERTEX;
  create_info.Desc.UseCombinedTextureSamplers = false;
  create_info.EntryPoint = "main";
  create_info.ByteCode = spirv.data();
  create_info.ByteCodeSize = spirv.size() * 4;
  device_->CreateShader(create_info, &job.host->shader);
  if (!job.host->shader) {
    REXLOG_ERROR("[native_x_renderer] {}: DiligentCore did not accept the SPIR-V ({} bytes)", name, spirv.size() * 4);
    return finish(kFailed);
  }
  finish(kReady);
}

}  // namespace native_x_renderer
