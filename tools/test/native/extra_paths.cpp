#include "ht_extra_paths.h"
#include "ht_save_backup.h"
#include <cassert>
#include <iostream>

// Run only inside a new scratch directory. No real game or profile required.
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  namespace fs = std::filesystem;
  using namespace ht::extras;
  if (argc != 2) return 1;
  const auto tmp = fs::absolute(argv[1]);
  if (!fs::create_directory(tmp)) return 2;
  const auto config = tmp / "config";
#ifdef _WIN32
  if (_wputenv_s(L"HT_SETTINGS_ROOT", config.c_str())) return 3;
#else
  if (setenv("HT_SETTINGS_ROOT", config.c_str(), 1)) return 3;
#endif
  if (ht::SettingsDirectory() != config) return 4;
  auto put = [](const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path);
    out << "test";
    out.close();
    if (!out) throw std::runtime_error("fixture");
  };
  const auto library = tmp / "library";
  const auto game = library / "game_data";
  const auto direct = tmp / "direct";
  const auto program = tmp / "bin";
  const auto disc = tmp / u8"Mídia do jogo" / "Hydro.ISO";
  for (const auto& folder : {direct, game}) {
    put(folder / "default.xex");
    put(folder / "Base.apf");
  }
  put(disc);
  assert(GameFolder(library) == game);
  assert(GameFolder(direct) == direct);
  put(program / "hd_textures" / "old.dds");
  fs::create_directory(game / "hd_textures");
  assert(HdFolder(library, program) == program / "hd_textures");
  put(game / "hd_textures" / "game.dds");
  assert(HdFolder(library, program) == game / "hd_textures");
  put(config / "save_backups" / "old.dat");
  put(library / "save_backups" / "old.dat");
  assert(LegacyBackups(library, config).size() == 2);
  assert(LegacyBackups(library, library).size() == 1);
  const auto relative = fs::path("0000000000000001/5841096A/00000001/ht2save.dat/ht2save.dat");
  put(library / "user_data" / relative);
  auto check_backup = [&](const fs::path& folder) {
    const auto target = PrepareBackupFolder(library);
    assert(target == folder / "save_backups");
    const auto exported = ht::saves::Export(library, target);
    assert(fs::file_size(exported / "user_data" / relative) == 4);
    assert(fs::file_size(library / "user_data" / relative) == 4);
  };
  check_backup(game);
  RememberSource(library, disc);
  RememberSource(library, {});
  assert(GameFolder(library) == disc.parent_path());
  assert(GameFolder(direct) == direct);
  put(disc.parent_path() / "hd_textures" / "iso.dds");
  assert(HdFolder(library, program) == disc.parent_path() / "hd_textures");
  check_backup(disc.parent_path());
  RememberSource(library, game / "default.xex");
  assert(GameFolder(library) == game);
  assert(fs::file_size(disc) == 4 && fs::file_size(game / "default.xex") == 4);
#ifndef _WIN32
  if (std::getenv("HT_CHECK_READONLY")) {
    fs::permissions(direct, fs::perms::owner_read | fs::perms::owner_exec);
    bool blocked = false;
    try { PrepareBackupFolder(direct); } catch (const std::runtime_error&) { blocked = true; }
    fs::permissions(direct, fs::perms::owner_all);
    assert(blocked && !fs::exists(direct / "save_backups"));
  }
#endif
  put(direct / "save_backups");
  bool refused = false;
  try { PrepareBackupFolder(direct); } catch (const std::runtime_error&) { refused = true; }
  assert(refused && fs::file_size(direct / "save_backups") == 4);
  std::cout << "Game folder, ISO path, HD fallback, isolated save and conflict OK\n";
}
