// The buttons the game itself shows (menus, help bars, "press start"), as the player's device has them (A10).
//
// The game's pictures are Xbox buttons. For a PlayStation or Nintendo controller, or the keyboard, the icons of
// ht_button_icons.h are drawn here, once, into DDS files in the settings folder; the renderer shows them in place of
// the game's textures (native_x_renderer_button_icons). Nothing of the game is changed, and Xbox is the original.
#pragma once
#include <SDL3/SDL_init.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "ht_button_icons.h"

namespace ht::game_icons {

struct Picture {
  const char* texture;  // the renderer's name: a hash of the game's picture, its size and format
  const char* key;      // the setting with the key that does the same
  const char* key2;     // the direction pad shows two
  buttons::Button button;
  float x, y, height;  // centre and height of the drawing, in parts of the picture (measured on the originals)
};
// UI/ButtonAccept, ButtonCancel, Button_X, _Y, _LB, _RB, _LT, _RT, _Start, _Back, _Dpad and _Dpad_LR of Base.apf.
inline constexpr Picture kPictures[] = {
    {"b409a427f020d998_32x32_argb", "keybind_a", nullptr, buttons::Button::A, .469f, .484f, .69f},
    {"2857b4dcceb57e69_32x32_argb", "keybind_b", nullptr, buttons::Button::B, .469f, .484f, .69f},
    {"fecdaef7c63f145d_32x32_argb", "keybind_x", nullptr, buttons::Button::X, .469f, .484f, .69f},
    {"04b6481404001424_32x32_argb", "keybind_y", nullptr, buttons::Button::Y, .469f, .484f, .69f},
    {"79a7c8f28fabb499_32x32_argb", "keybind_left_shoulder", nullptr, buttons::Button::LB, .484f, .484f, .69f},
    {"8e3ea7ffe2d66dfc_32x32_argb", "keybind_right_shoulder", nullptr, buttons::Button::RB, .484f, .484f, .69f},
    {"8b0a36ebada6a5c8_32x32_argb", "keybind_left_trigger", nullptr, buttons::Button::LT, .5f, .5f, .67f},
    {"53f57db58dfadfc8_32x32_argb", "keybind_right_trigger", nullptr, buttons::Button::RT, .5f, .5f, .67f},
    {"41a2e756303a8240_32x32_argb", "keybind_start", nullptr, buttons::Button::Start, .484f, .5f, .69f},
    {"2de59fd310abff18_64x64_argb", "keybind_back", nullptr, buttons::Button::Back, .516f, .5f, .69f},
    {"73a2c3ef00336527_32x32_argb", "keybind_lstick_up", "keybind_lstick_down", buttons::Button::StickUp, .5f, .469f, .42f},
    {"a1d8598f46759fd9_32x32_argb", "keybind_lstick_left", "keybind_lstick_right", buttons::Button::StickLeft, .53f, .5f, .46f}};

// The key to show for a setting such as "W,Up": the arrow when the menus are the subject, else the first one.
inline std::string KeyOf(const std::string& bind, bool arrow = false) {
  std::string first, key;
  for (size_t i = 0; i <= bind.size(); ++i) {
    if (i < bind.size() && bind[i] != ',') {
      if (bind[i] != ' ') key += bind[i];
      continue;
    }
    if (const size_t plus = key.rfind('+'); plus != std::string::npos) key.erase(0, plus + 1);
    float dx, dy;
    if (arrow && buttons::detail::Direction(key, dx, dy)) return key;
    if (first.empty()) first = key;
    key.clear();
  }
  return first;
}

// What ImGui drew, as pixels: B, G, R, A, the order in which the renderer keeps the game's 32-bit pictures.
inline std::vector<uint8_t> Rasterize(const ImDrawData& data, const ImTextureData& atlas, int size, int samples) {
  const int side = size * samples;
  std::vector<float> picture(size_t(side) * side * 4);  // colour already multiplied by opacity
  const auto coverage = [&](float u, float v) {
    const float x = u * atlas.Width - .5f, y = v * atlas.Height - .5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const auto at = [&](int px, int py) {
      px = std::clamp(px, 0, atlas.Width - 1);
      py = std::clamp(py, 0, atlas.Height - 1);
      return atlas.Pixels[(size_t(py) * atlas.Width + px + 1) * atlas.BytesPerPixel - 1] / 255.f;
    };
    const float fx = x - x0, fy = y - y0;
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
  };
  for (const ImDrawList* list : data.CmdLists) {
    for (const ImDrawCmd& command : list->CmdBuffer) {
      for (unsigned i = 0; i + 2 < command.ElemCount; i += 3) {
        const ImDrawVert* v[3];
        for (int n = 0; n < 3; ++n) v[n] = &list->VtxBuffer[int(command.VtxOffset + list->IdxBuffer[int(command.IdxOffset + i + n)])];
        const ImVec2 a = v[0]->pos, b = v[1]->pos, c = v[2]->pos;
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-6f) continue;
        const int left = std::max(int(std::floor(std::min({a.x, b.x, c.x}))), 0), right = std::min(int(std::ceil(std::max({a.x, b.x, c.x}))), side);
        const int top = std::max(int(std::floor(std::min({a.y, b.y, c.y}))), 0), bottom = std::min(int(std::ceil(std::max({a.y, b.y, c.y}))), side);
        // A pixel on an edge belongs to one of the two triangles that share it.
        const auto owns = [&](ImVec2 p, ImVec2 q, float w) {
          if (w != 0) return w > 0;
          const float dx = (q.x - p.x) * (area > 0 ? 1.f : -1.f), dy = (q.y - p.y) * (area > 0 ? 1.f : -1.f);
          return dy < 0 || (dy == 0 && dx > 0);
        };
        for (int y = top; y < bottom; ++y) {
          for (int x = left; x < right; ++x) {
            const float px = x + .5f, py = y + .5f;
            const float w0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) / area;
            const float w1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) / area;
            const float w2 = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area;
            if (!owns(b, c, w0) || !owns(c, a, w1) || !owns(a, b, w2)) continue;
            float color[4];
            for (int n = 0; n < 4; ++n)
              color[n] = (float(v[0]->col >> n * 8 & 255) * w0 + float(v[1]->col >> n * 8 & 255) * w1 + float(v[2]->col >> n * 8 & 255) * w2) / 255.f;
            const float alpha = std::clamp(color[3], 0.f, 1.f) * coverage(v[0]->uv.x * w0 + v[1]->uv.x * w1 + v[2]->uv.x * w2,
                                                                           v[0]->uv.y * w0 + v[1]->uv.y * w1 + v[2]->uv.y * w2);
            float* out = &picture[(size_t(y) * side + x) * 4];
            for (int n = 0; n < 3; ++n) out[n] = out[n] * (1 - alpha) + color[2 - n] * alpha;
            out[3] = out[3] * (1 - alpha) + alpha;
          }
        }
      }
    }
  }
  std::vector<uint8_t> result(size_t(size) * size * 4);
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      float sum[4]{};
      for (int j = 0; j < samples; ++j)
        for (int i = 0; i < samples; ++i)
          for (int n = 0; n < 4; ++n) sum[n] += picture[(size_t(y * samples + j) * side + x * samples + i) * 4 + n];
      uint8_t* out = &result[(size_t(y) * size + x) * 4];
      for (int n = 0; n < 3; ++n) out[n] = sum[3] > 0 ? uint8_t(std::lround(std::clamp(sum[n] / sum[3], 0.f, 1.f) * 255)) : 0;
      out[3] = uint8_t(std::lround(std::clamp(sum[3] / float(samples * samples), 0.f, 1.f) * 255));
    }
  }
  return result;
}

// An uncompressed DDS with every smaller level: the game shows these at a fraction of their size.
inline void Save(const std::filesystem::path& file, std::vector<uint8_t> level, int size) {
  std::array<uint32_t, 32> header{};
  header[0] = 0x20534444;  // "DDS "
  header[1] = 124;
  header[2] = 0x2100F;  // caps, height, width, pitch, pixel format, levels
  header[3] = header[4] = uint32_t(size);
  header[5] = uint32_t(size) * 4;
  header[19] = 32;
  header[20] = 0x41;  // RGB with alpha
  header[22] = 32;
  header[23] = 0xFF;
  header[24] = 0xFF00;
  header[25] = 0xFF0000;
  header[26] = 0xFF000000;
  header[27] = 0x401008;
  std::vector<uint8_t> data;
  for (int s = size;; s /= 2) {
    data.insert(data.end(), level.begin(), level.end());
    ++header[7];
    if (s == 1) break;
    std::vector<uint8_t> next(size_t(s / 2) * (s / 2) * 4);
    for (int y = 0; y < s / 2; ++y) {
      for (int x = 0; x < s / 2; ++x) {
        // Colour weighted by opacity, so that what is transparent around does not darken the edge.
        int alpha = 0, sum[3]{};
        for (const size_t at : {size_t(y * 2) * s + x * 2, size_t(y * 2) * s + x * 2 + 1, size_t(y * 2 + 1) * s + x * 2, size_t(y * 2 + 1) * s + x * 2 + 1}) {
          alpha += level[at * 4 + 3];
          for (int n = 0; n < 3; ++n) sum[n] += level[at * 4 + n] * level[at * 4 + 3];
        }
        uint8_t* out = &next[(size_t(y) * (s / 2) + x) * 4];
        for (int n = 0; n < 3; ++n) out[n] = uint8_t(alpha ? sum[n] / alpha : 0);
        out[3] = uint8_t(alpha / 4);
      }
    }
    level.swap(next);
  }
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(header.data()), sizeof(header));
  out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
  out.close();
  if (!out) throw std::runtime_error("Could not save the button icons.");
}

// The controller connected now, kAutomatic with none.
inline buttons::Kind Connected() {
  const bool ready = SDL_WasInit(SDL_INIT_GAMEPAD) != 0;
  if (!ready && !SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return buttons::kAutomatic;
  const buttons::Kind kind = buttons::Detector().Poll();
  if (!ready) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
  return kind;
}

// Draws what is missing or changed and returns the folder; empty when the game's own icons are the right ones.
// `setting`: reads a setting by name. To be called where ImGui is used, its context is put back.
template <class Setting>
std::filesystem::path Prepare(buttons::Kind kind, const Setting& setting, const std::filesystem::path& font, const std::filesystem::path& folder) {
  if (kind == buttons::kXbox || kind == buttons::kAutomatic) return {};
  std::string state = "1 " + std::to_string(int(kind));
  if (kind == buttons::kKeyboard)
    for (const Picture& picture : kPictures)
      for (const char* key : {picture.key, picture.key2})
        if (key) state += ' ' + buttons::KeyCap(KeyOf(setting(key), picture.key2 != nullptr));
  const auto complete = [&] {
    std::ifstream in(folder / "drawn.txt", std::ios::binary);
    if (std::string((std::istreambuf_iterator<char>(in)), {}) != state) return false;
    std::error_code error;
    for (const Picture& picture : kPictures) {
      const bool drawn = kind == buttons::kKeyboard || !picture.key2;
      if (std::filesystem::exists(folder / (std::string(picture.texture) + ".dds"), error) != drawn) return false;
    }
    return true;
  };
  if (complete()) return folder;
  if (!std::filesystem::is_regular_file(font)) throw std::runtime_error("The font of the button icons is missing.");
  std::filesystem::create_directories(folder);
  std::filesystem::remove(folder / "drawn.txt");

  constexpr int kSize = 128, kSamples = 4;
  struct Context {
    ImGuiContext *before = ImGui::GetCurrentContext(), *own = ImGui::CreateContext();
    Context() { ImGui::SetCurrentContext(own); }
    ~Context() {
      for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
        texture->SetTexID(ImTextureID_Invalid);
        texture->SetStatus(ImTextureStatus_Destroyed);
      }
      ImGui::DestroyContext(own);
      ImGui::SetCurrentContext(before);
    }
  } context;
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = io.LogFilename = nullptr;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  io.DisplaySize = ImVec2(kSize * kSamples, kSize * kSamples);
  io.Fonts->AddFontFromFileTTF(reinterpret_cast<const char*>(font.u8string().c_str()));
  for (const Picture& picture : kPictures) {
    const auto file = folder / (std::string(picture.texture) + ".dds");
    if (kind != buttons::kKeyboard && picture.key2) {  // the cross is the same on every controller: the game's own
      std::filesystem::remove(file);
      continue;
    }
    io.DeltaTime = 1 / 60.f;
    ImGui::NewFrame();
    ImDrawList* d = ImGui::GetForegroundDrawList();
    constexpr float kSide = kSize * kSamples;
    const float h = picture.height * kSide, x = picture.x * kSide, y = picture.y * kSide, most = kSide * .8f;  // the text beside it starts at the edge
    if (kind == buttons::kKeyboard) {
      const auto key = [&](const char* name, float cx, float cy, float widest) {
        const std::string cap = KeyOf(setting(name), picture.key2 != nullptr);
        if (cap.empty()) return;
        const float w = std::min(buttons::DrawKey(nullptr, cap, 0, 0, h), widest);
        cx = std::clamp(cx, w / 2, kSide - w / 2);
        buttons::DrawKey(d, cap, cx - w / 2, cy, h, widest);
      };
      const bool across = picture.button == buttons::Button::StickLeft;
      const float step = picture.key2 ? h * .54f : 0;
      key(picture.key, x - (across ? step : 0), y - (across ? 0 : step), across ? h : most);
      if (picture.key2) key(picture.key2, x + (across ? step : 0), y + (across ? 0 : step), across ? h : most);
    } else {
      const float w = buttons::DrawPad(nullptr, kind, picture.button, 0, 0, h), fit = std::min(1.f, most / w);
      buttons::DrawPad(d, kind, picture.button, std::clamp(x - w * fit / 2, 0.f, kSide - w * fit), y, h * fit);
    }
    ImGui::Render();
    for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
      if (texture->Status != ImTextureStatus_WantCreate && texture->Status != ImTextureStatus_WantUpdates) continue;
      texture->SetTexID(ImTextureID(1));
      texture->SetStatus(ImTextureStatus_OK);
    }
    Save(file, Rasterize(*ImGui::GetDrawData(), *io.Fonts->TexData, kSize, kSamples), kSize);
  }
  std::ofstream out(folder / "drawn.txt", std::ios::binary | std::ios::trunc);
  out << state;
  return folder;
}

}  // namespace ht::game_icons
