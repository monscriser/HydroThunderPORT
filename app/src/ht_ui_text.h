#pragma once

#include <cstdlib>
#include <mutex>

#include <rex/cvar.h>

#include "ht_text_table.h"
#include "ht_theme.h"

namespace ht {
// Picks one of three texts for everything drawn over the game: the launcher's
// language, or the game's when none was chosen.
inline int UiLanguage() { return UiLanguageOf(rex::cvar::GetFlagByName("ht_ui_language"), std::atoi(rex::cvar::GetFlagByName("user_language").c_str())); }
inline const char* Added(const char* en, const std::string& locale);
inline auto UiText() {
  const int id = UiLanguage();
  const std::string locale = PortLocale(id) == theme::Letters() ? PortLocale(id) : "";  // another one chosen in the game: in English until it opens again
  return [id, locale](const char* pt, const char* en, const char* es) { return id == 9 ? pt : id == 5 ? es : Added(en, locale); };
}
// The same for the menus inside the game, drawn with its letters: also in the other languages (translations/port-*.txt,
// by the English text). What has no line there is shown in English.
inline const char* Added(const char* en, const std::string& locale) {
  if (locale.empty() || !en) return en;
  static std::mutex lock;
  static std::map<std::string, std::map<std::string, std::string>> tables, whole;  // of the file; with the spaces of the text around
  std::lock_guard guard(lock);
  auto [table, fresh] = tables.try_emplace(locale);
  if (fresh)
    for (auto& [key, value] : LoadPtBrTable("port-" + locale + ".txt")) {
      std::string plain = key;
      for (size_t i; (i = plain.find("\\n")) != std::string::npos;) plain.replace(i, 2, "\n");
      table->second[plain] = value;
    }
  // "Text###id": what comes after is a name for ImGui.
  const std::string all = en, text = all.substr(0, all.find("##"));
  auto& made = whole[locale];
  if (const auto it = made.find(all); it != made.end()) return it->second.c_str();
  const size_t from = text.find_first_not_of(' '), to = text.find_last_not_of(' ');
  if (from == std::string::npos) return en;
  const auto it = table->second.find(text.substr(from, to - from + 1));
  return (made[all] = it == table->second.end() ? all : text.substr(0, from) + it->second + text.substr(to + 1) + all.substr(text.size())).c_str();
}
inline const char* Added(const char* en) { return Added(en, PortLocale(std::atoi(rex::cvar::GetFlagByName("user_language").c_str()))); }
// By the language of the game alone, as its own texts beside them.
inline auto GameText() {
  const int game = std::atoi(rex::cvar::GetFlagByName("user_language").c_str());
  return [game](const char* pt, const char* en, const char* es) { return game == 9 ? pt : game == 5 ? es : *PortLocale(game) ? Added(en) : en; };
}
}  // namespace ht
