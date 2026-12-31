// NativeXRenderer - the renderer (internal). See renderer.cpp.

#pragma once

#include <string>
#include <filesystem>
#include <native_x_renderer/native_x_renderer.h>

struct PPCContext;

namespace rex::system {
class IGraphicsSystem;
}  // namespace rex::system
namespace rex::ui {
class Window;
}  // namespace rex::ui
namespace native_x_renderer {
class StateTracker;
struct TrackedCall;
}  // namespace native_x_renderer

namespace native_x_renderer::renderer {

// Reads the native_x_renderer cvar. On: creates the host device on the game's window (detaching the SDK's
// presenter from it) and turns the SDK's host rendering off. Returns true if the renderer is on, so the
// hooks must report the calls.
bool Initialize(const Profile& profile, rex::system::IGraphicsSystem* graphics, rex::ui::Window* window,
                const std::filesystem::path& cache_root);

// See native_x_renderer::AspectFactor and native_x_renderer::SetGameAspectBox.
double AspectFactor();
void SetGameAspectBox(bool on);
// See native_x_renderer::RequestCapture (UFC3MONS).
bool RequestCapture(const std::string& path, uint32_t count);
// See native_x_renderer::PhotoView.
void SetPhoto(const PhotoView& view);
bool AskPhoto(uint32_t lines);
PhotoState PhotoProgress();
bool TakePhoto(void (*give)(void* user, const uint8_t* rgba, uint32_t width, uint32_t height), void* user);
uint32_t PhotoMostLines();
// See native_x_renderer::BeginView and native_x_renderer::EndViewGeometry.
void BeginView(const float* scene_view_projection);
void EndViewGeometry();

// From the hook dispatch (native_x_renderer.cpp), on the render thread: each captures a command for the
// renderer (D71). OnEnter: before the original runs;
// OnLeave: an outermost device call finished, and the tracker holds the state after it.
void OnEnter(Call call, PPCContext& ctx, uint8_t* base, bool nested);
void OnLeave(const TrackedCall& tracked, StateTracker& tracker, PPCContext& ctx, uint8_t* base);
// UFC3MONS: a draw of a prebuilt command buffer the game ran between tracked calls (StateTracker::ScanGap).
void OnGapDraw(const TrackedCall& tracked, StateTracker& tracker, const uint8_t* base);
void OnFrameEnd(uint32_t frame);

}  // namespace native_x_renderer::renderer
