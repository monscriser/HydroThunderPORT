// One look for the launcher and the game's notices (A2): colors, fonts, sizes and measures.
//
// Change a color or a size here and every screen follows. The cards, the water scene and the layouts stay
// in their own files. Text colors keep at least 4.5:1 of contrast over the panels and over the primary blue.
#pragma once
#include <imgui.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ht::theme {

// ---- Colors -------------------------------------------------------------------------------------
// Hydro blue in three steps: normal, lighter under the mouse, darker while pressed.
inline constexpr ImVec4 kPrimary(.059f, .439f, .776f, 1), kPrimaryHover(.09f, .50f, .86f, 1),
    kPrimaryActive(.04f, .35f, .64f, 1);
// Marks, links and the selected item: bright enough to read over the dark panels.
inline constexpr ImVec4 kAccent(.298f, .765f, .969f, 1);
inline constexpr ImVec4 kSecondary(.071f, .247f, .400f, 1), kSecondaryHover(.094f, .314f, .498f, 1),
    kSecondaryActive(.12f, .38f, .59f, 1), kSecondaryBorder(.357f, .612f, .788f, .8f);
inline constexpr ImVec4 kText(.94f, .97f, 1.f, 1), kTextMuted(.745f, .831f, .902f, 1), kTextDisabled(.50f, .58f, .67f, 1);
inline constexpr ImVec4 kReady(.30f, .86f, .62f, 1), kAttention(1.f, .70f, .30f, 1), kError(1.f, .50f, .42f, 1);
inline constexpr ImVec4 kWindow(.035f, .060f, .095f, 1), kCard(.05f, .13f, .21f, .62f), kCardBorder(.18f, .34f, .50f, .85f);
inline constexpr ImVec4 kField(.047f, .200f, .329f, 1), kFieldHover(.07f, .27f, .43f, 1), kFieldActive(.08f, .32f, .51f, 1);
inline constexpr ImVec4 kRow(.06f, .27f, .47f, 1), kRowHover(.07f, .36f, .62f, 1), kRowActive(.05f, .42f, .72f, 1);
inline constexpr ImVec4 kPopup(.05f, .08f, .12f, .98f), kDim(0, 0, 0, .55f);
// Keyboard and controller focus: the same white outline on every control.
inline constexpr ImVec4 kFocus(1.f, 1.f, 1.f, .92f);

// ---- Fonts --------------------------------------------------------------------------------------
// Barlow (SIL Open Font License), three cuts. Any of them may be missing: the next one takes its place.
struct Fonts {
  ImFont* body = nullptr;      // help and other small text
  ImFont* controls = nullptr;  // options, buttons and section titles; the default
  ImFont* display = nullptr;   // page titles and PLAY
};
inline Fonts& GetFonts() {
  static Fonts fonts;
  return fonts;
}

// Sizes in px at scale 1. The launcher bakes exactly these.
inline constexpr float kSizeBadge = 13, kSizeSmall = 14.5f, kSizeBody = 16, kSizeTitle = 19, kSizePlay = 23, kSizePage = 26,
                       kSizeHero = 40, kSizeName = 22;  // the last one with the cut of the controls
inline constexpr float kSizes[] = {kSizeBadge, kSizeSmall, kSizeBody, kSizeTitle, kSizePlay, kSizePage, kSizeHero};
// Size of the text in the game (notices), before its scale.
inline constexpr float kSizeGame = 18;

// The cut for a size, so a screen asks only for the size.
inline ImFont* FontFor(float size) {
  const Fonts& fonts = GetFonts();
  return size <= kSizeSmall ? fonts.body : size >= kSizePlay ? fonts.display : fonts.controls;
}
inline void PushSize(float size) { ImGui::PushFont(FontFor(size), size); }

// The language the fonts in use can write (translations/port-<locale>.txt), or "" for the three of the port.
inline std::string& Letters() { static std::string locale; return locale; }

// Again for another language: new fonts, the old ones stay for what is on the screen. Every letter of that language's file is
// drawn ahead, from Barlow when it has it: Cyrillic comes from Roboto, Japanese, Korean and Chinese from a small Noto Sans each.
inline void LoadFonts(ImFontAtlas* atlas, const std::filesystem::path& ui, const std::string& locale = {}) {
  static std::map<std::string, ImVector<ImWchar>> all;  // the fonts keep pointing here
  ImVector<ImWchar>* ranges = nullptr;
  if (!locale.empty()) {
    ranges = &all[locale];
    if (ranges->empty()) {
      ImFontGlyphRangesBuilder builder;
      std::ifstream file(ui.parent_path() / "translations" / ("port-" + locale + ".txt"), std::ios::binary);
      const std::string text((std::istreambuf_iterator<char>(file)), {});
      builder.AddRanges(atlas->GetGlyphRangesDefault());
      builder.AddText(text.data(), text.data() + text.size());
      builder.BuildRanges(ranges);
    }
  }
  const auto load = [&](const std::string& name, ImFont* into = nullptr) -> ImFont* {
    const auto path = ui / name;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return nullptr;
    const auto u8 = path.u8string();  // ImGui opens UTF-8 paths on both systems
    ImFontConfig config;
    config.MergeMode = into != nullptr;
    config.DstFont = into;
    return atlas->AddFontFromFileTTF(reinterpret_cast<const char*>(u8.c_str()), kSizeGame, &config, ranges ? ranges->Data : nullptr);
  };
  const std::string more = locale == "ru-ru" ? "Roboto-Medium.ttf" : "letters-" + locale + ".ttf";
  const auto cut = [&](const char* name) {
    ImFont* font = load(name);
    if (font && !locale.empty()) load(more, font);
    return font;
  };
  const bool locked = atlas->Locked;
  atlas->Locked = false;  // ImGui locks it again in the next frame
  Fonts& fonts = GetFonts();
  fonts.controls = cut("Barlow-SemiBold.ttf");
  if (!fonts.controls) fonts.controls = load("Roboto-Medium.ttf");  // a folder updated from an older version
  if (!fonts.controls) fonts.controls = atlas->AddFontDefault();
  fonts.body = cut("Barlow-Regular.ttf");
  fonts.display = cut("Barlow-ExtraBoldItalic.ttf");
  if (!fonts.body) fonts.body = fonts.controls;
  if (!fonts.display) fonts.display = fonts.controls;
  atlas->Locked = locked;
  ImGui::GetIO().FontDefault = fonts.controls;
  Letters() = locale;
}

// Every (font, size) pair the launcher draws at a scale.
inline std::vector<std::pair<ImFont*, float>> FontSizes(float scale) {
  std::vector<std::pair<ImFont*, float>> sizes;
  for (const float size : kSizes) sizes.emplace_back(FontFor(size), size * scale);
  sizes.emplace_back(GetFonts().controls, kSizeSmall * scale);  // names of the menu, keys of the hints
  sizes.emplace_back(GetFonts().controls, kSizeName * scale);
  return sizes;
}

// ---- Style --------------------------------------------------------------------------------------
inline void Apply(ImGuiStyle& style) {
  ImGui::StyleColorsDark(&style);
  style.WindowPadding = ImVec2(16, 14);
  style.FramePadding = ImVec2(10, 7);
  style.ItemSpacing = ImVec2(10, 8);
  style.ItemInnerSpacing = ImVec2(8, 6);
  style.CellPadding = ImVec2(6, 4);
  style.WindowRounding = style.ChildRounding = 10;
  style.PopupRounding = 8;
  style.FrameRounding = style.GrabRounding = style.TabRounding = style.ScrollbarRounding = 6;
  style.ScrollbarSize = style.GrabMinSize = 12;
  style.FrameBorderSize = 1;  // an empty checkbox has only its outline

  ImVec4* c = style.Colors;
  c[ImGuiCol_Text] = kText;
  c[ImGuiCol_TextDisabled] = kTextDisabled;
  c[ImGuiCol_WindowBg] = kWindow;
  c[ImGuiCol_PopupBg] = kPopup;
  c[ImGuiCol_ModalWindowDimBg] = kDim;
  c[ImGuiCol_Border] = kCardBorder;
  c[ImGuiCol_FrameBg] = kField;
  c[ImGuiCol_FrameBgHovered] = kFieldHover;
  c[ImGuiCol_FrameBgActive] = kFieldActive;
  c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgCollapsed] = kPopup;
  c[ImGuiCol_TitleBgActive] = kRow;
  c[ImGuiCol_Button] = kSecondary;
  c[ImGuiCol_ButtonHovered] = kSecondaryHover;
  c[ImGuiCol_ButtonActive] = kSecondaryActive;
  c[ImGuiCol_Header] = kRow;
  c[ImGuiCol_HeaderHovered] = kRowHover;
  c[ImGuiCol_HeaderActive] = kRowActive;
  c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = kSecondary;
  c[ImGuiCol_TabHovered] = kPrimaryHover;
  c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = kPrimary;
  c[ImGuiCol_TabSelectedOverline] = c[ImGuiCol_TabDimmedSelectedOverline] = kAccent;
  c[ImGuiCol_CheckMark] = kAccent;
  c[ImGuiCol_SliderGrab] = kPrimaryHover;
  c[ImGuiCol_SliderGrabActive] = kAccent;
  c[ImGuiCol_PlotHistogram] = kPrimaryHover;
  c[ImGuiCol_Separator] = kCardBorder;
  c[ImGuiCol_SeparatorHovered] = c[ImGuiCol_ResizeGripHovered] = kPrimaryHover;
  c[ImGuiCol_SeparatorActive] = c[ImGuiCol_ResizeGripActive] = kAccent;
  c[ImGuiCol_NavCursor] = kFocus;
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, .25f);
  c[ImGuiCol_ScrollbarGrab] = kSecondaryBorder;
  c[ImGuiCol_ScrollbarGrabHovered] = kPrimaryHover;
  c[ImGuiCol_ScrollbarGrabActive] = kAccent;
  c[ImGuiCol_TableHeaderBg] = kField;
  c[ImGuiCol_TableBorderStrong] = c[ImGuiCol_TableBorderLight] = kCardBorder;
  c[ImGuiCol_TableRowBgAlt] = ImVec4(1, 1, 1, .025f);
}

// ---- Controls -----------------------------------------------------------------------------------
inline bool Button(const char* label, ImVec2 size, bool primary) {
  ImGui::PushStyleColor(ImGuiCol_Button, primary ? kPrimary : kSecondary);
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, primary ? kPrimaryHover : kSecondaryHover);
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, primary ? kPrimaryActive : kSecondaryActive);
  ImGui::PushStyleColor(ImGuiCol_Border, kSecondaryBorder);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, primary ? 0.f : 1.f);
  const bool pressed = ImGui::Button(label, size);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(4);
  return pressed;
}

}  // namespace ht::theme
