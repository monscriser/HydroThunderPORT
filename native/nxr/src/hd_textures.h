// NativeXRenderer (UFC3MONS) - extraction and replacement of the game's textures, for the optional HD texture pack.
//
// A texture is named after its own contents, so a pack works wherever the game keeps the texture in memory and whichever
// file it came from. Both folders are empty by default: nothing is hashed, read or written then.

#pragma once

#include "bc1_mips.h"

#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "Texture.h"

#include <memory>
#include <string>
#include <vector>

#include <rex/graphics/xenos.h>

namespace native_x_renderer {

bool HdTexturesOn();

// Whether the program changed the button icons since the last call. Once per frame, from the render thread.
bool ButtonIconsChanged();

// Whether the program chose another pack, or none, since the last call. Once per frame, from the render thread.
bool HdPackChanged();

// Writes the texture to the extraction folder, and returns its name if the pack replaces it, or an empty string. `data` is
// its base level, linear; `kind` is "bc1", "bc3", "dxn" (the normal maps) or "argb" (8_8_8_8: bytes B, G, R, A) or
// "cube" (BC1, the six faces one after another).
std::string HdName(const char* kind, uint32_t width, uint32_t height, const std::vector<uint32_t>& data);

// How the game keeps a texture's base level, in its memory or in its file.
struct HdSource {
  rex::graphics::xenos::TextureFormat format;
  rex::graphics::xenos::Endian endian;
  uint32_t width, height;
  uint32_t pitch;        // bytes from one row of blocks to the next
  uint32_t face_stride;  // bytes from one face of a cube to the next
  bool tiled, packed, cube;  // packed: a small texture that keeps its base level among its mips
  bool Replaceable() const;
  const char* Kind() const;                                // see HdName
  std::vector<uint32_t> Linear(const uint8_t* data) const;  // what HdName takes
};

// The replacements, each kept once however many of the game's textures have its contents. The game hands over its textures
// while it loads a track (native_x_renderer::HdAhead): their replacements are read by then and are there for the first draw. One
// that nobody announced is read when a draw asks for it, and the game's own texture shows until it comes. Render thread only.
struct HdTexture {
  Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
  uint64_t size = 0;
};
using HdTexturePtr = std::shared_ptr<const HdTexture>;
enum class HdState { kReading, kReady, kNone };
HdState AskHd(Diligent::IRenderDevice* device, const std::string& name, HdTexturePtr& out);
void MakeHdAhead(Diligent::IRenderDevice* device);  // once per frame: puts what was read in video memory, for a few milliseconds
// The loads the game began (a run of textures after five quiet seconds), and those as large as a place that are over.
struct HdLoads { uint64_t begun = 0, over = 0; };
HdLoads CountHdLoads();
uint64_t FreeVideoMemory();                         // what the driver says this program may still take on the GPU, in bytes; 0: it does not say
void ForgetHd();                                    // another pack, or the end

}  // namespace native_x_renderer
