// The player's image options and how the renderer is told about them. The launcher (ht_setup_wizard.cpp) and the
// menu of the game (ht_options.h) edit the ht_* settings; ht_nxr_trace.cpp applies them before the renderer
// starts. The renderer's own settings are registered by rexgpu-native, after the configuration file was read, so they
// are not the ones saved.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <windows.h>
#endif

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include "ht_dlss_fetch.h"
#include "ht_extra_paths.h"

namespace ht::image {

// ht_internal_resolution: 0 the output's lines, then these.
inline constexpr int kInternalLines[] = {0, 540, 720, 900, 1080, 1440, 2160};
inline constexpr int kInternalCount = int(std::size(kInternalLines));

// ht_aspect: 0 is the screen's own shape. ht_output_width stays the width of a 16:9 picture: a wider one keeps its height,
// a taller one keeps its width. 21:9 is a name: 2560 x 1080, 3440 x 1440 and 3840 x 1600 differ by about 1%, and on any
// of them the choice is that very screen, without thin bars (the renderer does the same).
inline constexpr double kWide = 16.0 / 9.0;
inline constexpr struct { const char* text; double ratio; } kAspects[] = {{"", 0}, {"16:9", kWide}, {"16:10", 1.6}, {"21:9", 64.0 / 27.0}, {"32:9", 32.0 / 9.0}};
inline constexpr int kAspectCount = int(std::size(kAspects));
inline std::atomic<double> g_screen_aspect{kWide};
// Squarer than 16:10 is not made: such a screen gets bars. A choice this version does not have is the screen's own.
inline double Aspect(int choice) {
  if (choice < 0 || choice >= kAspectCount) choice = 0;
  const double screen = std::clamp(g_screen_aspect.load(), 1.6, 3.6), ratio = kAspects[choice].ratio;
  if (ratio > 0 && std::abs(ratio / screen - 1.0) > 0.015) return ratio;
  return std::abs(screen / kWide - 1.0) > 0.01 ? screen : kWide;
}
inline std::pair<int, int> OutputSize(int width, double aspect) {
  if (aspect > kWide) return {int(std::lround(width * 9 / 16 * aspect * 0.5)) * 2, width * 9 / 16};
  return {width, aspect < kWide ? int(std::lround(width / aspect * 0.5)) * 2 : width * 9 / 16};
}
inline std::string SizeText(int width, double aspect) {
  const auto [w, h] = OutputSize(width, aspect);
  return std::to_string(w) + " x " + std::to_string(h);
}

// ht_antialiasing. The last three rebuild the picture from earlier frames and can draw it smaller (ht_upscale_mode).
enum Antialiasing { kOff, kFxaa, kSmaa, kMsaa2, kMsaa4, kFsr, kDlss, kXess, kAntialiasingCount };
inline constexpr int kUpscaleModeCount = 5;  // native, quality, balanced, performance, ultra performance
inline bool Temporal(int antialiasing) { return antialiasing >= kFsr && antialiasing < kAntialiasingCount; }

inline std::string AntialiasingArgument(int antialiasing, int mode) {
  static constexpr const char* kNames[] = {"off", "fxaa", "smaa", "msaa2", "msaa4", "fsr", "dlss", "xess"};
  static constexpr const char* kModes[] = {"native", "quality", "balanced", "performance", "ultra_performance"};
  antialiasing = std::clamp(antialiasing, 0, kAntialiasingCount - 1);
  mode = std::clamp(mode, 0, kUpscaleModeCount - 1);
  if (!Temporal(antialiasing)) return kNames[antialiasing];
  if (antialiasing == kDlss && mode == 0) return "dlaa";
  return std::string(kNames[antialiasing]) + "_" + kModes[mode];
}

// Why a choice cannot be used here, 0 when it can. Without the vendor's library the renderer uses SMAA.
enum Reason { kUsable, kWindowsOnly, kMissingFile, kMissingRuntime, kNeedsRtx, kNeedsRtx40 };
// The number of the best NVIDIA RTX card of this computer (4070 of an "RTX 4070"), 0 without one, -1 when it cannot be told.
inline int RtxCard() {
#ifdef _WIN32
  static const int best = [] {
    if (const char *test = std::getenv("HT_BOOT_TEST"), *card = std::getenv("HT_TEST_RTX"); test && *test == '1' && card) return std::atoi(card);
    int found = 0, cards = 0;
    DISPLAY_DEVICEW card{};
    card.cb = sizeof(card);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &card, 0); ++i) {
      ++cards;
      if (const wchar_t* at = wcsstr(card.DeviceString, L"RTX")) found = std::max(found, std::max(1, int(wcstol(at + 3, nullptr, 10))));
      card.cb = sizeof(card);
    }
    return cards ? found : -1;
  }();
  return best;
#else
  return 0;
#endif
}
inline Reason Unavailable(int antialiasing) {
  if (!Temporal(antialiasing)) return kUsable;
#ifdef _WIN32
  const char* library = antialiasing == kFsr ? "amd_fidelityfx_vk.dll" : antialiasing == kDlss ? "nvngx_dlss.dll" : "libxess.dll";
#else
  if (antialiasing != kFsr) return kWindowsOnly;
  const char* library = "libamd_fidelityfx_vk.so";
#endif
  std::error_code error;
  const auto exe = rex::filesystem::GetExecutableFolder();
  const bool found = antialiasing == kDlss ? !ht::dlss::FindLibrary(library, exe).empty()
                                           : std::filesystem::is_regular_file(exe / library, error);
  if (!found) return kMissingFile;
#ifdef _WIN32
  // AMD's and Intel's libraries need Microsoft's C++ runtime, which a new Windows does not have.
  static const bool runtime = [] {
    for (const wchar_t* name : {L"MSVCP140.dll", L"VCRUNTIME140.dll", L"VCRUNTIME140_1.dll"})
      if (!SearchPathW(nullptr, name, nullptr, 0, nullptr, nullptr)) return false;
    return true;
  }();
  if (!runtime && antialiasing != kDlss) return kMissingRuntime;
  if (antialiasing == kDlss && RtxCard() == 0) return kNeedsRtx;
#endif
  return kUsable;
}

// ht_frame_generation: a frame made between each two of the game's. Intel's has no Vulkan version.
enum Generation { kGenerationOff, kGenerationFsr, kGenerationDlss, kGenerationCount };
inline Reason GenerationUnavailable(int generation) {
  if (generation == kGenerationFsr) return Unavailable(kFsr);
  if (generation != kGenerationDlss) return kUsable;
#ifdef _WIN32
  if (ht::dlss::FindLibrary("nvngx_dlssg.dll", rex::filesystem::GetExecutableFolder()).empty()) return kMissingFile;
  const int card = RtxCard();  // the "RTX 6000 Ada" and its kind count as new enough: the renderer has the last word
  return card == 0 || (card >= 2000 && card < 4000) ? kNeedsRtx40 : kUsable;
#else
  return kWindowsOnly;
#endif
}

// Lines the 3D scene is drawn at, for an output of `output_lines`.
inline int Lines(int internal, int output_lines) {
  internal = std::clamp(internal, 0, kInternalCount - 1);
  return internal ? kInternalLines[internal] : std::max(output_lines, 540);
}

// ht_shadows, as the size of the shadow maps to the Xbox 360's. 0 follows the scene's; below that size, High changes nothing.
enum Shadows { kShadowsScene, kShadowsLight, kShadowsHigh, kShadowsCount };
// A whole number: the game moves its maps by whole points of its own, so that a shadow stays where it is while the camera moves. At
// 1.875 (1080p) a step of one point was 1.875 of ours, and every edge moved by a part of a point in each frame: the shadows flickered.
inline std::string ShadowScale(int shadows, double lines) {
  return shadows == kShadowsLight ? "1" : shadows == kShadowsHigh ? "3" : std::to_string(std::max(1, int(std::ceil(lines / 576.0 - 0.51))));
}

inline bool HdTexturesInstalled(const std::filesystem::path& root) {
  return extras::HasFiles(extras::HdFolder(root, rex::filesystem::GetExecutableFolder()));
}

// Ready-made choices for this renderer. Only options it really follows; the output, HD textures and frame rate stay.
struct Preset {
  int internal, antialiasing, upscale_mode, anisotropic;  // anisotropic_override's value
};
enum PresetId { kMaximum, kBalanced, kLight, kPresetCount };  // kBalanced is the default configuration
inline Preset MakePreset(int id, int output_lines) {
  if (id == kMaximum) return {0, kMsaa4, 0, 5};
  if (id == kBalanced) return {0, kSmaa, 0, 5};
  int internal = 1;  // the largest size up to two thirds of the output's lines
  for (int i = 1; i < kInternalCount; ++i)
    if (kInternalLines[i] * 3 <= output_lines * 2) internal = i;
  return {internal, kFxaa, 0, 3};
}
// The preset these choices are, or kPresetCount for the player's own.
inline int MatchPreset(int internal, int antialiasing, int anisotropic, int output_lines) {
  for (int i = 0; i < kPresetCount; ++i) {
    const auto p = MakePreset(i, output_lines);
    if (Lines(p.internal, output_lines) == Lines(internal, output_lines) && p.antialiasing == antialiasing && p.anisotropic == anisotropic)
      return i;
  }
  return kPresetCount;
}

inline int Number(const char* name) { return std::atoi(rex::cvar::GetFlagByName(name).c_str()); }

// Called with rexgpu-native loaded, before it starts, and again when the player changes a setting with the game open
// (`running`): false while the renderer is still at the last change. A setting named by a test (HT_TEST_CVARS) is kept.
inline bool Apply(bool running = false) {
  static int turn = 0;
  if (running && turn && Number("native_x_renderer_picture_done") != turn) return false;
  const char* test = std::getenv("HT_BOOT_TEST");
  const char* cvars = std::getenv("HT_TEST_CVARS");
  const std::string tested = test && *test == '1' && cvars ? cvars : "";
  std::vector<std::pair<std::string, std::string>> values;
  const auto SetFlagByName = [&](const std::string& name, const std::string& value) {
    if (tested.find(name + "=") == std::string::npos || running) values.emplace_back(name, value);
  };
  const int output_lines = std::max(Number("ht_output_width"), 960) * 9 / 16;
  const double scale = Lines(Number("ht_internal_resolution"), output_lines) / 720.0;
  SetFlagByName("native_x_renderer_resolution_scale", std::to_string(scale));
  if (!running) SetFlagByName("native_x_renderer_aspect", std::to_string(kAspects[Number("ht_aspect") < kAspectCount ? std::max(Number("ht_aspect"), 0) : 0].ratio));
  int shadows = Number("ht_shadows");
  if ((shadows == kShadowsHigh && scale >= 3) || (shadows == kShadowsLight && scale <= 1)) shadows = kShadowsScene;
  SetFlagByName("native_x_renderer_antialiasing",
                AntialiasingArgument(Number("ht_antialiasing"), Number("ht_upscale_mode")));
  const int generation = Number("ht_frame_generation");
  SetFlagByName("native_x_renderer_frame_generation",
                generation > 0 && generation < kGenerationCount && !GenerationUnavailable(generation) ? "double" : "off");
  SetFlagByName("native_x_renderer_frame_generation_by", generation == kGenerationDlss ? "dlss" : "fsr");
  SetFlagByName("native_x_renderer_sharpness",
                std::to_string(std::clamp(Number("ht_image_sharpness"), 0, 10) / 10.0));
  // The SDK's presenter, which vulkan_allow_present_mode_* steer, is not the one on screen.
  SetFlagByName("native_x_renderer_present_mode",
                rex::cvar::GetFlagByName("ht_present_tearing") == "true" ? "immediate" : "vsync");
  SetFlagByName("native_x_renderer_shadow_scale", ShadowScale(shadows, scale * 720));
  // Reading all the guest memory ahead keeps about 255 MB more in RAM, and this game gains nothing from it: the pace of
  // the frames was the same in eight races (E03, section 16). It was made for a game with far larger uploads.
  SetFlagByName("native_x_renderer_map_guest_memory", "false");
  const auto executable = rex::filesystem::GetExecutableFolder();
  const auto pack = extras::HdFolder(ContentLibrary(executable), executable);
  SetFlagByName("native_x_renderer_hd_textures",
                rex::cvar::GetFlagByName("ht_hd_textures") != "false" && extras::HasFiles(pack)
                    ? rex::path_to_utf8(pack)
                    : std::string());
  // The engine drops textures unseen for 30 s once they pass a limit meant for the game's own small ones. With the pack
  // they would come back blurred, then sharpen in view: the limits grow by what the pack may take.
  static const int limits[] = {Number("texture_cache_memory_limit_soft"), Number("texture_cache_memory_limit_hard")};
  const bool hd = std::any_of(values.begin(), values.end(), [](auto& v) { return v.first == "native_x_renderer_hd_textures" && !v.second.empty(); });
  const int pack_mb = hd ? std::max(Number("native_x_renderer_hd_textures_mb"), 0) : 0;
  SetFlagByName("texture_cache_memory_limit_soft", std::to_string(limits[0] + pack_mb));
  SetFlagByName("texture_cache_memory_limit_hard", std::to_string(limits[1] + pack_mb));
  // Generated frames need a limit of half the screen's Hz: with them on, a new limit or screen sets the picture up again.
  static std::string cadence;
  std::string paced = rex::cvar::GetFlagByName("fps_limit");
  for (auto* name : {"fullscreen", "ht_game_fullscreen", "monitor", "native_x_renderer_display_hz"}) paced += "|" + rex::cvar::GetFlagByName(name);
  const bool repaced = generation > 0 && paced != cadence;
  cadence = paced;
  if (running) {
    std::erase_if(values, [](auto& v) {
      const auto now = rex::cvar::GetFlagByName(v.first);
      char *a, *b;
      const double x = std::strtod(now.c_str(), &a), y = std::strtod(v.second.c_str(), &b);
      return now == v.second || (!now.empty() && !v.second.empty() && !*a && !*b && std::abs(x - y) < 1e-5);
    });
    if (values.empty() && !repaced) return true;
    rex::cvar::SetFlagByName("native_x_renderer_picture_turn", "-1");  // the renderer waits until all are written
  }
  for (const auto& [name, value] : values) {
    rex::cvar::SetFlagByName(name, value);
    if (running) REXLOG_INFO("[ht-image] {} = {}", name, value);
  }
  if (running) rex::cvar::SetFlagByName("native_x_renderer_picture_turn", std::to_string(++turn));
  return true;
}

}  // namespace ht::image
