// NativeXRenderer - see textures.h.

#include "textures.h"

#include "guest_textures.h"
#include "targets.h"

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/graphics/pipeline/texture/util.h>

#include <fmt/format.h>

#include <algorithm>
#include <cmath>
#include <vector>

REXCVAR_DEFINE_INT32(native_x_renderer_debug_max_lod, -1, "NativeXRenderer",
                     "UFC3MONS diagnostic: caps every sampler's MaxLOD at this level (-1: off)");
REXCVAR_DEFINE_INT32(native_x_renderer_debug_min_lod, -1, "NativeXRenderer",
                     "UFC3MONS diagnostic: raises every sampler's MinLOD to this level where it has the levels (-1: off)");
REXCVAR_DEFINE_BOOL(native_x_renderer_debug_no_aniso, false, "NativeXRenderer",
                    "UFC3MONS diagnostic: no anisotropic filtering on any sampler (linear instead)");
REXCVAR_DEFINE_STRING(native_x_renderer_debug_white_texture, "", "NativeXRenderer",
                      "UFC3MONS diagnostic: a GPU texture address (hex); fetches of it bind opaque white instead");
REXCVAR_DEFINE_BOOL(native_x_renderer_placeholder_black, true, "NativeXRenderer",
                    "UFC3MONS: where no texture fits a fetch (dimension mismatch, unsupported format), bind transparent "
                    "black as the SDK's Vulkan path does; false: opaque white (NativeXRenderer's default)");

// The SDK's (rex/graphics): forces anisotropic filtering for eligible textures, -1 = the game's (D44).
REXCVAR_DECLARE(int32_t, anisotropic_override);
// The SDK's (rex/graphics/flags.h): fetch constants of the "invalid" types used as they are.
REXCVAR_DECLARE(bool, gpu_allow_invalid_fetch_constants);

namespace native_x_renderer {

using namespace Diligent;
namespace xenos = rex::graphics::xenos;
namespace texture_util = rex::graphics::texture_util;

namespace {

RefCntAutoPtr<ITexture> CreatePlaceholder(IRenderDevice* device, RESOURCE_DIMENSION type, const char* name,
                                          uint32_t texel = 0xFFFFFFFFu) {
  TextureDesc desc;
  desc.Name = name;
  desc.Type = type;
  desc.Width = 1;
  desc.Height = 1;
  desc.ArraySize = type == RESOURCE_DIM_TEX_CUBE ? 6 : 1;  // Depth for the 3D texture
  desc.Format = TEX_FORMAT_RGBA8_UNORM;
  desc.Usage = USAGE_IMMUTABLE;
  desc.BindFlags = BIND_SHADER_RESOURCE;
  std::vector<TextureSubResData> data(desc.ArraySize, TextureSubResData{&texel, 4, 4});
  TextureData initial{data.data(), uint32_t(data.size())};
  RefCntAutoPtr<ITexture> texture;
  device->CreateTexture(desc, &initial, &texture);
  return texture;
}

TEXTURE_ADDRESS_MODE AddressMode(xenos::ClampMode mode) {
  switch (mode) {
    case xenos::ClampMode::kRepeat:
      return TEXTURE_ADDRESS_WRAP;
    case xenos::ClampMode::kClampToEdge:
    case xenos::ClampMode::kClampToHalfway:
      return TEXTURE_ADDRESS_CLAMP;
    case xenos::ClampMode::kClampToBorder:
      return TEXTURE_ADDRESS_BORDER;
    default:
      // Mirrored modes. The mirror-once modes need samplerMirrorClampToEdge, which DiligentCore does not
      // enable: approximated with mirroring.
      return TEXTURE_ADDRESS_MIRROR;
  }
}

// Whether a fetch reads a depth resolve's memory as k_8_8_8_8: the depth and stencil words, as bytes (D64).
bool ReadsPackedWords(const ResolvedTexture& texture, const xenos::xe_gpu_texture_fetch_t& fetch, bool cube) {
  auto guest_format = xenos::TextureFormat(texture.guest_format);
  return !cube && fetch.format == xenos::TextureFormat::k_8_8_8_8 &&
         (guest_format == xenos::TextureFormat::k_24_8 || guest_format == xenos::TextureFormat::k_24_8_FLOAT);
}

// Whether a fetch may read a resolved texture: of a texture, in a format a resolve writes (D70).
// UFC3MONS: with gpu_allow_invalid_fetch_constants, as the SDK's texture cache does, a fetch constant of the "invalid
// texture" type (0) is a texture too. UFC 3's final composition samples the scene and its post-processing through
// such fetch constants (type 0, clamp bits set); without this they read guest memory, which resolves do not write,
// and the 3D scene came out black.
bool MayReadResolve(const xenos::xe_gpu_texture_fetch_t& fetch) {
  const bool texture = fetch.type == xenos::FetchConstantType::kTexture ||
                       (fetch.type == xenos::FetchConstantType::kInvalidTexture &&
                        REXCVAR_GET(gpu_allow_invalid_fetch_constants));
  return texture && ResolvableFormat(uint32_t(fetch.format));
}

}  // namespace

bool Textures::Initialize(IRenderDevice* device, ResolvedTextures& resolved, GuestTextures& guest) {
  device_ = device;
  resolved_ = &resolved;
  guest_ = &guest;
  // UFC3MONS: the SDK's Vulkan path binds transparent black (kInvalidTextureFetchFallbackColor) where no texture
  // fits (a dimension mismatch, an unsupported format); NativeXRenderer bound opaque white. UFC 3's main pass samples
  // a 2D DXT1 texture as a cube (150 look-ups a frame in a fight): black on the Legacy path, white here, which lit
  // the fighters' hair and skin too brightly. native_x_renderer_placeholder_black (on) follows the SDK.
  const uint32_t placeholder_texel = REXCVAR_GET(native_x_renderer_placeholder_black) ? 0u : 0xFFFFFFFFu;
  placeholder_2d_ =
      CreatePlaceholder(device, RESOURCE_DIM_TEX_2D_ARRAY, "NativeXRenderer placeholder 2D", placeholder_texel);
  placeholder_3d_ = CreatePlaceholder(device, RESOURCE_DIM_TEX_3D, "NativeXRenderer placeholder 3D", placeholder_texel);
  placeholder_cube_ =
      CreatePlaceholder(device, RESOURCE_DIM_TEX_CUBE, "NativeXRenderer placeholder cube", placeholder_texel);
  placeholder_packed_ = CreatePlaceholder(device, RESOURCE_DIM_TEX_2D_ARRAY, "NativeXRenderer placeholder packed", 0);
  if (!placeholder_2d_ || !placeholder_3d_ || !placeholder_cube_ || !placeholder_packed_) return false;
  placeholder_views_[0] = placeholder_2d_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
  placeholder_views_[1] = placeholder_3d_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
  placeholder_views_[2] = placeholder_cube_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
  return true;
}

void Textures::Sync() {
  resolved_->ApplyInvalidations();
  uint64_t resolved = resolved_->generation(), guest = guest_->generation();
  if (resolved != resolved_generation_ || guest != guest_generation_) {
    resolved_generation_ = resolved;
    guest_generation_ = guest;
    ++generation_;
  }
}

void Textures::Count(uint8_t kind) {
  switch (kind) {
    case 0:
      ++stats_.resolved;
      break;
    case 1:
      ++stats_.guest;
      break;
    case 2:
      ++stats_.placeholders;
      break;
    default:
      ++stats_.other_dimension;
      break;
  }
}

ITextureView* Textures::View(uint32_t fetch_constant, const xenos::xe_gpu_texture_fetch_t& fetch,
                             xenos::FetchOpDimension dimension, bool is_signed) {
  Sync();
  uint32_t dimension_index = dimension == xenos::FetchOpDimension::k3DOrStacked ? 1
                             : dimension == xenos::FetchOpDimension::kCube      ? 2
                                                                                 : 0;
  Kept<ViewFound>& kept = views_[(fetch_constant * 3 + dimension_index) * 2 + uint32_t(is_signed)];
  if (!kept.Matches(fetch, generation_)) {
    ViewFound found;
    found.view =
        FindView(fetch, fetch_constant, dimension, is_signed, found.kind, found.guest_read, found.packed_address);
    kept.Keep(fetch, generation_, found);
  } else if (kept.value.guest_read) {
    resolved_->NoteGuestRead(fetch.base_address << 12);  // counted per fetch, as when it is looked up
  }
  if (const std::string& debug = REXCVAR_GET(native_x_renderer_debug_white_texture); !debug.empty()) {
    static RefCntAutoPtr<ITexture> white;
    if (!white) white = CreatePlaceholder(device_, RESOURCE_DIM_TEX_2D_ARRAY, "NativeXRenderer debug white", 0xFFFFFFFFu);
    uint32_t address = fetch.base_address << 12;
    address = address >= 0xE0000000u ? ((address + 0x1000) & 0x1FFFFFFFu) : (address & 0x1FFFFFFFu);
    bool listed = false;
    for (size_t at = 0; at < debug.size();) {
      size_t comma = debug.find(',', at);
      std::string token = debug.substr(at, comma - at);
      listed |= token == "cubes" ? dimension == xenos::FetchOpDimension::kCube
                                 : address == uint32_t(std::stoul(token, nullptr, 16));
      at = comma == std::string::npos ? debug.size() : comma + 1;
    }
    static RefCntAutoPtr<ITexture> white_cube;
    if (!white_cube) white_cube = CreatePlaceholder(device_, RESOURCE_DIM_TEX_CUBE, "NativeXRenderer debug white cube", 0xFFFFFFFFu);
    if (white_cube && listed && dimension == xenos::FetchOpDimension::kCube) {
      if (g_frame_log) g_frame_log_textures += fmt::format(" [t{} WHITE CUBE]", fetch_constant);
      return white_cube->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    }
    if (white && listed && dimension != xenos::FetchOpDimension::k3DOrStacked &&
        dimension != xenos::FetchOpDimension::kCube) {
      static uint32_t logged = 0;
      if (logged++ < 8) REXLOG_INFO("[native_x_renderer] debug white texture bound for {:#x} (fetch {})", address, fetch_constant);
      if (g_frame_log) g_frame_log_textures += fmt::format(" [t{} WHITE]", fetch_constant);
      return white->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    }
  }
  if (kept.value.guest_read) record_.guest_reads.push_back(fetch.base_address << 12);
  if (kept.value.packed_address) packed_read_ = record_.packed = kept.value.packed_address;
  Count(kept.value.kind);
  ++record_.counts[std::min<uint32_t>(kept.value.kind, 3)];
  if (g_frame_log) {
    // UFC3MONS: the look-up, for the frame log: the fetch constant's six dwords and what was bound.
    uint32_t d[6];
    std::memcpy(d, &fetch, sizeof(d));
    static const char* kKinds[] = {"resolve", "guest", "placeholder", "other-dimension"};
    g_frame_log_textures += fmt::format(" [t{} dim{} {:08x} {:08x} {:08x} {:08x} {:08x} {:08x} -> {}", fetch_constant,
                                        uint32_t(dimension), d[0], d[1], d[2], d[3], d[4], d[5],
                                        kKinds[std::min<uint32_t>(kept.value.kind, 3)]);
    if (kept.value.kind == 0) {
      if (const ResolvedTexture* t = resolved_->FindNewest(fetch.base_address << 12, dimension_index == 2)) {
        g_frame_log_textures += fmt::format(" {:#x} {}x{} f{} mips{} resolved@frame{}", t->address, t->guest_width,
                                            t->guest_height, t->guest_format, t->mips, t->last_resolve_frame);
      }
    }
    if (kept.value.kind == 1) {  // the guest's data now (its first 64 KB): whether it changed under the same address
      const uint8_t* p = resolved_->GuestData(fetch.base_address << 12);
      uint32_t hash = 2166136261u;
      for (uint32_t i = 0; p && i < 65536; ++i) hash = (hash ^ p[i]) * 16777619u;
      g_frame_log_textures += fmt::format(" h{:08x}", hash);
    }
    g_frame_log_textures += "]";
  }
  return kept.value.view;
}

int32_t Textures::AnisotropicOverride() const { return REXCVAR_GET(anisotropic_override); }

void Textures::Replay(const DrawRecord& record) {
  stats_.resolved += record.counts[0];
  stats_.guest += record.counts[1];
  stats_.placeholders += record.counts[2];
  stats_.other_dimension += record.counts[3];
  for (uint32_t address : record.guest_reads) resolved_->NoteGuestRead(address);
  if (record.packed) packed_read_ = record.packed;
}

// UFC3MONS: the resolved texture whose level above 0 a fetch reads as a texture of its own (FindLevel).
ResolvedTexture* Textures::FindResolvedLevel(const xenos::xe_gpu_texture_fetch_t& fetch, bool cube) {
  if (cube || fetch.dimension != xenos::DataDimension::k2DOrStacked) return nullptr;
  uint32_t level = 0;
  return resolved_->FindLevel(fetch.base_address << 12, uint32_t(fetch.format), fetch.size_2d.width + 1,
                              fetch.size_2d.height + 1, level);
}

ITextureView* Textures::FindView(const xenos::xe_gpu_texture_fetch_t& fetch, uint32_t fetch_constant,
                                 xenos::FetchOpDimension dimension, bool is_signed, uint8_t& kind, bool& guest_read,
                                 uint32_t& packed_address) {
  guest_read = false;
  packed_address = 0;
  bool flat = dimension != xenos::FetchOpDimension::k3DOrStacked && dimension != xenos::FetchOpDimension::kCube;
  bool cube = dimension == xenos::FetchOpDimension::kCube;
  if ((flat || cube) && MayReadResolve(fetch)) {
    if (ResolvedTexture* texture = resolved_->FindNewest(fetch.base_address << 12, cube)) {
      if (ReadsPackedWords(*texture, fetch, cube)) {
        // Depth resolves into it write the words from now on; until then zero words, no stencil (D64).
        texture->read_packed = true;
        resolved_->MarkUsed(texture);
        if (texture->packed_written && texture->PackedArrayView()) {
          kind = 0;
          packed_address = texture->address;
          return texture->PackedArrayView();
        }
        kind = 2;
        return placeholder_packed_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
      }
      if (ITextureView* view = cube ? texture->CubeView() : texture->ArrayView()) {
        resolved_->MarkUsed(texture);
        kind = 0;
        return view;
      }
    } else if (ResolvedTexture* level_texture = FindResolvedLevel(fetch, cube)) {
      // UFC3MONS: a level above 0 of a resolved texture, fetched as a texture of its own.
      uint32_t level = 0;
      resolved_->FindLevel(fetch.base_address << 12, uint32_t(fetch.format), fetch.size_2d.width + 1,
                           fetch.size_2d.height + 1, level);
      if (ITextureView* view = level_texture->LevelArrayView(level)) {
        resolved_->MarkUsed(level_texture);
        kind = 0;
        return view;
      }
    } else {
      resolved_->NoteGuestRead(fetch.base_address << 12);
      guest_read = true;
    }
  }
  bool other_dimension;
  if (ITextureView* view = guest_->GetView(fetch_constant, dimension, is_signed, other_dimension)) {
    kind = 1;
    return view;
  }
  kind = other_dimension ? 3 : 2;
  if (dimension == xenos::FetchOpDimension::k3DOrStacked) return placeholder_views_[1];
  if (dimension == xenos::FetchOpDimension::kCube) return placeholder_views_[2];
  return placeholder_views_[0];
}

bool Textures::IsResolutionScaled(uint32_t fetch_constant, const xenos::xe_gpu_texture_fetch_t& fetch) {
  bool flat = fetch.dimension == xenos::DataDimension::k1D || fetch.dimension == xenos::DataDimension::k2DOrStacked;
  if (!flat || !MayReadResolve(fetch)) return false;
  Sync();
  Kept<bool>& kept = resolved_kept_[fetch_constant];
  if (!kept.Matches(fetch, generation_)) {
    ResolvedTexture* texture = resolved_->FindNewest(fetch.base_address << 12, false);
    if (!texture) texture = FindResolvedLevel(fetch, false);
    kept.Keep(fetch, generation_, texture && texture->ArrayView() && !texture->native);
  }
  return kept.value;
}

const ResolvedTexture* Textures::Resolved(const xenos::xe_gpu_texture_fetch_t& fetch) {
  bool flat = fetch.dimension == xenos::DataDimension::k1D || fetch.dimension == xenos::DataDimension::k2DOrStacked;
  if (!flat || !MayReadResolve(fetch)) return nullptr;
  Sync();
  ResolvedTexture* texture = resolved_->FindNewest(fetch.base_address << 12, false);
  return texture && texture->ArrayView() ? texture : nullptr;
}

void Textures::HostSwizzle(uint32_t fetch_constant, const xenos::xe_gpu_texture_fetch_t& fetch, uint32_t& swizzle,
                           uint8_t& signs) {
  Sync();
  Kept<SwizzleFound>& kept = swizzles_[fetch_constant];
  if (!kept.Matches(fetch, generation_)) {
    SwizzleFound found;
    FindSwizzle(fetch_constant, fetch, found.swizzle, found.signs);
    kept.Keep(fetch, generation_, found);
  }
  swizzle = kept.value.swizzle;
  signs = kept.value.signs;
}

void Textures::FindSwizzle(uint32_t fetch_constant, const xenos::xe_gpu_texture_fetch_t& fetch, uint32_t& swizzle,
                           uint8_t& signs) const {
  bool flat = fetch.dimension == xenos::DataDimension::k1D || fetch.dimension == xenos::DataDimension::k2DOrStacked;
  bool cube = fetch.dimension == xenos::DataDimension::kCube;
  if ((flat || cube) && MayReadResolve(fetch)) {
    if (ResolvedTexture* texture = resolved_->FindNewest(fetch.base_address << 12, cube)) {
      bool packed = ReadsPackedWords(*texture, fetch, cube);
      if (packed || (cube ? texture->CubeView() : texture->ArrayView())) {
        uint32_t host_format_swizzle;
        switch (packed ? TEX_FORMAT_RGBA8_UNORM : texture->format) {
          case TEX_FORMAT_R8_UNORM:
          case TEX_FORMAT_R16_UNORM:
          case TEX_FORMAT_R16_FLOAT:
          case TEX_FORMAT_R32_FLOAT:
            host_format_swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR;
            break;
          case TEX_FORMAT_RG8_UNORM:
          case TEX_FORMAT_RG16_UNORM:
          case TEX_FORMAT_RG16_FLOAT:
          case TEX_FORMAT_RG32_FLOAT:
            host_format_swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG;
            break;
          default:
            host_format_swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
            break;
        }
        swizzle = rex::graphics::TextureCache::GuestToHostSwizzle(fetch.swizzle, host_format_swizzle);
        signs = texture_util::SwizzleSigns(fetch);
        return;
      }
    }
  }
  swizzle = guest_->GetActiveTextureHostSwizzle(fetch_constant);
  signs = guest_->GetActiveTextureSwizzledSigns(fetch_constant);
}

ISampler* Textures::Sampler(const xenos::xe_gpu_texture_fetch_t& fetch,
                            const rex::graphics::SpirvShader::SamplerBinding& binding, float lod_bias, int32_t anisotropic) {
  bool point = ReadsPacked(binding.fetch_constant, fetch);
  const uint32_t hd_levels = point ? 0 : guest_->HdLevels(binding.fetch_constant);
  std::array<uint32_t, 9> key;
  std::memcpy(key.data(), &fetch, sizeof(fetch));
  key[6] = uint32_t(binding.fetch_constant) | uint32_t(binding.mag_filter) << 5 | uint32_t(binding.min_filter) << 7 |
           uint32_t(binding.mip_filter) << 9 | uint32_t(binding.aniso_filter) << 11 | uint32_t(point) << 14 | hd_levels << 15;
  std::memcpy(&key[7], &lod_bias, sizeof(lod_bias));
  key[8] = uint32_t(anisotropic);
  SamplerKept& kept = samplers_kept_[(key[6] * UINT32_C(0x9E3779B1)) >> 25];
  if (!kept.sampler || kept.key != key) {
    kept.sampler = FindSampler(fetch, binding, lod_bias, anisotropic, point, hd_levels);
    kept.key = key;
  }
  if (g_frame_log) {  // UFC3MONS: the sampler's inputs, for the frame log
    xenos::ClampMode cx, cy, cz;
    texture_util::GetClampModesForDimension(fetch, cx, cy, cz);
    uint32_t mip_min = 0, mip_max = 0;
    texture_util::GetSubresourcesFromFetchConstant(fetch, nullptr, nullptr, nullptr, nullptr, nullptr, &mip_min,
                                                   &mip_max);
    g_frame_log_textures += fmt::format(" [s fc{} clamp {}{} filt {}{}{}/{}{}{} aniso {}/{} host-aniso {} border {} mips {}-{} bias {:.3g}{}]",
                                        binding.fetch_constant, uint32_t(cx), uint32_t(cy), uint32_t(binding.mag_filter),
                                        uint32_t(binding.min_filter), uint32_t(binding.mip_filter),
                                        uint32_t(fetch.mag_filter), uint32_t(fetch.min_filter),
                                        uint32_t(fetch.mip_filter), uint32_t(binding.aniso_filter),
                                        uint32_t(fetch.aniso_filter),
                                        kept.sampler ? kept.sampler->GetDesc().MaxAnisotropy : 0,
                                        uint32_t(fetch.border_color), mip_min, mip_max,
                                        lod_bias, point ? " point" : "");
  }
  return kept.sampler;
}

// A depth resolve's words (D64) filtered between texels would mix the bytes of different depths. On the console a
// game reads them at its texels' centers; at another scale those fall between the host's texels, and Guitar Hero 5's
// depth restored from them (D113) had bands of wrong depth: the nearest texel is taken instead.
bool Textures::ReadsPacked(uint32_t fetch_constant, const xenos::xe_gpu_texture_fetch_t& fetch) {
  if (fetch.format != xenos::TextureFormat::k_8_8_8_8 || fetch.dimension != xenos::DataDimension::k2DOrStacked ||
      !MayReadResolve(fetch)) {
    return false;
  }
  Sync();
  Kept<bool>& kept = packed_kept_[fetch_constant];
  if (!kept.Matches(fetch, generation_)) {
    ResolvedTexture* texture = resolved_->FindNewest(fetch.base_address << 12, false);
    kept.Keep(fetch, generation_, texture && ReadsPackedWords(*texture, fetch, false));
  }
  return kept.value;
}

ISampler* Textures::FindSampler(const xenos::xe_gpu_texture_fetch_t& fetch,
                                const rex::graphics::SpirvShader::SamplerBinding& binding, float lod_bias, int32_t forced, bool point,
                                uint32_t hd_levels) {
  // As the SDK's texture caches derive it (GetSamplerParameters), without the host format checks.
  xenos::ClampMode clamp_x, clamp_y, clamp_z;
  texture_util::GetClampModesForDimension(fetch, clamp_x, clamp_y, clamp_z);
  auto pick = [](xenos::TextureFilter binding_filter, xenos::TextureFilter fetch_filter) {
    return binding_filter == xenos::TextureFilter::kUseFetchConst ? fetch_filter : binding_filter;
  };
  xenos::TextureFilter mag = pick(binding.mag_filter, fetch.mag_filter);
  xenos::TextureFilter min = pick(binding.min_filter, fetch.min_filter);
  xenos::TextureFilter mip = pick(binding.mip_filter, fetch.mip_filter);
  xenos::AnisoFilter aniso = binding.aniso_filter == xenos::AnisoFilter::kUseFetchConst ? fetch.aniso_filter
                                                                                         : binding.aniso_filter;
  if (point) {
    mag = min = mip = xenos::TextureFilter::kPoint;
    aniso = xenos::AnisoFilter::kDisabled;
  }
  uint32_t mip_min_level = 0, mip_max_level = 0;
  texture_util::GetSubresourcesFromFetchConstant(fetch, nullptr, nullptr, nullptr, nullptr, nullptr,
                                                 &mip_min_level, &mip_max_level);
  // UFC3MONS: the levels the cache made for a texture that has none.
  if (uint32_t generated = GeneratedMips(fetch)) {
    mip_max_level = generated;
    if (!point) mip = xenos::TextureFilter::kLinear;
  }
  // An HD replacement's levels down to the game's own size: without them a picture of the interface shown smaller than
  // its replacement would skip texels and shimmer.
  if (hd_levels) {
    if (mip_max_level <= mip_min_level || mip == xenos::TextureFilter::kBaseMap) {
      mip_max_level = mip_min_level;
      mip = xenos::TextureFilter::kLinear;
    }
    mip_max_level += hd_levels;
  }
  bool base_map = mip == xenos::TextureFilter::kBaseMap;
  // anisotropic_override as the SDK's texture caches apply it (D44): to textures with mips, linear
  // filtering and no base map.
  if (forced > -1 && forced < 6 && mip_max_level > mip_min_level && !base_map &&
      mag == xenos::TextureFilter::kLinear && min == xenos::TextureFilter::kLinear &&
      (mip == xenos::TextureFilter::kPoint || mip == xenos::TextureFilter::kLinear)) {
    aniso = xenos::AnisoFilter(forced);
  }
  aniso = std::min(aniso, xenos::AnisoFilter::kMax_16_1);
  if (REXCVAR_GET(native_x_renderer_debug_no_aniso)) aniso = xenos::AnisoFilter::kDisabled;
  // At most what the device supports (16x on desktop GPUs). kMax_1_1 is 1x, each level doubles it.
  uint32_t supported = std::max<uint32_t>(device_->GetAdapterInfo().Sampler.MaxAnisotropy, 1);
  while (aniso > xenos::AnisoFilter::kMax_1_1 && (1u << (uint32_t(aniso) - 1)) > supported) {
    aniso = xenos::AnisoFilter(uint32_t(aniso) - 1);
  }
  xenos::BorderColor border = fetch.border_color;

  uint64_t key = uint64_t(clamp_x) | uint64_t(clamp_y) << 3 | uint64_t(clamp_z) << 6 | uint64_t(mag) << 9 |
                 uint64_t(min) << 11 | uint64_t(mip) << 13 | uint64_t(aniso) << 15 | uint64_t(border) << 18 |
                 uint64_t(mip_min_level) << 20 | uint64_t(uint16_t(int16_t(std::lround(lod_bias * 256.0f)))) << 24 |
                 uint64_t(mip_max_level) << 40;
  auto it = samplers_.find(key);
  if (it != samplers_.end()) return it->second;

  SamplerDesc desc;
  desc.Name = "NativeXRenderer sampler";
  if (aniso != xenos::AnisoFilter::kDisabled) {
    desc.MinFilter = desc.MagFilter = desc.MipFilter = FILTER_TYPE_ANISOTROPIC;
    desc.MaxAnisotropy = 1u << (uint32_t(aniso) - uint32_t(xenos::AnisoFilter::kMax_1_1));
  } else {
    desc.MagFilter = mag == xenos::TextureFilter::kLinear ? FILTER_TYPE_LINEAR : FILTER_TYPE_POINT;
    desc.MinFilter = min == xenos::TextureFilter::kLinear ? FILTER_TYPE_LINEAR : FILTER_TYPE_POINT;
    desc.MipFilter = mip == xenos::TextureFilter::kLinear ? FILTER_TYPE_LINEAR : FILTER_TYPE_POINT;
  }
  desc.AddressU = AddressMode(clamp_x);
  desc.AddressV = AddressMode(clamp_y);
  desc.AddressW = AddressMode(clamp_z);
  float white = border == xenos::BorderColor::k_ABGR_White ? 1.0f : 0.0f;
  desc.BorderColor[0] = desc.BorderColor[1] = desc.BorderColor[2] = desc.BorderColor[3] = white;
  desc.MipLODBias = lod_bias;
  desc.MinLOD = float(mip_min_level);
  // UFC3MONS: at most the fetch constant's last level, as the SDK's samplers: a resolved texture's view holds every
  // level resolves wrote (UFC 3's created-fighter composition has 4), and a fetch of its base level only (mips 0-0)
  // sampled level 2 by its LOD: every DXT block the compressor made came out one flat color.
  desc.MaxLOD = base_map ? desc.MinLOD + 0.25f : float(std::max(mip_max_level, mip_min_level));
  if (int32_t floor_level = REXCVAR_GET(native_x_renderer_debug_min_lod); floor_level >= 0) {
    desc.MinLOD = std::min(std::max(desc.MinLOD, float(floor_level)), desc.MaxLOD);
  }
  if (int32_t cap = REXCVAR_GET(native_x_renderer_debug_max_lod); cap >= 0) {
    desc.MaxLOD = std::max(desc.MinLOD, std::min(desc.MaxLOD, float(cap)));
  }
  RefCntAutoPtr<ISampler>& sampler = samplers_[key];
  device_->CreateSampler(desc, &sampler);
  return sampler;
}

}  // namespace native_x_renderer
