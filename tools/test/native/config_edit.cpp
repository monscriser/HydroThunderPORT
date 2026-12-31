#include "ht_config_edit.h"
#include "ht_instance.h"
#include "ht_shader_cache.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// config_edit <new folder>. Starts copies of itself: several writers on one file, and a second game over the same saves.
namespace fs = std::filesystem;
using namespace ht;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

static void Write(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
  out.close();
  CHECK(out);
}

int main(int argc, char** argv) {
  if (argc < 2) return 100;
  const fs::path root = argv[1], file = root / "settings" / "hydrothunder.toml";
  const std::string mode = argc > 2 ? argv[2] : "";
  if (mode == "write") {  // one writer: 60 commits of its own key, each one also counts in "last"
    for (int i = 1; i <= 60; ++i) {
      ConfigEdit edit(file);
      edit.Set("writer_" + std::string(argv[3]), std::to_string(i));
      edit.Set("last", "\"" + std::string(argv[3]) + "\"");
      edit.Commit();
    }
    return 0;
  }
  if (mode == "second") return int(instance::Acquire(root / "user_data", std::chrono::milliseconds(300)));
  if (mode == "hold") {  // a game that dies without cleaning up
    if (instance::Acquire(root / "user_data") != instance::State::Free) return 50;
    Write(root / "held", "1");
    std::this_thread::sleep_for(std::chrono::seconds(2));
    std::_Exit(7);
  }
  CHECK(fs::create_directory(root));
  const std::string before =
      "# the player's note\r\nfps_limit = 60 # comment\r\nvideo_mode_refresh_rate = 60.0\r\nname = \"a # b\"\r\n\r\n"
      "#hidden = 1\r\nht_hd_textures = true\r\n[Log]\r\nfps_limit = 5\r\n";
  Write(file, before);
  auto known = config::Read(file);
  CHECK(known.size() == 4 && known["fps_limit"] == "60" && config::Unquoted(known["name"]) == "a # b");
  // Nothing really changed: not one byte changes, whatever the spelling of the number.
  {
    ConfigEdit edit(file);
    edit.SetDefault("fps_limit", "30");
    edit.Set("video_mode_refresh_rate", "60.000000");
    edit.Commit();
    CHECK(config::ReadText(file) == before);
  }
  // RecompLauncher wrote the file first: the package's other options are added, the chosen one stays.
  {
    const fs::path packaged = root / "packaged.toml", fresh = root / "settings" / "fresh.toml", chosen = root / "settings" / "chosen.toml";
    Write(packaged, "fps_limit = 60\nkeybind_a = \"Space\" # jump\n");
    Write(chosen, "fps_limit = 30\n");
    SeedSettings(fresh, packaged);
    CHECK(config::ReadText(fresh) == config::ReadText(packaged));
    SeedSettings(chosen, packaged);
    CHECK(config::ReadText(chosen) == "fps_limit = 30\n");
#ifdef _WIN32
    _putenv_s("RECOMPLAUNCHER_DATA", root.string().c_str());
#else
    setenv("RECOMPLAUNCHER_DATA", root.c_str(), 1);
#endif
    SeedSettings(chosen, packaged);
    auto both = config::Read(chosen);
    CHECK(both.size() == 2 && both["fps_limit"] == "30" && both["keybind_a"] == "\"Space\"");
#ifdef _WIN32
    _putenv_s("RECOMPLAUNCHER_DATA", "");
#else
    unsetenv("RECOMPLAUNCHER_DATA");
#endif
  }
  // The panel turns HD textures off; the launcher, which still shows them on, then saves another option.
  {
    ConfigEdit panel(file);
    panel.Set("ht_hd_textures", "false");
    panel.Commit();
    ConfigEdit launcher(file);
    launcher.SetDefault("ht_hd_textures", "true");
    launcher.Set("fps_limit", "120");
    launcher.SetDefault("ht_new", "3");
    const auto after = launcher.Commit();
    CHECK(after.at("ht_hd_textures") == "false" && after.at("fps_limit") == "120" && after.at("ht_new") == "3");
    const auto text = config::ReadText(file);
    CHECK(text.find("[Log]\r\nfps_limit = 5\r\n") != std::string::npos && text.find("# the player's note\r\n") != std::string::npos);
  }
  // Both changed the same option: the last one to save wins.
  {
    ConfigEdit launcher(file);
    launcher.Set("fps_limit", "90");
    CHECK(launcher.Commit().at("fps_limit") == "90");
  }
  const auto self = [&](const std::string& rest) {
    std::string command = "\"" + fs::absolute(argv[0]).string() + "\" \"" + root.string() + "\" " + rest;
#ifdef _WIN32
    return std::system(("\"" + command + "\"").c_str());
#else
    const int status = std::system(command.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
  };
  std::vector<std::thread> writers;
  std::atomic<int> failures{0}, reads{0};
  std::atomic<bool> writing{true};
  for (int i = 0; i < 4; ++i) writers.emplace_back([&, i] { if (self("write " + std::to_string(i))) ++failures; });
  std::thread reader([&] {
    while (writing) {
      const auto values = config::Read(file);  // never half a file
      CHECK(values.at("name") == "\"a # b\"" && values.at("ht_new") == "3");
      ++reads;
    }
  });
  for (auto& writer : writers) writer.join();
  writing = false;
  reader.join();
  const auto all = config::Read(file);
  CHECK(failures == 0);
  for (int i = 0; i < 4; ++i) CHECK(all.at("writer_" + std::to_string(i)) == "60");
  std::printf("4 writers x 60 commits, %d whole reads\n", reads.load());

  CHECK(!instance::Running(root / "user_data"));
  std::thread holder([&] { if (self("hold") != 7) ++failures; });
  CHECK(config::Retry([&] { return fs::exists(root / "held"); }, std::chrono::seconds(10)));
  CHECK(instance::Running(root / "user_data"));
  CHECK(self("second") == int(instance::State::Taken));
  CHECK(instance::Try(root / "other_user_data", true) == instance::State::Free);
  holder.join();
  CHECK(failures == 0 && !instance::Running(root / "user_data") && self("second") == int(instance::State::Free));

  const auto cache = root / "cache-native", native = root / "shader_cache-native";
  for (const char* name : {"5841096A.vkcache", "5841096A.pipelines", "mine.txt"}) Write(native / "native_x_renderer" / name, "x");
  Write(cache / "5841096A.vkcache", "x");
  CHECK(ClearShaderCache(native) == 1 && fs::exists(native / "native_x_renderer/5841096A.pipelines"));
  bool refused = false;
  try { ClearShaderCache(cache); } catch (const std::exception&) { refused = true; }
  CHECK(refused && fs::exists(cache / "5841096A.vkcache"));
  std::puts("ok");
}
