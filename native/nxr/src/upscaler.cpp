// NativeXRenderer - temporal antialiasing through NVIDIA DLSS (see upscaler.h).

#include "upscaler.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "GraphicsAccessories.hpp"
#include "fsr.h"
#include "glsl.h"
#include "motion.h"

REXCVAR_DEFINE_BOOL(native_x_renderer_upscale_timing, false, "NativeXRenderer",
                    "UFC3MONS diagnostic: GPU timestamps around the upscale's passes (camera motion, object motion, "
                    "depth copy, the library's dispatch, the output copy), logged every 600 upscaled frames");

namespace native_x_renderer {

using namespace Diligent;

namespace {

// Diagnostic GPU timestamps for the upscale's passes (native_x_renderer_upscale_timing).
class PassTimestamps {
 public:
  static constexpr int kPoints = 6, kFrames = 8;
  void Mark(IRenderDevice* device, IDeviceContext* context, int point) {
    if (!REXCVAR_GET(native_x_renderer_upscale_timing)) return;
    if (!init_) {
      init_ = true;
      if (device->GetDeviceInfo().Features.TimestampQueries != DEVICE_FEATURE_STATE_ENABLED) return;
      for (auto& f : queries_)
        for (auto& q : f) {
          QueryDesc d;
          d.Name = "NativeXRenderer upscale timestamp";
          d.Type = QUERY_TYPE_TIMESTAMP;
          device->CreateQuery(d, &q);
          if (!q) return;
        }
      ok_ = true;
    }
    if (!ok_) return;
    if (point == 0) {
      // Read the frame recorded kFrames ago (the slot about to be reused).
      if (written_[slot_]) {
        uint64_t t[kPoints];
        bool all = true;
        uint64_t freq = 0;
        for (int i = 0; i < kPoints && all; ++i) {
          QueryDataTimestamp data;
          all = queries_[slot_][i]->GetData(&data, sizeof(data), true);
          t[i] = data.Counter;
          freq = data.Frequency;
        }
        if (all && freq) {
          for (int i = 1; i < kPoints; ++i) sum_[i] += double(t[i] - t[i - 1]) * 1000.0 / double(freq);
          ++frames_;
        }
        written_[slot_] = false;
      }
    }
    context->EndQuery(queries_[slot_][point]);
    if (point == kPoints - 1) {
      written_[slot_] = true;
      slot_ = (slot_ + 1) % kFrames;
      if (frames_ >= 600) {
        REXLOG_INFO("[native_x_renderer] upscale GPU time over {} frames (ms): camera motion {:.3f}, object motion "
                    "{:.3f}, depth copy {:.3f}, library dispatch {:.3f}, output copy {:.3f}",
                    frames_, sum_[1] / frames_, sum_[2] / frames_, sum_[3] / frames_, sum_[4] / frames_,
                    sum_[5] / frames_);
        frames_ = 0;
        for (double& s : sum_) s = 0;
      }
    }
  }

 private:
  bool init_ = false, ok_ = false;
  RefCntAutoPtr<IQuery> queries_[kFrames][kPoints];
  bool written_[kFrames] = {};
  int slot_ = 0;
  uint32_t frames_ = 0;
  double sum_[kPoints] = {};
} g_pass_timestamps;

constexpr TEXTURE_FORMAT kMotionFormat = kMotionVectorFormat;

// The motion vectors: from a pixel's depth (the jitter taken out), where the last frame's matrix put the same point. In
// host pixels, from this frame's position to the last frame's, as DLSS takes them. One matrix takes this frame's clip
// position to the last frame's: this frame's matrix inverted, then the last frame's, multiplied on the CPU in double
// precision (D117). The game's matrices are rows for a row vector (clip = position * M); loaded as a GLSL mat4
// (columns), M * v computes that product.
constexpr const char* kMotionVS = R"(#version 450
void main() {
  vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
constexpr const char* kMotionPS = R"(#version 450
layout(set = 0, binding = 0) uniform MotionConstants {
  mat4 reprojection;  // clip, this frame -> clip, the last frame
  vec4 size;          // width, height, 1 / width, 1 / height
  vec4 jitter;        // this frame's, in pixels (x right, y down)
  vec4 depth_range;   // the depth at the near plane, at the far plane (reversed if near > far)
};
layout(set = 0, binding = 1) uniform sampler2D depthTex;
layout(location = 0) out vec2 out_motion;
void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  // The stored depth back to the projection's z (0 at the near plane, 1 at the far one).
  float depth = (texelFetch(depthTex, pixel, 0).r - depth_range.x) / (depth_range.y - depth_range.x);
  vec2 uv = (vec2(pixel) + 0.5 - jitter.xy) * size.zw;
  vec4 last = reprojection * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
  vec2 last_uv = vec2(last.x / last.w * 0.5 + 0.5, 0.5 - last.y / last.w * 0.5);
  out_motion = (last_uv - uv) * size.xy;
}
)";

// FSR 3.1 (D116): the view's depth as R32_FLOAT, FidelityFX's Vulkan backend making its own views of the images it
// gets (a depth-stencil image would need its depth aspect). Brought to the projection's z with the view's depth range,
// as the motion vectors read it: 0 at the near plane, 1 at the far one, whichever way the game stores it.
constexpr const char* kDepthCopyPS = R"(#version 450
layout(set = 0, binding = 0) uniform MotionConstants {
  mat4 reprojection;
  vec4 size;
  vec4 jitter;
  vec4 depth_range;
};
layout(set = 0, binding = 1) uniform sampler2D depthTex;
layout(location = 0) out float out_depth;
void main() {
  out_depth = (texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).r - depth_range.x) / (depth_range.y - depth_range.x);
}
)";

// Frame generation's depth. FidelityFX moves every pixel to the generated frame and keeps the nearest by this frame's
// depth: water rushing under the camera is by then nearer than the boat it had not yet passed, and took the pixels of
// the boat's stern. So what stood still in the world gets its depth in the last frame; what moved on its own (its motion
// is not the camera's) keeps its own.
constexpr const char* kGenerationDepthPS = R"(#version 450
layout(set = 0, binding = 0) uniform MotionConstants {
  mat4 reprojection;
  vec4 size;
  vec4 jitter;
  vec4 depth_range;
};
layout(set = 0, binding = 1) uniform sampler2D depthTex;
layout(set = 0, binding = 2) uniform sampler2D motionTex;
layout(location = 0) out float out_depth;
void main() {
  ivec2 pixel = ivec2(gl_FragCoord.xy);
  float depth = (texelFetch(depthTex, pixel, 0).r - depth_range.x) / (depth_range.y - depth_range.x);
  out_depth = depth;
  vec2 uv = (vec2(pixel) + 0.5 - jitter.xy) * size.zw;
  vec4 last = reprojection * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
  if (last.w <= 0.0 || depth >= 1.0) return;  // behind the last camera, or the sky
  vec2 last_uv = vec2(last.x / last.w * 0.5 + 0.5, 0.5 - last.y / last.w * 0.5);
  vec2 camera = (last_uv - uv) * size.xy;
  vec2 off = texelFetch(motionTex, pixel, 0).rg - camera;
  // A pixel, and 1 % of a long motion (RG16F's precision).
  if (dot(off, off) > 1.0 + 0.0001 * dot(camera, camera)) return;
  out_depth = clamp(last.z / last.w, 0.0, 1.0);
}
)";

struct MotionConstants {
  float reprojection[16];
  float size[4];
  float jitter[4];
  float depth_range[4];
};

float Halton(uint32_t index, uint32_t base) {
  float result = 0.0f, fraction = 1.0f;
  while (index) {
    fraction /= float(base);
    result += fraction * float(index % base);
    index /= base;
  }
  return result;
}

// The inverse of a 4x4 matrix (rows); false if it is singular.
bool Invert(const std::array<float, 16>& m, double out[16]) {
  double a[4][8];
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      a[r][c] = m[r * 4 + c];
      a[r][c + 4] = r == c ? 1.0 : 0.0;
    }
  }
  for (int c = 0; c < 4; ++c) {
    int pivot = c;
    for (int r = c + 1; r < 4; ++r) {
      if (std::abs(a[r][c]) > std::abs(a[pivot][c])) pivot = r;
    }
    if (std::abs(a[pivot][c]) < 1e-12) return false;
    if (pivot != c) std::swap(a[pivot], a[c]);
    double scale = 1.0 / a[c][c];
    for (int k = 0; k < 8; ++k) a[c][k] *= scale;
    for (int r = 0; r < 4; ++r) {
      if (r == c) continue;
      double factor = a[r][c];
      for (int k = 0; k < 8; ++k) a[r][k] -= factor * a[c][k];
    }
  }
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) out[r * 4 + c] = a[r][c + 4];
  }
  return true;
}

}  // namespace

void CameraFromViewProjection(const std::array<float, 16>& m, float& near_plane, float& far_plane, float& fov_y) {
  double y[4], z[4], w[4];
  for (int r = 0; r < 4; ++r) {
    y[r] = m[r * 4 + 1];
    z[r] = m[r * 4 + 2];
    w[r] = m[r * 4 + 3];
  }
  double ww = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
  double yy = y[0] * y[0] + y[1] * y[1] + y[2] * y[2];
  if (ww < 1e-12 || yy < 1e-12) return;
  double a = (z[0] * w[0] + z[1] * w[1] + z[2] * w[2]) / ww;
  double b = z[3] - a * w[3];
  if (std::abs(a) < 1e-9 || std::abs(1.0 - a) < 1e-9) return;
  double n = -b / a, f = b / (1.0 - a);
  if (n > f) std::swap(n, f);
  if (!(n > 0.0) || !(f > n) || !std::isfinite(f)) return;
  near_plane = float(n);
  far_plane = float(f);
  fov_y = float(2.0 * std::atan(std::sqrt(ww / yy)));
}

namespace {

RefCntAutoPtr<ITexture> CreateTexture(IRenderDevice* device, const char* name, uint32_t width, uint32_t height,
                                      TEXTURE_FORMAT format, BIND_FLAGS bind) {
  TextureDesc desc;
  desc.Name = name;
  desc.Type = RESOURCE_DIM_TEX_2D;
  desc.Width = width;
  desc.Height = height;
  desc.Format = format;
  desc.BindFlags = bind;
  RefCntAutoPtr<ITexture> texture;
  device->CreateTexture(desc, nullptr, &texture);
  return texture;
}

RefCntAutoPtr<IShader> CreateShader(IRenderDevice* device, SHADER_TYPE type, const char* source, const char* name) {
  RefCntAutoPtr<IShader> shader;
  std::vector<uint32_t> spirv =
      CompileGlsl(type == SHADER_TYPE_VERTEX ? GlslStage::kVertex : GlslStage::kPixel, source, name);
  if (spirv.empty()) return shader;
  ShaderCreateInfo info;
  info.Desc.Name = name;
  info.Desc.ShaderType = type;
  info.Desc.UseCombinedTextureSamplers = true;
  info.ByteCode = spirv.data();
  info.ByteCodeSize = spirv.size() * sizeof(uint32_t);
  device->CreateShader(info, &shader);
  return shader;
}

}  // namespace

Upscaler::Upscaler() = default;
Upscaler::~Upscaler() = default;

const char* Upscaler::ProviderName(Provider provider) {
  return provider == Provider::kFsr ? "FSR 3.1" : provider == Provider::kXess ? "XeSS" : "DLSS";
}

const char* Upscaler::ModeName(Provider provider, Mode mode) {
  if (provider == Provider::kNone) return "Frame generation's motion vectors";
  if (provider == Provider::kXess) {
    switch (mode) {
      case Mode::kDlaa: return "XeSS Native AA";
      case Mode::kQuality: return "XeSS Quality";
      case Mode::kBalanced: return "XeSS Balanced";
      case Mode::kPerformance: return "XeSS Performance";
      case Mode::kUltraPerformance: return "XeSS Ultra Performance";
    }
    return "XeSS";
  }
  if (provider == Provider::kFsr) {
    switch (mode) {
      case Mode::kDlaa: return "FSR 3.1 Native AA";
      case Mode::kQuality: return "FSR 3.1 Quality";
      case Mode::kBalanced: return "FSR 3.1 Balanced";
      case Mode::kPerformance: return "FSR 3.1 Performance";
      case Mode::kUltraPerformance: return "FSR 3.1 Ultra Performance";
    }
    return "FSR 3.1";
  }
  switch (mode) {
    case Mode::kDlaa: return "DLAA";
    case Mode::kQuality: return "DLSS Quality";
    case Mode::kBalanced: return "DLSS Balanced";
    case Mode::kPerformance: return "DLSS Performance";
    case Mode::kUltraPerformance: return "DLSS Ultra Performance";
  }
  return "DLSS";
}

bool Upscaler::Initialize(IRenderDevice* device, uint32_t output_width, uint32_t output_height, Mode mode,
                          Provider provider) {
  device_ = device;
  mode_ = mode;
  provider_ = provider;
  output_size_[0] = input_size_[0] = output_width;
  output_size_[1] = input_size_[1] = output_height;
  const char* vendor = ProviderName(provider);
  if (provider == Provider::kNone) frame_inputs_on_ = true;
  library_ = provider == Provider::kNone ? nullptr : provider == Provider::kFsr ? std::make_unique<Fsr>() : provider == Provider::kXess ? CreateXess() : CreateDlss();
  if (!library_ && provider != Provider::kNone) {
    REXLOG_INFO("[native_x_renderer] {}: not in this build", vendor);
    return false;
  }
  if (library_ && !library_->Load(device_)) return false;
  // The vendor's quality modes are in Mode's order.
  static constexpr const char* kNames[] = {"native", "quality", "balanced", "performance", "ultra performance"};
  std::string modes;
  for (int quality = 0; library_ && quality < 5; ++quality) {
    uint32_t width = 0, height = 0;
    library_->RenderSize(output_width, output_height, quality, width, height);
    if (!modes.empty()) modes += ", ";
    modes += fmt::format("{} {}x{}", kNames[quality], width, height);
    if (quality == int(mode_)) {
      input_size_[0] = std::min(width, output_width);
      input_size_[1] = std::min(height, output_height);
    }
  }
  if (library_) REXLOG_INFO("[native_x_renderer] {} available; for a {}x{} output: {}", vendor, output_width, output_height, modes);
  // The jitter's phases: 8 per output pixel per input pixel (AMD's and NVIDIA's guides), 64 at least but for FSR.
  double ratio = double(output_size_[0]) * output_size_[1] / (double(input_size_[0]) * input_size_[1]);
  jitter_phases_ = std::max(provider == Provider::kFsr ? 8u : 64u, uint32_t(std::ceil(8.0 * ratio)));

  // The motion vector pass, and FSR's depth copy: full-screen passes reading the view's depth (point sampled).
  BufferDesc constants;
  constants.Name = "NativeXRenderer motion vector constants";
  constants.Size = sizeof(MotionConstants);
  constants.Usage = USAGE_DYNAMIC;
  constants.BindFlags = BIND_UNIFORM_BUFFER;
  constants.CPUAccessFlags = CPU_ACCESS_WRITE;
  device->CreateBuffer(constants, nullptr, &constants_);
  RefCntAutoPtr<IShader> vs = CreateShader(device, SHADER_TYPE_VERTEX, kMotionVS, "NativeXRenderer motion vectors VS");
  RefCntAutoPtr<IShader> ps = CreateShader(device, SHADER_TYPE_PIXEL, kMotionPS, "NativeXRenderer motion vectors PS");
  auto depth_pass = [&](RefCntAutoPtr<IPipelineState>& pso, RefCntAutoPtr<IShaderResourceBinding>& srb,
                        const char* name, IShader* pixel, TEXTURE_FORMAT format, uint32_t textures = 1) {
    if (!constants_ || !vs || !pixel) return;
    GraphicsPipelineStateCreateInfo info;
    info.PSODesc.Name = name;
    info.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;
    info.GraphicsPipeline.NumRenderTargets = 1;
    info.GraphicsPipeline.RTVFormats[0] = format;
    info.GraphicsPipeline.DSVFormat = TEX_FORMAT_UNKNOWN;
    info.GraphicsPipeline.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    info.GraphicsPipeline.RasterizerDesc.CullMode = CULL_MODE_NONE;
    info.GraphicsPipeline.DepthStencilDesc.DepthEnable = False;
    info.pVS = vs;
    info.pPS = pixel;
    ShaderResourceVariableDesc variables[] = {
        {SHADER_TYPE_PIXEL, "depthTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC},
        {SHADER_TYPE_PIXEL, "motionTex", SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC}};
    SamplerDesc point;
    point.MinFilter = point.MagFilter = point.MipFilter = FILTER_TYPE_POINT;
    point.AddressU = point.AddressV = point.AddressW = TEXTURE_ADDRESS_CLAMP;
    ImmutableSamplerDesc samplers[] = {{SHADER_TYPE_PIXEL, "depthTex", point},
                                       {SHADER_TYPE_PIXEL, "motionTex", point}};
    info.PSODesc.ResourceLayout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_STATIC;
    info.PSODesc.ResourceLayout.Variables = variables;
    info.PSODesc.ResourceLayout.NumVariables = textures;
    info.PSODesc.ResourceLayout.ImmutableSamplers = samplers;
    info.PSODesc.ResourceLayout.NumImmutableSamplers = textures;
    device->CreateGraphicsPipelineState(info, &pso);
    if (pso) {
      pso->GetStaticVariableByName(SHADER_TYPE_PIXEL, "MotionConstants")->Set(constants_);
      pso->CreateShaderResourceBinding(&srb, true);
    }
  };
  depth_pass(motion_pso_, motion_srb_, "NativeXRenderer motion vectors", ps, kMotionFormat);
  if (!motion_srb_) {
    REXLOG_ERROR("[native_x_renderer] {}: the motion vector pass could not be set up", Name());
    return false;
  }
  RefCntAutoPtr<IShader> depth_ps =
      CreateShader(device, SHADER_TYPE_PIXEL, kDepthCopyPS, "NativeXRenderer upscaler depth copy PS");
  depth_pass(depth_copy_pso_, depth_copy_srb_, "NativeXRenderer upscaler depth copy", depth_ps, TEX_FORMAT_R32_FLOAT);
  if (!depth_copy_srb_) {
    REXLOG_ERROR("[native_x_renderer] {}: the depth copy pass could not be set up", Name());
    return false;
  }
  if (frame_inputs_on_) {
    RefCntAutoPtr<IShader> generation_ps =
        CreateShader(device, SHADER_TYPE_PIXEL, kGenerationDepthPS, "NativeXRenderer generation depth PS");
    depth_pass(generation_depth_pso_, generation_depth_srb_, "NativeXRenderer generation depth", generation_ps,
               TEX_FORMAT_R32_FLOAT, 2);
    if (!generation_depth_srb_) {
      REXLOG_WARN("[native_x_renderer] {}: frame generation uses this frame's depth only", Name());
    }
  }
  available_ = true;
  NextFrame();
  return true;
}

void Upscaler::NextFrame() {
  ++frame_;
  if (!library_) return;  // not drawn shifted
  uint32_t phase = frame_ % jitter_phases_ + 1;
  jitter_[0] = Halton(phase, 2) - 0.5f;
  jitter_[1] = Halton(phase, 3) - 0.5f;
}

bool Upscaler::EnsureResources(ITexture* color, ITexture* depth, ITexture* output) {
  const TextureDesc& color_desc = color->GetDesc();
  const TextureDesc& output_desc = output->GetDesc();
  if (motion_ && output_ && depth_copy_ && motion_->GetDesc().Width == color_desc.Width &&
      motion_->GetDesc().Height == color_desc.Height && output_->GetDesc().Width == output_desc.Width &&
      output_->GetDesc().Height == output_desc.Height && output_->GetDesc().Format == output_desc.Format) {
    return true;
  }
  // What the vendor's library keeps is made again by its next upscale at these sizes.
  motion_ = CreateTexture(device_, "NativeXRenderer motion vectors", color_desc.Width, color_desc.Height, kMotionFormat,
                          BIND_SHADER_RESOURCE | BIND_RENDER_TARGET);
  depth_copy_ = CreateTexture(device_, "NativeXRenderer upscaler depth", color_desc.Width, color_desc.Height,
                              TEX_FORMAT_R32_FLOAT, BIND_SHADER_RESOURCE | BIND_RENDER_TARGET);
  generation_depth_.Release();
  if (generation_depth_srb_) {
    generation_depth_ = CreateTexture(device_, "NativeXRenderer generation depth", color_desc.Width, color_desc.Height,
                                      TEX_FORMAT_R32_FLOAT, BIND_SHADER_RESOURCE | BIND_RENDER_TARGET);
  }
  output_ = CreateTexture(device_, "NativeXRenderer upscaler output", output_desc.Width, output_desc.Height,
                          output_desc.Format, BIND_SHADER_RESOURCE | BIND_UNORDERED_ACCESS);
  bool ok = motion_ && depth_copy_ && output_;
  if (ok) {
    REXLOG_INFO("[native_x_renderer] {}: {}x{} to {}x{}, color {}, depth {}", Name(), color_desc.Width,
                color_desc.Height, output_desc.Width, output_desc.Height,
                GetTextureFormatAttribs(color_desc.Format).Name, GetTextureFormatAttribs(depth->GetDesc().Format).Name);
  }
  last_applied_frame_ = UINT32_MAX;  // new resources: no history
  return ok;
}

void Upscaler::CopyDepth(IDeviceContext* context, ITextureView* depth_srv) {
  // The depth copy reads the motion vector pass's constants (this frame's depth range).
  ITextureView* depth_rtv = depth_copy_->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  context->SetRenderTargets(1, &depth_rtv, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  Viewport viewport;
  viewport.Width = float(depth_copy_->GetDesc().Width);
  viewport.Height = float(depth_copy_->GetDesc().Height);
  viewport.MaxDepth = 1.0f;
  context->SetViewports(1, &viewport, 0, 0);
  context->SetPipelineState(depth_copy_pso_);
  depth_copy_srb_->GetVariableByName(SHADER_TYPE_PIXEL, "depthTex")->Set(depth_srv);
  context->CommitShaderResources(depth_copy_srb_, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  DrawAttribs draw;
  draw.NumVertices = 3;
  context->Draw(draw);
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
}

void Upscaler::DrawGenerationDepth(IDeviceContext* context, ITextureView* depth_srv) {
  ITextureView* rtv = generation_depth_->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  context->SetRenderTargets(1, &rtv, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  Viewport viewport;
  viewport.Width = float(generation_depth_->GetDesc().Width);
  viewport.Height = float(generation_depth_->GetDesc().Height);
  viewport.MaxDepth = 1.0f;
  context->SetViewports(1, &viewport, 0, 0);
  context->SetPipelineState(generation_depth_pso_);
  generation_depth_srb_->GetVariableByName(SHADER_TYPE_PIXEL, "depthTex")->Set(depth_srv);
  generation_depth_srb_->GetVariableByName(SHADER_TYPE_PIXEL, "motionTex")
      ->Set(motion_->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE));
  context->CommitShaderResources(generation_depth_srb_, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  DrawAttribs draw;
  draw.NumVertices = 3;
  context->Draw(draw);
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
}

bool Upscaler::Apply(IDeviceContext* context, ITexture* color, ITexture* depth, ITextureView* depth_srv,
                     ITexture* output, const std::array<float, 16>& view_projection, float z_min, float z_max,
                     const std::function<void(ITextureView*)>& object_motion, const Mat4d* camera_reprojection) {
  if (!available_ || failed_ || !color || !depth || !depth_srv || !output) return false;
  if (!EnsureResources(color, depth, output)) {
    REXLOG_ERROR("[native_x_renderer] {}: could not be set up; the scene is not antialiased", Name());
    failed_ = true;
    return false;
  }
  const TextureDesc& desc = color->GetDesc();
  // History is kept only from the frame before: after a frame without the view (menus, loads), DLSS starts
  // again, and the motion vectors are zero.
  bool reset = last_applied_frame_ == UINT32_MAX || last_applied_frame_ + 1 != frame_;

  // The reprojection: this frame's matrix inverted, then the last frame's, as one matrix (rows, in double). Done on the
  // GPU in single precision, a pixel's way to the world and back left a static camera's far pixels a fraction of a
  // pixel off at random, frame to frame, which DLSS and FSR took for motion and blurred (D117). The same matrix both
  // frames then makes the identity here, and no motion.
  // The camera vote's (D118) is the transpose of that (column form: last clip = r x this clip), and replaces it.
  MotionConstants constants{};
  double inverse[16];
  Mat4d from_view{}, from_vote{};
  bool has_view = !reset && Invert(view_projection, inverse);
  if (has_view) {
    for (int r = 0; r < 4; ++r) {
      for (int c = 0; c < 4; ++c) {
        double sum = 0.0;
        for (int k = 0; k < 4; ++k) sum += inverse[r * 4 + k] * double(last_view_projection_[k * 4 + c]);
        from_view[r * 4 + c] = sum;
      }
    }
  }
  bool has_vote = !reset && camera_reprojection;
  if (has_vote) {
    for (int r = 0; r < 4; ++r) {
      for (int c = 0; c < 4; ++c) from_vote[r * 4 + c] = (*camera_reprojection)[c * 4 + r];
    }
  }
  // Measured on their column forms (the transposes), as the vote's are.
  auto transpose = [](const Mat4d& m) {
    Mat4d out;
    for (int r = 0; r < 4; ++r) {
      for (int c = 0; c < 4; ++c) out[r * 4 + c] = m[c * 4 + r];
    }
    return out;
  };
  last_vote_difference_px_ = has_view && has_vote ? CameraVote::DistancePx(transpose(from_view), transpose(from_vote),
                                                                           output_size_[0], output_size_[1])
                                                  : -1.0;
  if (!has_view && !has_vote) reset = true;
  for (int i = 0; i < 16; ++i) {
    constants.reprojection[i] = reset ? (i % 5 == 0 ? 1.0f : 0.0f) : float(has_vote ? from_vote[i] : from_view[i]);
  }
  constants.size[0] = float(desc.Width);
  constants.size[1] = float(desc.Height);
  constants.size[2] = 1.0f / float(desc.Width);
  constants.size[3] = 1.0f / float(desc.Height);
  constants.jitter[0] = jitter_[0];
  constants.jitter[1] = jitter_[1];
  constants.depth_range[0] = z_min;
  constants.depth_range[1] = z_max != z_min ? z_max : z_min + 1.0f;
  {
    void* data = nullptr;
    context->MapBuffer(constants_, MAP_WRITE, MAP_FLAG_DISCARD, data);
    std::memcpy(data, &constants, sizeof(constants));
    context->UnmapBuffer(constants_, MAP_WRITE);
  }
  ITextureView* motion_rtv = motion_->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET);
  g_pass_timestamps.Mark(device_, context, 0);
  context->SetRenderTargets(1, &motion_rtv, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  Viewport viewport;
  viewport.Width = float(desc.Width);
  viewport.Height = float(desc.Height);
  viewport.MaxDepth = 1.0f;
  context->SetViewports(1, &viewport, 0, 0);
  context->SetPipelineState(motion_pso_);
  motion_srb_->GetVariableByName(SHADER_TYPE_PIXEL, "depthTex")->Set(depth_srv);
  context->CommitShaderResources(motion_srb_, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
  DrawAttribs draw;
  draw.NumVertices = 3;
  context->Draw(draw);
  g_pass_timestamps.Mark(device_, context, 1);
  // The objects that moved on their own, over the camera's motion (D48). Not after a reset: DLSS takes no
  // motion then.
  if (!reset && object_motion) object_motion(motion_rtv);
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  g_pass_timestamps.Mark(device_, context, 2);

  frame_inputs_ = {};
  CopyDepth(context, depth_srv);
  if (generation_depth_) DrawGenerationDepth(context, depth_srv);
  g_pass_timestamps.Mark(device_, context, 3);
  UpscaleInputs in;
  in.color = color;
  in.depth = depth_copy_;
  in.motion = motion_;
  in.output = output_;
  in.quality = int(mode_);
  in.jitter_x = jitter_[0];
  in.jitter_y = jitter_[1];
  in.reset = reset;
  CameraFromViewProjection(view_projection, in.camera_near, in.camera_far, in.fov_y);
  bool ok = !library_ || library_->Dispatch(context, in);
  g_pass_timestamps.Mark(device_, context, 4);
  // The vendors' libraries record their own compute pipelines and bindings into the command buffer, behind DiligentCore's
  // back: its cache of what is bound is no longer true (the texture loads also use compute pipelines). The cache is
  // cleared, the draws that follow bind everything again. The commands stay in the command buffer, submitted with
  // the frame's (DiligentCore patch 0010, D122: a submission here cost 1.5 % of the renderer thread).
  context->InvalidateState();
  if (!ok) {
    REXLOG_ERROR("[native_x_renderer] {}: the upscale failed; the scene is not antialiased", Name());
    failed_ = true;
    return false;
  }
  if (library_) {
    CopyTextureAttribs copy{output_, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, output,
                            RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
    context->CopyTexture(copy);
  }
  g_pass_timestamps.Mark(device_, context, 5);

  if (frame_inputs_on_ && depth_copy_) {
    frame_inputs_.depth = depth_copy_;
    frame_inputs_.motion = motion_;
    frame_inputs_.generation_depth = generation_depth_;
    frame_inputs_.jitter_x = jitter_[0];
    frame_inputs_.jitter_y = jitter_[1];
    CameraFromViewProjection(view_projection, frame_inputs_.camera_near, frame_inputs_.camera_far, frame_inputs_.fov_y);
    std::copy(std::begin(constants.reprojection), std::end(constants.reprojection), frame_inputs_.reprojection.begin());
    frame_inputs_.reset = reset;
  }

  last_view_projection_ = view_projection;
  last_applied_frame_ = frame_;
  ++applied_;
  return true;
}

}  // namespace native_x_renderer
