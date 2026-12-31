#pragma once

// The notice drawn over the game when it unlocks an achievement. The game and
// the SDK decide when: this only draws the event and plays a chime. It takes no
// input and never pauses. Replaces the SDK's toast, which is silent and in
// English only.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <memory>
#include <mutex>
#include <numbers>
#include <vector>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ui/overlay/achievement_icon_cache.h>
#include <rex/ui/overlay/achievement_notification.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>

#include "ht_mode.h"
#include "ht_notice.h"
#include "ht_prizes.h"
#include "ht_ui_text.h"

namespace ht {

// Three rising notes made here, so no recording has to be licensed or shipped.
inline std::vector<float> AchievementChime(int rate) {
  constexpr double kNotes[] = {783.99, 1046.50, 1318.51};
  constexpr double kStep = 0.095, kLength = 0.9;
  std::vector<float> samples(size_t(rate * kLength));
  for (size_t i = 0; i < samples.size(); ++i) {
    const double t = double(i) / rate;
    double value = 0;
    for (int n = 0; n < 3; ++n) {
      const double since = t - n * kStep;
      if (since < 0) continue;
      const double attack = std::min(since / 0.004, 1.0), w = 2 * std::numbers::pi * kNotes[n] * since;
      value += attack * std::exp(-7.0 * since) * (std::sin(w) + 0.25 * std::sin(2 * w));
    }
    // Ends at zero, without a click.
    samples[i] = float(0.14 * value * std::min((kLength - t) / 0.05, 1.0));
  }
  return samples;
}

// The SDK's icon loader wants a drawer, but Vulkan Native replaces the one the
// application started with and only draws textures of its own. Makes them with
// whichever is drawing now.
class CurrentDrawer final : public rex::ui::ImmediateDrawer {
 public:
  explicit CurrentDrawer(rex::ui::ImGuiDrawer* imgui) : imgui_(imgui) {}
  std::unique_ptr<rex::ui::ImmediateTexture> CreateTexture(uint32_t width, uint32_t height,
                                                           rex::ui::ImmediateTextureFilter, bool,
                                                           const uint8_t* data) override {
    return imgui_->CreateTextureRGBA(width, height, data);
  }
  void BeginDrawBatch(const rex::ui::ImmediateDrawBatch&) override {}
  void Draw(const rex::ui::ImmediateDraw&) override {}
  void EndDrawBatch() override {}

 private:
  rex::ui::ImGuiDrawer* imgui_;
};

class AchievementNotice final : public rex::ui::AchievementNotificationDialog {
 public:
  AchievementNotice(rex::ui::ImGuiDrawer* drawer, rex::Runtime* runtime)
      : AchievementNotificationDialog(drawer), drawer_(drawer), icons_(&drawer_, runtime) {
    // Opened paused and ahead of time: opening a device can take tens of
    // milliseconds, which would show as a stutter at the moment of the unlock.
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    audio_ = true;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 1, kRate};
    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!stream_) REXLOG_WARN("[ht-achievements] no sound for notices: {}", SDL_GetError());
  }
  ~AchievementNotice() override {
    if (stream_) SDL_DestroyAudioStream(stream_);
    if (audio_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
  }

  // Called from guest threads.
  void Push(const rex::system::AchievementEvent& event) override {
    std::string prize;
    if (event.unlocked_at_filetime && mode::Reworked() && rex::cvar::GetFlagByName("ht_achievement_rewards") != "false") {
      const auto paid = prizes::Pay({event.achievement.id});
      prize = prizes::Words(paid.credits, paid.points, std::atoi(UiText()("0", "1", "2")));
      REXLOG_INFO("[ht-prize] achievement {} paid {} credits and {} points, balance {}", event.achievement.id, paid.credits, paid.points, wallet::Mine().Balance());
    }
    if (rex::cvar::GetFlagByName("ht_achievement_notice") == "false") return;
    std::lock_guard lock(mutex_);
    queue_.push_back({event, {}, {}, std::move(prize)});
    pending_ = true;
  }

  bool WantsContinuousRepaint() const override {
    if (pending_) return true;
    std::lock_guard lock(notice::Lock());
    return !notice::Waiting().empty();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto now = Clock::now();
    Notice notice;
    float age = 0;
    bool first = false;
    {
      std::lock_guard lock(mutex_);
      {
        std::lock_guard others(notice::Lock());
        for (auto& [title, text] : notice::Waiting()) queue_.push_back({{}, {}, std::move(title), std::move(text)});
        notice::Waiting().clear();
      }
      while (!queue_.empty()) {
        auto& front = queue_.front();
        first = front.since == Clock::time_point{};
        if (first) front.since = now;
        age = std::chrono::duration<float>(now - front.since).count();
        if (age < kSeconds) break;
        queue_.pop_front();
      }
      pending_ = !queue_.empty();
      if (queue_.empty()) {
        if (playing_) SDL_PauseAudioStreamDevice(stream_);
        playing_ = false;
        return;
      }
      notice = queue_.front();
    }
    const bool plain = !notice.title.empty();
    if (first && plain) REXLOG_INFO("[ht-notice] {}: {}", notice.title, notice.text);
    if (first && !plain) {
      REXLOG_INFO("[ht-achievements] showing notice {}", notice.event.achievement.id);
      Play();
    }

    const auto& style = imgui_drawer()->style().toast;
    const float alpha = std::clamp(std::min(age / 0.3f, (kSeconds - age) / 0.5f), 0.0f, 1.0f);
    const auto faded = [alpha](ImVec4 color) {
      color.w *= alpha;
      return color;
    };
    constexpr float kMargin = 16.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - kMargin, io.DisplaySize.y - kMargin), ImGuiCond_Always,
                            ImVec2(1, 1));
    ImGui::SetNextWindowBgAlpha(style.background_alpha * alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, style.rounding);
    ImGui::PushStyleColor(ImGuiCol_Text, faded(style.text));
    if (ImGui::Begin("##ht_achievement", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_AlwaysAutoResize)) {
      const auto& achievement = notice.event.achievement;
      if (auto* icon = plain ? nullptr : icons_.GetIcon(achievement)) {
        ImGui::ImageWithBg(reinterpret_cast<ImTextureID>(icon), ImVec2(style.icon_size, style.icon_size), ImVec2(0, 0),
                           ImVec2(1, 1), ImVec4(0, 0, 0, 0), ImVec4(1, 1, 1, alpha));
        ImGui::SameLine();
      }
      ImGui::BeginGroup();
      ImGui::TextColored(faded(style.title), "%s",
                         plain ? notice.title.c_str() : UiText()("Conquista desbloqueada", "Achievement unlocked", "Logro desbloqueado"));
      if (plain) ImGui::TextUnformatted(notice.text.c_str());
      else ImGui::Text("%s  (%u G)", achievement.label.c_str(), achievement.gamerscore);
      if (!plain && !notice.text.empty()) ImGui::TextColored(faded(style.title), "%s", notice.text.c_str());
      ImGui::EndGroup();
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
  }

 private:
  using Clock = std::chrono::steady_clock;
  struct Notice {
    rex::system::AchievementEvent event;
    Clock::time_point since;
    std::string title, text;  // a notice of ours, when there is a title
  };
  static constexpr float kSeconds = 4.5f;
  static constexpr int kRate = 48000;

  void Play() {
    if (!stream_ || rex::cvar::GetFlagByName("ht_achievement_sound") == "false" ||
        rex::cvar::GetFlagByName("audio_mute") == "true")
      return;
    static const auto chime = AchievementChime(kRate);
    SDL_ClearAudioStream(stream_);
    if (!SDL_PutAudioStreamData(stream_, chime.data(), int(chime.size() * sizeof(float))) ||
        !SDL_FlushAudioStream(stream_) || !SDL_ResumeAudioStreamDevice(stream_)) {
      REXLOG_WARN("[ht-achievements] sound failed: {}", SDL_GetError());
      return;
    }
    playing_ = true;
  }

  std::mutex mutex_;
  std::deque<Notice> queue_;
  std::atomic<bool> pending_{false};
  bool audio_ = false, playing_ = false;
  SDL_AudioStream* stream_ = nullptr;
  CurrentDrawer drawer_;
  rex::ui::AchievementIconCache icons_;
};

}  // namespace ht
