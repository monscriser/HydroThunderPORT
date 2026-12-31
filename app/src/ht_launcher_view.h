// Launcher view (E09): the look of the Hydro Thunder launcher, separated from its logic.
//
// Everything here only draws or reads the window; no setting, path or service lives in this
// file. ht_setup_wizard.cpp keeps the state and the services and calls these helpers.
//
// Composition (concept 2, approved by Ian on 25/12/2026): the island scene fills Home; on the other
// pages the water rises over it and the options sit on the water, without boxes. Logo top left, slanted
// buttons along the top, a slanted menu along the bottom edge and PLAY always in the same corner. The scene is ui/launcher/background.png; the sea and the
// waterfalls move by bending that picture (no video, no shader, no new dependency).
#pragma once
#include <imgui.h>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "ht_theme.h"

struct SDL_Gamepad;

namespace ht::launcher_view {

// Font sizes and colors: ht_theme.h.
constexpr float kFontBadge = theme::kSizeBadge, kFontSmall = theme::kSizeSmall, kFontBody = theme::kSizeBody,
                kFontTitle = theme::kSizeTitle, kFontPlay = theme::kSizePlay, kFontPage = theme::kSizePage,
                kFontHero = theme::kSizeHero;
inline constexpr ImVec4 kCyan = theme::kAccent, kCyanSoft(.55f, .88f, 1.f, 1), kTextMuted = theme::kTextMuted;

enum class Icon { Home, Graphics, Performance, Controls, Trophy, Mods, Settings, Diagnostics, Play, Monitor, Backend, Gpu, News, Pause, Sound, Edit };
void DrawIcon(ImDrawList* d, Icon icon, ImVec2 c, float r, ImU32 col);

// Scale of the monitor the program's window is on (1 = 96 DPI).
float WindowDensity();
// RGBA picture averaged down to the largest size that fits in max_w x max_h (textures have no mipmaps).
std::vector<unsigned char> Downsize(const unsigned char* src, int src_w, int src_h, float max_w, float max_h, int& w, int& h);

// ---- Scene ------------------------------------------------------------------------------------
// The picture covers the window without stretching, its right side always in sight (the billboard and the bridge). Time only advances while animating; stopped, it
// is the picture itself. Without a texture (Light mode or a missing file) it is a plain gradient.
class Backdrop {
 public:
  // covered: a page other than Home is open, so the water is up.
  void Advance(bool animate, float dt, bool covered);
  void Draw(ImDrawList* d, ImVec2 a, ImVec2 b, ImTextureID tex, bool moving, float scale) const;

 private:
  void Water(ImDrawList* d, ImVec2 a, ImVec2 b, float top, float scale) const;
  float time_ = 0, rise_ = -1;
};
// True while the launcher window is visible and focused (not minimized, hidden or in the background).
bool WindowActive();

// ---- Top bar, status, play, menu ---------------------------------------------------------------
// Logo (a texture or, without one, the title in text). Returns the bottom edge.
float DrawLogo(ImDrawList* d, ImVec2 pos, float max_w, float max_h, float scale, ImTextureID tex, int tex_w, int tex_h);

// Focus of the keyboard or the controller on the last item: a white outline outside it, with a dark gap that keeps it
// readable over any color. Slanted, or with rounded corners.
bool Focused();
void FocusSlant(ImDrawList* d, ImVec2 a, ImVec2 b, float scale);
void FocusRect(ImDrawList* d, ImVec2 a, ImVec2 b, float scale, float round);

// Slanted button, an item like any other (SameLine works). size.x 0: as wide as its text; "###" as in ImGui.
// draw: puts something before the text (an icon, a flag) inside `lead` units of width.
using Lead = void (*)(ImDrawList* d, ImVec2 center, float scale, int value);
struct SlantLook {
  bool on = false;       // the one picked, or the main action
  bool enabled = true;
  float pad = 18, size = kFontBody;
  float lead = 0;        // room for the icon, in units
  Lead draw = nullptr;
  int value = 0;
  bool shine = false;    // a light that passes over it and an outline that breathes: something new to try
};
float SlantWidth(const char* label, float scale, const SlantLook& look = {});
bool SlantButton(const char* label, ImVec2 size, float scale, const SlantLook& look = {});

// The PLAY of every page. Returns true when activated (mouse, Enter/Space, controller A).
// The next item that can have the focus gets it (keyboard and controller).
void FocusNext();
void FocusFound();  // at the end of that frame
bool PlayButton(const char* id, const char* label, ImVec2 pos, ImVec2 size, float scale, bool enabled, bool first);

// Area of a control drawn by hand. Reachable by keyboard and controller (a plain InvisibleButton is
// not); the caller draws the focus outline in the control's own shape.
bool HitArea(const char* id, ImVec2 size);

struct MenuItem {
  const char* label;
  Icon icon;
};
// Bottom menu: one entry per page, as wide as its name asks for; the buttons that switch pages at the ends when there is
// room. Returns the entry pressed this frame, or -1.
int DrawMenu(ImDrawList* d, ImVec2 origin, float width, float height, const MenuItem* items, int count, int selected, float scale,
             const char* previous, const char* next);
// Sub-pages, slanted. Wraps when they do not fit. Returns the selected index. room: the bigger ones
// beside the logo, on one line of this width.
int SubTabs(const char* id, const char* const* labels, int count, int selected, float scale, float room = 0);
// The text, with "..." when it is wider than the room.
std::string Shorten(const std::string& text, float width);

// ---- Option rows --------------------------------------------------------------------------------
// One option per line: name at the left, "< value >" at the right. Left and right change it while it is focused; a click
// or A opens the list (the caller's), and the arrows step.
struct Row {
  bool open = false;      // show the list
  int step = 0;           // -1 or +1
  bool lit = false;       // under the mouse or focused: its help is the one to show
  ImVec2 a, b;
};
Row OptionRow(const char* id, const char* label, const char* value, float scale, bool arrows = true);
// The same with a bar that is dragged. Returns whether the value changed.
bool SliderRow(const char* id, const char* label, int* value, int low, int high, float scale, Row* row = nullptr);

// ---- Controller -------------------------------------------------------------------------------
// Feeds the first connected gamepad to ImGui navigation (D-pad / stick move, A confirms, B goes
// back, LB / RB switch pages through ImGui keys). Safe without a controller.
class Gamepad {
 public:
  ~Gamepad();
  void Poll(ImGuiIO& io);
  bool connected() const { return pad_ != nullptr; }

 private:
  SDL_Gamepad* pad_ = nullptr;
  bool init_ = false;
  double next_scan_ = 0;
  unsigned held_ = 0;
  float stick_[4] = {};
};

// ---- GPU name ----------------------------------------------------------------------------------
// Asks the Vulkan loader for the physical device the game will use (the cvar index when set,
// otherwise the first one), on a worker thread; Name() is empty until it answers.
class GpuProbe {
 public:
  ~GpuProbe();
  void Start(int preferred_index);
  std::string Name();

 private:
  std::mutex mutex_;
  std::string name_;
  std::thread thread_;
};

}  // namespace ht::launcher_view
