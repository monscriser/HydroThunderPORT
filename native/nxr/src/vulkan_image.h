// NativeXRenderer - a DiligentCore texture as the vendors' upscalers take it (xess.cpp, dlss.cpp). Include after Vulkan's
// headers.

#pragma once

#include "RefCntAutoPtr.hpp"
#include "Texture.h"
#include "TextureVk.h"
#include "TextureViewVk.h"

namespace native_x_renderer {

using namespace Diligent;

inline VkFormat VulkanFormat(TEXTURE_FORMAT format) {
  switch (format) {
    case TEX_FORMAT_RGBA32_FLOAT: return VK_FORMAT_R32G32B32A32_SFLOAT;
    case TEX_FORMAT_RGBA16_FLOAT: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case TEX_FORMAT_RGBA8_UNORM: return VK_FORMAT_R8G8B8A8_UNORM;
    case TEX_FORMAT_BGRA8_UNORM: return VK_FORMAT_B8G8R8A8_UNORM;
    case TEX_FORMAT_R11G11B10_FLOAT: return VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    case TEX_FORMAT_RGB10A2_UNORM: return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    case TEX_FORMAT_RG16_FLOAT: return VK_FORMAT_R16G16_SFLOAT;
    case TEX_FORMAT_R32_FLOAT: return VK_FORMAT_R32_SFLOAT;
    default: return VK_FORMAT_UNDEFINED;
  }
}

struct VulkanImage {
  VkImageView view = VK_NULL_HANDLE;
  VkImage image = VK_NULL_HANDLE;
  VkFormat format = VK_FORMAT_UNDEFINED;
  uint32_t width = 0, height = 0;
};

inline VulkanImage GetVulkanImage(ITexture* texture, TEXTURE_VIEW_TYPE type) {
  RefCntAutoPtr<ITextureVk> texture_vk(texture, IID_TextureVk);
  RefCntAutoPtr<ITextureViewVk> view_vk(texture->GetDefaultView(type), IID_TextureViewVk);
  if (!texture_vk || !view_vk) return {};
  const TextureDesc& desc = texture->GetDesc();
  return {view_vk->GetVulkanImageView(), texture_vk->GetVkImage(), VulkanFormat(desc.Format), desc.Width, desc.Height};
}

}  // namespace native_x_renderer
