#pragma once
#include <cstdint>
#include <vector>

namespace rex {
class Runtime;
namespace ui {
class Window;
}
}  // namespace rex

void HtDrawButtonIcons(bool running);

namespace ht {
bool IsNativePluginSelected();
void InitializeNxrTrace(rex::Runtime& runtime, rex::ui::Window* window);
// A pixel shader of ours in the place of one of the game: native_x_renderer::OwnShader.
void OwnShader(const void* microcode, uint32_t bytes, bool water, uint64_t game, bool urgent, const uint32_t* fixed, uint32_t fixed_count);
void HoldOwnShaders(bool hold);
bool RequestNativeCapture(const char* path, unsigned int count);
// The photo mode of the renderer: see native_x_renderer::PhotoView. Nothing with Legacy.
struct PhotoLook { bool on, clean; float exposure, aperture, focus, camera_near, camera_far; };
void SetPhotoView(const PhotoLook& look);
bool AskPhoto(uint32_t lines);  // 1: as many as the screen has
int PhotoState();               // 0 idle, 1 working, 2 ready, 3 no memory, 4 failed
bool TakePhoto(std::vector<uint8_t>& rgba, int& width, int& height);
uint32_t PhotoMost();
// How much wider than 16:9 the picture is; 1 with Legacy.
double AspectFactor();
// The game read this texture file, whole: its HD one is read ahead. See native_x_renderer::HdAhead.
void HdAhead(const void* file, uint32_t bytes, bool cube);
void HdWait(uint32_t most_ms);  // for the ones being read
}  // namespace ht
