// NativeXRenderer - temporal antialiasing and upscaling with NVIDIA DLSS, AMD FSR 3.1 or Intel XeSS (internal, Phase 5,
// D46, D47, D49, D116).
//
// The vendor's library (upscale_provider.h) works on the main 3D view before the game's post-processing and HUD: at the
// render resolution (DLAA and the native AA modes), or from a lower one (targets.h):
//   - the jitter: each frame the view is drawn shifted by a sub-pixel offset (a Halton 2, 3 sequence), through the host
//     viewport of its draws (draw.cpp);
//   - the motion vectors: from the view's depth and its view-projection matrices this frame and the last (the camera's
//     motion), in a pixel pass; then the motion of the objects that moved on their own over it (D48, motion.h);
//   - the view's depth as R32_FLOAT, and the camera's planes and field of view.
//
// Without the library, or on a GPU that cannot run it, Initialize says so and returns false.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>

#include "Buffer.h"
#include "DeviceContext.h"
#include "PipelineState.h"
#include "RefCntAutoPtr.hpp"
#include "RenderDevice.h"
#include "ShaderResourceBinding.h"
#include "Texture.h"
#include "camera_vote.h"
#include "upscale_provider.h"

namespace native_x_renderer {

// The camera's near and far planes and vertical field of view (FSR 3.1's heuristics), from a view-projection matrix
// (rows for a row vector: column c is m[c], m[4 + c], m[8 + c], m[12 + c]), or a world-view-projection (a world
// transform keeps them). With a perspective projection after a rigid view, the w column is the view's z axis, the z
// column a times that plus b in w (clip z = a view z + b: D3D's a = f / (f - n), b = -n f / (f - n); reversed depth
// swaps n and f), and the y column's length over the w column's is the projection's cot(fov / 2). Left as they are when
// the matrix is not one.
void CameraFromViewProjection(const std::array<float, 16>& m, float& near_plane, float& far_plane, float& fov_y);

class Upscaler {
 public:
  Upscaler();
  ~Upscaler();

  // DLAA, or DLSS from the input resolution NGX recommends for one of its quality modes (D49); with FSR 3.1, its
  // native AA and its quality modes (D116).
  enum class Mode { kDlaa, kQuality, kBalanced, kPerformance, kUltraPerformance };
  enum class Provider { kDlss, kFsr, kXess, kNone };  // kNone: frame generation's inputs only
  static const char* ProviderName(Provider provider);
  static const char* ModeName(Provider provider, Mode mode);
  const char* Name() const { return ModeName(provider_, mode_); }

  // Finds the provider on the device and sets up the motion vector pass. Logs the quality modes' input sizes for
  // an output of this size. False if it is not available (logged).
  bool Initialize(Diligent::IRenderDevice* device, uint32_t output_width, uint32_t output_height, Mode mode,
                  Provider provider = Provider::kDlss);
  bool available() const { return available_; }
  Mode mode() const { return mode_; }
  Provider provider() const { return provider_; }
  // The resolution the main 3D view is drawn at: the output's for DLAA.
  uint32_t input_width() const { return input_size_[0]; }
  uint32_t input_height() const { return input_size_[1]; }
  bool upscales() const { return input_size_[0] != output_size_[0] || input_size_[1] != output_size_[1]; }

  // The jitter of this frame's main 3D view, in host pixels (-0.5 to 0.5). NextFrame moves to the next.
  float jitter_x() const { return jitter_[0]; }
  float jitter_y() const { return jitter_[1]; }
  void NextFrame();

  // DLSS on the main 3D view: `color` (rendered with this frame's jitter, at the input resolution) is
  // antialiased, and upscaled, into `output` (at the output resolution; `color` itself for DLAA).
  // `depth` is the view's depth target, `view_projection` its matrix (16 floats, rows, as the game gives
  // them to its shaders, without jitter), and z_min, z_max the depth its viewport writes at the near and
  // far planes (reversed when z_min > z_max). `object_motion` draws the motion of the objects that moved on
  // their own into the render target view it gets, after the camera's motion (D48). False if it could not
  // run (logged once).
  // `camera_reprojection`, when given: the camera's reprojection found by the camera vote (D118, column form: last
  // clip = r x this clip), used in place of the one view_projection gives; where both are there, the difference is
  // measured (last_vote_difference_px).
  bool Apply(Diligent::IDeviceContext* context, Diligent::ITexture* color, Diligent::ITexture* depth,
             Diligent::ITextureView* depth_srv, Diligent::ITexture* output,
             const std::array<float, 16>& view_projection, float z_min, float z_max,
             const std::function<void(Diligent::ITextureView*)>& object_motion,
             const Mat4d* camera_reprojection = nullptr);
  // The last Apply's largest difference, in output pixels, between the voted reprojection and the view matrix's, over
  // points across the screen and the depth range; negative when they were not both there.
  double last_vote_difference_px() const { return last_vote_difference_px_; }

  // Frame generation's inputs (D123). Before Initialize: on, the view's depth is copied as R32_FLOAT with DLSS too.
  // After an Apply: the depth copy and the motion vectors (the input size), the jitter, the camera, and whether the
  // history started again; empty (no depth) when it is off or the Apply failed.
  struct FrameInputs {
    Diligent::ITexture* depth = nullptr;
    Diligent::ITexture* motion = nullptr;
    // FidelityFX frame generation's: `depth`, but with what stood still in the world where it was in the last frame.
    Diligent::ITexture* generation_depth = nullptr;
    float jitter_x = 0.0f, jitter_y = 0.0f;
    float camera_near = 0.1f, camera_far = 1000.0f, fov_y = 1.0f;
    std::array<float, 16> reprojection{};  // the camera's, rows for a row vector: last clip = this clip x it
    bool reset = false;
  };
  void SetFrameGenerationInputs(bool on) { frame_inputs_on_ = on; }
  const FrameInputs& frame_inputs() const { return frame_inputs_; }

  // Applications since the last call, for the log.
  uint32_t TakeApplied() {
    uint32_t applied = applied_;
    applied_ = 0;
    return applied;
  }

 private:
  bool EnsureResources(Diligent::ITexture* color, Diligent::ITexture* depth, Diligent::ITexture* output);
  // Into generation_depth_ (FrameInputs' generation_depth), from the motion vector pass's constants and result.
  void DrawGenerationDepth(Diligent::IDeviceContext* context, Diligent::ITextureView* depth_srv);
  // The view's depth copied as R32_FLOAT into depth_copy_, 0 at the near plane (FSR 3.1 and frame generation's).
  void CopyDepth(Diligent::IDeviceContext* context, Diligent::ITextureView* depth_srv);

  Diligent::IRenderDevice* device_ = nullptr;
  bool available_ = false;
  bool failed_ = false;
  Mode mode_ = Mode::kDlaa;
  Provider provider_ = Provider::kDlss;
  std::unique_ptr<UpscaleProvider> library_;
  // The depth copy pass, into depth_copy_ (R32_FLOAT at the input size).
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> depth_copy_pso_;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> depth_copy_srb_;
  Diligent::RefCntAutoPtr<Diligent::ITexture> depth_copy_;
  // Frame generation's depth (R32_FLOAT at the input size), only with frame_inputs_on_.
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> generation_depth_pso_;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> generation_depth_srb_;
  Diligent::RefCntAutoPtr<Diligent::ITexture> generation_depth_;
  uint32_t input_size_[2] = {}, output_size_[2] = {};

  // The motion vector pass: a full-screen triangle into motion_ (RG16F, host pixels).
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> motion_pso_;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> motion_srb_;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> constants_;
  Diligent::RefCntAutoPtr<Diligent::ITexture> motion_;
  Diligent::RefCntAutoPtr<Diligent::ITexture> output_;  // DLSS's result, copied to the output

  uint32_t frame_ = 0;
  // The jitter's phases: at least the 8 per output pixel per input pixel NVIDIA recommends, 64 at least.
  uint32_t jitter_phases_ = 64;
  float jitter_[2] = {};
  std::array<float, 16> last_view_projection_{};
  uint32_t last_applied_frame_ = UINT32_MAX;  // the frame DLAA last ran in: history is kept across one frame
  uint32_t applied_ = 0;
  double last_vote_difference_px_ = -1.0;
  bool frame_inputs_on_ = false;
  FrameInputs frame_inputs_;
};

}  // namespace native_x_renderer
