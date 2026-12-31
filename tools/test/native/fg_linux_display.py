"""Compile the Linux display query from the experimental diff against two simulated SDL windows."""
import subprocess
import sys
from pathlib import Path

patch = Path(__file__).resolve().parents[2] / "wsl/native/experiments/fg-linux-display.diff"
added = "\n".join(s[1:] for s in patch.read_text().splitlines() if s.startswith("+"))
query = added[added.index("  if (!surface_"):added.index("  return hz;") + len("  return hz;")]
source = r"""
#include <cstdint>
#include <cassert>
namespace rex::ui {
struct Surface {
  enum Type { kTypeIndex_WaylandSurface, kTypeIndex_XcbWindow };
  Type type;
  Type GetType() const { return type; }
};
struct WaylandSurface : Surface { void* surface() const { return (void*)this; } };
struct XcbWindowSurface : Surface { unsigned window() const { return 42; } };
}
using namespace rex::ui;
using SDL_DisplayID = unsigned;
using SDL_PropertiesID = unsigned;
using SDL_Window = unsigned;
struct SDL_DisplayMode { float refresh_rate; };
SDL_Window first = 1, second = 2;
SDL_Window* list[] = {&first, &second};
SDL_DisplayMode modes[] = {{0}, {75}, {59.94f}};
bool main_thread = true;
int freed = 0;
WaylandSurface wl{{Surface::kTypeIndex_WaylandSurface}};
XcbWindowSurface xcb{{Surface::kTypeIndex_XcbWindow}};
constexpr int SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER = 1;
constexpr int SDL_PROP_WINDOW_X11_WINDOW_NUMBER = 2;
bool SDL_IsMainThread() { return main_thread; }
SDL_Window** SDL_GetWindows(int* count) { *count = 2; return list; }
unsigned SDL_GetWindowProperties(SDL_Window* w) { return *w; }
void* SDL_GetPointerProperty(unsigned id, int, void*) { return id == 1 ? &wl : nullptr; }
int SDL_GetNumberProperty(unsigned id, int, int) { return id == 2 ? 42 : 13; }
unsigned SDL_GetDisplayForWindow(SDL_Window* w) { return *w; }
SDL_DisplayMode* SDL_GetCurrentDisplayMode(unsigned d) { return &modes[d]; }
void SDL_free(void* p) { assert(p == list); ++freed; }
uint32_t rate(const Surface* surface_) {
QUERY
}
int main() {
  assert(rate(nullptr) == 0);
  main_thread = false;
  assert(rate(&wl) == 0);
  main_thread = true;
  assert(rate(&wl) == 75);
  assert(rate(&xcb) == 60);
  modes[2].refresh_rate = 119.88f;
  assert(rate(&xcb) == 120);
  modes[2].refresh_rate = 0;
  assert(rate(&xcb) == 0);
  second = 1;
  assert(rate(&xcb) == 0);
  assert(freed == 5);
}
"""
binary = Path(sys.argv[1]).resolve()
if binary.exists():
    raise FileExistsError(binary)
subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", binary],
               input=source.replace("QUERY", query), text=True, check=True)
subprocess.run([binary], check=True)
print("Linux display lookup passed (simulated SDL)")
