#pragma once
// Paints that are kept, sent and received. One paint is one ZIP: pintura.txt, miniatura.png and the pictures of the
// player that it uses in adesivos/. "Minhas pinturas" are such files in garage/pinturas/; exporting puts a copy in the
// folder PINTURAS beside the game. Never in it: the model, files of the game, paths, who made it, upgrades or credits.
#include <set>

#include "ht_boat_sheet.h"
#include "ht_hull.h"
#include "ht_say.h"
#include "ht_player_folder.h"
#include "ht_png.h"
#include "ht_update_package.h"

namespace ht::share {
namespace fs = std::filesystem;
using paint::Design;
struct Paint {
  std::string file;                  // in garage/pinturas, without .zip; empty: not kept yet
  std::string boat, boat_name, skin, name, number, custom;
  uint64_t shape = 0;                // of the hull it was made on
  Design design;
  std::vector<std::string> missing;  // pictures it uses that did not come along
};
inline constexpr uint64_t kMostBytes = 64u << 20;

inline std::string Utf(const fs::path& p) { const auto u = p.u8string(); return {u.begin(), u.end()}; }
inline std::string Plain(const std::string& name) {  // for the name of a file
  std::string out;
  for (size_t i = 0; i < name.size(); ++i) {
    unsigned char c = uint8_t(name[i]);
    if (c == 0xC3 && i + 1 < name.size()) c = uint8_t("AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo-ouuuuyty"[uint8_t(name[++i]) & 63]);  // no accents in it
    if (std::isalnum(c) && c < 0x80) out += char(c); else if (!out.empty() && out.back() != '-') out += '-';
    if (out.size() >= 32) break;
  }
  while (!out.empty() && out.back() == '-') out.pop_back();
  return out.empty() ? "pintura" : out;
}
inline uint64_t Mix(uint64_t h, const void* data, size_t n) { for (const auto* p = static_cast<const uint8_t*>(data); n--; ++p) h = (h ^ *p) * 1099511628211ull; return h; }
// The same hull gives the same number, whatever wrote its file.
inline uint64_t Shape(const model::Model& m) {
  uint64_t sum = m.vertices.size();
  for (const auto& v : m.vertices) { const int32_t at[3] = {int32_t(std::lround(v.at.x * 200)), int32_t(std::lround(v.at.y * 200)), int32_t(std::lround(v.at.z * 200))}; sum += Mix(14695981039346656037ull, at, sizeof at); }
  return sum;
}

// ---- the text ----------------------------------------------------------------------------------------------------
inline std::string Write(const Paint& p) {
  std::string out = "HTH-PAINT-1\nboat=" + p.boat + "\nboat_name=" + p.boat_name + "\ngeometry=" + std::to_string(p.shape) + "\nskin=" + p.skin + "\nname=" + p.name + "\n";
  if (!p.number.empty()) out += "number=" + p.number + "\n";
  if (!p.custom.empty()) out += "custom_name=" + p.custom + "\n";
  for (const auto& m : p.missing) out += "missing=" + m + "\n";
  return out + paint::WriteDesign(p.design);
}
inline std::optional<Paint> Read(const std::string& text) {
  std::istringstream in(text);
  std::string line;
  if (!std::getline(in, line) || !line.starts_with("HTH-PAINT-1")) return {};
  Paint p;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    const auto equal = line.find('=');
    if (equal == line.npos) continue;
    const auto key = line.substr(0, equal), value = line.substr(equal + 1);
    if (key == "boat") p.boat = value;
    else if (key == "boat_name") p.boat_name = paint::CleanName(value);
    else if (key == "geometry") p.shape = std::strtoull(value.c_str(), nullptr, 10);
    else if (key == "skin") p.skin = value;
    else if (key == "name") p.name = paint::CleanName(value);
    else if (key == "number") p.number = value.substr(0, 8);
    else if (key == "custom_name") p.custom = paint::CleanName(value);
    else if (key == "missing") { if (p.missing.size() < paint::kMostStickers && value.starts_with("png:") && paint::PlainId(value.substr(4))) p.missing.push_back(value); }
    else paint::ReadLine(p.design, key, value);
  }
  if (!paint::PlainId(p.boat) || !paint::PlainId(p.skin)) return {};
  return p;
}

// ---- the file ----------------------------------------------------------------------------------------------------
inline std::string Bundle(const std::vector<std::pair<std::string, std::string>>& files) {  // a ZIP, nothing packed: a PNG already is
  std::string out, list;
  const auto put = [](std::string& to, uint64_t v, int bytes) { for (int i = 0; i < bytes; ++i) to += char(v >> (i * 8)); };
  for (const auto& [name, data] : files) {
    const uint32_t crc = png::Crc(0, reinterpret_cast<const uint8_t*>(data.data()), data.size());
    std::string middle;
    put(middle, 20, 2); put(middle, 0x800, 2); put(middle, 0, 2); put(middle, 0, 2); put(middle, 0x5A21, 2);  // no hour of the player's computer
    put(middle, crc, 4); put(middle, data.size(), 4); put(middle, data.size(), 4); put(middle, name.size(), 2); put(middle, 0, 2);
    list += "PK\1\2"; put(list, 20, 2); list += middle; put(list, 0, 10); put(list, out.size(), 4); list += name;
    out += "PK\3\4" + middle + name + data;
  }
  const auto at = out.size();
  out += list + "PK\5\6";
  put(out, 0, 4); put(out, files.size(), 2); put(out, files.size(), 2); put(out, list.size(), 4); put(out, at, 4); put(out, 0, 2);
  return out;
}
inline std::string Png(const texture::Image& i) {
  std::string out;
  png::Write(i.width, i.height, true, [&](int y) { return reinterpret_cast<const uint8_t*>(&i.pixels[size_t(y) * size_t(i.width)]); }, [&](const uint8_t* p, size_t n) { out.append(reinterpret_cast<const char*>(p), n); return true; });
  return out;
}
inline fs::path Folder() { return paint::Mine().Folder() / "pinturas"; }
inline bool Put(const fs::path& to, const std::string& bytes) {
  std::error_code ec;
  fs::create_directories(to.parent_path(), ec);
  auto next = to;
  next += ".part";
  { std::ofstream out(next, std::ios::binary | std::ios::trunc); out.write(bytes.data(), std::streamsize(bytes.size())); out.flush(); if (!out) { out.close(); fs::remove(next, ec); return false; } }
  fs::rename(next, to, ec);
  if (ec) { std::error_code e; fs::remove(next, e); }
  return !ec;
}
// The paint whole. `pictures`: the images of the player go along; when not, they are named as missing.
inline std::string Pack(Paint p, const texture::Image& picture, bool pictures) {
  std::vector<std::pair<std::string, std::string>> files{{"pintura.txt", ""}, {"miniatura.png", Png(picture)}};
  std::set<std::string> seen;
  p.missing.clear();
  for (const auto& s : p.design.stickers) {
    if (s.image.starts_with("text:") && p.number.empty() && s.image.find_first_not_of("0123456789", 5) == s.image.npos) p.number = s.image.substr(5);
    if (!s.image.starts_with("png:") || !seen.insert(s.image).second) continue;
    const auto name = s.image.substr(4);
    const auto bytes = pictures ? stickers::LoadBytes(stickers::Folder() / (name + ".png")) : std::vector<uint8_t>();
    if (bytes.empty()) p.missing.push_back(s.image);
    else files.push_back({"adesivos/" + name + ".png", {bytes.begin(), bytes.end()}});
  }
  files[0].second = Write(p);
  return Bundle(files);
}
// What a file says, checked whole; nothing is written. "" in error: it is a paint.
struct Opened { bool one = false; Paint paint; std::string error, picture; std::map<std::string, std::string> images; };
inline Opened Open(const fs::path& file) {
  Opened o;
  std::error_code ec;
  if (const auto size = fs::file_size(file, ec); ec || size > kMostBytes) { o.error = "paint-size"; return o; }
  try {
    update::Zip zip(file);
    const auto names = zip.Names();
    if (std::find(names.begin(), names.end(), "pintura.txt") == names.end()) { o.error = "paint-none"; return o; }
    o.one = true;
    if (names.size() > paint::kMostStickers + 2) { o.error = "paint-damaged"; return o; }
    const auto p = Read(zip.Read("pintura.txt", 200000));
    if (!p) { o.error = "paint-damaged"; return o; }
    o.paint = *p;
    for (const auto& name : names) {
      if (name == "pintura.txt") continue;
      const bool picture = name == "miniatura.png", own = name.starts_with("adesivos/") && name.ends_with(".png") && name.size() > 13;
      if ((!picture && !own) || zip.Link(name)) { o.error = "paint-damaged"; return o; }  // nothing else belongs in one
      auto bytes = zip.Read(name, stickers::kMostBytes);
      if (!stickers::Decode({bytes.begin(), bytes.end()})) { o.error = "paint-damaged"; return o; }
      if (picture) { o.picture = std::move(bytes); continue; }
      const auto id = name.substr(9, name.size() - 13);
      if (!paint::PlainId(id) || id.size() > 60) { o.error = "paint-damaged"; return o; }
      o.images["png:" + id] = std::move(bytes);
    }
  } catch (const std::exception&) { o.error = "paint-damaged"; }
  return o;
}

inline int Letters(const std::string& s) { return int(std::count_if(s.begin(), s.end(), [](char c) { return (uint8_t(c) & 0xC0) != 0x80; })); }
// ---- the list ----------------------------------------------------------------------------------------------------
inline std::vector<Paint> Mine(const std::string& boat = {}) {
  std::vector<Paint> all;
  std::error_code ec;
  std::vector<fs::path> files;
  for (fs::directory_iterator it(Folder(), ec), end; !ec && it != end; it.increment(ec)) if (it->path().extension() == ".zip" && paint::PlainId(Utf(it->path().stem()))) files.push_back(it->path());
  std::sort(files.begin(), files.end());
  for (const auto& f : files) try {
    update::Zip zip(f);
    auto p = Read(zip.Read("pintura.txt", 200000));
    if (!p || (!boat.empty() && p->boat != boat)) continue;
    p->file = Utf(f.stem());
    all.push_back(std::move(*p));
  } catch (const std::exception&) {}
  std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.name < b.name; });
  return all;
}
inline std::string Free(const Paint& p) {  // a name nobody has: a new one never takes the place of another
  std::error_code ec;
  const auto start = Plain(p.boat) + "_" + Plain(p.name);
  for (int i = 1;; ++i) if (const auto name = start + (i > 1 ? "-" + std::to_string(i) : ""); !fs::exists(Folder() / (name + ".zip"), ec)) return name;
}
// The skin with the design on it, small.
inline texture::Image Picture(const std::string& boat, const std::string& skin, const Design& design, int width = 384, int height = 216) {
  const auto b = paint::Open(boat);
  if (!b) return {};
  std::string sheet;
  for (const auto& s : b->about.skins) if (s.id == skin || sheet.empty()) if (!s.diffuse.empty()) sheet = s.diffuse;
  return paint::Shown(*b, sheet, design, 35, width, height);
}
// Keeps it. `over`: the file of one that is there and is to be changed. The name of the file, empty when it failed.
inline std::string Keep(Paint p, const std::string& over = {}) {
  const auto b = paint::Open(p.boat);
  if (!b || p.name.empty()) return {};
  p.shape = Shape(b->model);
  const auto picture = Picture(p.boat, p.skin, p.design);
  if (!picture.width) return {};
  const auto file = over.empty() ? Free(p) : over;
  return Put(Folder() / (file + ".zip"), Pack(p, picture, true)) ? file : std::string();
}
inline bool Forget(const std::string& file) {  // to a folder of its own: it can be put back by hand
  if (!paint::PlainId(file)) return false;
  std::error_code ec;
  fs::create_directories(Folder() / "removidas", ec);
  fs::rename(Folder() / (file + ".zip"), Folder() / "removidas" / (file + ".zip"), ec);
  return !ec;
}
// A copy for others, in PINTURAS. The file, or nothing.
inline fs::path Export(const Paint& p, bool pictures, bool custom) {
  auto out = p;
  if (!custom) { out.custom.clear(); }
  const auto picture = Picture(p.boat, p.skin, p.design);
  if (!picture.width) return {};
  if (const auto b = paint::Open(p.boat)) out.shape = Shape(b->model);
  std::error_code ec;
  const auto start = Plain(p.boat_name.empty() ? p.boat : p.boat_name) + "-" + Plain(p.name);
  for (int i = 1; i < 1000; ++i) {
    const auto to = PlayerFolder("PINTURAS") / (start + (i > 1 ? "-" + std::to_string(i) : "") + ".zip");
    const auto bytes = i == 1 || !fs::exists(to, ec) ? Pack(out, picture, pictures) : std::string();
    if (bytes.empty()) continue;
    if (fs::exists(to, ec)) { if (update::Slurp(to) == bytes) return to; continue; }  // the same, already there
    return Put(to, bytes) ? to : fs::path();
  }
  return {};
}
// A paint of a file into the list. Over another one only when told so (`over`: its file), never a boat, a skin or a credit. "" when it is in; "paint-same": it was.
inline std::string Take(const Opened& o, std::string* file = nullptr, const std::string& over = {}) {
  if (!o.error.empty()) return o.error;
  for (const auto& p : Mine(o.paint.boat)) { auto a = p, b = o.paint; a.missing.clear(); b.missing.clear(); a.name = b.name; if (Write(a) == Write(b)) { if (file) *file = p.file; return "paint-same"; } }
  for (const auto& [id, bytes] : o.images) {
    const auto to = stickers::Folder() / (id.substr(4) + ".png");
    std::error_code ec;
    if (!fs::exists(to, ec) && !Put(to, bytes)) return "folder-write";  // the same name is the same picture: the name has its sum
  }
  auto p = o.paint;
  if (p.name.empty()) p.name = "Pintura";
  if (over.empty())  // two of the same name would be hard to tell apart
    for (int i = 2; std::ranges::any_of(Mine(p.boat), [&](auto& k) { return k.name == p.name; }) && i < 99; ++i) {
      auto start = o.paint.name.empty() ? std::string("Pintura") : o.paint.name;
      while (!start.empty() && Letters(start) > 17) { while ((uint8_t(start.back()) & 0xC0) == 0x80) start.pop_back(); start.pop_back(); }
      p.name = start + " " + std::to_string(i);
    }
  std::vector<std::pair<std::string, std::string>> files{{"pintura.txt", Write(p)}};
  if (!o.picture.empty()) files.push_back({"miniatura.png", o.picture});
  for (const auto& [id, bytes] : o.images) files.push_back({"adesivos/" + id.substr(4) + ".png", bytes});
  const auto name = over.empty() ? Free(p) : over;
  if (!Put(Folder() / (name + ".zip"), Bundle(files))) return "folder-write";
  if (file) *file = name;
  return {};
}

// ---- on another hull ---------------------------------------------------------------------------------------------
// Stickers whose place is not on the hull any more go to where the hull is now, seen from the same side. What has no hull
// there is left out. How many moved and how many are gone.
struct Fixed { int moved = 0, gone = 0; };
inline Fixed Fit(const model::Model& m, Design& d) {
  Fixed f;
  std::vector<paint::Sticker> kept;
  for (auto s : d.stickers) {
    const auto out = model::Unit(s.facing);
    const auto near_by = garage::Meet(m, s.at + out * 0.15f, out * -1.0f);
    if (near_by && model::Dot(near_by->at - s.at, near_by->at - s.at) < 0.04f) { kept.push_back(std::move(s)); continue; }
    const auto touch = garage::Meet(m, s.at + out * 6.0f, out * -1.0f);
    if (!touch) { ++f.gone; continue; }
    s.at = touch->at; s.facing = touch->facing; s.bone = touch->bone; ++f.moved;
    kept.push_back(std::move(s));
  }
  d.stickers = std::move(kept);
  return f;
}
// The paint as this boat can wear it, and what the player has to know about it: "" when it is all there.
inline std::string Suit(const Paint& p, const std::string& skin, Design& out, int lang) {
  out = p.design;
  const auto say = [&](const char* pt, const char* en, const char* es) { return std::string(ht::Say(pt, en, es, lang)); };
  std::string note;
  if (const auto b = paint::Open(p.boat); b && p.shape && Shape(b->model) != p.shape) {
    const auto f = Fit(b->model, out);
    if (f.moved || f.gone) note += say("O casco mudou desde esta pintura: ", "The hull changed since this paint: ", "El casco cambió desde esta pintura: ") + std::to_string(f.moved) + say(" adesivos recolocados, ", " stickers moved, ", " pegatinas recolocadas, ") + std::to_string(f.gone) + say(" sem lugar. ", " without a place. ", " sin lugar. ");
  }
  int lost = 0;
  for (const auto& m : p.missing) { std::error_code ec; lost += !fs::exists(stickers::Folder() / (m.substr(4) + ".png"), ec); }
  if (lost) note += say("Imagens que não vieram: ", "Pictures that did not come: ", "Imágenes que no vinieron: ") + std::to_string(lost) + ". ";
  if (p.skin != skin) note += say("Feita sobre outra skin.", "Made on another skin.", "Hecha sobre otra skin.");
  return note;
}
}  // namespace ht::share
