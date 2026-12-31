#pragma once
// The language of the system, for the first time the game opens.
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "ht_config_edit.h"
#if defined(_WIN32)
#include <windows.h>
#endif

namespace ht {
// "ru-RU", "pt_BR.UTF-8", "zh-Hant-TW" -> the number of the console (user_language); English for what the game does not have.
inline int LanguageNumber(std::string name) {
  for (char& c : name) c = c == '_' ? '-' : char(std::tolower(static_cast<unsigned char>(c)));
  const std::string two = name.substr(0, name.find_first_of("-.@"));
  if (two == "zh") {
    for (const char* place : {"hant", "tw", "hk", "mo"}) if (name.find(std::string("-") + place) != std::string::npos) return 8;
    return 17;
  }
  static constexpr struct { const char* name; int id; } kLanguages[] = {{"ja", 2}, {"de", 3}, {"fr", 4}, {"es", 5}, {"it", 6}, {"ko", 7}, {"pt", 9}, {"pl", 11}, {"ru", 12}, {"tr", 14}};
  for (const auto& l : kLanguages) if (two == l.name) return l.id;
  return 1;
}
inline std::string SystemLanguage() {
  if (const char* test = std::getenv("HT_TEST_SYSTEM_LANGUAGE")) return test;
#if defined(_WIN32)
  wchar_t wide[LOCALE_NAME_MAX_LENGTH] = L"";
  LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), wide, LOCALE_NAME_MAX_LENGTH, 0);
  std::string name;
  for (const wchar_t* c = wide; *c; ++c) name += char(*c);
  return name;
#else
  for (const char* from : {"LC_ALL", "LC_MESSAGES", "LANG"}) if (const char* value = std::getenv(from); value && *value) return value;
  return {};
#endif
}
// Once, after the settings exist. `fresh`: nobody has chosen anything in them. Those of a version before this one keep what was
// chosen, but a Portuguese the player never asked for (the default they came with) gives way to the language of the system.
// `picked`: RecompLauncher already wrote the language the player named there. It stays. Its "Same as your computer"
// is 0, which the language of the system takes the place of at whatever start finds it.
inline void FollowSystemLanguage(const std::filesystem::path& settings, bool fresh, bool picked = false) {
  const auto done = settings.parent_path() / "language-chosen.txt";
  std::error_code none;
  if (!std::filesystem::exists(settings, none)) return;
  const auto saved = config::Read(settings);
  const auto value = [&](const char* key) { const auto it = saved.find(key); return it == saved.end() ? std::string() : config::Unquoted(it->second); };
  const bool automatic = value("user_language") == "0";
  if (!automatic && std::filesystem::exists(done, none)) return;
  const std::string system = SystemLanguage();
  if (automatic || (!picked && !system.empty() && (fresh || (value("user_language") == "9" && value("ht_ui_language") != "pt")))) {
    ConfigEdit edit(settings);
    edit.Set("user_language", std::to_string(LanguageNumber(system)));
    edit.Commit();
  }
  std::ofstream(done) << system << "\n";
}
}  // namespace ht
