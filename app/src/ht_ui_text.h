#pragma once

#include <cstdlib>
#include <mutex>

#include <rex/cvar.h>

#include "ht_text_table.h"

namespace ht {
// Picks one of three texts for everything drawn over the game: the launcher's
// language, or the game's when none was chosen.
inline auto UiText() {
  const auto ui = rex::cvar::GetFlagByName("ht_ui_language");
  const auto game = rex::cvar::GetFlagByName("user_language");
  return [ui, game](const char* pt, const char* en, const char* es) {
    if (ui == "pt" || (ui.empty() && game == "9")) return pt;
    if (ui == "es" || (ui.empty() && game == "5")) return es;
    return en;
  };
}
// The same for the menus inside the game, drawn with its letters: also in the languages added to it (translations/port-*.txt,
// by the English text). What has no line there is shown in English.
inline const char* Added(const char* en) {
  const std::string locale = AddedLocale(std::atoi(rex::cvar::GetFlagByName("user_language").c_str()));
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
  const std::string text = en;
  auto& made = whole[locale];
  if (const auto it = made.find(text); it != made.end()) return it->second.c_str();
  const size_t from = text.find_first_not_of(' '), to = text.find_last_not_of(' ');
  if (from == std::string::npos) return en;
  const auto it = table->second.find(text.substr(from, to - from + 1));
  return (made[text] = it == table->second.end() ? text : text.substr(0, from) + it->second + text.substr(to + 1)).c_str();
}
// By the language of the game alone, as its own texts beside them.
inline auto GameText() {
  const int game = std::atoi(rex::cvar::GetFlagByName("user_language").c_str());
  return [game](const char* pt, const char* en, const char* es) { return game == 9 ? pt : game == 5 ? es : *AddedLocale(game) ? Added(en) : en; };
}
}  // namespace ht
