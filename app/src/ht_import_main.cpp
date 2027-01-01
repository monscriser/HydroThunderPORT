#include "ht_setup.h"
#include "ht_extra_paths.h"
#include "ht_content_install.h"
#include "ht_library_paths.h"
#include "ht_dlss_fetch.h"
#include "ht_hd_pack.h"
#include "ht_error_text.h"
#include "ht_prepare_steps.h"
#include "ht_dlc.h"
#include "ht_save_backup.h"
#include <rex/filesystem.h>
#include <rex/filesystem/devices/stfs_container_device.h>
#include <rex/logging.h>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif
// Modes:
//   ht-import package destination               extract one package
//   ht-import root game dlc update              legacy: four positional paths ("" = skip)
//   ht-import [--library=DIR] [--game=PATH] [--update=PATH] [--dlc=PATH]
//                                               named options, RecompLauncher "prepare" output
// Named mode checks every input before importing anything, prints "progress N text" lines and
// "wrong-input <id> <reason>" for a file the player must pick again, in English. The game and its update are prepared
// beside the library and put in place whole; run again with the same files, it says so and changes nothing. --prepare
// is accepted and means the same: it is how the AppRun of the AppImage tells this step from the game.
// The lock, the swap and the list of used files come from the RecompLauncher work of Xarishark (pull request 9).
namespace {
namespace fs = std::filesystem;
constexpr uint32_t kTitleId = 0x5841096A;

// The command line as UTF-8. main()'s argv is ANSI on Windows and loses characters outside the code page.
std::vector<std::string> Arguments(int argc, char** argv) {
#if defined(_WIN32)
  int count = 0;
  if (LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
    std::vector<std::string> out;
    for (int i = 0; i < count; ++i) {
      const int size = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, nullptr, 0, nullptr, nullptr);
      std::string text(size > 1 ? size - 1 : 0, '\0');
      if (size > 1) WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text.data(), size, nullptr, nullptr);
      out.push_back(std::move(text));
    }
    LocalFree(wide);
    return out;
  }
#endif
  return std::vector<std::string>(argv, argv + argc);
}
fs::path ToPath(const std::string& text) { return text.empty() ? fs::path{} : fs::u8path(text); }

// Same choice as the game itself (HtBaseApp::OnConfigurePaths), so both use one library.
fs::path DefaultLibrary() {
  const auto executable = rex::filesystem::GetExecutableFolder();
  auto root = ht::LibraryRoot(executable);
  if (root == executable && !ht::ReadyForLaunch(root)) root = ht::SettingsDirectory() / "library";
  return root;
}
double ProgressOf(const std::string& message) {
  if (message.rfind("1/3", 0) == 0) return 0.10;
  if (message.rfind("2/3", 0) == 0) return 0.35;
  if (message.rfind("3/3", 0) == 0) return 0.55;
  if (message.rfind("Preparando", 0) == 0) return 0.75;
  return 1.0;
}

// The HD texture pack, the same way the launcher brings it (ht_hd_pack.h), into hd_textures beside the game. A download cut
// short goes on from there the next time. The game is ready before it starts, and stays ready when it fails.
bool FetchHd(const fs::path& root) {
  using Phase = ht::hd::Pack::Phase;
  const auto folder = ht::extras::HdFolder(root, rex::filesystem::GetExecutableFolder());
  ht::hd::Pack pack;
  pack.Open(folder, folder);
  if (pack.Now().installed && !pack.Now().partial) return true;
  pack.Download();
  for (std::string last;;) {
    const bool busy = pack.Busy();
    const auto view = pack.Now();
    if (view.phase == Phase::kError) { std::printf("%s\n", view.error.c_str()); return false; }
    if (!busy) return view.phase == Phase::kDone;
    char line[160];
    std::snprintf(line, sizeof line, view.phase == Phase::kInstalling || !view.parts ? "progress %.2f HD textures" : "progress %.2f HD textures, part %zu of %zu",
                  0.02 + 0.97 * view.progress, view.part + 1, view.parts);
    if (last != line) { std::printf("%s\n", line); std::fflush(stdout); last = line; }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
}

int RunNamed(const std::vector<std::string>& args) {
  std::string library, game, update, dlc;
  bool fetch_dlss = false, accept_nvidia = false, fetch_hd = false;
  for (size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--prepare") continue;
    if (args[i] == "--fetch-ngx-sdk") { fetch_dlss = true; continue; }
    if (args[i] == "--accept-nvidia-license") { accept_nvidia = true; continue; }
    if (args[i] == "--fetch-hd-textures") { fetch_hd = true; continue; }
    const auto at = args[i].find('=');
    const auto name = args[i].substr(0, at);
    const auto value = at == std::string::npos ? std::string{} : args[i].substr(at + 1);
    if (at == std::string::npos) { std::printf("Option needs a value: %s (use %s=PATH)\n", name.c_str(), name.c_str()); return 2; }
    if (name == "--library") library = value;
    else if (name == "--game") game = value;
    else if (name == "--update") update = value;
    else if (name == "--dlc") dlc = value;
    else { std::printf("Unknown option: %s\n", name.c_str()); return 2; }
  }
  if (fetch_dlss && !accept_nvidia) {
    std::printf("NVIDIA DLSS requires accepting the NVIDIA RTX SDKs license (--accept-nvidia-license).\n");
    return 1;
  }
  const auto root = library.empty() ? DefaultLibrary() : ToPath(library);
  fs::create_directories(root);
  const ht::prepare::Lock lock(root / "prepare.lock");
  if (!lock) {
    std::printf("Another setup of Hydro Thunder Hurricane is running. Wait for it to finish, then try again.\n");
    return 1;
  }
  const auto stage = root / "prepare.partial", list = root / "hydrothunder-prepared.txt";
  std::error_code ignored;
  fs::remove_all(stage, ignored);
  for (const char* folder : ht::prepare::kFolders) ht::prepare::Recover(root / folder);
  auto used = ht::prepare::ReadList(list);
  const auto fresh = [&](const char* id, const std::string& path) { return !path.empty() && used[id] != ht::prepare::Identity(ToPath(path)); };
  const bool ready = ht::ReadyForLaunch(root);
  const bool new_game = !game.empty() && (!ready || fresh("game", game));
  const bool new_update = !update.empty() && (!ready || fresh("update", update));
  const bool new_dlc = !dlc.empty() && (fresh("dlc", dlc) || !ht::dlc::Installed(ht::UserDataRoot(root)));
  const bool need_dlss = fetch_dlss && !ht::dlss::Installed(rex::filesystem::GetExecutableFolder());
  if (ready && !new_game && !new_update && !new_dlc && !need_dlss) {
    if (!fs::exists(list)) ht::prepare::WriteList(list, used);
    if (fetch_hd && !FetchHd(root)) return 1;
    std::printf("progress 1 Already built\n");
    return 0;
  }
  auto run_dlss = [&]() -> bool {
    if (!fetch_dlss) return true;
    try {
      ht::dlss::Download(ht::dlss::InstallDir(), [](double frac, const std::string& label) {
        std::printf("progress %.2f %s\n", 0.80 + frac * 0.18, label.c_str());
        std::fflush(stdout);
      });
      return true;
    } catch (const std::exception& error) {
      std::printf("%s\n", error.what());
      return false;
    }
  };
  if (ready && !new_game && !new_update && !new_dlc && need_dlss) {
    if (!run_dlss()) return 1;
    if (!fs::exists(list)) ht::prepare::WriteList(list, used);
    if (fetch_hd && !FetchHd(root)) return 1;
    std::printf("progress 1 Ready to play\n");
    return 0;
  }
  // Check everything first: nothing is copied unless all inputs are acceptable.
  int bad = 0;
  auto reject = [&](const char* id, const std::string& reason) { std::printf("wrong-input %s %s\n", id, reason.c_str()); ++bad; };
  for (const auto& [id, path] : {std::pair{"game", game}, std::pair{"update", update}, std::pair{"dlc", dlc}})
    if (!path.empty() && ht::saves::Within(ToPath(path), root)) reject(id, "Pick your own copy, not a file inside the game's folder.");
  if (bad) return 1;
  if (!game.empty()) if (auto why = ht::CheckSource(ht::kSourceGame, ToPath(game)); !why.empty()) reject("game", why);
  if (!update.empty()) if (auto why = ht::CheckSource(ht::kSourceUpdate, ToPath(update)); !why.empty()) reject("update", why);
  if (!dlc.empty()) if (auto why = ht::CheckSource(ht::kSourceDlc, ToPath(dlc)); !why.empty()) reject("dlc", why);
  if (!ht::ReadyForLaunch(root) || !update.empty()) {
    std::error_code ec;
    if (game.empty() && !fs::exists(root / "imports" / "jogo" / "default-original.xex", ec)) reject("game", "Choose your base game.");
    if (update.empty() && !fs::exists(root / "imports" / "update" / "default.xexp", ec)) reject("update", "Choose the title update 0.0.2.1.");
  }
  if (bad) return 1;
  const auto say = [](std::string message) {
    if (ProgressOf(message) >= 1.0) return;  // the last one is said below, when it is true
    const char* text = ht::FindMessage(message, 1);
    std::printf("progress %.2f %s\n", ProgressOf(message), text ? text : message.c_str());
    std::fflush(stdout);
  };
  struct Clean {
    fs::path path;
    ~Clean() { std::error_code ec; fs::remove_all(path, ec); }
  } clean{stage};
  try {
    fs::remove(list);  // from here to the end this is not a finished setup
    if (new_game) {
      const auto kept = root / "imports" / "update" / "default.xexp";
      if (update.empty() && fs::exists(kept)) {
        fs::create_directories(stage / "imports" / "update");
        fs::copy_file(kept, stage / "imports" / "update" / "default.xexp");
      }
      ht::PrepareContent(stage, {ToPath(game), {}, ToPath(update)}, say);
      for (const char* folder : ht::prepare::kFolders) ht::prepare::SwapIn(stage / folder, root / folder);
      used["game"] = ht::prepare::Identity(ToPath(game));
    } else if (new_update) {
      ht::PrepareContent(root, {fs::path{}, fs::path{}, ToPath(update)}, say);
    }
    if (!update.empty()) used["update"] = ht::prepare::Identity(ToPath(update));
    if (new_dlc) {
      ht::PrepareContent(root, {fs::path{}, ToPath(dlc), fs::path{}}, say);
      used["dlc"] = ht::prepare::Identity(ToPath(dlc));
    }
    if (fetch_dlss && !run_dlss()) return 1;
    ht::prepare::WriteList(list, used);
    if (fetch_hd && !FetchHd(root)) return 1;
    std::printf("progress 1 Ready to play\n");
    return 0;
  } catch (const std::exception& error) {
    const std::string key = error.what(), text = ht::ErrorText(key, 1);
    if (key.find("update") != std::string::npos) std::printf("wrong-input update %s\n", text.c_str());
    else std::printf("%s\n", text.c_str());  // last line: the reason the player reads
    return 1;
  }
}
}  // namespace

int main(int argc, char** argv) {
  rex::InitLoggingEarly();
  const auto args = Arguments(argc, argv);
  if (args.size() >= 2 && args[1].rfind("--", 0) == 0) return RunNamed(args);
  if (args.size() == 5) {
    try {
      ht::PrepareContent(ToPath(args[1]), {ToPath(args[2]), ToPath(args[3]), ToPath(args[4])},
                         [](std::string s) { std::printf("%s\n", s.c_str()); });
      return 0;
    } catch (const std::exception& error) { std::fprintf(stderr, "%s\n", error.what()); return 1; }
  }
  if (args.size() != 3) {
    std::fprintf(stderr, "Usage: ht-import package destination\n"
                         "       ht-import root game dlc update\n"
                         "       ht-import [--library=DIR] [--game=PATH] [--update=PATH] [--dlc=PATH]\n");
    return 2;
  }
  return ht::ExtractPackageTo(ToPath(args[1]), ToPath(args[2])) ? 0 : 1;
}
