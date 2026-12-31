#pragma once
// Enhanced Graphics, in the game's own shaders (docs/ENHANCED-GRAPHICS-ROTEIRO.md). The game carries the text of its shaders and
// their compiler: it compiles the water's in every race. Reworked gives that compiler the same text with our functions in it, and
// has it compile the materials of the models too, from the text in the player's own Base.apf; nothing of that text is in here
// beyond the few words that say where a change goes. What is on, and how much, comes in two constants the renderer fills in each
// frame (native_x_renderer_fx_*, c224 and c225, which no shader of the game uses): with them at 0 every picture is the game's.
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/xthread.h>

#include <atomic>
#include <bit>
#include <chrono>
#include <thread>
#if !defined(_WIN32)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

#include "ht_mode.h"
#include "ht_pack.h"

REXCVAR_DEFINE_BOOL(ht_fx_shaders, true, "Graphics", "Reworked: the game's shaders with the functions of Enhanced Graphics in them");
REXCVAR_DEFINE_BOOL(ht_fx_ahead, true, "Graphics", "Reworked: the shaders of Enhanced Graphics are made in the menus, before a track needs them");

#include "ht_fx_options.h"
namespace ht::fx {
#include "ht_fx_materials.inc"

// Before the first struct of every changed shader. gHtFx0: shadows, water, materials (levels), seconds. gHtFx1: fog, caustics, wet shore.
constexpr const char* kConstants = R"(
float4 gHtFx0 : register(c224);
float4 gHtFx1 : register(c225);
)";
constexpr const char* kFogText = R"(
float3 FxFogColor(float3 p, float3 sun)
{
	float3 way = normalize(p - gEyeWorld);
	float toward = saturate(dot(way, -gDirLightWorld));
	return gFogColor + gHtFx1.x*(pow(toward, 6)*0.45*sun*saturate(1 - gFogColor) - 0.0);
}
float FxFogAmount(float amount, float3 p)
{
	float low = saturate(1 - (p.z - gEyeWorld.z)*0.012);
	return lerp(amount, saturate(amount*lerp(0.8, 1.15, low) + 0.05*gHtFx1.x*low*saturate(distance(p, gEyeWorld)*0.004)), saturate(gHtFx1.x));
}
)";
constexpr const char* kMaterials_ = R"(
float FxSpecular(float3 n, float3 v, float along, float power)
{
	float r = pow(along, power);
	[predicate] if ( gHtFx0.z > 0.5 )
	{
		float a = 2/(4*power + 2), nh = 0.5 + 0.5*along, d = a/(nh*(a - 1) + 1);
		r = max(r, d*d)*step(0.001, along)*(1 + 1.5*pow(1 - saturate(-dot(n, v)), 5));
	}
	return r;
}
float FxFresnel(float3 n, float3 v) { return gHtFx0.z > 0.5 ? 0.75 + 0.9*pow(1 - saturate(-dot(n, v)), 4) : 1; }
// The sky above, and from below what the sun leaves on the ground and the water.
float3 FxAmbient(float3 light, float3 color, float3 n)
{
	float up = 0.5 + 0.5*n.z;
	if ( gHtFx0.z > 1.5 ) return light*lerp(float3(0.62, 0.62, 0.62), float3(1.02, 1.08, 1.18), up) + color*gDirLightFrontColor*float3(0.20, 0.19, 0.16)*(1 - up)*saturate(-gDirLightWorld.z + 0.2);
	return gHtFx0.z > 0.5 ? light*lerp(float3(0.86, 0.84, 0.80), float3(1.10, 1.13, 1.20), up) : light;
}
// The surface's own picture as its relief: light parts stand out. `rise`: how much lighter it is one pixel to the right and one
// down, read there (the difference between neighbours that ddx gives is one for four pixels: the picture came out in blocks).
float FxHeight(float3 color) { return dot(color, float3(0.35, 0.45, 0.20)); }
float3 FxRelief(float3 n, float3 p, float2 rise, float far)
{
	float3 px = ddx(p), py = ddy(p);
	[predicate] if ( gHtFx0.z > 1.5 && far < 104.2 )  // beyond it `slope` is 0
	{
		float3 a = cross(py, n), b = cross(n, px);
		float area = dot(px, a);
		float3 slope = sign(area)*(rise.x*a + rise.y*b)*0.13*saturate(1.25 - far*0.012)/max(abs(area), 1e-9);
		n = normalize(n - slope/(1 + 0.8*length(slope)));
	}
	return n;
}
float FxSun() { return gHtFx0.z > 1.5 ? 1.28 : 1; }
float FxLamp() { return gHtFx0.z > 1.5 ? 1.7 : 1; }
float FxReach() { return gHtFx0.z > 1.5 ? 1.4 : 1; }
// What passes white bends instead of being cut. The darkest places come a little under 0: that
// times itself was a white point on a dark wall (the bricks of the castle), so what is under 0 stays black.
float3 FxCurve(float3 c)
{
	float most = max(max(c.r, c.g), c.b), bent = clamp(most, 0, 0.7) + 0.3*(1 - exp(-max(most - 0.7, 0)/0.3));  // all three alike: the colour stays
	return gHtFx0.z > 1.5 ? c*(bent/max(most, 0.001)) : c;
}
// The sky on every surface seen from its edge, and a film of water over what stands beside it.
float3 FxSheen(float3 c, float3 p, float3 n, float lit, float wet)
{
	[predicate] if ( gHtFx0.z > 1.5 )
	{
		float3 v = normalize(p - gEyeWorld), r = reflect(v, n);
		float edge = pow(1 - saturate(-dot(n, v)), 5);
		float3 sky = gAmbLightColor*lerp(0.5, 1.9, saturate(0.5 + r.z)) + gDirLightFrontColor*0.16*saturate(r.z + 0.3);
		#if defined(EnvironmentMapping) || defined(EnvironmentMapping_A) || defined(EnvironmentMapping_B)
			c = lerp(c, sky*1.25, 0.05 + 0.6*edge);
			c += gDirLightSpecularColor*lit*0.8*pow(saturate(dot(r, -gDirLightWorld)), 90);
		#endif
		c = lerp(c, sky, edge*0.30 + wet*(0.07 + 0.55*edge));
		c += gDirLightSpecularColor*lit*wet*0.9*pow(saturate(dot(r, -gDirLightWorld)), 48);
	}
	return c;
}
)";
constexpr const char* kShoreText = R"(
float FxCaustic(float2 p, float t)
{
	float2 i = p; float c = 1, s;
	s = t*0.4000; i = p + float2(cos(s - i.x) + sin(s + i.y), sin(s - i.y) + cos(s + i.x)); c += 1/length(float2(p.x/sin(i.x + s), p.y/cos(i.y + s))/0.0065);
	s = t*0.6400; i = p + float2(cos(s - i.x) + sin(s + i.y), sin(s - i.y) + cos(s + i.x)); c += 1/length(float2(p.x/sin(i.x + s), p.y/cos(i.y + s))/0.0065);
	c = 1.17 - pow(c/2, 1.4);
	return saturate(pow(abs(c), 8));
}
float FxWet(float3 p, float far) { return gHtFx1.z*saturate(1.15 - (p.z - gWaterZ)*0.45)*step(gWaterZ - 0.5, p.z)*saturate(1 - far*0.004); }
float3 FxShore(float3 color, float3 p, float3 n, float light, float far)
{
	float over = p.z - gWaterZ;
	[predicate] if ( gHtFx1.z > 0 && over < 2 && over > -3 )
	{
		float wet = gHtFx1.z*saturate(1 - over*0.6)*saturate(1 - far*0.004);
		color *= 1 - 0.38*wet;
	}
	[predicate] if ( gHtFx1.y > 0 && over < 3 && far < 140 )
	{
		float2 q = fmod(abs(p.xy + p.z*0.4)*0.55, 6.2831853) - 250;
		float c = FxCaustic(q, gHtFx0.w*0.8);
		color += color*c*gHtFx1.y*(over > 0 ? 0.5*(1 - over/3)*saturate(1 - abs(n.z)) : 1.6)*(0.25 + 0.75*light)*saturate(1 - far/140);
	}
	return color;
}
)";
constexpr const char* kWaterText = R"(
float3 FxRipples(float2 uv, float far)
{
	float t = gHtFx0.w, near = saturate(1 - far*0.006);
	[predicate] if ( gHtFx0.y > 1.5 )
	{
		float2 c = float2(uv.x*0.80 - uv.y*0.60, uv.x*0.60 + uv.y*0.80), d = float2(uv.x*0.28 + uv.y*0.96, -uv.x*0.96 + uv.y*0.28);
		return (tex2D(NormalTexture, c*0.61 - t*float2(0.007, 0.011)).xyz*0.55 + tex2D(NormalTexture, c*2.3 + t*float2(0.021, 0.013)).xyz*0.42 + tex2D(NormalTexture, d*5.7 - t*float2(0.034, 0.027)).xyz*0.32*near +
		        tex2D(NormalTexture, c.yx*13.1 + t*float2(0.071, -0.052)).xyz*0.22*near*near)*float3(1, 1, 0.35);
	}
	float2 a = float2(uv.x*0.80 - uv.y*0.60, uv.x*0.60 + uv.y*0.80)*2.3 + t*float2(0.021, 0.013);
	float2 b = float2(uv.x*0.28 + uv.y*0.96, -uv.x*0.96 + uv.y*0.28)*5.7 - t*float2(0.034, 0.027);
	return (tex2D(NormalTexture, a).xyz*0.16 + tex2D(NormalTexture, b).xyz*0.12*near)*float3(1, 1, 0.5);
}
float FxGlint(float along, float power)
{
	float a = 2/(4*power + 2), nh = 0.5 + 0.5*along, d = a/(nh*(a - 1) + 1);
	return max(pow(along, power), 0.75*d*d*step(0.001, along));
}
)";

inline int Replace(std::string& text, std::string_view find, std::string_view put) {
  int n = 0;
  for (size_t at = 0; (at = text.find(find, at)) != std::string::npos; at += put.size(), ++n) text.replace(at, find.size(), put);
  return n;
}
inline bool Before(std::string& text, std::string_view mark, const std::string& what) {
  const size_t at = text.find(mark);
  if (at == std::string::npos) return false;
  text.insert(at, what);
  return true;
}

// In place of the game's filter of 2x2 texels: 4x4, the outer ones by how much of them it covers; lower, half way to the game's. Every
// texel is read: with a step of more than one, or by the corners alone, the shadow of a thin bar fell between the samples and came
// and went as the camera moved (the grates of Area 51). Half of them, as on a chessboard, say whether there is an edge to look at.
// Written out: a loop costs every shader that has one, on or off, and each line here is in each shader four times.
constexpr const char* kShadowText = R"(
	// The first map only: a point of the others is wide, and 4x4 of them wiped out thin bars far away.
	[predicate] if ( gHtFx0.x > 0.5 && fxFirst )
	{
		float e = gShadowMapTexelSize;
		float2 f = frac(vTexCoord.xy/e), g = 0.5 - f, at = vTexCoord.xy + g*e;
		// How the surface itself goes away from the light from one texel to the next: without it, slopes shade themselves.
		float area = fxU.x*fxV.y - fxU.y*fxV.x;
		float2 slope = abs(area) > 1e-12 ? clamp(float2(fxV.y*fxU.z - fxU.y*fxV.z, fxU.x*fxV.z - fxV.x*fxU.z)/area*e, -0.01, 0.01) : 0;
		float4 sx = (g.x + float4(-1, 0, 1, 2))*slope.x, sy = (g.y + float4(-1, 0, 1, 2))*slope.y;
		float4 a = vTexCoord.z + min(0, sx.xzyw + sy.xxyy) < float4(tex2Dlod(sam, float4(at + e*float2(-1, -1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(1, -1), 0, 0)).x, tex2Dlod(sam, float4(at, 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(2, 0), 0, 0)).x);
		float4 b = vTexCoord.z + min(0, sx.xzyw + sy.zzww) < float4(tex2Dlod(sam, float4(at + e*float2(-1, 1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(1, 1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(0, 2), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(2, 2), 0, 0)).x);
		float some = dot(a + b, 1);
		[predicate] if ( some < 0.5 || some > 7.5 ) return some/8;
		float4 c = vTexCoord.z + min(0, sx.ywxz + sy.xxyy) < float4(tex2Dlod(sam, float4(at + e*float2(0, -1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(2, -1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(-1, 0), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(1, 0), 0, 0)).x);
		float4 d = vTexCoord.z + min(0, sx.ywxz + sy.zzww) < float4(tex2Dlod(sam, float4(at + e*float2(0, 1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(2, 1), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(-1, 2), 0, 0)).x, tex2Dlod(sam, float4(at + e*float2(1, 2), 0, 0)).x);
		float soft = gHtFx0.x > 1.5 ? 1 : 0.6;
		float4 wx = lerp(float4(0, 1 - f.x, f.x, 0), float4(1 - f.x, 1, 1, f.x)/3, soft), wy = lerp(float4(0, 1 - f.y, f.y, 0), float4(1 - f.y, 1, 1, f.y)/3, soft);
		return dot(a, wx.xzyw*wy.xxyy) + dot(b, wx.xzyw*wy.zzww) + dot(c, wx.ywxz*wy.xxyy) + dot(d, wx.ywxz*wy.zzww);
	}
)";
// Where the game picks one of its four maps. The slope comes from the place in the world, taken before the choice: inside it, two
// neighbouring pixels can be on different maps, and the difference between them is of no surface (points that came and went on the
// walls). And a map is left before the filter reads past its edge.
inline bool ShadowMaps(std::string& text) {
  bool ok = Replace(text, "float SamplePCF(sampler2D sam, float4 vTexCoord)", "float SamplePCF(sampler2D sam, float4 vTexCoord, float3 fxU, float3 fxV, bool fxFirst)") == 1;
  ok &= Replace(text, "// 2x2 PCF Filtering", kShadowText) == 1;
  ok &= Replace(text, "if ( gShadowEnabled )", "float4 fxDx = float4(ddx(input.mPosWorld.xyz), 0), fxDy = float4(ddy(input.mPosWorld.xyz), 0);\nif ( gShadowEnabled )") == 1;
  ok &= Replace(text, "(0.5 - gShadowMapTexelSize)", "(0.5 - (gHtFx0.x > 0.5 ? 2.5 : 1)*gShadowMapTexelSize)") == 3;
  for (const std::string i : {"0", "1", "2", "3"})
    ok &= Replace(text, "SamplePCF(gShadowMap" + i + ", shadowTexCoord)", "SamplePCF(gShadowMap" + i + ", shadowTexCoord, mul(fxDx, gShadowTextureMatrices[" + i + "]).xyz, mul(fxDy, gShadowTextureMatrices[" + i + "]).xyz, " + (i == "0" ? "true" : "false") + ")") == 1;
  return ok;
}

// The water, already with all its text. Empty: not the text this was written for.
inline std::string Water(std::string text) {
  std::erase(text, '\r');
  bool ok = Before(text, "struct PS_INPUT", std::string("\n#ifdef FogEnabled\n") + kFogText + "\n#endif\n" + kWaterText) && Before(text, "float SamplePCF", kConstants);
  ok &= ShadowMaps(text);
  ok &= Replace(text, "// transform normal to world space", "if ( gHtFx0.y > 0.5 ) normal += FxRipples(normalTexCoord, vertDistance);\n") == 1;
  // Where the renderer reads them (draw.cpp, scene_view_).
  ok &= Replace(text, "gDirLightWorld;", "gDirLightWorld : register(c226);") == 1 && Replace(text, "gEyeWorld;", "gEyeWorld : register(c227);") == 1;
  // The light through the thin tops of the waves, from behind them.
  ok &= Replace(text, "// view dir\n", "\n") == 1;
  ok &= Replace(text, "float3 reflectView = reflect(viewDir, normal);",
                "float3 reflectView = reflect(viewDir, normal);\n"
                "if ( gHtFx0.y > 1.5 ) output.mColor.rgb *= min(1.0, 0.76 + 0.22*saturate(dot(normal, -gDirLightWorld)) + 0.12*(1 - saturate(normal.z)));\n"
                "if ( gHtFx0.y > 0.5 ) output.mColor.rgb += (gDiffuseColor.rgb*0.6 + float3(0.0, 0.05, 0.045))*shadowFactor*pow(saturate(dot(viewDir, -gDirLightWorld)*0.5 + 0.5), 4)*saturate(1.6 - 1.6*normal.z + 0.15);") == 1;
  // The reflection of rough water is drawn out toward the eye.
  ok &= Replace(text, "float4 reflectionColor = tex2D(ReflectionTexture, reflectionTexCoord);",
                "float4 reflectionColor = tex2D(ReflectionTexture, reflectionTexCoord);\n"
                "[predicate] if ( gHtFx0.y > 1.5 ) reflectionColor = 0.6*reflectionColor + 0.18*tex2D(ReflectionTexture, reflectionTexCoord + float2(0.0015, 0.008)) + 0.13*tex2D(ReflectionTexture, reflectionTexCoord + float2(-0.0015, 0.018)) + 0.09*tex2D(ReflectionTexture, reflectionTexCoord + float2(0, 0.032));") == 1;
  // Keep the sky tint without amplifying white or overriding the authored reflection at grazing angles.
  ok &= Replace(text, "reflectionColor.a = 1;",
                "reflectionColor.a = 1;\n"
                "if ( gHtFx0.y > 1.5 ) { float bright = dot(reflectionColor.rgb, float3(0.3, 0.5, 0.2)); reflectionColor.rgb = saturate(lerp(bright.xxx, reflectionColor.rgb, 1.08)); reflectAmount = lerp(reflectAmount, max(reflectAmount, 0.02 + 0.55*pow(1 - saturate(cosIncidentAngle), 5)), 0.30); }") == 1;
  ok &= Replace(text, "smoothstep(gDynamicLightRanges[i].x, gDynamicLightRanges[i].y, dist)", "smoothstep(gDynamicLightRanges[i].x, (gHtFx0.y > 1.5 ? 1.6 : 1)*gDynamicLightRanges[i].y, dist)") == 1;
  ok &= Replace(text, "float foamAmount = input.mNormalFoam.w*foamColor.a;",
                "float foamAmount = input.mNormalFoam.w*foamColor.a;\n"
                "if ( gHtFx0.y > 1.5 ) { foamAmount = foamAmount*(0.35 + 0.65*smoothstep(0.10, 0.65, foamAmount)); foamAmount = saturate(foamAmount); foamColor.rgb *= 0.74 + 0.22*saturate(dot(normal, -gDirLightWorld)) + 0.12*(foamPicture.g - 0.5); }") == 1;
  ok &= Replace(text, "specularAmt = pow(specularAmt, gSpecularPower);", "specularAmt = gHtFx0.y > 0.5 ? FxGlint(specularAmt, gHtFx0.y > 1.5 ? gSpecularPower*0.85 : gSpecularPower) : pow(specularAmt, gSpecularPower);") == 2;
  // Two layers of foam that move apart, so it is not one picture stuck to the water.
  ok &= Replace(text, "foamColor *= tex2D(FoamTexture, 2.0f*foamTexCoord);",
                "float4 foamPicture = tex2D(FoamTexture, 2.0f*foamTexCoord);\n"
                "if ( gHtFx0.y > 0.5 ) { float4 other = tex2D(FoamTexture, foamTexCoord.yx*3.1 + gHtFx0.w*float2(0.006, -0.009)); foamPicture = lerp(foamPicture, foamPicture*other*1.9, 0.6); foamPicture.a = saturate(foamPicture.a); }\n"
                "foamColor *= foamPicture;") == 1;
  ok &= Replace(text, "fogAmount = clamp(fogAmount, 0, 1);", "fogAmount = FxFogAmount(clamp(fogAmount, 0, 1), input.mPosWorld.xyz);") == 1;
  ok &= Replace(text, "gFogColor, fogAmount)", "FxFogColor(input.mPosWorld.xyz, gDirLightSpecularColor), fogAmount)") == 1;
  return ok ? text : std::string();
}

// A material of the models. `features` are the words its compiler had defined.
inline std::string Model(std::string text, const std::string& features) {
  std::erase(text, '\r');
  const std::string functions = std::string(kMaterials_) + "\n#ifdef Fog\n" + kFogText + "\n#endif\n#ifdef DepthFog\n" + kShoreText + "\n#endif\n";
  bool ok = Before(text, "struct PS_INPUT", functions);
  ok &= ShadowMaps(text);
  ok &= Replace(text, "float lightDot = -dot(normal, gDirLightWorld);", "float lightDot = -dot(normal, gDirLightWorld);\nambientColor = FxAmbient(ambientColor, diffuseColor.rgb, normal);") >= 1;
  ok &= Replace(text, "float3 reflectView = reflect(viewDir, normal);", "\n#if defined(PosWorldSemantic) && !defined(EnvironmentMapping) && !defined(EnvironmentMapping_A) && !defined(EnvironmentMapping_B)\nnormal = FxRelief(normal, input.mPosWorld.xyz, fxRise, vertDistance);\n#endif\nfloat3 reflectView = reflect(viewDir, normal);") >= 1;
  ok &= Replace(text, "lightAmt*gDirLightFrontColor*diffuseColor", "FxSun()*lightAmt*gDirLightFrontColor*diffuseColor") >= 1;
  // Those without a highlight have no such line: theirs goes where their light starts.
  for (size_t at = 0, i = 0; (at = text.find("// directional light contribution", at)) != text.npos; ++i) {
    const std::string s = features.find("Material_A") == features.npos && features.find("Material_B") == features.npos ? "" : i ? "_B" : "_A";
    const std::string put = "\n#if defined(PosWorldSemantic) && !defined(Specular" + s + ") && !defined(EnvironmentMapping" + s + ") && !defined(RimLighting" + s + ")\nnormal = FxRelief(normal, input.mPosWorld.xyz, fxRise, vertDistance);\n#endif\n";
    text.insert(at, put);
    at += put.size() + 10;
  }
  // A surface with its back to the sun shows no shadow: every use of it there is multiplied by 0, but for the mirrors and what
  // the water wets or lights (FxShore, FxWet: up to 3 metres over it). The shadow is read once the direction is known.
  const size_t shadow = text.find("// calculate shadow factor"), after = text.find("// calculate ambient occlusion");
  if (text.find("DiffuseTexture_A") == text.npos && features.find("EnvironmentMapping") == features.npos &&
      shadow != text.npos && after != text.npos && shadow < after) {
    std::string block = text.substr(shadow, after - shadow);
    ok &= Replace(block, "if ( gShadowEnabled )", "if ( gShadowEnabled && (gHtFx0.x < 0.5 || dot(normal, gDirLightWorld) < 0 || input.mPosWorld.z < fxWaterZ + 3) )") == 1;
    text.erase(shadow, after - shadow);
    ok &= Before(text, "// directional light contribution", "\n#ifdef DepthFog\nfloat fxWaterZ = gWaterZ;\n#else\nfloat fxWaterZ = -1e9;\n#endif\n" + block + "\n");
  }
  for (const std::string s : {"", "_A", "_B"}) {
    const std::string read = "diffuseColor *= tex2D(DiffuseTexture" + s + ", input.DiffuseUvSet" + s + ");", color = "float4 diffuseColor = float4(DiffuseColor" + s + ",";
    if (!Replace(text, color, "float2 fxRise = 0;\n" + color)) continue;  // it ends in 1 or, with transparency, in DiffuseAlpha
    ok &= Replace(text, read, "float4 fxRead = tex2D(DiffuseTexture" + s + ", input.DiffuseUvSet" + s + ");\ndiffuseColor *= fxRead;\n#ifdef PosWorldSemantic\nfloat2 uv = input.DiffuseUvSet" + s + ", ux = ddx(uv), uy = ddy(uv);\n[predicate] if ( gHtFx0.z > 1.5 && vertDistance < 104.2 )\n{\n"
        "fxRise = float2(FxHeight(tex2Dgrad(DiffuseTexture" + s + ", uv + ux, ux, uy).rgb), FxHeight(tex2Dgrad(DiffuseTexture" + s + ", uv + uy, ux, uy).rgb)) - FxHeight(fxRead.rgb);\n}\n#endif\n") == 1;
  }
  Replace(text, "smoothstep(gDynamicLightRanges[i].x, gDynamicLightRanges[i].y, dist)", "smoothstep(gDynamicLightRanges[i].x, FxReach()*gDynamicLightRanges[i].y, dist)");
  Replace(text, "amount*gDynamicLightDiffuseColors[i]*diffuseColor", "FxLamp()*amount*gDynamicLightDiffuseColors[i]*diffuseColor");
  for (const char* side : {"", "_A", "_B"}) {
    const std::string to = *side ? std::string("output") + side + ".rgb" : "output.mColor.rgb", line = to + " = ambientOcclusion*ambientColor + dirLightColor;";
    Replace(text, line, line +
                            "\n#ifdef PosWorldSemantic\nfloat wet = 0;\n#ifdef DepthFog\nwet = FxWet(input.mPosWorld.xyz, vertDistance);\n#endif\n" + to + " = FxSheen(" + to + ", input.mPosWorld.xyz, normal, shadowFactor, wet);\n#endif\n" + to + " = FxCurve(" + to + ");");
  }
  ok &= Replace(text, "specularAmt = pow(specularAmt,", "specularAmt = FxSpecular(normal, viewDir, specularAmt,") >= 2;
  ok &= Replace(text, "*saturate(shadowFactor + 0.4);", "*saturate(shadowFactor + 0.4)*FxFresnel(normal, viewDir);") >= 1;
  ok &= Replace(text, "fogAmount = clamp(fogAmount, 0, 1);", "fogAmount = FxFogAmount(clamp(fogAmount, 0, 1), input.mPosWorld.xyz);") >= 1;
  ok &= Replace(text, "gFogColor, fogAmount)", "FxFogColor(input.mPosWorld.xyz, gDirLightFrontColor), fogAmount)") >= 1;
  for (const char* out : {"output.mColor.rgb", "output_A.rgb", "output_B.rgb"}) {
    const std::string line = std::string(out) + " = lerp(" + out + ", gDepthFogColor, depthFogAmount);";
    Replace(text, line, std::string(out) + " = FxShore(" + out + ", input.mPosWorld.xyz, normal, shadowFactor, vertDistance);\n" + line);
  }
  return ok ? features + kConstants + text : std::string();
}

inline const std::string& Source(int index) {
  static std::string texts[5];
  static bool read = false;
  if (!read) {
    read = true;
    constexpr const char* names[] = {"Generic", "GenericAlpha", "GenericVertexPaint", "Blend", "BlendAlpha"};
    for (int i = 0; i < 5; ++i) {
      const auto data = pack::Files().Read("AkShaderAsset", names[i]);
      auto tree = data.size() > 8 ? akjb::Reader(std::span(data).subspan(4)).Read() : std::nullopt;
      if (auto* asset = tree ? tree->Find("AkShaderAsset") : nullptr) if (auto* text = asset->Find("PixelShader")) texts[i] = text->text;
      if (texts[i].empty()) REXLOG_WARN("[ht-fx] no text of {}", names[i]);
    }
  }
  return texts[index];
}
inline const Material* FindMaterial(uint32_t crc) {
  const auto* end = std::end(kMaterials);
  const auto* m = std::lower_bound(std::begin(kMaterials), end, crc, [](const Material& a, uint32_t b) { return a.crc < b; });
  return m == end || m->crc != crc ? nullptr : m;
}
inline std::string ForModel(uint32_t crc) {
  const Material* m = FindMaterial(crc);
  if (!m || Source(m->source).empty()) return {};
  std::string words = "#define AKXBOX360\n";
  for (const char* pair : {"DiffuseUvSet", "DetailUvSet", "DecalUvSet", "NormalUvSet", "GlossUvSet", "EmissiveMaskUvSet", "BlendMaskUvSet"})
    for (const char* side : {"", "_A", "_B"}) {
      const std::string name = std::string(pair) + side;
      bool second = false;
      for (size_t i = 0; i < std::size(kFeatures); ++i) second |= name == kFeatures[i] && (m->features >> i & 1);
      words += "#define " + name + (second ? " mTexCoord01.zw\n" : " mTexCoord01.xy\n");
    }
  for (size_t i = 0; i < std::size(kFeatures); ++i)
    if ((m->features >> i & 1) && !std::strstr(kFeatures[i], "UvSet")) words += std::string("#define ") + kFeatures[i] + "\n";
  return Model(Source(m->source), words);
}

inline uint64_t Hash(const void* data, size_t size) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < size; ++i) h = (h ^ static_cast<const uint8_t*>(data)[i]) * 1099511628211ull;
  return h;
}
// What the game's compiler made: records of key, size and bytes.
class Store {
 public:
  static Store& Get() { static Store store; return store; }
  static constexpr const char* kFile = "enhanced-shaders.bin";
  // `brought` is the package's: the materials of every track, the same on every computer. The game's compiler does one at a time,
  // and all of them took 142 s on an Ally. A key is the text it was made from, so one of another text is only never asked for.
  void Open(const std::filesystem::path& folder, const std::filesystem::path& brought) {
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    file_ = folder / kFile;
    Read(brought);
    const size_t with = made_.size();
    const uint64_t whole = Read(file_);
    if (std::filesystem::exists(file_, ec) && std::filesystem::file_size(file_, ec) != whole) std::filesystem::resize_file(file_, whole, ec);  // cut short by a power cut
    REXLOG_INFO("[ht-fx] {} shaders ready, {} of them in the package", made_.size(), with);
  }
  const std::vector<uint8_t>* Find(uint64_t key) { std::lock_guard guard(lock_); const auto it = made_.find(key); return it == made_.end() ? nullptr : &it->second; }
  void Add(uint64_t key, std::span<const uint8_t> bytes) {
    std::lock_guard guard(lock_);
    if (!made_.emplace(key, std::vector<uint8_t>(bytes.begin(), bytes.end())).second || file_.empty()) return;
    const uint64_t head[3] = {key, bytes.size(), Hash(bytes.data(), bytes.size())};
    std::ofstream out(file_, std::ios::binary | std::ios::app);
    out.write(reinterpret_cast<const char*>(head), sizeof(head)).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  }

 private:
  // The bytes that hold whole records.
  uint64_t Read(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    uint64_t head[3], whole = 0;
    while (in.read(reinterpret_cast<char*>(head), sizeof(head)) && head[1] && head[1] < (1 << 20)) {
      std::vector<uint8_t> bytes(head[1]);
      if (!in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())) || Hash(bytes.data(), bytes.size()) != head[2]) break;
      made_[head[0]] = std::move(bytes);
      whole = uint64_t(in.tellg());
    }
    return whole;
  }
  std::mutex lock_;
  std::filesystem::path file_;
  std::map<uint64_t, std::vector<uint8_t>> made_;
};
inline bool On() { return REXCVAR_GET(ht_fx_shaders); }
// Some effect that needs our shaders is on. With none, a track loads the game's own: its picture and its cost to the last bit.
inline bool Wanted(bool water = false) {
  if (!On()) return false;
  for (const char* name : {"shadows", "water", "materials", "fog", "caustics", "shore", "shafts", "motion"}) {
    if (!water && (!std::strcmp(name, "water") || !std::strcmp(name, "shafts") || !std::strcmp(name, "motion"))) continue;  // these only need the water's
    const std::string value = rex::cvar::GetFlagByName(std::string("native_x_renderer_fx_") + name);
    if (!value.empty() && value != "0" && value != "false") return true;
  }
  return false;
}
// The game's compiler is one, with memory of its own that two threads cannot share: whoever uses it has this.
inline std::recursive_mutex& Compiler() { static std::recursive_mutex lock; return lock; }
inline int64_t Now() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Ahead {
  std::atomic<int64_t> game_used{0};   // when the game last used its compiler
  std::atomic<bool> held{false};       // a race is open: nothing is made until the menus are back
  std::atomic<uint32_t> track{0};      // the bit of the track chosen (Material::tracks)
  std::atomic<uint32_t> done{0}, total{0};  // for the bar in the menus; total is 0 while there was nothing to make
  static Ahead& Get() { static Ahead ahead; return ahead; }
};
inline thread_local bool t_ahead = false;       // this thread makes them before the game asks
inline thread_local uint64_t t_game = 0;        // the game's shader the one being compiled stands for
inline thread_local uint64_t t_key = 0;         // the Store's key of the last one
struct UseCompiler {
  std::lock_guard<std::recursive_mutex> guard;
  UseCompiler() : guard((Mark(), Compiler())) {}
  ~UseCompiler() { Mark(); }
  static void Mark() { if (!t_ahead) Ahead::Get().game_used = Now(); }
};
inline void Hold(bool race) {
  ht::rest::Race(race);
  if (Ahead::Get().held.exchange(race) == race) return;
  ht::HoldOwnShaders(race);
  REXLOG_INFO("[ht-fx] ahead: {}", race ? "held by a race" : "on, no race");
}
// The track the player is choosing: its materials are the next ones made.
inline void Expect(const std::string& track) {
  ht::autopilot::Named(track);
  for (size_t i = 0; i < std::size(kTrackNames); ++i) if (track == kTrackNames[i]) Ahead::Get().track = 1u << i;
  Hold(false);
}
}  // namespace ht::fx

// The game's "preprocess this text": (text, length, defines, include, result, errors).
REX_EXTERN(rex_original_sub_82402D38);
REX_HOOK_RAW(sub_82402D38) {
  const ht::fx::UseCompiler use;
  if (ht::fx::Wanted(true) && ctx.r4.u32 > 4000 && ctx.r4.u32 < 60000) {
    const std::string_view text(reinterpret_cast<const char*>(REX_RAW_ADDR(ctx.r3.u32)), ctx.r4.u32);
    if (text.find("FresnelTexture") != text.npos && text.find("gHtFx0") == text.npos) {
      if (const std::string ours = ht::fx::Water(std::string(text)); !ours.empty()) {
        if (const uint32_t copy = sub_822F8BC0_call(ctx, base, uint32_t(ours.size() + 1))) {
          std::memcpy(REX_RAW_ADDR(copy), ours.c_str(), ours.size() + 1);
          ctx.r3.u64 = copy;
          ctx.r4.u64 = ours.size();
          rex_original_sub_82402D38(ctx, base);
          sub_822C43A8_call(ctx, base, copy);
          return;
        }
      } else {
        REXLOG_WARN("[ht-fx] the water's text is another");
      }
    }
  }
  rex_original_sub_82402D38(ctx, base);
}

// The game's "compile this text": (text, length, defines, include, function, profile, flags, shader, errors, constants). What it made of
// ours is kept in the player's own cache folder, one file for all: the next time there is nothing to compile.
REX_EXTERN(rex_original_sub_82402DE8);
REX_EXTERN(sub_82403020);  // "a buffer of this size": (size, buffer); a buffer: functions, references, size, bytes
inline void TellRenderer(const uint8_t* made, size_t size, bool water) {
  // The container: magic, bytes before the microcode, its bytes, ..., where its shader header is: where in them the shader starts, its bytes.
  const auto at = [&](size_t i) { return i + 4 <= size ? uint32_t(made[i]) << 24 | made[i + 1] << 16 | made[i + 2] << 8 | made[i + 3] : 0u; };
  const uint32_t before = at(4), header = at(24), start = at(header), bytes = at(header + 4);
  if (!bytes || uint64_t(before) + start + bytes > size) return;
  // The numbers in its text are constants the game's runtime fills in with the shader (first one + 256 << 16 | words, where they
  // are after `before`; the list ends with a 0). The renderer writes them into the shader too.
  std::vector<uint32_t> fixed;
  for (uint32_t entry = at(20) + 20; at(20) && entry + 8 <= before && at(entry); entry += 8) {
    const uint32_t first = (at(entry) >> 16) - 256, words = at(entry) & 0xFFFF, where = before + at(entry + 4);
    if (first + words / 4 > 256 || uint64_t(where) + words * 4 > size) break;
    for (uint32_t i = 0; i < words; ++i) {
      if (i % 4 == 0) fixed.push_back(first + i / 4);
      fixed.push_back(at(where + i * 4));
    }
  }
  const auto count = uint32_t(fixed.size() / 5);
  if (!REXCVAR_GET(ht_fx_ahead)) return ht::OwnShader(made + before + start, bytes, water, 0, false, fixed.data(), count);
  if (!water) return ht::OwnShader(made + before + start, bytes, false, ht::fx::t_game, !ht::fx::t_ahead, fixed.data(), count);
  // The water has two in the game, with the fog and without; which of them is not in this text: the pipelines of both that fit.
  for (const uint64_t game : {0x62F89DD95CB1ECCFull, 0xAF8C0D7E529F0565ull}) ht::OwnShader(made + before + start, bytes, true, game, true, fixed.data(), count);
}
REX_HOOK_RAW(sub_82402DE8) {
  const std::string_view text(reinterpret_cast<const char*>(REX_RAW_ADDR(ctx.r3.u32)), ctx.r4.u32);
  if (!ht::fx::On() || text.find("gHtFx0") == text.npos) {
    const ht::fx::UseCompiler use;
    return rex_original_sub_82402DE8(ctx, base);
  }
  auto& store = ht::fx::Store::Get();
  const uint32_t to = ctx.r10.u32;
  const bool water = text.find("FresnelTexture") != text.npos && text.find("FoamTexture") != text.npos;
  const uint64_t key = ht::fx::t_key = ht::fx::Hash(text.data(), text.size());
  if (const auto* bytes = store.Find(key)) {
    PPCContext local = ctx;
    local.r1.u32 -= 512;
    local.r3.u64 = bytes->size();
    local.r4.u64 = to;
    sub_82403020(local, base);
    if (!local.r3.u32) {
      std::memcpy(REX_RAW_ADDR(REX_LOAD_U32(REX_LOAD_U32(to) + 12)), bytes->data(), bytes->size());
      TellRenderer(bytes->data(), bytes->size(), water);
      ctx.r3.u64 = 0;
      return;
    }
  }
  {
    const ht::fx::UseCompiler use;
    rex_original_sub_82402DE8(ctx, base);
  }
  if (const uint32_t made = ctx.r3.u32 ? 0 : REX_LOAD_U32(to)) {
    const std::span<const uint8_t> bytes(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(made + 12))), REX_LOAD_U32(made + 8));
    store.Add(key, bytes);
    TellRenderer(bytes.data(), bytes.size(), water);
  }
}

// "Read a compiled shader": (kind, stream) -> the shader (+12: references, +16: the CRC of its text). A pixel shader of the models
// becomes ours, made by the game from text: "the shader of this text": (kind, text, defines).
REX_EXTERN(rex_original_sub_821A4448);
REX_EXTERN(sub_821A4670);
REX_EXTERN(sub_821A4978);  // "preprocess": (text, defines, the text made)
namespace ht::fx {
// One material as sub_821A4670 makes it, without the shader object: the Store keeps it for when the game asks.
inline bool Compile(const PPCContext& from, uint8_t* base, const std::string& text) {
  PPCContext ctx = from;
  ctx.r1.u32 -= 1024;
  const uint32_t out = ctx.r1.u32 + 512;  // the text made, the shader, the errors
  for (uint32_t i = 0; i < 12; i += 4) REX_STORE_U32(out + i, 0);
  const uint32_t copy = sub_822F8BC0_call(ctx, base, uint32_t(text.size() + 1));
  if (!copy) return false;
  std::memcpy(REX_RAW_ADDR(copy), text.c_str(), text.size() + 1);
  PPCContext local = ctx;
  local.r3.u64 = copy;
  local.r4.u64 = 0;
  local.r5.u64 = out;
  sub_821A4978(local, base);
  const uint32_t made = REX_LOAD_U32(out);
  bool ok = local.r3.u8 && made;
  if (ok) {
    local = ctx;
    local.r3.u64 = reworked::Virtual(ctx, base, made, 12);
    local.r4.u64 = reworked::Virtual(ctx, base, made, 16);
    local.r5.u64 = local.r6.u64 = local.r9.u64 = 0;
    local.r7.u64 = 0x820E0000 - 16664;  // the function's name
    local.r8.u64 = 0x820E0000 - 16684;  // the pixel profile
    local.r10.u64 = out + 4;
    REX_STORE_U32(local.r1.u32 + 84, out + 8);
    REX_STORE_U32(local.r1.u32 + 92, 0);
    sub_82402DE8(local, base);
    ok = !local.r3.u32;
    if (const uint32_t errors = ok ? 0 : REX_LOAD_U32(out + 8))
      REXLOG_WARN("[ht-fx] the compiler: {}", std::string_view(reinterpret_cast<const char*>(REX_RAW_ADDR(REX_LOAD_U32(errors + 12))), strnlen(reinterpret_cast<const char*>(REX_RAW_ADDR(REX_LOAD_U32(errors + 12))), 600)));
  }
  for (uint32_t i = 0; i < 12; i += 4) if (const uint32_t object = REX_LOAD_U32(out + i)) reworked::Virtual(ctx, base, object, 8);
  sub_822C43A8_call(ctx, base, copy);
  return ok;
}
// Makes the materials of every track while the player is in the menus, the chosen track's first: made at the track's start, they took
// most of its loading. The key of a text is kept with them, so what is known costs nothing at the next start.
inline void MakeAhead(uint8_t* base) {
  t_ahead = true;
#if defined(_WIN32)
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
  setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
  const PPCContext& ctx = *rex::runtime::ThreadState::Get()->context();
  auto& ahead = Ahead::Get();
  auto& store = Store::Get();
  std::vector<const Material*> left;
  for (const Material& m : kMaterials) left.push_back(&m);
  std::stable_sort(left.begin(), left.end(), [](const Material* a, const Material* b) { return std::popcount(a->tracks) > std::popcount(b->tracks); });
  uint32_t made = 0, known = 0, failed = 0;
  double spent = 0;
  while (!left.empty()) {
    if (ahead.held || !Wanted() || Now() - ahead.game_used < 500) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      continue;
    }
    auto next = std::find_if(left.begin(), left.end(), [&](const Material* m) { return m->tracks & ahead.track; });
    if (next == left.end()) next = left.begin();
    const Material& m = **next;
    left.erase(next);
    const std::string text = ForModel(m.crc);
    ahead.done = uint32_t(std::size(kMaterials) - left.size() - 1);
    if (text.empty()) continue;
    t_game = m.game;
    const uint64_t name = Hash(text.data(), text.size()) ^ 0x6E616D65;
    const auto* key = store.Find(name);
    const auto* bytes = key && key->size() == 8 ? store.Find(*reinterpret_cast<const uint64_t*>(key->data())) : nullptr;
    if (bytes) {
      TellRenderer(bytes->data(), bytes->size(), false);
      ++known;
      continue;
    }
    ahead.total = uint32_t(std::size(kMaterials));
    const auto start = std::chrono::steady_clock::now();
    if (Compile(ctx, base, text)) {
      store.Add(name, std::span(reinterpret_cast<const uint8_t*>(&t_key), 8));
      ++made;
    } else {
      ++failed;
    }
    spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (made % 50 == 0) REXLOG_INFO("[ht-fx] ahead: {} materials made in {:.0f} ms, {} known", made, spent, known);
  }
  ahead.total = 0;
  REXLOG_INFO("[ht-fx] ahead: done, {} materials made in {:.0f} ms, {} known, {} failed", made, spent, known, failed);
}
}  // namespace ht::fx
REX_HOOK_RAW(sub_821A4448) {
  const bool pixel = ctx.r3.u32 == 1;
  const PPCContext from = ctx;
  rex_original_sub_821A4448(ctx, base);
  if (pixel && ht::fx::On()) ht::fx::SetTrack(ht::reworked::Text(from, base, ht::reworked::name::kRoot, {ht::reworked::name::kGameConfig, ht::reworked::name::kTrack}));
  if (!pixel || !ctx.r3.u32) return;
  ht::fx::Surfaces() = ht::fx::Wanted();
  ht::fx::Waters() = ht::fx::Wanted(true);
  const uint32_t crc = REX_LOAD_U32(ctx.r3.u32 + 16);
  const auto* material = ht::fx::FindMaterial(crc);
  if (ht::fx::On()) {
    if (static std::atomic_flag started; REXCVAR_GET(ht_fx_ahead) && !started.test_and_set()) {
      ht::fx::Source(0);  // read here, before there are two threads
      auto* thread = new rex::system::XHostThread(rex::system::kernel_state(), 1024 * 1024, 0, [base] { ht::fx::MakeAhead(base); return 0; });
      thread->set_name("Enhanced shaders");
      thread->Create();
      REXLOG_INFO("[ht-fx] ahead: thread started");
    }
  }
  if (!ht::fx::Surfaces()) return;
  // Ours by the CRC of the game's; 0: the game's stays. One reference is never given back, so they are there for the next track.
  static std::mutex lock;
  struct Ours { uint32_t shader; uint64_t key; };
  static std::map<uint32_t, Ours> made;
  std::lock_guard guard(lock);
  ht::fx::t_game = material ? material->game : 0;
  auto known = made.find(crc);
  if (known == made.end()) {
    static double total = 0;
    static uint32_t ours = 0;
    const auto start = std::chrono::steady_clock::now();
    uint32_t shader = 0;
    ht::fx::t_key = 0;
    if (const std::string text = ht::fx::ForModel(crc); !text.empty()) {
      if (const uint32_t copy = sub_822F8BC0_call(ctx, base, uint32_t(text.size() + 1))) {
        std::memcpy(REX_RAW_ADDR(copy), text.c_str(), text.size() + 1);
        PPCContext local = from;
        local.r1.u32 -= 512;
        local.r3.u64 = 1;
        local.r4.u64 = copy;
        local.r5.u64 = 0;
        sub_821A4670(local, base);
        shader = local.r3.u32;
        sub_822C43A8_call(ctx, base, copy);
      }
      if (!shader) REXLOG_WARN("[ht-fx] material {:08X} did not compile: the game's stays", crc);
    }
    known = made.emplace(crc, Ours{shader, ht::fx::t_key}).first;
    ours += shader != 0;
    total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (made.size() % 25 == 0) REXLOG_INFO("[ht-fx] {} materials, {} ours, {:.0f} ms", made.size(), ours, total);
  }
  else if (const auto* bytes = known->second.shader ? ht::fx::Store::Get().Find(known->second.key) : nullptr) {
    TellRenderer(bytes->data(), bytes->size(), false);  // its pipelines before the others left
  }
  const uint32_t shader = known->second.shader;
  if (!shader) return;
  REX_STORE_U32(shader + 12, REX_LOAD_U32(shader + 12) + 1);
  ctx.r3.u64 = shader;
}
