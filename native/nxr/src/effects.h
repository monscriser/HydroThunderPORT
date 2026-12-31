// Enhanced Graphics: the effects the game does not have, each off until its setting asks for it (docs/ENHANCED-GRAPHICS-ROTEIRO.md).
// Part of renderer.cpp's unnamed namespace, on the renderer's thread. With every setting at 0 nothing here runs.
//
// Two places in the frame:
//   - the game's own occlusion pass, whose picture its shaders multiply the ambient light by: ours in its place;
//   - the finished 3D scene on the screen's surface, before the HUD: light, colour and lens.
#pragma once

struct Effects {
  static constexpr const char* kHead = R"(#version 450
layout(std140, binding = 0) uniform Fx { vec4 v[16]; };
layout(location = 0) out vec4 outColor;
)";
  // Ground truth ambient occlusion (Jimenez et al. 2016), from the game's distance picture (0 the eye, 1 the far plane; 1 too
  // where there is only sky or water). v0: size, 1 / size; v1: tan of half the view across and down, far plane, radius in metres;
  // v2: slices, steps, strength.
  static constexpr const char* kOcclusion = R"(
layout(binding = 1) uniform sampler2D depthTex;
vec3 At(vec2 uv) { float z = textureLod(depthTex, uv, 0.0).r * v[1].z; return vec3((uv * 2.0 - 1.0) * v[1].xy * z, z); }
void main() {
  // The middle of one point of the distance picture: at half the size ours fall between two, and rounding drew stripes.
  vec2 full = vec2(textureSize(depthTex, 0)), uv = (floor(gl_FragCoord.xy * v[0].zw * full - 0.25) + 0.5) / full;
  float d = textureLod(depthTex, uv, 0.0).r;
  if (d >= 0.999) { outColor = vec4(1.0, d, 0.0, 1.0); return; }
  vec2 px = 1.0 / full;
  vec3 p = At(uv);
  vec3 l = p - At(uv - vec2(px.x, 0)), r = At(uv + vec2(px.x, 0)) - p, t = p - At(uv - vec2(0, px.y)), b = At(uv + vec2(0, px.y)) - p;
  vec3 dx = abs(l.z) < abs(r.z) ? l : r, dy = abs(t.z) < abs(b.z) ? t : b;
  vec3 n = normalize(cross(dy, dx)), eye = normalize(-p);
  if (dot(n, eye) < 0.0) n = -n;
  p *= 0.998;  // off its own surface
  float reach = v[1].w * (1.0 + p.z * 0.01);
  vec2 radius = min(reach / (p.z * v[1].xy) * 0.5, vec2(0.12, 0.12 * v[0].x / v[0].y));
  float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
  float noise2 = fract(noise * 7.13 + 0.37);
  int slices = int(v[2].x), steps = int(v[2].y);
  float seen = 0.0;
  for (int s = 0; s < slices; ++s) {
    float a = (float(s) + noise) * 3.14159265 / float(slices);
    vec2 way = vec2(cos(a), sin(a));
    vec3 along = vec3(way, 0.0), ortho = along - dot(along, eye) * eye, axis = normalize(cross(ortho, eye));
    vec3 pn = n - axis * dot(n, axis);
    float len = max(length(pn), 1e-4), cn = clamp(dot(pn, eye) / len, 0.0, 1.0);
    float g = sign(dot(ortho, pn)) * acos(cn);
    float low[2] = float[2](cos(g + 1.5707963), cos(g - 1.5707963)), high[2] = low;
    for (int k = 0; k < steps; ++k) {
      float at = (float(k) + noise2) / float(steps); at = at * at + 0.004;
      for (int e = 0; e < 2; ++e) {
        vec2 q = uv + (e == 0 ? way : -way) * radius * at + 0.0;
        if (any(lessThan(q, vec2(0.0))) || any(greaterThan(q, vec2(1.0)))) continue;
        vec3 to = At(q) - p;
        float far = length(to), w = clamp(2.0 - 2.0 * far / reach, 0.0, 1.0);
        high[e] = max(high[e], mix(low[e], dot(to / max(far, 1e-4), eye), w));
      }
    }
    float h1 = acos(clamp(high[0], -1.0, 1.0)), h0 = -acos(clamp(high[1], -1.0, 1.0));
    seen += len * ((cn + 2.0 * h0 * sin(g) - cos(2.0 * h0 - g)) + (cn + 2.0 * h1 * sin(g) - cos(2.0 * h1 - g))) * 0.25;
  }
  float ao = clamp(seen / float(slices), 0.03, 1.0);
  outColor = vec4(pow(ao, v[2].z), d, 0.0, 1.0);
}
)";
  // The noise out: neighbours at the same distance only. At the occlusion's own half size, where the 25 looks are a quarter of
  // what they were for each pixel of the picture (it was the dearest of the full-size ones on the Ally).
#define HT_FX_NEIGHBOURS R"(
  for (int y = -2; y <= 2; ++y) for (int x = -2; x <= 2; ++x) {
    vec2 s = textureLod(colorTex, uv + vec2(x, y) * v[1].xy, 0.0).rg;
    float w = exp(-abs(s.g - d) / (d * 0.02 + 1e-5)) * exp(-float(x * x + y * y) * 0.18);
    sum += s.r * w; total += w;
  }
)"
  static constexpr const char* kOcclusionSoft = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw;
  float d = textureLod(colorTex, uv, 0.0).g;
  if (d >= 0.999) { outColor = vec4(1.0, d, 0.0, 1.0); return; }
  float sum = 1e-3, total = 1e-3;
)" HT_FX_NEIGHBOURS R"(
  outColor = vec4(sum / total, d, 0.0, 1.0);
}
)";
  // The same pictures with less work (native_x_renderer_fx_lighter): what kOcclusion asks of trigonometry is mostly known from the
  // cosines it already has, `axis` needs no second projection, and what is outside the picture weighs 0 instead of being jumped over.
  // SLICES and STEPS are written in, so that a driver writes the loops out.
  static constexpr const char* kOcclusionLight = R"(
layout(binding = 1) uniform sampler2D depthTex;
float D(vec2 uv) { return textureLod(depthTex, uv, 0.0).r; }
void main() {
  vec2 full = vec2(textureSize(depthTex, 0)), px = 1.0 / full, uv = (floor(gl_FragCoord.xy * v[0].zw * full - 0.25) + 0.5) * px;
  float d = D(uv);
  if (d >= 0.999) { outColor = vec4(1.0, d, 0.0, 1.0); return; }
  // A place is (uv * wide + from) * z, z.
  vec2 wide = 2.0 * v[1].xy, from = -v[1].xy, mid = uv * wide + from, side = px * wide;
  float z = d * v[1].z;
  vec4 zs = vec4(D(uv - vec2(px.x, 0)), D(uv + vec2(px.x, 0)), D(uv - vec2(0, px.y)), D(uv + vec2(0, px.y))) * v[1].z;
  vec3 p = vec3(mid * z, z);
  vec3 dx = abs(z - zs.x) < abs(zs.y - z) ? p - vec3(vec2(mid.x - side.x, mid.y) * zs.x, zs.x) : vec3(vec2(mid.x + side.x, mid.y) * zs.y, zs.y) - p;
  vec3 dy = abs(z - zs.z) < abs(zs.w - z) ? p - vec3(vec2(mid.x, mid.y - side.y) * zs.z, zs.z) : vec3(vec2(mid.x, mid.y + side.y) * zs.w, zs.w) - p;
  vec3 n = normalize(cross(dy, dx)), eye = normalize(-p);
  float ne = dot(n, eye);
  if (ne < 0.0) { n = -n; ne = -ne; }
  p *= 0.998;  // off its own surface
  float reach = v[1].w * (1.0 + p.z * 0.01), fade = 2.0 / reach;
  vec2 radius = min(reach / (p.z * v[1].xy) * 0.5, vec2(0.12, 0.12 * v[0].x / v[0].y));
  float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
  float noise2 = fract(noise * 7.13 + 0.37);
  float a = noise * (3.14159265 / float(SLICES));
  vec2 way = vec2(cos(a), sin(a));
  const vec2 turn = vec2(cos(3.14159265 / float(SLICES)), sin(3.14159265 / float(SLICES)));
  float seen = 0.0;
  for (int s = 0; s < SLICES; ++s) {
    vec3 axis = normalize(vec3(way.y * eye.z, -way.x * eye.z, way.x * eye.y - way.y * eye.x));
    float na = dot(n, axis), len = max(sqrt(max(1.0 - na * na, 0.0)), 1e-4), cn = clamp(ne / len, 0.0, 1.0);
    float sg = sign(dot(way, n.xy) - dot(way, eye.xy) * ne) * sqrt(1.0 - cn * cn);
    float high0 = -sg, high1 = sg;
    vec2 go = way * radius;
    for (int k = 0; k < STEPS; ++k) {
      float at = (float(k) + noise2) * (1.0 / float(STEPS)); at = at * at + 0.004;
      vec2 q0 = uv + go * at, q1 = uv - go * at;
      vec2 z2 = vec2(D(q0), D(q1)) * v[1].z;
      vec3 to0 = vec3((q0 * wide + from) * z2.x, z2.x) - p, to1 = vec3((q1 * wide + from) * z2.y, z2.y) - p;
      vec2 one = inversesqrt(max(vec2(dot(to0, to0), dot(to1, to1)), 1e-8)), w = clamp(2.0 - fade / one, 0.0, 1.0);
      if (q0 != clamp(q0, 0.0, 1.0)) w.x = 0.0;
      if (q1 != clamp(q1, 0.0, 1.0)) w.y = 0.0;
      high0 = max(high0, mix(-sg, dot(to0, eye) * one.x, w.x));
      high1 = max(high1, mix(sg, dot(to1, eye) * one.y, w.y));
    }
    // Of the two horizons h: cn + 2 h sin g - cos(2 h - g), the last by the cosines of both.
    vec2 c = clamp(vec2(high0, high1), -1.0, 1.0), up = sqrt(1.0 - c * c) * vec2(1.0, -1.0), h = acos(c) * vec2(1.0, -1.0);
    vec2 arc = cn + 2.0 * h * sg - (2.0 * c * c - 1.0) * cn - 2.0 * c * up * sg;
    seen += len * (arc.x + arc.y);
    way = vec2(way.x * turn.x - way.y * turn.y, way.y * turn.x + way.x * turn.y);
  }
  float ao = clamp(seen * (0.25 / float(SLICES)), 0.03, 1.0);
  outColor = vec4(pow(ao, v[2].z), d, 0.0, 1.0);
}
)";
  // kOcclusionSoft with the 16 corners of its 25 looks read four at a time.
  static constexpr const char* kOcclusionSoftLight = R"(
layout(binding = 1) uniform sampler2D colorTex;
float sum, total, d, near;
void One(vec2 uv, float k) { vec2 s = textureLod(colorTex, uv, 0.0).rg; float w = exp2(-abs(s.g - d) * near - k); sum += s.r * w; total += w; }
void Four(vec2 uv, vec4 k) {
  vec4 w = exp2(-abs(textureGather(colorTex, uv, 1) - d) * near - k);
  sum += dot(textureGather(colorTex, uv, 0), w); total += dot(w, vec4(1.0));
}
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, s = v[1].xy, me = textureLod(colorTex, uv, 0.0).rg;
  d = me.g;
  if (d >= 0.999) { outColor = vec4(1.0, d, 0.0, 1.0); return; }
  near = 1.4426950 / (d * 0.02 + 1e-5);  // log2(e): all of it in one power of 2
  sum = 1e-3 + me.r; total = 1e-3 + 1.0;
  const float k1 = 0.18 * 1.4426950, k2 = 2.0 * k1, k4 = 4.0 * k1, k5 = 5.0 * k1, k8 = 8.0 * k1;
  // The order of the four: left below, right below, right above, left above, where below is the greater y.
  Four(uv + vec2(-1.5, -1.5) * s, vec4(k5, k2, k5, k8));
  Four(uv + vec2(1.5, -1.5) * s, vec4(k2, k5, k8, k5));
  Four(uv + vec2(-1.5, 1.5) * s, vec4(k8, k5, k2, k5));
  Four(uv + vec2(1.5, 1.5) * s, vec4(k5, k8, k5, k2));
  One(uv + vec2(-1, 0) * s, k1); One(uv + vec2(1, 0) * s, k1); One(uv + vec2(0, -1) * s, k1); One(uv + vec2(0, 1) * s, k1);
  One(uv + vec2(-2, 0) * s, k4); One(uv + vec2(2, 0) * s, k4); One(uv + vec2(0, -2) * s, k4); One(uv + vec2(0, 2) * s, k4);
  outColor = vec4(sum / total, d, 0.0, 1.0);
}
)";
  // And onto the picture: the four around a pixel that are at its distance. Where none is (the tip of a leaf), the wide look.
  static constexpr const char* kOcclusionBlur = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D depthTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw;
  float d = textureLod(depthTex, uv, 0.0).r;
  if (d >= 0.999) { outColor = vec4(1.0); return; }
  vec2 f = fract(uv / v[1].xy - 0.5);
  vec4 w = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y)) + 0.02;
  w *= exp(-abs(textureGather(colorTex, uv, 1) - d) / (d * 0.02 + 1e-5));
  float sum = dot(w, textureGather(colorTex, uv, 0)), total = dot(w, vec4(1.0));
  if (total < 0.05) {
    sum = total = 1e-3;  // with no neighbour at its distance either it is in the light: it came out black, and with FSR it blinked
)" HT_FX_NEIGHBOURS R"(
  }
  outColor = vec4(vec3(sum / total), 1.0);
}
)";
#undef HT_FX_NEIGHBOURS
  // The light that spills: what is bright of the picture, halved over and over and brought back up.
  static constexpr const char* kBright = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, o = v[1].xy;
  vec3 sum = vec3(0.0); float total = 0.0;
  for (int i = 0; i < 4; ++i) {
    vec3 c = pow(textureLod(colorTex, uv + vec2((i & 1) * 2 - 1, (i & 2) - 1) * o, 0.0).rgb, vec3(2.2));
    float m = max(c.r, max(c.g, c.b)), s = clamp(m - v[2].x + v[2].y, 0.0, 2.0 * v[2].y);
    c *= max(s * s / (4.0 * v[2].y), m - v[2].x) / max(m, 1e-4);
    float w = 1.0 / (1.0 + m);
    sum += c * w; total += w;
  }
  outColor = vec4(sum / total, 1.0);
}
)";
  static constexpr const char* kDown = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, o = v[1].xy;
  vec3 c = textureLod(colorTex, uv, 0.0).rgb * 4.0;
  for (int i = 0; i < 4; ++i) c += textureLod(colorTex, uv + vec2((i & 1) * 2 - 1, (i & 2) - 1) * o, 0.0).rgb;
  outColor = vec4(c / 8.0, 1.0);
}
)";
  static constexpr const char* kUp = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D baseTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, o = v[1].xy;
  vec3 c = vec3(0.0);
  for (int y = -1; y <= 1; ++y) for (int x = -1; x <= 1; ++x)
    c += textureLod(colorTex, uv + vec2(x, y) * o, 0.0).rgb * float((2 - abs(x)) * (2 - abs(y)));
  outColor = vec4(textureLod(baseTex, uv, 0.0).rgb + c / 16.0 * v[2].x, 1.0);
}
)";
  // How bright the picture is, following slowly, as an eye does. v2: how much of the way this frame, 1 at the start.
  static constexpr const char* kMeter = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D baseTex;
void main() {
  float sum = 0.0, total = 0.0;
  for (int y = 0; y < 12; ++y) for (int x = 0; x < 16; ++x) {
    vec2 uv = (vec2(x, y) + 0.5) / vec2(16.0, 12.0);
    float w = 1.0 - 0.6 * length(uv - 0.5);
    sum += log2(dot(pow(textureLod(colorTex, uv, 0.0).rgb, vec3(2.2)), vec3(0.2126, 0.7152, 0.0722)) + 0.002) * w; total += w;
  }
  outColor = vec4(mix(textureLod(baseTex, vec2(0.5), 0.0).r, sum / total, v[2].x), 0.0, 0.0, 1.0);
}
)";
  // How lit each part of the picture is: the mean of 64 places, as the eye counts, so one lamp does not make its wall light.
  // It follows slowly: at speed, what crosses a part of the picture would turn the lamps in the water off and on at once.
  // Its y is the lamps the water may show there and z the lamps there are: spray and jets shine for two or three frames, and
  // were a flash all over the water. A lamp that moves with the picture finds itself in the part beside, and stays whole.
  // v2: how much of the way this frame, 1 at the start: light, a lamp that comes, one that goes.
  static constexpr const char* kLit = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D baseTex;
void main() {
  float sum = 0.0;
  for (int i = 0; i < 64; ++i) {
    vec2 at = (floor(gl_FragCoord.xy) + (vec2(i & 7, i >> 3) + 0.5) / 8.0) * v[0].zw;
    sum += log2(dot(pow(textureLod(colorTex, at, 0.0).rgb, vec3(2.2)), vec3(0.2126, 0.7152, 0.0722)) + 0.002);
  }
  sum /= 64.0;
  if (v[2].x < 1.0) sum = mix(textureLod(baseTex, gl_FragCoord.xy * v[0].zw, 0.0).r, sum, v[2].x);
  outColor = vec4(sum, 0.0, 0.0, 1.0);
}
)";
  // That of a place and what is around it, once for the 14 places each pixel of the water looks at.
  static constexpr const char* kDark = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  vec2 at = gl_FragCoord.xy * v[0].zw;
  outColor = vec4(0.2 * textureLod(colorTex, at, 0.0).r + 0.3 * textureLod(colorTex, at + vec2(0.08, 0.0), 0.0).r + 0.3 * textureLod(colorTex, at - vec2(0.08, 0.0), 0.0).r + 0.2 * textureLod(colorTex, at - vec2(0.0, 0.10), 0.0).r);
}
)";
  // The lamps as the water shows them: one that comes from behind something, or leaves the picture, grows and fades there
  // instead of a flash of two or three frames at speed. What was there is
  // looked up where the camera saw it, so that nothing trails behind in a turn. v1-v3: the ray of the middle, across and up;
  // v4-v6: a direction as the last picture had it; v7: how much of the way this frame, 1 at the start.
  static constexpr const char* kSlow = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D baseTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw;
  vec3 now = textureLod(colorTex, uv, 0.0).rgb;
  if (v[7].x < 1.0) {
    vec3 ray = v[1].xyz + v[2].xyz * (uv.x * 2.0 - 1.0) + v[3].xyz * (1.0 - uv.y * 2.0);
    vec3 was = vec3(dot(v[4].xyz, ray), dot(v[5].xyz, ray), dot(v[6].xyz, ray));
    vec2 there = was.z > 0.0 ? vec2(was.x, -was.y) / was.z * 0.5 + 0.5 : uv;
    now = mix(textureLod(baseTex, clamp(there, 0.0, 1.0), 0.0).rgb, now, v[7].x);
  }
  outColor = vec4(now, 1.0);
}
)";
  // The sky as the sun's light in the air takes it, once for the 72 places each of its points looks at. As kShafts below.
  static constexpr const char* kSky = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D depthTex;
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, d = (uv - v[1].xy) * vec2(v[0].x / v[0].y, 1.0);
  float rise = v[2].z + v[3].z * (uv.x * 2.0 - 1.0) + v[4].z * (1.0 - uv.y * 2.0);
  outColor = rise <= 0.0 || textureLod(depthTex, uv, 0.0).r < 0.999 ? vec4(0.0) : vec4(pow(textureLod(colorTex, uv, 0.0).rgb, vec3(2.2)) * exp(-dot(d, d) * 3.0), 1.0);
}
)";
  // The sun's light in the air: the bright sky, drawn out from where the sun stands. v1: the sun on the picture, strength; v2-v4: the
  // ray of the middle, across and down, in the world.
  static constexpr const char* kShafts = R"(
layout(binding = 1) uniform sampler2D colorTex;
void main() {
  float wide = v[0].x / v[0].y;
  vec2 here = gl_FragCoord.xy * v[0].zw, way = (v[1].xy - here) * vec2(wide, 1.0);
  float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715))));
  vec3 sum = vec3(0.0); float total = 0.0;
  for (int k = 0; k < 6; ++k) {  // a fan: the sun is no point, and the air spreads its light
    float a = ((float(k) + noise) / 6.0 - 0.5) * 0.22, weight = 1.0 - 3.0 * abs(a);
    vec2 step = vec2(way.x * cos(a) - way.y * sin(a), way.x * sin(a) + way.y * cos(a)) / vec2(wide, 1.0) * 0.75 / 12.0;
    vec2 uv = here + step * fract(noise * 7.0 + float(k) * 0.618);
    for (int i = 0; i < 12; ++i, uv += step, weight *= 0.91) {
      total += weight;
      if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) continue;
      sum += textureLod(colorTex, uv, 0.0).rgb * weight;
    }
  }
  outColor = vec4(sum / total * v[1].z, 1.0);
}
)";
  // What the final picture asks the distance for, once per pixel: metres ahead of what is there, below 0 for water.
  // The game's distance picture leaves out the boats, the posts and planks of the menus and more: by it, their pixels were water,
  // and reflections were painted over them. So it is the scene's own depth. v1: from it to metres.
#define HT_FX_AWAY R"(
void main() {
  vec2 uv = gl_FragCoord.xy / v[0].xy;
  float d = Solid(), solid = d < 0.9999999 ? v[1].y / min(d - v[1].x, -1e-9) : 60000.0;
  float water = textureLod(waterTex, uv, 0.0).r;
  outColor = vec4(min(solid, 600.0));
  if (water >= 590.0) return;
  // Water is where its own draws put it, and nothing is before it. Its map has half the size: what it changes from one of its
  // points to the next is no difference.
  float o = 1.0 / float(textureSize(waterTex, 0).y);
  float up = textureLod(waterTex, uv - vec2(0.0, o), 0.0).r, down = textureLod(waterTex, uv + vec2(0.0, o), 0.0).r;
  float slack = 0.05 + 0.004 * water + min(min(abs(up - water), abs(down - water)), water * 0.1);
  if (water < solid + slack) outColor = vec4(-water);
}
)"
  static constexpr const char* kAway = R"(
layout(binding = 1) uniform sampler2D waterTex;
layout(binding = 2) uniform sampler2D solidTex;
float Solid() { return texelFetch(solidTex, ivec2(gl_FragCoord.xy), 0).r; }
)" HT_FX_AWAY;
  // The same from the scene's depth itself, before the game clears it: no picture of it in between (native_x_renderer_fx_distance_once).
  static std::string AwayOnce(uint32_t samples) {
    const bool many = samples > 1;
    return std::string("layout(binding = 1) uniform sampler2D waterTex;\nlayout(binding = 2) uniform sampler2D") + (many ? "MS" : "") +
           " depthTex;\nfloat Solid() {\n  float d = 1.0;\n  for (int i = 0; i < " + std::to_string(samples) +
           "; ++i) d = min(d, texelFetch(depthTex, ivec2(gl_FragCoord.xy), " + (many ? "i" : "0") + ").r);\n  return d;\n}\n" HT_FX_AWAY;
  }

  // v11: lamps in the water, seconds; v12: the eye. The game's mirror of the water has no lamps: what shines much more than
  // what is around it, looked up where the flat water would show it and drawn out by the waves.
  // v2: bloom, exposure (0 off), tone, livelier colours (0 off); v3: vignette, grain, aberration, time; v4: shafts,
  // movement, far plane, how much of the scenery the water shows (0: no water); v5-v7: the ray of the middle, across and down; v8-v10: from there to the last picture.
  // The nearest sample of the scene's depth.
  static std::string Nearest(uint32_t samples) {
    const bool many = samples > 1;
    return std::string("layout(binding = 1) uniform sampler2D") + (many ? "MS" : "") + " depthTex;\nvoid main() {\n  float d = 1.0;\n  for (int i = 0; i < " +
           std::to_string(samples) + "; ++i) d = min(d, texelFetch(depthTex, ivec2(gl_FragCoord.xy), " + (many ? "i" : "0") + ").r);\n  outColor = vec4(d, 0.0, 0.0, 1.0);\n}\n";
  }
  static constexpr const char* kPlaces = R"(
layout(binding = 5) uniform sampler2D awayTex;
// Metres ahead, below 0 for water: of kAway when there is a map of the water, else the game's distance picture.
float Away(vec2 uv) {
  float d = texelFetch(awayTex, ivec2(clamp(uv, 0.0, 0.99999) * vec2(textureSize(awayTex, 0))), 0).r;
  return v[4].w > 0.0 ? d : d < 0.999 ? d * v[4].z : 600.0;
}
// Water, and nothing before it one pixel around: the smoothed edges of what stands before it are not its.
bool ClearWater(vec2 uv, float z) {
  if (z <= 0.0) return false;
  vec2 d = 1.0 / vec2(textureSize(awayTex, 0));
  return Away(uv + d) < 0.0 && Away(uv - d) < 0.0 && Away(uv + vec2(d.x, -d.y)) < 0.0 && Away(uv - vec2(d.x, -d.y)) < 0.0;
}
// Waves smaller than a point of the picture are only noise that crawls as the boat moves: their mean is what is seen.
float Calm(float z, float height) {
  float foot = z * z * 2.0 * length(v[7].xyz) / float(textureSize(awayTex, 0).y) / max(height, 0.1);
  return exp2(-12.0 * foot * foot) / (1.0 + z * z * 0.0006);
}
)";
  // The water of the final picture, at half its size: the waves are wide, and the colour is read at the full size afterwards.
  // What it shows grows and fades in about a tenth of a second (v13.x: how much of it in this frame), at the same place of the water:
  // it depends on what the picture has at that moment, and as the boat leaps whole walls came and went from one frame to the next.
  static constexpr const char* kMirror = R"(
layout(binding = 2) uniform sampler2D baseTex;
// What stands around the water, on it: the way a mirror sends the eye is followed through the distance picture until something
// is there. The sky and what is out of the picture are no answer, and leave the water as the game drew it.
// Where it is in the picture, and how much of it the water shows.
vec3 Scenery(vec3 ray, float z) {
  vec3 p = ray * z, r = normalize(ray);
  if (r.z > -0.002) return vec3(0.0);
  vec2 at = v[12].xy + p.xy;
  float t = v[11].y, calm = Calm(z, -p.z);
  vec2 wave = vec2(sin(dot(at, vec2(1.9, 0.7)) + t * 2.1) + sin(dot(at, vec2(-1.1, 2.9)) - t * 2.7), sin(dot(at, vec2(0.6, -2.3)) + t * 2.4) + sin(dot(at, vec2(3.7, 1.3)) - t * 3.3));
  vec3 way = normalize(vec3(r.xy + vec2(-r.y, r.x) * wave.x * 0.012 * calm, max(-r.z + wave.y * 0.014 * calm, 0.004)));
  // The way as the camera sees it, across, down and ahead: a place on it is `from + go * s`.
  vec3 size = vec3(dot(v[6].xyz, v[6].xyz), -dot(v[7].xyz, v[7].xyz), dot(v[5].xyz, v[5].xyz));
  vec3 from = vec3(dot(p, v[6].xyz), dot(p, v[7].xyz), dot(p, v[5].xyz)) / size, go = vec3(dot(way, v[6].xyz), dot(way, v[7].xyz), dot(way, v[5].xyz)) / size;
  float before = 0.0, s = 0.4 + z * 0.02;
  for (int i = 0; i < 26; ++i) {
    vec3 q = from + go * s;
    if (q.z < 0.5) break;
    vec2 on = q.xy / q.z * 0.5 + 0.5;
    if (on.y < 0.0 || on.x < 0.0 || on.x > 1.0 || on.y > 1.0) break;
    float d = Away(on);  // below 0: it met the water, a wave
    if (d > 0.0 && d < 590.0 && d < q.z) {
      float low = before, high = s;
      for (int k = 0; k < 5; ++k) {
        float mid = (low + high) * 0.5;
        q = from + go * mid;
        on = q.xy / q.z * 0.5 + 0.5;
        d = Away(on);
        if (d > 0.0 && d < 590.0 && d < q.z) high = mid; else low = mid;
      }
      q = from + go * high;
      on = q.xy / q.z * 0.5 + 0.5;
      d = Away(on);
      if (d > q.z * 0.97 - 0.6 && d > 12.0) {  // it is there, and is not the player's boat; if not, the way passed behind something nearer
        float edge = smoothstep(0.0, 0.16, on.y) * smoothstep(0.0, 0.10, min(on.x, 1.0 - on.x)) * smoothstep(12.0, 20.0, d) * smoothstep(590.0, 520.0, d);
        float mirror = 0.06 + 0.94 * pow(1.0 - clamp(-r.z, 0.0, 1.0), 5.0);
        return vec3(on, edge * mirror * v[4].w * mix(0.7, 1.0, calm));
      }
    }
    before = s;
    s *= 1.27;
  }
  return vec3(0.0);
}
// One point of the water among the four of the picture that this one stands for; none: nothing to draw.
void main() {
  vec2 size = vec2(textureSize(awayTex, 0));
  outColor = vec4(0.0);
  for (int i = 0; i < 4; ++i) {
    vec2 uv = (floor(gl_FragCoord.xy) * 2.0 + vec2(i & 1, i >> 1) + 0.5) / size;
    float z = Away(uv);
    if (!ClearWater(uv, -z)) continue;
    vec3 ray = v[5].xyz + v[6].xyz * (uv.x * 2.0 - 1.0) + v[7].xyz * (1.0 - uv.y * 2.0);
    vec3 there = Scenery(ray, -z);
    float now = there.z;
    vec2 way = there.xy - uv;
    vec4 p = vec4(ray * -z, 1.0);
    vec3 was = vec3(dot(v[8], p), dot(v[9], p), dot(v[10], p));
    if (v[13].x < 1.0 && was.z > 0.5) {
      vec2 at = vec2(was.x, -was.y) / was.z * 0.5 + 0.5;
      vec4 old = textureLod(baseTex, at, 0.0);
      if (old.w > 0.9 && at == clamp(at, 0.0, 1.0)) {
        vec2 before = old.z > 0.002 ? old.xy / old.z : way;
        // Another thing is mirrored here now: the last one goes first, then this one comes. Put in its place at once, with the strength
        // of the last one, it leapt.
        float leap = length((way - before) * vec2(size.x / size.y, 1.0));
        if (v[13].z > 0.0 && now > 0.002 && old.z > 0.04 && leap > 0.03) { there.z = old.z * max(1.0 - 2.5 * v[13].x, 0.0); way = before; }
        else {
          there.z = mix(old.z, now, v[13].x);
          if (now <= 0.002) way = before;
        }
      }
    }
    outColor = vec4(way * there.z, there.z, 1.0 + now);
    return;
  }
}
)";
  static constexpr const char* kLamps = R"(
layout(binding = 6) uniform sampler2D lampTex;
layout(binding = 7) uniform sampler2D aroundTex;
layout(binding = 8) uniform sampler2D darkTex;
vec3 Lamps(vec3 ray, float z) {
  vec2 p = (v[12].xy + ray.xy * -z) ;
  float t = v[11].y, calm = Calm(z, ray.z * -z);
  vec2 wave = vec2(sin(dot(p, vec2(1.9, 0.7)) + t * 2.1) + sin(dot(p, vec2(-1.1, 2.9)) - t * 2.7), sin(dot(p, vec2(0.6, -2.3)) + t * 2.4) + sin(dot(p, vec2(3.7, 1.3)) - t * 3.3));
  vec3 r = normalize(ray), sum = vec3(0.0);
  float dark = 0.0;
  float along2 = dot(v[5].xyz, v[5].xyz), across2 = dot(v[6].xyz, v[6].xyz), up2 = dot(v[7].xyz, v[7].xyz);
  // What is around is the mean of all the places looked at: that of the first one alone jumped as boats passed before it.
  vec3 found[14], around = vec3(0.0);
  float weight[14], places = 0.0;
  for (int i = 0; i < 14; ++i) {
    weight[i] = 0.0;
    float lift = (float(i) / 14.0 - 0.33) * 0.30 + wave.y * 0.03 * calm;
    vec3 to = vec3(r.xy + vec2(-r.y, r.x) * wave.x * 0.010 * calm, -r.z + lift);
    float ahead = dot(to, v[5].xyz) / along2;
    if (to.z < 0.0 || ahead <= 0.01) continue;
    vec2 at = vec2(dot(to, v[6].xyz) / across2, -dot(to, v[7].xyz) / up2) / ahead * 0.5 + 0.5;
    if (at.y < 0.0 || at.x < 0.0 || at.x > 1.0) continue;
    // A lamp is what shines where it is dark; in the light it is the sky, a white wall, and drawn out they are only stripes.
    float lit = exp2(textureLod(darkTex, at, 0.0).r);
    dark = 1.0 - smoothstep(0.14, 0.28, lit);
    if (dark <= 0.0) continue;
    if (Away(at) < -z) continue;  // on the water or before it: foam, spray, boats and their jets. The sky in the gaps of a roof shines too (Ian)
    around += textureLod(aroundTex, at, 0.0).rgb;
    places += 1.0;
    found[i] = textureLod(lampTex, at, 0.0).rgb;
    weight[i] = dark * smoothstep(0.0, 0.22, at.y) * smoothstep(0.0, 0.05, min(at.x, 1.0 - at.x));
  }
  if (places <= 0.0) return vec3(0.0);
  around *= 0.9 / places;
  for (int i = 0; i < 14; ++i) if (weight[i] > 0.0) sum += weight[i] * max(found[i] - around, 0.0);
  float edge = pow(1.0 - clamp(-r.z, 0.0, 1.0), 4.0);
  return sum / 14.0 * (0.15 + 0.85 * edge) * v[11].x * (0.65 + 0.35 * wave.y * calm);
}
// One point of the water among the four of the picture that this one stands for; none: nothing to draw.
void main() {
  vec2 size = vec2(textureSize(awayTex, 0));
  outColor = vec4(0.0);
  for (int i = 0; i < 4; ++i) {
    vec2 uv = (floor(gl_FragCoord.xy) * 2.0 + vec2(i & 1, i >> 1) + 0.5) / size;
    float z = Away(uv);
    if (!ClearWater(uv, -z)) continue;
    vec3 ray = v[5].xyz + v[6].xyz * (uv.x * 2.0 - 1.0) + v[7].xyz * (1.0 - uv.y * 2.0);
    outColor = vec4(Lamps(ray, z), 1.0);
    return;
  }
}
)";
  static constexpr const char* kFinal = R"(
layout(binding = 1) uniform sampler2D colorTex;
layout(binding = 2) uniform sampler2D bloomTex;
layout(binding = 3) uniform sampler2D meterTex;
layout(binding = 4) uniform sampler2D shaftTex;
layout(binding = 6) uniform sampler2D mirrorTex;
layout(binding = 7) uniform sampler2D litTex;
vec3 Light(vec2 uv) { return pow(textureLod(colorTex, uv, 0.0).rgb, vec3(2.2)); }
vec3 Moving(vec2 uv, vec3 still, vec3 ray, float z) {
  if (z > 0.0 && z < 12.0) return still;  // the player's boat goes with the camera
  vec4 p = vec4(ray * abs(z), 1.0);
  vec3 was = vec3(dot(v[8], p), dot(v[9], p), dot(v[10], p));
  if (was.z < 0.5) return still;
  vec2 way = (uv - vec2(was.x, -was.y) / was.z * 0.5 - 0.5) * v[4].y;
  float len = length(way);
  if (len < v[0].z * 0.75) return still;
  way *= min(len, 0.035) / len * smoothstep(12.0, 22.0, z < 0.0 ? 22.0 : z);
  float noise = fract(52.9829189 * fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) - 0.5;
  vec3 sum = still; float total = 1.0;
  int places = clamp(int(length(way * v[0].xy) * 0.75) + 2, 3, 8);  // a short way has no eight pixels to look at
  for (int i = 0; i < places; ++i) {
    vec2 at = uv + way * ((float(i) + 0.5 + noise) / float(places) - 0.5);
    float far = Away(at);
    if (far > 0.0 && far < 12.0) continue;  // the boat again
    sum += Light(at); total += 1.0;
  }
  return sum / total;
}
void main() {
  vec2 uv = gl_FragCoord.xy * v[0].zw, off = uv - 0.5;
  if (v[13].y > 0.0) { vec4 m = v[4].w > 0.01 ? textureLod(mirrorTex, uv, 0.0) : vec4(0.0); outColor = vec4(m.z, max(m.w - 1.0, 0.0), m.w > 0.9 ? 1.0 : 0.0, 1.0); return; }
  vec3 c = Light(uv), ray = v[5].xyz + v[6].xyz * (uv.x * 2.0 - 1.0) + v[7].xyz * (1.0 - uv.y * 2.0);
  // The distance here and whether it is open water, once for the three that ask.
  float z = v[4].y > 0.0 || v[4].w > 0.01 || v[11].x > 0.0 ? Away(uv) : 1.0;
  bool open = (v[4].w > 0.01 || v[11].x > 0.0) && ClearWater(uv, -z);
  if (v[4].y > 0.0) c = Moving(uv, c, ray, z);
  if (v[3].z > 0.0) {
    vec2 d = off * dot(off, off) * v[3].z;
    c = vec3(Light(uv - d).r, c.g, Light(uv + d).b);
  }
  if (v[4].w > 0.01 && open) {
    vec3 there = textureLod(mirrorTex, uv, 0.0).xyz;
    if (there.z > 0.002) c = mix(c, Light(uv + there.xy / there.z) * 0.9, there.z);
  }
  // Preserve detail in daylight. Bright water already contains reflected sunlight.
  float film = smoothstep(1.0, 1.8, v[2].z);
  float highlights = smoothstep(0.12, 0.80, dot(c, vec3(0.2126, 0.7152, 0.0722)));
  float protect = film * highlights;
  const float kBend = 0.8;  // the picture's light opened up and, at the end, closed again by the inverse: alone, no change
  c = c / (1.0 - kBend * min(c, 0.999));
  if (v[2].y > 0.0) {
    float gain = pow(clamp(0.13 / exp2(textureLod(meterTex, vec2(0.5), 0.0).r), 0.5, 2.2), 0.35 * v[2].y);
    c *= mix(gain, min(gain, 1.0), protect);
  }
  vec3 exposed = c;
  c += textureLod(bloomTex, uv, 0.0).rgb * v[2].x;
  if (v[11].x > 0.0 && open) c += textureLod(litTex, uv, 0.0).rgb;
  if (v[4].x > 0.0) { vec2 o = v[0].zw * 3.0; c += (textureLod(shaftTex, uv + o, 0.0).rgb + textureLod(shaftTex, uv - o, 0.0).rgb + textureLod(shaftTex, uv + vec2(o.x, -o.y), 0.0).rgb + textureLod(shaftTex, uv + vec2(-o.x, o.y), 0.0).rgb) * 0.25; }
  if (film > 0.0) c = mix(c, exposed, film * (0.50 + 0.45 * highlights));
  const vec3 kSeen = vec3(0.2126, 0.7152, 0.0722);
  float y = max(dot(c, kSeen), 1e-4);
  c = c / (1.0 + kBend * c);
  if (v[2].z > 0.0) {  // contrast around the middle grey, of the light alone: the three by the same amount, so the colours stay the game's
    float contrast = 0.10 * v[2].z * (1.0 - film * smoothstep(0.18, 1.1, y));
    float after = y * pow(y / 0.18, contrast);
    c *= after / (1.0 + kBend * after) * (1.0 + kBend * y) / y;
    c /= max(max(c.r, c.g), max(c.b, 1.0));
  }
  if (v[2].w > 0.0) {
    y = dot(c, kSeen);
    c = max(mix(vec3(y), c, 1.0 + v[2].w), 0.0) * mix(vec3(0.97, 1.0, 1.05), vec3(1.03, 1.0, 0.96), smoothstep(0.02, 0.5, y));  // cool shadows, warm light
  }
  if (v[3].x > 0.0) c *= mix(1.0, smoothstep(1.15, 0.25, length(off * vec2(1.25, 1.0))), v[3].x);
  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
  if (v[3].y > 0.0) {
    float n = fract(sin(dot(floor(gl_FragCoord.xy) + v[3].w, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    c += n * v[3].y * (1.0 - 0.6 * dot(c, vec3(0.333)));
  }
  outColor = vec4(c, 1.0);
}
)";

  struct Pass { RefCntAutoPtr<IPipelineState> pso; RefCntAutoPtr<IShaderResourceBinding> srb; };
  struct Input { const char* name; ITextureView* view; };
  std::map<std::tuple<const char*, TEXTURE_FORMAT, uint32_t>, Pass> passes;
  RefCntAutoPtr<IBuffer> constants;
  TradeViews color_own;  // of `color`, which is traded with the surface it is the picture of
  RefCntAutoPtr<ITexture> occlusion, soft, dark, mirror[2], lamps, color, sky, shafts, lit[2], slow[2], behind[2], meter[2];
  static constexpr int kLevels = 6;
  RefCntAutoPtr<ITexture> down[kLevels], up[kLevels];
  int meter_now = 0, lit_now = 0, mirror_now = 0;
  bool metered = false, lit_before = false, mirror_before = false;
  // This frame's: the game's distance picture, and the first perspective matrix of the scene (column form).
  RefCntAutoPtr<ITexture> linear, solid, away, away_check;
  bool solid_now = false;  // the scene's own depth, kept this frame before the game clears it
  bool away_now = false;   // `away` was made from it, this frame
  bool viewed = false;     // EffectSeeView ran, this frame
  ITexture* water = nullptr;  // the map of the water, once taken this frame

  Pass* Get(const char* source, TEXTURE_FORMAT format, uint32_t samples) {
    Pass& pass = passes[{source, format, samples}];
    if (pass.srb) return &pass;
    if (!constants) {
      BufferDesc desc;
      desc.Name = "effect constants"; desc.Size = 256; desc.Usage = USAGE_DYNAMIC; desc.BindFlags = BIND_UNIFORM_BUFFER; desc.CPUAccessFlags = CPU_ACCESS_WRITE;
      g_device->device()->CreateBuffer(desc, nullptr, &constants);
    }
    auto vs = PhotoEffect::Shader(SHADER_TYPE_VERTEX, PhotoEffect::kVertex, "effect vertex");
    auto ps = PhotoEffect::Shader(SHADER_TYPE_PIXEL, std::string(kHead) + source, "effect pixel");
    if (!vs || !ps || !constants) return nullptr;
    GraphicsPipelineStateCreateInfo info;
    info.PSODesc.Name = "effect";
    info.PSODesc.PipelineType = PIPELINE_TYPE_GRAPHICS;
    info.pVS = vs; info.pPS = ps;
    auto& g = info.GraphicsPipeline;
    g.NumRenderTargets = 1; g.RTVFormats[0] = format; g.SmplDesc.Count = uint8_t(samples); g.PrimitiveTopology = PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    g.RasterizerDesc.CullMode = CULL_MODE_NONE; g.DepthStencilDesc.DepthEnable = false;
    auto& layout = info.PSODesc.ResourceLayout;
    layout.DefaultVariableType = SHADER_RESOURCE_VARIABLE_TYPE_DYNAMIC;
    SamplerDesc linear_sampler;
    linear_sampler.AddressU = linear_sampler.AddressV = linear_sampler.AddressW = TEXTURE_ADDRESS_CLAMP;
    SamplerDesc nearest = linear_sampler;
    nearest.MinFilter = nearest.MagFilter = nearest.MipFilter = FILTER_TYPE_POINT;
    std::vector<ImmutableSamplerDesc> samplers;
    for (const char* name : {"colorTex", "bloomTex", "baseTex", "meterTex", "shaftTex", "depthTex", "lampTex", "aroundTex", "darkTex", "mirrorTex", "litTex", "waterTex", "solidTex", "awayTex"}) {
      if (std::strstr(source, name)) samplers.push_back({SHADER_TYPE_PIXEL, name, !std::strcmp(name, "depthTex") || !std::strcmp(name, "waterTex") || !std::strcmp(name, "solidTex") || !std::strcmp(name, "awayTex") ? nearest : linear_sampler});
    }
    layout.ImmutableSamplers = samplers.data();
    layout.NumImmutableSamplers = uint32_t(samplers.size());
    g_device->device()->CreateGraphicsPipelineState(info, &pass.pso);
    if (!pass.pso) { REXLOG_ERROR("[nxr-fx] no pipeline"); return nullptr; }
    pass.pso->CreateShaderResourceBinding(&pass.srb, true);
    return pass.srb ? &pass : nullptr;
  }
  // `values` after v0, which is the target's size.
  bool Run(const char* source, ITextureView* target, std::initializer_list<Input> inputs, std::initializer_list<float> values) {
    const auto& desc = target->GetTexture()->GetDesc();
    Pass* pass = Get(source, target->GetDesc().Format, desc.SampleCount);
    if (!pass) return false;
    auto* context = g_device->context();
    float all[64] = {float(desc.Width), float(desc.Height), 1.0f / desc.Width, 1.0f / desc.Height};
    std::copy(values.begin(), values.end(), all + 4);
    void* data = nullptr;
    context->MapBuffer(constants, MAP_WRITE, MAP_FLAG_DISCARD, data);
    std::memcpy(data, all, sizeof(all));
    context->UnmapBuffer(constants, MAP_WRITE);
    const auto set = [&](const char* name, IDeviceObject* object) { if (auto* it = pass->srb->GetVariableByName(SHADER_TYPE_PIXEL, name)) it->Set(object); };
    set("Fx", constants);
    for (const Input& input : inputs) set(input.name, input.view);
    context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
    gpu_passes::Pass(context, "effect", target);
    context->SetRenderTargets(1, &target, nullptr, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    const Rect whole{0, 0, int32_t(desc.Width), int32_t(desc.Height)};
    context->SetScissorRects(1, &whole, 0, 0);
    context->SetPipelineState(pass->pso);
    context->CommitShaderResources(pass->srb, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    DrawAttribs draw;
    draw.NumVertices = 3;
    context->Draw(draw);
    context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
    return true;
  }
  static ITextureView* In(ITexture* t) { return t->GetDefaultView(TEXTURE_VIEW_SHADER_RESOURCE); }
  static ITextureView* Out(ITexture* t) { return t->GetDefaultView(TEXTURE_VIEW_RENDER_TARGET); }
};
Effects g_effects;

// The camera of the 3D scene in the world, and what the last picture's saw.
struct EffectView {
  bool known = false, moved = false;
  std::array<float, 3> sun{}, eye{}, ahead{}, across{}, up{};
  std::array<float, 12> last{};  // a place as seen from the eye -> x, y, w of the last picture
  std::array<float, 12> blur{};  // the same of a picture some way back, and how long ago: 0 when there is none
  float blur_seconds = 0;
  Mat4d matrix{};
  std::chrono::steady_clock::time_point time;
  float seconds = 0;
};
EffectView g_effect_view;
void EffectSeeView() {
  EffectView now;
  std::array<float, 8> view;
  Mat4d& m = now.matrix;
  const bool one = g_draw->TakeSceneView(view, m);
  now.time = std::chrono::steady_clock::now();
  if (one) {
    const EffectView& before = g_effect_view;
    const auto at = [&](const Mat4d& a, int r) { return a[r * 4] * view[4] + a[r * 4 + 1] * view[5] + a[r * 4 + 2] * view[6] + a[r * 4 + 3]; };
    const auto size = [&](int r) { return std::sqrt(m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]); };
    const double w = size(3), x = size(0), y = size(1);
    now.known = w > 0 && x > 0 && y > 0;
    for (int i = 0; i < 3; ++i) {
      now.sun[i] = -view[i]; now.eye[i] = view[4 + i];
      now.ahead[i] = float(m[12 + i] / w); now.across[i] = float(m[i] / x * (w / x)); now.up[i] = float(m[4 + i] / y * (w / y));
    }
    if (static int told = 0; told < 1) {
      ++told;
      REXLOG_INFO("[nxr-fx] the camera: {} ({:.3f} {:.3f} {:.3f} of {:.3f}), eye {:.1f} {:.1f} {:.1f}, sun {:.2f} {:.2f} {:.2f}", "found",
                  at(m, 0), at(m, 1), at(m, 3), w, view[4], view[5], view[6], now.sun[0], now.sun[1], now.sun[2]);
    }
    now.seconds = std::chrono::duration<float>(now.time - before.time).count();
    double went = 0;
    for (int i = 0; i < 3; ++i) went += (now.eye[i] - before.eye[i]) * (now.eye[i] - before.eye[i]);
    now.moved = now.known && before.known && went < 100 && now.seconds < 0.2f && now.seconds > 0.0005f;
    const auto to = [&](std::array<float, 12>& way, const Mat4d& from) {
      for (int k = 0, r = 0; k < 3; ++k, r = k == 2 ? 3 : k) {
        for (int i = 0; i < 3; ++i) way[k * 4 + i] = float(from[r * 4 + i]);
        way[k * 4 + 3] = float(at(from, r));
      }
    };
    to(now.last, before.matrix);
    // The camera of the game does not go the same way in every picture: from one to the next, the blur of what moves came and went, and
    // the scenery of the menus flickered as the camera turned. Over 25 ms or more it is even.
    struct Kept { std::chrono::steady_clock::time_point time; Mat4d matrix; };
    static std::array<Kept, 32> kept;
    static uint32_t count = 0;
    if (!now.moved) count = 0;
    for (uint32_t back = 1; now.moved && back <= std::min<uint32_t>(count, uint32_t(kept.size())); ++back) {
      const Kept& old = kept[(count - back) % kept.size()];
      now.blur_seconds = std::chrono::duration<float>(now.time - old.time).count();
      if (now.blur_seconds < 0.025f && back < std::min<uint32_t>(count, uint32_t(kept.size()))) continue;
      to(now.blur, old.matrix);
      break;
    }
    kept[count++ % kept.size()] = {now.time, m};
  }
  // Diagnostic (native_x_renderer_fx_mirror_log): each time the water's camera is lost or found again.
  if (REXCVAR_GET(native_x_renderer_fx_mirror_log)) {
    if (static int last = -1; last != int(now.known) * 2 + int(now.moved)) {
      last = int(now.known) * 2 + int(now.moved);
      REXLOG_INFO("[nxr-mirror] camera {} moved {}; eye {:.1f} {:.1f} {:.1f}, before {:.1f} {:.1f} {:.1f}", now.known, now.moved, now.eye[0], now.eye[1], now.eye[2],
                  g_effect_view.eye[0], g_effect_view.eye[1], g_effect_view.eye[2]);
    }
  }
  g_effect_view = now;
}

// The clock of our waves. All of them come back to their start together, after 2 pi / 0.3 seconds: starting again there shows nothing.
// It counted pictures: at 120 a second the water ran twice as fast as at 60.
float WaveSeconds() {
  static double seconds = 0;
  static uint64_t frame = 0;
  if (std::exchange(frame, g_frames_presented) != g_frames_presented && g_effect_view.seconds > 0) seconds = std::fmod(seconds + std::min(g_effect_view.seconds, 0.05f), 20.943951023931955);
  return float(seconds);
}

struct EffectCamera { float across = 0.9f, down = 0.5f, near_plane = 1, far_plane = 600; };
EffectCamera CameraNow() {
  EffectCamera camera;
  Mat4d m;
  if (!g_draw->TakeCamera(m)) return camera;
  const auto row = [&](int r) { return std::sqrt(m[r * 4] * m[r * 4] + m[r * 4 + 1] * m[r * 4 + 1] + m[r * 4 + 2] * m[r * 4 + 2]); };
  const double w = row(3), a = (m[8] * m[12] + m[9] * m[13] + m[10] * m[14]) / (w * w), b = m[11] - a * m[15];
  camera.across = float(w / row(0));
  camera.down = float(w / row(1));
  if (std::abs(a) > 1e-9 && std::abs(1 - a) > 1e-9 && -b / a > 0 && b / (1 - a) > -b / a) { camera.near_plane = float(-b / a / 1.0); camera.far_plane = float(b / (1 - a)); }
  return camera;
}

// The game's occlusion pass: ours in its place. False: the game's own.
bool EffectOcclusion(HostTarget* target) {
  const int level = std::clamp(REXCVAR_GET(native_x_renderer_fx_occlusion), 0, 3);
  if (!level || !target || !g_effects.linear) return false;
  const auto& size = target->texture->GetDesc();
  // Half the size at every level: at full size it was the dearest effect of the Ally (1.5 ms of 10.4 at 1280x720), and the
  // blur puts it back along the edges of the full distance picture.
  const uint32_t w = (size.Width + 1) / 2, h = (size.Height + 1) / 2;
  if (!g_photo_effect.Fit(g_effects.occlusion, w, h, TEX_FORMAT_RG16_FLOAT, "occlusion")) return false;
  const EffectCamera camera = CameraNow();
  auto* depth = Effects::In(g_effects.linear);
  const float slices = level == 1 ? 2.0f : 3.0f, steps = level == 1 ? 4.0f : level == 2 ? 6.0f : 8.0f;
  static const std::string light[] = {std::string("#define SLICES 2\n#define STEPS 4\n") + Effects::kOcclusionLight, std::string("#define SLICES 3\n#define STEPS 6\n") + Effects::kOcclusionLight,
                                      std::string("#define SLICES 3\n#define STEPS 8\n") + Effects::kOcclusionLight};
  const bool lighter = REXCVAR_GET(native_x_renderer_fx_lighter);
  const bool ok = g_effects.Run(lighter ? light[level - 1].c_str() : Effects::kOcclusion, Effects::Out(g_effects.occlusion), {{"depthTex", depth}},
                                {camera.across, camera.down, camera.far_plane, 2.2f, slices, steps, 1.6f, 0}) &&
                  g_photo_effect.Fit(g_effects.soft, w, h, TEX_FORMAT_RG16_FLOAT, "occlusion") &&
                  g_effects.Run(lighter ? Effects::kOcclusionSoftLight : Effects::kOcclusionSoft, Effects::Out(g_effects.soft), {{"colorTex", Effects::In(g_effects.occlusion)}}, {1.0f / w, 1.0f / h, 0, 0}) &&
                  g_effects.Run(Effects::kOcclusionBlur, target->view, {{"colorTex", Effects::In(g_effects.soft)}, {"depthTex", depth}},
                                {1.0f / w, 1.0f / h, 0, 0});
  target->written = ++g_target_writes;
  target->changed = g_target_writes;
  g_draw->TargetsChanged();
  return ok;
}

// The depth of a point is a + b / its distance.
std::array<float, 2> ToMetres(const EffectView& view) {
  const auto& m = view.matrix;
  const double a = (m[8] * m[12] + m[9] * m[13] + m[10] * m[14]) / (m[12] * m[12] + m[13] * m[13] + m[14] * m[14]);
  return {float(a), float(m[11] - a * m[15])};
}

// The finished 3D scene, on the screen's surface, before the HUD.
void EffectScene(HostTarget* target) {
  const int bloom = std::clamp(REXCVAR_GET(native_x_renderer_fx_bloom), 0, 3);
  const int tone = std::clamp(REXCVAR_GET(native_x_renderer_fx_tone), 0, 2);
  const bool exposure = REXCVAR_GET(native_x_renderer_fx_exposure);
  const float vignette = REXCVAR_GET(native_x_renderer_fx_vignette) / 100.0f, grain = REXCVAR_GET(native_x_renderer_fx_grain) / 100.0f;
  const float aberration = REXCVAR_GET(native_x_renderer_fx_aberration) / 100.0f;
  const int shafts = std::clamp(REXCVAR_GET(native_x_renderer_fx_shafts), 0, 100), motion = std::clamp(REXCVAR_GET(native_x_renderer_fx_motion), 0, 100);
  const bool colors = REXCVAR_GET(native_x_renderer_fx_colors);
  const bool mirror = REXCVAR_GET(native_x_renderer_fx_water) > 1, lamps = bloom && mirror;
  g_draw->SetWaterMap(mirror || motion);  // from the next draw on
  if (ITexture* map = g_draw->TakeWaterMap()) g_effects.water = map;
  ITexture* water = g_effects.water;
  if (!exposure) g_effects.metered = false;
  if ((shafts || motion || mirror) && !g_effects.viewed) EffectSeeView();
  const EffectView& view = g_effect_view;
  const bool seen = view.known && g_effects.linear;
  if (!seen || !(g_effects.solid_now || g_effects.away_now)) water = nullptr;
  // Why the reflections went out, each time they do: the first ones of a run.
  if (static bool was = false; mirror && was != (water != nullptr)) {
    was = water != nullptr;
    static uint32_t told = 0;
    if (++told <= 400) {
      REXLOG_INFO("[nxr-mirror] frame {}: reflections {}: water map {} camera {} moved {} distance {} depth {} away {}, other cameras' water {}, eye {:.1f} {:.1f} {:.1f}", g_frames_presented,
                  was ? "on" : "out", g_effects.water != nullptr, view.known, view.moved, g_effects.linear != nullptr, g_effects.solid_now, g_effects.away_now, g_draw->scene_views_other_, view.eye[0], view.eye[1], view.eye[2]);
    }
  }
  // The sun on the picture; it fades as it leaves it.
  float sun_x = 0, sun_y = 0, light = 0;
  if (shafts && seen) {
    const auto& m = view.matrix;
    const auto to = [&](int r) { return m[r * 4] * view.sun[0] + m[r * 4 + 1] * view.sun[1] + m[r * 4 + 2] * view.sun[2]; };
    if (const double w = to(3); w > 0.05 * std::hypot(m[12], m[13], m[14])) {
      sun_x = float(to(0) / w * 0.5 + 0.5); sun_y = float(0.5 - to(1) / w * 0.5);
      light = std::clamp(1.8f - 1.6f * std::max(std::abs(sun_x - 0.5f), std::abs(sun_y - 0.5f)), 0.0f, 1.0f) * shafts * 0.012f;
    }
  }
  const float move = motion && seen && view.moved && view.blur_seconds > 0 ? motion / 100.0f * std::min(0.6f / 60.0f / view.blur_seconds, 1.5f) : 0;
  if (!bloom && !tone && !colors && !exposure && vignette <= 0 && grain <= 0 && aberration <= 0 && light <= 0 && move <= 0 && !(mirror && water)) return;
  if (!target || !target->srv || target->samples > 1) return;
  auto& fx = g_effects;
  const auto desc = target->texture->GetDesc();
  if (!g_photo_effect.Fit(fx.color, desc.Width, desc.Height, desc.Format, "effect color")) return;
  auto* context = g_device->context();
  context->SetRenderTargets(0, nullptr, nullptr, RESOURCE_STATE_TRANSITION_MODE_NONE);
  // The surface is written whole below: its picture is taken, not copied.
  if (fx.color_own.target && fx.color_own.target->GetTexture() != fx.color) fx.color_own = {};
  if (target->own && !fx.color_own) fx.color_own = MakeTradeViews(fx.color);
  const bool taken = target->own && fx.color_own;
  const auto trade = [&] {
    std::swap(target->texture, fx.color);
    std::swap(target->own, fx.color_own);
    target->view = target->own.target;
    target->srv = target->own.srv;
  };
  if (taken) {
    trade();
  } else {
    CopyTextureAttribs copy{target->texture, RESOURCE_STATE_TRANSITION_MODE_TRANSITION, fx.color, RESOURCE_STATE_TRANSITION_MODE_TRANSITION};
    context->CopyTexture(copy);
  }
  auto* color = taken ? fx.color_own.srv.RawPtr() : Effects::In(fx.color);
  ITextureView* spilled = color;
  bool ok = true;
  int levels = 1;
  if (bloom) {
    // The same reach at any resolution: as many halvings as leave about 17 lines.
    while (levels < Effects::kLevels && (desc.Height >> (levels + 1)) > 16) ++levels;
    for (int i = 0; i < levels && ok; ++i) {
      ok = g_photo_effect.Fit(fx.down[i], std::max(1u, desc.Width >> (i + 1)), std::max(1u, desc.Height >> (i + 1)), TEX_FORMAT_R11G11B10_FLOAT, "bloom") &&
           (i + 1 == levels || g_photo_effect.Fit(fx.up[i], fx.down[i]->GetDesc().Width, fx.down[i]->GetDesc().Height, TEX_FORMAT_R11G11B10_FLOAT, "bloom"));
      if (!ok) break;
      const auto& from = i ? fx.down[i - 1]->GetDesc() : fx.color->GetDesc();
      ok = i ? fx.Run(Effects::kDown, Effects::Out(fx.down[i]), {{"colorTex", Effects::In(fx.down[i - 1])}}, {1.0f / from.Width, 1.0f / from.Height, 0, 0})
             : fx.Run(Effects::kBright, Effects::Out(fx.down[0]), {{"colorTex", color}}, {1.0f / from.Width, 1.0f / from.Height, 0, 0, 0.62f, 0.25f, 0, 0});
    }
    ITexture* below = fx.down[levels - 1];
    for (int i = levels - 2; i >= 0 && ok; --i) {
      const auto& from = below->GetDesc();
      ok = fx.Run(Effects::kUp, Effects::Out(fx.up[i]), {{"colorTex", Effects::In(below)}, {"baseTex", Effects::In(fx.down[i])}},
                  {1.0f / from.Width, 1.0f / from.Height, 0, 0, 0.85f, 0, 0, 0});
      below = fx.up[i];
    }
    spilled = Effects::In(below);
  }
  const auto follow = [&](float seconds) { return fx.lit_before && view.moved ? 1.0f - std::exp(-view.seconds / seconds) : 1.0f; };
  const auto slowly = [&](RefCntAutoPtr<ITexture> (&kept)[2], ITexture* now) {
    for (auto& k : kept) if (!g_photo_effect.Fit(k, now->GetDesc().Width, now->GetDesc().Height, TEX_FORMAT_RGBA16_FLOAT, "lamps")) return false;
    const auto &a = view.ahead, &b = view.across, &c = view.up; const auto& l = view.last;
    return fx.Run(Effects::kSlow, Effects::Out(kept[1 - fx.lit_now]), {{"colorTex", Effects::In(now)}, {"baseTex", Effects::In(kept[fx.lit_now])}},
                  {a[0], a[1], a[2], 0, b[0], b[1], b[2], 0, c[0], c[1], c[2], 0, l[0], l[1], l[2], 0, l[4], l[5], l[6], 0, l[8], l[9], l[10], 0,
                   follow(0.15f), 0, 0, 0});
  };
  const bool lit = lamps && water && levels > 2 && ok && g_photo_effect.Fit(fx.lit[0], 32, 18, TEX_FORMAT_R16_FLOAT, "lit parts") &&
                   g_photo_effect.Fit(fx.lit[1], 32, 18, TEX_FORMAT_R16_FLOAT, "lit parts") &&
                   slowly(fx.slow, fx.down[2]) && slowly(fx.behind, fx.down[levels - 1]) &&
                   fx.Run(Effects::kLit, Effects::Out(fx.lit[1 - fx.lit_now]), {{"colorTex", color}, {"baseTex", Effects::In(fx.lit[fx.lit_now])}},
                          {0, 0, 0, 0, follow(0.5f), 0, 0, 0}) &&
                   g_photo_effect.Fit(fx.dark, 128, 72, TEX_FORMAT_R16_FLOAT, "lit parts") &&
                   fx.Run(Effects::kDark, Effects::Out(fx.dark), {{"colorTex", Effects::In(fx.lit[1 - fx.lit_now])}}, {});
  if (lit) fx.lit_now = 1 - fx.lit_now;
  fx.lit_before = lit;
  if (exposure && ok) {
    for (auto& m : fx.meter) ok = ok && g_photo_effect.Fit(m, 1, 1, TEX_FORMAT_R16_FLOAT, "exposure");
    if (ok) {
      ok = fx.Run(Effects::kMeter, Effects::Out(fx.meter[1 - fx.meter_now]), {{"colorTex", color}, {"baseTex", Effects::In(fx.meter[fx.meter_now])}},
                  {0, 0, 0, 0, fx.metered ? 0.03f : 1.0f, 0, 0, 0});
      fx.meter_now = 1 - fx.meter_now;
      fx.metered = true;
    }
  }
  if (light > 0 && ok) {
    ok = g_photo_effect.Fit(fx.shafts, std::max(1u, desc.Width / 3), std::max(1u, desc.Height / 3), TEX_FORMAT_R11G11B10_FLOAT, "sun shafts") &&
         g_photo_effect.Fit(fx.sky, std::max(1u, desc.Width / 3), std::max(1u, desc.Height / 3), TEX_FORMAT_R11G11B10_FLOAT, "sun sky") &&
         fx.Run(Effects::kSky, Effects::Out(fx.sky), {{"colorTex", color}, {"depthTex", Effects::In(fx.linear)}},
                {sun_x, sun_y, light, 0, view.ahead[0], view.ahead[1], view.ahead[2], 0, view.across[0], view.across[1], view.across[2], 0,
                 view.up[0], view.up[1], view.up[2], 0}) &&
         fx.Run(Effects::kShafts, Effects::Out(fx.shafts), {{"colorTex", Effects::In(fx.sky)}},
                {sun_x, sun_y, light, 0, view.ahead[0], view.ahead[1], view.ahead[2], 0, view.across[0], view.across[1], view.across[2], 0,
                 view.up[0], view.up[1], view.up[2], 0});
  }
  if (static int was = -1, told = 0; REXCVAR_GET(native_x_renderer_fx_log)) {
    const int now = (view.known ? 1 : 0) | (g_effects.linear ? 2 : 0) | (g_effects.solid_now ? 4 : 0) | (water ? 8 : 0) | (lit ? 16 : 0) | (light > 0 ? 32 : 0) | (view.moved ? 64 : 0);
    if (now != was && ++told < 2000) REXLOG_INFO("[nxr-fx] frame {}: view {} distance {} depth {} water {} lamps {} sun {} moved {}", g_frames_presented, now & 1, now >> 1 & 1, now >> 2 & 1, now >> 3 & 1, now >> 4 & 1, now >> 5 & 1, now >> 6 & 1);
    was = now;
  }
  if (water && ok && (!fx.away_now || fx.solid_now)) {
    auto& away = fx.away_now ? fx.away_check : fx.away;
    const auto to_metres = ToMetres(view);
    ok = g_photo_effect.Fit(away, fx.solid->GetDesc().Width, fx.solid->GetDesc().Height, TEX_FORMAT_R32_FLOAT, "distance") &&
         fx.Run(Effects::kAway, Effects::Out(away), {{"waterTex", Effects::In(water)}, {"solidTex", Effects::In(fx.solid)}}, {to_metres[0], to_metres[1], 0, 0});
    if (ok && fx.away_now) CheckSame(ReadTexels(away), ReadTexels(fx.away), "distance", REXCVAR_GET(native_x_renderer_once_check) == 2);
  }
  if (ok) {
    static constexpr float kStrength[4] = {0, 0.10f, 0.18f, 0.30f};
    static const std::string kMirror = std::string(Effects::kPlaces) + Effects::kMirror, kLamps = std::string(Effects::kPlaces) + Effects::kLamps,
                             kFinal = std::string(Effects::kPlaces) + Effects::kFinal;
    const auto run = [&](const std::string& source, ITextureView* out, std::initializer_list<Effects::Input> inputs) {
      const auto& last = &source == &kFinal ? view.blur : view.last;
      return fx.Run(source.c_str(), out, inputs,
           {0, 0, 0, 0, kStrength[bloom], exposure ? 1.0f : 0.0f, tone == 2 ? 1.8f : float(tone), colors ? 0.16f : 0.0f,
            vignette, grain * 0.12f, aberration * 0.03f, float(g_frames_presented % 1000),
            light, move, 600.0f, !water ? 0.0f : mirror ? 0.85f : 0.0001f,
            view.ahead[0], view.ahead[1], view.ahead[2], 0, view.across[0], view.across[1], view.across[2], 0,
            view.up[0], view.up[1], view.up[2], 0, last[0], last[1], last[2], last[3], last[4], last[5], last[6],
            last[7], last[8], last[9], last[10], last[11],
            lit ? 34.0f : 0.0f, WaveSeconds(), 0, 0, view.eye[0], view.eye[1], view.eye[2], 0,
            fx.mirror_before && view.moved ? 1.0f - std::exp(-view.seconds / 0.10f) : 1.0f, REXCVAR_GET(native_x_renderer_fx_mirror_show) ? 1.0f : 0.0f,
            REXCVAR_GET(native_x_renderer_fx_mirror_steady) ? 1.0f : 0.0f, 0});
    };
    const uint32_t w = (desc.Width + 1) / 2, h = (desc.Height + 1) / 2;
    if (water && mirror) {
      for (auto& m : fx.mirror) {
        ITexture* old = m;
        ok = ok && g_photo_effect.Fit(m, w, h, TEX_FORMAT_RGBA16_FLOAT, "water mirror");
        if (m != old) fx.mirror_before = false;
      }
      ok = ok && run(kMirror, Effects::Out(fx.mirror[1 - fx.mirror_now]), {{"awayTex", Effects::In(fx.away)}, {"baseTex", Effects::In(fx.mirror[fx.mirror_now])}});
      if (ok) fx.mirror_now = 1 - fx.mirror_now;
    }
    fx.mirror_before = water && mirror && ok;
    if (lit && ok) {
      ok = g_photo_effect.Fit(fx.lamps, w, h, TEX_FORMAT_R11G11B10_FLOAT, "water lamps") &&
           run(kLamps, Effects::Out(fx.lamps), {{"awayTex", Effects::In(fx.away)}, {"lampTex", Effects::In(fx.slow[fx.lit_now])},
                                                {"aroundTex", Effects::In(fx.behind[fx.lit_now])}, {"darkTex", Effects::In(fx.dark)}});
    }
    ok = ok && run(kFinal, target->view, {{"colorTex", color}, {"bloomTex", spilled}, {"meterTex", exposure ? Effects::In(fx.meter[fx.meter_now]) : color},
            {"shaftTex", light > 0 ? Effects::In(fx.shafts) : color}, {"awayTex", water ? Effects::In(fx.away) : seen ? Effects::In(fx.linear) : color},
            {"mirrorTex", water && mirror ? Effects::In(fx.mirror[fx.mirror_now]) : color}, {"litTex", lit ? Effects::In(fx.lamps) : color}});
  }
  if (!ok && taken) trade();
  target->written = ++g_target_writes;
  target->changed = g_target_writes;
  g_draw->TargetsChanged();
}
void EffectLinear(ITexture* picture) { g_effects.linear = picture; }
// The depth of the finished scene, before the game's resolve clears it.
void EffectDepth() {
  if ((REXCVAR_GET(native_x_renderer_fx_water) < 2 && REXCVAR_GET(native_x_renderer_fx_motion) <= 0) || !g_photo_depth || !g_photo_depth->srv) return;
  static const std::string kNearest[4] = {Effects::Nearest(1), Effects::Nearest(2), Effects::Nearest(4), Effects::Nearest(8)};
  const uint32_t samples = std::max(1u, g_photo_depth->samples);
  auto& fx = g_effects;
  const int check = REXCVAR_GET(native_x_renderer_once_check);
  if (REXCVAR_GET(native_x_renderer_fx_distance_once) && !g_split_current) {
    // No water yet: it may come after this depth, and its camera is looked for again then (EffectScene).
    if (!fx.viewed && g_draw->SceneViewSeen()) EffectSeeView(), fx.viewed = true;
    if (ITexture* map = g_draw->TakeWaterMap()) fx.water = map;
    if (fx.viewed && (!fx.water || !g_effect_view.known || !fx.linear)) return;  // nothing asks for it
    static const std::string kOnce[4] = {Effects::AwayOnce(1), Effects::AwayOnce(2), Effects::AwayOnce(4), Effects::AwayOnce(8)};
    const auto to_metres = ToMetres(g_effect_view);
    fx.away_now = fx.viewed && g_photo_effect.Fit(fx.away, g_photo_depth->width, g_photo_depth->height, TEX_FORMAT_R32_FLOAT, "distance") &&
                  fx.Run(kOnce[std::countr_zero(samples)].c_str(), Effects::Out(fx.away), {{"waterTex", Effects::In(fx.water)}, {"depthTex", g_photo_depth->srv}},
                         {to_metres[0], to_metres[1], 0, 0});
    g_draw->TargetsChanged();
    if (fx.away_now && !(check > 0 && g_frames_presented % 60 == 0)) return;
  }
  if (!g_photo_effect.Fit(g_effects.solid, g_photo_depth->width, g_photo_depth->height, TEX_FORMAT_R32_FLOAT, "scene depth")) return;
  g_effects.solid_now = g_effects.Run(kNearest[std::countr_zero(samples)].c_str(), Effects::Out(g_effects.solid), {{"depthTex", g_photo_depth->srv}}, {});
  g_draw->TargetsChanged();
}
// Between two frames.
void EffectConstants() {
  if (g_draw) {
    static const auto start = std::chrono::steady_clock::now();
    static float seconds = 0;
    if (!g_photo.on) seconds = float(std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), 3600.0));
    g_draw->SetEffectConstants({float(REXCVAR_GET(native_x_renderer_fx_shadows)), float(REXCVAR_GET(native_x_renderer_fx_water)),
                                float(REXCVAR_GET(native_x_renderer_fx_materials)), seconds, REXCVAR_GET(native_x_renderer_fx_fog) / 100.0f,
                                REXCVAR_GET(native_x_renderer_fx_caustics) / 100.0f, REXCVAR_GET(native_x_renderer_fx_shore) / 100.0f, 0});
  }
}
void EffectFrame() {
  EffectConstants();
  g_effects.linear.Release();
  g_effects.solid_now = g_effects.away_now = g_effects.viewed = false;
  g_effects.water = nullptr;
  if (g_draw && REXCVAR_GET(native_x_renderer_fx_occlusion)) {
    g_draw->SeekCamera(g_profile->scene_width ? g_profile->scene_width : g_profile->output_width,
                       g_profile->scene_height ? g_profile->scene_height : g_profile->output_height);
  }
}
