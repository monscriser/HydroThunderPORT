#include "ht_fps_overlay.h"
#include "ht_theme.h"
#include "ht_ui_text.h"
#include "ht_nxr_trace.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>

HtFpsOverlay::HtFpsOverlay(rex::ui::ImGuiDrawer* imgui_drawer)
    : rex::ui::ImGuiDialog(imgui_drawer) {
  frame_ms_.fill(0.0f);
}

void HtFpsOverlay::OnDraw(ImGuiIO& io) {
  const auto tr = ht::UiText();
  // Readable from the couch on a 4K screen, the same size as always up to 1080p.
  const float scale = std::clamp(io.DisplaySize.y / 1080.0f, 1.0f, 3.0f);
  // Measured from our own draws: the overlay is passive, so each draw is one
  // frame delivered by the game (not a host repaint at the monitor rate).
  using Clock = std::chrono::steady_clock;
  const auto now = Clock::now();
  float frame_ms = 0.0f;
  if (last_frame_.time_since_epoch().count() != 0) {
    frame_ms = std::chrono::duration<float, std::milli>(now - last_frame_).count();
  } else {
    window_start_ = now;
  }
  last_frame_ = now;
  ++window_frames_;
  const float window_s = std::chrono::duration<float>(now - window_start_).count();
  if (window_s >= 0.5f) {
    fps_ = float(window_frames_) / window_s;
    window_frames_ = 0;
    window_start_ = now;
  }
  {
    // Host-presented frame rate (what the player sees) for the telemetry log.
    static Clock::time_point log_start = now;
    static uint32_t log_frames = 0;
    static float log_worst = 0.0f;
    ++log_frames;
    log_worst = std::max(log_worst, frame_ms);
    const float log_s = std::chrono::duration<float>(now - log_start).count();
    static const bool log_enabled = rex::cvar::GetFlagByName("ht_perf_log") == "true";
    if (log_s >= 2.0f) {
      if (log_enabled) REXLOG_WARN("[ht-present] presented fps={:.1f} worst={:.1f}ms", log_frames / log_s, log_worst);
      log_start = now;
      log_frames = 0;
      log_worst = 0.0f;
    }
  }
  frame_ms_[history_index_] = frame_ms;
  history_index_ = (history_index_ + 1) % kHistory;

  // Worst frame in the window: an average alone hides exactly the hitches that
  // make a game feel bad.
  const float worst = *std::max_element(frame_ms_.begin(), frame_ms_.end());

  ImGui::SetNextWindowPos(ImVec2(10.0f, 10.0f), ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowBgAlpha(0.45f);
  const float saved_scale = ImGui::GetStyle().FontScaleMain;
  ImGui::GetStyle().FontScaleMain = scale;
  const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
                                 ImGuiWindowFlags_NoMove;
  if (ImGui::Begin("##ht_fps", nullptr, flags)) {
    // Average over the same 0.5 s window as the FPS: a per-frame number changes
    // every frame, and frame generation smears such text into ghosts.
    ImGui::Text("%.0f FPS   %.2f ms", fps_, fps_ > 0.0f ? 1000.0f / fps_ : 0.0f);
    // Written by the renderer once a second: "60 + 60", the game's frames and the generated ones. Empty with none made.
    const std::string rates = rex::cvar::GetFlagByName("native_x_renderer_frame_rates");
    int drawn = 0, made = 0;
    if (std::sscanf(rates.c_str(), "%d + %d", &drawn, &made) == 2)
      ImGui::TextColored(ht::theme::kReady, tr("%d na tela (%d gerados)", "%d on screen (%d generated)", "%d en pantalla (%d generados)"), drawn + made, made);
    else if (rex::cvar::GetFlagByName("native_x_renderer_frame_generation") == "double")
      ImGui::TextColored(ht::theme::kAttention, "%s", tr("Geração de quadros parada", "Frame generation is not running", "Generación de cuadros detenida"));
    ImGui::PlotLines("##ht_fps_graph", frame_ms_.data(), static_cast<int>(kHistory),
                     static_cast<int>(history_index_), nullptr, 0.0f,
                     std::max(33.4f, worst * 1.1f), ImVec2(180.0f * scale, 32.0f * scale));
    ImGui::TextDisabled(tr("pior quadro %.1f ms", "worst frame %.1f ms", "peor cuadro %.1f ms"), worst);
    // What the renderer was started with: a change in the panel waits for the next start.
    if (window_frames_ == 0) {
      const double lines = 720 * std::atof(rex::cvar::GetFlagByName("native_x_renderer_resolution_scale").c_str()) / std::min(ht::AspectFactor(), 1.0);
      scene_ = lines > 0 ? std::to_string(int(lines + 0.5)) + "p  " : "";
      std::string edges = rex::cvar::GetFlagByName("native_x_renderer_antialiasing");
      if (edges.starts_with("msaa") && rex::cvar::GetFlagByName("native_x_renderer_frame_generation_state") == "on") edges = "smaa";  // what is drawn
      for (char c : edges) scene_ += c == '_' ? ' ' : char(std::toupper((unsigned char)c));
    }
    if (!scene_.empty()) ImGui::TextDisabled("%s", scene_.c_str());
  }
  ImGui::End();
  ImGui::GetStyle().FontScaleMain = saved_scale;
}
