#include "ht_save_backup.h"
#include <cassert>
#include <iostream>
#ifdef HT_TEST_REX
#include <rex/system/achievement_manager.h>
#endif

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  namespace fs = std::filesystem;
  if (argc != 2) return 2;
  const auto root = fs::absolute(argv[1]);
  if (!fs::create_directory(root)) return 3;
  const auto settings = root / "settings";
#ifdef _WIN32
  if (_wputenv_s(L"HT_SETTINGS_ROOT", settings.c_str())) return 4;
#else
  if (setenv("HT_SETTINGS_ROOT", settings.c_str(), 1)) return 4;
#endif
  if (ht::SettingsDirectory() != settings) return 5;
  const auto user = root / u8"Dados do usuário";
  fs::create_directory(settings);
  std::ofstream(settings / "user-data-location.txt", std::ios::binary)
      << "HTH-USERDATA-1\n" << std::quoted(ht::extras::Utf8(user));
  assert(ht::UserDataRoot(root) == user);
  std::ofstream(root / "Base.apf") << "stub";
  std::ofstream(root / "default.xex") << "stub";
  auto save = user / "0000000000000001/5841096A/00000001/ht2save.dat/ht2save.dat";
  fs::create_directories(save.parent_path());
  std::ofstream(save) << "before";
  auto old = ht::saves::Export(root, root / "manual");
  assert(!fs::exists(old / "achievements"));
  auto ledger = user / "achievements/5841096A.toml";
  fs::create_directories(ledger.parent_path());
  std::ofstream(ledger.parent_path() / "00000001.toml") << "unrelated";
#ifdef HT_TEST_REX
  using namespace rex::system;
  AchievementInfo item{};
  item.id = 1;
  item.label = "Fixture";
  AchievementManager first;
  first.RegisterAchievement(item);
  first.SetUnlockSavePath(ledger);
  int notices = 0;
  auto listener = first.RegisterNotificationCallback([&](const AchievementEvent&) { ++notices; });
  assert(first.UnlockAchievement(1, AchievementNotification::kShow) == AchievementUnlockResult::kUnlocked);
  assert(first.UnlockAchievement(1, AchievementNotification::kShow) == AchievementUnlockResult::kAlreadyUnlocked);
  assert(notices == 1);
  first.UnregisterCallback(listener);
#else
  std::ofstream(ledger) << "[unlocked.1]\nfiletime = 1234\n";
#endif
  auto snapshot = ht::saves::Export(root, root / "manual");
  auto archive = snapshot / "achievements/5841096A.toml";
  auto read = [](const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    assert(in);
    return std::string(std::istreambuf_iterator<char>(in), {});
  };
  assert(read(archive) == read(ledger));
  assert(!fs::exists(snapshot / "achievements/00000001.toml"));
#ifdef HT_TEST_REX
  AchievementManager second;
  second.RegisterAchievement(item);
  second.SetUnlockSavePath(archive);
  second.LoadUnlockState();
  assert(second.GetUnlockTime(1) && second.GetUnlockTime(1) == first.GetUnlockTime(1));
  assert(second.UnlockAchievement(1) == AchievementUnlockResult::kAlreadyUnlocked);
  std::cout << "SDK notification, duplicate and timestamp OK\n";
#endif
  std::ofstream(ledger, std::ios::app) << "\n[unlocked.2]\nfiletime = 5678\n";
  auto newer = read(ledger);
  for (const auto& backup : {old, snapshot}) {
    std::ofstream(save) << "after";
    ht::saves::Import(root, backup);
    assert(read(save) == "before" && read(ledger) == newer);
  }
  std::cout << "Achievement archive, custom location and independent restore OK\n";
}
