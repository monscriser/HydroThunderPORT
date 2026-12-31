// Photo mode: the picture before the HUD, its exposure and depth of field, and a picture drawn at another resolution.
// Part of renderer.cpp's unnamed namespace, on the renderer's thread but for the few functions that say otherwise.
#pragma once

struct PhotoEffect {
  static constexpr const char* kVertex = R"(#version 450
void main() { vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }
)";
  static constexpr const char* kConstants = R"(
layout(std140, binding = 0) uniform Photo { vec4 size; vec4 camera; vec4 look; };  // size: w h 1/w 1/h; camera: near far; look: gain focus aperture shoulder
)";
  // The depth as metres in front of the camera; one sample of a multisampled one.
  static std::string Distance(bool samples) {
    return std::string("#version 450\n") + kConstants + "layout(binding = 1) uniform sampler2D" + (samples ? "MS" : "") +
           " depthTex;\nlayout(location = 0) out vec4 outColor;\nvoid main() {\n"
           "  float d = texelFetch(depthTex, ivec2(gl_FragCoord.xy), 0).r;\n"
           "  outColor = vec4(camera.x * camera.y / max(camera.y - d * (camera.y - camera.x), 1e-4), 0, 0, 1);\n}\n";
  }
  // The blur gathers over a spiral what each neighbour would spread over this pixel; what is sharp does not bleed.
  static constexpr const char* kLook = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D distanceTex;
layout(location = 0) out vec4 outColor;
float Spread(float d) { return clamp(abs(1.0 / look.y - 1.0 / max(d, 0.1)) * look.z * 9.0, 0.0, 1.0) * size.y * 0.016; }
vec3 Light(vec2 uv) { return pow(textureLod(colorTex, uv, 0.0).rgb, vec3(2.2)); }
void main() {
  vec2 uv = gl_FragCoord.xy * size.zw;
  vec3 color = Light(uv);
  if (look.z > 0.0) {
    float most = size.y * 0.016, here = textureLod(distanceTex, uv, 0.0).r, own = Spread(here), total = 1.0;
    const float kStep = 2.39996323;
    vec3 sum = color;
    for (int i = 1; i < 96; ++i) {
      float r = most * sqrt(float(i) / 96.0), a = float(i) * kStep;
      vec2 at = uv + vec2(cos(a), sin(a)) * r * size.zw;
      float there = textureLod(distanceTex, at, 0.0).r, s = Spread(there);
      if (there > here) s = min(s, own * 2.0);
      float m = smoothstep(r - most * 0.08, r + most * 0.08, s);
      sum += mix(sum / total, Light(at), m);
      total += 1.0;
    }
    color = sum / total;
  }
  color *= look.x;
  if (look.w < 1.0) {  // brighter: the lights bend instead of being cut
    vec3 over = max(color - look.w, 0.0);
    color = min(color, look.w) + (1.0 - look.w) * (1.0 - exp(-over / (1.0 - look.w)));
  }
  outColor = vec4(pow(clamp(color, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
)";
  struct Pass { RefCntAutoPtr<IPipelineState> pso; RefCntAutoPtr<IShaderResourceBinding> srb; };
  std::map<std::pair<int, TEXTURE_FORMAT>, Pass> passes;
  RefCntAutoPtr<IBuffer> constants;
  RefCntAutoPtr<ITexture> color, distance;
  bool have_distance = false;

  static RefCntAutoPtr<IShader> Shader(SHADER_TYPE type, const std::string& source, const char* name) {
    RefCntAutoPtr<IShader> shader;
    const auto code = CompileGlsl(type == SHADER_TYPE_VERTEX ? GlslStage::kVertex : GlslStage::kPixel, source, name);
    if (code.empty()) return shader;
    ShaderCreateInfo info;
    info.Desc.Name = name;
    info.Desc.ShaderType = type;
    info.SourceLanguage = SHADER_SOURCE_LANGUAGE_DEFAULT;
    info.ByteCode = code.data();
    info.ByteCodeSize = code.size() * 4;
    g_device->device()->CreateShader(info, &shader);
    return shader;
  }
  Pass* Get(int kind, TEXTURE_FORMAT format) {  // 0 the look, 1 distance, 2 distance of a multisampled depth
    Pass& pass = passes[{kind, format}];
    if (pass.srb) return &pass;
    if (!constants) {
      BufferDesc desc;
      desc.Name = "photo constants"; desc.Size = 48; desc.Usage = USAGE_DYNAMIC; desc.BindFlags = BIND_UNIFORM_BUFFER; desc.CPUAccessFlags = CPU_ACCESS_WRITE;
      g_device->device()->CreateBuffer(desc, nullptr, &constants);
    }
    std::string source = kind ? Distance(kind == 2) : std::string("#version 450\n") + kConstants + kLook;
    auto vs = Shader(SHADER_TYPE_VERTEX, kVertex, "photo vertex"), ps = Shader(SHADER_TYPE_PIXEL, source, "photo pixel");
    if (!vs || !ps || !constants) return nullptr;
    GraphicsPipelineStateCreateInfo info;
    info.PSODesc.Name = "photo";
    info.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;
    info.pVS = vs; info.pPS = ps;
    auto& g = info.GraphicsPipeline;
    g.NumRenderTargets = 1; g.RTVFormats[0] = format; g.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    g.RasterizerDesc.CullMode = CULL_MODE_NONE; g.RasterizerDesc.ScissorEnable = true; g.DepthStencilDesc.DepthEnable = false;
    auto& layout = info.PSODesc.ResourceLayout;
    layout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;
    SamplerDesc linear;
    linear.AddressU = linear.AddressV = linear.AddressW = TEXTURE_ADDRESS_CLAMP;
    SamplerDesc nearest = linear;
    nearest.MinFilter = nearest.MagFilter = nearest.MipFilter = FILTER_TYPE_POINT;
    const ImmutableSamplerDesc samplers[] = {{SHADER_TYPE_PIXEL, "colorTex", linear}, {SHADER_TYPE_PIXEL, "distanceTex", nearest}}, fetched[] = {{SHADER_TYPE_PIXEL, "depthTex", nearest}};
    layout.ImmutableSamplers = kind ? fetched : samplers;
    layout.NumImmutableSamplers = kind ? 1 : 2;
    g_device->device()->CreateGraphicsPipelineState(info, &pass.pso);
    if (!pass.pso) return nullptr;
    pass.pso->CreateShaderResourceBinding(&pass.srb, true);
    return pass.srb ? &pass : nullptr;
  }
  bool Fit(RefCntAutoPtr<ITexture>& t, uint32_t w, uint32_t h, TEXTURE_FORMAT format, const char* name) {
    if (t && t->GetDesc().Width == w && t->GetDesc().Height == h && t->GetDesc().Format == format) return true;
    t.Release();
    TextureDesc desc;
    desc.Name = name; desc.Type = RESOURCE_DIM_TEX_2D; desc.Width = w; desc.Height = h; desc.Format = format;
    desc.BindFlags = BIND_SHADER_RESOURCE | BIND_RENDER_TARGET;
    g_device->device()->CreateTexture(desc, nullptr, &t);
    return t != nullptr;
  }
  void Run(Pass& pass, ITextureView* target, ITextureView* first, const char* name, ITextureView* second, const float (&values)[12], bool heavy) {
    auto* context = g_device->context();
    {
      void* data = nullptr;
      context->MapBuffer(constants, MAP_WRITE, MAP_FLAG_DISCARD, data);
      std::memcpy(data, values, sizeof(values));
      context->UnmapBuffer(constants, MAP_WRITE);
    }
    const auto set = [&](SHADER_TYPE stage, const char* variable, IDeviceObject* object) { if (auto* v = pass.srb->GetVariableByName(stage, variable)) v->Set(object); };
    set(SHADER_TYPE_PIXEL, "Photo", constants);
    set(SHADER_TYPE_PIXEL, name, first);
    set(SHADER_TYPE_PIXEL, "distanceTex", second);
    const auto& desc = target->GetTexture()->GetDesc();
    // In bands when the picture is large, so that no single piece of work holds a small GPU for long.
    const uint32_t bands = heavy ? std::max(1u, uint32_t(uint64_t(desc.Width) * desc.Height / 2'500'000)) : 1;
    for (uint32_t b = 0; b < bands; ++b) {
      if (b) {
        context->Flush();
        void* data = nullptr;  // a dynamic buffer lives until the flush
        context->MapBuffer(constants, MAP_WRITE, MAP_FLAG_DISCARD, data);
        std::memcpy(data, values, sizeof(values));
        context->UnmapBuffer(constants, MAP_WRITE);
      }
      context->SetRenderTargets(1, &target, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      const Rect band{0, int32_t(desc.Height * b / bands), int32_t(desc.Width), int32_t(desc.Height * (b + 1) / bands)};
      context->SetScissorRects(1, &band, 0, 0);
      context->SetPipelineState(pass.pso);
      context->CommitShaderResources(pass.srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      DrawAttribs draw;
      draw.NumVertices = 3;
      context->Draw(draw);
    }
    context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  }
};
PhotoEffect g_photo_effect;

std::mutex g_photo_mutex;  // the four below, from the game's thread
PhotoView g_photo_asked;
uint32_t g_photo_wanted = 0;  // lines of the picture asked for
PhotoState g_photo_state = PhotoState::kIdle;
std::vector<uint8_t> g_photo_pixels;
uint32_t g_photo_size[2] = {};
std::atomic<uint32_t> g_photo_most{0};

PhotoView g_photo;           // this frame's
uint32_t g_photo_lines = 0;  // the picture being drawn, 0 none
uint32_t g_photo_frames = 0, g_photo_steady = 0;
uint64_t g_photo_skips = 0;
struct PhotoKept {
  RenderScale scale;
  bool generation, temporal, motion, vote, views, reduced, split;
  uint32_t samples;
} g_photo_kept;
FrameImage g_photo_image;

// Everything drawn at another scale from now on. Between two frames only.
void ChangeScale(const RenderScale& scale, bool back) {
  auto* context = g_device->context();
  g_scale = scale;
  g_below_guest = g_scale.x < 1.0f || g_scale.y < 1.0f;
  const auto shadow = g_shadow_scaled ? g_shadow_scale : g_scale;
  if (back) {
    SettleTextures();
    g_targets.Back();
    g_resolved.Back([](ResolvedTexture& from, ResolvedTexture& to, uint32_t slice, const std::array<int32_t, 4>& rect) { CopyScaled(from.texture, to, slice, rect); });
  } else {
    SettleTextures();
    g_targets.Aside();
    g_resolved.Aside();
  }
  g_targets.Initialize(g_device->device(), g_scale);
  g_resolved.Initialize(g_device->device(), g_scale);
  g_scene_scale = g_scale;
  if (REXCVAR_GET(native_x_renderer_scene_at_output) && g_profile->scene_width && g_profile->scene_height &&
      (g_profile->scene_width != g_profile->output_width || g_profile->scene_height != g_profile->output_height)) {
    g_scene_scale.x = float(double(g_scale.x) * g_profile->output_width / g_profile->scene_width);
    g_scene_scale.y = float(double(g_scale.y) * g_profile->output_height / g_profile->scene_height);
    const SceneScale scene{g_profile->output_width, g_profile->output_height, g_scene_scale};
    g_targets.SetSceneScale(scene);
    g_resolved.SetSceneScale(scene);
  }
  if (g_shadow_scaled) { g_targets.SetShadowScale(shadow); g_resolved.SetShadowScale(shadow); }
  g_queries.SetSampleScale(double(g_scene_scale.x) * double(g_scene_scale.y));
  g_scene_color = g_scene_depth = nullptr;
  g_reduced_used.clear();
  g_hudless_copy.Release();
  g_photo_image = {};
  g_photo_effect.color.Release();
  g_photo_effect.distance.Release();
  if (g_draw) {
    g_draw->SetScale(g_scale);
    g_draw->SetSceneScaled(g_scene_scale.x != g_scale.x || g_scene_scale.y != g_scale.y);
    g_draw->TargetsChanged();
  }
  context->Flush();
  g_device->device()->IdleGPU();
  g_device->device()->ReleaseStaleResources();
}

// What the driver says this program may still take on the GPU, in bytes; 0 when it does not say.
uint64_t FreeVideoMemory() {
  if (const char* test = std::getenv("HT_TEST_PHOTO_MB")) return std::strtoull(test, nullptr, 10) << 20;
  RefCntAutoPtr<IRenderDeviceVk> vk{g_device->device(), IID_RenderDeviceVk};
  static const auto query = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(VulkanFunction("vkGetPhysicalDeviceMemoryProperties2"));
  if (!vk || !query) return 0;
  VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
  VkPhysicalDeviceMemoryProperties2 all{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &budget};
  query(vk->GetVkPhysicalDevice(), &all);
  uint64_t most = 0;
  for (uint32_t i = 0; i < all.memoryProperties.memoryHeapCount; ++i) {
    if (!(all.memoryProperties.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT)) continue;
    const uint64_t left = budget.heapBudget[i] > budget.heapUsage[i] ? budget.heapBudget[i] - budget.heapUsage[i] : 0;
    most = std::max(most, budget.heapBudget[i] ? left : all.memoryProperties.memoryHeaps[i].size / 2);
  }
  return most;
}
// The bytes a picture of `lines` lines takes on the GPU beyond what the game draws with now.
uint64_t PhotoBytes(uint32_t lines) {
  const double bigger = double(lines) / g_profile->output_height / g_scale.y;
  const uint64_t now = g_targets.bytes() + g_resolved.bytes();
  const uint64_t pixels = uint64_t(lines) * lines * g_profile->output_width / g_profile->output_height;
  return uint64_t(double(now) * bigger * bigger) + pixels * 28;  // the effects, the ramp's copy, the read-back
}
bool PhotoFits(uint32_t lines) {
  const uint32_t width = lines * g_profile->output_width / g_profile->output_height;
  if (width > g_device->device()->GetAdapterInfo().Texture.MaxTexture2DDimension || width > g_device->max_viewport_width()) return false;
  if (std::abs(double(lines) / g_profile->output_height - g_scale.y) < 1e-3) return true;
  const uint64_t left = FreeVideoMemory();
  return !left || PhotoBytes(lines) + (192ull << 20) < left;
}

void PhotoSay(PhotoState state) {
  std::lock_guard lock(g_photo_mutex);
  g_photo_state = state;
}

// The frame generator and the upscalers follow a moving game at one size: they rest while a picture is posed.
void PhotoRest(bool rest) {
  if (rest) {
    g_photo_kept = {g_scale, g_frame_generation, g_temporal, g_object_motion, g_camera_vote, g_auto_views, g_reduced, g_split_native, g_targets.samples()};
    g_frame_generation = false;
  } else {
    g_frame_generation = g_photo_kept.generation;
    g_frame_inputs_valid = false;
  }
}
void PhotoScale(const RenderScale& scale) {
  const bool back = scale.y == g_photo_kept.scale.y;
  g_photo_scaled = !back;
  g_temporal = back && g_photo_kept.temporal;
  g_object_motion = back && g_photo_kept.motion;
  g_camera_vote = back && g_photo_kept.vote;
  g_auto_views = back && g_photo_kept.views;
  g_reduced = back && g_photo_kept.reduced;
  g_split_native = back && g_photo_kept.split;
  g_scene_view = false;
  g_auto_reduced = g_auto_view_done = false;
  ChangeScale(scale, back);
}

// The depth of the finished scene, before the game's resolve clears it.
void PhotoDistance() {
  if (!g_photo.on || g_photo.aperture <= 0 || !g_photo_depth || !g_photo_depth->srv) return;
  auto* pass = g_photo_effect.Get(g_photo_depth->samples > 1 ? 2 : 1, TEX_FORMAT_R32_FLOAT);
  if (!pass || !g_photo_effect.Fit(g_photo_effect.distance, g_photo_depth->width, g_photo_depth->height, TEX_FORMAT_R32_FLOAT, "photo distance")) return;
  const float values[12] = {float(g_photo_depth->width), float(g_photo_depth->height), 0, 0, g_photo.camera_near, g_photo.camera_far, 0, 0, 0, 0, 0, 0};
  g_photo_effect.Run(*pass, g_photo_effect.distance->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET), g_photo_depth->srv, "depthTex", nullptr, values, false);
  g_photo_effect.have_distance = true;
  g_draw->TargetsChanged();
}

// After the game put its finished scene on the screen's surface, before anything is written over it.
void PhotoScene(const Command& c, HostTarget* target) {
  if (!target || !target->srv || target->samples > 1) return;
  const bool blur = g_photo.aperture > 0 && g_photo_effect.have_distance;
  if (g_photo.exposure != 0 || blur) {
    const auto& desc = target->texture->GetDesc();
    auto* pass = g_photo_effect.Get(0, desc.Format);
    if (pass && g_photo_effect.Fit(g_photo_effect.color, desc.Width, desc.Height, desc.Format, "photo color")) {
      auto* context = g_device->context();
      context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
      CopyTextureAttribs copy{target->texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, g_photo_effect.color, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
      context->CopyTexture(copy);
      const float gain = std::exp2(g_photo.exposure);
      const float values[12] = {float(desc.Width), float(desc.Height), 1.0f / desc.Width, 1.0f / desc.Height, g_photo.camera_near, g_photo.camera_far, 0, 0,
                                gain, std::max(g_photo.focus, 0.2f), blur ? g_photo.aperture : 0.0f, g_photo.exposure > 0 ? 1.0f - 0.4f * std::min(1.0f, g_photo.exposure) : 1.0f};
      g_photo_effect.Run(*pass, target->view, g_photo_effect.color->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE), "colorTex",
                         blur ? g_photo_effect.distance->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE) : g_photo_effect.color->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE), values, blur);
      target->written = ++g_target_writes;
      g_draw->TargetsChanged();
    }
  }
  g_hudless_open = true;  // the last view of a split screen is the whole picture's
  KeepHudless(c, target, true);
  g_photo_veil = true;
}

// The picture as the screen would show it at its own size, into g_photo_pixels.
bool ReadPhoto(const Command& c) {
  if (!g_hudless_copy || !g_hudless_this_frame || !c.has_texture) return false;
  const auto& desc = g_hudless_copy->GetDesc();
  if (!EnsureFrameImage(g_photo_image, desc.Width, desc.Height, TEX_FORMAT_RGBA8_UNORM)) return false;
  ComposePicture(g_hudless_copy->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE), desc.Width, desc.Height, c.fetch[1] & 0x3F, (c.fetch[3] >> 1) & 0xFFF, g_photo_image.rtv);
  if (g_draw) g_draw->TargetsChanged();
  TextureDesc d;
  d.Name = "photo read-back"; d.Type = RESOURCE_DIM_TEX_2D; d.Width = desc.Width; d.Height = desc.Height; d.Format = TEX_FORMAT_RGBA8_UNORM;
  d.Usage = USAGE_STAGING; d.BindFlags = BIND_NONE; d.CPUAccessFlags = CPU_ACCESS_READ;
  RefCntAutoPtr<ITexture> staging;
  g_device->device()->CreateTexture(d, nullptr, &staging);
  if (!staging) return false;
  auto* context = g_device->context();
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  CopyTextureAttribs copy{g_photo_image.texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, staging, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
  context->CopyTexture(copy);
  context->WaitForIdle();
  MappedTextureSubresource mapped;
  context->MapTextureSubresource(staging, 0, 0, MAP_READ, MAP_FLAG_DO_NOT_WAIT, nullptr, mapped);
  if (!mapped.pData) return false;
  std::vector<uint8_t> pixels;
  try { pixels.resize(size_t(desc.Width) * desc.Height * 4); } catch (const std::bad_alloc&) {}
  for (uint32_t y = 0; y < desc.Height && !pixels.empty(); ++y)
    std::memcpy(pixels.data() + size_t(y) * desc.Width * 4, static_cast<const uint8_t*>(mapped.pData) + y * mapped.Stride, size_t(desc.Width) * 4);
  context->UnmapTextureSubresource(staging, 0, 0);
  if (pixels.empty()) return false;
  std::lock_guard lock(g_photo_mutex);
  g_photo_pixels = std::move(pixels);
  g_photo_size[0] = desc.Width; g_photo_size[1] = desc.Height;
  g_photo_state = PhotoState::kReady;
  return true;
}

// Between two frames: `c` is the frame that was just drawn.
void PhotoFrame(const Command& c) {
  PhotoView asked;
  uint32_t wanted;
  {
    std::lock_guard lock(g_photo_mutex);
    asked = g_photo_asked;
    wanted = std::exchange(g_photo_wanted, 0);
  }
  if (g_photo.on && g_photo_lines) {
    ++g_photo_frames;
    const uint64_t skips = g_draw ? g_draw->skipped_now() : 0;
    g_photo_steady = skips == g_photo_skips && g_hudless_this_frame ? g_photo_steady + 1 : 0;
    g_photo_skips = skips;
    const bool failed = g_targets.failed || g_resolved.failed;
    if (failed || !asked.on || (g_photo_steady >= 6 || g_photo_frames > 600)) {
      const bool read = !failed && asked.on && ReadPhoto(c);
      if (!read) PhotoSay(failed ? PhotoState::kNoMemory : PhotoState::kFailed);
      REXLOG_INFO("[ht-photo] {} lines: {} after {} frames", g_photo_lines, read ? "read" : failed ? "no memory" : "failed", g_photo_frames);
      g_photo_lines = 0;
      if (g_photo_scaled) { PhotoScale(g_photo_kept.scale); g_hudless_this_frame = false; }
      g_targets.failed = g_resolved.failed = false;
    }
  }
  if (asked.on != g_photo.on) {
    PhotoRest(asked.on);
    if (!asked.on) { g_photo_effect = {}; g_photo_image = {}; if (!g_frame_generation) g_hudless_copy.Release(); g_hudless_this_frame = false; }
    REXLOG_INFO("[ht-photo] {}", asked.on ? "on" : "off");
  }
  g_photo = asked;
  g_photo_depth = nullptr;
  g_photo_effect.have_distance = false;
  if (!g_photo.on) return;
  static uint32_t turn = 0;
  if (!g_photo_lines && turn++ % 60 == 0) {
    uint32_t most = 0;
    for (const uint32_t lines : {720u, 1080u, 1440u, 2160u, 2880u, 4320u}) if (PhotoFits(lines)) most = lines;
    g_photo_most = most;
  }
  if (!wanted || g_photo_lines) return;
  if (wanted == 1) wanted = uint32_t(std::lround(g_scale.y * float(g_profile->output_height)));  // as the screen has
  if (!PhotoFits(wanted)) {
    REXLOG_WARN("[ht-photo] {} lines do not fit: {} MB more wanted, {} MB free", wanted, PhotoBytes(wanted) >> 20, FreeVideoMemory() >> 20);
    return PhotoSay(PhotoState::kNoMemory);
  }
  g_photo_lines = wanted;
  g_photo_frames = g_photo_steady = 0;
  g_targets.failed = g_resolved.failed = false;
  const float scale = float(wanted) / float(g_profile->output_height);
  if (std::abs(scale - g_scale.y) > 1e-3f) { PhotoScale({scale, scale}); g_hudless_this_frame = false; }
}
