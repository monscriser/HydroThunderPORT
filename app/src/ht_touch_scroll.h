#pragma once
// Lists that follow the finger. SDL gives the first finger as the left button of a mouse, so this is a drag: pressed over a
// list and moved up or down, the list goes with it, what was under the finger is not pressed, and it glides when let go.
// Whoever uses the drag for itself (a slider, a boat being turned, a field of text, the bar of the list) keeps it.
#include <algorithm>
#include <cmath>

#include <imgui.h>
#include <imgui_internal.h>

namespace ht::touch {
struct Finger {
  ImGuiID list = 0;      // the window that scrolls
  bool moving = false, kept = false;
  float from = 0, at = 0, speed = 0;  // where the list was, where it is, points per second
};
inline Finger& Now() { static Finger f; return f; }
// After a widget that is dragged: the list stays while it is held.
inline void Keep() { if (ImGui::IsItemActive()) Now().kept = true; }

// Before the windows of the frame. `scale`: of the interface.
inline void Scroll(float scale) {
  auto& g = *ImGui::GetCurrentContext();
  auto& io = g.IO;
  auto& f = Now();
  const auto put = [&](ImGuiWindow* w, float y) {
    f.at = std::clamp(y, 0.0f, w->ScrollMax.y);
    ImGui::SetScrollY(w, std::round(f.at));
  };
  if (ImGui::IsMouseClicked(0)) {
    f = {};
    for (auto* w = g.HoveredWindow; w; w = w->Flags & ImGuiWindowFlags_ChildWindow ? w->ParentWindow : nullptr)
      if (w->ScrollMax.y > 0 && !(w->Flags & ImGuiWindowFlags_NoScrollWithMouse)) { f.list = w->ID; f.from = f.at = w->Scroll.y; break; }
  }
  auto* w = f.list ? ImGui::FindWindowByID(f.list) : nullptr;
  if (!w || !w->WasActive || io.MouseWheel != 0) { f = {}; return; }
  if (ImGui::IsMouseDown(0)) {
    if (f.kept) return;
    const float dx = io.MousePos.x - io.MouseClickedPos[0].x, dy = io.MousePos.y - io.MouseClickedPos[0].y;
    if (!f.moving) {
      if (std::fabs(dy) < 10 * scale || std::fabs(dy) < std::fabs(dx)) return;
      if (g.ActiveId && (g.ActiveId == g.InputTextState.ID || g.ActiveId == ImGui::GetWindowScrollbarID(w, ImGuiAxis_Y))) { f.kept = true; return; }
      f.moving = true;
      f.from += dy;  // no jump of the points it waited for
      ImGui::ClearActiveID();  // the button under the finger is not pressed
    }
    const float before = f.at;
    put(w, f.from - dy);
    if (io.DeltaTime > 0) f.speed += ((f.at - before) / io.DeltaTime - f.speed) * (1 - std::exp(-io.DeltaTime * 25));
  } else if (f.moving && std::fabs(f.speed) > 12 * scale) {
    put(w, f.at + f.speed * io.DeltaTime);
    f.speed = f.at <= 0 || f.at >= w->ScrollMax.y ? 0 : f.speed * std::exp(-io.DeltaTime * 4);
  } else f = {};
}
}  // namespace ht::touch
