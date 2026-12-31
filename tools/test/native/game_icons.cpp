#include "ht_game_icons.h"
#include <cstdio>
#include <map>

// game_icons <font> <new folder>: draws the icons of every family and checks when they are drawn again.
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
namespace fs = std::filesystem;
using namespace ht;

int main(int argc, char** argv) {
  CHECK(argc == 3);
  const fs::path font = argv[1], root = argv[2];
  std::map<std::string, std::string> keys = {
      {"keybind_a", "Space"}, {"keybind_b", "Backspace"}, {"keybind_x", "X"}, {"keybind_y", "Y"}, {"keybind_start", "Return"},
      {"keybind_back", "Tab"}, {"keybind_right_trigger", "E"}, {"keybind_left_trigger", "Q"}, {"keybind_right_shoulder", "R"},
      {"keybind_left_shoulder", "F"}, {"keybind_lstick_up", "W,Up"}, {"keybind_lstick_down", "S,Down"},
      {"keybind_lstick_left", "A,Left"}, {"keybind_lstick_right", "D,Right"}};
  const auto setting = [&](const char* name) { return keys[name]; };
  const auto files = [](const fs::path& folder) { return std::distance(fs::directory_iterator(folder), fs::directory_iterator()); };
  CHECK(game_icons::KeyOf("W, Up", true) == "Up" && game_icons::KeyOf("W,Up") == "W" && game_icons::KeyOf("Shift+Q") == "Q" && game_icons::KeyOf("").empty());
  ImGuiContext* before = ImGui::CreateContext();  // the game's own: it must come back
  ImGui::SetCurrentContext(before);
  CHECK(game_icons::Prepare(buttons::kXbox, setting, font, root / "xbox").empty() && !fs::exists(root / "xbox"));
  for (const auto& [kind, name] : {std::pair{buttons::kKeyboard, "keyboard"}, {buttons::kPlayStation, "playstation"}, {buttons::kNintendo, "nintendo"}}) {
    CHECK(game_icons::Prepare(kind, setting, font, root / name) == root / name);
    CHECK(files(root / name) == (kind == buttons::kKeyboard ? 13 : 11));
    CHECK(ImGui::GetCurrentContext() == before);
  }
  const fs::path one = root / "keyboard" / "b409a427f020d998_32x32_argb.dds";
  const auto drawn = fs::last_write_time(one);
  game_icons::Prepare(buttons::kKeyboard, setting, font, root / "keyboard");
  CHECK(fs::last_write_time(one) == drawn);  // nothing changed
  keys["keybind_a"] = "Shift+J,Space";
  game_icons::Prepare(buttons::kKeyboard, setting, font, root / "keyboard");
  CHECK(fs::last_write_time(one) != drawn);  // another key
  fs::copy(root / "keyboard", root / "changed");
  game_icons::Prepare(buttons::kNintendo, setting, font, root / "changed");
  CHECK(files(root / "changed") == 11);  // the cross is the game's again
  fs::remove(root / "changed" / one.filename());
  game_icons::Prepare(buttons::kNintendo, setting, font, root / "changed");
  CHECK(files(root / "changed") == 11);  // a lost file comes back
  bool refused = false;
  try { game_icons::Prepare(buttons::kNintendo, setting, root / "no font", root / "none"); } catch (const std::exception&) { refused = true; }
  CHECK(refused && ImGui::GetCurrentContext() == before);
  std::puts("ok");
}
