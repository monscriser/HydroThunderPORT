// Where what the player downloads stays: beside the game or its ISO, taking along what earlier versions left in other
// places. folders_test <new folder>
#include "ht_mod_place.h"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <unistd.h>
namespace rex { spdlog::logger* GetLoggerRaw(LogCategoryId) { return spdlog::default_logger_raw(); } LogCategoryId RegisterLogCategory(const char*) { return LogCategoryId(0); } }
using namespace ht;
namespace fs = std::filesystem;
static int wrong = 0;
#define CHECK(x) do { if (x) std::cout << "ok " #x "\n"; else { ++wrong; std::cout << "WRONG line " << __LINE__ << ": " #x "\n"; } } while (0)
static void Put(const fs::path& f, const char* text = "x") { fs::create_directories(f.parent_path()); std::ofstream(f) << text; }
static std::string Read(const fs::path& f) { std::ifstream in(f); std::stringstream s; s << in.rdbuf(); return s.str(); }
int main(int, char** argv) {
  const fs::path dir = fs::absolute(argv[1]);
  setenv("HT_SETTINGS_ROOT", (dir / "settings").c_str(), 1);
  unsetenv("APPIMAGE");
  {  // a library: <root>/game_data
    const auto root = dir / "a" / "root", program = dir / "a" / "program" / "data";
    Put(root / "game_data" / "Base.apf"); fs::create_directories(program);
    CHECK(extras::BesideGame(root) == root);
    CHECK(mods::FolderOf(root, program) == root / "MODS" && !fs::exists(root / "MODS"));
    Put(dir / "a" / "program" / "MODS" / "one.zip", "1"); Put(root / "game_data" / "hd_textures" / "x.dds", "2");
    CHECK(mods::FolderOf(root, program) == root / "MODS" && Read(root / "MODS" / "one.zip") == "1" && !fs::exists(dir / "a" / "program" / "MODS"));
    CHECK(extras::HdFolder(root, program) == root / "hd_textures" && Read(root / "hd_textures" / "x.dds") == "2" && !fs::exists(root / "game_data" / "hd_textures"));
    Put(dir / "a" / "program" / "MODS" / "two.zip", "3");  // both have files: the one beside the game, and nothing is lost
    CHECK(mods::FolderOf(root, program) == root / "MODS" && !fs::exists(root / "MODS" / "two.zip") && Read(dir / "a" / "program" / "MODS" / "two.zip") == "3");
  }
  {  // the folder of the game itself
    const auto root = dir / "b" / "HYDRO"; Put(root / "Base.apf");
    CHECK(extras::BesideGame(root) == dir / "b");
  }
  {  // an ISO in another folder
    const auto root = dir / "c" / "root"; Put(root / "game_data" / "Base.apf"); Put(dir / "c" / "isos" / "Hydro.ISO");
    extras::RememberSource(root, dir / "c" / "isos" / "Hydro.ISO");
    CHECK(extras::BesideGame(root) == dir / "c" / "isos");
  }
  {  // AppImage
    const auto root = dir / "d" / "root"; Put(root / "game_data" / "Base.apf"); Put(dir / "d" / "apps" / "MODS" / "one.zip", "4");
    setenv("APPIMAGE", (dir / "d" / "apps" / "H.AppImage").c_str(), 1);
    CHECK(mods::FolderOf(root, dir / "mount") == root / "MODS" && Read(root / "MODS" / "one.zip") == "4");
    unsetenv("APPIMAGE");
  }
  {  // a link is used from where it is; so is what cannot be renamed (another disk: /dev/shm)
    const auto root = dir / "e" / "root"; Put(root / "game_data" / "Base.apf"); Put(dir / "e" / "real" / "x.dds");
    fs::create_directories(root / "game_data"); fs::create_directory_symlink(dir / "e" / "real", root / "game_data" / "hd_textures");
    CHECK(extras::HdFolder(root, dir / "none") == root / "game_data" / "hd_textures" && fs::exists(dir / "e" / "real" / "x.dds"));
    const auto far = fs::path("/dev/shm") / ("folders_test_" + std::to_string(getpid())); Put(far / "MODS" / "one.zip", "5");
    CHECK(mods::FolderOf(root, far) == far / "MODS" && Read(far / "MODS" / "one.zip") == "5" && !extras::HasFiles(root / "MODS"));
    fs::remove_all(far);
  }
  {  // RecompLauncher: the library the game plays from, not the folder of the program
    const auto root = dir / "f" / "data" / "library", program = dir / "f" / "game" / "usr" / "bin";
    Put(root / "game_data" / "Base.apf"); fs::create_directories(program);
    SettledLibrary() = root;
    CHECK(ContentLibrary(program) == LibraryRoot(program));  // without the launcher nothing changes
    setenv("RECOMPLAUNCHER", "1", 1); setenv("RECOMPLAUNCHER_DATA", (dir / "f" / "data").c_str(), 1);
    CHECK(ContentLibrary(program) == root && mods::FolderOf(ContentLibrary(program), program) == root / "MODS");
    Put(dir / "f" / "isos" / "Hydro.ISO"); extras::RememberSource(root, dir / "f" / "isos" / "Hydro.ISO");
    CHECK(extras::BesideGame(root) == root && extras::BackupFolder(root).parent_path() == root / "game_data");
    unsetenv("RECOMPLAUNCHER"); unsetenv("RECOMPLAUNCHER_DATA"); SettledLibrary().clear();
  }
  std::cout << (wrong ? "BAD\n" : "all right\n");
  return wrong != 0;
}
