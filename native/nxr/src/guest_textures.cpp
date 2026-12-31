// NativeXRenderer - see guest_textures.h.

#include "guest_textures.h"

#include "bc1_mips.h"
#include "guest_memory.h"
#include "hd_textures.h"
#include "spirv_patch.h"
#include "targets.h"

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/graphics/pipeline/texture/info.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/hash.h>
#include <rex/logging.h>
#include <rex/math.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "GraphicsAccessories.hpp"
#include "Shader.h"
#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif
#include <vulkan/vulkan_core.h>
#include "RenderDeviceVk.h"

REXCVAR_DEFINE_BOOL(native_x_renderer_generate_mips, true, "NativeXRenderer",
                    "NativeXRenderer: make the mips of repeating DXT1 and DXT4_5 textures that have none (UFC 3's canvas)");
REXCVAR_DEFINE_INT32(native_x_renderer_drop_old_textures, 1, "NativeXRenderer",
                     "With the texture pack on, at the end of a track's load, let go of the game's own textures nothing drew since it "
                     "began: 1 those whose memory the game wrote over, 2 the others too, 0 none");
REXCVAR_DEFINE_BOOL(native_x_renderer_check_mips, false, "NativeXRenderer",
                    "UFC3MONS diagnostic: log the textures whose own first mip does not match their base level");

namespace native_x_renderer {

// The SDK's precompiled SPIR-V texture load shaders (generated with Xenia's `xb buildshaders`).
namespace load_shaders {
#include "vulkan_spirv/texture_load_128bpb_cs.h"
#include "vulkan_spirv/texture_load_16bpb_cs.h"
#include "vulkan_spirv/texture_load_32bpb_cs.h"
#include "vulkan_spirv/texture_load_64bpb_cs.h"
#include "vulkan_spirv/texture_load_8bpb_cs.h"
#include "vulkan_spirv/texture_load_bgrg8_rgb8_cs.h"
#include "vulkan_spirv/texture_load_ctx1_cs.h"
#include "vulkan_spirv/texture_load_depth_float_cs.h"
#include "vulkan_spirv/texture_load_depth_unorm_cs.h"
#include "vulkan_spirv/texture_load_dxn_rg8_cs.h"
#include "vulkan_spirv/texture_load_dxt1_rgba8_cs.h"
#include "vulkan_spirv/texture_load_dxt3_rgba8_cs.h"
#include "vulkan_spirv/texture_load_dxt3a_cs.h"
#include "vulkan_spirv/texture_load_dxt5_rgba8_cs.h"
#include "vulkan_spirv/texture_load_dxt5a_r8_cs.h"
#include "vulkan_spirv/texture_load_gbgr8_rgb8_cs.h"
#include "vulkan_spirv/texture_load_r10g11b11_rgba16_cs.h"
#include "vulkan_spirv/texture_load_r11g11b10_rgba16_cs.h"
#include "vulkan_spirv/texture_load_r4g4b4a4_rgba8_cs.h"
#include "vulkan_spirv/texture_load_r5g5b5a1_b5g5r5a1_cs.h"
#include "vulkan_spirv/texture_load_r5g5b6_b5g6r5_swizzle_rbga_cs.h"
#include "vulkan_spirv/texture_load_r5g6b5_rgba8_cs.h"
}  // namespace load_shaders

using namespace Diligent;
namespace rg = rex::graphics;
namespace xenos = rex::graphics::xenos;
namespace texture_util = rex::graphics::texture_util;

namespace {

using rex::graphics::xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
using rex::graphics::xenos::XE_GPU_TEXTURE_SWIZZLE_RGBB;
using rex::graphics::xenos::XE_GPU_TEXTURE_SWIZZLE_RGGG;
using rex::graphics::xenos::XE_GPU_TEXTURE_SWIZZLE_RRRR;

// Swaps red and blue in a host format swizzle: for formats whose DiligentCore Vulkan format stores them in
// the opposite order to the DXGI format the load shader writes (RGB10A2_UNORM is A2R10G10B10 there).
constexpr uint32_t SwapRedBlue(uint32_t swizzle) {
  uint32_t result = 0;
  for (uint32_t i = 0; i < 4; ++i) {
    uint32_t component = (swizzle >> (3 * i)) & 0b111;
    if (component == 0) {
      component = 2;
    } else if (component == 2) {
      component = 0;
    }
    result |= component << (3 * i);
  }
  return result;
}

// Names for the load shaders' resources (their SPIR-V is stripped): set 0 is the destination, set 1 the
// source, both binding 0 (the SDK's Vulkan backend, kLoadDescriptorSetIndex*), plus the push constants.
const std::vector<spirv::ResourceName> kLoadShaderNames = {
    {0, 0, false, "XeTextureLoadDest"},
    {1, 0, false, "XeTextureLoadSource"},
    {0, 0, true, "XeTextureLoadConstants"},
};

}  // namespace

// Indexed by xenos::TextureFormat. The SDK's D3D12 table (DiligentCore's formats are DXGI's), with these
// changes:
//   - formats whose DiligentCore Vulkan mapping does not match the DXGI layout: 2_10_10_10 keeps the format
//     and swaps red and blue in the swizzle; 5_6_5 and 4_4_4_4 are expanded to RGBA8 (as the SDK's Vulkan
//     backend does when the 16-bit formats are unsupported); DXT3A_AS_1_1_1_1 is not supported yet;
//   - Y'CbCr formats use their RGB8 decompression.
// 1_5_5_5 is the D3D12 table's B5G5R5A1 (D105): with NativeXRenderer's DiligentCore patch 0008, B5G5R5A1_UNORM is
// Vulkan's A1R5G5B5_UNORM_PACK16, Direct3D's bit layout, as in the SDK's Vulkan backend.
// The signed formats are those the SDK's Vulkan backend reads from the same bits through a view of another format
// (D85): 8- and 16-bit normalized components. The others the SDK loads into a separate signed texture
// (10_11_11, 11_11_10) or does not support signed: their signed bindings read the unsigned data.
// DXT1 stays compressed as BC1 (D33): with NativeXRenderer's DiligentCore patch 0002, BC1_UNORM is Vulkan's BC1
// with 1-bit alpha, as in Direct3D.
// Block-compressed formats fall back to decompression when their size is not a multiple of the block, or
// when the device has no BC formats (GetHostFormat).
const GuestTextures::HostFormat GuestTextures::kHostFormats[64] = {
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_1_REVERSE
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_1
    {TEX_FORMAT_R8_UNORM, kLoadShaderIndex8bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR, TEX_FORMAT_R8_SNORM},  // k_8
    {TEX_FORMAT_B5G5R5A1_UNORM, kLoadShaderIndexR5G5B5A1ToB5G5R5A1, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_1_5_5_5
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexR5G6B5ToRGBA8, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_5_6_5
    // k_6_5_5: green bits in blue, blue in green (DXGI B5G6R5 is Vulkan R5G6B5; DiligentCore's B5G6R5 is
    // Vulkan B5G6R5): red and blue swapped on top.
    {TEX_FORMAT_B5G6R5_UNORM, kLoadShaderIndexR5G5B6ToB5G6R5WithRBGASwizzle, false,
     SwapRedBlue(XE_GPU_MAKE_TEXTURE_SWIZZLE(R, B, G, G))},
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA,
     TEX_FORMAT_RGBA8_SNORM},  // k_8_8_8_8
    {TEX_FORMAT_RGB10A2_UNORM, kLoadShaderIndex32bpb, false, SwapRedBlue(XE_GPU_TEXTURE_SWIZZLE_RGBA)},  // k_2_10_10_10
    {TEX_FORMAT_R8_UNORM, kLoadShaderIndex8bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR, TEX_FORMAT_R8_SNORM},  // k_8_A
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_8_B
    {TEX_FORMAT_RG8_UNORM, kLoadShaderIndex16bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGGG, TEX_FORMAT_RG8_SNORM},  // k_8_8
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexGBGR8ToRGB8, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_Cr_Y1_Cb_Y0_REP
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexBGRG8ToRGB8, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_Y1_Cr_Y0_Cb_REP
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_16_16_EDRAM
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_8_8_8_8_A
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexRGBA4ToRGBA8, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_4_4_4_4
    {TEX_FORMAT_RGBA16_UNORM, kLoadShaderIndexR11G11B10ToRGBA16, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_10_11_11
    {TEX_FORMAT_RGBA16_UNORM, kLoadShaderIndexR10G11B11ToRGBA16, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_11_11_10
    {TEX_FORMAT_BC1_UNORM, kLoadShaderIndex64bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT1
    {TEX_FORMAT_BC2_UNORM, kLoadShaderIndex128bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT2_3
    {TEX_FORMAT_BC3_UNORM, kLoadShaderIndex128bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT4_5
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_16_16_16_16_EDRAM
    {TEX_FORMAT_R32_FLOAT, kLoadShaderIndexDepthUnorm, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_24_8
    {TEX_FORMAT_R32_FLOAT, kLoadShaderIndexDepthFloat, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_24_8_FLOAT
    {TEX_FORMAT_R16_UNORM, kLoadShaderIndex16bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR, TEX_FORMAT_R16_SNORM},  // k_16
    {TEX_FORMAT_RG16_UNORM, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGGG,
     TEX_FORMAT_RG16_SNORM},  // k_16_16
    {TEX_FORMAT_RGBA16_UNORM, kLoadShaderIndex64bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA,
     TEX_FORMAT_RGBA16_SNORM},  // k_16_16_16_16
    {TEX_FORMAT_R16_FLOAT, kLoadShaderIndex16bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_16_EXPAND
    {TEX_FORMAT_RG16_FLOAT, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_16_16_EXPAND
    {TEX_FORMAT_RGBA16_FLOAT, kLoadShaderIndex64bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_16_16_16_16_EXPAND
    {TEX_FORMAT_R16_FLOAT, kLoadShaderIndex16bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_16_FLOAT
    {TEX_FORMAT_RG16_FLOAT, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_16_16_FLOAT
    {TEX_FORMAT_RGBA16_FLOAT, kLoadShaderIndex64bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_16_16_16_16_FLOAT
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_32
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_32_32
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_32_32_32_32
    {TEX_FORMAT_R32_FLOAT, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_32_FLOAT
    {TEX_FORMAT_RG32_FLOAT, kLoadShaderIndex64bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_32_32_FLOAT
    {TEX_FORMAT_RGBA32_FLOAT, kLoadShaderIndex128bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_32_32_32_32_FLOAT
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_32_AS_8
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_32_AS_8_8
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_16_MPEG
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_16_16_MPEG
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_8_INTERLACED
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_32_AS_8_INTERLACED
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_32_AS_8_8_INTERLACED
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_16_INTERLACED
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_16_MPEG_INTERLACED
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_16_16_MPEG_INTERLACED
    {TEX_FORMAT_BC5_UNORM, kLoadShaderIndex128bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_DXN
    {TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndex32bpb, false, XE_GPU_TEXTURE_SWIZZLE_RGBA,
     TEX_FORMAT_RGBA8_SNORM},  // k_8_8_8_8_AS_16_16_16_16
    {TEX_FORMAT_BC1_UNORM, kLoadShaderIndex64bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT1_AS_16_16_16_16
    {TEX_FORMAT_BC2_UNORM, kLoadShaderIndex128bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT2_3_AS_16_16_16_16
    {TEX_FORMAT_BC3_UNORM, kLoadShaderIndex128bpb, true, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT4_5_AS_16_16_16_16
    {TEX_FORMAT_RGB10A2_UNORM, kLoadShaderIndex32bpb, false, SwapRedBlue(XE_GPU_TEXTURE_SWIZZLE_RGBA)},  // k_2_10_10_10_AS_16_16_16_16
    {TEX_FORMAT_RGBA16_UNORM, kLoadShaderIndexR11G11B10ToRGBA16, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_10_11_11_AS_16_16_16_16
    {TEX_FORMAT_RGBA16_UNORM, kLoadShaderIndexR10G11B11ToRGBA16, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_11_11_10_AS_16_16_16_16
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBB},  // k_32_32_32_FLOAT
    {TEX_FORMAT_R8_UNORM, kLoadShaderIndexDXT3A, false, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_DXT3A
    {TEX_FORMAT_BC4_UNORM, kLoadShaderIndex64bpb, true, XE_GPU_TEXTURE_SWIZZLE_RRRR},  // k_DXT5A
    {TEX_FORMAT_RG8_UNORM, kLoadShaderIndexCTX1, false, XE_GPU_TEXTURE_SWIZZLE_RGGG},  // k_CTX1
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_DXT3A_AS_1_1_1_1
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_8_8_8_8_GAMMA_EDRAM
    {TEX_FORMAT_UNKNOWN, kLoadShaderIndexUnknown, false, XE_GPU_TEXTURE_SWIZZLE_RGBA},  // k_2_10_10_10_FLOAT_EDRAM
};

const GuestTextures::HostFormat& GuestTextures::GetHostFormat(TextureKey key) const {
  const HostFormat& host_format = kHostFormats[uint32_t(key.format)];
  if (!host_format.block_compressed) return host_format;
  // Decompressed when the size is not a multiple of the block (as the SDK's D3D12 backend does), or without
  // BC formats on the device (as its Vulkan backend does).
  const rg::FormatInfo* info = rg::FormatInfo::Get(key.format);
  if (block_compression_ && !(key.GetWidth() & (info->block_width - 1)) &&
      !(key.GetHeight() & (info->block_height - 1))) {
    return host_format;
  }
  static const HostFormat kDXT1{TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexDXT1ToRGBA8, false,
                               XE_GPU_TEXTURE_SWIZZLE_RGBA};
  static const HostFormat kDXT2_3{TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexDXT3ToRGBA8, false,
                                  XE_GPU_TEXTURE_SWIZZLE_RGBA};
  static const HostFormat kDXT4_5{TEX_FORMAT_RGBA8_UNORM, kLoadShaderIndexDXT5ToRGBA8, false,
                                  XE_GPU_TEXTURE_SWIZZLE_RGBA};
  static const HostFormat kDXN{TEX_FORMAT_RG8_UNORM, kLoadShaderIndexDXNToRG8, false, XE_GPU_TEXTURE_SWIZZLE_RGGG};
  static const HostFormat kDXT5A{TEX_FORMAT_R8_UNORM, kLoadShaderIndexDXT5AToR8, false,
                                 XE_GPU_TEXTURE_SWIZZLE_RRRR};
  switch (key.format) {
    case xenos::TextureFormat::k_DXT1:
    case xenos::TextureFormat::k_DXT1_AS_16_16_16_16:
      return kDXT1;
    case xenos::TextureFormat::k_DXT2_3:
    case xenos::TextureFormat::k_DXT2_3_AS_16_16_16_16:
      return kDXT2_3;
    case xenos::TextureFormat::k_DXT4_5:
    case xenos::TextureFormat::k_DXT4_5_AS_16_16_16_16:
      return kDXT4_5;
    case xenos::TextureFormat::k_DXN:
      return kDXN;
    case xenos::TextureFormat::k_DXT5A:
      return kDXT5A;
    default:
      return host_format;
  }
}

uint32_t GeneratedMips(const xenos::xe_gpu_texture_fetch_t& fetch) {
  if ((fetch.format != xenos::TextureFormat::k_DXT1 && fetch.format != xenos::TextureFormat::k_DXT4_5) ||
      fetch.dimension != xenos::DataDimension::k2DOrStacked ||
      fetch.stacked || fetch.clamp_x != xenos::ClampMode::kRepeat || fetch.clamp_y != xenos::ClampMode::kRepeat ||
      !REXCVAR_GET(native_x_renderer_generate_mips)) {
    return 0;
  }
  uint32_t width = fetch.size_2d.width + 1, height = fetch.size_2d.height + 1;
  if (width < 64 || height < 64 || (width & (width - 1)) || (height & (height - 1))) return 0;
  uint32_t mip_min_level = 0, mip_max_level = 0;
  texture_util::GetSubresourcesFromFetchConstant(fetch, nullptr, nullptr, nullptr, nullptr, nullptr, &mip_min_level,
                                                 &mip_max_level);
  if (mip_max_level) return 0;
  uint32_t levels = 0;
  while (std::min(width, height) >> (levels + 1) >= 4) ++levels;
  return levels;
}

// One guest texture on the host: a 2D array (1D, 2D, stacked), 3D or cube texture with its mips.
class GuestTextures::HostTexture final : public rg::TextureCache::Texture {
 public:
  HostTexture(GuestTextures& cache, const TextureKey& key, RefCntAutoPtr<ITexture> texture, uint64_t size,
              TEXTURE_FORMAT signed_format, TEXTURE_FORMAT unsigned_format)
      : Texture(cache, key), texture_(std::move(texture)) {
    view_ = texture_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE);
    if (signed_format != TEX_FORMAT_UNKNOWN) {
      // UFC3MONS: the unsigned view of a typeless image in its own format: DiligentCore's default view of
      // R16/RG16/RGBA16_TYPELESS is FLOAT, so every k_16, k_16_16 and k_16_16_16_16 texture was read as half floats
      // (UFC 3's created-fighter compressor read its tile index table as tiny values).
      TextureViewDesc unsigned_desc;
      unsigned_desc.ViewType = TEXTURE_VIEW_SHADER_RESOURCE;
      unsigned_desc.Format = unsigned_format;
      texture_->CreateView(unsigned_desc, &unsigned_view_);
      if (unsigned_view_) view_ = unsigned_view_;
      TextureViewDesc desc;
      desc.ViewType = TEXTURE_VIEW_SHADER_RESOURCE;
      desc.Format = signed_format;
      texture_->CreateView(desc, &signed_view_);
    }
    SetHostMemoryUsage(size);
    ++cache.stats_.textures;
    index_ = cache.all_.size();
    cache.all_.push_back(this);
    cache.stats_.host_bytes += size;
  }
  ~HostTexture() override {
    auto& cache = static_cast<GuestTextures&>(texture_cache());
    auto& stats = cache.stats_;
    --stats.textures;
    stats.host_bytes -= GetHostMemoryUsage();
    if (hd_texture_) --cache.hd_count_;
    std::erase(cache.hd_pending_, this);
    std::erase(cache.small_pictures_, this);
    cache.all_[index_] = cache.all_.back();
    cache.all_[index_]->index_ = index_;
    cache.all_.pop_back();
  }
  ITexture* texture() const { return texture_; }
  ITextureView* view() const { return hd_texture_ ? hd_view_ : view_; }
  // The HD pack's texture sampled in place of this one, or null for none.
  void SetHdTexture(HdTexturePtr texture) {
    auto& cache = static_cast<GuestTextures&>(texture_cache());
    const uint64_t size = texture ? texture->size : 0, old = hd_texture_ ? hd_texture_->size : 0;
    cache.stats_.host_bytes += size - old;
    cache.hd_count_ += int(texture != nullptr) - int(hd_texture_ != nullptr);
    SetHostMemoryUsage(GetHostMemoryUsage() + size - old);
    hd_texture_ = std::move(texture);
    hd_view_ = hd_texture_ ? hd_texture_->texture->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE) : nullptr;
  }
  bool has_hd_texture() const { return hd_texture_ != nullptr; }
  // The replacement's levels larger than the game's base level.
  uint32_t hd_levels() const {
    return hd_texture_ ? uint32_t(std::bit_width(hd_texture_->texture->GetDesc().Width / std::max(key().GetWidth(), 1u))) - 1 : 0;
  }
  // The bits read as signed normalized values (D85); null when the format has no such reading.
  ITextureView* signed_view() const { return signed_view_; }

  // The guest data of the last load.
  std::optional<uint64_t> base_hash, mips_hash;
  // The HD replacement: its name in the pack (empty: none), and whether it was given back while nothing drew it.
  std::string hd_name;
  bool hd_released = false;

 private:
  RefCntAutoPtr<ITexture> texture_;
  ITextureView* view_ = nullptr;
  RefCntAutoPtr<ITextureView> unsigned_view_;
  RefCntAutoPtr<ITextureView> signed_view_;
  HdTexturePtr hd_texture_;
  ITextureView* hd_view_ = nullptr;
  size_t index_ = 0;  // in all_
};

GuestTextures::GuestTextures(const rg::RegisterFile& registers, GuestMemory& memory, ResolvedTextures& resolved,
                             IRenderDevice* device, IDeviceContext* context)
    : TextureCache(registers, memory, 1, 1),
      memory_(memory),
      resolved_(resolved),
      device_(device),
      context_(context) {}

GuestTextures::~GuestTextures() {
  DestroyAllTextures(true);
  ForgetHd();
}

bool GuestTextures::Initialize() {
  block_compression_ = device_->GetDeviceInfo().Features.TextureCompressionBC == DEVICE_FEATURE_STATE_ENABLED;
  if (!block_compression_) REXLOG_WARN("[native_x_renderer] no BC texture formats: compressed textures are decompressed");
  struct Code {
    LoadShaderIndex index;
    const uint32_t* words;
    size_t bytes;
    const char* name;
  };
#define XN_LOAD_SHADER(index, array) {index, load_shaders::array, sizeof(load_shaders::array), #array}
  const Code codes[] = {
      XN_LOAD_SHADER(kLoadShaderIndex8bpb, texture_load_8bpb_cs),
      XN_LOAD_SHADER(kLoadShaderIndex16bpb, texture_load_16bpb_cs),
      XN_LOAD_SHADER(kLoadShaderIndex32bpb, texture_load_32bpb_cs),
      XN_LOAD_SHADER(kLoadShaderIndex64bpb, texture_load_64bpb_cs),
      XN_LOAD_SHADER(kLoadShaderIndex128bpb, texture_load_128bpb_cs),
      XN_LOAD_SHADER(kLoadShaderIndexR5G5B5A1ToB5G5R5A1, texture_load_r5g5b5a1_b5g5r5a1_cs),
      XN_LOAD_SHADER(kLoadShaderIndexR5G6B5ToRGBA8, texture_load_r5g6b5_rgba8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexR5G5B6ToB5G6R5WithRBGASwizzle, texture_load_r5g5b6_b5g6r5_swizzle_rbga_cs),
      XN_LOAD_SHADER(kLoadShaderIndexRGBA4ToRGBA8, texture_load_r4g4b4a4_rgba8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexGBGR8ToRGB8, texture_load_gbgr8_rgb8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexBGRG8ToRGB8, texture_load_bgrg8_rgb8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexR10G11B11ToRGBA16, texture_load_r10g11b11_rgba16_cs),
      XN_LOAD_SHADER(kLoadShaderIndexR11G11B10ToRGBA16, texture_load_r11g11b10_rgba16_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXT1ToRGBA8, texture_load_dxt1_rgba8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXT3ToRGBA8, texture_load_dxt3_rgba8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXT5ToRGBA8, texture_load_dxt5_rgba8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXNToRG8, texture_load_dxn_rg8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXT3A, texture_load_dxt3a_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDXT5AToR8, texture_load_dxt5a_r8_cs),
      XN_LOAD_SHADER(kLoadShaderIndexCTX1, texture_load_ctx1_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDepthUnorm, texture_load_depth_unorm_cs),
      XN_LOAD_SHADER(kLoadShaderIndexDepthFloat, texture_load_depth_float_cs),
  };
#undef XN_LOAD_SHADER
  for (const Code& code : codes) {
    std::vector<uint32_t> spirv = spirv::PrepareForDiligent(code.words, code.bytes / 4, kLoadShaderNames);
    ShaderCreateInfo shader_info;
    shader_info.Desc.Name = code.name;
    shader_info.Desc.ShaderType = SHADER_TYPE_COMPUTE;
    shader_info.EntryPoint = "main";
    shader_info.ByteCode = spirv.data();
    shader_info.ByteCodeSize = spirv.size() * 4;
    RefCntAutoPtr<IShader> shader;
    device_->CreateShader(shader_info, &shader);
    if (!shader) {
      REXLOG_ERROR("[native_x_renderer] texture load shader {}: DiligentCore did not accept it", code.name);
      continue;
    }
    ComputePipelineStateCreateInfo pso_info;
    std::string pso_name = std::string("NativeXRenderer ") + code.name;
    pso_info.PSODesc.Name = pso_name.c_str();
    pso_info.PSODesc.PipelineType = PIPELINE_TYPE_COMPUTE;
    pso_info.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;
    pso_info.pCS = shader;
    LoadPipeline& pipeline = load_pipelines_[code.index];
    device_->CreateComputePipelineState(pso_info, &pipeline.pso);
    if (!pipeline.pso) {
      REXLOG_ERROR("[native_x_renderer] texture load pipeline {}: DiligentCore did not create it", code.name);
      continue;
    }
    pipeline.pso->CreateShaderResourceBinding(&pipeline.srb, true);
    pipeline.dest = pipeline.srb->GetVariableByName(SHADER_TYPE_COMPUTE, "XeTextureLoadDest");
    pipeline.source = pipeline.srb->GetVariableByName(SHADER_TYPE_COMPUTE, "XeTextureLoadSource");
    pipeline.constants = pipeline.srb->GetVariableByName(SHADER_TYPE_COMPUTE, "XeTextureLoadConstants");
    if (!pipeline.dest || !pipeline.source || !pipeline.constants) {
      REXLOG_ERROR("[native_x_renderer] texture load pipeline {}: resources not found by name", code.name);
      pipeline = {};
    }
  }
  return true;
}

void GuestTextures::RequestTextures(uint32_t used_texture_mask) {
  // Marking all 32 written computed every used binding again in every draw (BindingInfoFromFetchConstant, the
  // host format's swizzle): about 5 % of the renderer thread in Kameo's first level (D83).
  const uint32_t* fetch_constants = &register_file()[rg::XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0];
  uint32_t remaining = used_texture_mask;
  uint32_t index;
  while (rex::bit_scan_forward(remaining, &index)) {
    remaining &= ~(UINT32_C(1) << index);
    const uint32_t* fetch = fetch_constants + index * 6;
    std::array<uint32_t, 6>& seen = seen_[index];
    if ((seen_mask_ & (UINT32_C(1) << index)) && !std::memcmp(seen.data(), fetch, sizeof(seen))) continue;
    std::memcpy(seen.data(), fetch, sizeof(seen));
    seen_mask_ |= UINT32_C(1) << index;
    // Drawn with a depth test: a scene's texture, not a menu's picture.
    if (uint32_t levels = register_file().Get<rg::reg::RB_DEPTHCONTROL>().z_enable
                              ? GeneratedMips(register_file().GetTextureFetch(index))
                              : 0) {
      generated_mips_[register_file().GetTextureFetch(index).base_address] = levels;
    }
    TextureFetchConstantWritten(index);
  }
  // The texture data's pages stay watched: the cache learns of the game's writes there through the watches (D97).
  memory_.BeginTextureRequests();
  TextureCache::RequestTextures(used_texture_mask);
  memory_.EndTextureRequests();
  // Now that the textures loaded are watched again: the ones the game wrote meanwhile become outdated (1.10).
  if (!reload_ranges_.empty()) {
    for (const auto& [start, length] : reload_ranges_) memory_.MemoryInvalidationCallback(start, length, true);
    reload_ranges_.clear();
  }
}

void GuestTextures::UpdateTextureBindingsImpl(uint32_t fetch_constant_mask) {
  (void)fetch_constant_mask;
  ++generation_;
}

ITextureView* GuestTextures::GetView(uint32_t fetch_constant, xenos::FetchOpDimension dimension, bool is_signed,
                                     bool& other_dimension) {
  other_dimension = false;
  const TextureBinding* binding = GetValidTextureBinding(fetch_constant);
  if (!binding || !binding->texture) return nullptr;
  xenos::DataDimension data = binding->key.dimension;
  bool compatible;
  switch (dimension) {
    case xenos::FetchOpDimension::k3DOrStacked:
      compatible = data == xenos::DataDimension::k3D;
      break;
    case xenos::FetchOpDimension::kCube:
      compatible = data == xenos::DataDimension::kCube;
      break;
    default:  // 1D and 2D bindings sample 2D arrays
      compatible = data == xenos::DataDimension::k1D || data == xenos::DataDimension::k2DOrStacked;
      break;
  }
  if (!compatible) {
    other_dimension = true;
    return nullptr;
  }
  auto* texture = static_cast<HostTexture*>(binding->texture);
  texture->MarkAsUsed();
  // A signed binding reads the same bits as signed normalized values, as the SDK's Vulkan backend does (D85). The
  // unsigned view there turned negative values into large positive ones: Kameo's smoke distortion map (8_8, signed)
  // jumped from -0.01 to +1.0 across its zero crossings.
  if (is_signed && texture->signed_view()) return texture->signed_view();
  if (texture->hd_released) {  // seen again
    texture->hd_released = false;
    HdTexturePtr replacement;
    if (AskHd(device_, texture->hd_name, replacement) == HdState::kReading) hd_pending_.push_back(texture);
    if (replacement) texture->SetHdTexture(std::move(replacement));
  }
  return texture->view();
}

uint32_t GuestTextures::HdLevels(uint32_t fetch_constant) {
  if (!hd_count_) return 0;
  const TextureBinding* binding = GetValidTextureBinding(fetch_constant);
  return binding && binding->texture ? static_cast<HostTexture*>(binding->texture)->hd_levels() : 0;
}

void GuestTextures::BeginFrame(uint64_t frame, uint64_t completed_frame) {
  CompletedSubmissionUpdated(completed_frame);
  BeginSubmission(frame);
  TextureCache::BeginFrame();
  ++generation_;  // the textures are marked used again in the new submission (D83)
  if (HdPackChanged()) Reload(all_);
  if (ButtonIconsChanged()) Reload(small_pictures_);
  if (HdTexturesOn()) {
    MakeHdAhead(device_);
    const HdLoads loads = CountHdLoads();
    if (loads.begun != loads_begun_) load_frame_ = frame;
    if (loads.over != loads_over_) DropOldTextures(frame, completed_frame);
    loads_begun_ = loads.begun;
    loads_over_ = loads.over;
  }
  // What was not drawn for two seconds or so gives its replacement back: it stays at hand while there is room (HdStore), and the
  // menus' boats do not take the place of a track.
  if (hd_count_ && frame % 64 == 0) {
    for (HostTexture* texture : all_) {
      if (!texture->has_hd_texture() || texture->last_usage_submission_index() + 128 > frame) continue;
      texture->SetHdTexture({});
      texture->hd_released = true;
    }
  }
  if (!hd_pending_.empty()) ApplyHdTextures();
}

// At the end of a load as large as a track, with its picture still on the screen. With the pack on, the limit that drops textures
// unseen for 30 s is out of reach (ht_image_options.h), and the game's own ones added up track after track. Those not drawn since
// the load began go: always the ones whose memory the game wrote over (they would be read again anyway).
void GuestTextures::DropOldTextures(uint64_t frame, uint64_t completed_frame) {
  if (dropped_back_) REXLOG_INFO("[nxr-memory] {} of the {} textures let go at the last load were made again within a minute", dropped_back_, dropped_.size());
  const int mode = REXCVAR_GET(native_x_renderer_drop_old_textures);
  struct { uint32_t count = 0; uint64_t bytes = 0; } drawn, stale, kept;
  std::vector<Texture*> go;
  for (HostTexture* texture : all_) {
    const uint64_t used = texture->last_usage_submission_index();
    const bool old = used < load_frame_ && used <= completed_frame && !texture->has_hd_texture();
    auto& group = !old ? drawn : texture->outdated_mask() ? stale : kept;
    ++group.count;
    group.bytes += texture->GetHostMemoryUsage();
    if (old && (mode > 1 || (mode == 1 && texture->outdated_mask()))) go.push_back(texture);
  }
  dropped_.clear();
  dropped_back_ = 0;
  const uint64_t now = rex::chrono::Clock::QueryHostUptimeMillis();
  for (const Texture* texture : go) dropped_.emplace(texture->key(), now);
  REXLOG_INFO("[nxr-memory] frame {}: load over, begun in frame {}: {} textures drawn since ({} MB), {} not drawn and written over ({} MB), "
              "{} not drawn and whole ({} MB); {} let go",
              frame, load_frame_, drawn.count, drawn.bytes >> 20, stale.count, stale.bytes >> 20, kept.count, kept.bytes >> 20, go.size());
  HtDestroyTextures(go);
  if (RefCntAutoPtr<IRenderDeviceVk> vulkan{device_, IID_RenderDeviceVk}) vulkan->LogMemoryPages();
}

uint32_t GuestTextures::GetHostFormatSwizzle(TextureKey key) const { return GetHostFormat(key).swizzle; }

uint32_t GuestTextures::GetMaxHostTextureWidthHeight(xenos::DataDimension dimension) const {
  return dimension == xenos::DataDimension::k3D ? 2048 : 16384;
}

uint32_t GuestTextures::GetMaxHostTextureDepthOrArraySize(xenos::DataDimension dimension) const {
  return dimension == xenos::DataDimension::kCube ? 6 : 2048;
}

std::unique_ptr<rg::TextureCache::Texture> GuestTextures::CreateTexture(TextureKey key) {
  const HostFormat& host_format = GetHostFormat(key);
  if (host_format.format == TEX_FORMAT_UNKNOWN || host_format.load_shader == kLoadShaderIndexUnknown ||
      !load_pipelines_[host_format.load_shader].pso) {
    ++stats_.unsupported;
    return nullptr;
  }
  if (const auto it = dropped_.find(key); it != dropped_.end()) {
    dropped_back_ += rex::chrono::Clock::QueryHostUptimeMillis() - it->second < 60000;
    dropped_.erase(it);
  }
  TextureDesc desc;
  std::string name = "NativeXRenderer texture " + std::to_string(key.base_page << 12) + " format " +
                     std::to_string(uint32_t(key.format));
  desc.Name = name.c_str();
  uint32_t depth_or_array_size = key.GetDepthOrArraySize();
  switch (key.dimension) {
    case xenos::DataDimension::k3D:
      desc.Type = RESOURCE_DIM_TEX_3D;
      desc.Depth = depth_or_array_size;
      break;
    case xenos::DataDimension::kCube:
      desc.Type = RESOURCE_DIM_TEX_CUBE;
      desc.ArraySize = 6;
      break;
    default:
      desc.Type = RESOURCE_DIM_TEX_2D_ARRAY;
      desc.ArraySize = depth_or_array_size;
      break;
  }
  desc.Width = key.GetWidth();
  desc.Height = key.GetHeight();
  desc.MipLevels = key.mip_max_level + 1;
  if (auto it = generated_mips_.find(key.base_page); it != generated_mips_.end()) {
    // The page may have held another texture since: only one that fits the request gets the levels.
    if ((host_format.format == TEX_FORMAT_BC1_UNORM || host_format.format == TEX_FORMAT_BC3_UNORM) &&
        host_format.block_compressed && !key.mip_max_level &&
        key.dimension == xenos::DataDimension::k2DOrStacked && depth_or_array_size == 1 &&
        std::min(desc.Width, desc.Height) >> it->second == 4) {
      desc.MipLevels = it->second + 1;
    }
  }
  desc.Format = host_format.format;
  // With a signed reading, the typeless format: DiligentCore creates the image with a mutable format, its default
  // view of the unsigned format, and allows a view of the signed one (D85).
  if (host_format.signed_format != TEX_FORMAT_UNKNOWN) {
    switch (host_format.format) {
      case TEX_FORMAT_R8_UNORM:
        desc.Format = TEX_FORMAT_R8_TYPELESS;
        break;
      case TEX_FORMAT_RG8_UNORM:
        desc.Format = TEX_FORMAT_RG8_TYPELESS;
        break;
      case TEX_FORMAT_RGBA8_UNORM:
        desc.Format = TEX_FORMAT_RGBA8_TYPELESS;
        break;
      case TEX_FORMAT_R16_UNORM:
        desc.Format = TEX_FORMAT_R16_TYPELESS;
        break;
      case TEX_FORMAT_RG16_UNORM:
        desc.Format = TEX_FORMAT_RG16_TYPELESS;
        break;
      case TEX_FORMAT_RGBA16_UNORM:
        desc.Format = TEX_FORMAT_RGBA16_TYPELESS;
        break;
      default:
        break;
    }
  }
  desc.Usage = USAGE_DEFAULT;
  desc.BindFlags = BIND_SHADER_RESOURCE;
  RefCntAutoPtr<ITexture> texture;
  device_->CreateTexture(desc, nullptr, &texture);
  if (!texture) {
    REXLOG_ERROR("[native_x_renderer] could not create {} ({}x{}x{}, {} mips)", name, desc.Width, desc.Height,
                 depth_or_array_size, desc.MipLevels);
    return nullptr;
  }
  // The host size, mips included: the SDK's cache destroys unused textures above its memory limits.
  uint64_t size = 0;
  for (uint32_t level = 0; level < desc.MipLevels; ++level) size += GetMipLevelProperties(desc, level).MipSize;
  size *= desc.GetArraySize();
  return std::make_unique<HostTexture>(*this, key, std::move(texture), size,
                                       desc.Format != host_format.format ? host_format.signed_format
                                                                         : TEX_FORMAT_UNKNOWN,
                                       host_format.format);
}

bool GuestTextures::TryLoadTextureDataFromResolveCache(Texture& texture, bool load_base, bool load_mips) {
  (void)load_mips;
  // Resolve destinations hold no data in guest memory (resolves write host textures only): skip the load.
  // GetView's callers bind the resolved texture instead, unless it was invalidated or the format is one a resolve
  // does not write (D70).
  bool from_resolve = load_base && ResolvableFormat(uint32_t(texture.key().format)) &&
                      resolved_.FindNewest(texture.key().base_page << 12) != nullptr;
  if (TraceOverlaps(texture.key().base_page << 12, texture.GetGuestBaseSize())) {
    REXLOG_INFO("[nxr-trace] frame {} texture {:#010x} {}x{} format {} load base {} mips {}: {}", TraceFrame(),
                texture.key().base_page << 12, texture.key().GetWidth(), texture.key().GetHeight(),
                uint32_t(texture.key().format), load_base, load_mips,
                from_resolve ? "a resolve holds it, not loaded" : "loading");
  }
  return from_resolve;
}

// Reads a level's blocks from guest memory.
template <typename Key>
static auto BlockReader(const Key& key, const uint8_t* data, uint32_t pitch, bool bc3) {
  return [key, data, pitch, bc3](uint32_t x, uint32_t y) {
    const uint32_t bytes = bc3 ? 16 : 8;
    size_t offset = key.tiled ? size_t(texture_util::GetTiledOffset2D(int32_t(x), int32_t(y), pitch / bytes, bc3 ? 4 : 3))
                              : size_t(y) * pitch + size_t(x) * bytes;
    uint32_t words[4] = {};
    std::memcpy(words, data + offset, bytes);
    for (uint32_t& word : words) word = xenos::GpuSwap(word, key.endianness);
    uint64_t first = uint64_t(words[0]) | uint64_t(words[1]) << 32, second = uint64_t(words[2]) | uint64_t(words[3]) << 32;
    return bc3 ? BcBlock{second, first} : BcBlock{first, 0};
  };
}

bool GuestTextures::LoadTextureDataFromResidentMemoryImpl(Texture& texture, bool load_base, bool load_mips) {
  // SharedMemory invalidates a whole 256 KB block around a CPU write (fewer access violations to catch), so
  // CPU data that a game keeps next to a texture and writes every frame makes the texture outdated with its
  // data intact. What did not change is not loaded again.
  auto& host_texture = static_cast<HostTexture&>(texture);
  TextureKey key = host_texture.key();
  auto hash = [&](uint32_t page, uint32_t size) {
    return XXH3_64bits(memory_.memory().TranslatePhysical<const uint8_t*>(page << 12), size);
  };
  uint64_t base_hash = 0, mips_hash = 0;
  const bool base_requested = load_base, mips_requested = load_mips;
  if (load_base) {
    base_hash = hash(key.base_page, host_texture.GetGuestBaseSize());
    load_base = host_texture.base_hash != base_hash;
  }
  if (load_mips) {
    mips_hash = hash(key.mip_page, host_texture.GetGuestMipsSize());
    load_mips = host_texture.mips_hash != mips_hash;
  }
  if (TraceOverlaps(key.base_page << 12, host_texture.GetGuestBaseSize())) {
    REXLOG_INFO("[nxr-trace] frame {} texture {:#010x} base hash {:016x} (was {:016x}) mips hash {:016x} (was {:016x}): "
                "{}", TraceFrame(), key.base_page << 12, base_hash, host_texture.base_hash.value_or(0), mips_hash,
                host_texture.mips_hash.value_or(0), !load_base && !load_mips ? "unchanged, not loaded" : "loaded");
  }
  if (load_base || load_mips) {
    if (!LoadFromMemory(host_texture, load_base, load_mips)) return false;
    if (load_base && TraceOverlaps(key.base_page << 12, host_texture.GetGuestBaseSize())) {
      // Diagnostic: what the mirror holds for the texture now, page by page against guest memory.
      const uint32_t start = key.base_page << 12, size = rex::align(host_texture.GetGuestBaseSize(), 4096u);
      BufferDesc desc;
      desc.Name = "NativeXRenderer trace probe";
      desc.Size = size;
      desc.Usage = USAGE_STAGING;
      desc.CPUAccessFlags = CPU_ACCESS_READ;
      RefCntAutoPtr<IBuffer> probe;
      device_->CreateBuffer(desc, nullptr, &probe);
      if (probe) {
        context_->CopyBuffer(memory_.buffer(), start, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, probe, 0, size,
                             RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
        memory_.LeftReadState();
        context_->WaitForIdle();
        void* mapped = nullptr;
        context_->MapBuffer(probe, MAP_READ, MAP_FLAG_DO_NOT_WAIT, mapped);
        if (mapped) {
          const uint8_t* gpu = static_cast<const uint8_t*>(mapped);
          const uint8_t* cpu = memory_.memory().TranslatePhysical<const uint8_t*>(start);
          std::string pages;
          uint32_t differ = 0;
          for (uint32_t page = 0; page < size / 4096; ++page) {
            if (std::memcmp(gpu + page * 4096, cpu + page * 4096, 4096)) {
              if (++differ <= 24) pages += fmt::format(" {}", page);
            }
          }
          REXLOG_INFO("[nxr-trace] frame {} texture {:#010x}: mirror after load differs from guest in {} of {} pages:{}",
                      TraceFrame(), start, differ, size / 4096, pages);
          context_->UnmapBuffer(probe, MAP_READ);
        }
      }
    }
    if (load_base) {
      host_texture.base_hash = base_hash;
      if (host_texture.texture()->GetDesc().MipLevels > key.mip_max_level + 1) GenerateMips(host_texture);
      if (key.format == xenos::TextureFormat::k_8_8_8_8 && std::max(key.GetWidth(), key.GetHeight()) <= 64 &&
          std::ranges::find(small_pictures_, &host_texture) == small_pictures_.end()) {
        small_pictures_.push_back(&host_texture);
      }
      if (HdTexturesOn()) RequestHdTexture(host_texture);
    }
    if (load_mips) host_texture.mips_hash = mips_hash;
    const bool bc3 = key.format == xenos::TextureFormat::k_DXT4_5;
    if (REXCVAR_GET(native_x_renderer_check_mips) && load_base && load_mips && key.mip_max_level &&
        (bc3 || key.format == xenos::TextureFormat::k_DXT1) && key.dimension == xenos::DataDimension::k2DOrStacked &&
        host_texture.guest_layout().packed_level > 1 && std::min(key.GetWidth(), key.GetHeight()) >= 64) {
      const auto& layout = host_texture.guest_layout();
      const uint8_t* mips = memory_.memory().TranslatePhysical<const uint8_t*>(key.mip_page << 12);
      const float difference = MipDifference(
          bc3, key.GetWidth(), key.GetHeight(),
          BlockReader(key, memory_.memory().TranslatePhysical<const uint8_t*>(key.base_page << 12),
                      layout.base.row_pitch_bytes, bc3),
          BlockReader(key, mips + layout.mip_offsets_bytes[1], layout.mips[1].row_pitch_bytes, bc3));
      REXLOG_INFO("[nxr-mips] texture {:#010x} {}x{} {} mips {}: first mip differs by {:.1f}", key.base_page << 12,
                  key.GetWidth(), key.GetHeight(), bc3 ? "DXT4_5" : "DXT1", uint32_t(key.mip_max_level), difference);
    }
  } else {
    ++stats_.unchanged;
  }
  // UFC3MONS 1.10: the game may write a texture while it is loaded (its loading thread reading a screen's files).
  // The SDK makes the texture up to date and watches it after the load, so a write between the upload and then
  // told no watch: the texture kept the half-written data for good, its pages unwatched (the Career intro's tale of
  // the tape plate, in stripes). Pages no longer valid tell such a write (valid pages are write-protected): what was
  // hashed may not be what the mirror received, so the hash is dropped, and the range is invalidated again once the
  // texture is watched (RequestTextures).
  auto check_written = [&](bool requested, uint32_t page, uint32_t size, std::optional<uint64_t>& stored) {
    if (!requested || !size || memory_.IsRangeValid(page << 12, size)) return;
    stored.reset();
    reload_ranges_.emplace_back(page << 12, size);
    ++stats_.written_while_loaded;
    if (TraceOverlaps(page << 12, size)) {
      REXLOG_INFO("[nxr-trace] frame {} texture {:#010x} written while loaded: invalidated again", TraceFrame(),
                  page << 12);
    }
  };
  check_written(base_requested, key.base_page, host_texture.GetGuestBaseSize(), host_texture.base_hash);
  check_written(mips_requested, key.mip_page, host_texture.GetGuestMipsSize(), host_texture.mips_hash);
  return true;
}

// The levels below the base one, from guest memory (GeneratedMips).
void GuestTextures::GenerateMips(HostTexture& host_texture) {
  auto start = std::chrono::steady_clock::now();
  TextureKey key = host_texture.key();
  const uint8_t* data = memory_.memory().TranslatePhysical<const uint8_t*>(key.base_page << 12);
  const bool bc3 = key.format == xenos::TextureFormat::k_DXT4_5;
  auto block = BlockReader(key, data, host_texture.guest_layout().base.row_pitch_bytes, bc3);
  std::vector<BcLevel> levels = BuildBcMips(bc3, key.GetWidth(), key.GetHeight(), block);
  for (uint32_t i = 0; i < levels.size(); ++i) {
    Box box;
    box.MaxX = levels[i].width;
    box.MaxY = levels[i].height;
    TextureSubResData source;
    source.pData = levels[i].blocks.data();
    source.Stride = levels[i].width / 4 * (bc3 ? 16 : 8);
    context_->UpdateTexture(host_texture.texture(), i + 1, 0, box, source, RESOURCE_STATE_TRANSITION_MODE_TRANSITION,
                            RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  }
  REXLOG_INFO("[native_x_renderer] texture {:#010x} {}x{}: {} mips made in {:.1f} ms", key.base_page << 12,
              key.GetWidth(), key.GetHeight(), levels.size(),
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

void GuestTextures::RequestHdTexture(HostTexture& host_texture) {
  TextureKey key = host_texture.key();
  const auto& layout = host_texture.guest_layout();
  HdSource source{key.format, key.endianness, key.GetWidth(), key.GetHeight(), layout.base.row_pitch_bytes,
                  layout.base.array_slice_stride_bytes, bool(key.tiled), !layout.packed_level,
                  key.dimension == xenos::DataDimension::kCube};
  if (!source.Replaceable() ||
      (!source.cube && (key.dimension != xenos::DataDimension::k2DOrStacked || key.GetDepthOrArraySize() != 1))) {
    return;
  }
  std::string name = HdName(source.Kind(), source.width, source.height,
                            source.Linear(memory_.memory().TranslatePhysical<const uint8_t*>(key.base_page << 12)));
  if (name == host_texture.hd_name) return;
  host_texture.hd_name = std::move(name);
  host_texture.hd_released = false;
  std::erase(hd_pending_, &host_texture);
  HdTexturePtr replacement;
  if (!host_texture.hd_name.empty() && AskHd(device_, host_texture.hd_name, replacement) == HdState::kReading) {
    hd_pending_.push_back(&host_texture);
  }
  if (replacement || host_texture.has_hd_texture()) {
    host_texture.SetHdTexture(std::move(replacement));
    ++generation_;
  }
}

// The same file name may hold another drawing now, so every small picture asks again.
void GuestTextures::Reload(const std::vector<HostTexture*>& textures) {
  for (HostTexture* texture : textures) {
    std::erase(hd_pending_, texture);
    texture->hd_name.clear();
    texture->hd_released = false;
    if (texture->has_hd_texture()) texture->SetHdTexture({});
    if (HdTexturesOn()) RequestHdTexture(*texture);
  }
  ++generation_;
}

// The replacements that were not there for the first draw: the game's own texture shows until then.
void GuestTextures::ApplyHdTextures() {
  std::erase_if(hd_pending_, [&](HostTexture* texture) {
    HdTexturePtr replacement;
    const HdState state = AskHd(device_, texture->hd_name, replacement);
    if (state == HdState::kReady) {
      REXLOG_INFO("[nxr-hd] {} replaced late", texture->hd_name);
      texture->SetHdTexture(std::move(replacement));
      ++generation_;
    }
    return state != HdState::kReading;
  });
}

// VulkanTextureCache::LoadTextureDataFromResidentMemoryImpl, at resolution scale 1, on DiligentCore: the load
// shader reads the guest memory mirror and writes the host layout into a scratch buffer, which is then
// copied into the texture level by level.
bool GuestTextures::LoadFromMemory(HostTexture& host_texture, bool load_base, bool load_mips) {
  TextureKey key = host_texture.key();
  const HostFormat& host_format = GetHostFormat(key);
  LoadShaderIndex load_shader = host_format.load_shader;
  if (load_shader == kLoadShaderIndexUnknown) return false;
  LoadPipeline& pipeline = load_pipelines_[load_shader];
  if (!pipeline.pso) return false;
  const LoadShaderInfo& load_shader_info = GetLoadShaderInfo(load_shader);

  const texture_util::TextureGuestLayout& guest_layout = host_texture.guest_layout();
  bool is_3d = key.dimension == xenos::DataDimension::k3D;
  uint32_t width = key.GetWidth(), height = key.GetHeight();
  uint32_t depth_or_array_size = key.GetDepthOrArraySize();
  uint32_t depth = is_3d ? depth_or_array_size : 1;
  uint32_t array_size = is_3d ? 1 : depth_or_array_size;
  const rg::FormatInfo* guest_format_info = rg::FormatInfo::Get(key.format);
  uint32_t block_width = guest_format_info->block_width, block_height = guest_format_info->block_height;
  uint32_t bytes_per_block = guest_format_info->bytes_per_block();
  uint32_t level_first = load_base ? 0 : 1;
  uint32_t level_last = load_mips ? key.mip_max_level : 0;
  if (level_first > level_last) return true;
  uint32_t level_packed = guest_layout.packed_level;
  uint32_t level_stored_first = std::min(level_first, level_packed);
  uint32_t level_stored_last = std::min(level_last, level_packed);
  uint32_t loop_level_first, loop_level_last;
  if (level_packed == 0) {
    loop_level_first = uint32_t(level_first != 0);
    loop_level_last = uint32_t(level_last != 0);
  } else {
    loop_level_first = level_stored_first;
    loop_level_last = level_stored_last;
  }

  // The host layout of the scratch buffer.
  uint32_t host_block_width = host_format.block_compressed ? block_width : 1;
  uint32_t host_block_height = host_format.block_compressed ? block_height : 1;
  uint32_t host_x_blocks_per_thread = UINT32_C(1) << load_shader_info.guest_x_blocks_per_thread_log2;
  if (!host_format.block_compressed) host_x_blocks_per_thread *= block_width;
  struct HostLayout {
    uint64_t offset_bytes, slice_size_bytes;
    uint32_t x_pitch_blocks, y_pitch_blocks;
  };
  HostLayout host_layout_base{};
  HostLayout host_layout_mips[xenos::kTextureMaxMips]{};
  uint64_t host_buffer_size = 0;
  for (uint32_t loop_level = loop_level_first; loop_level <= loop_level_last; ++loop_level) {
    bool is_base = loop_level == 0;
    uint32_t level = level_packed == 0 ? 0 : loop_level;
    HostLayout& level_host_layout = is_base ? host_layout_base : host_layout_mips[level];
    level_host_layout.offset_bytes = host_buffer_size;
    uint32_t level_x_texels, level_y_texels, level_z_texels;
    if (level == level_packed) {
      const texture_util::TextureGuestLayout::Level& packed = is_base ? guest_layout.base : guest_layout.mips[level];
      level_x_texels = packed.x_extent_blocks * block_width;
      level_y_texels = packed.y_extent_blocks * block_height;
      level_z_texels = packed.z_extent;
    } else {
      level_x_texels = std::max(width >> level, UINT32_C(1));
      level_y_texels = std::max(height >> level, UINT32_C(1));
      level_z_texels = std::max(depth >> level, UINT32_C(1));
    }
    level_host_layout.x_pitch_blocks =
        rex::round_up((level_x_texels + (host_block_width - 1)) / host_block_width, host_x_blocks_per_thread);
    level_host_layout.y_pitch_blocks = (level_y_texels + (host_block_height - 1)) / host_block_height;
    level_host_layout.slice_size_bytes = uint64_t(load_shader_info.bytes_per_host_block) *
                                         level_host_layout.x_pitch_blocks * level_host_layout.y_pitch_blocks *
                                         level_z_texels;
    host_buffer_size += level_host_layout.slice_size_bytes * array_size;
  }
  if (!host_buffer_size) return true;

  // One scratch buffer for every load, grown to the largest a texture needed (power of two, at least 4 MB): a buffer
  // created for each load cost 1.1 ms in all for GH5's 37.6 MB of venue textures in one frame, and 54 ms once, when
  // DiligentCore took a new block of device memory for them (D108).
  // The loads that use it run one after another: DiligentCore's transitions (the load's UAV writes, the copies that
  // read it, the next load's writes) put the barriers between them.
  if (!scratch_ || scratch_size_ < host_buffer_size) {
    uint64_t size = std::max<uint64_t>(UINT64_C(4) << 20, scratch_size_);
    while (size < host_buffer_size) size <<= 1;
    BufferDesc scratch_desc;
    scratch_desc.Name = "NativeXRenderer texture load";
    scratch_desc.Size = size;
    scratch_desc.Usage = USAGE_DEFAULT;
    scratch_desc.BindFlags = BIND_UNORDERED_ACCESS;
    scratch_desc.Mode = BUFFER_MODE_RAW;
    scratch_.Release();
    scratch_size_ = 0;
    device_->CreateBuffer(scratch_desc, nullptr, &scratch_);
    if (!scratch_) return false;
    scratch_size_ = size;
  }
  IBuffer* scratch = scratch_;

  // The guest data: views of the guest memory mirror at the base and mip pages.
  uint64_t source_alignment = UINT64_C(1) << load_shader_info.source_bpe_log2;
  auto make_source_view = [&](uint32_t start, uint32_t size) -> RefCntAutoPtr<IBufferView> {
    uint64_t range = rex::align(uint64_t(size), std::max(source_alignment, uint64_t(16)));
    if (!size || range > uint64_t(rg::SharedMemory::kBufferSize) - start) return {};
    BufferViewDesc view_desc;
    view_desc.ViewType = BUFFER_VIEW_SHADER_RESOURCE;
    view_desc.ByteOffset = start;
    view_desc.ByteWidth = range;
    RefCntAutoPtr<IBufferView> view;
    memory_.buffer()->CreateView(view_desc, &view);
    return view;
  };
  RefCntAutoPtr<IBufferView> source_base, source_mips;
  if (level_first == 0) {
    source_base = make_source_view(key.base_page << 12, host_texture.GetGuestBaseSize());
    if (!source_base) return false;
  }
  if (level_last != 0) {
    source_mips = make_source_view(key.mip_page << 12, host_texture.GetGuestMipsSize());
    if (!source_mips) return false;
  }
  memory_.PrepareForRead(context_);

  context_->SetPipelineState(pipeline.pso);
  pipeline.dest->Set(scratch->GetDefaultView(BUFFER_VIEW_UNORDERED_ACCESS));
  LoadConstants constants{};
  constants.is_tiled_3d_endian_scale = uint32_t(key.tiled) | (uint32_t(is_3d) << 1) |
                                       (uint32_t(key.endianness) << 2) | (UINT32_C(1) << 4) | (UINT32_C(1) << 7);
  uint32_t guest_x_blocks_per_group_log2 = load_shader_info.GetGuestXBlocksPerGroupLog2();
  for (uint32_t loop_level = loop_level_first; loop_level <= loop_level_last; ++loop_level) {
    bool is_base = loop_level == 0;
    uint32_t level = level_packed == 0 ? 0 : loop_level;
    pipeline.source->Set(is_base ? source_base : source_mips);
    constants.guest_offset = is_base ? 0 : guest_layout.mip_offsets_bytes[level];
    const texture_util::TextureGuestLayout::Level& level_guest_layout =
        is_base ? guest_layout.base : guest_layout.mips[level];
    uint32_t level_guest_pitch = level_guest_layout.row_pitch_bytes;
    if (key.tiled) level_guest_pitch /= bytes_per_block;
    constants.guest_pitch_aligned = level_guest_pitch;
    constants.guest_z_stride_block_rows_aligned = level_guest_layout.z_slice_stride_block_rows;
    uint32_t level_width, level_height, level_depth;
    if (level == level_packed) {
      level_width = level_guest_layout.x_extent_blocks * block_width;
      level_height = level_guest_layout.y_extent_blocks * block_height;
      level_depth = level_guest_layout.z_extent;
    } else {
      level_width = std::max(width >> level, UINT32_C(1));
      level_height = std::max(height >> level, UINT32_C(1));
      level_depth = std::max(depth >> level, UINT32_C(1));
    }
    constants.size_blocks[0] = (level_width + (block_width - 1)) / block_width;
    constants.size_blocks[1] = (level_height + (block_height - 1)) / block_height;
    constants.size_blocks[2] = level_depth;
    constants.height_texels = level_height;
    uint32_t group_count_x = (constants.size_blocks[0] + ((UINT32_C(1) << guest_x_blocks_per_group_log2) - 1)) >>
                             guest_x_blocks_per_group_log2;
    uint32_t group_count_y = (constants.size_blocks[1] + ((UINT32_C(1) << kLoadGuestYBlocksPerGroupLog2) - 1)) >>
                             kLoadGuestYBlocksPerGroupLog2;
    const HostLayout& level_host_layout = is_base ? host_layout_base : host_layout_mips[level];
    constants.host_offset = uint32_t(level_host_layout.offset_bytes);
    constants.host_pitch = load_shader_info.bytes_per_host_block * level_host_layout.x_pitch_blocks;
    for (uint32_t slice = 0; slice < array_size; ++slice) {
      pipeline.constants->SetInlineConstants(&constants, 0, sizeof(constants) / 4);
      context_->CommitShaderResources(pipeline.srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      DispatchComputeAttribs dispatch{group_count_x, group_count_y, constants.size_blocks[2]};
      context_->DispatchCompute(dispatch);
      constants.guest_offset += level_guest_layout.array_slice_stride_bytes;
      constants.host_offset += uint32_t(level_host_layout.slice_size_bytes);
    }
  }

  // Into the texture, level by level and slice by slice (packed mips are inside the packed level's data).
  for (uint32_t level = level_first; level <= level_last; ++level) {
    const HostLayout& level_host_layout = level != 0 ? host_layout_mips[std::min(level, level_packed)] : host_layout_base;
    uint64_t offset = level_host_layout.offset_bytes;
    if (level >= level_packed) {
      uint32_t offset_x, offset_y, offset_z;
      texture_util::GetPackedMipOffset(width, height, depth, key.format, level, offset_x, offset_y, offset_z);
      if (!host_format.block_compressed) {
        offset_x *= block_width;
        offset_y *= block_height;
      }
      offset += uint64_t(load_shader_info.bytes_per_host_block) *
                (offset_x + uint64_t(level_host_layout.x_pitch_blocks) *
                                (offset_y + uint64_t(level_host_layout.y_pitch_blocks) * offset_z));
    }
    uint32_t row_pitch = load_shader_info.bytes_per_host_block * level_host_layout.x_pitch_blocks;
    // DiligentCore copies with a tightly packed image height (bufferImageHeight 0), while a packed level's
    // rows are its whole extent: 3D levels are copied one depth slice at a time.
    uint64_t depth_stride = uint64_t(row_pitch) * level_host_layout.y_pitch_blocks;
    Box box;
    box.MaxX = std::max(width >> level, UINT32_C(1));
    box.MaxY = std::max(height >> level, UINT32_C(1));
    uint32_t level_depth = std::max(depth >> level, UINT32_C(1));
    for (uint32_t slice = 0; slice < array_size; ++slice) {
      for (uint32_t z = 0; z < level_depth; ++z) {
        box.MinZ = z;
        box.MaxZ = z + 1;
        TextureSubResData data;
        data.pSrcBuffer = scratch;
        data.SrcOffset = offset + level_host_layout.slice_size_bytes * slice + depth_stride * z;
        data.Stride = row_pitch;
        data.DepthStride = depth_stride;
        context_->UpdateTexture(host_texture.texture(), level, slice, box, data,
                                RESOURCE_STATE_TRANSITION_MODE_TRANSITION, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      }
    }
  }
  ++stats_.loads;
  stats_.loaded_bytes += host_buffer_size;
  return true;
}

}  // namespace native_x_renderer
