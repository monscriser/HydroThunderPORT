#pragma once
// The performance analyzer's arithmetic: from what was recorded of a session (ht_diag.h) to a page anyone can open, the same in
// JSON, and one ZIP with everything. Knows nothing of the game or of the system, so tools/test/reworked/analysis.cpp can check it.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ht_png.h"

namespace ht::analysis {
namespace fs = std::filesystem;

struct Frame { double t; float ms, cpu, x, y, kmh; int16_t segment, limit; };  // the game's, at each picture it hands over; below 0: not known
struct Drawn { double t; float work, cpu, wait, gpu, shader; uint32_t draws, skipped, copies, uploaded_kb, vram; };  // the renderer's
struct System {  // each second
  double t; int segment;
  float process, system, core_wait, cpu_mhz, gpu_busy, gpu_mhz, gpu_w, battery_w, cpu_c, gpu_c, ram, swap, faults, read, own;
};
struct Thread { double t; std::string name; float pct, wait; };  // % of a core; % of the time ready without one
struct Mark { double t; int segment; std::string name; };  // segment 0: menus
struct Session {
  std::string build, level, language, started, limits;  // limits: what this machine does not tell
  std::vector<std::pair<std::string, std::string>> machine;
  std::vector<Frame> frames;
  std::vector<Drawn> drawn;
  std::vector<System> system;
  std::vector<Thread> threads;
  std::vector<Mark> marks{{0, 0, ""}};
  std::vector<std::pair<double, std::string>> opened;
  double frame_cost_us = -1;  // what the recorder takes from the game in each frame
};

inline constexpr double kLoading = 25;  // seconds of a track left out of its numbers: loading and countdown
// 60 pictures in a second is the game's own pace. A lower limit of the player is not a drop.
inline double Target(int limit) { return 1000.0 / (limit > 0 && limit < 60 ? limit : 60); }

// Why a drop happened, from what each side was doing. The first that explains it wins; the page has the words.
enum class Cause { kShaders, kDisk, kGpu, kGpuClock, kRenderer, kGame, kCores, kGpuWait, kPacing, kUnknown };
inline const char* Name(Cause c) {
  constexpr const char* names[] = {"shaders", "disk", "gpu", "gpu_clock", "renderer", "game", "cores", "gpu_wait", "pacing", "unknown"};
  return names[int(c)];
}
struct Means {  // of the frames in a span; below 0: nobody told
  double ms = -1, game = -1, renderer = -1, work = -1, wait = -1, gpu = -1, shader = 0, draws = -1, core_wait = -1, cpu_mhz = -1, gpu_mhz = -1, gpu_busy = -1, faults = -1, read = -1, power = -1;
};
struct Drop {
  double from, to, lost;  // seconds; milliseconds over the target
  double worst;
  int segment, frames;
  bool loading;
  float x, y, kmh;
  Means now, before;
  Cause cause;
  double target;  // milliseconds
  std::vector<std::string> opened;
  std::vector<Thread> threads;
};
struct Track {
  int segment; std::string name; double from, to;
  int frames = 0, late = 0; double seconds = 0, fps = 0, low1 = 0, low01 = 0, least = 0, p50 = 0, p99 = 0, worst = 0, below = 0;
  Means mean; Cause limit = Cause::kUnknown; bool holds = false;  // holds: it keeps the pace, so nothing limits it
  std::vector<Thread> threads;
};
struct Result { std::vector<Track> tracks; std::vector<Drop> drops; double best_gpu_mhz = -1, best_cpu_mhz = -1; int drops_total = 0; };

template <typename T>
std::pair<size_t, size_t> Span(const std::vector<T>& rows, double from, double to) {
  const auto at = [&](double t) { return size_t(std::lower_bound(rows.begin(), rows.end(), t, [](const T& r, double v) { return r.t < v; }) - rows.begin()); };
  return {at(from), at(to)};
}
class Mean {
 public:
  void Add(double v) { if (v >= 0) sum_ += v, ++n_; }
  double Get() const { return n_ ? sum_ / n_ : -1; }
 private:
  double sum_ = 0; int n_ = 0;
};
inline Means Of(const Session& s, double from, double to) {
  Mean ms, game, renderer, work, wait, gpu, shader, draws, cores, cpu, gpu_mhz, busy, faults, read, power;
  for (auto [i, end] = Span(s.frames, from, to); i < end; ++i) ms.Add(s.frames[i].ms), game.Add(s.frames[i].cpu);
  for (auto [i, end] = Span(s.drawn, from, to); i < end; ++i) {
    const auto& d = s.drawn[i];
    renderer.Add(d.cpu), work.Add(d.work), wait.Add(d.wait), gpu.Add(d.gpu), shader.Add(d.shader), draws.Add(d.draws);
  }
  // A second's numbers are written at its end.
  for (auto [i, end] = Span(s.system, from, to + 1); i < end; ++i) {
    const auto& y = s.system[i];
    cores.Add(y.core_wait), cpu.Add(y.cpu_mhz), gpu_mhz.Add(y.gpu_mhz), busy.Add(y.gpu_busy), faults.Add(y.faults), read.Add(y.read), power.Add(y.gpu_w);
  }
  return {ms.Get(), game.Get(), renderer.Get(), work.Get(), wait.Get(), gpu.Get(), std::max(0.0, shader.Get()), draws.Get(), cores.Get(), cpu.Get(), gpu_mhz.Get(), busy.Get(), faults.Get(), read.Get(), power.Get()};
}
inline std::vector<Thread> Busiest(const Session& s, double from, double to) {
  std::map<std::string, Thread> sum;
  std::map<std::string, int> waits;
  std::vector<double> seconds;
  for (auto [i, end] = Span(s.threads, from, to + 1); i < end; ++i) {
    const auto& t = s.threads[i];
    auto& all = sum.try_emplace(t.name, Thread{0, t.name, 0, 0}).first->second;
    all.pct += t.pct;
    if (t.wait >= 0) all.wait += t.wait, ++waits[t.name];
    if (seconds.empty() || seconds.back() != t.t) seconds.push_back(t.t);
  }
  std::vector<Thread> out;
  for (auto& [name, t] : sum) {
    t.pct /= float(seconds.size());
    t.wait = waits[name] ? t.wait / float(waits[name]) : -1;
    out.push_back(t);
  }
  std::sort(out.begin(), out.end(), [](const Thread& a, const Thread& b) { return a.pct > b.pct; });
  if (out.size() > 6) out.resize(6);
  return out;
}
// `span`: milliseconds a frame had. `opened`: the game opened files meanwhile.
inline Cause Why(const Means& m, double span, double best_gpu_mhz, bool opened) {
  if (m.shader > .25 * span) return Cause::kShaders;
  if (m.gpu >= .85 * span) return m.gpu_mhz > 0 && best_gpu_mhz > 0 && m.gpu_mhz < .8 * best_gpu_mhz ? Cause::kGpuClock : Cause::kGpu;
  // The thread's processor time where the system tells it, else the time it was at work.
  const double renderer = m.renderer >= 0 ? m.renderer : m.work;
  if (renderer >= .82 * span && renderer >= m.game) return Cause::kRenderer;
  if (m.game >= .82 * span) return Cause::kGame;
  if (m.faults > 20 || (opened && m.read > 1)) return Cause::kDisk;
  if (m.core_wait >= 8) return Cause::kCores;
  if (m.wait >= .5 * span) return Cause::kGpuWait;
  return Cause::kUnknown;
}
inline double Low(const std::vector<float>& sorted, double share) {  // pictures in a second of the slowest `share`
  const size_t n = std::max<size_t>(1, size_t(double(sorted.size()) * share));
  double sum = 0;
  for (size_t i = sorted.size() - n; i < sorted.size(); ++i) sum += sorted[i];
  return 1000.0 * double(n) / sum;
}

inline Result Analyze(const Session& s) {
  Result r;
  for (const auto& y : s.system) r.best_gpu_mhz = std::max(r.best_gpu_mhz, double(y.gpu_mhz)), r.best_cpu_mhz = std::max(r.best_cpu_mhz, double(y.cpu_mhz));
  const double end = s.frames.empty() ? 0 : s.frames.back().t;
  const auto place = [&](double t) { size_t i = s.marks.size(); while (i > 1 && s.marks[i - 1].t > t) --i; return i - 1; };

  // The tracks, each time one was played.
  for (size_t k = 0; k < s.marks.size(); ++k) {
    if (!s.marks[k].segment) continue;
    Track track{s.marks[k].segment, s.marks[k].name, s.marks[k].t + kLoading, k + 1 < s.marks.size() ? s.marks[k + 1].t : end + 1};
    std::vector<float> ms;
    double window = 0, least = 1e9, target = Target(60);
    size_t first = 0;
    const auto [from, to] = Span(s.frames, track.from, track.to);
    for (size_t i = from; i < to; ++i) {
      const auto& f = s.frames[i];
      target = Target(f.limit);
      ms.push_back(f.ms);
      track.seconds += f.ms / 1000;
      if (f.ms > 1.3 * target) ++track.late;
      // The slowest second.
      window += f.ms;
      while (window - ms[first] >= 1000) window -= ms[first++];
      if (window >= 900) {
        const double fps = 1000.0 * double(ms.size() - first) / window;
        least = std::min(least, fps);
        if (fps < .95 * 1000 / target) track.below += f.ms / 1000;
      }
    }
    if (ms.size() < 120) continue;
    track.frames = int(ms.size());
    std::sort(ms.begin(), ms.end());
    track.fps = track.frames / track.seconds;
    track.low1 = Low(ms, .01), track.low01 = Low(ms, .001);
    track.least = least < 1e9 ? least : track.fps;
    track.p50 = ms[ms.size() / 2], track.p99 = ms[ms.size() * 99 / 100], track.worst = ms.back();
    track.mean = Of(s, track.from, track.to);
    track.threads = Busiest(s, track.from, track.to);
    track.holds = track.fps >= .985 * 1000 / target;
    track.limit = Why(track.mean, track.mean.ms, r.best_gpu_mhz, false);
    r.tracks.push_back(std::move(track));
  }

  // The drops: late frames, or half a second under the pace, joined when less than half a second apart.
  double recent = 0;
  size_t first = 0;
  bool open = false;
  Drop drop{};
  const auto close = [&] {
    open = false;
    if (drop.lost < 12) return;
    ++r.drops_total;
    r.drops.push_back(drop);
  };
  for (size_t i = 0; i < s.frames.size(); ++i) {
    const auto& f = s.frames[i];
    if (!f.segment) { if (open) close(); recent = 0; first = i + 1; continue; }
    const double target = Target(f.limit), over = f.ms - target;
    recent += f.ms;
    while (first < i && recent - s.frames[first].ms >= 500) recent -= s.frames[first++].ms;
    const bool late = f.ms > 1.3 * target || (recent >= 450 && recent / double(i - first + 1) > 1.05 * target);
    if (open && f.t - drop.to > .5) close();
    if (!late) continue;
    if (!open) {
      const auto& mark = s.marks[place(f.t)];
      drop = {f.t - f.ms / 1000, f.t, 0, 0, f.segment, 0, f.t < mark.t + kLoading, f.x, f.y, f.kmh, {}, {}, Cause::kUnknown, target};
      open = true;
    }
    drop.to = f.t;
    drop.lost += std::max(0.0, over);
    ++drop.frames;
    if (f.ms > drop.worst) drop.worst = f.ms, drop.x = f.x, drop.y = f.y, drop.kmh = f.kmh;
  }
  if (open) close();
  for (auto& d : r.drops) {
    d.now = Of(s, d.from, d.to + .05);
    for (const auto& [t, path] : s.opened) if (t >= d.from - .1 && t <= d.to && d.opened.size() < 6) d.opened.push_back(path);
    d.cause = Why(d.now, d.now.ms, r.best_gpu_mhz, !d.opened.empty());
    // Late and early frames that make up for each other: nobody was slow.
    if (d.cause == Cause::kUnknown && d.now.ms <= 1.05 * d.target) d.cause = Cause::kPacing;
  }
  // What limited a track is what took the most time from it.
  for (auto& t : r.tracks) {
    std::map<Cause, double> lost;
    for (const auto& d : r.drops) if (d.from >= t.from && d.from < t.to) lost[d.cause] += d.lost;
    if (!lost.empty()) t.limit = std::max_element(lost.begin(), lost.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;
  }
  // The page shows the worst ones, and those of the races before those of the loading.
  std::stable_sort(r.drops.begin(), r.drops.end(), [](const Drop& a, const Drop& b) { return a.loading != b.loading ? b.loading : a.lost > b.lost; });
  if (r.drops.size() > 60) r.drops.resize(60);
  for (auto& d : r.drops) {
    d.before = Of(s, d.from - 5, d.from);
    d.threads = Busiest(s, d.from, d.to);
  }
  return r;
}

// ---- JSON ---------------------------------------------------------------------------------------------------------
class Json {
 public:
  std::string text;
  Json& Key(std::string_view k) { Comma(); Quote(k); text += ':'; fresh_ = true; return *this; }
  Json& Open(char c) { Comma(); text += c; fresh_ = true; return *this; }
  Json& Close(char c) { text += c; fresh_ = false; return *this; }
  Json& Text(std::string_view v) { Comma(); Quote(v); return *this; }
  Json& Number(double v, int digits = 2) {
    Comma();
    if (!std::isfinite(v)) { text += "null"; return *this; }
    char b[48]; std::snprintf(b, sizeof b, "%.*f", digits, v);
    std::string n = b;
    if (n.find('.') != n.npos) { while (n.back() == '0') n.pop_back(); if (n.back() == '.') n.pop_back(); }
    text += n == "-0" ? "0" : n;
    return *this;
  }
  Json& Known(double v, int digits = 2) { if (v >= 0) return Number(v, digits); Comma(); text += "null"; return *this; }
  Json& Flag(bool v) { Comma(); text += v ? "true" : "false"; return *this; }

 private:
  bool fresh_ = true;
  void Comma() { if (!fresh_) text += ','; fresh_ = false; }
  void Quote(std::string_view v) {
    text += '"';
    for (const unsigned char c : v) {
      if (c == '"' || c == '\\') text += '\\', text += char(c);
      else if (c < 32 || c == '<') { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); text += b; }  // '<': the page holds it in a script
      else text += char(c);
    }
    text += '"';
  }
};
inline void Put(Json& j, const Means& m) {
  j.Open('{');
  for (const auto& [k, v] : {std::pair{"ms", m.ms}, {"game", m.game}, {"renderer", m.renderer}, {"work", m.work}, {"wait", m.wait}, {"gpu", m.gpu}, {"shader", m.shader}, {"draws", m.draws},
                             {"core_wait", m.core_wait}, {"cpu_mhz", m.cpu_mhz}, {"gpu_mhz", m.gpu_mhz}, {"gpu_busy", m.gpu_busy}, {"faults", m.faults}, {"read", m.read}, {"power", m.power}})
    j.Key(k).Known(v);
  j.Close('}');
}
inline void Put(Json& j, const std::vector<Thread>& threads) {
  j.Key("threads").Open('[');
  for (const auto& t : threads) j.Open('[').Text(t.name).Number(t.pct, 1).Known(t.wait, 1).Close(']');
  j.Close(']');
}
inline std::string Report(const Session& s, const Result& r) {
  Json j;
  j.Open('{');
  j.Key("build").Text(s.build).Key("level").Text(s.level).Key("language").Text(s.language).Key("started").Text(s.started).Key("missing").Text(s.limits);
  j.Key("frame_cost_us").Known(s.frame_cost_us).Key("best_gpu_mhz").Known(r.best_gpu_mhz, 0).Key("best_cpu_mhz").Known(r.best_cpu_mhz, 0);
  Mean own;
  for (const auto& y : s.system) own.Add(y.own);
  j.Key("own_cpu").Known(own.Get(), 3).Key("frames").Number(double(s.frames.size()), 0).Key("drops_total").Number(r.drops_total, 0);
  j.Key("machine").Open('[');
  for (const auto& [k, v] : s.machine) j.Open('[').Text(k).Text(v).Close(']');
  j.Close(']').Key("tracks").Open('[');
  for (const auto& t : r.tracks) {
    j.Open('{').Key("segment").Number(t.segment).Key("name").Text(t.name).Key("from").Number(t.from).Key("to").Number(t.to);
    for (const auto& [k, v] : {std::pair{"seconds", t.seconds}, {"fps", t.fps}, {"low1", t.low1}, {"low01", t.low01}, {"least", t.least}, {"p50", t.p50}, {"p99", t.p99}, {"worst", t.worst}, {"below", t.below}, {"late", double(t.late)}, {"frames", double(t.frames)}})
      j.Key(k).Number(v);
    j.Key("holds").Flag(t.holds).Key("limit").Text(Name(t.limit)).Key("mean");
    Put(j, t.mean);
    Put(j, t.threads);
    j.Close('}');
  }
  j.Close(']').Key("marks").Open('[');
  for (const auto& m : s.marks) j.Open('[').Number(m.t).Number(m.segment).Text(m.name).Close(']');
  // The whole session, a point for each second.
  j.Close(']').Key("seconds").Open('[');
  const int last = s.frames.empty() ? 0 : int(s.frames.back().t);
  for (int sec = 0; sec <= last; ++sec) {
    const auto [i, end] = Span(s.frames, sec, sec + 1);
    double sum = 0, worst = 0;
    for (size_t k = i; k < end; ++k) sum += s.frames[k].ms, worst = std::max(worst, double(s.frames[k].ms));
    const auto m = Of(s, sec, sec + .001 + .998);
    const auto [a, b] = Span(s.system, sec + .5, sec + 1.75);
    const System* y = a < b ? &s.system[a] : nullptr;
    j.Open('[').Number(sec, 0).Number(sum > 0 ? 1000.0 * double(end - i) / sum : 0, 1).Number(worst, 1).Known(m.game).Known(m.renderer >= 0 ? m.renderer : m.work).Known(m.gpu).Known(m.wait).Known(m.draws, 0);
    for (const double v : {y ? y->cpu_mhz : -1.f, y ? y->gpu_mhz : -1.f, y ? y->gpu_busy : -1.f, y ? y->gpu_w : -1.f, y ? y->battery_w : -1.f, y ? y->cpu_c : -1.f, y ? y->gpu_c : -1.f, y ? y->process : -1.f, y ? y->ram : -1.f, y ? y->core_wait : -1.f}) j.Known(v, 1);
    const auto [d, e] = Span(s.drawn, sec, sec + 1);
    j.Known(d < e ? double(s.drawn[e - 1].vram) : -1, 0).Close(']');
  }
  j.Close(']').Key("drops").Open('[');
  for (const auto& d : r.drops) {
    j.Open('{').Key("from").Number(d.from, 3).Key("to").Number(d.to, 3).Key("lost").Number(d.lost, 1).Key("worst").Number(d.worst, 1).Key("frames").Number(d.frames, 0).Key("segment").Number(d.segment, 0);
    j.Key("loading").Flag(d.loading).Key("cause").Text(Name(d.cause)).Key("x").Number(d.x, 1).Key("y").Number(d.y, 1).Key("kmh").Known(d.kmh, 0).Key("now");
    Put(j, d.now);
    j.Key("before");
    Put(j, d.before);
    Put(j, d.threads);
    j.Key("opened").Open('[');
    for (const auto& o : d.opened) j.Text(o);
    // Two seconds before and after, frame by frame.
    j.Close(']').Key("line").Open('[');
    const auto [i, end] = Span(s.frames, d.from - 2, std::min(d.to, d.from + 6) + 2);
    for (size_t k = i; k < end; ++k) {
      const auto& f = s.frames[k];
      const auto [a, b] = Span(s.drawn, f.t - f.ms / 1000, f.t);
      const Drawn* w = a < b ? &s.drawn[b - 1] : nullptr;
      j.Open('[').Number(f.t - d.from, 3).Number(f.ms, 1).Known(f.cpu, 1).Known(w ? (w->cpu >= 0 ? w->cpu : w->work) : -1, 1).Known(w ? w->gpu : -1, 1).Close(']');
    }
    j.Close(']').Close('}');
  }
  j.Close(']').Close('}');
  return std::move(j.text);
}

inline constexpr const char* kPage =
#include "ht_analysis_page.inc"
    ;
inline std::string Page(const std::string& report) {
  std::string page = kPage;
  constexpr std::string_view mark = "/*REPORT*/null";
  if (const auto at = page.find(mark); at != page.npos) page.replace(at, mark.size(), report);
  return page;
}

// ---- ZIP ----------------------------------------------------------------------------------------------------------
// `files` of a folder, packed one at a time, each as `clean` leaves it. The old one stays until the new one is whole.
template <typename Clean>
bool Zip(const fs::path& to, const fs::path& folder, const std::vector<std::string>& files, Clean clean) {
  auto part = to;
  part += ".part";
  std::error_code ec;
  {
    std::ofstream out(part, std::ios::binary | std::ios::trunc);
    std::string list;
    uint64_t at = 0;
    int count = 0;
    const auto put = [](std::string& text, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) text += char(v >> (i * 8)); };
    for (const auto& name : files) {
      std::ifstream in(folder / name, std::ios::binary);
      if (!in) continue;
      std::string data((std::istreambuf_iterator<char>(in)), {});
      clean(name, data);
      std::vector<uint8_t> packed;
      png::Packer packer(packed);
      const auto* bytes = reinterpret_cast<const uint8_t*>(data.data());
      for (size_t i = 0; i < data.size(); i += 1 << 20) packer.Add(bytes + i, std::min<size_t>(1 << 20, data.size() - i));
      packer.Done();
      const uint64_t size = packed.size() - 6;  // zlib's two bytes before and four after
      if (at + size > 0xF0000000u || data.size() > 0xF0000000u) continue;
      std::string middle;
      put(middle, 20, 2), put(middle, 0x800, 2), put(middle, 8, 2), put(middle, 0, 2), put(middle, 0x5A21, 2);
      put(middle, png::Crc(0, bytes, data.size()), 4), put(middle, size, 4), put(middle, data.size(), 4), put(middle, name.size(), 2), put(middle, 0, 2);
      out << "PK\3\4" << middle << name;
      out.write(reinterpret_cast<const char*>(packed.data()) + 2, std::streamsize(size));
      list += "PK\1\2", put(list, 20, 2), list += middle, put(list, 0, 10), put(list, at, 4), list += name;
      at += 4 + middle.size() + name.size() + size;
      ++count;
    }
    std::string tail = "PK\5\6";
    put(tail, 0, 4), put(tail, uint64_t(count), 2), put(tail, uint64_t(count), 2), put(tail, list.size(), 4), put(tail, at, 4), put(tail, 0, 2);
    out << list << tail;
    out.flush();
    if (!out) { out.close(); fs::remove(part, ec); return false; }
  }
  fs::rename(part, to, ec);
  if (ec) fs::remove(part, ec);
  return !ec;
}
}  // namespace ht::analysis
