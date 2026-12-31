// Buttons as the player's device shows them: Xbox, PlayStation, Nintendo Switch or the keyboard (A6).
//
// Shared by the launcher and the menus of the game. Everything is drawn with lines and circles, with no picture from
// the brands, so it is sharp at any size. The choice is the cvar ht_button_icons; Automatic follows the
// controller in use and falls back to the keyboard.
#pragma once
#include <imgui.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ht::buttons {

enum Kind { kAutomatic, kKeyboard, kPlayStation, kXbox, kNintendo, kKindCount };  // ht_button_icons

// The game's own names, the Xbox ones.
enum class Button { A, B, X, Y, LB, RB, LT, RT, Start, Back, StickLeft, StickRight, StickUp, StickDown };

inline Kind FromSdl(SDL_GamepadType type) {
  switch (type) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5:
      return kPlayStation;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
      return kNintendo;
    default:
      return kXbox;
  }
}

// Which controller is in the player's hands: the last one touched, or the first one connected.
// kAutomatic while there is none. Controllers are opened by the game or the launcher, not here.
class Detector {
 public:
  Kind Poll() {
    const uint64_t now = SDL_GetTicks();
    if (!scanned_ || now - scanned_at_ >= 1000) {
      scanned_ = true;
      scanned_at_ = now;
      pads_.clear();
      int count = 0;
      if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        pads_.assign(ids, ids + count);
        SDL_free(ids);
      }
    }
    if (std::find(pads_.begin(), pads_.end(), active_) == pads_.end()) active_ = pads_.empty() ? 0 : pads_.front();
    for (const SDL_JoystickID id : pads_) {
      SDL_Gamepad* pad = id == active_ ? nullptr : SDL_GetGamepadFromID(id);
      for (int b = 0; pad && b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
        if (!SDL_GetGamepadButton(pad, SDL_GamepadButton(b))) continue;
        active_ = id;
        break;
      }
    }
    return active_ ? FromSdl(SDL_GetGamepadTypeForID(active_)) : kAutomatic;
  }

 private:
  std::vector<SDL_JoystickID> pads_;
  SDL_JoystickID active_ = 0;
  uint64_t scanned_at_ = 0;
  bool scanned_ = false;
};

// RecompLauncher tells the game the player's controller family via RECOMPLAUNCHER_PAD (xbox, playstation, switch).
inline Kind FromRecompLauncherPad() {
  const char* pad = std::getenv("RECOMPLAUNCHER_PAD");
  if (!pad || !*pad) return kAutomatic;
  std::string s(pad);
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  if (s.find("playstation") != std::string::npos || s == "ps" || s == "dualshock" || s == "dualsense") return kPlayStation;
  if (s.find("nintendo") != std::string::npos || s.find("switch") != std::string::npos) return kNintendo;
  if (s.find("xbox") != std::string::npos || s.find("steam") != std::string::npos) return kXbox;
  return kAutomatic;
}

// The family to show. `found`: Detector::Poll. `use_pad`: a controller is what the player is using now.
// A choice made by the player wins over what is connected and over RECOMPLAUNCHER_PAD.
inline Kind Resolve(int choice, Kind found, bool use_pad) {
  if (choice > kAutomatic && choice < kKindCount) return Kind(choice);
  const Kind env_pad = FromRecompLauncherPad();
  if (!use_pad) return env_pad != kAutomatic ? env_pad : kKeyboard;
  return found != kAutomatic ? found : (env_pad != kAutomatic ? env_pad : kXbox);
}
// The family for the buttons of a controller, when the keyboard is the one in use.
inline Kind PadKind(int choice, Kind found) {
  const Kind kind = Resolve(choice, found, true);
  return kind == kKeyboard ? found == kAutomatic ? kXbox : found : kind;
}

// What is printed on a key of the engine's list; the player's own layout on Windows (Ç on a Brazilian one).
inline std::string KeyCap(const std::string& key) {
  struct Name {
    const char *key, *cap;
    int code;
  };
  static constexpr Name kNames[] = {
      {"Return", "Enter", 0}, {"Backspace", "Bksp", 0}, {"Insert", "Ins", 0}, {"Delete", "Del", 0}, {"PageUp", "PgUp", 0},
      {"PageDown", "PgDn", 0}, {"Semicolon", ";", 0xBA}, {"Plus", "=", 0xBB}, {"Comma", ",", 0xBC}, {"Minus", "-", 0xBD},
      {"Period", ".", 0xBE}, {"Slash", "/", 0xBF}, {"Backtick", "`", 0xC0}, {"LBracket", "[", 0xDB}, {"Backslash", "\\", 0xDC},
      {"RBracket", "]", 0xDD}, {"Quote", "'", 0xDE}};
  for (const auto& name : kNames) {
    if (key != name.key) continue;
#if defined(_WIN32)
    if (name.code) {
      const auto typed = MapVirtualKeyW(UINT(name.code), MAPVK_VK_TO_CHAR) & 0xFFFF;
      const auto letter = uint32_t(reinterpret_cast<uintptr_t>(CharUpperW(reinterpret_cast<LPWSTR>(uintptr_t(typed)))));
      if (letter > 32 && letter < 127) return std::string(1, char(letter));
      if (letter >= 0xA1 && letter < 0x100) return {char(0xC0 | letter >> 6), char(0x80 | (letter & 63))};
    }
#endif
    return name.cap;
  }
  return key;
}

namespace detail {
// Text centered in a box, made smaller when it does not fit.
inline void Text(ImDrawList* d, const char* text, ImVec2 c, float width, float size, ImU32 color) {
  ImFont* font = ImGui::GetFont();
  ImVec2 t = font->CalcTextSizeA(size, FLT_MAX, 0, text);
  if (t.x > width && t.x > 0) {
    size *= width / t.x;
    t = font->CalcTextSizeA(size, FLT_MAX, 0, text);
  }
  d->AddText(font, size, ImVec2(std::round(c.x - t.x / 2), std::round(c.y - t.y / 2)), color, text);
}
inline float Width(const char* text, float size) { return ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, text).x; }
// A filled arrow head pointing to (dx, dy).
inline void Arrow(ImDrawList* d, ImVec2 c, float r, float dx, float dy, ImU32 color) {
  const ImVec2 tip(c.x + dx * r, c.y + dy * r), back(c.x - dx * r * .6f, c.y - dy * r * .6f);
  const ImVec2 side(dy * r, -dx * r);
  // Clockwise on screen, as ImGui's anti-aliasing wants.
  d->AddTriangleFilled(tip, ImVec2(back.x - side.x, back.y - side.y), ImVec2(back.x + side.x, back.y + side.y), color);
}
inline bool Direction(const std::string& key, float& dx, float& dy) {
  dx = key == "Left" ? -1.f : key == "Right" ? 1.f : 0.f;
  dy = key == "Up" ? -1.f : key == "Down" ? 1.f : 0.f;
  return dx != 0 || dy != 0;
}
}  // namespace detail

// A key of the keyboard; `key` as in the engine's list, or any short text. Returns its width.
// With no draw list it only measures. `widest`: the text is made smaller to fit in this width.
inline float DrawKey(ImDrawList* d, const std::string& key, float x, float cy, float h, float widest = FLT_MAX) {
  float dx, dy;
  const bool arrow = detail::Direction(key, dx, dy);
  const std::string cap = KeyCap(key);
  const float size = h * .62f, w = std::min(arrow ? h : std::max(h, detail::Width(cap.c_str(), size) + h * .55f), widest);
  if (!d) return w;
  const ImVec2 a(x, cy - h / 2), b(x + w, cy + h / 2);
  const float r = h * .2f;
  constexpr ImU32 ink = IM_COL32(12, 22, 36, 255);
  d->AddRectFilled(a, b, IM_COL32(150, 166, 184, 255), r);
  d->AddRectFilled(a, ImVec2(b.x, b.y - h * .11f), IM_COL32(238, 244, 250, 255), r);
  const ImVec2 c(x + w / 2, cy - h * .055f);
  if (arrow) detail::Arrow(d, c, h * .24f, dx, dy, ink);
  else detail::Text(d, cap.c_str(), c, widest == FLT_MAX ? w : w - h * .3f, size, ink);
  return w;
}

// A button of a controller, as the family shows it. Returns its width; with no draw list it only measures.
inline float DrawPad(ImDrawList* d, Kind kind, Button button, float x, float cy, float h) {
  const bool sony = kind == kPlayStation, nintendo = kind == kNintendo;
  constexpr ImU32 dark = IM_COL32(27, 31, 40, 255), white = IM_COL32(245, 248, 252, 255), rim = IM_COL32(176, 190, 206, 255);
  const float line = std::max(1.2f, h * .07f);
  const char* label = nullptr;
  switch (button) {
    case Button::LB: label = sony ? "L1" : nintendo ? "L" : "LB"; break;
    case Button::RB: label = sony ? "R1" : nintendo ? "R" : "RB"; break;
    case Button::LT: label = sony ? "L2" : nintendo ? "ZL" : "LT"; break;
    case Button::RT: label = sony ? "R2" : nintendo ? "ZR" : "RT"; break;
    case Button::Start: label = sony ? "OPTIONS" : nullptr; break;
    case Button::Back: label = sony ? "SHARE" : nullptr; break;
    default: break;
  }
  if (label) {
    const bool word = std::strlen(label) > 2, trigger = button == Button::LT || button == Button::RT;
    const float size = h * (word ? .46f : .56f), w = word ? detail::Width(label, size) + h * .5f : h * 1.3f;
    if (!d) return w;
    const float half = h * (trigger ? .48f : .39f);
    const ImVec2 a(x, cy - half), b(x + w, cy + half);
    // Triggers are round at the top, as seen from the front.
    const float r = trigger ? h * .3f : h * .2f;
    const ImDrawFlags corners = trigger ? ImDrawFlags_RoundCornersTop : ImDrawFlags_RoundCornersAll;
    d->AddRectFilled(a, b, dark, r, corners);
    d->AddRect(a, b, rim, r, corners, line);
    detail::Text(d, label, ImVec2(x + w / 2, cy), w - h * .3f, size, white);
    return w;
  }
  if (!d) return h;
  const ImVec2 c(x + h / 2, cy);
  const float r = h * .5f - line * .5f;
  d->AddCircleFilled(c, r, dark, 40);
  if (button >= Button::StickLeft) {
    const float dx = button == Button::StickLeft ? -1.f : button == Button::StickRight ? 1.f : 0.f;
    const float dy = button == Button::StickUp ? -1.f : button == Button::StickDown ? 1.f : 0.f;
    d->AddCircle(c, r, rim, 40, line);
    d->AddCircleFilled(ImVec2(c.x - dx * r * .28f, c.y - dy * r * .28f), r * .42f, IM_COL32(112, 126, 146, 255), 32);
    detail::Arrow(d, ImVec2(c.x + dx * r * .5f, c.y + dy * r * .5f), r * .36f, dx, dy, white);
    return h;
  }
  d->AddCircle(c, r, rim, 40, line);
  if (button == Button::Start || button == Button::Back) {
    const bool start = button == Button::Start;
    const float s = r * .46f;
    if (nintendo) {
      d->AddLine(ImVec2(c.x - s, c.y), ImVec2(c.x + s, c.y), white, line * 1.3f);
      if (start) d->AddLine(ImVec2(c.x, c.y - s), ImVec2(c.x, c.y + s), white, line * 1.3f);
    } else if (start) {
      for (int i = -1; i <= 1; ++i) d->AddLine(ImVec2(c.x - s, c.y + i * s * .75f), ImVec2(c.x + s, c.y + i * s * .75f), white, line);
    } else {
      const float q = s * .62f, off = s * .38f;
      d->AddRect(ImVec2(c.x - off - q, c.y - off - q), ImVec2(c.x - off + q, c.y - off + q), white, 0, 0, line);
      d->AddRectFilled(ImVec2(c.x + off - q, c.y + off - q), ImVec2(c.x + off + q, c.y + off + q), dark);
      d->AddRect(ImVec2(c.x + off - q, c.y + off - q), ImVec2(c.x + off + q, c.y + off + q), white, 0, 0, line);
    }
    return h;
  }
  if (sony) {
    const float s = r * .44f, w = line * 1.25f;
    if (button == Button::A) {
      constexpr ImU32 blue = IM_COL32(125, 171, 242, 255);
      d->AddLine(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), blue, w);
      d->AddLine(ImVec2(c.x - s, c.y + s), ImVec2(c.x + s, c.y - s), blue, w);
    } else if (button == Button::B) {
      d->AddCircle(c, s * 1.1f, IM_COL32(255, 107, 107, 255), 32, w);
    } else if (button == Button::X) {
      d->AddRect(ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), IM_COL32(242, 143, 204, 255), 0, 0, w);
    } else {
      d->AddTriangle(ImVec2(c.x, c.y - s * 1.2f), ImVec2(c.x + s * 1.1f, c.y + s * .7f), ImVec2(c.x - s * 1.1f, c.y + s * .7f),
                     IM_COL32(77, 217, 173, 255), w);
    }
    return h;
  }
  // The game reads positions: what it calls A is the lower button, marked B on a Nintendo controller.
  const int i = int(button);
  static constexpr const char* kXboxNames[] = {"A", "B", "X", "Y"};
  static constexpr const char* kNintendoNames[] = {"B", "A", "Y", "X"};
  static constexpr ImU32 kColors[] = {IM_COL32(112, 208, 92, 255), IM_COL32(255, 104, 96, 255), IM_COL32(98, 164, 255, 255),
                                      IM_COL32(250, 204, 66, 255)};
  detail::Text(d, nintendo ? kNintendoNames[i] : kXboxNames[i], c, h, h * .66f, nintendo ? white : kColors[i]);
  return h;
}

// A button of the controller, or the key that does the same when the keyboard is the one shown.
inline float Draw(ImDrawList* d, Kind kind, Button button, const char* key, float x, float cy, float h) {
  return kind == kKeyboard ? DrawKey(d, key, x, cy, h) : DrawPad(d, kind, button, x, cy, h);
}

inline int Choice(const std::string& value) { return std::clamp(std::atoi(value.c_str()), 0, int(kKindCount) - 1); }

}  // namespace ht::buttons
