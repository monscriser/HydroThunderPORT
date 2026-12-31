// The performance analyzer: everything about one play session, per track. The player turns it on in the launcher's Diagnostics page
// (ht_analyzer); in the measuring package (-DHT_DIAG_BUILD=1, tools/wsl/build_200.sh measure) it is always on and detailed.
//
// A session is a folder: ANALISES/<date-time>/ beside the game, or <settings>/diag/<date-time>/ when that cannot be written;
// <home>/hydro-medicao/<date-time>/ in the measuring package on Linux.
//   relatorio.html  the page with the charts (ht_analysis.h); HydroThunder-analise-<date-time>.zip has it and all of the below,
//                   without the player's name and folders. Both are written after each race and when the game closes.
//   report.json  the same numbers for a program
//   resumo.txt   one line per track, rewritten every 10 s, and what could not be read on this machine
//   info.txt     machine, system, driver settings, build and a copy of the player's options
//   tracks.csv   when each race and each menu starts (segment 0: menus)
//   frames.csv   every frame of the game: time, duration, segment, limit in use, processor time of its thread, boat
//   render.csv   every frame of the renderer: at work, waiting, the graphics card's time, draws, copies, memory
//   system.csv   each second: processor, memory, disk; AMD graphics use, clocks, memory, temperatures, power, battery
//   threads.csv  processor use of every busy thread, how much it waited for a core, and its sleeps
//   opens.csv    every file the game opens
//   gpu_metrics.csv  each second: the AMD driver's own table as it is (hexadecimal): memory and fabric clocks, power, limits hit
//   probe.csv    detailed only: for some seconds after a race, which effect was off from which frame of the renderer on
//   game.log     the game's log, with the renderer's report every 600 frames
// Detailed only: the GPU time of each kind of pass in game.log, and on Linux
//   memory.csv   what the memory holds, by region, when a track or a menu starts and every minute
//   profile.csv  what the processor was running (perf_event, a sample per ms of each thread), per segment
//   hitches.csv  the same for each frame of 50 ms or more
// tools/diag/analyze_200.py reads the folder too.
//
// A race starts when the game opens the track's sound bank and ends when it writes the save.

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <set>

#include <fmt/format.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <rex/logging.h>

#include <native_x_renderer/native_x_renderer.h>

#include "ht_analysis.h"
#include "ht_cpu.h"
#include "ht_library_paths.h"
#include "ht_player_folder.h"
#include "ht_version.h"

#include <deque>
#include <tuple>
#include <unordered_map>

#if defined(__linux__)
#include <cerrno>
#include <cstring>
#include <dlfcn.h>
#include <linux/perf_event.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <time.h>
#include <sys/resource.h>
#include <unistd.h>
#else
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#endif

REXCVAR_DECLARE(int32_t, ht_analyzer);

namespace ht::diag {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

struct KnownTrack {
  const char* id;    // lower-case sound bank stem
  const char* name;  // shown in reports
};
// Names confirmed by the pt-BR string tables; City / Hydroelectric and the DLC
// banks are reported by their file id (their menu names are not tied to a file).
inline constexpr KnownTrack kTracks[] = {
    {"tropical", "Ilha dos Monstros (Tropical)"},
    {"babylon", "Babilonia Perdida (Babylon)"},
    {"area51", "Area 51 (Area51)"},
    {"asgard", "Invasao de Asgard (Asgard)"},
    {"sewers", "Esgotos de Paris (Sewers)"},
    {"stadium", "Taca Tsunami (Stadium)"},
    {"city", "City"},
    {"hydroelectric", "Hydroelectric"},
};

inline std::string Lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = char(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

// "Pack01Track02" / "pack1track2" -> DLC track id; "" otherwise. The game opens the DLC
// banks as "Pack01:\Audio\Xbox360Pack01Track03.fsb" (no separator), so the stem may carry
// a "xbox360" prefix (seen on the ROG Ally run, 11/11/2026).
inline std::string DlcTrackName(std::string stem) {
  if (stem.rfind("xbox360", 0) == 0) stem = stem.substr(7);
  const auto p = stem.find("pack");
  const auto t = stem.find("track");
  if (p != 0 || t == std::string::npos || t <= 4 || t + 5 >= stem.size()) return {};
  for (size_t i = 4; i < t; ++i) if (!std::isdigit(static_cast<unsigned char>(stem[i]))) return {};
  for (size_t i = t + 5; i < stem.size(); ++i) if (!std::isdigit(static_cast<unsigned char>(stem[i]))) return {};
  return fmt::format("DLC Pack{} Pista {}", stem.substr(4, t - 4), stem.substr(t + 5));
}

enum Level { kOff, kLight, kDeep };
inline int Chosen() {
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
  return kDeep;
#else
  return std::clamp(int(REXCVAR_GET(ht_analyzer)), int(kOff), int(kDeep));
#endif
}

// One writer, one reader; never waits.
template <typename T, size_t N>
class Ring {
 public:
  void Put(const T& v) {
    const uint64_t head = head_.load(std::memory_order_relaxed);
    if (head - tail_.load(std::memory_order_acquire) >= N) { lost_.fetch_add(1, std::memory_order_relaxed); return; }
    rows_[head % N] = v;
    head_.store(head + 1, std::memory_order_release);
  }
  template <typename Use>
  void Take(Use use) {
    const uint64_t head = head_.load(std::memory_order_acquire);
    uint64_t tail = tail_.load(std::memory_order_relaxed);
    for (; tail != head; ++tail) use(rows_[tail % N]);
    tail_.store(tail, std::memory_order_release);
  }
  uint64_t Lost() { return lost_.exchange(0); }

 private:
  std::array<T, N> rows_{};
  std::atomic<uint64_t> head_{0}, tail_{0}, lost_{0};
};

// Processor time this thread got, in units of its own: see UnitsPerMs.
inline uint64_t ThreadUnits() {
#if defined(_WIN32)
  ULONG64 cycles = 0;  // GetThreadTimes moves in steps of 15.6 ms
  QueryThreadCycleTime(GetCurrentThread(), &cycles);
  return cycles;
#else
  timespec t{};
  clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
  return uint64_t(t.tv_sec) * 1000000000u + uint64_t(t.tv_nsec);
#endif
}

class Telemetry {
 public:
  static Telemetry& Get() {
    static Telemetry instance;
    return instance;
  }

  void Start() {
    bool expected = false;
    const int level = Chosen();
    if (level == kOff || !started_.compare_exchange_strong(expected, true)) return;
    level_ = level;
    t0_ = Clock::now();
#if defined(_WIN32)
    cycles0_ = __builtin_ia32_rdtsc();
#endif
#if defined(__linux__)
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    mono0_ns_ = int64_t(ts.tv_sec) * 1000000000 + ts.tv_nsec;
#endif
    try {
      const std::time_t now = std::time(nullptr);
      char stamp[32] = {};
      std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
      stamp_ = stamp;
      dir_ = ht::AnalysesFolder(ht::SettingsDirectory()) / stamp;
      fs::create_directories(dir_);
      auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(rex::path_to_utf8(dir_ / "game.log"), true);
      sink->set_pattern("[%H:%M:%S.%e] [%l] [%n] [t%t] %v");
      rex::AddSink(sink);
      rex::SetAllLevels(spdlog::level::info);
      log_ = sink;
      Open(frames_, "frames.csv", "t_s,frame_ms,segment,fps_limit,cpu_ms,x,y,kmh\n");
      Open(render_, "render.csv", "t_s,segment,work_ms,cpu_ms,wait_ms,gpu_ms,shader_ms,draws,skipped,copies,uploaded_kb,vram_mb,frame\n");
      Open(tracks_, "tracks.csv", "t_s,segment,event,track_id,track_name,guest_path\n");
      Open(opens_, "opens.csv", "t_s,segment,guest_path\n");
      Open(system_, "system.csv",
           "t_s,segment,proc_cpu_pct,sys_cpu_pct,cores,rss_mb,proc_swap_mb,sys_mem_used_mb,"
           "sys_mem_avail_mb,sys_swap_used_mb,majflt_per_s,io_read_mb_s,io_write_mb_s,"
           "cpu_mhz_avg,cpu_mhz_max,gpu_busy_pct,gpu_sclk_mhz,gpu_mclk_mhz,vram_used_mb,"
           "vram_total_mb,gtt_used_mb,gpu_temp_c,cpu_temp_c,gpu_power_w,battery_w,battery_pct,"
           "fan_rpm,threads\n");
      Open(metrics_, "gpu_metrics.csv", "t_s,segment,table\n");
      if (level_ == kDeep) Open(probe_file_, "probe.csv", "frame,off\n");
      Open(threads_, "threads.csv", "t_s,segment,tid,name,cpu_pct,core_wait_pct,sleeps_per_s,preempted_per_s\n");
#if defined(__linux__)
      if (level_ == kDeep) Open(memory_, "memory.csv", "t_s,segment,region,maps,size_mb,rss_mb,pss_mb,private_dirty_mb,swap_mb\n");
      if (level_ == kDeep) Open(hitches_, "hitches.csv",
           "hitch_t_s,segment,frame_ms,thread,module,offset,caller_module,caller_offset,samples,sym\n");
#endif
      WriteInfo();
    } catch (const std::exception& e) {
      REXLOG_WARN("[ht-diag] could not create the session folder: {}", e.what());
      return;
    }
    if (level_ == kDeep) rex::cvar::SetFlagByName("native_x_renderer_gpu_passes", "true"), rex::cvar::SetFlagByName("native_x_renderer_gpu_passes_by_shader", "2"), rex::cvar::SetFlagByName("native_x_renderer_film_keep", "600");
    ready_.store(true, std::memory_order_release);
    REXLOG_WARN("[ht-diag] analyzer on, {} ({}) -> {}", level_ == kDeep ? "detailed" : "light", HT_BUILD_STAMP, rex::path_to_utf8(dir_));
    REXLOG_WARN("[ht-track] t=0.0s segment=0 event=start track=boot name=\"Inicio / menus\"");
    worker_ = std::thread([this] { Run(); });
    worker_.detach();
  }

  static bool On() { return Get().ready_.load(std::memory_order_acquire); }
  // The game's own thread, each time it presents a frame, and whichever opens a file.
  static void Frame() { if (On()) Get().OnSwap(); }
  // The game says the event is over; asked in every frame.
  static void Finished() { if (On() && Get().level_ == kDeep) Get().OnFinish(); }
  static void Opened(std::string_view path) { if (On()) Get().OnOpen(path); }
  // The boat of the first player here, at each step of its engine: metres, metres per second.
  static void Boat(float x, float y, float vx, float vy) {
    auto& me = Get();
    me.x_.store(x, std::memory_order_relaxed), me.y_.store(y, std::memory_order_relaxed);
    me.kmh_.store(std::hypot(vx, vy) * 3.6f, std::memory_order_relaxed);
  }
  // The renderer's thread, at the end of each of its frames (native_x_renderer::WatchFrames).
  static void Drawn(const native_x_renderer::FrameStats& stats) {
    if (!On()) return;
    Get().drawn_.Put({Get().Since(), stats});
    if (Get().level_ == kDeep) Get().Probe(stats.frame);
  }
  // The game is closing: the report and the ZIP written now. Waits for them, a few seconds at most.
  void Finish() {
    if (!ready_.load(std::memory_order_acquire)) return;
    std::unique_lock lock(finish_mutex_);
    finish_ = true;
    finish_signal_.notify_all();
    finish_signal_.wait_for(lock, std::chrono::milliseconds(4500), [this] { return finished_; });
  }

 private:
  // What each effect costs on this graphics card: once a race is over, the boats going on by themselves, each kind is off for
  // 24 frames, after as many with all of them on. The race itself is never touched. On the renderer's thread.
  void Probe(uint64_t frame) {
    struct Kind { const char* name; std::array<const char*, 4> flags; };
    static constexpr Kind kKinds[] = {{"shadows", {"shadows"}}, {"occlusion", {"occlusion"}}, {"water", {"water", "caustics", "shore"}}, {"materials", {"materials"}},
                                      {"shafts+fog", {"shafts", "fog"}}, {"bloom", {"bloom"}}, {"motion", {"motion"}}};
    static constexpr int kEach = 24, kBefore = 300;  // frames; the finish's own pictures come first
    if (probe_ask_.exchange(false)) probe_stop_ = false, probe_step_ = 0, probe_from_ = frame + kBefore;
    const auto back = [&] {
      for (const auto& [name, value] : probe_was_) if (rex::cvar::GetFlagByName(name) == (value == "true" ? "false" : "0")) rex::cvar::SetFlagByName(name, value);
      probe_was_.clear();
    };
    if (probe_step_ < 0) return;
    if (probe_stop_.exchange(false)) { back(); probe_step_ = -1; ProbeRow(frame, "stopped"); return; }
    if (frame < probe_from_) return;
    probe_from_ = frame + kEach;
    back();
    const int step = probe_step_++;
    if (step >= int(std::size(kKinds)) * 2) { probe_step_ = -1; ProbeRow(frame, "end"); return; }
    if (step % 2 == 0) { ProbeRow(frame, "none"); return; }
    const Kind& kind = kKinds[step / 2];
    for (const char* flag : kind.flags) {
      if (!flag) continue;
      const std::string name = std::string("native_x_renderer_fx_") + flag, value = rex::cvar::GetFlagByName(name);
      if (value.empty() || value == "0" || value == "false") continue;
      probe_was_.push_back({name, value});
      rex::cvar::SetFlagByName(name, value == "true" ? "false" : "0");
    }
    ProbeRow(frame, probe_was_.empty() ? "none" : kind.name);
  }
  void ProbeRow(uint64_t frame, const char* off) {
    std::lock_guard lock(mutex_);
    probe_rows_ += fmt::format("{},{}\n", frame, off);
  }
  std::atomic<bool> probe_ask_{false}, probe_stop_{false};
  int probe_step_ = -1;
  uint64_t probe_from_ = 0;
  std::vector<std::pair<std::string, std::string>> probe_was_;
  std::string probe_rows_;
  int over_ = 0;  // the segment whose event is over

  // ---- producer side (game threads) ------------------------------------
  std::atomic<bool> ready_{false};
  int level_ = kOff;
  // A boat that was going and from one frame to the next is at the very same place: the game was paused. In the measuring package the
  // last seconds of the picture are then kept as filme-N.raw, for what lasts only an instant (native_x_renderer_film_keep).
  template <typename T>
  void Paused(const T& now) {
    if (level_ != kDeep) return;
    if (now.x != still_x_ || now.y != still_y_) { still_x_ = now.x, still_y_ = now.y, still_ = 0, went_ = now.kmh; return; }
    if (went_ < 60 || ++still_ != 12 || films_ >= 6) return;
    rex::cvar::SetFlagByName("native_x_renderer_film_save", rex::path_to_utf8(dir_ / fmt::format("filme-{}.raw", ++films_)));
  }
  float still_x_ = 0, still_y_ = 0, went_ = 0;
  int still_ = 0, films_ = 0;
  struct Swap { int64_t ns; uint64_t units; float x, y, kmh; };
  struct Picture { int64_t ns; native_x_renderer::FrameStats stats; };
  Ring<Swap, 1 << 14> swaps_;  // two minutes at 120 FPS
  Ring<Picture, 1 << 14> drawn_;
  std::atomic<float> x_{0}, y_{0}, kmh_{-1};
  std::atomic<uint64_t> cost_ns_{0};  // what OnSwap took, all together

  int64_t Since() const { return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0_).count(); }
  void OnSwap() {
    const int64_t ns = Since();
    swaps_.Put({ns, ThreadUnits(), x_.load(std::memory_order_relaxed), y_.load(std::memory_order_relaxed), kmh_.load(std::memory_order_relaxed)});
    cost_ns_.store(cost_ns_.load(std::memory_order_relaxed) + uint64_t(Since() - ns), std::memory_order_relaxed);
  }
  double UnitsPerMs() const {
#if defined(_WIN32)
    const double ms = Seconds() * 1000;
    return ms > 0 ? double(__builtin_ia32_rdtsc() - cycles0_) / ms : 1e6;
#else
    return 1e6;
#endif
  }

  void OnFinish() {
    std::lock_guard lock(mutex_);
    if (over_ == segment_ || !segment_) return;
    over_ = segment_;
    const double t = Seconds();
    REXLOG_WARN("[ht-track] t={:.1f}s segment={} event=finish track={}", t, segment_, current_track_);
    pending_events_.push_back({t, segment_, "finish", current_track_, "", ""});
    probe_ask_ = true;
  }

  void OnOpen(std::string_view path) {
    const double t = Seconds();
    std::string full(path);
    std::lock_guard lock(mutex_);
    pending_opens_.push_back({t, full});
    // File name without folders or extension.
    auto slash = full.find_last_of("\\/:");
    std::string name = Lower(slash == std::string::npos ? full : full.substr(slash + 1));
    if (name == "ht2save.dat" && !current_track_.empty()) {
      REXLOG_WARN("[ht-track] t={:.1f}s segment={} event=end track={}", t, segment_, current_track_);
      pending_events_.push_back({t, segment_, "end", current_track_, "", full});
      segment_starts_.push_back({t, 0});
      current_track_.clear();
      return;
    }
    if (name.size() < 5 || name.compare(name.size() - 4, 4, ".fsb") != 0) return;
    const std::string stem = name.substr(0, name.size() - 4);
    std::string display;
    for (const auto& k : kTracks) if (stem == k.id) display = k.name;
    if (display.empty()) display = DlcTrackName(stem);
    if (display.empty()) {
      pending_events_.push_back({t, segment_, "fsb", stem, "", full});
      return;
    }
    if (stem == current_track_) {
      // Same bank again: restart / retry of the same track, keep the segment.
      pending_events_.push_back({t, segment_, "reload", stem, display, full});
      REXLOG_WARN("[ht-track] t={:.1f}s segment={} event=reload track={} name=\"{}\"", t, segment_, stem, display);
      return;
    }
    ++segment_;
    probe_stop_ = true;
    current_track_ = stem;
    segment_starts_.push_back({t, segment_});
    names_[segment_] = display;
    pending_events_.push_back({t, segment_, "enter", stem, display, full});
    REXLOG_WARN("[ht-track] t={:.1f}s segment={} event=enter track={} name=\"{}\"", t, segment_, stem, display);
  }

  // ---- consumer side (telemetry thread) ---------------------------------
  struct OpenRow { double t; std::string path; };
  struct EventRow { double t; int segment; std::string event, id, name, path; };

  void Run() {
    // Never ahead of the game.
#if defined(__linux__)
    setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#else
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
    auto next_sample = Clock::now();
    auto next_summary = Clock::now() + std::chrono::seconds(10);
    // The player's own choices are measured: the recorder changes none of them.
    const auto limit_now = [] { return std::atoi(rex::cvar::GetFlagByName("fps_limit").c_str()); };
    int limit = limit_now();
    // A test asks for the probe in the middle of a race: HT_TEST_PROBE seconds after the start.
    const char *test = std::getenv("HT_BOOT_TEST"), *asked = std::getenv("HT_TEST_PROBE");
    double probe_at = test && *test == '1' && asked ? std::atof(asked) : 0;
    double report_at = 180;  // now and then too: the system may stop the game with no warning
    Swap last{-1, 0, 0, 0, 0};
    for (bool finishing = false; !finishing;) {
      {
        std::unique_lock lock(finish_mutex_);
        finishing = finish_signal_.wait_for(lock, std::chrono::milliseconds(250), [this] { return finish_; });
      }
      std::vector<std::pair<double, int>> starts;
      std::vector<OpenRow> opens;
      std::vector<EventRow> events;
      {
        std::lock_guard lock(mutex_);
        starts = segment_starts_;
        opens.swap(pending_opens_);
        events.swap(pending_events_);
        probe_file_ << std::exchange(probe_rows_, {});
        while (session_.marks.size() < starts.size()) {
          const auto& [at, seg] = starts[session_.marks.size()];
          session_.marks.push_back({at, seg, seg ? names_[seg] : ""});
          if (!seg) report_at = at + 2;  // a race ended
        }
      }
      const auto segment = [&](double t) { size_t i = starts.size(); while (i > 1 && starts[i - 1].first > t) --i; return starts[i - 1]; };
      limit = limit_now();
      if (probe_at > 0 && Seconds() >= probe_at) probe_at = 0, probe_ask_ = true;
#if defined(__linux__)
      ProfDrain(starts);  // before frames: a hitch's samples must already be here
#endif
      const double units = UnitsPerMs();
      const bool room = session_.frames.size() < kMostFrames;
      std::string buf;
      swaps_.Take([&](const Swap& now) {
        if (last.ns >= 0) {
          const double t = double(now.ns) * 1e-9, ms = double(now.ns - last.ns) * 1e-6;
          const double cpu = double(now.units - last.units) / units;
          const auto [since, seg] = segment(t);
          if (seg && t - since >= analysis::kLoading) totals_[seg][limit != 0].push_back(float(ms));  // the track is loaded and running
          Paused(now);
          if (room) session_.frames.push_back({t, float(ms), float(cpu), now.x, now.y, now.kmh, int16_t(seg), int16_t(limit)});
          fmt::format_to(std::back_inserter(buf), "{:.4f},{:.3f},{},{},{:.3f},{:.1f},{:.1f},{:.0f}\n", t, ms, seg, limit, cpu, now.x, now.y, now.kmh);
#if defined(__linux__)
          if (level_ == kDeep && ms >= 50.0) DumpHitch(t, ms, seg);
#endif
        }
        last = now;
      });
      frames_ << buf;
      drawn_.Take([&](const Picture& p) {
        const auto& f = p.stats;
        if (*f.device && gpu_name_.empty()) gpu_name_ = f.device;
        // The graphics card answers for an earlier frame.
        if (f.gpu_ms >= 0)
          for (size_t i = numbers_.size(), n = 0; i-- && n < 80; ++n)
            if (numbers_[i] == f.gpu_frame) { session_.drawn[i].gpu = f.gpu_ms; break; }
        if (!room) return;
        numbers_.push_back(f.frame);
        session_.drawn.push_back({double(p.ns) * 1e-9, f.work_ms, f.cpu_ms, f.wait_ms, -1, f.shader_ms, f.draws, f.skipped, f.copies, f.uploaded_kb, f.vram_mb});
      });
      buf.clear();
      for (const size_t until = finishing ? numbers_.size() : numbers_.size() - std::min<size_t>(numbers_.size(), 80); written_ < until; ++written_) {
        const auto& d = session_.drawn[written_];
        fmt::format_to(std::back_inserter(buf), "{:.4f},{},{:.3f},{:.3f},{:.3f},{:.3f},{:.3f},{},{},{},{},{},{}\n", d.t, segment(d.t).second, d.work, d.cpu, d.wait, d.gpu, d.shader,
                       d.draws, d.skipped, d.copies, d.uploaded_kb, d.vram, numbers_[written_]);
      }
      render_ << buf;
      for (const auto& o : opens) {
        opens_ << fmt::format("{:.3f},{},\"{}\"\n", o.t, segment(o.t).second, Csv(o.path));
        if (session_.opened.size() < 20000) session_.opened.push_back({o.t, o.path});
      }
      for (const auto& e : events)
        tracks_ << fmt::format("{:.3f},{},{},{},\"{}\",\"{}\"\n", e.t, e.segment, e.event, e.id,
                               Csv(e.name), Csv(e.path));
      const auto now = Clock::now();
      if (now >= next_sample) {
        next_sample = now + std::chrono::seconds(1);
        const int seg = starts.back().second;
        Sample(seg);
        frames_.flush(); render_.flush(); opens_.flush(); tracks_.flush(); system_.flush(); threads_.flush(); memory_.flush(); hitches_.flush(); metrics_.flush(); probe_file_.flush();
#if defined(__linux__)
        if (level_ == kDeep) {
          if (now >= next_memory_ || seg != memory_seg_) {
            next_memory_ = now + std::chrono::seconds(60);
            memory_seg_ = seg;
            SampleMemory(seg);
          }
          if (now >= next_profile_ || seg != profile_seg_) {
            next_profile_ = now + std::chrono::seconds(30);
            profile_seg_ = seg;
            WriteProfile();
          }
        }
#endif
      }
      if (now >= next_summary || finishing) {
        next_summary = now + std::chrono::seconds(10);
        log_->flush();
        WriteSummary(starts.back().second);
      }
      if (finishing || (report_at >= 0 && Seconds() >= report_at)) {
        report_at = Seconds() + 180;
        try {
          WriteReport();
        } catch (const std::exception& e) {
          REXLOG_WARN("[ht-diag] report: {}", e.what());
        }
      }
    }
    std::lock_guard lock(finish_mutex_);
    finished_ = true;
    finish_signal_.notify_all();
  }

  void WriteReport() {
    const auto begun = Clock::now();
    session_.build = HT_BUILD_STAMP;
    session_.level = level_ == kDeep ? "deep" : "light";
    session_.language = rex::cvar::GetFlagByName("ht_ui_language");
    session_.started = stamp_;
    session_.frame_cost_us = session_.frames.empty() ? -1 : double(cost_ns_.load()) / 1000 / double(session_.frames.size());
    session_.machine = Machine();
    session_.limits.clear();
#if defined(__linux__)
    if (gpu_dir_.empty()) session_.limits = "gpu";
    if (level_ == kDeep && !prof_samples_) session_.limits += " profile";
#else
    session_.limits = "windows";
#endif
    const std::string report = analysis::Report(session_, analysis::Analyze(session_));
    const auto write = [&](const char* name, const std::string& text) {
      std::ofstream out(dir_ / name, std::ios::binary | std::ios::trunc);
      out << text;
    };
    write("report.json", report);
    write("relatorio.html", analysis::Page(report));
    log_->flush();
    for (auto* f : {&frames_, &render_, &opens_, &tracks_, &system_, &threads_, &memory_, &hitches_, &metrics_, &probe_file_}) f->flush();
    const std::string home = Home();
    const bool packed = analysis::Zip(dir_ / ("HydroThunder-analise-" + stamp_ + ".zip"), dir_,
        {"relatorio.html", "report.json", "resumo.txt", "info.txt", "tracks.csv", "frames.csv", "render.csv", "system.csv", "threads.csv", "opens.csv", "gpu_metrics.csv", "probe.csv", "memory.csv", "profile.csv", "hitches.csv", "game.log"},
        [&](const std::string& name, std::string& data) { if (name == "info.txt" || name == "game.log") Private(data, home); });
    REXLOG_INFO("[ht-diag] report {} in {:.0f} ms", packed ? "written" : "NOT packed", std::chrono::duration<double, std::milli>(Clock::now() - begun).count());
  }
  static std::string Home() {
    const char* home = std::getenv("USERPROFILE");
    if (!home || !*home) home = std::getenv("HOME");
    return home ? home : "";
  }
  // What goes to someone else says neither who plays nor where the folders are.
  static void Private(std::string& text, const std::string& home) {
    const auto swap = [&](const std::string& what, const std::string& with) {
      if (what.size() < 3) return;
      std::string out;
      size_t from = 0, at;
      while ((at = text.find(what, from)) != text.npos) out.append(text, from, at - from), out += with, from = at + what.size();
      if (from) text = out + text.substr(from);
    };
    const auto slash = home.find_last_of("/\\");
    if (slash != home.npos && slash + 1 < home.size() && home != "/root") {
      const std::string user = home.substr(slash + 1);
      for (const char* s : {"/", "\\", "\\\\"}) for (const char* e : {"/", "\\"}) swap(s + user + e, std::string(s) + "..." + e);
    }
    // The options that hold a name.
    std::istringstream in(text);
    std::string line, out;
    while (std::getline(in, line)) if (line.find("ht_player_name") == line.npos && line.find("gamertag") == line.npos) out += line + "\n";
    text = std::move(out);
  }
  std::vector<std::pair<std::string, std::string>> Machine() const {
    const auto flag = [](const char* name) { std::string v = rex::cvar::GetFlagByName(name); return v; };
    std::vector<std::pair<std::string, std::string>> rows{{"cpu", cpu::Name() + " (" + std::to_string(cpu::Threads()) + " threads)"}, {"gpu", gpu_name_}, {"system", system_name_}};
    if (memory_mb_ > 0) rows.push_back({"memory", fmt::format("{:.0f} GB", memory_mb_ / 1024)});
    std::string settings;
    for (const char* name : {"ht_game_mode", "ht_output_width", "ht_aspect", "window_height", "ht_internal_resolution", "ht_antialiasing", "ht_upscale_mode", "ht_frame_generation", "fps_limit", "anisotropic_override",
                             "ht_shadows", "ht_draw_distance", "ht_hd_textures"})
      settings += std::string(settings.empty() ? "" : ", ") + name + "=" + flag(name);
    std::string effects;
    for (const char* name : {"light", "shadows", "occlusion", "water", "shore", "caustics", "fog", "shafts", "bloom", "exposure", "tone", "motion", "vignette", "grain", "aberration"})
      if (const auto v = flag((std::string("ht_fx_") + name).c_str()); !v.empty() && v != "0") effects += std::string(effects.empty() ? "" : ", ") + name + "=" + v;
    rows.push_back({"settings", settings});
    rows.push_back({"effects", effects.empty() ? "0" : effects});
    return rows;
  }

  // For the player: the tracks recorded so far and what this machine does not tell.
  void WriteSummary(int playing) {
    std::map<int, std::string> names;
    { std::lock_guard lock(mutex_); names = names_; }
    const fs::path temp = dir_ / "resumo.tmp";
    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      out << "HydroThunderPORT - medicao (" << HT_BUILD_STAMP << ")\n\n";
      for (const auto& [segment, name] : names) {
        out << segment << ". " << name << (segment == playing ? "  [em andamento]" : "") << "\n";
        for (int limited = 0; limited < 2; ++limited) {
          auto ms = totals_[segment][limited];
          if (ms.size() < 300) continue;
          std::sort(ms.begin(), ms.end());
          double sum = 0, slow = 0;
          for (float v : ms) sum += v;
          const size_t worst = std::max<size_t>(ms.size() / 100, 1);
          for (size_t i = ms.size() - worst; i < ms.size(); ++i) slow += ms[i];
          out << fmt::format("   {}: {:.1f} FPS, 1% piores {:.1f} FPS, pior quadro {:.0f} ms, {:.0f} s medidos\n",
                             limited ? "com limite" : "sem limite", 1000.0 * ms.size() / sum, 1000.0 * worst / slow,
                             ms.back(), sum / 1000.0);
        }
      }
      out << "\nPistas gravadas: " << names.size() << "\n";
#if defined(__linux__)
      out << "Placa de video (uso, consumo, temperatura): " << (gpu_dir_.empty() ? "NAO LIDA" : "ok")
          << "\nBateria: " << (battery_.empty() ? "nao ha" : "ok")
          << "\nPerfil do processador: " << (prof_samples_ ? "ok" : "NAO LIDO (veja info.txt)") << "\n";
#endif
      if (!out) return;
    }
    std::error_code error;
    fs::rename(temp, dir_ / "resumo.txt", error);
  }

  void Sample(int seg) {
    const double t = Seconds();
#if defined(__linux__)
    const double wall = prev_wall_ > 0 ? t - prev_wall_ : 0.0;
    prev_wall_ = t;
    const long hz = sysconf(_SC_CLK_TCK);
    const long cores = sysconf(_SC_NPROCESSORS_ONLN);
    // Threads (and process total = sum of threads, so exited threads do not skew it).
    std::map<long, std::pair<std::string, uint64_t>> now_threads;
    double proc_ticks_delta = 0.0, core_wait = -1;
    std::string thread_rows;
    for (const auto& e : fs::directory_iterator("/proc/self/task", fs::directory_options::skip_permission_denied)) {
      const long tid = std::atol(e.path().filename().string().c_str());
      std::string stat = ReadSmall(e.path() / "stat");
      const auto rp = stat.rfind(')');
      if (rp == std::string::npos) continue;
      std::istringstream ss(stat.substr(rp + 2));
      std::string field;
      uint64_t ut = 0, st = 0;
      for (int i = 3; i <= 15 && ss >> field; ++i) {
        if (i == 14) ut = std::strtoull(field.c_str(), nullptr, 10);
        if (i == 15) st = std::strtoull(field.c_str(), nullptr, 10);
      }
      std::string name = ReadSmall(e.path() / "comm");
      while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) name.pop_back();
      const uint64_t ticks = ut + st;
      now_threads[tid] = {name, ticks};
      auto it = prev_threads_.find(tid);
      if (it != prev_threads_.end() && wall > 0 && ticks >= it->second.second) {
        const double d = double(ticks - it->second.second);
        proc_ticks_delta += d;
        const double pct = 100.0 * d / double(hz) / wall;
        if (pct >= 0.5) {
          Waits now;  // schedstat: ns running, ns ready without a core, times it got one
          std::istringstream sched(ReadSmall(e.path() / "schedstat"));
          uint64_t ran = 0;
          sched >> ran >> now.ready_ns;
          const auto state = KeyValues(ReadSmall(e.path() / "status"));
          if (state.count("voluntary_ctxt_switches")) now.sleeps = state.at("voluntary_ctxt_switches");
          if (state.count("nonvoluntary_ctxt_switches")) now.preempted = state.at("nonvoluntary_ctxt_switches");
          now.t = t;
          const Waits before = std::exchange(waits_[tid], now);
          const double span = before.t > 0 ? t - before.t : 0;
          const double ready = span > 0 ? double(now.ready_ns - before.ready_ns) * 1e-7 / span : -1.0;
          if (pct >= 20) core_wait = std::max(core_wait, ready);
          if (pct >= 2) session_.threads.push_back({t, ThreadName(name, tid), float(pct), float(ready)});
          thread_rows += fmt::format("{:.3f},{},{},\"{}\",{:.1f},{:.1f},{:.0f},{:.0f}\n", t, seg, tid, Csv(name), pct,
                                     ready,
                                     span > 0 ? (now.sleeps - before.sleeps) / span : -1.0,
                                     span > 0 ? (now.preempted - before.preempted) / span : -1.0);
        }
        if (level_ == kDeep && pct >= 2.0 && !profiled_.count(tid)) ProfOpen(tid);
      }
    }
    prev_threads_.swap(now_threads);
    threads_ << thread_rows;
    const double proc_cpu = wall > 0 ? 100.0 * proc_ticks_delta / double(hz) / wall : 0.0;

    // System CPU.
    double sys_cpu = 0.0;
    {
      std::istringstream ss(ReadSmall("/proc/stat"));
      std::string cpu;
      uint64_t v[10] = {};
      ss >> cpu;
      for (auto& x : v) ss >> x;
      uint64_t total = 0;
      for (auto x : v) total += x;
      const uint64_t idle = v[3] + v[4];
      if (prev_cpu_total_ && total > prev_cpu_total_)
        sys_cpu = 100.0 * (1.0 - double(idle - prev_cpu_idle_) / double(total - prev_cpu_total_));
      prev_cpu_total_ = total;
      prev_cpu_idle_ = idle;
    }
    // Memory.
    const auto status = KeyValues(ReadSmall("/proc/self/status"));
    const auto meminfo = KeyValues(ReadSmall("/proc/meminfo"));
    auto kb = [](const std::map<std::string, double>& m, const char* k) {
      auto it = m.find(k);
      return it == m.end() ? -1.0 : it->second / 1024.0;
    };
    const double rss = kb(status, "VmRSS"), pswap = kb(status, "VmSwap");
    const double mtotal = kb(meminfo, "MemTotal"), mavail = kb(meminfo, "MemAvailable");
    const double swap_used = kb(meminfo, "SwapTotal") - kb(meminfo, "SwapFree");
    // Page faults (disk stalls) and IO.
    double majflt_s = 0, io_r = 0, io_w = 0;
    {
      std::string stat = ReadSmall("/proc/self/stat");
      const auto rp = stat.rfind(')');
      if (rp != std::string::npos) {
        std::istringstream ss(stat.substr(rp + 2));
        std::string field;
        uint64_t maj = 0;
        for (int i = 3; i <= 12 && ss >> field; ++i) if (i == 12) maj = std::strtoull(field.c_str(), nullptr, 10);
        if (wall > 0 && maj >= prev_majflt_) majflt_s = double(maj - prev_majflt_) / wall;
        prev_majflt_ = maj;
      }
      const auto io = KeyValues(ReadSmall("/proc/self/io"));
      const double rb = io.count("read_bytes") ? io.at("read_bytes") : 0;
      const double wb = io.count("write_bytes") ? io.at("write_bytes") : 0;
      if (wall > 0 && prev_io_r_ >= 0) { io_r = (rb - prev_io_r_) / 1048576.0 / wall; io_w = (wb - prev_io_w_) / 1048576.0 / wall; }
      prev_io_r_ = rb;
      prev_io_w_ = wb;
    }
    // CPU clocks.
    double mhz_sum = 0, mhz_max = 0;
    int mhz_n = 0;
    for (long c = 0; c < cores; ++c) {
      const std::string v = ReadSmall(fmt::format("/sys/devices/system/cpu/cpu{}/cpufreq/scaling_cur_freq", c));
      if (v.empty()) continue;
      const double m = std::atof(v.c_str()) / 1000.0;
      mhz_sum += m; mhz_max = std::max(mhz_max, m); ++mhz_n;
    }
    // GPU (amdgpu sysfs: Steam Deck, ROG Ally, Radeon desktops).
    if (!gpu_probed_) ProbeSysfs();
    double busy = -1, sclk = -1, mclk = -1, vram = -1, vram_total = -1, gtt = -1, gtemp = -1, gpow = -1;
    if (!gpu_dir_.empty()) {
      busy = Num(gpu_dir_ / "gpu_busy_percent");
      sclk = DpmCurrent(gpu_dir_ / "pp_dpm_sclk");
      mclk = DpmCurrent(gpu_dir_ / "pp_dpm_mclk");
      vram = Num(gpu_dir_ / "mem_info_vram_used") / 1048576.0;
      vram_total = Num(gpu_dir_ / "mem_info_vram_total") / 1048576.0;
      gtt = Num(gpu_dir_ / "mem_info_gtt_used") / 1048576.0;
    }
    if (!gpu_hwmon_.empty()) {
      gtemp = Num(gpu_hwmon_ / "temp1_input") / 1000.0;
      double p = Num(gpu_hwmon_ / "power1_average");
      if (p < 0) p = Num(gpu_hwmon_ / "power1_input");
      gpow = p >= 0 ? p / 1e6 : -1;
      if (sclk < 0) { const double f = Num(gpu_hwmon_ / "freq1_input"); sclk = f >= 0 ? f / 1e6 : -1; }
    }
    const double ctemp = cpu_hwmon_.empty() ? -1 : Num(cpu_hwmon_ / "temp1_input") / 1000.0;
    double fan = -1;
    for (const auto& f : fan_inputs_) { const double v = Num(f); if (v > fan) fan = v; }
    double bat_w = -1, bat_pct = -1;
    if (!battery_.empty()) {
      double p = Num(battery_ / "power_now");
      if (p < 0) {
        const double i = Num(battery_ / "current_now"), v = Num(battery_ / "voltage_now");
        if (i >= 0 && v >= 0) p = i * v / 1e6;
      }
      bat_w = p >= 0 ? p / 1e6 : -1;
      bat_pct = Num(battery_ / "capacity");
    }
    system_ << fmt::format(
        "{:.3f},{},{:.1f},{:.1f},{},{:.0f},{:.0f},{:.0f},{:.0f},{:.0f},{:.1f},{:.2f},{:.2f},{:.0f},{:.0f},"
        "{:.0f},{:.0f},{:.0f},{:.0f},{:.0f},{:.0f},{:.1f},{:.1f},{:.2f},{:.2f},{:.0f},{:.0f},{}\n",
        t, seg, proc_cpu, sys_cpu, cores, rss, pswap, mtotal - mavail, mavail, swap_used, majflt_s, io_r,
        io_w, mhz_n ? mhz_sum / mhz_n : -1.0, mhz_n ? mhz_max : -1.0, busy, sclk, mclk, vram, vram_total,
        gtt, gtemp, ctemp, gpow, bat_w, bat_pct, fan, prev_threads_.size());
    memory_mb_ = mtotal;
    session_.system.push_back({t, seg, float(proc_cpu), float(sys_cpu), float(core_wait), float(mhz_n ? mhz_sum / mhz_n : -1), float(busy), float(sclk), float(gpow), float(bat_w), float(ctemp), float(gtemp),
                               float(rss), float(pswap), float(majflt_s), float(io_r), OwnCpu(t)});
#else
    SampleWindows(t, seg);
#endif
    // What is in use, each time it changes and at each race.
    std::string set;
    for (const auto& [name, value] : Machine()) if (name == "settings" || name == "effects") set += name + ": " + value + "; ";
#if defined(__linux__)
    for (const auto& p : limits_) if (std::string v = ReadSmall(p); !v.empty()) set += p.parent_path().filename().string() + "/" + p.filename().string() + "=" + Csv(v) + "; ";
    if (!gpu_dir_.empty()) {
      const std::string table = ReadSmall(gpu_dir_ / "gpu_metrics");
      std::string row;
      for (const unsigned char c : table) fmt::format_to(std::back_inserter(row), "{:02x}", c);
      if (!row.empty()) metrics_ << fmt::format("{:.3f},{},{}\n", t, seg, row);
    }
#endif
    if (std::tie(set, seg) != std::tie(set_, set_seg_)) {
      REXLOG_WARN("[ht-set] t={:.1f}s segment={} {}", t, seg, set);
      set_ = set, set_seg_ = seg;
    }
    const uint64_t dropped = swaps_.Lost() + drawn_.Lost();
    if (dropped) REXLOG_WARN("[ht-diag] {} frame timestamps dropped (telemetry thread late)", dropped);
  }

  // Of one core, in percent, since the last time.
  float OwnCpu(double t) {
    const double ms = double(ThreadUnits()) / UnitsPerMs(), was = std::exchange(own_ms_, ms), at = std::exchange(own_t_, t);
    return at > 0 && t > at ? float((ms - was) / (t - at) / 10) : -1;
  }

#if !defined(__linux__)
  // Clocks, temperatures and power need a driver of their own on Windows: left unknown. The graphics card's time comes from
  // the renderer all the same.
  void SampleWindows(double t, int seg) {
    const auto ticks = [](const FILETIME& f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
    FILETIME made, ended, kernel, user, idle;
    const double wall = prev_wall_ > 0 ? t - prev_wall_ : 0;
    prev_wall_ = t;
    double process = -1, system = -1, read = -1;
    if (GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user)) {
      const double now = ticks(kernel) + ticks(user), before = std::exchange(prev_process_, now);
      if (wall > 0) process = 100 * (now - before) / wall;
    }
    if (GetSystemTimes(&idle, &kernel, &user)) {  // the kernel's time has the idle one in it
      const double all = ticks(kernel) + ticks(user), free = ticks(idle);
      const double all_before = std::exchange(prev_all_, all), free_before = std::exchange(prev_idle_, free);
      if (all > all_before && all_before > 0) system = 100 * (1 - (free - free_before) / (all - all_before));
    }
    PROCESS_MEMORY_COUNTERS memory{};
    memory.cb = sizeof memory;
    const double rss = K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof memory) ? double(memory.WorkingSetSize) / 1048576 : -1;
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof status;
    GlobalMemoryStatusEx(&status);
    memory_mb_ = double(status.ullTotalPhys) / 1048576;
    IO_COUNTERS io{};
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
      const double now = double(io.ReadTransferCount) / 1048576, before = std::exchange(prev_read_, now);
      if (wall > 0) read = (now - before) / wall;
    }
    // Looking for the game's threads goes through those of every program: seldom.
    size_t count = prev_threads_.size();
    if (t >= next_threads_) {
      next_threads_ = t + (level_ == kDeep ? 1 : 4);
      const double span = prev_threads_t_ > 0 ? t - prev_threads_t_ : 0;
      prev_threads_t_ = t;
      std::map<DWORD, double> now_threads;
      const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
      THREADENTRY32 e{};
      e.dwSize = sizeof e;
      for (BOOL more = all != INVALID_HANDLE_VALUE && Thread32First(all, &e); more; more = Thread32Next(all, &e)) {
        if (e.th32OwnerProcessID != GetCurrentProcessId()) continue;
        const HANDLE thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, e.th32ThreadID);
        if (!thread) continue;
        // In cycles: GetThreadTimes charges a whole tick to whoever runs when it falls, and the threads that wake with the
        // clock are the ones measured.
        if (ULONG64 cycles = 0; QueryThreadCycleTime(thread, &cycles)) {
          const double used = double(cycles) / UnitsPerMs() / 1000;
          now_threads[e.th32ThreadID] = used;
          const auto was = prev_threads_.find(e.th32ThreadID);
          const double pct = was != prev_threads_.end() && span > 0 ? 100 * (used - was->second) / span : 0;
          if (pct >= .5) {
            std::string name;
            if (PWSTR text = nullptr; SUCCEEDED(GetThreadDescription(thread, &text)) && text) {
              for (const wchar_t* c = text; *c; ++c) name += *c < 128 ? char(*c) : '?';
              LocalFree(text);
            }
            if (pct >= 2) session_.threads.push_back({t, ThreadName(name, long(e.th32ThreadID)), float(pct), -1});
            threads_ << fmt::format("{:.3f},{},{},\"{}\",{:.1f},-1,-1,-1\n", t, seg, e.th32ThreadID, Csv(name), pct);
          }
        }
        CloseHandle(thread);
      }
      if (all != INVALID_HANDLE_VALUE) CloseHandle(all);
      prev_threads_.swap(now_threads);
      count = prev_threads_.size();
    }
    system_ << fmt::format("{:.3f},{},{:.1f},{:.1f},{},{:.0f},-1,{:.0f},{:.0f},-1,-1,{:.2f},-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,{}\n", t, seg, process, system, cpu::Threads(), rss,
                           memory_mb_ - double(status.ullAvailPhys) / 1048576, double(status.ullAvailPhys) / 1048576, read, count);
    session_.system.push_back({t, seg, float(process), float(system), -1, -1, -1, -1, -1, -1, -1, -1, float(rss), -1, -1, float(read), OwnCpu(t)});
  }
#endif
  // Several threads carry the name of the program, or none.
  static std::string ThreadName(const std::string& name, long tid) { return name.empty() || name.rfind("hydro", 0) == 0 ? "#" + std::to_string(tid) : name.substr(0, name.find(" (F")); }

#if defined(__linux__)
  // What the memory is: each library or file by name, the graphics driver's, and the unnamed regions by their size
  // (the game's 512 MB, the recompiled code's stacks, and what malloc and the driver ask for on their own).
  void SampleMemory(int seg) {
    struct Region { uint64_t maps = 0, size = 0, rss = 0, pss = 0, dirty = 0, swap = 0; };
    std::map<std::string, Region> regions;
    std::ifstream in("/proc/self/smaps", std::ios::binary);
    std::string line;
    Region* region = nullptr;
    const double t = Seconds();
    while (std::getline(in, line)) {
      const auto space = line.find(' '), colon = line.find(':');
      if (space != std::string::npos && line.find('-') < space) {  // "from-to perms offset dev inode   name"
        char* end = nullptr;
        const uint64_t from = std::strtoull(line.c_str(), &end, 16), to = std::strtoull(end + 1, nullptr, 16);
        std::string name;
        std::istringstream fields(line);
        std::string skip;
        for (int i = 0; i < 5; ++i) fields >> skip;
        std::getline(fields >> std::ws, name);
        if (name.empty()) {
          const uint64_t mb = (to - from) >> 20;
          name = mb >= 256 ? "(unnamed, 256 MB or more)" : mb >= 32 ? "(unnamed, 32 to 256 MB)" : mb >= 4 ? "(unnamed, 4 to 32 MB)"
                 : mb >= 1 ? "(unnamed, 1 to 4 MB)" : "(unnamed, under 1 MB)";
        } else if (name.rfind("/dev/dri", 0) == 0) {
          name = "/dev/dri (graphics memory)";
        } else if (name.rfind("/memfd:", 0) == 0 || name.rfind("/dev/shm", 0) == 0) {
          name = "shared: " + name.substr(0, 40);
        } else if (name[0] == '/') {
          name = name.substr(name.rfind('/') + 1);
        } else if (name.rfind("[anon:", 0) != 0 && name[0] != '[') {
          name = "(other)";
        }
        region = &regions[name];
        ++region->maps;
      } else if (region && colon != std::string::npos) {
        const uint64_t kb = std::strtoull(line.c_str() + colon + 1, nullptr, 10);
        const std::string_view key(line.data(), colon);
        if (key == "Size") region->size += kb;
        else if (key == "Rss") region->rss += kb;
        else if (key == "Pss") region->pss += kb;
        else if (key == "Private_Dirty") region->dirty += kb;
        else if (key == "Swap") region->swap += kb;
      }
    }
    Region small;
    for (const auto& [name, r] : regions) {
      if (r.rss < 1024 && r.size < 65536) {
        small.maps += r.maps; small.size += r.size; small.rss += r.rss; small.pss += r.pss; small.dirty += r.dirty; small.swap += r.swap;
        continue;
      }
      MemoryRow(t, seg, name, r.maps, r.size, r.rss, r.pss, r.dirty, r.swap);
    }
    MemoryRow(t, seg, "(small ones)", small.maps, small.size, small.rss, small.pss, small.dirty, small.swap);
    // malloc: taken from the system in arenas and in regions of their own; in use; free inside.
    if (const auto info = reinterpret_cast<struct mallinfo2 (*)()>(dlsym(RTLD_DEFAULT, "mallinfo2"))) {
      const auto m = info();
      MemoryRow(t, seg, "malloc: arenas", m.ordblks, m.arena >> 10, 0, 0, 0, 0);
      MemoryRow(t, seg, "malloc: own regions", m.hblks, m.hblkhd >> 10, 0, 0, 0, 0);
      MemoryRow(t, seg, "malloc: in use", 0, m.uordblks >> 10, 0, 0, 0, 0);
      MemoryRow(t, seg, "malloc: free inside", 0, m.fordblks >> 10, 0, 0, 0, 0);
    }
  }
  void MemoryRow(double t, int seg, const std::string& name, uint64_t maps, uint64_t size, uint64_t rss, uint64_t pss, uint64_t dirty, uint64_t swap) {
    const auto mb = [](uint64_t kb) { return double(kb) / 1024; };
    memory_ << fmt::format("{:.3f},{},\"{}\",{},{:.1f},{:.1f},{:.1f},{:.1f},{:.1f}\n", t, seg, Csv(name), maps, mb(size), mb(rss), mb(pss), mb(dirty), mb(swap));
  }

  // ---- CPU sampling profiler (perf_event, no root needed with perf_event_paranoid<=2) ----
  // Each busy thread (>=2% CPU) gets a task-clock sampling event: one sample per 1 ms of
  // that thread's CPU time, user space only, with the user call chain when the code has
  // frame pointers. Aggregated per track segment and thread name; addresses are stored as
  // module + offset (symbolized offline against the exact binaries of this build).
  static constexpr size_t kProfPages = 64;  // data pages per thread (power of two)
  struct Prof { long tid; int fd; void* base; size_t size; };
  struct RawSample { double t; long tid; uint64_t ip, caller; };
  struct AddrKey {
    int seg; int thread; uint64_t addr;
    bool operator==(const AddrKey& o) const { return seg == o.seg && thread == o.thread && addr == o.addr; }
  };
  struct AddrKeyHash {
    size_t operator()(const AddrKey& k) const {
      return std::hash<uint64_t>()(k.addr * 1315423911u ^ (uint64_t(k.seg) << 40) ^ (uint64_t(k.thread) << 20));
    }
  };

  void ProfOpen(long tid) {
    profiled_.insert(tid);
    if (prof_disabled_ || prof_.size() >= 24) return;
    perf_event_attr a{};
    a.size = sizeof(a);
    a.type = PERF_TYPE_SOFTWARE;
    a.config = PERF_COUNT_SW_TASK_CLOCK;
    a.sample_period = 1000000;  // 1 ms of the thread's CPU time
    a.sample_type = PERF_SAMPLE_IP | PERF_SAMPLE_TID | PERF_SAMPLE_TIME | PERF_SAMPLE_CALLCHAIN;
    a.exclude_kernel = 1;
    a.exclude_hv = 1;
    a.exclude_callchain_kernel = 1;
    a.sample_max_stack = 8;
    a.use_clockid = 1;
    a.clockid = CLOCK_MONOTONIC;
    int fd = int(syscall(SYS_perf_event_open, &a, pid_t(tid), -1, -1, PERF_FLAG_FD_CLOEXEC));
    if (fd < 0 && errno == EINVAL) {  // older kernels: no sample_max_stack
      a.sample_max_stack = 0;
      fd = int(syscall(SYS_perf_event_open, &a, pid_t(tid), -1, -1, PERF_FLAG_FD_CLOEXEC));
    }
    if (fd < 0) {
      const int err = errno;
      if (!prof_status_written_) {
        prof_status_written_ = true;
        std::ofstream(dir_ / "info.txt", std::ios::app)
            << "cpu profiler: perf_event_open FAILED errno=" << err << " (" << std::strerror(err)
            << ") perf_event_paranoid=" << ReadSmall("/proc/sys/kernel/perf_event_paranoid");
      }
      if (err == EACCES || err == EPERM || err == ENOSYS || err == ENOENT) prof_disabled_ = true;
      return;
    }
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    const size_t size = (kProfPages + 1) * page;
    void* base = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) {
      close(fd);
      return;
    }
    prof_.push_back({tid, fd, base, size});
    if (!prof_status_written_) {
      prof_status_written_ = true;
      std::ofstream(dir_ / "info.txt", std::ios::app)
          << "cpu profiler: perf_event OK (task-clock, 1 sample per ms of thread CPU), perf_event_paranoid="
          << ReadSmall("/proc/sys/kernel/perf_event_paranoid");
    }
  }

  // "name#tid": many threads share the process name, and the game thread must stay apart.
  std::string ThreadLabel(long tid) const {
    auto it = prev_threads_.find(tid);
    return fmt::format("{}#{}", it == prev_threads_.end() ? std::string("?") : it->second.first, tid);
  }
  // Name of the nearest exported symbol, for system libraries (libc, Vulkan driver) that
  // cannot be symbolized offline. Our own binaries are symbolized offline with nm.
  std::string DlName(uint64_t a, const std::string& module) {
    if (!a || module == "hydrothunder" || module == "librexruntime.so" || module == "librexgpu-native.so" || module == "librexgpu-xenos.so") return {};
    auto c = dlname_cache_.find(a);
    if (c != dlname_cache_.end()) return c->second;
    std::string out;
    Dl_info info{};
    if (dladdr(reinterpret_cast<void*>(a), &info) && info.dli_sname) out = info.dli_sname;
    if (dlname_cache_.size() < 200000) dlname_cache_[a] = out;
    return out;
  }

  int ThreadIndex(long tid) {
    const std::string name = ThreadLabel(tid);
    auto f = thread_index_.find(name);
    if (f != thread_index_.end()) return f->second;
    const int idx = int(thread_names_.size());
    thread_names_.push_back(name);
    thread_index_[name] = idx;
    return idx;
  }

  void ProfDrain(const std::vector<std::pair<double, int>>& starts) {
    if (prof_.empty()) return;
    const size_t page = size_t(sysconf(_SC_PAGESIZE));
    const uint64_t dsize = kProfPages * page;
    std::vector<uint8_t> rec;
    double newest = 0;
    for (auto& p : prof_) {
      auto* meta = static_cast<perf_event_mmap_page*>(p.base);
      const uint8_t* data = static_cast<const uint8_t*>(p.base) + page;
      const uint64_t head = __atomic_load_n(&meta->data_head, __ATOMIC_ACQUIRE);
      uint64_t tail = meta->data_tail;
      auto copy = [&](uint64_t off, void* dst, size_t n) {
        uint8_t* d = static_cast<uint8_t*>(dst);
        for (size_t i = 0; i < n; ++i) d[i] = data[(off + i) % dsize];
      };
      while (tail + sizeof(perf_event_header) <= head) {
        perf_event_header h{};
        copy(tail, &h, sizeof(h));
        if (h.size < sizeof(h) || tail + h.size > head) break;
        rec.resize(h.size);
        copy(tail, rec.data(), h.size);
        tail += h.size;
        if (h.type == PERF_RECORD_LOST && h.size >= 24) {
          uint64_t lost = 0;
          std::memcpy(&lost, rec.data() + 16, 8);
          prof_lost_ += lost;
          continue;
        }
        if (h.type != PERF_RECORD_SAMPLE || h.size < 8 + 32) continue;
        const uint8_t* r = rec.data() + 8;
        uint64_t ip = 0, time = 0, nr = 0;
        uint32_t pidtid[2] = {};
        std::memcpy(&ip, r, 8);
        std::memcpy(pidtid, r + 8, 8);
        std::memcpy(&time, r + 16, 8);
        std::memcpy(&nr, r + 24, 8);
        const double t = double(int64_t(time) - mono0_ns_) * 1e-9;
        newest = std::max(newest, t);
        int seg = 0;
        for (const auto& [ts, s] : starts) if (t >= ts) seg = s;
        const int th = ThreadIndex(long(pidtid[1]));
        ++prof_samples_;
        ++self_[{seg, th, ip}];
        // Call chain (user part): inclusive counts for each distinct frame in the
        // executable mappings (garbage from code without frame pointers is dropped).
        uint64_t caller = 0;
        uint64_t seen[10] = {};
        int nseen = 0;
        const size_t avail = (h.size - 8 - 32) / 8;
        for (uint64_t i = 0; i < nr && i < avail && i < 10; ++i) {
          uint64_t a = 0;
          std::memcpy(&a, r + 32 + 8 * i, 8);
          if (a >= uint64_t(-4095) || a == 0) continue;  // PERF_CONTEXT_* markers
          if (!InExecutable(a)) continue;
          bool dup = false;
          for (int j = 0; j < nseen; ++j) dup |= seen[j] == a;
          if (dup) continue;
          seen[nseen++] = a;
          if (a != ip && !caller) caller = a;
          if (incl_.size() < 3000000) ++incl_[{seg, th, a}];
        }
        recent_.push_back({t, long(pidtid[1]), ip, caller});
      }
      __atomic_store_n(&meta->data_tail, tail, __ATOMIC_RELEASE);
    }
    while (!recent_.empty() && recent_.front().t < newest - 4.0) recent_.pop_front();
  }

  // Executable mappings, refreshed when an address is outside all of them (new library).
  struct Mapping { uint64_t start, end, base; std::string module; bool exec; };
  void LoadMaps() {
    maps_.clear();
    std::istringstream ss(ReadSmall("/proc/self/maps"));
    std::string line;
    std::map<std::string, uint64_t> base;
    std::vector<Mapping> all;
    while (std::getline(ss, line)) {
      const auto dash = line.find('-'), sp = line.find(' ');
      if (dash == std::string::npos || sp == std::string::npos) continue;
      const uint64_t s = std::strtoull(line.substr(0, dash).c_str(), nullptr, 16);
      const uint64_t e = std::strtoull(line.substr(dash + 1, sp - dash - 1).c_str(), nullptr, 16);
      const bool x = line.size() > sp + 3 && line[sp + 3] == 'x';
      const auto slash = line.find('/');
      std::string path = slash == std::string::npos ? std::string() : line.substr(slash);
      if (path.empty()) {
        const auto br = line.find('[');
        if (br != std::string::npos) path = line.substr(br);
      }
      if (!path.empty()) {
        auto it = base.find(path);
        if (it == base.end() || s < it->second) base[path] = s;
      }
      all.push_back({s, e, 0, path, x});
    }
    for (auto& m : all) {
      if (!m.exec) continue;
      m.base = m.module.empty() ? m.start : base[m.module];
      const auto sl = m.module.find_last_of('/');
      if (sl != std::string::npos) m.module = m.module.substr(sl + 1);
      if (m.module.empty()) m.module = "[anon]";
      maps_.push_back(m);
    }
    std::sort(maps_.begin(), maps_.end(), [](const Mapping& a, const Mapping& b) { return a.start < b.start; });
    maps_loaded_ = Clock::now();
  }
  const Mapping* FindMap(uint64_t a) {
    auto it = std::upper_bound(maps_.begin(), maps_.end(), a, [](uint64_t v, const Mapping& m) { return v < m.start; });
    if (it == maps_.begin()) return nullptr;
    --it;
    return a < it->end ? &*it : nullptr;
  }
  bool InExecutable(uint64_t a) {
    if (maps_.empty()) LoadMaps();
    if (FindMap(a)) return true;
    if (Clock::now() - maps_loaded_ > std::chrono::seconds(5)) {
      LoadMaps();
      return FindMap(a) != nullptr;
    }
    return false;
  }
  std::pair<std::string, uint64_t> Symbolic(uint64_t a) {
    if (!a) return {"", 0};
    if (maps_.empty()) LoadMaps();
    const Mapping* m = FindMap(a);
    if (!m) { LoadMaps(); m = FindMap(a); }
    return m ? std::make_pair(m->module, a - m->base) : std::make_pair(std::string("?"), a);
  }

  // What every profiled thread was doing during a slow frame (>= 50 ms).
  void DumpHitch(double t_end, double ms, int seg) {
    if (hitch_count_[seg] >= 60) return;
    ++hitch_count_[seg];
    const double from = t_end - ms / 1000.0 - 0.05, to = t_end + 0.02;
    // Aggregated: samples per (thread, instruction, caller) inside the slow frame.
    std::map<std::tuple<long, uint64_t, uint64_t>, int> agg;
    for (const auto& s : recent_)
      if (s.t >= from && s.t <= to) ++agg[{s.tid, s.ip, s.caller}];
    std::vector<std::pair<int, std::tuple<long, uint64_t, uint64_t>>> rows;
    for (const auto& [k, n] : agg) rows.push_back({n, k});
    std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (rows.size() > 300) rows.resize(300);
    std::string out;
    for (const auto& [n, k] : rows) {
      const auto [tid, ip, caller] = k;
      const auto [mod, off] = Symbolic(ip);
      const auto [cmod, coff] = Symbolic(caller);
      const std::string sym = DlName(ip, mod);
      out += fmt::format("{:.4f},{},{:.1f},\"{}\",{},{:x},{},{:x},{},\"{}\"\n", t_end, seg, ms,
                         Csv(ThreadLabel(tid)), mod, off, cmod, coff, n, Csv(sym));
    }
    if (rows.empty()) out = fmt::format("{:.4f},{},{:.1f},,(no samples),0,,0,0\n", t_end, seg, ms);
    hitches_ << out;
  }

  // Cumulative profile (rewritten each time): self = samples where the address was the
  // current instruction; incl = samples where it was anywhere in the (valid) call chain.
  void WriteProfile() {
    if (self_.empty()) return;
    try {
      LoadMaps();
      const fs::path tmp = dir_ / "profile.csv.tmp";
      {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f << "segment,thread,kind,module,offset,samples,sym\n";
        auto dump = [&](const auto& m, const char* kind, uint32_t min) {
          for (const auto& [k, n] : m) {
            if (n < min) continue;
            const auto [mod, off] = Symbolic(k.addr);
            f << k.seg << ",\"" << Csv(thread_names_[size_t(k.thread)]) << "\"," << kind << "," << mod << ","
              << fmt::format("{:x}", off) << "," << n << ",\"" << Csv(DlName(k.addr, mod)) << "\"\n";
          }
        };
        dump(self_, "self", 3);
        dump(incl_, "incl", 8);
        f << "-1,\"(total)\",meta,samples," << prof_samples_ << ",lost=" << prof_lost_ << ",\n";
      }
      fs::rename(tmp, dir_ / "profile.csv");
    } catch (...) {
    }
  }

  void ProbeSysfs() {
    gpu_probed_ = true;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/class/drm", ec)) {
      const auto n = e.path().filename().string();
      if (n.rfind("card", 0) != 0 || n.find('-') != std::string::npos) continue;
      const fs::path dev = e.path() / "device";
      if (ReadSmall(dev / "vendor").rfind("0x1002", 0) != 0) continue;
      if (!fs::exists(dev / "gpu_busy_percent")) continue;
      gpu_dir_ = dev;
      for (const auto& h : fs::directory_iterator(dev / "hwmon", ec)) { gpu_hwmon_ = h.path(); break; }
      break;
    }
    for (const auto& h : fs::directory_iterator("/sys/class/hwmon", ec)) {
      std::string name = ReadSmall(h.path() / "name");
      while (!name.empty() && name.back() == '\n') name.pop_back();
      if (cpu_hwmon_.empty() && (name == "k10temp" || name == "zenpower" || name == "coretemp")) cpu_hwmon_ = h.path();
      if (fs::exists(h.path() / "fan1_input")) fan_inputs_.push_back(h.path() / "fan1_input");
      hwmon_names_ += name + " ";
    }
    for (const auto& b : fs::directory_iterator("/sys/class/power_supply", ec)) {
      if (ReadSmall(b.path() / "type").rfind("Battery", 0) == 0) { battery_ = b.path(); break; }
    }
    // The limits of power in use, as the system tells them.
    const auto limit = [&](const fs::path& p) { if (fs::exists(p, ec) && !ReadSmall(p).empty()) limits_.push_back(p); };
    for (const char* n : {"power1_cap", "power2_cap"}) limit(gpu_hwmon_ / n);
    for (const char* n : {"ppt_pl1_spl", "ppt_pl2_sppt", "ppt_pl3_fppt", "ppt_apu_sppt", "ppt_fppt"}) {
      limit(fs::path("/sys/devices/platform/asus-nb-wmi") / n);
      limit(fs::path("/sys/class/firmware-attributes/asus-armoury/attributes") / n / "current_value");
    }
    for (const char* p : {"/sys/firmware/acpi/platform_profile", "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor", "/sys/devices/system/cpu/cpu0/cpufreq/energy_performance_preference",
                          "/sys/devices/system/cpu/cpufreq/boost", "/sys/devices/system/cpu/smt/active",
                          // The Ally's processor fell from 3.1 to 1.7 GHz for good with every limit above as it was, just as its full battery began to give a little.
                          "/sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq", "/sys/devices/system/cpu/cpu0/cpufreq/scaling_min_freq", "/sys/devices/system/cpu/amd_pstate/status"}) limit(p);
    for (const auto& e : fs::directory_iterator("/sys/class/power_supply", ec)) { limit(e.path() / "online"); limit(e.path() / "status"); limit(e.path() / "charge_control_end_threshold"); }
    limit(gpu_dir_ / "power_dpm_force_performance_level");
    std::ofstream info(dir_ / "info.txt", std::ios::app);
    info << "sysfs gpu: " << (gpu_dir_.empty() ? "(no amdgpu sysfs; VRAM only from [ht-vram])" : gpu_dir_.string())
         << "\nsysfs gpu hwmon: " << gpu_hwmon_.string() << "\ncpu hwmon: " << cpu_hwmon_.string()
         << "\nhwmon names: " << hwmon_names_ << "\nbattery: " << battery_.string() << "\n";
  }
  static double DpmCurrent(const fs::path& p) {
    std::istringstream ss(ReadSmall(p));
    std::string line;
    while (std::getline(ss, line)) {
      if (line.find('*') == std::string::npos) continue;
      const auto colon = line.find(':');
      return colon == std::string::npos ? -1 : std::atof(line.c_str() + colon + 1);
    }
    return -1;
  }
  static std::map<std::string, double> KeyValues(const std::string& text) {
    std::map<std::string, double> m;
    std::istringstream ss(text);
    std::string line;
    while (std::getline(ss, line)) {
      const auto c = line.find(':');
      if (c == std::string::npos) continue;
      m[line.substr(0, c)] = std::atof(line.c_str() + c + 1);
    }
    return m;
  }
#endif
  static double Num(const fs::path& p) {
    const std::string v = ReadSmall(p);
    return v.empty() ? -1.0 : std::atof(v.c_str());
  }
  static std::string ReadSmall(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return {};
    std::string s((std::istreambuf_iterator<char>(in)), {});
    return s;
  }
  static std::string Csv(std::string s) {
    std::replace(s.begin(), s.end(), '"', '\'');
    std::replace(s.begin(), s.end(), '\n', ' ');
    return s;
  }
  double Seconds() const { return std::chrono::duration<double>(Clock::now() - t0_).count(); }
  void Open(std::ofstream& f, const char* name, const char* header) {
    f.open(dir_ / name, std::ios::binary | std::ios::trunc);
    f << header;
  }

  void WriteInfo() {
    std::ofstream info(dir_ / "info.txt", std::ios::binary);
    const std::time_t now = std::time(nullptr);
    char when[64] = {};
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", std::localtime(&now));
    info << "HydroThunderPORT - performance analyzer\n"
         << "build: " << HT_BUILD_STAMP << "\nstarted: " << when << "\nsession: " << dir_.string() << "\n";
#if defined(__linux__)
    utsname u{};
    if (uname(&u) == 0) info << "kernel: " << u.sysname << " " << u.release << " " << u.version << " " << u.machine << "\n";
    {
      std::istringstream os(ReadSmall("/etc/os-release"));
      std::string line;
      while (std::getline(os, line))
        if (line.rfind("PRETTY_NAME=", 0) == 0 || line.rfind("VERSION_ID=", 0) == 0 || line.rfind("ID=", 0) == 0)
          info << "os " << line << "\n", system_name_ = line.rfind("PRETTY_NAME=", 0) == 0 ? line.substr(12) : system_name_;
      std::erase(system_name_, '"');
      system_name_ += std::string(" (") + u.release + ")";
    }
    {
      std::istringstream cpu(ReadSmall("/proc/cpuinfo"));
      std::string line;
      while (std::getline(cpu, line)) if (line.rfind("model name", 0) == 0) { info << "cpu " << line << "\n"; break; }
      info << "logical cpus: " << sysconf(_SC_NPROCESSORS_ONLN) << "\n";
    }
    {
      std::istringstream mem(ReadSmall("/proc/meminfo"));
      std::string line;
      while (std::getline(mem, line))
        if (line.rfind("MemTotal", 0) == 0 || line.rfind("SwapTotal", 0) == 0) info << line << "\n";
    }
    for (const char* k : {"SteamDeck", "SteamOS", "SteamGamepadUI", "XDG_SESSION_TYPE", "XDG_CURRENT_DESKTOP",
                          "WAYLAND_DISPLAY", "DISPLAY", "GAMESCOPE_WAYLAND_DISPLAY", "SDL_VIDEO_DRIVER",
                          "SDL_VIDEODRIVER", "ENABLE_GAMESCOPE_WSI", "MESA_VK_WSI_PRESENT_MODE", "RADV_DEBUG",
                          "RADV_PERFTEST", "AMD_VULKAN_ICD", "VK_ICD_FILENAMES", "VK_INSTANCE_LAYERS",
                          "ENABLE_VULKAN_RENDERDOC_CAPTURE", "MANGOHUD", "DXVK_HUD", "LD_PRELOAD",
                          "APPIMAGE", "STEAM_COMPAT_APP_ID", "SteamAppId"})
      if (const char* v = std::getenv(k)) info << "env " << k << "=" << v << "\n";
    // Anything Vulkan/RenderDoc already mapped into the process at start.
    {
      std::istringstream maps(ReadSmall("/proc/self/maps"));
      std::string line, seen;
      while (std::getline(maps, line)) {
        const auto s = line.find('/');
        if (s == std::string::npos) continue;
        const std::string lib = line.substr(s);
        const std::string l = Lower(lib);
        if ((l.find("renderdoc") != std::string::npos || l.find("vklayer") != std::string::npos ||
             l.find("mangohud") != std::string::npos || l.find("libvulkan") != std::string::npos) &&
            seen.find(lib) == std::string::npos) {
          seen += lib + "\n";
          info << "mapped " << lib << "\n";
        }
      }
    }
#endif
#if defined(_WIN32)
    {
      OSVERSIONINFOW version{};
      version.dwOSVersionInfoSize = sizeof version;
      if (const auto get = reinterpret_cast<LONG(WINAPI*)(OSVERSIONINFOW*)>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"))) get(&version);
      system_name_ = fmt::format("Windows {} ({})", version.dwBuildNumber >= 22000 ? 11 : version.dwMajorVersion, version.dwBuildNumber);
      info << "os " << system_name_ << "\ncpu " << cpu::Name() << "\nlogical cpus: " << cpu::Threads() << "\n";
    }
#endif
    // The player's settings at the time of the run.
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(ht::SettingsDirectory(), ec)) {
      if (e.path().extension() == ".toml") {
        info << "\n===== " << e.path().filename().string() << " =====\n" << ReadSmall(e.path());
      }
    }
    info << "\n";
  }

  std::atomic<bool> started_{false};
  Clock::time_point t0_{};
  fs::path dir_;
  std::string stamp_, gpu_name_, system_name_;
  double memory_mb_ = -1, own_ms_ = 0, own_t_ = 0;
  std::ofstream frames_, render_, tracks_, opens_, system_, threads_, memory_;
  // What the report is made of; the recorder's thread alone.
  static constexpr size_t kMostFrames = 1200000;  // some three hours at 120 FPS, 100 MB
  analysis::Session session_;
  std::vector<uint64_t> numbers_;  // of session_.drawn
  size_t written_ = 0;
  std::mutex finish_mutex_;
  std::condition_variable finish_signal_;
  bool finish_ = false, finished_ = false;
#if defined(_WIN32)
  uint64_t cycles0_ = 0;
  double prev_wall_ = 0, prev_process_ = 0, prev_all_ = 0, prev_idle_ = 0, prev_read_ = 0, next_threads_ = 0, prev_threads_t_ = 0;
  std::map<DWORD, double> prev_threads_;
#endif
  std::thread worker_;

  std::mutex mutex_;
  int segment_ = 0;
  std::string current_track_;  // empty: menus
  std::map<int, std::string> names_;
  std::vector<std::pair<double, int>> segment_starts_{{0.0, 0}};
  std::vector<OpenRow> pending_opens_;
  std::vector<EventRow> pending_events_;

  spdlog::sink_ptr log_;
  std::map<int, std::array<std::vector<float>, 2>> totals_;

#if defined(__linux__)
  double prev_wall_ = 0;
  std::map<long, std::pair<std::string, uint64_t>> prev_threads_;
  struct Waits { double t = 0, sleeps = 0, preempted = 0; uint64_t ready_ns = 0; };
  std::map<long, Waits> waits_;
  Clock::time_point next_memory_{};
  int memory_seg_ = 0;
  uint64_t prev_cpu_total_ = 0, prev_cpu_idle_ = 0, prev_majflt_ = 0;
  double prev_io_r_ = -1, prev_io_w_ = -1;
  bool gpu_probed_ = false;
  fs::path gpu_dir_, gpu_hwmon_, cpu_hwmon_, battery_;
  std::vector<fs::path> fan_inputs_, limits_;
  std::string hwmon_names_;
  // CPU profiler.
  int64_t mono0_ns_ = 0;
  std::vector<Prof> prof_;
  std::set<long> profiled_;
  bool prof_disabled_ = false, prof_status_written_ = false;
  uint64_t prof_samples_ = 0, prof_lost_ = 0;
  std::unordered_map<AddrKey, uint32_t, AddrKeyHash> self_, incl_;
  std::vector<std::string> thread_names_;
  std::map<std::string, int> thread_index_;
  std::deque<RawSample> recent_;
  std::vector<Mapping> maps_;
  Clock::time_point maps_loaded_{};
  std::map<int, int> hitch_count_;
  std::unordered_map<uint64_t, std::string> dlname_cache_;
  Clock::time_point next_profile_{};
  int profile_seg_ = 0;
#endif
  std::ofstream hitches_, metrics_, probe_file_;
  std::string set_;
  int set_seg_ = -1;
};

}  // namespace ht::diag
