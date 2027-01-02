#pragma once
// The language of the whole game, changed while it runs. The game reads one table of texts and the letters of one language
// (FontDB<locale> and the faces of Japanese, Korean and Chinese) as it starts, and never again. Here its files are always asked
// for by the name of the language in use, and a text of another language than the one it started with comes from that
// language's own table, read from the same files (content_ui). Russian, Polish, Turkish and simplified Chinese, which the game
// never had, are its English with the texts of translations/ and the letters of ht_letters.h.
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include <rex/hook.h>
#include <rex/logging.h>

#include "hydrothunder_init.h"

namespace ht::language {
// The number of the console (user_language) -> the name in the files of the game.
inline const char* Locale(int id) {
  static constexpr const char* kNames[] = {"en-us", "ja-jp", "de-de", "fr-fr", "es-es", "it-it", "ko-kr", "zh-cht", "pt-pt"};
  if (const char* added = AddedLocale(id); *added) return added;
  return id >= 1 && id <= 9 ? kNames[id - 1] : kNames[0];
}
inline int Chosen() { return std::atoi(rex::cvar::GetFlagByName("user_language").c_str()); }
inline std::filesystem::path& Folder() { static std::filesystem::path folder; return folder; }  // content_ui
inline int First() { const int id = Chosen(); return id >= 1 && id <= 9 ? id : 1; }
inline int& Started() { static int id = First(); return id; }       // what the table of the game is in
inline std::atomic<int>& Now() { static std::atomic<int> id{Chosen()}; return id; }
inline bool Asian() { const std::string_view l = Locale(Now()); return l == "ja-jp" || l == "ko-kr" || l == "zh-cht" || l == "zh-chs"; }
inline std::string Utf8(uint32_t c) {
  if (c < 0x80) return {char(c)};
  if (c < 0x800) return {char(0xC0 | c >> 6), char(0x80 | (c & 63))};
  if (c < 0x10000) return {char(0xE0 | c >> 12), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
  return {char(0xF0 | c >> 18), char(0x80 | (c >> 12 & 63)), char(0x80 | (c >> 6 & 63)), char(0x80 | (c & 63))};
}
inline std::string Plain(std::string_view xml) {
  std::string out;
  for (size_t i = 0; i < xml.size(); ++i) {
    if (xml.substr(i).starts_with("<![CDATA[")) {
      const size_t to = xml.find("]]>", i);
      if (to == std::string_view::npos) break;
      out += xml.substr(i + 9, to - i - 9);
      i = to + 2;
      continue;
    }
    const size_t end = xml[i] == '&' ? xml.find(';', i) : std::string_view::npos;
    if (xml[i] == '\r') continue;
    if (end == std::string_view::npos || end - i > 9) { out += xml[i]; continue; }
    const std::string name(xml.substr(i + 1, end - i - 1));
    if (name[0] == '#') out += Utf8(uint32_t(std::strtoul(name.c_str() + (name[1] == 'x' ? 2 : 1), nullptr, name[1] == 'x' ? 16 : 10)));
    else out += name == "amp" ? "&" : name == "lt" ? "<" : name == "gt" ? ">" : name == "quot" ? "\"" : name == "apos" ? "'" : "";
    i = end;
  }
  return out;
}
using Table = std::map<std::string, std::string, std::less<>>;
inline void Read(Table& table, const std::filesystem::path& file, const Table& added = {}) {
  const std::string xml = ReadAll(file);
  Table own;
  for (size_t at = 0; (at = xml.find("<data name=\"", at)) != std::string::npos;) {
    const size_t name = at + 12, quote = xml.find('"', name), end = xml.find("</data>", name);
    if (quote == std::string::npos || end == std::string::npos) break;
    const size_t from = xml.find("<value>", quote), to = from < end ? xml.find("</value>", from) : end;
    if (from < end && to < end) own[xml.substr(name, quote - name)] = Plain(std::string_view(xml).substr(from + 7, to - from - 7));
    at = end;
  }
  for (const auto& [id, text] : added) if (own.contains(id) || id.starts_with("Reworked_")) own[id] = Plain(text);
  // <charCodes A="E000" .../>: "{(A)}" in a text is the button drawn by that letter.
  if (const size_t codes = xml.find("<charCodes"); codes != std::string::npos) {
    const std::string line = xml.substr(codes + 10, xml.find('>', codes) - codes - 10);
    for (size_t at = 0, equal; (equal = line.find("=\"", at)) != std::string::npos; at = line.find('"', equal + 2) + 1) {
      const size_t start = line.find_first_not_of(" \t\r\n", at);
      const std::string key = "{(" + line.substr(start, equal - start) + ")}", letter = Utf8(uint32_t(std::strtoul(line.c_str() + equal + 2, nullptr, 16)));
      for (auto& [id, text] : own) for (size_t i; (i = text.find(key)) != std::string::npos;) text.replace(i, key.size(), letter);
      if (line.find('"', equal + 2) == std::string::npos) break;
    }
  }
  for (auto& [id, text] : own) table.try_emplace(id, std::move(text));  // what is there may be on the screen
}
// The table of a language: read the first time it is used, and again when a DLC brings its texts. Under the lock of Text().
inline const Table& Of(int id) {
  struct Kept { Table table; int seen = -1; };
  static std::map<std::string, Kept> tables;
  const std::string locale = Locale(id);
  auto& kept = tables[locale];
  const int now = TextFiles();
  if (kept.seen != now) {
    std::error_code none;
    Table added;
    const bool own = *AddedLocale(id);
    const std::string file = own ? "en-us.resx" : locale + ".resx";
    if (own) {
      for (auto& [key, text] : LoadPtBrTable("game-" + locale + ".txt")) added[key] = text;
      for (auto& [key, text] : OwnTexts(locale)) added[key] = text;
    }
    Read(kept.table, Folder() / file, added);
    for (const auto& entry : std::filesystem::directory_iterator(Folder(), none))
      if (entry.is_directory(none) && entry.path().filename().string().starts_with("dlc-")) Read(kept.table, entry.path() / file, added);
    kept.seen = now;
    REXLOG_INFO("[ht-language] {}: {} texts", locale, kept.table.size());
  }
  return kept.table;
}
// A string of the game with the text of a key, or 0: the game's own table has it. Its objects stay for good, as a text on
// the screen may still point to them.
inline uint32_t Text(const PPCContext& ctx, uint8_t* base, std::string_view key) {
  const int now = Now();
  if (now == Started() || key.empty()) return 0;
  static std::mutex lock;
  static std::map<const std::string*, uint32_t> made;
  std::lock_guard guard(lock);
  const auto& table = Of(now);
  const auto it = table.find(key);
  if (it == table.end()) return 0;
  auto& at = made[&it->second];
  if (!at) {
    const auto& text = it->second;
    const uint32_t room = std::max<uint32_t>(uint32_t(text.size()), 16), buffer = sub_822F8BC0_call(ctx, base, room + 1);
    for (size_t i = 0; i <= text.size(); ++i) REX_STORE_U8(buffer + uint32_t(i), uint8_t(text.c_str()[i]));
    const uint32_t object = sub_822F8BC0_call(ctx, base, 32);
    REX_STORE_U32(object, buffer);
    REX_STORE_U32(object + 16, uint32_t(text.size()));
    REX_STORE_U32(object + 20, room);
    at = object;
  }
  return at;
}
}  // namespace ht::language

// The store of files: +8 is the language it adds to the names, and it keeps one file of each name. Those of the letters are
// kept here instead, one for each language, and never given back: a text on the screen may still be drawn with the old ones.
namespace ht::language {
inline thread_local bool loading = false;
inline std::atomic<uint32_t> g_list{0};  // the FontDB last asked for, and the language it was for
inline std::atomic<int> g_list_of{0};
}
REX_EXTERN(rex_original_sub_82126C50);
REX_HOOK_RAW(sub_82126C50) {
  rex_original_sub_82126C50(ctx, base);
  ht::language::Started() = ht::language::First();
  ht::language::Now() = ht::language::Chosen();
}
// "Is this file already open": (store, its number).
REX_EXTERN(rex_original_sub_82128020);
REX_HOOK_RAW(sub_82128020) {
  if (ht::language::loading) { ctx.r3.u64 = 0; return; }
  rex_original_sub_82128020(ctx, base);
}
// "This file": (store, kind, name), both strings of the game. How many use it is at +84 of the file.
REX_EXTERN(rex_original_sub_821271D8);
REX_HOOK_RAW(sub_821271D8) {
  const auto read = [&](uint32_t s) {
    const uint32_t size = REX_LOAD_U32(s + 16);
    return size > 64 ? std::string() : std::string(reinterpret_cast<const char*>(REX_RAW_ADDR(REX_LOAD_U32(s + 20) < 16 ? s : REX_LOAD_U32(s))), size);
  };
  const auto kind = read(ctx.r4.u32), name = kind == "AkDBAsset" || kind == "AkFontAsset" ? read(ctx.r5.u32) : std::string();
  const bool list = name == "FontDB";
  if (!list && name != "UI" && name != "UIBold" && name != "Title") { rex_original_sub_821271D8(ctx, base); return; }
  static std::mutex lock;
  static std::map<std::string, uint32_t> kept;
  std::lock_guard guard(lock);
  const std::string now = ht::language::Locale(ht::language::Now());
  const bool own = !*ht::AddedLocale(ht::language::Now());  // the game has it: its own letters, and those the menus of the port add
  const int adding = now == "zh-chs" ? 2 : now == "ja-jp" ? 3 : now == "ko-kr" ? 4 : now == "zh-cht" ? 5 : own ? 0 : 1;
  const std::string locale = own && (list || ht::language::Asian()) ? now : "en-us";
  auto& file = kept[name + locale + std::to_string(list ? 0 : adding)];
  if (!file) {
    const uint32_t field = ctx.r3.u32 + 8, text = REX_LOAD_U32(field + 20) < 16 ? field : REX_LOAD_U32(field), size = REX_LOAD_U32(field + 16);
    uint8_t old[8];
    for (uint32_t i = 0; i < 8; ++i) old[i] = REX_LOAD_U8(text + i);
    for (uint32_t i = 0; i <= locale.size(); ++i) REX_STORE_U8(text + i, uint8_t(locale.c_str()[i]));
    REX_STORE_U32(field + 16, uint32_t(locale.size()));
    ht::language::loading = true;
    ht::language::adding = adding;
    rex_original_sub_821271D8(ctx, base);
    ht::language::loading = false;
    ht::language::adding = 0;
    for (uint32_t i = 0; i < 8; ++i) REX_STORE_U8(text + i, old[i]);
    REX_STORE_U32(field + 16, size);
    file = ctx.r3.u32;
    REXLOG_INFO("[ht-language] letters {} {}: {:08X}", name, locale, file);
    if (!file) return;
  }
  if (list) { ht::language::g_list = file; ht::language::g_list_of = int(ht::language::Now()); }
  REX_STORE_U32(file + 84, REX_LOAD_U32(file + 84) + 1);
  ctx.r3.u64 = file;
}
// "The letters of this text": (its font: +16 name, +44 how it is drawn, +84 FontDB, +88 letters). What was on the screen before
// the change, as the panel of a race, has its words asked again in each frame but keeps the letters it was made with.
REX_EXTERN(sub_822E9A10);
REX_EXTERN(rex_original_sub_822E9940);
REX_HOOK_RAW(sub_822E9940) {
  static const int first = ht::language::Now();
  static thread_local int seen = first;
  static thread_local bool changed = false;
  static thread_local std::unordered_map<uint32_t, int> made;  // in which language; those of before the first change are not here
  const int now = ht::language::Now();
  if (now != seen) { seen = now; changed = true; }
  const uint32_t font = ctx.r3.u32, list = ht::language::g_list;
  if (changed && ht::language::g_list_of == now && REX_LOAD_U32(font + 84) && std::exchange(made[font], now) != now) {
    const uint32_t color = REX_LOAD_U32(font + 56), shadow = REX_LOAD_U32(font + 68);
    PPCContext again = ctx;
    again.r1.u32 -= 256;
    REX_STORE_U32(font + 84, list);
    REX_STORE_U32(list + 84, REX_LOAD_U32(list + 84) + 1);
    sub_822E9A10(again, base);
    REX_STORE_U32(font + 56, color);
    REX_STORE_U32(font + 68, shadow);
  }
  rex_original_sub_822E9940(ctx, base);
}
// The speedometer: (it, seconds). It keeps the name of its units (+8 of +4: which ones, 0 or 1) until they change.
REX_EXTERN(rex_original_sub_822815A8);
REX_HOOK_RAW(sub_822815A8) {
  static int last = ht::language::Now();
  static std::map<uint32_t, int> said;
  const uint32_t dial = REX_LOAD_U32(ctx.r3.u32 + 4);
  const int now = ht::language::Now();
  if (dial) {
    const auto [it, fresh] = said.try_emplace(dial, last);
    if (it->second != now) { it->second = now; REX_STORE_U32(dial + 8, 2); }
  }
  last = now;
  rex_original_sub_822815A8(ctx, base);
}
// Whether a line may break between any two letters, as in Japanese, Korean and Chinese.
REX_EXTERN(rex_original_sub_8213DDC8);
REX_HOOK_RAW(sub_8213DDC8) {
  if (ht::language::Now() == ht::language::Started()) { rex_original_sub_8213DDC8(ctx, base); return; }
  ctx.r3.u64 = ht::language::Asian();
}
