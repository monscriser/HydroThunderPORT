#pragma once
// Launcher "Controls" tab: keyboard keys for every pad button the game uses.
//
// The keyboard driver (SDK MnkInputDriver) already maps keys to pad buttons through the
// keybind_* cvars; players could not see or change them (jump on X and brake on Q were
// unknown). Each action holds up to two keys, saved as the cvar's comma list ("Q,C").
// Assigning a key that another action uses swaps the two, so one key never presses two
// buttons. Only names the engine parses are offered (rex::ui::ParseVirtualKey), and only
// keys that fire alone: bare Shift/Ctrl/Alt never match a bind, F1-F12 belong to the
// overlays, Escape cancels the capture.

#include <imgui.h>
#include <imgui_internal.h>
#include <rex/cvar.h>

#include "ht_button_icons.h"
#include "ht_launcher_view.h"
#include "ht_theme.h"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

namespace ht::keys {

struct Action {
  const char* cvar;
  buttons::Button button;  // of the controller, shown beside the action
  const char* fallback;  // package default (data/hydrothunder.toml)
  const char* pt;
  const char* en;
  const char* es;
};

inline constexpr Action kActions[] = {
    {"keybind_right_trigger", buttons::Button::RT, "E", "Acelerar", "Throttle", "Acelerar"},
    {"keybind_left_trigger", buttons::Button::LT, "Q", "Frear", "Brake", "Frenar"},
    {"keybind_a", buttons::Button::A, "Space", "Impulso / confirmar", "Boost / confirm", "Impulso / confirmar"},
    {"keybind_x", buttons::Button::X, "X", "Pulo", "Jump", "Salto"},
    {"keybind_lstick_left", buttons::Button::StickLeft, "A,Left", "Virar para a esquerda", "Steer left", "Girar a la izquierda"},
    {"keybind_lstick_right", buttons::Button::StickRight, "D,Right", "Virar para a direita", "Steer right", "Girar a la derecha"},
    {"keybind_lstick_up", buttons::Button::StickUp, "W,Up", "Para cima (menus)", "Up (menus)", "Arriba (menus)"},
    {"keybind_lstick_down", buttons::Button::StickDown, "S,Down", "Para baixo (menus)", "Down (menus)", "Abajo (menus)"},
    {"keybind_b", buttons::Button::B, "Backspace", "Voltar", "Back", "Volver"},
    {"keybind_y", buttons::Button::Y, "Y", "Botão Y", "Y button", "Botón Y"},
    {"keybind_start", buttons::Button::Start, "Return", "Start / pausa", "Start / pause", "Start / pausa"},
    {"keybind_back", buttons::Button::Back, "Tab", "Back / Select", "Back / Select", "Back / Select"},
    {"keybind_left_shoulder", buttons::Button::LB, "F", "LB", "LB", "LB"},
    {"keybind_right_shoulder", buttons::Button::RB, "R", "RB", "RB", "RB"},
};
inline constexpr int kActionCount = int(std::size(kActions));

// ImGui key -> engine key name (same spelling as rex::ui::ParseVirtualKey).
inline constexpr std::pair<ImGuiKey, const char*> kCapturable[] = {
    {ImGuiKey_A, "A"}, {ImGuiKey_B, "B"}, {ImGuiKey_C, "C"}, {ImGuiKey_D, "D"}, {ImGuiKey_E, "E"},
    {ImGuiKey_F, "F"}, {ImGuiKey_G, "G"}, {ImGuiKey_H, "H"}, {ImGuiKey_I, "I"}, {ImGuiKey_J, "J"},
    {ImGuiKey_K, "K"}, {ImGuiKey_L, "L"}, {ImGuiKey_M, "M"}, {ImGuiKey_N, "N"}, {ImGuiKey_O, "O"},
    {ImGuiKey_P, "P"}, {ImGuiKey_Q, "Q"}, {ImGuiKey_R, "R"}, {ImGuiKey_S, "S"}, {ImGuiKey_T, "T"},
    {ImGuiKey_U, "U"}, {ImGuiKey_V, "V"}, {ImGuiKey_W, "W"}, {ImGuiKey_X, "X"}, {ImGuiKey_Y, "Y"},
    {ImGuiKey_Z, "Z"}, {ImGuiKey_0, "0"}, {ImGuiKey_1, "1"}, {ImGuiKey_2, "2"}, {ImGuiKey_3, "3"},
    {ImGuiKey_4, "4"}, {ImGuiKey_5, "5"}, {ImGuiKey_6, "6"}, {ImGuiKey_7, "7"}, {ImGuiKey_8, "8"},
    {ImGuiKey_9, "9"}, {ImGuiKey_Space, "Space"}, {ImGuiKey_Enter, "Return"},
    {ImGuiKey_Backspace, "Backspace"}, {ImGuiKey_Tab, "Tab"}, {ImGuiKey_LeftArrow, "Left"},
    {ImGuiKey_RightArrow, "Right"}, {ImGuiKey_UpArrow, "Up"}, {ImGuiKey_DownArrow, "Down"},
    {ImGuiKey_Insert, "Insert"}, {ImGuiKey_Delete, "Delete"}, {ImGuiKey_Home, "Home"},
    {ImGuiKey_End, "End"}, {ImGuiKey_PageUp, "PageUp"}, {ImGuiKey_PageDown, "PageDown"},
    {ImGuiKey_Minus, "Minus"}, {ImGuiKey_Equal, "Plus"}, {ImGuiKey_LeftBracket, "LBracket"},
    {ImGuiKey_RightBracket, "RBracket"}, {ImGuiKey_GraveAccent, "Backtick"},
    {ImGuiKey_Semicolon, "Semicolon"}, {ImGuiKey_Apostrophe, "Quote"}, {ImGuiKey_Comma, "Comma"},
    {ImGuiKey_Period, "Period"}, {ImGuiKey_Slash, "Slash"}, {ImGuiKey_Backslash, "Backslash"},
};

// Two key slots per action; an empty string is an unused slot.
using Binds = std::array<std::array<std::string, 2>, kActionCount>;

inline Binds Parse(const std::array<std::string, kActionCount>& values) {
  Binds binds{};
  for (int i = 0; i < kActionCount; ++i) {
    std::string v = values[i];
    v.erase(std::remove(v.begin(), v.end(), '"'), v.end());
    int slot = 0;
    size_t start = 0;
    while (start <= v.size() && slot < 2) {
      const size_t comma = v.find(',', start);
      std::string token = v.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
      while (!token.empty() && token.front() == ' ') token.erase(0, 1);
      while (!token.empty() && token.back() == ' ') token.pop_back();
      if (!token.empty()) binds[i][slot++] = token;
      if (comma == std::string::npos) break;
      start = comma + 1;
    }
  }
  return binds;
}

inline Binds Load() {
  std::array<std::string, kActionCount> values;
  for (int i = 0; i < kActionCount; ++i) {
    values[i] = rex::cvar::GetFlagByName(kActions[i].cvar);
    if (values[i].empty()) values[i] = kActions[i].fallback;
  }
  return Parse(values);
}

inline Binds Defaults() {
  std::array<std::string, kActionCount> values;
  for (int i = 0; i < kActionCount; ++i) values[i] = kActions[i].fallback;
  return Parse(values);
}

// The cvar text for one action: "\"A,Left\"" (quoted for the toml).
inline std::string Value(const Binds& binds, int action) {
  std::string out;
  for (const auto& key : binds[action]) {
    if (key.empty()) continue;
    if (!out.empty()) out += ',';
    out += key;
  }
  return "\"" + out + "\"";
}

// Puts 'key' in (action, slot). Whoever held 'key' gets this slot's previous key, so
// the two actions swap instead of sharing a key.
inline void Assign(Binds& binds, int action, int slot, const std::string& key) {
  const std::string previous = binds[action][slot];
  for (int i = 0; i < kActionCount; ++i) {
    for (int s = 0; s < 2; ++s) {
      if ((i != action || s != slot) && binds[i][s] == key) binds[i][s] = previous;
    }
  }
  binds[action][slot] = key;
  for (auto& slots : binds) {
    if (slots[0].empty() && !slots[1].empty()) std::swap(slots[0], slots[1]);
    if (slots[0] == slots[1]) slots[1].clear();
  }
}

// Friendly label of an engine key name for the launcher (ASCII, like the rest of it).
inline std::string Label(const std::string& key, int lang) {
  struct Name { const char *key, *pt, *en, *es; };
  static constexpr Name kNames[] = {
      {"Space", "Espaço", "Space", "Espacio"}, {"Return", "Enter", "Enter", "Enter"},
      {"Backspace", "Backspace", "Backspace", "Retroceso"}, {"Left", "Seta esquerda", "Left arrow", "Flecha izquierda"},
      {"Right", "Seta direita", "Right arrow", "Flecha derecha"}, {"Up", "Seta cima", "Up arrow", "Flecha arriba"},
      {"Down", "Seta baixo", "Down arrow", "Flecha abajo"},
  };
  for (const auto& n : kNames) {
    if (key == n.key) return lang == 1 ? n.en : lang == 2 ? n.es : n.pt;
  }
  return buttons::KeyCap(key);
}

// Waiting for a key: which action/slot, or -1.
struct Capture {
  int action = -1;
  int slot = 0;
};

// Returns the engine name of a key pressed this frame (nullptr if none), and sets
// 'cancel' on Escape or on the controller's B.
inline const char* PressedKey(bool& cancel) {
  cancel = ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
  for (const auto& [key, name] : kCapturable) {
    if (ImGui::IsKeyPressed(key, false)) return name;
  }
  return nullptr;
}

// The drawn keyboard and the table of keys, in the launcher. A new key is typed or picked on the
// drawing, with the mouse or a controller.
class Editor {
 public:
  bool waiting() const { return capture_.action >= 0; }
  void Cancel() {
    capture_.action = -1;
    RestoreNav();
  }
  // Returns true when a key changed. `lang`: 0 pt, 1 en, 2 es. `pad`: the family of controller shown beside the actions.
  bool Draw(Binds& binds, int lang, float scale, buttons::Kind pad) {
    const auto tr = [lang](const char* pt, const char* en, const char* es) { return lang == 1 ? en : lang == 2 ? es : pt; };
    bool changed = false;
    ImGuiIO& io = ImGui::GetIO();
    // While waiting for a key, keyboard navigation is off: otherwise Space/Enter would
    // also press the focused button and start a new capture.
    if (waiting()) {
      if (!nav_saved_) {
        nav_was_on_ = (io.ConfigFlags & ImGuiConfigFlags_NavEnableKeyboard) != 0;
        nav_saved_ = true;
      }
      io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
      bool cancel = false;
      if (const char* key = PressedKey(cancel)) {
        Use(binds, key);
        changed = true;
      } else if (cancel) {
        Stop();
      }
    } else {
      RestoreNav();
    }
    ImGui::Spacing();
    changed |= DrawMap(binds, lang, scale);
    if (ImGui::BeginTable("##binds", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
      const float icon = ImGui::GetFontSize() * 1.35f;
      ImGui::TableSetupColumn(tr("Ação", "Action", "Acción"), ImGuiTableColumnFlags_WidthStretch, 1.6f);
      ImGui::TableSetupColumn(tr("Tecla", "Key", "Tecla"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
      ImGui::TableSetupColumn(tr("Alternativa", "Alternative", "Alternativa"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
      // Plain text: ImGui's own header row is a stop for the keyboard and the controller.
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (int i = 0; i < ImGui::TableGetColumnCount(); ++i) {
      ImGui::TableSetColumnIndex(i);
      ImGui::TextUnformatted(ImGui::TableGetColumnName(i));
    }
      for (int i = 0; i < kActionCount; ++i) {
        const auto& action = kActions[i];
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        buttons::DrawPad(ImGui::GetWindowDrawList(), pad, action.button,
                         at.x + (icon * 2.6f - buttons::DrawPad(nullptr, pad, action.button, 0, 0, icon)) / 2,
                         at.y + ImGui::GetFrameHeight() / 2, icon);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + icon * 3);
        ImGui::TextUnformatted(tr(action.pt, action.en, action.es));
        for (int slot = 0; slot < 2; ++slot) {
          ImGui::TableNextColumn();
          ImGui::PushID(i * 2 + slot);
          const bool here = capture_.action == i && capture_.slot == slot;
          const std::string label = (here ? std::string(tr("Aperte uma tecla...", "Press a key...", "Pulsa una tecla..."))
                                     : binds[i][slot].empty() ? std::string("-") : Label(binds[i][slot], lang)) + "###key";
          if (here) ImGui::PushStyleColor(ImGuiCol_Button, theme::kPrimary);
          if (return_to_ == i * 2 + slot) {
            ImGui::SetKeyboardFocusHere();
            return_to_ = -1;
          }
          if (ImGui::Button(label.c_str(), ImVec2(slot == 0 ? -1 : -40 * scale, 0)) && !waiting()) Start(binds, i, slot);
          if (here) ImGui::PopStyleColor();
          if (slot == 1 && !binds[i][1].empty()) {
            ImGui::SameLine();
            if (ImGui::SmallButton("x") && !waiting()) {
              binds[i][1].clear();
              changed = true;
            }
          }
          ImGui::PopID();
        }
      }
      ImGui::EndTable();
    }
    ImGui::Spacing();
    if (theme::Button(tr("Restaurar padrão###keys_default", "Restore defaults###keys_default", "Restaurar valores###keys_default"),
                      ImVec2(0, 32 * scale), false) && !waiting()) {
      binds = Defaults();
      changed = true;
    }
    return changed;
  }

 private:
  static bool ByPad() {
    const auto* g = ImGui::GetCurrentContext();
    return g->NavCursorVisible && g->NavInputSource == ImGuiInputSource_Gamepad;
  }
  void Start(const Binds& binds, int action, int slot) {
    capture_ = {action, slot};
    // A controller cannot type the key: it goes to the drawing to pick one.
    by_pad_ = ByPad();
    if (by_pad_) focus_ = binds[action][slot].empty() ? "G" : binds[action][slot];
  }
  void Stop() {
    if (by_pad_ && capture_.action >= 0) return_to_ = capture_.action * 2 + capture_.slot;
    by_pad_ = false;
    capture_.action = -1;
  }
  void Use(Binds& binds, const char* key) {
    Assign(binds, capture_.action, capture_.slot, key);
    Stop();
  }

  // Keys in use are blue. A click on one starts changing it; while a new key is awaited, a click picks it.
  bool DrawMap(Binds& binds, int lang, float scale) {
    const auto tr = [lang](const char* pt, const char* en, const char* es) { return lang == 1 ? en : lang == 2 ? es : pt; };
    struct Key {
      const char* name;  // nullptr: a key the game cannot use, with its text in `cap`
      float units = 1;
      const char* cap = nullptr;
    };
    static constexpr Key row0[] = {{"Backtick"}, {"1"}, {"2"}, {"3"}, {"4"}, {"5"}, {"6"}, {"7"}, {"8"}, {"9"}, {"0"}, {"Minus"}, {"Plus"}, {"Backspace", 2}};
    static constexpr Key row1[] = {{"Tab", 1.5f}, {"Q"}, {"W"}, {"E"}, {"R"}, {"T"}, {"Y"}, {"U"}, {"I"}, {"O"}, {"P"}, {"LBracket"}, {"RBracket"}, {"Backslash", 1.5f}};
    static constexpr Key row2[] = {{nullptr, 1.75f, "Caps"}, {"A"}, {"S"}, {"D"}, {"F"}, {"G"}, {"H"}, {"J"}, {"K"}, {"L"}, {"Semicolon"}, {"Quote"}, {"Return", 2.25f}};
    static constexpr Key row3[] = {{nullptr, 2.25f, "Shift"}, {"Z"}, {"X"}, {"C"}, {"V"}, {"B"}, {"N"}, {"M"}, {"Comma"}, {"Period"}, {"Slash"}, {nullptr, 2.75f, "Shift"}};
    static constexpr Key row4[] = {{nullptr, 1.5f, "Ctrl"}, {nullptr, 1.25f, ""}, {nullptr, 1.25f, "Alt"}, {"Space", 7}, {nullptr, 1.25f, "Alt"}, {nullptr, 1.25f, ""}, {nullptr, 1.5f, "Ctrl"}};
    static constexpr Key side0[] = {{"Insert"}, {"Home"}, {"PageUp"}}, side1[] = {{"Delete"}, {"End"}, {"PageDown"}};
    static constexpr Key up[] = {{"Up"}}, arrows[] = {{"Left"}, {"Down"}, {"Right"}};

    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float unit = std::min(ImGui::GetContentRegionAvail().x / 18.35f, 46 * scale), gap = std::max(2.f, unit * .09f);
    const float stride = unit * .88f;
    auto* d = ImGui::GetWindowDrawList();
    const char* picked = nullptr;
    const char* pointed = nullptr;
    ImGui::PushID("map");
    const auto row = [&](const auto& keys, float x, int line) {
      for (const Key& key : keys) {
        const ImVec2 a(origin.x + x * unit, origin.y + line * stride), size(key.units * unit - gap, stride - gap), b(a.x + size.x, a.y + size.y);
        x += key.units;
        const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2);
        const float r = unit * .14f, font = stride * .44f;
        if (!key.name) {
          d->AddRectFilled(a, b, IM_COL32(16, 26, 40, 150), r);
          buttons::detail::Text(d, key.cap, c, size.x - gap, font * .85f, IM_COL32(110, 126, 146, 255));
          continue;
        }
        int action = -1, slot = 0;
        for (int i = 0; i < kActionCount * 2; ++i)
          if (binds[i / 2][i % 2] == key.name) action = i / 2, slot = i % 2;
        ImGui::SetCursorScreenPos(a);
        if (!focus_.empty() && focus_ == key.name) {
          ImGui::SetKeyboardFocusHere();
          focus_.clear();
        }
        if (launcher_view::HitArea(key.name, size)) {
          if (waiting()) picked = key.name;
          else if (action >= 0) Start(binds, action, slot);
        }
        const bool focused = ImGui::IsItemFocused() && ImGui::GetCurrentContext()->NavCursorVisible, hot = ImGui::IsItemHovered() || focused;
        if (hot) pointed = key.name;
        const bool changing = waiting() && action == capture_.action && slot == capture_.slot;
        const ImVec4 fill = changing ? theme::kAttention : action >= 0 ? (hot ? theme::kPrimaryHover : theme::kPrimary) : hot ? theme::kSecondaryHover : theme::kSecondary;
        d->AddRectFilled(a, b, ImGui::GetColorU32(fill), r);
        d->AddRect(a, b, ImGui::GetColorU32(focused ? theme::kFocus : theme::kSecondaryBorder), r, 0, focused ? std::max(2.f, 2 * scale) : 1.f);
        const ImU32 ink = changing ? IM_COL32(12, 22, 36, 255) : ImGui::GetColorU32(action >= 0 || waiting() ? theme::kText : theme::kTextMuted);
        float dx, dy;
        if (buttons::detail::Direction(key.name, dx, dy)) buttons::detail::Arrow(d, c, stride * .2f, dx, dy, ink);
        else buttons::detail::Text(d, key.units >= 7 ? Label(key.name, lang).c_str() : buttons::KeyCap(key.name).c_str(), c, size.x - gap, font, ink);
      }
    };
    row(row0, 0, 0);
    row(row1, 0, 1);
    row(row2, 0, 2);
    row(row3, 0, 3);
    row(row4, 0, 4);
    row(side0, 15.35f, 0);
    row(side1, 15.35f, 1);
    row(up, 16.35f, 3);
    row(arrows, 15.35f, 4);
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + 5 * stride + gap));
    // One line that says what the key under the pointer does, or what is awaited.
    std::string text = tr("As teclas em azul têm uma ação. Clique numa delas para trocar.", "Blue keys have an action. Click one to change it.",
                          "Las teclas en azul tienen una acción. Haz clic en una para cambiarla.");
    const auto name = [&](int action) { return tr(kActions[action].pt, kActions[action].en, kActions[action].es); };
    if (waiting()) {
      text = std::string(name(capture_.action)) + ": " + tr("aperte a nova tecla ou escolha no desenho. Esc cancela.", "press the new key or pick it on the drawing. Esc cancels.",
                                                              "pulsa la nueva tecla o elígela en el dibujo. Esc cancela.");
    } else if (pointed) {
      for (int i = 0; i < kActionCount * 2; ++i)
        if (binds[i / 2][i % 2] == pointed) text = Label(pointed, lang) + ": " + name(i / 2);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, waiting() ? theme::kAttention : theme::kTextMuted);
    ImGui::TextWrapped("%s", text.c_str());
    ImGui::PopStyleColor();
    if (picked) Use(binds, picked);
    return picked != nullptr;
  }

  void RestoreNav() {
    if (nav_saved_ && nav_was_on_) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    nav_saved_ = false;
  }
  Capture capture_;
  bool nav_saved_ = false, nav_was_on_ = false, by_pad_ = false;
  int return_to_ = -1;   // table button that gets the focus back
  std::string focus_;    // key of the drawing that gets the focus
};

}  // namespace ht::keys
