// Automatic copies of the saves: only whole saves, only when they changed, ten at most, manual copies untouched.
// Usage: auto_backup <new folder> <a real ht2save.dat, only read>
#undef NDEBUG
#include "ht_auto_backup.h"
#include <cassert>
#include <iostream>
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  namespace fs = std::filesystem;
  using namespace ht;
  using autosave::Result;
  if (argc != 3) return 2;
  const auto root = fs::absolute(argv[1]);
  if (!fs::create_directory(root)) return 3;
  const auto settings = root / "settings";
#ifdef _WIN32
  _wputenv_s(L"HT_SETTINGS_ROOT", settings.c_str());
#else
  setenv("HT_SETTINGS_ROOT", settings.c_str(), 1);
#endif
  std::ofstream(root / "Base.apf") << "stub";
  std::ofstream(root / "default.xex") << "stub";
  assert(autosave::Make(root) == Result::kNoSave);
  const auto save = saveedit::SaveFile(UserDataRoot(root), 0);
  fs::create_directories(save.parent_path());
  fs::copy_file(argv[2], save);
  const auto manual = saves::Export(root, extras::PrepareBackupFolder(root));
  assert(autosave::Make(root) == Result::kCopied && autosave::Make(root) == Result::kUnchanged);
  for (int i = 1; i <= 12; ++i) {
    saveedit::SetCredits(root, 0, 1000 * i);
    assert(autosave::Make(root) == Result::kCopied);
  }
  auto copies = autosave::List(root);
  assert(copies.size() == autosave::kKeep && autosave::SameSaves(UserDataRoot(root), copies[0]));
  assert(fs::exists(manual / "Hydro-Thunder-backup.txt"));
  // Every credit edit also left a copy of its own, outside the automatic folder.
  size_t others = 0;
  for (const auto& entry : fs::directory_iterator(extras::BackupFolder(root)))
    if (entry.path().filename() != "automatic") ++others;
  assert(others == 13);
  // A damaged save is neither copied nor restored.
  const auto flip = [](const fs::path& file) {
    std::fstream io(file, std::ios::in | std::ios::out | std::ios::binary);
    io.seekg(600);
    const char c = char(io.get() ^ 1);
    io.seekp(600);
    io.put(c);
  };
  const auto before = saveedit::ReadFile(save);
  flip(save);
  assert(autosave::Make(root) == Result::kDamagedSave && autosave::List(root) == copies);
  flip(save);
  assert(saveedit::ReadFile(save) == before);
  flip(autosave::Saves(copies[3] / "user_data")[0]);
  const auto check = [](const fs::path& copy) {
    try { autosave::Check(autosave::Saves(copy / "user_data")); return true; } catch (const std::exception&) { return false; }
  };
  assert(!check(copies[3]) && check(copies[5]));
  saves::Import(root, copies[5]);
  assert(saveedit::Load(UserDataRoot(root), 0).total == 7000);
  std::cout << "automatic copies ok\n";
}
