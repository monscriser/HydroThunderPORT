// The performance analyzer's arithmetic (ht_analysis.h) on a session whose answers are known. analysis_test <new folder>
// Leaves there report.json, relatorio.html and a ZIP.
#include "ht_analysis.h"

using namespace ht::analysis;
static int wrong = 0;
static void Check(bool ok, const std::string& what) { std::printf("%s %s\n", ok ? "ok" : "WRONG", what.c_str()); wrong += !ok; }

int main(int count, char** arg) {
  if (count < 2) return 2;
  Session s;
  s.build = "test"; s.level = "deep"; s.language = "pt"; s.started = "20261226-010000";
  s.machine = {{"cpu", "A </script><b>\"test\"\\"}, {"gpu", "Test"}, {"settings", "x=1"}, {"effects", "0"}};
  s.marks.push_back({10, 1, "Area 51 (Area51)"});
  s.marks.push_back({130, 0, ""});
  s.marks.push_back({140, 2, "Lago"});
  double t = 0;
  // One stretch of the first track for each cause: when, and who takes the time.
  struct Stretch { double from, to; float ms, game, renderer, gpu, wait, shader, mhz, cores, faults; Cause cause; };
  const Stretch stretches[] = {
      {40, 42, 25, 6, 8, 24, 3, 0, 2600, 0, 0, Cause::kGpu},        {50, 52, 25, 6, 8, 24, 3, 0, 1200, 0, 0, Cause::kGpuClock},
      {60, 62, 25, 9, 24, 8, 1, 0, 2600, 0, 0, Cause::kRenderer},   {70, 72, 25, 24, 9, 8, 1, 0, 2600, 0, 0, Cause::kGame},
      {80, 81, 100, 6, 8, 8, 1, 80, 2600, 0, 0, Cause::kShaders},   {90, 92, 25, 6, 8, 8, 1, 0, 2600, 0, 90, Cause::kDisk},
      {100, 102, 25, 6, 8, 8, 1, 0, 2600, 30, 0, Cause::kCores},    {110, 112, 25, 6, 8, 8, 17, 0, 2600, 0, 0, Cause::kGpuWait},
      {120, 122, 25, 6, 8, 8, 1, 0, 2600, 0, 0, Cause::kUnknown},
      {126, 128, 23.3f, 6, 8, 8, 1, 0, 2600, 0, 0, Cause::kPacing}};
  int second = 0;
  while (t < 230) {
    const double pace = 1000.0 / 60;
    Stretch now{0, 0, float(pace), 6, 8, 8, 4, 0, 2600, 0, 0, Cause::kUnknown};
    for (const auto& x : stretches) if (t >= x.from && t < x.to) now = x;
    if (now.cause == Cause::kPacing && (s.frames.size() & 1)) now.ms = 10;
    t += now.ms / 1000;
    const int16_t segment = t < 10 ? 0 : t < 130 ? 1 : t < 140 ? 0 : 2;
    s.frames.push_back({t, now.ms, now.game, 1, 2, 100, segment, 60});
    s.drawn.push_back({t - .001, now.renderer, now.renderer, now.wait, now.gpu, now.shader, 2000, 0, 5, 100, 900});
    if (t >= second + 1) {
      ++second;
      const auto at = [&](double v) { for (const auto& x : stretches) if (v > x.from && v <= x.to + .01) return x; return Stretch{0, 0, 0, 0, 0, 0, 0, 0, 2600, 0, 0, Cause::kUnknown}; };
      const auto x = at(second);
      s.system.push_back({t, segment, 150, 30, x.cores, 3500, 90, x.mhz, 15, 20, 70, 65, 900, 0, x.faults, 0, .5f});
      s.threads.push_back({t, "Renderer", 60, 1}); s.threads.push_back({t, "Game", 40, -1});
    }
  }
  const Result r = Analyze(s);
  Check(r.tracks.size() == 2, "two tracks");
  Check(r.drops.size() == std::size(stretches), "a drop for each stretch: " + std::to_string(r.drops.size()));
  for (const auto& x : stretches) {
    const Drop* found = nullptr;
    for (const auto& d : r.drops) if (std::abs(d.from - x.from) < .3) found = &d;
    Check(found && found->cause == x.cause, std::string("at ") + std::to_string(int(x.from)) + " s: " + Name(x.cause) + (found ? std::string(", told ") + Name(found->cause) : ", none"));
  }
  if (r.tracks.size() == 2) {
    Check(r.tracks[0].limit == Cause::kShaders, "what took the most time from the first track");
    Check(!r.tracks[0].holds && r.tracks[1].holds, "only the second track keeps the pace");
    Check(std::abs(r.tracks[1].fps - 60) < .1 && std::abs(r.tracks[1].low1 - 60) < .1 && r.tracks[1].late == 0, "60 FPS, nothing late");
    Check(std::abs(r.tracks[0].least - 10) < 1.5, "slowest second near 10 FPS: " + std::to_string(r.tracks[0].least));
    Check(r.tracks[0].threads.size() == 2 && std::abs(r.tracks[0].threads[0].pct - 60) < .1 && r.tracks[0].threads[0].name == "Renderer", "threads of a track");
  }
  Session none;
  none.language = "en";
  Check(Analyze(none).tracks.empty() && Report(none, Analyze(none)).size() > 50, "an empty session");
  Session limited = s;
  for (auto& f : limited.frames) f.limit = 30, f.ms = 1000.f / 30;
  double at = 0;
  for (auto& f : limited.frames) f.t = at += f.ms / 1000;
  Check(Analyze(limited).drops.empty(), "30 FPS chosen by the player is not a drop");
  const fs::path folder = arg[1];
  fs::create_directories(folder);
  const std::string report = Report(s, r);
  std::ofstream(folder / "report.json", std::ios::binary) << report;
  std::ofstream(folder / "relatorio.html", std::ios::binary) << Page(report);
  Check(Zip(folder / "a.zip", folder, {"report.json", "missing.txt", "relatorio.html"}, [](const std::string&, std::string&) {}), "a ZIP");
  return wrong != 0;
}
