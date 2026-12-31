// NativeXRenderer - guest draws on DiligentCore (internal).
//
// A draw call (DrawIndexedVertices, DrawVertices...) returns; the state tracker holds the GPU state the
// draw runs with (D12). DrawPath draws it on the host, as the SDK's Vulkan command processor does in
// IssueDraw, with the SDK's own pieces where they are backend-independent:
//   - shaders: the last microcode loaded, translated to SPIR-V by the SDK (shaders.h);
//   - primitives and indices: the SDK's PrimitiveProcessor (primitives.h);
//   - vertex and index data: the guest memory mirror (guest_memory.h), uploaded as pages change;
//   - viewport, scissor, depth and color normalization, system constants: the SDK's draw utilities and a
//     port of UpdateSystemConstantValues;
//   - fixed-function state: a DiligentCore pipeline (pipelines.h);
//   - textures: the SDK's TextureCache (guest_textures.h), resolved textures and placeholders (textures.h).
// Render targets are the host targets of the surfaces the D3D device has bound (targets.h).

#pragma once

#include <rex/graphics/pipeline/shader/spirv_translator.h>
#include <rex/graphics/util/draw.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <span>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "Buffer.h"
#include "DeviceContext.h"
#include "internal.h"
#include "RefCntAutoPtr.hpp"
#include "TextureView.h"
#include "camera_vote.h"
#include "motion.h"
#include "pipelines.h"
#include "scale.h"
#include "state.h"
#include <rex/graphics/primitive_processor.h>
#include "textures.h"

namespace rex::graphics {
class RegisterFile;
}  // namespace rex::graphics
namespace rex::memory {
class Memory;
}  // namespace rex::memory

namespace native_x_renderer {

class Device;
struct DrawContext;
class GuestMemory;
class GuestTextures;
class PipelineCache;
class PipelineStorage;
class Primitives;
class ResolvedTextures;
class ShaderCache;
class Textures;
struct HostTarget;

// A track is loaded (HoldOwnShaders).
bool OwnShadersHeld();
void WaitOwnShaders(uint32_t most_ms);

class DrawPath {
 public:
  DrawPath();
  ~DrawPath();

  // `registers`: the renderer's copy of the register file (D71), which outlives the draw path.
  // `storage`: where the shaders and pipelines are kept between runs, a path without extension (D42);
  // empty for none.
  bool Initialize(Device& device, rex::graphics::RegisterFile& registers, rex::memory::Memory& memory,
                  ResolvedTextures& resolved, const RenderScale& scale, const std::filesystem::path& storage);

  // Guest memory a draw reads that the game may have reused since the draw was captured (D71): an inline draw's
  // vertices and indices, in the command buffer. `data` holds them as they were.
  struct Copy {
    uint32_t address = 0;  // GPU address
    const uint8_t* data = nullptr;
    uint32_t size = 0;
  };
  // Draws a finished draw call with its programs and the copies of its inline data. `targets`: the host targets
  // of the surfaces the device has bound (RT0-3, then depth), null where none. `tiled`: inside
  // BeginTiling/EndTiling, where the per-tile window registers are not in the tracker; the draw covers every tile
  // once, the targets being of their size (D60).
  bool Draw(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
            std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets, bool tiled, bool occlusion_query_open = false);

  // What decides the depth a draw writes: its vertex shader with what it reads, its indices, its place on the screen.
  // 0: more than that (a pixel shader that discards, tessellation). `mesh`: of what is drawn, wherever it stands.
  struct DepthKeys {
    uint64_t all = 0, mesh = 0;
    explicit operator bool() const { return all; }
  };
  DepthKeys DepthKey(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                    const HostTarget& depth, bool tiled);

  // Uploads ahead (D98): a draw whose own requests copied (ending the render pass) calls `callback` before it
  // draws, which looks at the draws queued behind it: AddDrawRanges adds the guest memory ranges a draw reads as
  // vertices and indices, `regs` being its registers, if its vertex shader has been analyzed already (a new one is
  // analyzed at its draw); then UploadAhead requests them all at once, so that their copies are recorded with the
  // draw's own, and the draws find their data uploaded.
  // Per stage: goes up when its float constants are written; the third: when another register changes (ApplyRecord).
  std::array<uint64_t, 3> constants_version{};
  void SetUploadAhead(void (*callback)()) { upload_ahead_ = callback; }
  void AddDrawRanges(const StateTracker::Program& vertex_program, const rex::graphics::RegisterFile& regs,
                     std::vector<std::pair<uint32_t, uint32_t>>& ranges);
  void UploadAhead(const std::vector<std::pair<uint32_t, uint32_t>>& ranges, uint32_t draws);
  // The window UploadAhead opened is over: the next command was not in it.
  void EndAheadWindow();

  // After the frame was presented.
  // `drawn`: the main view was drawn, its draws are what the next frame's motion is measured from.
  void EndFrame(bool drawn = true);
  // The game waits for the pipelines of the port's own shaders (WaitOwnShaders). From the poller, on the renderer's thread.
  void PrepareWhileWaited();
  // Something else bound render targets (a clear, a resolve, Present): the next draw binds its own again, sets
  // its viewport and scissor again (DiligentCore resets the viewport with the render targets, D81), and commits
  // its shader resources again (D82: the other work committed its own, or submitted the command buffer).
  void TargetsChanged() {
    bound_valid_ = false;
    viewport_valid_ = false;
    committed_ = nullptr;
  }
  // The address of a depth resolve whose words (D64) the draws since the last call read, 0 if none (D113).
  uint32_t TakePackedRead();
  // UFC3MONS: the base addresses of the textures the last draw's pixel shader sampled with point filtering (min and
  // mag), for the feedback rule (renderer.cpp, D-UFC1).
  const std::vector<uint32_t>& point_sampled() const { return point_sampled_; }
  // The next draws are a 2D layer kept at the game's aspect ratio (native_x_renderer::SetGameAspectBox, D43).
  // The next draw leaves its color out, and the pixel shader too where that only tests nothing (shadow_depth.h).
  void SetDepthOnly(bool on) { depth_only_ = on; }
  void SetAspectBox(bool on) { aspect_box_ = on; }
  // The next draws are the main 3D view's (D47): those into targets of this guest size are shifted by the
  // jitter, in host pixels.
  // The depth range of the last jittered draw's viewport (z of the near plane, of the far plane): reversed
  // when near is above far, as in games that clear depth to 0.
  float jittered_z_min() const { return jittered_z_[0]; }
  float jittered_z_max() const { return jittered_z_[1]; }
  void SetSceneScaled(bool on) { scene_scaled_ = on; }
  void SetScale(const RenderScale& scale) { scale_ = scale; }
  // Draws left out for want of a shader or pipeline since the log's last look.
  uint32_t skipped_now() const { return stats_.translating + stats_.compiling + stats_.steady_skipped; }
  void SetJitter(bool on, float x, float y, uint32_t guest_width, uint32_t guest_height) {
    jitter_on_ = on;
    jitter_[0] = x;
    jitter_[1] = y;
    jitter_size_[0] = guest_width;
    jitter_size_[1] = guest_height;
  }
  // The motion of objects that move on their own (D48, motion.h): the jittered draws that write depth are
  // matched with the last frame's, and those that moved are kept for DrawObjectMotion.
  void SetMotionView(uint32_t view) { motion_view_ = view; }
  void SetObjectMotion(bool on) { object_motion_on_ = on; }
  // The camera's reprojection by a vote of the same draws (D118, camera_vote.h): each offers the matrix its
  // world-view-projection gives from this frame's clip space to the last frame's.
  void SetCameraVote(bool on) { camera_vote_on_ = on; }
  // The main 3D view found from the draws (D119): while waiting, the first draw into a target of the jitter's size that
  // writes depth with a perspective matrix in its vertex constants starts it (it and the next ones are jittered, as
  // after SetJitter(true), when `jitter`). TakeSceneStarted: whether a draw started it since the last call.
  void SetSceneStart(bool waiting, bool jitter) {
    waiting_for_scene_ = waiting;
    jitter_scene_ = jitter;
  }
  bool TakeSceneStarted() {
    bool started = scene_started_;
    scene_started_ = false;
    return started;
  }
  // The perspective matrix of the draw that started it (column form: clip = m x position), its world-view-projection:
  // the camera's planes and field of view for frame generation (D124).
  const Mat4d& scene_start_matrix() const { return scene_start_matrix_; }
  // The effects (effects.h): the matrix of the frame's first draw of the scene's size with a perspective one.
  void SeekCamera(uint32_t width, uint32_t height) { camera_size_[0] = width; camera_size_[1] = height; }
  bool TakeCamera(Mat4d& matrix) const { matrix = camera_matrix_; return camera_found_; }
  // The vote of the main view's draws since the last call (column form: last clip = r x this clip), and starts the
  // next. False when no draw offered one. The winner is also kept for DrawObjectMotion (D120).
  bool TakeCameraVote(Mat4d& reprojection, uint32_t& votes, uint32_t& offers) {
    bool voted = camera_vote_.Result(reprojection, votes, offers);
    camera_vote_.Begin();
    camera_winner_valid_ = voted;
    if (voted) camera_winner_ = reprojection;
    return voted;
  }
  // The next draw waits for its shaders' translation and its pipeline instead of being skipped (D101): a draw into
  // an offscreen target, which may be drawn once and resolved (a mask, a blurred copy of the scene).
  void SetWaitForPipelines(bool on, bool steady_pass) {
    wait_for_pipelines_ = on;
    steady_pass_ = steady_pass;
  }
  // Pixel shaders that filter a square resolved map themselves (Hydro Thunder Hurricane's shadow cascades: four point
  // samples a texel apart, blended by frac(uv * size)), with its size and 1 / size in the x of two consecutive float
  // constants, which ones depending on the shader: they get the host's size, as with the constants below.
  void SetShadowFilterSizes(bool on) { shadow_filter_sizes_ = on; }
  // Pixel constants c224 and c225, which only the shaders changed by the app use (Enhanced Graphics, ht_fx_shaders.h).
  void SetEffectConstants(const std::array<float, 8>& values);
  std::array<float, 8> effect_constants_{};
  // The port's own shaders (OwnShader) as this thread knows them: 1, water 2.
  std::unordered_map<uint64_t, uint32_t> own_shaders_;
  uint64_t own_fixed_checked_ = 0, own_fixed_wrong_ = 0;  // native_x_renderer_fx_fold_verify
  uint32_t own_version_ = 0;
  void KnowOwn();
  // The pipeline with this draw's answers in its pixel shader, once there is one (native_x_renderer_answered).
  Pipeline& Answered(Pipeline& pipeline, const PipelineState& state, const rex::graphics::RegisterFile& regs);
  std::vector<uint32_t> answers_;
  std::vector<Pipeline*> answering_;  // those not compiled yet
  uint32_t answered_made_ = 0, answered_draws_ = 0, answered_not_ = 0;
  // The sun's way (0-2) and the eye (4-6) of this frame's water, whose shader has them in c226 and c227; more than one eye: split screen.
  std::array<float, 8> scene_view_{};
  uint32_t scene_views_ = 0;
  Mat4d scene_view_matrix_{};
  bool scene_view_draw_ = false;
  // How far the water is at each point of the picture (metres ahead, kNoWater where there is none), from its own draws made
  // again: a track has water at several heights, and none of them goes on past its shore. Half the picture's size.
  static constexpr float kNoWater = 60000.0f;
  Diligent::RefCntAutoPtr<Diligent::ITexture> water_map_;
  Diligent::RefCntAutoPtr<Diligent::IShader> water_map_shader_;
  uint32_t last_first_index_ = 0;  // of the draw just made
  bool water_map_on_ = false, water_map_drawn_ = false;
  void DrawWaterMap(const PipelineState& state, const rex::graphics::SpirvShader& vertex_shader, const HostTarget& target,
                    const Diligent::Viewport& viewport, uint32_t vertex_count, bool indexed, Diligent::VALUE_TYPE index_type);
  void SetWaterMap(bool on) { water_map_on_ = on; }
  // This frame's, once; null: no water was drawn.
  Diligent::ITexture* TakeWaterMap() { return std::exchange(water_map_drawn_, false) ? water_map_.RawPtr() : nullptr; }
  bool TakeSceneView(std::array<float, 8>& view, Mat4d& matrix) {
    view = scene_view_; matrix = scene_view_matrix_;
    if (scene_views_) std::copy_n(&view[4], 3, scene_eye_before_.begin()), scene_eye_known_ = true;
    return std::exchange(scene_views_, 0) != 0;
  }
  bool SceneViewSeen() const { return scene_views_ != 0; }
  uint32_t scene_views_other_ = 0;  // the draws of water left out: another camera's
  std::array<float, 3> scene_eye_before_{};
  bool scene_eye_known_ = false;
  // The float constants that hold a texture's size (Profile::texture_size_constants, D93).
  void SetTextureSizeConstants(const Profile::TextureSizeConstant* constants, uint32_t count) {
    texture_size_constants_ = std::span(constants, count);
  }
  // Draws the motion of the kept draws into `motion` (kMotionVectorFormat), where their depth equals
  // `depth`'s (the depth-stencil view of the main view's depth target), over the camera's motion. Returns
  // how many were drawn. Binds its own targets (the next draw binds its own again).
  uint32_t DrawObjectMotion(Diligent::ITextureView* motion, Diligent::ITextureView* depth);

  struct Stats {
    uint32_t draws = 0, drawn = 0, no_targets = 0, failed = 0;
    uint32_t translating = 0;  // skipped: a shader was still being translated (D34)
    uint32_t compiling = 0;    // skipped: their pipeline was still compiling (D28)
    // Draws that waited for their shaders or pipeline instead (D101), and how long.
    uint32_t waited = 0;
    double waited_ms = 0.0, max_waited_ms = 0.0;
    uint32_t steady_skipped = 0;  // D126: draws of passes drawn frame after frame skipped instead of waiting
    // Texture bindings: resolved, guest, placeholders, and placeholders for the other dimension's binding.
    uint32_t textures_resolved = 0, textures_guest = 0, textures_placeholder = 0, textures_other_dimension = 0;
    uint32_t copies = 0;  // buffer copies (guest memory pages, converted indices)
    // Texture and sampler variables set, and draws that committed their shader resources (D82); binding sets
    // created, and kept now (D111).
    uint32_t bindings_set = 0, committed = 0;
    uint32_t binding_sets_created = 0, binding_sets_kept = 0;
    // Inline draws whose data the game had reused by the time they were drawn, restored from their copy (D71).
    uint32_t inline_restored = 0;
    // Object motion (D48): main view draws matched with the last frame's, of those the ones that moved,
    // and their motion draws drawn; those that moved with the camera only, left to the camera's motion (D120).
    uint32_t motion_matched = 0, motion_moved = 0, motion_drawn = 0, motion_camera = 0;
    uint64_t uploaded_bytes = 0;
    uint64_t unchanged_bytes = 0;  // requested again, not copied: unchanged (D35)
    // Guest memory pages rewritten every frame, left unwatched: compared at each request (D97), how many now, and
    // the memory their copy on the CPU takes (D110).
    uint64_t unwatched_hashed_bytes = 0;
    uint32_t unwatched_pages = 0;
    uint64_t unwatched_copy_bytes = 0;
    // Uploads ahead (D98): the batches requested and the draws they covered.
    uint32_t ahead_batches = 0, ahead_draws = 0;
    // Shader analyses and pipelines (render thread), translations with their host shaders (worker threads).
    internal::CreationTime analyses, translations, pipelines;
  };
  Stats TakeStats();
  // Totals for the log.
  size_t shader_count() const;
  size_t pipeline_count() const;
  // Guest texture loads since the start.
  uint64_t texture_loads() const;
  uint64_t texture_loaded_bytes() const;
  uint64_t texture_loads_unchanged() const;
  uint64_t texture_loads_written() const;  // loads the game wrote over meanwhile (1.10)
  uint64_t textures_unsupported() const;
  // Guest textures on the host now: count and bytes.
  uint64_t texture_count() const;
  uint64_t texture_host_bytes() const;

  // Hydro Thunder: the stored pipelines, before the game's first picture. Creates more of them and tells how many of
  // `total` are compiled; false once all are.
  bool Prepare(uint32_t& done, uint32_t& total);
  // The pipeline cache written now: a player who leaves early keeps what was compiled.
  void SavePrepared() { SavePipelineCache(); }
  // Whether this card, with this driver, already made them in an earlier run (the driver's binaries are kept beside).
  bool PreparedBefore() const;
  void RememberPrepared() const;
  void PrepareStored();

 private:
  bool DrawInternal(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                    std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets,
                    bool occlusion_query_open);
  // ShaderCache::Get and GetHostShader through the caches below (D81).
  rex::graphics::SpirvShader* FindShader(rex::graphics::xenos::ShaderType type, const StateTracker::Program& program,
                                         bool* new_failure);
  Diligent::IShader* FindHostShader(rex::graphics::SpirvShader& shader, uint64_t modification, bool& pending);
  // The stored shaders and pipelines (D42): read, then the pipelines created as their shaders get ready.
  void OpenStorage(const std::filesystem::path& storage);
  void SavePipelineCache();
  void FillSystemConstants(const DrawContext& draw);
  // The float constants a pipeline's shaders read, where they are not those of its last draw.
  void UploadFloats(Pipeline* pipeline, const rex::graphics::SpirvShader* const (&stage_shaders)[2], uint64_t pixel_hash, uint32_t own,
                    bool textures_kept);
  // A draw like the last one but for its indices and its float constants (the parts of a model, a model again somewhere else): two
  // draws in three of a Hydro Thunder scene. It takes what the last one worked out; false: something else differs, and it is drawn
  // the long way.
  bool DrawAgain(const StateTracker::Program& vertex_program, const StateTracker::Program& pixel_program,
                 std::span<const Copy> copies, const std::array<HostTarget*, 5>& targets, bool tiled, bool occlusion_query_open);
  struct Again {
    bool on = false;       // the last draw can be followed by one like it
    bool tiled = false, query = false, aspect_box = false, depth_only = false;
    uint64_t vertex_hash = 0, pixel_hash = 0, frame = 0, registers = 0, textures = 0;
    std::array<HostTarget*, 5> targets{};
    Pipeline* pipeline = nullptr;
    BindingSet* set = nullptr;
    const rex::graphics::SpirvShader* shaders[2] = {};
    uint32_t used_textures = 0, own = 0, initiator = 0, vertex_count = 0;
    rex::graphics::PrimitiveProcessor::ProcessingResult primitives{};
    Diligent::VALUE_TYPE index_type = Diligent::VT_UINT16;
    std::vector<std::pair<uint32_t, uint32_t>> vertices;  // the vertex data it read: address, size
  } again_;
  uint64_t again_copies_ = UINT64_MAX;  // GuestMemory::copies() before DrawAgain asked for its data
  bool again_wanted_ = true, again_checking_ = false, again_drawn_from_check_ = false;
  int32_t again_check_ = 0;
  uint64_t again_drawn_ = 0, again_tried_ = 0, again_wrong_ = 0;
  // Keeps a draw that moved for DrawObjectMotion (D48).
  struct MotionDraw;
  void KeepMotionDraw(rex::graphics::SpirvShader& vertex_shader, uint64_t vertex_modification,
                      const PipelineState& state, const uint8_t* previous_constants,
                      const Diligent::Viewport& viewport, const Diligent::Rect& scissor,
                      Diligent::IBuffer* index_buffer, uint64_t index_offset, Diligent::VALUE_TYPE index_type,
                      uint32_t vertex_count, const Mat4d* reprojection);

  Device* device_ = nullptr;
  rex::graphics::RegisterFile* registers_ = nullptr;
  RenderScale scale_;  // D37
  RenderScale texture_scale_;    // of the resolved textures the draw reads
  bool scene_scaled_ = false;    // the 3D scene has a scale of its own (scale.h)
  bool aspect_box_ = false;  // D43
  bool depth_only_ = false;
  std::vector<uint32_t> point_sampled_;  // UFC3MONS: see point_sampled()
  bool wait_for_pipelines_ = false;  // D101
  bool steady_pass_ = false;         // D126
  bool jitter_on_ = false;   // D47
  float jitter_[2] = {};
  uint32_t jitter_size_[2] = {};
  float jittered_z_[2] = {0.0f, 1.0f};
  ResolvedTextures* resolved_ = nullptr;  // watching memory_ (D70)
  std::unique_ptr<GuestMemory> memory_;
  std::unique_ptr<GuestTextures> guest_textures_;  // after memory_: destroyed first
  std::unique_ptr<Primitives> primitives_;
  std::unique_ptr<ShaderCache> shaders_;
  std::unique_ptr<PipelineCache> pipelines_;
  // The last draw's pipeline state and its pipeline (D139): consecutive draws mostly share it, and the cache's hash
  // and look-up were 2 % of the renderer thread. LetGoOld forgets it.
  PipelineState last_state_{};
  Pipeline* last_pipeline_ = nullptr;
  // The last draw's texture look-ups (D139): its binding set and, in the system constants, its textures' swizzles,
  // signs and scales, kept for a next draw with its pipeline, the same words in the used fetch constants, the same
  // sampler bias and anisotropic override, while the look-ups' generation (Textures::Generation, changed at every
  // frame) is unchanged. Two draws in three in Kameo; each looked up some eight views and as many samplers.
  struct TextureMemo {
    const Pipeline* pipeline = nullptr;
    BindingSet* set = nullptr;
    uint64_t generation = 0;
    uint32_t used_mask = 0;
    float lod_bias = 0.0f;
    int32_t anisotropic = 0;
    std::array<std::array<uint32_t, 6>, 32> fetch{};  // the used ones
    Textures::DrawRecord record;
  } texture_memo_;
  std::unique_ptr<Textures> textures_;
  // Kept between runs (D42).
  std::unique_ptr<PipelineStorage> storage_;
  struct Stored {
    rex::graphics::SpirvShader* vertex_shader;
    uint64_t vertex_modification;
    rex::graphics::SpirvShader* pixel_shader;
    uint64_t pixel_modification;
    PipelineState state;
    bool keep = false;  // drawn with during a race (race_pipelines.h): not let go
  };
  std::vector<Stored> stored_;  // stored pipelines not created yet
  // Pipelines of the port's own shaders, made before their draws (OwnShader).
  void PrepareOwn();
  void CountOwn();
  std::unordered_map<uint64_t, std::vector<Stored>> with_pixel_;  // the stored ones by their pixel shader
  std::deque<Stored> own_urgent_, own_later_;
  std::unordered_set<uint64_t> own_paired_, stored_own_;
  std::unordered_set<uint64_t> with_pixel_keys_;  // of the records in with_pixel_ (RacePipelineKey, and the samples)
  bool own_urgent_told_ = true;
  std::unordered_set<uint64_t> own_track_;  // ours of the track loaded last
  uint32_t own_track_number_ = 0;
  std::vector<Stored> own_known_;  // every one of them: made again when the player changes an effect
  std::vector<Diligent::IShader*> older_;
  std::unordered_map<uint64_t, std::vector<uint32_t>> own_ucode_;
  uint32_t own_made_ = 0, samples_drawn_ = 0;
  struct Compiling {
    PipelineState state;
    Pipeline* pipeline;
    bool keep;
  };
  std::vector<Compiling> compiling_;  // stored pipelines created, not seen compiled yet
  // Those of compiling_ that finished are let go (PipelineCache::Park).
  void SettleStored(const Pipeline* in_use = nullptr);
  uint32_t parked_logged_ = 0;
  // Memory of the computer: the pipelines of tracks raced long ago, and our shaders with the values the effects had before.
  void LetGoOld(uint64_t frame);
  void ForgetLast();
  uint32_t races_ended_ = 0;
  std::deque<uint64_t> race_ends_;   // the frames the last races ended in
  uint64_t let_go_since_ = 0, let_go_answers_ = 0;  // pipelines last drawn before go, and those with answers in them; 0: none
  uint64_t values_changed_ = 0;      // the frame the effects changed in; 0: nothing old is left
  uint32_t let_go_ = 0;
  // Frames since the last one that took over 0.1 s (the game loading).
  uint32_t steady_frames_ = 0;
  std::chrono::steady_clock::time_point last_frame_end_;
  uint32_t stored_total_ = 0;
  bool prepared_ = false;
  std::chrono::steady_clock::time_point stored_start_;
  Diligent::RefCntAutoPtr<Diligent::IPipelineStateCache> pipeline_cache_;
  std::filesystem::path pipeline_cache_path_;
  bool pipeline_file_ = false;       // the cache is read from the file and saved to it
  uint32_t pipelines_unsaved_ = 0;   // created since the pipeline cache was last saved
  uint32_t frames_since_created_ = 0;
  uint32_t frames_since_saved_ = UINT32_MAX / 2;  // the first save does not wait (D52)
  // The pipeline cache is saved on a thread of its own: tens of MB that the driver serializes and that are
  // written to disk took 30-80 ms on the render thread (D45).
  std::thread save_thread_;
  std::atomic<bool> saving_{false};
  std::atomic<bool> save_failed_{false};
  Diligent::RefCntAutoPtr<Diligent::IBuffer> system_constants_buffer_;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> bool_loop_constants_buffer_;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> fetch_constants_buffer_;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> previous_fetch_constants_buffer_;  // the motion draws'
  // Object motion (D48) and the camera vote (D118).
  bool object_motion_on_ = false;
  bool camera_vote_on_ = false;
  CameraVote camera_vote_;
  bool waiting_for_scene_ = false, jitter_scene_ = false, scene_started_ = false;  // D119
  Mat4d scene_start_matrix_{};
  Mat4d camera_matrix_{};
  bool camera_found_ = false;
  uint32_t camera_size_[2] = {};  // 0: not looked for
  // The last vote's winner, the camera's reprojection (D120).
  bool camera_winner_valid_ = false;
  Mat4d camera_winner_{};
  std::span<const Profile::TextureSizeConstant> texture_size_constants_;
  bool shadow_filter_sizes_ = false;
  // native_x_renderer_alpha_to_coverage (D69, D114): blended by the alpha on surfaces the game draws with MSAA
  // (`msaa`), at 1x (`one`); else the shader's dither.
  struct {
    bool msaa = true, one = false;
  } alpha_to_coverage_blend_;
  uint32_t motion_view_ = 0;
  ObjectMotion object_motion_;
  Diligent::RefCntAutoPtr<Diligent::IShader> motion_pixel_shader_;  // created on first use
  bool motion_pixel_shader_failed_ = false;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> motion_constants_buffer_;
  std::vector<uint8_t> vertex_constants_;  // this draw's vertex shader float constants, packed
  std::vector<uint8_t> vertex_registers_;  // the registers they come from
  // UFC3MONS: the main view's vertices that the CPU rewrote (cloth: the same address every frame), of the frame being
  // drawn and of the last one, by address and size.
  struct VertexRange {
    uint32_t slot, address, size;  // in bytes
  };
  struct VertexHistory {
    std::unordered_map<uint64_t, uint32_t> offsets;
    std::vector<uint8_t> data;
  };
  std::vector<VertexRange> vertex_ranges_;  // this draw's
  // Every main view draw's, of this frame and the last (vertex_history_current_): a character's cloth alternates
  // between two vertex buffers, so its last vertices are at another address.
  std::vector<VertexRange> vertex_range_log_[2];
  uint32_t previous_ranges_ = UINT32_MAX;  // where the matched draw's start in the last frame's log
  VertexHistory vertex_history_[2];
  uint32_t vertex_history_current_ = 0;
  // Keeps this draw's rewritten vertices; whether the last frame's are there.
  bool KeepVertices();
  std::vector<MotionDraw> motion_draws_;
  std::vector<uint8_t> motion_data_;  // their constants
  // Kept between draws, as the SDK does: some fields are written only when they apply.
  rex::graphics::SpirvShaderTranslator::SystemConstants system_constants_{};
  // The render targets the last draw bound (RT0-3, depth), so that a draw with the same ones does not
  // bind them again: DiligentCore puts a barrier after every transition out of a writable state, even to
  // the same state, and the barrier ends the render pass (D30).
  std::array<Diligent::ITextureView*, 5> bound_{};
  uint32_t bound_count_ = 0;
  bool bound_valid_ = false;
  // The pipeline whose shader resources the last draw committed (D82): a draw with the same pipeline and the
  // same textures and samplers draws with them, unless the render targets changed since (TargetsChanged, the
  // draw path's own binds) or one of its textures is no longer readable. With binding sets (D111), the set.
  const void* committed_ = nullptr;
  // UFC3MONS: the memory a pixel shader of this draw exports to (memexport), and the staging buffer its data is
  // read back through into guest memory (ReadBackMemExport).
  std::vector<rex::graphics::draw_util::MemExportRange> memexport_ranges_;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> memexport_staging_;
  uint64_t memexport_draws_ = 0, memexport_bytes_ = 0;
  bool memexport_forced_log_ = false;
  void ProbeTexture(Diligent::IDeviceContext* context, Diligent::ITexture* texture, const char* label);
  void ReadBackMemExport(Diligent::IDeviceContext* context, const HostTarget* color);
  // A draw's textures and samplers as its binding set lists them (D111), kept to reuse the memory; whether the
  // binding sets went over their limit once.
  std::vector<Diligent::IDeviceObject*> binding_objects_;
  bool many_sets_logged_ = false;
  // What the draws look up again and again (D81), direct-mapped, only what was found: the analyzed shader by its
  // microcode's hash and type (ShaderCache's map), the host shader of a translation by the shader and its
  // modification (the shader's translations, then ShaderCache's map; kept once ready, which they stay).
  struct ShaderEntry {
    uint64_t hash = 0;
    uint32_t type = UINT32_MAX;
    rex::graphics::SpirvShader* shader = nullptr;
  };
  std::array<ShaderEntry, 256> shader_entries_{};
  void (*upload_ahead_)() = nullptr;  // D98
  struct HostShaderEntry {
    const rex::graphics::SpirvShader* shader = nullptr;
    uint64_t modification = 0;
    Diligent::IShader* host = nullptr;
  };
  std::array<HostShaderEntry, 1024> host_shader_entries_{};
  // The viewport and scissor the last draw set: a draw with the same ones does not set them again while the
  // render targets stay bound (D81). DiligentCore records both into the command buffer on every call.
  Diligent::Viewport viewport_{};
  Diligent::Rect scissor_{};
  bool viewport_valid_ = false;
  // The bool/loop constants last uploaded, and in which frame: the same ones are not uploaded again within the
  // frame (a dynamic buffer keeps its data until the frame ends, D81). Object motion's draws upload their own into
  // the same buffer.
  std::array<uint8_t, (8 + 32) * 4> uploaded_bool_loop_{};
  uint64_t uploaded_frame_ = UINT64_MAX;
  // Hydro Thunder: native_x_renderer_lean_draws, read once a frame.
  bool lean_ = true;
  Stats stats_;
};

}  // namespace native_x_renderer
