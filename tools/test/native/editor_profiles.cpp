#include "ht_save_editor.h"
#include <cassert>
#include <iostream>

using namespace ht::saveedit;

static std::vector<uint8_t> SimulatedSave(int amount) {
  std::vector<uint8_t> b{'A','K','J','B'};
  auto number = [&](uint32_t value) {
    b.resize(b.size() + 4);
    PutU32(b, b.size() - 4, value);
  };
  auto key = [&](std::string_view s) {
    number(s.size());
    b.insert(b.end(), s.begin(), s.end());
  };
  number(1); number(6); number(3);
  key("Version"); number(1); number(6);
  key("Crc32"); number(1); number(0);
  key("Data"); number(6); number(1);
  key("Unlock"); number(6); number(3);
  key("TotalCredits"); number(1); number(amount);
  key("LocalMultiplayerCredits"); number(1); number(11);
  key("OnlineMultiplayerCredits"); number(1); number(17);
  auto parsed = Parse(b);
  PutU32(b, parsed.crc_offset, parsed.computed_crc);
  return b;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
  if (argc != 2) return 2;
  const auto root = fs::absolute(argv[1]);
  if (!fs::create_directory(root)) return 3;
  auto config = root / "settings";
#ifdef _WIN32
  if (_wputenv_s(L"HT_SETTINGS_ROOT", config.c_str())) return 4;
#else
  if (setenv("HT_SETTINGS_ROOT", config.c_str(), 1)) return 4;
#endif
  auto data = root / "user_data";
  if (ht::SettingsDirectory() != config || ht::UserDataRoot(root) != data) return 5;
  std::ofstream(root / "Base.apf") << "test";
  std::ofstream(root / "default.xex") << "test";
  auto ledger = data / "achievements/5841096A.toml";
  fs::create_directories(ledger.parent_path());
  std::ofstream(ledger) << "[unlocked.1]\nfiletime = 42\n";
  const auto original = ReadFile(ledger);
  for (int i = 0; i < 4; ++i) {
    auto path = SaveFile(data, i);
    fs::create_directories(path.parent_path());
    auto bytes = SimulatedSave(100 + i);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<char*>(bytes.data()), bytes.size());
  }
  for (int i = 0; i < 4; ++i) {
    auto backup = SetCredits(root, i, 200 + i);
    assert(ReadFile(ledger) == original);
    assert(ReadFile(backup / "achievements/5841096A.toml") == original);
    for (int j = 0; j < 4; ++j) {
      assert(ReadFile(SaveFile(backup / "user_data", j)) == SimulatedSave((j < i ? 200 : 100) + j));
      assert(ReadFile(SaveFile(data, j)) == SimulatedSave((j <= i ? 200 : 100) + j));
      auto info = Load(data, j);
      assert(info.valid && info.local == 11 && info.online == 17);
    }
  }
  auto refuse = [&](int player, int value) {
    bool refused = false;
    try { SetCredits(root, player, value); } catch (const std::exception&) { refused = true; }
    assert(refused && ReadFile(ledger) == original);
  };
  refuse(-1, 10);
  refuse(4, 10);
  refuse(0, -1);
  refuse(0, kMaxCredits + 1);
  auto temp = SaveFile(data, 0).parent_path() / "ht2save.dat.ht-edit";
  std::ofstream(temp) << "pending";
  refuse(0, 1);
  assert(fs::file_size(temp) == 7 && ReadFile(SaveFile(data, 0)) == SimulatedSave(200));
  auto bad = SaveFile(data, 1);
  std::fstream(bad, std::ios::in | std::ios::out | std::ios::binary).seekp(-1, std::ios::end).put(0);
  auto damaged = ReadFile(bad);
  refuse(1, 2);
  assert(ReadFile(bad) == damaged);
  std::cout << "Four profiles, backups, ledger, interrupted edit and checksum OK\n";
}
