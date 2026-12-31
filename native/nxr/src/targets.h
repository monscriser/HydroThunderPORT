// NativeXRenderer - host render targets and the textures that hold resolve results (internal).
//
// There is no EDRAM. A guest surface (render target or depth) becomes a host texture of its own size at
// the render scale (scale.h), keyed by what the surface object says: EDRAM base, pitch, MSAA, format and
// size; in a tiled pass the renderer gives it the size of all the tiles (D60). Host targets have one
// sample: the game's MSAA is not brought over (D31, D60). A resolve copies a host render target into a host
// texture registered for the destination guest texture (address, format, size), also at the render scale,
// which later draws sample and Present shows; guest memory is not written. The resolve of a multisampled surface
// whose EDRAM was last written through a single-sampled one reads that one's target, its pixels averaged as the
// samples are (D95).
//
// With an upscaler (D49), the main 3D view's targets of the game's output size have a second host texture
// at a lower scale, the reduced scale: the view draws into those, and the upscaler brings the result to the
// render scale for what follows. Resolved textures stay at the render scale.
//
// Shadow maps (D92) can have a scale of their own, the shadow scale: a depth surface drawn or cleared with no
// color surface bound, which is not of the game's output size, is marked a shadow map, and its host target, and the
// textures resolved from it, are at the shadow scale.
//
// With Profile::unscaled_screen_fractions (D127), the reduced copies of the screen the game's post-processing works
// on (surfaces of the output size divided by a whole number, 640x360 and 320x180 for 1280x720) are native: their
// host targets, and the textures resolved through them, stay at the guest's size (scale 1).
//
// Both kinds are freed after a while unused (D52): each new area brings surfaces and resolve destinations
// of its own (the journal's pages are at a new address in each level), and nothing else would free them.
//
// A resolved texture stands for guest memory that the resolve did not write. When the CPU writes that memory,
// the resolved texture is invalidated, and fetches read the guest's data there again (D70). Allocating or
// releasing the memory does not change its data, on the console or in the SDK: a resolved texture outlives
// that (D74). The memory's invalidation callbacks report both, the CPU's writes with a range around the
// written page and the others with their exact range; for those, the guest's data is compared with what it
// was at the resolve.

#pragma once
#include <array>
#include <functional>
#include <set>

#include <native_x_renderer/native_x_renderer.h>

#include <atomic>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <mutex>
#include <tuple>
#include <utility>
#include <vector>

#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "Texture.h"
#include "TextureView.h"
#include "scale.h"

namespace native_x_renderer {

class GuestMemory;

// A guest surface as its D3D surface object describes it (XGSetSurfaceHeader).
struct GuestSurface {
  uint32_t object = 0;
  uint32_t surface_info = 0;  // RB_SURFACE_INFO: pitch, MSAA
  uint32_t info = 0;          // RB_COLOR_INFO or RB_DEPTH_INFO: EDRAM base, format
  uint32_t width = 0, height = 0;
  bool depth = false;

  uint32_t pitch() const { return surface_info & 0x3FFF; }
  uint32_t msaa() const { return (surface_info >> 16) & 3; }  // 0: 1x, 1: 2x, 2: 4x
  uint32_t samples() const { return 1u << msaa(); }
  uint32_t edram_base() const { return info & 0xFFF; }
  uint32_t format() const { return (info >> 16) & 0xF; }
  explicit operator bool() const { return object != 0; }
};

// Reads a surface object where the profile's object layout says (POTCAWE, XDK 5426: +24 RB_SURFACE_INFO, +28
// RB_COLOR_INFO / RB_DEPTH_INFO, +36 the size; GRAW, 2417: +48, +52, +24).
GuestSurface ReadSurface(const uint8_t* base, uint32_t object, bool depth, const ObjectLayout& layout);

// The views of a texture that a resolve can trade: they go with it. `red_blue` ones read it with red and blue exchanged.
struct TradeViews {
  Diligent::RefCntAutoPtr<Diligent::ITextureView> target, srv, array, red_blue_srv, red_blue_array;
  explicit operator bool() const { return target && srv && array && red_blue_srv && red_blue_array; }
};
TradeViews MakeTradeViews(Diligent::ITexture* texture);

// Those of a depth texture that a shadow map may take (shadow_depth.h).
struct DepthViews {
  Diligent::RefCntAutoPtr<Diligent::ITextureView> srv, array, stencil;
};

struct HostTarget {
  Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
  Diligent::ITextureView* view = nullptr;  // render target or depth-stencil view
  Diligent::ITextureView* srv = nullptr;
  // Depth targets: the stencil, as an integer texture (D64).
  Diligent::RefCntAutoPtr<Diligent::ITextureView> stencil_srv;
  uint32_t width = 0, height = 0, samples = 1;  // on the host
  uint32_t guest_width = 0, guest_height = 0;
  Diligent::TEXTURE_FORMAT format = Diligent::TEX_FORMAT_UNKNOWN;
  bool depth = false;
  bool depth_float24 = false;  // a depth target of the guest's D24FS8 format, whatever its host format (D103)
  bool reduced = false;  // at the reduced scale (D49)
  bool shadow = false;   // a shadow map, at the shadow scale (D92)
  bool native = false;   // a reduced copy of the screen, at scale 1 (D127)
  RenderScale scale;     // host pixels per guest pixel of this target
  uint64_t last_used = 0;  // the frame it was last drawn to, cleared or resolved from (D52)
  uint64_t written = 0;    // when it was last drawn to or cleared, in the renderer's order of writes (D95)
  uint64_t cleared = 0;    // `written` of its last clear (D143)
  uint64_t changed = 0;    // `written` without the draws that only tested the depth
  bool cleared_whole = false;  // its last clear, and to what (the red of a color, the depth)
  float cleared_to = 0;
  // Textures that a resolve can trade with its destination (resolve_swap.h): the views, of the kind that one has.
  TradeViews own;
  DepthViews depth_views;
  uint32_t restored = 0;       // times it was used again without a clear after such a trade
  uint64_t restored_frame = 0; // the frame of the last one
  // The last frame the game drew into it, and how many frames it has done so with few frames between them (D126).
  uint32_t drawn_frame = 0;
  uint32_t drawn_frames = 0;
  // Color targets: the last draw into it read a depth resolve's words (D64): that texture's address and resolve
  // counter, else 0 (D113).
  uint32_t words_from = 0;
  uint64_t words_from_resolve = 0;
  // UFC3MONS: created and not written yet. A new Vulkan image holds whatever its memory held (on RADV often other
  // textures): the renderer fills it before its first use (ad 1.13, the blotched canvas on the ROG Ally).
  bool fresh = false;
};

// The memory of a texture: its mips, slices and samples, compressed blocks included.
uint64_t TextureBytes(const Diligent::TextureDesc& desc);

// What a pass freeing unused textures freed (D52).
struct Freed {
  uint32_t count = 0;
  uint64_t bytes = 0;
};

class RenderTargets {
 public:
  // The scale a host target is at: the render scale, the reduced one (D49), the shadow maps' (D92) or 1, the guest's
  // (D127).
  enum class Kind : uint8_t { kRender, kReduced, kShadow, kNative };

  void Initialize(Diligent::IRenderDevice* device, const RenderScale& scale);
  // The scale of the reduced targets (D49).
  void SetReducedScale(const RenderScale& scale) { reduced_scale_ = scale; }
  // Hydro: the scale of the 3D scene's surfaces, when the game draws its scene below its output's size.
  void SetSceneScale(const SceneScale& scene) { scene_ = scene; }
  // The scale of the shadow maps (D92).
  void SetShadowScale(const RenderScale& scale) { shadow_scale_ = scale; }
  // UFC3MONS: host MSAA, for the surfaces of the game's output size at the render scale.
  void SetSamples(uint32_t samples, uint32_t width, uint32_t height, uint32_t alternate_height = 0) {
    samples_ = samples;
    sampled_width_ = width;
    sampled_height_ = height;
    sampled_alternate_height_ = alternate_height;
  }
  uint32_t samples() const { return samples_; }
  // The host target of a guest surface, created on first use, at the scale of its kind. nullptr for an unknown
  // format.
  HostTarget* Get(const GuestSurface& surface, Kind kind = Kind::kRender);
  // The host target of a surface and kind if it exists already, else nullptr (nothing is created).
  HostTarget* Find(const GuestSurface& surface, Kind kind) {
    if (!surface) return nullptr;
    auto it = targets_.find(Key{SurfaceKey(surface), kind});
    return it != targets_.end() && it->second.texture ? &it->second : nullptr;
  }
  // For a multisampled color or depth surface: the single-sampled target of its kind at the render scale or the
  // reduced one whose EDRAM holds the same samples, the most recently written if several (D95, D112, D121). A 4x MSAA pixel is 2x2
  // samples, a 2x one 1x2 (one above the other), stored as that many pixels of a 1x surface with the pitch and the
  // height multiplied by them; `samples_x`, `samples_y` get those factors. nullptr if there is none.
  HostTarget* FindMsaaAlias(const GuestSurface& surface, uint32_t& samples_x, uint32_t& samples_y);
  // For a single-sampled depth surface: the k_8_8_8_8 color target of `kind` at its EDRAM base, with its pitch and one
  // sample, written after `written` (the depth target's last write), the most recently written if several. A draw
  // into it wrote 32-bit words where the depth surface's are: the depth those words hold (D113). nullptr if none.
  HostTarget* FindColorOverDepth(const GuestSurface& depth, Kind kind, uint64_t written);
  // A depth surface found to be a shadow map (D92), and whether one is: the uses that do not show it (a resolve
  // from it) then find its target too.
  void MarkShadow(const GuestSurface& surface) { shadow_surfaces_.insert(SurfaceKey(surface)); }
  // UFC3MONS: a color surface that feeds back into itself through a point-sampled resolve (a simulation grid, such as
  // UFC 3's blood maps): kept at scale 1 from then on (renderer.cpp).
  bool MarkFeedback(const GuestSurface& surface) { return feedback_surfaces_.insert(SurfaceKey(surface)).second; }
  bool IsFeedback(const GuestSurface& surface) const {
    return !feedback_surfaces_.empty() && feedback_surfaces_.count(SurfaceKey(surface)) != 0;
  }
  bool IsShadow(const GuestSurface& surface) const {
    return !shadow_surfaces_.empty() && shadow_surfaces_.count(SurfaceKey(surface)) != 0;
  }
  // UFC3MONS: the other host color targets the guest keeps at the same EDRAM base, pitch and MSAA in another storage
  // format. On the console they share the EDRAM bytes, so a clear of one is seen by the others; UFC 3 clears a target
  // with a resolve (flags 0x100) and then draws into the same EDRAM through a surface of another format.
  template <class F>
  void ForEachColorAlias(const GuestSurface& s, const HostTarget* except, F&& f) {
    if (!s || s.depth) return;
    for (auto& [key, target] : targets_) {
      const auto& t = std::get<0>(key);
      if (std::get<0>(t) || &target == except) continue;
      if (std::get<1>(t) == s.edram_base() && std::get<2>(t) == s.pitch() && std::get<3>(t) == s.msaa()) f(&target);
    }
  }
  size_t count() const { return targets_.size(); }
  uint64_t bytes() const;  // of the host textures, for the log
  // After a frame: every 600 frames, the targets not used for `unused_frames` are freed. Pointers to them
  // become invalid.
  Freed EndFrame(uint64_t unused_frames);
  // Between two frames, for a picture of the photo mode at another scale: the targets are put aside, the next are made
  // at the scale set then; and back. Pointers to them become invalid.
  void Aside() { aside_ = std::move(targets_); targets_.clear(); recent_ = {}; }
  // The target the surface had before Aside().
  HostTarget* FindAside(const GuestSurface& surface, Kind kind) {
    std::swap(targets_, aside_);
    HostTarget* old = Find(surface, kind);
    std::swap(targets_, aside_);
    return old;
  }
  void Forget() { aside_.clear(); }
  void Back() { targets_ = std::move(aside_); aside_.clear(); recent_ = {}; }
  bool failed = false;  // one could not be made
  bool FreesNext() const { return (frame_ + 1) % 600 == 0; }

 private:
  // A surface as targets are keyed: depth, EDRAM base, pitch, MSAA, storage format, size.
  using SurfaceTuple = std::tuple<bool, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t>;
  using Key = std::tuple<SurfaceTuple, Kind>;
  static SurfaceTuple SurfaceKey(const GuestSurface& surface);
  Diligent::IRenderDevice* device_ = nullptr;
  bool depth_unorm24_ = true;  // the device has D24_UNORM_S8_UINT depth targets (D103)
  RenderScale scale_, reduced_scale_, shadow_scale_;
  SceneScale scene_;
  uint32_t samples_ = 1, sampled_width_ = 0, sampled_height_ = 0, sampled_alternate_height_ = 0;
  std::map<Key, HostTarget> targets_, aside_;
  // The targets found last (D139): a draw's surfaces are mostly those of the draws before it, and the map's look-up,
  // seven numbers and a kind compared at every step, was 2.5 % of the renderer thread. Forgotten when targets are
  // freed.
  struct Recent {
    Key key{};
    HostTarget* target = nullptr;
  };
  std::array<Recent, 4> recent_{};
  uint32_t recent_next_ = 0;
  std::set<SurfaceTuple> shadow_surfaces_;
  std::set<SurfaceTuple> feedback_surfaces_;
  uint64_t frame_ = 0;
};

// A host texture holding what resolves wrote to a guest texture: a 2D array, one slice per slice of a
// stacked guest texture, or a cube, one slice per face (resolves write one slice or face each, D51).
struct ResolvedTexture {
  Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
  Diligent::ITextureView* srv = nullptr;  // slice 0 as a 2D texture (presenting); none for a cube
  uint32_t width = 0, height = 0, slices = 1;  // on the host
  uint32_t mips = 1;  // UFC3MONS: the mip levels resolves write (the fetch constant's mip_max_level + 1)
  // UFC3MONS: the guest address of each level a resolve wrote (0: none). A game may sample one level as a texture of
  // its own at that address (UFC 3's created-fighter compressor reads levels 1-3 of its composition so).
  uint32_t level_address[16] = {};
  // UFC3MONS: the EDRAM base and pitch (tiles), and the format + 1, of the color surface of its newest resolve.
  uint32_t source_edram = 0, source_pitch = 0, source_format = 0;
  uint32_t guest_width = 0, guest_height = 0;
  uint32_t guest_format = 0;
  RenderScale scale;    // host pixels per guest pixel: the render scale, the shadow scale (D92) or 1 (D127)
  bool shadow = false;  // resolved from shadow maps, at the shadow scale (D92)
  bool native = false;  // resolved through a reduced copy of the screen, at scale 1 (D127)
  Diligent::TEXTURE_FORMAT format = Diligent::TEX_FORMAT_UNKNOWN;
  bool cube = false;
  Diligent::RefCntAutoPtr<Diligent::ITexture> previous;  // of another scale: what it starts as (the photo mode)
  uint32_t address = 0;       // the guest texture's GPU address
  uint32_t guest_bytes = 0;   // what it covers in guest memory from there, as of its last resolve
  // The guest memory it covers was allocated again or written by the CPU since its last resolve (D70).
  bool invalidated = false;
  // That memory is marked written by the GPU and watched in the mirror, as of its last resolve (D70). It stays so
  // until a watch reports it, which invalidates the texture.
  bool watched = false;
  uint64_t last_resolve = 0;  // resolve counter, to find the newest at an address
  uint64_t last_used = 0;     // the frame it was last resolved to, sampled or presented (D52)
  uint64_t last_resolve_frame = 0;  // the frame of its last resolve, for the log
  // The guest's data in the memory it covers, as of the resolve that started watching it (D74).
  uint64_t guest_hash = 0;

  // Its newest resolve, when it is all it holds: the surface's `changed` then, and what was copied how.
  uint64_t copied_from = 0;
  std::array<int32_t, 12> copied_how{};
  // Its texture for the surface's, of the same size and format; `red_blue`: read with red and blue exchanged from now on.
  void Trade(HostTarget& host, bool red_blue = false);
  bool red_blue = false;
  TradeViews own;
  void ReadAs(bool exchanged);  // its views, for the texture it holds
  // A shadow map read from the depth it was drawn with (shadow_depth.h): `texture` is out of date then. Taking one gives the
  // surface the last one taken.
  bool TakeDepth(Diligent::IRenderDevice* device, HostTarget& depth);
  bool by_depth = false;
  Diligent::RefCntAutoPtr<Diligent::ITexture> depth_texture;
  DepthViews depth_views;
  Diligent::ITextureView* depth_target = nullptr;

  // Every slice as a 2D array, as the translated shaders sample 2D and stacked textures (not a cube).
  Diligent::ITextureView* ArrayView() const { return cube ? nullptr : array_view_; }
  // The six faces as a cube, for a cube texture.
  Diligent::ITextureView* CubeView() const { return cube ? array_view_ : nullptr; }
  // A render target view of one slice. Created on first use.
  Diligent::ITextureView* SliceView(uint32_t slice, uint32_t level = 0);
  // UFC3MONS: one level, every slice, as a 2D array shader resource. Created on first use.
  Diligent::ITextureView* LevelArrayView(uint32_t level);

  // A depth resolve into a k_24_8 or k_24_8_FLOAT texture writes depth and stencil as 32-bit words, which a
  // fetch may read as k_8_8_8_8 to get the stencil (GRAW's objective outline). The host texture holds the
  // depth; once a fetch reads it as k_8_8_8_8 (`read_packed`), the depth resolves into it also write the
  // words, as RGBA8, here (D64).
  bool read_packed = false;
  bool packed_written = false;  // by the newest resolve into this texture
  Diligent::ITextureView* PackedArrayView() const { return packed_array_view_; }
  // A render target view of one slice of the packed texture, which is created on first use.
  Diligent::ITextureView* PackedSliceView(Diligent::IRenderDevice* device, uint32_t slice);

 private:
  friend class ResolvedTextures;
  Diligent::ITextureView* array_view_ = nullptr;
  Diligent::RefCntAutoPtr<Diligent::ITextureView> slice_0_;
  std::vector<Diligent::RefCntAutoPtr<Diligent::ITextureView>> slice_views_;
  std::vector<Diligent::RefCntAutoPtr<Diligent::ITextureView>> level_views_;
  Diligent::RefCntAutoPtr<Diligent::ITexture> packed_;
  Diligent::ITextureView* packed_array_view_ = nullptr;
  std::vector<Diligent::RefCntAutoPtr<Diligent::ITextureView>> packed_slice_views_;
};

class ResolvedTextures {
 public:
  void Initialize(Diligent::IRenderDevice* device, const RenderScale& scale) {
    device_ = device;
    scale_ = scale;
    shadow_scale_ = scale;
  }
  void SetSceneScale(const SceneScale& scene) { scene_ = scene; }
  // The shadow maps' scale is the player's from now on: textures of another are made again. The photo mode's passes.
  void KeepShadowScale() { kept_shadow_ = shadow_scale_.y; }
  // The scale of the textures resolved from shadow maps (D92).
  void SetShadowScale(const RenderScale& scale) { shadow_scale_ = scale; }
  // Watches the guest memory the resolved textures cover, through the invalidation callbacks of the memory
  // `memory` mirrors (D70, D74); nullptr stops. The callbacks report on guest threads; the ranges are applied on
  // the renderer's thread, by the next call below.
  void Watch(GuestMemory* memory);
  GuestMemory* memory() const { return memory_; }  // UFC3MONS: the resolve write-back
  // `address` is the GPU (physical) base address, as fetch constants hold it; the size is the guest
  // texture's, `slices` 6 for a cube. Created on first use, at the render scale, with `shadow` at the shadow
  // scale (resolved from shadow maps, D92), with `native` at scale 1 (resolved through a reduced copy of the screen,
  // D127); nullptr for an unknown format.
  ResolvedTexture* GetOrCreate(uint32_t address, uint32_t guest_format, uint32_t width, uint32_t height,
                               uint32_t slices, bool cube = false, bool shadow = false, bool native = false, uint32_t mips = 1);
  ResolvedTexture* Find(uint32_t address, uint32_t guest_format, uint32_t width, uint32_t height,
                        uint32_t slices, bool cube = false, bool shadow = false, bool native = false);
  // The texture most recently resolved to `address`, whatever its format and size; with `cube`, only
  // among the cube textures, or only among the others. nullptr if that one was invalidated (D70): the guest
  // memory holds newer data.
  ResolvedTexture* FindNewest(uint32_t address);
  ResolvedTexture* FindNewest(uint32_t address, bool cube);
  // UFC3MONS: the newest valid texture a resolve wrote a level above 0 of at `address`, of that format and that
  // level's guest size; `level` set to it. For a fetch of that level as a texture of its own.
  ResolvedTexture* FindLevel(uint32_t address, uint32_t guest_format, uint32_t width, uint32_t height,
                             uint32_t& level);
  // UFC3MONS: a resolve wrote `level` of `texture` at `address`.
  void NoteLevel(ResolvedTexture* texture, uint32_t level, uint32_t address);
  // After a resolve into `texture`, which covers `guest_bytes` of guest memory: the newest at its address,
  // valid again, and that memory watched (D70).
  void Touch(ResolvedTexture* texture, uint32_t guest_bytes);
  // Sampled or presented this frame (D52).
  void MarkUsed(ResolvedTexture* texture) { texture->last_used = frame_; }
  bool WasResolvedThisFrame(const ResolvedTexture& texture) const {
    return texture.last_resolve_frame == frame_;
  }
  // Invalidates the textures the guest memory ranges queued by the watch overlap: always for a CPU write, else if the
  // guest's data there changed since the resolve (D74). The calls above apply them first; cheap when none is queued.
  void ApplyInvalidations();
  // Changes whenever what FindNewest returns may have changed (D83): a texture created, resolved to, invalidated or
  // freed.
  uint64_t generation() const { return generation_; }
  void TexturesChanged() { ++generation_; }
  bool FreesNext() const { return (frame_ + 1) % 600 == 0; }
  // A fetch found no valid resolved texture at `address`: if a resolve wrote there and its texture was invalidated
  // (D70) or freed (D52) since, the draw reads the guest's memory, which no resolve wrote. Counted, and the first
  // such addresses logged: the diagnosis of a texture the game resolved once and still samples.
  void NoteGuestRead(uint32_t address);
  uint32_t TakeGoneReads() {
    uint32_t reads = gone_reads_;
    gone_reads_ = 0;
    return reads;
  }
  size_t count() const { return textures_.size(); }
  // Textures invalidated since the last call, for the log.
  uint32_t TakeInvalidated() {
    uint32_t invalidated = invalidated_;
    invalidated_ = 0;
    return invalidated;
  }
  // Textures kept since the last call: their memory was allocated, released or reprotected, its data unchanged
  // (D74).
  uint32_t TakeKept() {
    uint32_t kept = kept_;
    kept_ = 0;
    return kept;
  }
  // Of those, the ones written before their pages were protected again: invalidated instead.
  uint32_t TakeKeptRaced() {
    uint32_t raced = kept_raced_;
    kept_raced_ = 0;
    return raced;
  }
  uint64_t bytes() const;  // of the host textures, for the log
  // After a frame: every 600 frames, the textures not used for `unused_frames` are freed if invalidated, or while
  // all the resolved textures take more than `keep_bytes`, the least recently used first (D96). Pointers to them
  // become invalid.
  Freed EndFrame(uint64_t unused_frames, uint64_t keep_bytes);
  bool failed = false;  // one could not be made
  // For a picture of the photo mode at another scale: the textures are put aside, and the resolves then go into larger
  // ones that start as copies of them. Back takes what was resolved meanwhile (Note) into the ones put aside with `copy`:
  // a game keeps textures it only adds to, such as its letters.
  void Aside() { aside_ = textures_; notes_.clear(); }
  template <typename F> void Each(F&& f) { for (auto& [key, texture] : textures_) if (texture.texture) f(texture); }
  void Note(const ResolvedTexture& texture, uint32_t slice, int32_t x, int32_t y, uint32_t width, uint32_t height);
  void Back(const std::function<void(ResolvedTexture& from, ResolvedTexture& to, uint32_t slice, const std::array<int32_t, 4>& rect)>& copy);

  // UFC3MONS: the guest's memory at a physical address, for the frame log.
  const uint8_t* GuestData(uint32_t address) const;
 private:
  // Address, format, width, height, slices, cube, shadow, native.
  using Key = std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, bool, bool, bool>;
  // The memory's invalidation callback: queues the range. `exact_range`: not a CPU write (an allocation, a
  // release, a protection change, a file read).
  static std::pair<uint32_t, uint32_t> OnMemoryInvalidated(void* context, uint32_t start, uint32_t length,
                                                           bool exact_range);
  uint64_t HashGuest(const ResolvedTexture& texture) const;

  Diligent::IRenderDevice* device_ = nullptr;
  RenderScale scale_, shadow_scale_;
  SceneScale scene_;
  std::map<Key, ResolvedTexture> textures_, aside_;
  float kept_shadow_ = 0.0f;
  std::set<std::pair<Key, std::array<int32_t, 5>>> notes_;
  std::unordered_map<uint32_t, std::pair<Key, uint32_t>> levels_;  // UFC3MONS: level address -> texture, level
  uint64_t counter_ = 0;
  uint64_t generation_ = 1;
  uint64_t frame_ = 0;
  GuestMemory* memory_ = nullptr;
  void* watch_ = nullptr;
  std::mutex pending_mutex_;
  struct Range {
    uint32_t first, last;
    bool cpu_write;
  };
  std::vector<Range> pending_;  // guarded by pending_mutex_
  std::vector<Range> applying_;
  std::atomic<bool> has_pending_{false};
  uint32_t invalidated_ = 0, logged_invalidations_ = 0, kept_ = 0, logged_kept_ = 0;
  uint32_t kept_raced_ = 0;  // kept, then written before the pages were protected again
  // The addresses resolves wrote whose textures are gone (invalidated or freed), until a resolve writes there again.
  struct Gone {
    uint32_t width, height, format;
    uint64_t last_resolve_frame, gone_frame;
    bool freed;
    bool logged;
  };
  std::map<uint32_t, Gone> gone_;
  uint32_t gone_reads_ = 0, logged_gone_reads_ = 0;
  void NoteGone(const ResolvedTexture& texture, bool freed);
};

// Whether a fetch of this guest format can read what a resolve wrote: not a block-compressed one, as a resolve never
// writes blocks of 4x4 texels; such a fetch reads the guest's data even at a resolve destination's address (D70).
bool ResolvableFormat(uint32_t texture_format);

// Host formats for guest formats (as the SDK's Vulkan backend chooses them). D24S8 depth is D24_UNORM_S8_UINT where the
// device has it as a depth target it can sample (`unorm24`), D32_FLOAT_S8X24_UINT otherwise, as D24FS8 always is (D103).
Diligent::TEXTURE_FORMAT HostColorFormat(uint32_t color_render_target_format);
Diligent::TEXTURE_FORMAT HostDepthFormat(uint32_t depth_render_target_format, bool unorm24);
// Whether the device has D24_UNORM_S8_UINT as a depth target it can sample (AMD's drivers do not, D103).
bool DepthUnorm24Supported(Diligent::IRenderDevice* device);
Diligent::TEXTURE_FORMAT HostTextureFormat(uint32_t texture_format);

}  // namespace native_x_renderer
