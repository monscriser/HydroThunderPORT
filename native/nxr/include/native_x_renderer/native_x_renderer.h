// NativeXRenderer - native renderer for Xbox 360 games recompiled with the ReXGlue SDK.
//
// Replaces the drawing done through the game's XDK Direct3D library with host rendering on
// DiligentCore (Vulkan), keeping the SDK's Xenos emulation as the fallback. See native_x_renderer/README.md
// and native_x_renderer/docs/.
//
// Phase 1: the trace and the observer. The game reports its D3D entry points through hooks.h,
// describes its D3D device layout in a Profile, and calls Initialize() once before the guest starts.
// Nothing is drawn yet: the Xenos path draws.

#pragma once

#include <vector>
#include <string>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>

namespace rex::system {
class IGraphicsSystem;
}  // namespace rex::system
namespace rex::ui {
class Window;
}  // namespace rex::ui

namespace native_x_renderer {

// Bumped when the interface the game side uses changes.
inline constexpr int kVersionMajor = 0;
inline constexpr int kVersionMinor = 7;

// One line for the game's startup log: version and what the library does at this stage.
const char* Describe();

// The D3D entry points a game can report (calls.inc).
enum class Call : uint8_t {
#define NATIVE_X_RENDERER_CALL(id, arguments, flags) k##id,
#include <native_x_renderer/calls.inc>
#undef NATIVE_X_RENDERER_CALL
  kCount
};
inline constexpr size_t kCallCount = size_t(Call::kCount);

const char* CallName(Call call);

// Where the D3D device structure keeps what NativeXRenderer reads, as byte offsets from the device
// pointer (r3 of every device call). The values depend on the XDK version the game was built with:
// see docs/xdk-d3d-reference.md. kUnknown means "not known for this game".
inline constexpr uint32_t kUnknown = 0xFFFFFFFFu;

struct DeviceLayout {
  // The 64-bit dirty masks that a draw's flush uploads from the shadow. Their number and order change
  // between XDK versions (POTCAWE, 5426: six masks from +0, fetch slots in the fourth; GRAW, 2417: five from
  // +16, fetch slots in the third). NativeXRenderer reads three of them. The float constants: one bit per
  // group of 4 vec4, group 0 in the most significant bit. The fetch constants: one bit per slot, slot s in
  // bit fetch_dirty_slot0_bit - s (bit 0 the least significant).
  uint32_t vs_constants_dirty = kUnknown;     // u64
  uint32_t ps_constants_dirty = kUnknown;     // u64
  uint32_t fetch_constants_dirty = kUnknown;  // u64
  uint32_t fetch_dirty_slot0_bit = kUnknown;  // 31 to 63
  uint32_t command_buffer_write = kUnknown;  // u32: address of the last dword written (pre-increment)
  uint32_t fetch_constants = kUnknown;       // 32 slots x 6 dwords (register 0x4800)
  uint32_t vs_float_constants = kUnknown;    // 256 vec4 (0x4000)
  uint32_t ps_float_constants = kUnknown;    // 256 vec4 (0x4400)
  uint32_t bool_loop_constants = kUnknown;   // 0x4900

  // The register shadow, in contiguous groups of registers.
  struct RegisterGroup {
    uint32_t offset = 0;
    uint16_t first_register = 0;
    uint16_t count = 0;
  };
  std::array<RegisterGroup, 8> register_groups{};

  uint32_t fence_counter = kUnknown;     // u32: fence of the command buffer segment being written
  uint32_t write_back_block = kUnknown;  // u32 pointer: [+0] last fence the GPU reached
  uint32_t flags = kUnknown;             // u32: tiling and predication flag bytes

  uint32_t vertex_declaration = kUnknown;
  uint32_t index_buffer = kUnknown;
  uint32_t render_targets = kUnknown;  // 4 surface pointers
  uint32_t depth_stencil = kUnknown;
  uint32_t vertex_buffers = kUnknown;  // one pointer per stream
  uint32_t textures = kUnknown;        // one pointer per sampler
  uint32_t viewport = kUnknown;        // x, y, width, height, min z, max z (floats)
  uint32_t pixel_shader = kUnknown;
  uint32_t vertex_shader = kUnknown;
  uint32_t predication_mask = kUnknown;
  uint32_t tile_count = kUnknown;
  uint32_t tile_rects = kUnknown;  // x1, y1, x2, y2 per tile
  // Only for a game that commits inline draws itself (an EndVertices inlined into the engine, D77): where
  // BeginVertices and BeginIndexedVertices save the address of the last dword of their packets, which EndVertices
  // copies into the write pointer (Kameo, XDK 2099: +13620). The next call that finds the write pointer there
  // draws the inline draw first. kUnknown when the game calls EndVertices (hooked) or never begins one itself.
  uint32_t inline_draw_end = kUnknown;
};

// A bit field of a u32: (value >> shift) & ((1 << bits) - 1).
struct BitField {
  uint8_t shift = 0;
  uint8_t bits = 0;
  uint32_t Get(uint32_t value) const { return (value >> shift) & ((1u << bits) - 1u); }
};

// Where the XDK's resource objects keep what NativeXRenderer reads, as byte offsets in the object. Like the
// device layout, they depend on the XDK version (docs/xdk-d3d-reference.md).
struct ObjectLayout {
  // A texture's fetch constant: 6 dwords, as in the device's fetch constants (the front buffer, resolve
  // destinations).
  uint32_t texture_fetch = kUnknown;
  // A surface (render target, depth stencil): its RB_SURFACE_INFO (pitch, MSAA), its RB_COLOR_INFO or
  // RB_DEPTH_INFO, and a u32 with its width and height minus one.
  uint32_t surface_info = kUnknown;
  uint32_t surface_color_depth_info = kUnknown;
  uint32_t surface_size = kUnknown;
  BitField surface_width_minus_one;
  BitField surface_height_minus_one;
  // A vertex or index buffer's base address and size (the trace prints them).
  uint32_t buffer_address = kUnknown;
  uint32_t buffer_size = kUnknown;
};

// Everything NativeXRenderer needs to know about one game's D3D library.
// A draw of the 2D layer after the main 3D view (Profile::overlay_motion, D124), as the profile's overlay_motion_adjust
// sees it: its vertex shader (the microcode's XXH3 hash), its vertex count, its vertices' positions this frame and the
// last (x then y, pixels of the canvas), and whether the last ones are a matched draw's (else they are this frame's:
// no movement). The adjustment may write `previous`.
struct OverlayDraw {
  uint64_t vertex_shader;
  uint32_t vertex_count;
  const float* positions;
  float* previous;
  bool matched;
};

struct Profile {
  const char* game = "";
  const char* xdk_version = "";  // as read from the XEX (for example "2.0.5426")
  DeviceLayout device;
  ObjectLayout objects;
  // The game's output resolution (its front buffer): the image the render scale fits to the screen.
  uint32_t output_width = 1280, output_height = 720;
  // The return address of the Resolve call that copies the finished scene: after the game's
  // post-processing, before its HUD is composited. NativeXRenderer's antialiasing (FXAA or SMAA) is applied to
  // that copy, a texture of the game's output size (resolves from the same caller to other sizes are not
  // the scene). 0: no antialiasing.
  uint32_t scene_resolve_caller = 0;
  // Optional 3D scene dimensions when the game renders 3D at a sub-output size (e.g. Hydro Thunder 1024x576
  // inside a 1280x720 front buffer). 0: match output_width x output_height.
  uint32_t scene_width = 0, scene_height = 0;
  // Square R32F (format 14) color + depth shadow maps (e.g. Hydro Thunder 512x512 / 1024x1024) scale with shadow_scale.
  bool r32f_shadow_maps = false;
  // The pixel shader of those maps: it writes the depth as the color, and tests the texture's alpha where b128 is set. 0: none.
  uint64_t shadow_map_shader = 0;
  // When the game resolves through a function of its own that every resolve goes through (GRAW), the return
  // address one level up as well, in the function that called that one (D65; the trace prints both, as
  // "from <caller> < <its caller>"). It is read from the frame's LR slot, which __savegprlr fills: a game
  // built with the codegen's non_volatile_as_local needs the shared SDK patch that keeps that store. 0: not
  // checked.
  uint32_t scene_resolve_outer_caller = 0;
  // When such copies come more than once a frame (Kameo: the scene with its fog, then the bloom composite, into the
  // same texture), only the first one of each frame is antialiased (D94): the post-processing after it adds no edges.
  // False: every one.
  bool scene_resolve_once = false;
  // UFC3MONS: the Resolve flags of that copy, for a game that makes every copy through one function of its own with the
  // same caller and tells the finished scene's apart by the clears after it (UFC 3: 0x300). Checked
  // for upscale_resolve_caller too. 0: not checked.
  uint32_t scene_resolve_flags = 0;
  // The game's hooks mark its views (BeginView with the scene's matrix, EndViewGeometry): DLSS and FSR 3.1 jitter the
  // main 3D view between them and run at its end (D47). False: the view is found from the draws, with
  // upscale_resolve_caller (D119).
  bool view_hooks = false;
  // The return address of the Resolve call that copies the finished 3D scene before the game's post-processing reads
  // it, for a game whose views are found from the draws (D119): the main 3D view starts at its first draw of the
  // output size that writes depth with a perspective matrix in its vertex constants (the camera vote's, D118), and
  // ends here, where DLSS or FSR 3.1 runs on it before the copy. It may be scene_resolve_caller (GH Metallica: its
  // copy comes before its HUD and note highway, which stay out of the view). 0: no DLSS or FSR 3.1 without hooks.
  uint32_t upscale_resolve_caller = 0;
  // Optional pixel shader of the full-screen scene composite. Capture after it, before overlays,
  // and skip interpolation on frames without that capture. Zero keeps the shader-change heuristic.
  uint64_t hudless_composite_shader = 0;
  // Optional pixel shader of the game's occlusion pass, which reads its distance picture (R32F, 1 the far plane).
  uint64_t occlusion_shader = 0;
  // Pixel shaders that write every pixel of the surface with a picture of the whole screen (resolve_swap.h).
  std::vector<uint64_t> whole_picture_shaders;
  // The game draws its 2D layer after the main 3D view (its HUD; GH Metallica's note highway and notes) with inline
  // vertices whose first two floats are their position in pixels of the output canvas (output_width x output_height).
  // With frame generation those draws' motion comes from their vertices, each draw matched with the last frame's
  // (D124), and the HUD-less picture is not used: the 2D layer moves as it moved, the scene's motion behind it.
  bool overlay_motion = false;
  // With overlay_motion: called on the renderer's thread at the frame's end with its 2D layer's draws in order, before
  // their motion is drawn, where the vertices do not show the movement (GH Metallica's board stands still while its
  // texture scrolls): the game sets their last positions. nullptr: none.
  void (*overlay_motion_adjust)(OverlayDraw* draws, size_t count) = nullptr;
  // The game's hooks widen its 16:9 cameras by AspectFactor() (D43): NativeXRenderer then fills an output of any
  // aspect ratio, with a separate render scale per axis, instead of showing the 16:9 image with bars.
  bool widens_cameras = false;
  // The game's post-processing works on reduced copies of the screen, surfaces of the output size divided by a whole
  // number on both axes (1280x720: 640x360, 320x180, 160x90...), whose blurs and downsamples step by the guest's texel
  // in their shader constants: at the render scale those steps skip host texels, and the bloom shows a lattice. With
  // this, those surfaces and the textures resolved through them stay at the guest's size, scale 1, as on the console;
  // resolves into them from a larger target average the texels each one covers (D127; the cvar
  // native_x_renderer_unscaled_screen_fractions turns it off).
  bool unscaled_screen_fractions = false;
  // A resolve of a 2_10_10_10_FLOAT render target (RGBA16F on the host) brings its values to the guest format's range
  // (D50): RGB within 0-31.875, alpha within 0-1 and rounded to the format's 2 bits, as the console's EDRAM stores it.
  // With this, the alpha keeps the host's precision, only clamped: for a game whose 2D art drawn into such a target
  // looked worse for those 2 bits (POTCAWE's journal page: the text's soft shadow came out as a hard light halo, D137;
  // the cvar native_x_renderer_float_7e3_full_alpha turns it off).
  bool float_7e3_full_alpha = false;
  // Float constants in which the game gives its shaders the size of a texture they sample, as (width, height,
  // 1 / width, 1 / height), to compute texel positions themselves (POTCAWE's shadow maps: a bilinear filter of four
  // point samples on the map's texels). A resolve result is larger on the host (the render scale, the shadow scale,
  // D92): when the texture bound to `fetch_constant` is one, and the constant holds exactly its guest size, the draw
  // gets its host size instead, so the game's filter works on the host's texels (D93).
  struct TextureSizeConstant {
    bool pixel_shader = true;     // in the pixel shader's float constants, else the vertex shader's
    uint32_t constant = 0;        // the float constant (0-255)
    uint32_t fetch_constant = 0;  // the texture's fetch constant (0-31)
  };
  const TextureSizeConstant* texture_size_constants = nullptr;
  uint32_t texture_size_constant_count = 0;
  // The pipeline list (D129). The title's ID (the stored pipelines' file names: <TITLEID>.pipelines in the cache, the
  // list <TITLEID>.pipelines.list beside the executable), and the game's files that hold its compiled shaders (XDK
  // shader containers; GH Metallica's DATA/FXFILES/MaterialLibrary.bin.xen), relative to the game data root: the
  // list names shaders by hash, and their microcode is read from the player's copy of the game. None, and no
  // read_shader_archives: no list.
  uint32_t title_id = 0;
  const char* const* shader_files = nullptr;
  uint32_t shader_file_count = 0;
  // For a game whose compiled shaders are inside archives NativeXRenderer cannot read (POTCAWE's compressed level
  // packages, D136): the game's own reader, which the tool modes call with the game data root. It passes `add` each
  // buffer that holds XDK shader containers, decompressed; NativeXRenderer keeps their microcode (once each) and nothing
  // else, so a buffer may be dropped when `add` returns. With shader_files or without them. nullptr: none.
  void (*read_shader_archives)(const std::filesystem::path& game_data_root,
                               const std::function<void(const uint8_t* data, size_t size)>& add) = nullptr;
};

// Call once, before the guest starts (for example in ReXApp::OnPostSetup). Reads the cvars, logs the
// configuration and turns the hooks on if a feature needs them. The profile must outlive the run.
// graphics: the runtime's graphics system (the observer registers a draw observer there; the renderer
// turns its host rendering off). window: the game's window (the renderer presents there). Call it from
// the UI thread: the renderer detaches the SDK's presenter from the window.
// cache_root: the runtime's cache directory (ReXApp: runtime()->cache_root()), where the renderer keeps the
// shaders and pipelines between runs; empty for none.
void Initialize(const Profile& profile, rex::system::IGraphicsSystem* graphics, rex::ui::Window* window,
                const std::filesystem::path& cache_root = {});

// The tool modes (D129), run instead of the game, without a window:
//   --native_x_renderer_prepare_pipelines=<progress file>: the launcher's "Compiling shaders": the pipeline list beside
//     the executable and the player's own stored pipelines compiled for this machine's GPU and driver, before the game
//     starts, so that its draws find them made. The progress is written to that file; a stamp beside the storage
//     (<TITLEID>.prepared) says for which executable, list and driver it was done.
//   --native_x_renderer_make_pipeline_list=<list>, with --native_x_renderer_pipeline_list_inputs=<storage>|<storage>:
//     a list from stored pipelines (the developers' tool): their shaders by hash, those the game's files have.
// ToolModeRequested: whether one was asked for (after the configuration is loaded). RunToolMode: runs it; returns the
// process's exit code (0: done).
bool ToolModeRequested();
int RunToolMode(const Profile& profile, const std::filesystem::path& game_data_root,
                const std::filesystem::path& cache_root);

// Whether NativeXRenderer draws the game (the native_x_renderer cvar, and the renderer started), as of Initialize.
// For game settings that NativeXRenderer does not support yet (for example POTCAWE's 2x MSAA, rendered in two
// EDRAM tiles).
bool Renders();

// How much wider the rendered image is than the game's (output aspect ratio over the game's), when
// NativeXRenderer fills an output that is not 16:9 (Profile::widens_cameras, D43): above 1 for a wider output,
// below 1 for a taller one. The game's camera hooks widen its 16:9 views by it. 1 otherwise. Fixed at
// Initialize.
double AspectFactor();

// A pixel shader of the port's own in the game's place, by its microcode as the game gives it to the GPU: the draws with it get the
// effects' levels in c224 and c225. `water`: it has the sun's way in c226 and the eye in c227 too.
// `game`: the hash (XXH3) of the microcode it stands for, 0 if not known. The pipelines the game is known to draw that one with are
// then made for ours before a draw asks for them, `urgent` ones (a track is loading) before the others.
// `fixed`: the constants its text has the numbers of, five words each: which one, and its four floats.
void OwnShader(const void* microcode, uint32_t bytes, bool water, uint64_t game, bool urgent, const uint32_t* fixed, uint32_t fixed_count);
// While held (a race), only the urgent ones are made.
void HoldOwnShaders(bool hold);

// A texture file of the game, as it reads it while it loads a track: the HD texture that stands for it is read ahead of the draws.
// `cube`: an AkCubeTextureAsset, else an AkTextureAsset. Any thread; the bytes are copied.
void HdAhead(const void* file, uint32_t bytes, bool cube);
// Waits for the ones announced to be read, `most_ms` at most, and for the pipelines of the track's own shaders (OwnShader): at the
// end of a track's loading.
void HdWait(uint32_t most_ms);

// One frame as the renderer's own thread saw it, for the performance analyzer. Times in milliseconds. The GPU answers about 32
// frames later: `gpu_ms` is of `gpu_frame`, or below 0.
struct FrameStats {
  uint64_t frame = 0, gpu_frame = 0;
  float gpu_ms = -1;
  float work_ms = 0;     // in the renderer, waits for the GPU not counted
  float cpu_ms = -1;     // of processor time the thread got
  float wait_ms = 0;     // waiting for the GPU or the screen
  float shader_ms = 0;   // draws that waited for a shader or a pipeline
  uint32_t draws = 0, skipped = 0, copies = 0, uploaded_kb = 0, vram_mb = 0;
  const char* device = "";  // the graphics card; stays valid
};
// Called on that thread at the end of each frame; null: nobody.
void WatchFrames(void (*give)(const FrameStats& stats));

// The sun's shadow maps in small, for the app to leave out what cannot be seen in them (shadow_cover.h). Called on the renderer's thread.
struct ShadowWatch {
  static constexpr uint32_t kCells = 128;  // on a side
  static constexpr uint32_t kCamera = 2;   // in place of `mirror`: what the camera saw, as fractions of its far plane
  // Which of the app's sets of matrices these pixel constants (`count` of four floats) have; 0: none.
  uint32_t (*match)(uint32_t mirror, const float* constants, uint32_t count) = nullptr;
  // Map `map` of the set `id`: the farthest depth in each cell, by rows from the top.
  void (*give)(uint32_t mirror, uint32_t map, uint32_t id, const float* cells) = nullptr;
};
void WatchShadows(const ShadowWatch* watch);  // stays valid; null: nobody

// Whether the draws from now on are a 2D layer laid out for the game's aspect ratio (a HUD, menus, a video
// behind them). While NativeXRenderer fills an output of another aspect ratio (AspectFactor() != 1, D43), those
// draws go into a box of the game's aspect ratio in the middle of their render target instead of being
// stretched with the 3D view. Set by the game's hooks around its 2D views; off again at every Present.
void SetGameAspectBox(bool on);

// UFC3MONS (QA bench): writes the guest's front buffer of the next `count` presented frames as PPM files (one frame:
// `path`; more: <path without .ppm>-000.ppm, -001...), whatever covers the window. False when the renderer is off.
bool RequestCapture(const std::string& path, uint32_t count);

// The photo mode of a game that stands still. `clean`: the window shows the picture alone, without what the game draws
// over its scene. `exposure` in stops; `aperture` 0 (all sharp) to 1, sharp at `focus` metres from the camera.
struct PhotoView {
  bool on = false, clean = false;
  float exposure = 0, aperture = 0, focus = 10, camera_near = 1, camera_far = 600;
};
enum class PhotoState : uint32_t { kIdle, kWorking, kReady, kNoMemory, kFailed };
void SetPhoto(const PhotoView& view);
// Asks for a picture `lines` lines tall, drawn at that resolution. False when one is being made.
bool AskPhoto(uint32_t lines);
PhotoState PhotoProgress();
// Hands the ready picture over, 8-bit RGBA rows, and forgets it.
bool TakePhoto(void (*give)(void* user, const uint8_t* rgba, uint32_t width, uint32_t height), void* user);
// The most lines that fit this GPU and its free memory now; 0 before the first frame of the photo mode.
uint32_t PhotoMostLines();

// The game starts drawing a view: a camera's image (its 3D scene, a reflection, a shadow map, a 2D layer).
// `scene_view_projection`: for a view of the 3D world, its view-projection matrix (16 floats, rows, as the
// game gives them to its shaders, for a row vector); null for any other view. With DLAA
// (native_x_renderer_antialiasing = dlaa, D47), the 3D view drawn into targets of the game's output size (the
// main one: reflections and shadow maps are smaller) is jittered from frame to frame.
void BeginView(const float* scene_view_projection);

// The view's 3D drawing is done and its post-processing starts. For the main 3D view, DLAA runs here on its
// color and depth, and the game's post-processing then reads the antialiased image.
void EndViewGeometry();

}  // namespace native_x_renderer
