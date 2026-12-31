#pragma once
// What the player made in the garage, in the profile of Reworked: one file per boat, garage/<boat>.txt, with the name
// shown and a paint for each skin. A skin that is not there any more keeps its paint: it comes back with the skin.
// Pictures of stickers are garage/stickers/<name>.png. Plain text; a line that is not understood is kept as it is.
#include "ht_disk.h"
#include <cctype>
#include <cinttypes>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>

#include "ht_own_skins.h"
#include "ht_paint.h"

namespace ht::paint {
namespace fs = std::filesystem;
struct Look {
  std::string name;
  std::map<std::string, Design> skins;
  std::vector<std::string> other;
  std::map<std::string, std::string> titles;  // what the player called each paint
  bool Has(const std::string& skin) const { const auto it = skins.find(skin); return it != skins.end() && !it->second.Empty(); }
  // Where a paint made on this skin is kept; empty when its places are taken.
  std::string Place(const std::string& skin) const {
    if (OwnSkin(skin)) return skin;
    for (int i = 0; i < kOwn; ++i) if (!Has(OwnName(skin, i))) return OwnName(skin, i);
    return {};
  }
  // A name no other paint of the boat has: the one asked for, or "<plain> 2".
  std::string Free(const std::string& plain, const std::string& mine) const {
    for (int i = 1;; ++i) {
      auto name = i == 1 ? plain : plain + " " + std::to_string(i);
      bool used = false;
      for (const auto& [skin, design] : skins) {
        const auto title = titles.find(skin);
        used |= skin != mine && !design.Empty() && (title == titles.end() || title->second.empty() ? plain : title->second) == name;
      }
      if (!used) return name;
    }
  }
};

inline bool PlainId(const std::string& id) {  // also a file name
  if (id.empty() || id.size() > 80 || id[0] == '.') return false;
  for (unsigned char c : id) if (!std::isalnum(c) && c != '_' && c != '-' && c != '.') return false;
  return true;
}
inline std::string Number(float v) {  // the same in every language of the system
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::round(v * 10000) / 10000;
  return out.str();
}
inline bool Finite(const Sticker& s) {
  for (const float f : {s.at.x, s.at.y, s.at.z, s.facing.x, s.facing.y, s.facing.z, s.size, s.turn, s.opacity}) if (!std::isfinite(f)) return false;
  return std::fabs(s.at.x) < 100 && std::fabs(s.at.y) < 100 && std::fabs(s.at.z) < 100 && s.size > 0.01f && s.size < 30 && s.opacity >= 0 && s.opacity <= 1 && s.bone >= 0 && s.bone < 256;
}
inline constexpr size_t kMostStickers = 24;
inline std::string WriteDesign(const Design& d) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "colours=";
  for (int k = 0; k < kColours; ++k) {
    char hex[8] = "-";
    if (d.colours[k] >= 0) std::snprintf(hex, sizeof hex, "%06X", unsigned(d.colours[k]) & 0xFFFFFF);
    out << (k ? "," : "") << hex;
  }
  out << "\nclean=" << (d.clean ? 1 : 0) << '\n';
  for (const auto& s : d.stickers) {
    char tint[8];
    std::snprintf(tint, sizeof tint, "%06X", unsigned(s.tint) & 0xFFFFFF);
    out << "sticker=" << Number(s.at.x) << ' ' << Number(s.at.y) << ' ' << Number(s.at.z) << ' ' << Number(s.facing.x) << ' ' << Number(s.facing.y) << ' ' << Number(s.facing.z) << ' '
        << Number(s.size) << ' ' << Number(s.turn) << ' ' << Number(s.opacity) << ' ' << int(s.mirror) << ' ' << s.bone << ' ' << tint << ' ' << s.image << '\n';
  }
  return out.str();
}
inline bool ReadLine(Design& d, const std::string& key, const std::string& value) {
  if (key == "colours") {
    std::istringstream in(value);
    std::string part;
    for (int k = 0; k < kColours && std::getline(in, part, ','); ++k)
      d.colours[k] = part.size() == 6 && part.find_first_not_of("0123456789abcdefABCDEF") == part.npos ? int32_t(std::strtoul(part.c_str(), nullptr, 16)) : -1;
    return true;
  }
  if (key == "clean") { d.clean = value == "1"; return true; }
  if (key != "sticker" || d.stickers.size() >= kMostStickers) return false;
  Sticker s;
  std::istringstream in(value);
  in.imbue(std::locale::classic());
  int mirror = 0;
  std::string tint;
  if (!(in >> s.at.x >> s.at.y >> s.at.z >> s.facing.x >> s.facing.y >> s.facing.z >> s.size >> s.turn >> s.opacity >> mirror >> s.bone >> tint)) return false;
  std::getline(in >> std::ws, s.image);
  s.mirror = mirror != 0;
  s.tint = uint32_t(std::strtoul(tint.c_str(), nullptr, 16)) & 0xFFFFFF;
  if (!Finite(s) || s.image.size() > 120 || (!s.image.starts_with("lib:") && !s.image.starts_with("png:") && !s.image.starts_with("text:"))) return false;
  if (!s.image.starts_with("text:") && !PlainId(s.image.substr(4))) return false;
  d.stickers.push_back(std::move(s));
  return true;
}
inline std::string WriteLook(const Look& look) {
  std::string out = "HTH-GARAGE-1\nname=" + look.name + "\n";
  for (const auto& line : look.other) out += line + "\n";
  for (const auto& [skin, design] : look.skins) if (!design.Empty()) {
    const auto title = look.titles.find(skin);
    out += "[" + skin + "]\n" + (title == look.titles.end() || title->second.empty() ? "" : "title=" + title->second + "\n") + WriteDesign(design);
  }
  return out;
}
inline std::optional<Look> ReadLook(const std::string& text) {
  std::istringstream in(text);
  std::string line, skin;
  if (!std::getline(in, line) || !line.starts_with("HTH-GARAGE-1")) return {};
  Look look;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.size() > 2 && line[0] == '[' && line.back() == ']') { skin = line.substr(1, line.size() - 2); if (PlainId(skin)) look.skins[skin]; else skin.clear(); continue; }
    const auto equal = line.find('=');
    if (equal == line.npos) continue;
    const auto key = line.substr(0, equal), value = line.substr(equal + 1);
    if (skin.empty()) { if (key == "name") look.name = value.substr(0, 64); else if (look.other.size() < 32) look.other.push_back(line); }
    else if (key == "title") look.titles[skin] = value.substr(0, 80);
    else ReadLine(look.skins[skin], key, value);
  }
  // Until 2.1 a paint took the place of the skin itself.
  std::vector<std::string> old;
  for (const auto& [id, design] : look.skins) if (!OwnSkin(id) && !design.Empty() && id.find("Skin") != id.npos) old.push_back(id);
  for (const auto& id : old)
    if (const auto place = look.Place(id); !place.empty()) { look.skins[place] = std::move(look.skins[id]); look.skins.erase(id); }
  return look;
}
// 1 to 20 letters, no control characters; empty is the name of the game.
inline std::string CleanName(const std::string& text) {
  std::string out;
  int letters = 0;
  for (size_t i = 0; i < text.size();) {
    const unsigned char c = uint8_t(text[i]);
    const size_t n = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
    if (!n || i + n > text.size()) { ++i; continue; }
    if (n > 1 || (c >= 0x20 && c != 0x7F)) { if (++letters > 20) break; out.append(text, i, n); }
    i += n;
  }
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
}
class Store {
 public:
  void Open(const fs::path& profile) { std::lock_guard guard(lock_); folder_ = profile / "garage"; looks_.clear(); }
  fs::path Folder() const { return folder_; }
  Look Get(const std::string& boat) { std::lock_guard guard(lock_); return Load(boat); }
  Design Of(const std::string& boat, const std::string& skin) {
    std::lock_guard guard(lock_);
    const auto& look = Load(boat);
    const auto it = look.skins.find(skin);
    return it == look.skins.end() ? Design{} : it->second;
  }
  bool Offers(const std::string& skin) { std::lock_guard guard(lock_); return OwnSkin(skin) && Load(BoatOfSkin(skin)).Has(skin); }
  std::string TitleOf(const std::string& skin) { std::lock_guard guard(lock_); const auto& t = Load(BoatOfSkin(skin)).titles; const auto it = t.find(skin); return it == t.end() ? std::string() : it->second; }
  std::string NameOf(const std::string& boat) { std::lock_guard guard(lock_); return Load(boat).name; }
  // False when it could not be written: the old one stays, in the file and here.
  bool Set(const std::string& boat, const Look& look) {
    if (folder_.empty() || !PlainId(boat)) return false;
    std::lock_guard guard(lock_);
    std::error_code ec;
    fs::create_directories(folder_, ec);
    const auto file = folder_ / (boat + ".txt");
    if (!disk::Files().Put(file, WriteLook(look))) return false;
    looks_[boat] = look;
    return true;
  }

 private:
  const Look& Load(const std::string& boat) {
    const auto it = looks_.find(boat);
    if (it != looks_.end()) return it->second;
    Look look;
    if (!folder_.empty() && PlainId(boat)) {
      std::ifstream in(folder_ / (boat + ".txt"), std::ios::binary);
      std::string text((std::istreambuf_iterator<char>(in)), {});
      if (text.size() < 200000) if (auto read = ReadLook(text)) look = std::move(*read);
    }
    return looks_[boat] = std::move(look);
  }
  std::mutex lock_;
  fs::path folder_;
  std::map<std::string, Look> looks_;
};
inline Store& Mine() { static Store store; return store; }
}  // namespace ht::paint
