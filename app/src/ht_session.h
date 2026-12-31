#pragma once
// How the last run of the game ended, and a way back when its video settings do not work here (A7).
//
// session.txt (settings folder) holds one state: "starting" until the game reads its first input, then "playing",
// and "closed" when it leaves in order. A run that worked leaves its video settings in last-good-video.txt.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include "ht_config_edit.h"

namespace ht::session {
namespace fs = std::filesystem;
enum class End { kFine, kNeverOpened, kStopped };  // kStopped: it was running and did not leave in order
struct Last {
  End end = End::kFine;
  int failures = 0;  // openings in a row that never reached the game
};

// Every setting a wrong value of which can leave the screen black. Any other choice of the player stays, the FPS limit
// among them: going back to a video that worked must not turn 120 into the 60 of an older run.
inline constexpr const char* kVideo[] = {
    "ht_internal_resolution", "ht_antialiasing", "ht_upscale_mode", "ht_hd_textures", "ht_shadows", "ht_game_fullscreen", "fullscreen",
    "fullscreen_mode", "ht_output_width", "ht_aspect", "window_width", "window_height",
    "ht_graphics_profile", "anisotropic_override", "texture_cache_memory_limit_soft", "texture_cache_memory_limit_hard"};
inline const config::Values& Safe() {
  static const config::Values values{
      {"ht_internal_resolution", "2"}, {"ht_antialiasing", "0"}, {"ht_upscale_mode", "0"}, {"ht_hd_textures", "false"}, {"ht_shadows", "0"},
      {"ht_game_fullscreen", "false"}, {"fullscreen", "false"}, {"fullscreen_mode", "\"borderless\""},
      {"ht_output_width", "1280"}, {"ht_aspect", "0"}, {"window_width", "1280"}, {"window_height", "720"}};
  return values;
}

inline fs::path File(const fs::path& settings) { return settings / "session.txt"; }
inline fs::path GoodFile(const fs::path& settings) { return settings / "last-good-video.txt"; }
inline fs::path CrashFolder(const fs::path& settings) { return settings / "logs"; }

inline config::Values Video(const config::Values& options) {
  config::Values video;
  for (const char* key : kVideo)
    if (const auto found = options.find(key); found != options.end()) video.insert(*found);
  return video;
}
inline config::Values ReadOr(const fs::path& file) {
  try { return config::Read(file); } catch (const std::exception&) { return {}; }
}

inline Last Read(const fs::path& settings) {
  const auto values = ReadOr(File(settings));
  const auto text = [&](const char* key) {
    const auto found = values.find(key);
    return found == values.end() ? std::string() : config::Unquoted(found->second);
  };
  const auto state = text("state");
  return {state == "starting" ? End::kNeverOpened : state == "playing" ? End::kStopped : End::kFine,
          std::atoi(text("failures").c_str())};
}
inline void Write(const fs::path& settings, const char* state, int failures) {
  ConfigEdit edit(File(settings));
  edit.Set("state", std::string("\"") + state + "\"");
  edit.Set("failures", std::to_string(failures));
  edit.Commit();
}
inline void Forget(const fs::path& settings) { Write(settings, "closed", 0); }

// The settings to go back to, empty when none is known or they are the ones in use.
inline config::Values LastGood(const fs::path& settings, const fs::path& config_file) {
  const auto good = Video(ReadOr(GoodFile(settings)));
  const auto now = ReadOr(config_file);
  for (const auto& [key, value] : good)
    if (const auto found = now.find(key); found == now.end() || !config::Same(found->second, value)) return good;
  return {};
}
inline void Use(const fs::path& config_file, const config::Values& video) {
  ConfigEdit edit(config_file);
  for (const auto& [key, value] : video) edit.Set(key, value);
  edit.Commit();
}

// The game's side. One object for the life of the process.
class Run {
 public:
  // Returns how the previous run ended.
  Last Begin(const fs::path& settings, const fs::path& config_file) {
    settings_ = settings;
    video_ = Video(ReadOr(config_file));
    auto last = Read(settings);
    failures_ = last.failures = last.end == End::kNeverOpened ? last.failures + 1 : 0;
    Save("starting", failures_);
    return last;
  }
  // The player chose other video settings before anything was drawn.
  void Restarted(const fs::path& config_file) { video_ = Video(ReadOr(config_file)); }
  void Playing() {
    std::lock_guard lock(mutex_);
    if (settings_.empty()) return;
    playing_since_ = std::chrono::steady_clock::now();
    playing_ = true;
    Save("playing", 0);
  }
  void Closed() {
    std::lock_guard lock(mutex_);
    if (settings_.empty()) return;
    Save("closed", 0);
    if (playing_ && std::chrono::steady_clock::now() - playing_since_ >= std::chrono::seconds(20) && !video_.empty()) try {
        ConfigEdit edit(GoodFile(settings_));
        for (const auto& [key, value] : video_) edit.Set(key, value);
        edit.Commit();
      } catch (const std::exception&) {}
    settings_.clear();
  }

 private:
  void Save(const char* state, int failures) {
    try { Write(settings_, state, failures); } catch (const std::exception&) {}  // never in the way of the game
  }
  std::mutex mutex_;  // Playing comes from a thread of its own
  fs::path settings_;
  config::Values video_;
  std::chrono::steady_clock::time_point playing_since_{};
  int failures_ = 0;
  bool playing_ = false;
};
inline Run& Current() {
  static Run run;
  return run;
}

// Crash notes (ht_crash_report.h), newest first: names of modules and offsets, no personal data.
inline std::vector<fs::path> Crashes(const fs::path& settings) {
  std::vector<fs::path> files;
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(CrashFolder(settings), ec)) {
    const auto name = entry.path().filename().string();
    if (entry.is_regular_file(ec) && name.starts_with("crash-") && name.ends_with(".txt")) files.push_back(entry.path());
  }
  std::sort(files.rbegin(), files.rend());
  return files;
}
inline std::string LastCrash(const fs::path& settings) {
  const auto files = Crashes(settings);
  if (files.empty()) return {};
  std::ifstream in(files.front(), std::ios::binary);
  std::string text(16384, '\0');
  in.read(text.data(), std::streamsize(text.size()));
  text.resize(size_t(in.gcount()));
  return text;
}
// Chosen before any crash: a handler must not do more than open and write.
inline fs::path NewCrashFile(const fs::path& settings) {
  std::error_code ec;
  fs::create_directories(CrashFolder(settings), ec);
  const auto old = Crashes(settings);
  for (size_t i = 9; i < old.size(); ++i) fs::remove(old[i], ec);
  const auto now = std::time(nullptr);
  char name[40];
  std::strftime(name, sizeof name, "crash-%Y%m%d-%H%M%S.txt", std::localtime(&now));
  return CrashFolder(settings) / name;
}
}  // namespace ht::session
