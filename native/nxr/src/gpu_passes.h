// NativeXRenderer - GPU time by kind of pass (a diagnostic, UFC3MONS).
//
// With native_x_renderer_gpu_passes on, one frame in 60 is timed pass by pass: a duration query from one change of
// render targets, or of the kind of draw, to the next. One frame in 60, another, has its pixels and triangles counted the
// same way. Every 600 frames the averages are logged, the longest first.

#pragma once

#include <cstdint>

#include "DeviceContext.h"
#include "RenderDevice.h"
#include "TextureView.h"

namespace native_x_renderer::gpu_passes {

// Duration queries the device needs for it (0 while the setting is off), read when the device is created.
uint32_t QueryCount();
// The frame that starts now.
void BeginFrame(Diligent::IRenderDevice* device, Diligent::IDeviceContext* context);
// Before the commands are submitted at Present.
void EndFrame(Diligent::IDeviceContext* context);
// The commands from here on write `target`; `kind` is a string literal. Called before the targets are bound; true: they were
// let go of (a count cannot start or end inside a render pass), and what was bound must be bound again.
bool Pass(Diligent::IDeviceContext* context, const char* kind, Diligent::ITextureView* target);

// Whether the draws of each pixel shader are to be measured apart in this frame.
bool ByShader();

}  // namespace native_x_renderer::gpu_passes
