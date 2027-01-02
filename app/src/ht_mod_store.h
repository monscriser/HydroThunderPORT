#pragma once
// The mods the player has: the folder MODS beside the game, one ZIP for each boat. The launcher and the game use this same
// file: nothing gets into the game without passing here. A ZIP is only ever read: checked, analysed and turned into the
// files the game wants, which stay in a folder of their own; the ZIP, the save and the garage are never touched.
//
//   MODS/<any name>.zip              what the player put there or the launcher installed
//   <settings>/mods/registry.json    which are off, which version was picked, names given to models that brought no id, and
//                                    the ones taken out of the selection: what they are, never their files
//                  /fix/<boat>.json  what the player corrected: outside the ZIP, so an update keeps it
//                  /old/<boat>.zip   the version an update took away
//                  /forget.txt       boats removed for good, whose garage goes too (ht_mod_forget.h)
//                  /cache/<zip>/     one .boat for each way of building it
#include <atomic>
#include <chrono>
#include <functional>
#include <set>
#include <sstream>
#include <thread>

#include "ht_json.h"
#include "ht_mod_build.h"
#include "ht_update_package.h"
#include "ht_update_swap.h"

namespace ht::mods {
namespace fs = std::filesystem;
inline constexpr int kReader = 1;  // a new number looks inside every ZIP again
struct Limits { static constexpr uint64_t kZip = 256u << 20, kOpen = 400u << 20; static constexpr size_t kFiles = 512, kDepth = 8, kBoats = 100; };  // kBoats: installed at once, on or off

struct Refused { std::string why; };  // thrown inside this file only
[[noreturn]] inline void Refuse(const std::string& why) { throw Refused{why}; }

// What a ZIP says about itself.
struct About {
  std::string id, version = "1.0.0", name, author, description, model, preview, sha, error;
  std::vector<std::string> models;     // more than one and none pointed at: the player picks
  std::string content;                 // the model alone, however it was packed
  bool declared = false;               // the id came with it
  bool paid = false;                   // its skins after the first are bought with credits, by the choice of the author
  Plan plan;
};
enum class State { kReady, kReview, kOff, kOther, kError };  // kOther: another version of the same boat is the one in use
struct Item {
  About about;
  State state = State::kError;
  fs::path from;                         // the ZIP, wherever it is
  std::string file, error, boat, build;  // its name, why not, its name in the game, its .boat
  std::vector<std::string> copies;       // the same content under other names
  std::vector<std::string> notes;
  std::string shape;
  std::vector<std::string> looks;        // the names of its skins, when it has more than one
  std::vector<Wear> wears;               // their rarities, when they have them
  Vec size;
  int jets = 0;
  size_t triangles = 0;
  uint64_t bytes = 0;
  bool corrected = false, old = false;   // old: there is a version to go back to
};
// The file of a boat that is ready, read when a part of it is asked: with a hundred boats, whole they were two gigabytes of
// memory. It stays open, so that removing the boat while the game uses it does not take the parts away.
class Source {
 public:
  explicit Source(const fs::path& path) : path_(path), in_(path, std::ios::binary) {}
  std::vector<uint8_t> Read(uint64_t at, size_t size) {
    std::lock_guard guard(lock_);
    std::vector<uint8_t> out(size);
    for (int turn = 0; turn < 2; ++turn) {
      in_.clear();
      if (in_.is_open() && in_.seekg(std::streamoff(at)) && in_.read(reinterpret_cast<char*>(out.data()), std::streamsize(size))) return out;
      in_.close(); in_.clear(); in_.open(path_, std::ios::binary);
    }
    return {};
  }
 private:
  std::mutex lock_;
  fs::path path_;
  std::ifstream in_;
};
struct Piece {
  std::shared_ptr<Source> from; uint64_t at = 0; size_t size = 0;
  std::vector<uint8_t> Read() const { return from ? from->Read(at, size) : std::vector<uint8_t>(); }
};
// A boat ready for the game.
struct Ready {
  std::string id, boat, name, author, description, version;
  std::map<std::string, Piece> files;  // "type/name"
  akjb::Value body, skins;
  std::vector<std::string> looks;  // Skin01, Skin02...
  bool paid = false;               // all but the first are bought (wallet::SkinPrice)
  Piece surface;  // packed: Surface()
  texture::Image photo;
  Report report;
  std::vector<uint8_t> Surface() const;
};

namespace detail {
inline std::string Small(std::string t) { for (auto& c : t) if (c >= 'A' && c <= 'Z') c += 32; return t; }
// The names of the boats are in capitals, like the ones of the game, whatever the author typed. UTF-8: ASCII, the
// Latin-1 letters (á ã ç ñ...) and Latin Extended-A, whose capital comes right before.
inline std::string Capitals(std::string t) {
  for (size_t i = 0; i < t.size(); ++i) {
    const auto c = uint8_t(t[i]);
    if (c >= 'a' && c <= 'z') t[i] -= 32;
    else if (c == 0xC3 && i + 1 < t.size()) { const auto n = uint8_t(t[++i]); if (n >= 0xA0 && n <= 0xBE && n != 0xB7) t[i] = char(n - 32); }
    else if (c == 0xC5 && i + 1 < t.size()) { const auto n = uint8_t(t[++i]); if (n >= 0x8A && n <= 0xB7 && (n & 1)) t[i] = char(n - 1); }
    else if (c == 0xC4 && i + 1 < t.size()) { const auto n = uint8_t(t[++i]); if (n >= 0x80 && n <= 0xB7 && (n & 1) && n != 0xB1) t[i] = char(n - 1); }
  }
  return t;
}
inline std::string Utf(const fs::path& p) { const auto t = p.u8string(); return {reinterpret_cast<const char*>(t.data()), t.size()}; }
inline fs::path Path(const std::string& t) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(t.data()), t.size())); }
inline json::Value ReadJson(const fs::path& file) { const auto text = update::Slurp(file); auto v = json::Read(text); return v ? std::move(*v) : json::Value(); }
inline std::string Clean(std::string t, size_t most) {  // one line of text to show
  std::string out;
  for (const char c : t) if (uint8_t(c) >= 32 && uint8_t(c) != 127) out += c; else if (c == '\n' || c == '\t') out += ' ';
  if (out.size() > most) { out.resize(most); while (!out.empty() && (uint8_t(out.back()) & 0xC0) == 0x80) out.pop_back(); if (!out.empty() && uint8_t(out.back()) >= 0xC0) out.pop_back(); }
  while (!out.empty() && out.back() == ' ') out.pop_back();
  while (!out.empty() && out.front() == ' ') out.erase(0, 1);
  return out;
}
inline json::Value Put(Vec v) { auto l = json::Value::List(); for (const float f : {v.x, v.y, v.z}) l.list.push_back(json::Value::Of(double(f))); return l; }
inline Vec GetVec(const json::Value& v, Vec other = {}) { return v.Size() == 3 ? Vec{float(v[size_t(0)].Number(other.x)), float(v[size_t(1)].Number(other.y)), float(v[size_t(2)].Number(other.z))} : other; }
inline json::Value Put(const Nozzle& n) { auto m = json::Value::Map(); m.Put("node", json::Value::Of(n.node)).Put("at", Put(n.at)).Put("way", Put(n.way)).Put("size", json::Value::Of(double(n.size))); return m; }
inline Nozzle GetNozzle(const json::Value& v) {
  Nozzle n{v["node"].Text(), GetVec(v["at"]), GetVec(v["way"], {0, -1, 0}), float(v["size"].Number(0.2))};
  const auto in = [](float f, float most) { return std::clamp(f, -most, most); };
  n.at = {in(n.at.x, 10), in(n.at.y, 14), in(n.at.z, 8)};
  n.way = model::Dot(n.way, n.way) > 0.01f ? model::Unit(n.way) : Vec{0, -1, 0};
  n.size = std::clamp(n.size, 0.04f, 0.8f);
  return n;
}
inline bool Id(const std::string& id) { return !id.empty() && id.size() <= 96 && id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == id.npos && id.find_first_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") != id.npos; }
}  // namespace detail

// The corrections of a boat. Only what places it and its jets: never its strength, its price or its points.
inline json::Value WriteFix(const Plan& p) {
  auto m = json::Value::Map();
  if (p.turn >= 0) m.Put("turn", json::Value::Of(double(p.turn)));
  if (p.scale > 0) m.Put("scale", json::Value::Of(double(p.scale)));
  if (p.height != 0) m.Put("height", json::Value::Of(double(p.height)));
  if (!p.shape.empty()) m.Put("shape", json::Value::Of(p.shape));
  if (p.own_jets) { auto l = json::Value::List(); for (const auto& n : p.jets) l.list.push_back(detail::Put(n)); m.Put("jets", std::move(l)); }
  return m;
}
inline void ReadFix(const json::Value& v, Plan& p) {
  if (const int t = v["turn"].Index(); t >= 0) p.turn = t & 3;
  if (const float s = float(v["scale"].Number(0)); s > 0) p.scale = std::clamp(s, 0.0001f, 10000.0f);
  p.height = std::clamp(float(v["height"].Number(0)), -1.5f, 1.5f);
  if (const auto s = v["shape"].Text(); s == "DeepV" || s == "Catamaran" || s == "Flatbottom") p.shape = s;
  if (v["jets"].kind == json::Value::kList) { p.own_jets = true; p.jets.clear(); for (const auto& n : v["jets"].list) if (p.jets.size() < 8) p.jets.push_back(detail::GetNozzle(n)); }
}
// -1, 0, 1: by its numbers.
inline int Compare(const std::string& a, const std::string& b) {
  size_t i = 0, k = 0;
  while (i < a.size() || k < b.size()) {
    long x = 0, y = 0;
    while (i < a.size() && a[i] != '.') { if (std::isdigit(uint8_t(a[i])) && x < 100000000) x = x * 10 + (a[i] - '0'); ++i; }
    while (k < b.size() && b[k] != '.') { if (std::isdigit(uint8_t(b[k])) && y < 100000000) y = y * 10 + (b[k] - '0'); ++k; }
    if (x != y) return x < y ? -1 : 1;
    ++i; ++k;
  }
  return 0;
}

// The files a model names (textures, geometry) are looked for in the same ZIP, from the folder of the model.
inline glb::Near Beside(const fs::path& zip_file, const std::string& model) {
  return [zip_file, model](const std::string& uri) -> std::optional<std::vector<uint8_t>> {
    std::string plain;
    for (size_t i = 0; i < uri.size(); ++i) {
      const auto hex = [&](size_t at) { const char c = at < uri.size() ? char(std::tolower(uint8_t(uri[at]))) : 'x'; return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
      if (uri[i] == '%' && hex(i + 1) >= 0 && hex(i + 2) >= 0) { plain += char(hex(i + 1) * 16 + hex(i + 2)); i += 2; } else plain += uri[i];
    }
    if (plain.empty() || plain.size() > 240 || plain.front() == '/' || plain.find_first_of(":\\") != plain.npos || plain.find('\0') != plain.npos) return {};
    std::vector<std::string> way;
    std::stringstream parts(model.substr(0, model.rfind('/') + 1) + plain);
    for (std::string part; std::getline(parts, part, '/');) {
      if (part.empty() || part == ".") continue;
      if (part != "..") way.push_back(part);
      else if (way.empty()) return {};
      else way.pop_back();
    }
    std::string name;
    for (const auto& part : way) name += (name.empty() ? "" : "/") + part;
    try {
      update::Zip zip(zip_file);
      const auto names = zip.Names();
      if (std::find(names.begin(), names.end(), name) == names.end()) return {};
      const auto text = zip.Read(name, glb::Limit::kBytes);
      return std::vector<uint8_t>(text.begin(), text.end());
    } catch (const std::exception&) { return {}; }
  };
}
// Opens a ZIP and says what is in it. `pick`: the model the player chose, when there are several.
inline About Look(const fs::path& zip_file, const std::string& pick, std::vector<uint8_t>* glb = nullptr, std::vector<uint8_t>* photo = nullptr) {
  using namespace detail;
  About a;
  try {
    std::error_code ec;
    const auto size = fs::file_size(zip_file, ec);
    if (ec) Refuse("zip-damaged");
    if (size > Limits::kZip) Refuse("zip-too-big");
    update::Zip zip(zip_file);
    const auto names = zip.Names();
    if (names.empty()) Refuse("zip-no-model");
    if (names.size() > Limits::kFiles) Refuse("zip-too-big");
    uint64_t open = 0;
    std::set<std::string> seen;
    std::vector<std::string> models, blends, manifests;
    for (const auto& n : names) {
      if (n.find('\\') != n.npos || n.find(':') != n.npos || n.front() == '/' || n.find('\0') != n.npos || n.size() > 240) Refuse("zip-path");
      size_t depth = 1;
      for (size_t at = 0; at <= n.size();) {
        const auto end = std::min(n.find('/', at), n.size());
        const auto part = n.substr(at, end - at);
        if (part.empty() || part == "." || part == "..") Refuse("zip-path");
        depth += end < n.size();
        at = end + 1;
      }
      if (depth > Limits::kDepth) Refuse("zip-path");
      if (zip.Link(n)) Refuse("zip-link");
      if (!seen.insert(Small(n)).second) Refuse("zip-twice");
      const auto bytes = zip.Size(n);
      if ((open += bytes) > Limits::kOpen || (bytes > (32u << 20) && bytes / 400 > zip.Packed(n))) Refuse("zip-too-big");
      const auto dot = n.rfind('.');
      const auto ext = dot == n.npos || n.find('/', dot) != n.npos ? std::string() : Small(n.substr(dot));
      static const std::set<std::string> kPrograms{".exe", ".dll", ".so", ".dylib", ".bat", ".cmd", ".com", ".scr", ".msi", ".ps1", ".psm1", ".vbs", ".vbe", ".js", ".jse", ".mjs", ".wsf", ".hta", ".sh", ".py", ".pyc", ".pyw", ".rb", ".pl", ".lua", ".jar", ".lnk", ".url", ".desktop", ".reg", ".inf", ".cpl", ".sys", ".appimage", ".apk", ".elf"};
      if (kPrograms.contains(ext)) Refuse("zip-program");
      if (n.starts_with("__MACOSX/")) continue;
      if (ext == ".glb") models.push_back(n);
      if (ext == ".blend") blends.push_back(n);
      if (Small(n.substr(n.rfind('/') + 1)) == "mod.json") manifests.push_back(n);
    }
    if (manifests.size() > 1) Refuse("mod-many");
    std::string base;
    json::Value j;
    if (!manifests.empty()) {
      auto read = json::Read(zip.Read(manifests[0], 1 << 20));
      if (!read || read->kind != json::Value::kMap) Refuse("mod-json");
      j = std::move(*read);
      if (j["formatVersion"].Number(1) != 1) Refuse("mod-version");
      base = manifests[0].substr(0, manifests[0].size() - 8);
    }
    const auto inside = [&](const std::string& what) {  // a path the manifest gives: a file of this ZIP
      if (what.empty()) return std::string();
      const auto it = std::find(names.begin(), names.end(), base + what);
      return it == names.end() ? std::string() : *it;
    };
    if (const auto m = j["model"].Text(); !m.empty()) {
      a.model = inside(m);
      if (a.model.empty() || !Small(a.model).ends_with(".glb")) Refuse("mod-model");
    } else if (!pick.empty() && std::find(models.begin(), models.end(), pick) != models.end()) a.model = pick;
    else if (models.size() == 1) a.model = models[0];
    else if (models.empty()) Refuse(blends.empty() ? "zip-no-model" : "zip-blend");
    a.models = models;
    const auto stem = [](std::string n) { n = n.substr(n.rfind('/') + 1); n = n.substr(0, n.rfind('.')); std::replace(n.begin(), n.end(), '_', ' '); return n; };
    a.name = Capitals(Clean(j["name"].Text(), 40));
    if (a.name.empty()) a.name = Capitals(Clean(stem(a.model.empty() ? Utf(zip_file.filename()) : a.model), 40));
    a.author = Clean(j["author"].Text(), 60);
    a.description = Clean(j["description"].Text(), 240);
    if (const auto v = Clean(j["version"].Text(), 24); !v.empty()) a.version = v;
    if (a.model.empty()) Refuse("zip-many");
    const auto text = zip.Read(a.model, glb::Limit::kBytes);
    a.content = update::Hash(text.data(), text.size());
    a.id = j["id"].Text();
    a.declared = !a.id.empty();
    a.paid = j["paidSkins"].Flag();
    if (a.declared && !Id(a.id)) Refuse("mod-id");
    if (!a.declared) a.id = "local." + a.content.substr(0, 16);  // Store::OwnId
    auto& p = a.plan;
    p.name = a.name;
    p.root = j["root"].Text();
    if (const auto up = j["up"].Text("+Y"); up != "+Y") Refuse("mod-axis");
    if (const auto forward = j["forward"].Text(); !forward.empty()) {
      static const std::pair<const char*, int> kWays[] = {{"+Z", 0}, {"+X", 1}, {"-Z", 2}, {"-X", 3}};
      int turn = -1;
      for (const auto& [w, q] : kWays) if (forward == w) turn = q;
      if (turn < 0) Refuse("mod-axis");
      p.sure = turn == 0;
      p.turn = turn ? turn : -1;
    }
    p.unit = std::clamp(float(j["metersPerUnit"].Number(1)), 0.0001f, 1000.0f);
    if (const auto t = j["turbo"]["on"].Text(); !t.empty()) p.on = t;
    if (const auto t = j["turbo"]["off"].Text(); !t.empty()) p.off = t;
    if (const auto t = j["turbo"]["loop"].Text(); !t.empty()) p.loop = t;
    const auto list = [](const json::Value& v) { std::vector<std::string> out; for (const auto& n : v.list) if (n.kind == json::Value::kText && !n.text.empty() && out.size() < 8) out.push_back(n.text); return out; };
    p.boost = list(j["turbo"]["boostNodes"]); p.wake = list(j["wakeNodes"]);
    p.jet = GetVec(j["turbo"]["localDirection"], {0, 0, -1});
    if (model::Dot(p.jet, p.jet) < 0.01f) p.jet = {0, 0, -1};
    p.paint = {j["paintSlots"]["primary"].Text(), j["paintSlots"]["secondary"].Text(), j["paintSlots"]["accent"].Text()};
    for (const auto& tier : j["skinTiers"].list) if (p.tiers.size() < glb::Limit::kLooks) p.tiers.push_back(tier.Text());
    if (j["specs"].kind == json::Value::kMap) {
      for (size_t k = 0; k < kSpecs.size(); ++k) p.specs[k] = std::clamp(int(j["specs"][kSpecs[k]].Number(6)), 1, 10);
      p.specs = Fair(p.specs);
    }
    if (const auto s = j["shape"].Text(); s == "DeepV" || s == "Catamaran" || s == "Flatbottom") p.shape = s;  // else as the form of the hull says
    a.preview = inside(j["preview"].Text());
    if (a.preview.empty()) for (const auto& n : names) if (const auto s = Small(n); (s.ends_with(".png") || s.ends_with(".jpg") || s.ends_with(".jpeg")) && (s.find("previa") != s.npos || s.find("preview") != s.npos)) { a.preview = n; break; }
    if (glb) glb->assign(text.begin(), text.end());
    if (photo && !a.preview.empty() && zip.Size(a.preview) < (24u << 20)) { const auto t = zip.Read(a.preview, 24u << 20); photo->assign(t.begin(), t.end()); }
  } catch (const Refused& r) { a.error = r.why; }
  catch (const std::exception&) { a.error = "zip-damaged"; }
  return a;
}

// ---- a built boat in one file ------------------------------------------------------------------------------------
namespace detail {
inline json::Value Put(const Report& r) {
  auto m = json::Value::Map(), notes = json::Value::List(), jets = json::Value::List(), wakes = json::Value::List(), wears = json::Value::List();
  for (const auto& n : r.notes) notes.list.push_back(json::Value::Of(n));
  for (const auto& n : r.jets) jets.list.push_back(Put(n));
  for (const auto& n : r.wakes) wakes.list.push_back(Put(n));
  const auto num = [](double d) { return json::Value::Of(d); };
  for (const auto& w : r.wears) { auto one = json::Value::Map(); one.Put("tier", json::Value::Of(w.tier)).Put("set", num(w.set)).Put("open", num(w.open)).Put("close", num(w.close)).Put("loop", num(w.loop)); wears.list.push_back(std::move(one)); }
  m.Put("shape", json::Value::Of(r.shape)).Put("low", Put(r.low)).Put("high", Put(r.high)).Put("turn", num(r.turn)).Put("scale", num(r.scale)).Put("open", num(r.open)).Put("close", num(r.close)).Put("loop", num(r.loop)).Put("bones", num(r.bones))
      .Put("triangles", num(double(r.triangles))).Put("drawn", num(double(r.drawn))).Put("vertices", num(double(r.vertices))).Put("notes", std::move(notes)).Put("jets", std::move(jets)).Put("wakes", std::move(wakes)).Put("wears", std::move(wears));
  return m;
}
inline Report GetReport(const json::Value& v) {
  Report r;
  r.shape = v["shape"].Text(); r.low = GetVec(v["low"]); r.high = GetVec(v["high"]); r.turn = std::max(0, v["turn"].Index()); r.scale = float(v["scale"].Number(1)); r.open = float(v["open"].Number()); r.close = float(v["close"].Number()); r.loop = float(v["loop"].Number());
  r.bones = std::max(0, v["bones"].Index()); r.triangles = size_t(std::max(0, v["triangles"].Index())); r.drawn = size_t(std::max(0, v["drawn"].Index())); r.vertices = size_t(std::max(0, v["vertices"].Index()));
  for (const auto& n : v["notes"].list) r.notes.push_back(n.Text());
  for (const auto& n : v["jets"].list) r.jets.push_back(GetNozzle(n));
  for (const auto& n : v["wakes"].list) r.wakes.push_back(GetNozzle(n));
  for (const auto& w : v["wears"].list) if (r.wears.size() < glb::Limit::kLooks) r.wears.push_back({w["tier"].Text(), std::clamp(w["set"].Index(), 0, 7), float(w["open"].Number()), float(w["close"].Number()), float(w["loop"].Number())});
  return r;
}
struct Saver {
  std::string out = "HTMB";
  void Number(uint32_t v) { for (int s = 0; s < 32; s += 8) out += char(v >> s); }
  template <class T> void Bytes(const T& b) { Number(uint32_t(b.size())); out.append(reinterpret_cast<const char*>(b.data()), b.size()); }
};
struct Loader {
  const std::string& in; size_t at = 4; bool good = true;
  uint32_t Number() { if (in.size() - at < 4) { good = false; return 0; } uint32_t v = 0; for (int i = 0; i < 4; ++i) v |= uint32_t(uint8_t(in[at + size_t(i)])) << (8 * i); at += 4; return v; }
  std::span<const uint8_t> Bytes() { const uint32_t n = Number(); if (!good || in.size() - at < n) { good = false; return {}; } const std::span<const uint8_t> s(reinterpret_cast<const uint8_t*>(in.data()) + at, n); at += n; return s; }
  std::string Text() { const auto b = Bytes(); return {reinterpret_cast<const char*>(b.data()), b.size()}; }
};
inline std::vector<uint8_t> Shrink(const std::vector<uint8_t>& in) {  // runs: the mask of the paint is mostly plain
  std::vector<uint8_t> out;
  for (size_t i = 0; i < in.size();) { size_t n = 1; while (i + n < in.size() && in[i + n] == in[i] && n < 65535) ++n; out.push_back(in[i]); out.push_back(uint8_t(n)); out.push_back(uint8_t(n >> 8)); i += n; }
  return out;
}
inline std::vector<uint8_t> Grow(std::span<const uint8_t> in) { std::vector<uint8_t> out; for (size_t i = 0; i + 2 < in.size() && out.size() < (64u << 20); i += 3) out.insert(out.end(), size_t(in[i + 1]) | size_t(in[i + 2]) << 8, in[i]); return out; }
}  // namespace detail

inline std::string Pack(const Built& b, const About& a, const texture::Image& photo) {
  detail::Saver s;
  s.Number(kBuilder);
  auto about = json::Value::Map();
  about.Put("id", json::Value::Of(a.id)).Put("name", json::Value::Of(a.name)).Put("author", json::Value::Of(a.author)).Put("description", json::Value::Of(a.description)).Put("version", json::Value::Of(a.version)).Put("paid", json::Value::Of(a.paid)).Put("report", detail::Put(b.report));
  auto looks = json::Value::List();
  for (const auto& name : b.looks) looks.list.push_back(json::Value::Of(detail::Clean(name, 32)));
  about.Put("looks", std::move(looks));
  s.Bytes(json::Write(about));
  s.Bytes(akjb::Write(b.body)); s.Bytes(akjb::Write(b.skins)); s.Bytes(detail::Shrink(b.surface));
  s.Number(uint32_t(photo.width)); s.Number(uint32_t(photo.height));
  s.out.append(reinterpret_cast<const char*>(photo.pixels.data()), photo.pixels.size() * 4);
  s.Number(uint32_t(b.files.size()));
  for (const auto& f : b.files) { s.Bytes(f.type); s.Bytes(f.name); s.Bytes(f.bytes); }
  const auto check = update::Hash(s.out.data(), s.out.size());
  return s.out + check;
}
inline std::vector<uint8_t> Ready::Surface() const { return detail::Grow(surface.Read()); }
// `files`: also where its parts are. `known`: it was checked a moment ago.
inline std::optional<Ready> Open(const fs::path& file, bool files = true, bool known = false) {
  std::error_code ec;
  std::string data;
  try { data = update::Slurp(file); } catch (const std::exception&) { return {}; }
  if (data.size() < 80 || !data.starts_with("HTMB")) return {};
  const auto check = data.substr(data.size() - 64);
  data.resize(data.size() - 64);
  if (!known && update::Hash(data.data(), data.size()) != check) return {};
  detail::Loader l{data};
  const auto source = files ? std::make_shared<Source>(file) : nullptr;
  const auto piece = [&](std::span<const uint8_t> b) { return Piece{source, uint64_t(reinterpret_cast<const char*>(b.data()) - data.data()), b.size()}; };
  if (l.Number() != kBuilder) return {};
  Ready r;
  const auto about = json::Read(l.Text());
  if (!about) return {};
  const auto& j = *about;
  r.id = j["id"].Text(); r.name = detail::Capitals(j["name"].Text()); r.author = j["author"].Text(); r.description = j["description"].Text(); r.version = j["version"].Text(); r.paid = j["paid"].Flag(); r.boat = BoatId(r.id); r.report = detail::GetReport(j["report"]);
  for (const auto& name : j["looks"].list) if (r.looks.size() < glb::Limit::kLooks) r.looks.push_back(name.Text());
  auto body = akjb::Reader(l.Bytes()).Read(), skins = akjb::Reader(l.Bytes()).Read();
  if (!body || !skins) return {};
  r.body = std::move(*body); r.skins = std::move(*skins);
  if (const auto b = l.Bytes(); files && l.good) r.surface = piece(b);
  const uint32_t w = l.Number(), h = l.Number();
  if (!l.good || w > 4096 || h > 4096 || data.size() - l.at < size_t(w) * h * 4) return {};
  r.photo = texture::Image(int(w), int(h), {});
  std::memcpy(r.photo.pixels.data(), data.data() + l.at, size_t(w) * h * 4);
  l.at += size_t(w) * h * 4;
  if (files) for (uint32_t n = l.Number(); n && l.good; --n) { const auto type = l.Text(), name = l.Text(); const auto b = l.Bytes(); if (l.good) r.files[type + "/" + name] = piece(b); }
  return l.good ? std::optional(std::move(r)) : std::nullopt;
}

inline texture::Image Fit(const texture::Image& in, int w, int h) {  // the middle of a picture, in another size
  texture::Image out(w, h, {});
  if (!in.width || !in.height) return out;
  const float k = std::min(float(in.width) / w, float(in.height) / h), x0 = (in.width - w * k) / 2, y0 = (in.height - h * k) / 2;
  const int n = std::clamp(int(std::ceil(k)), 1, 8);
  for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
    int c[4] = {};
    for (int j = 0; j < n; ++j) for (int i = 0; i < n; ++i) {
      const auto& p = in.At(std::clamp(int(x0 + (x + (i + 0.5f) / n) * k), 0, in.width - 1), std::clamp(int(y0 + (y + (j + 0.5f) / n) * k), 0, in.height - 1));
      c[0] += p.r; c[1] += p.g; c[2] += p.b; c[3] += p.a;
    }
    const int all = n * n;
    out.At(x, y) = {uint8_t(c[0] / all), uint8_t(c[1] / all), uint8_t(c[2] / all), uint8_t(c[3] / all)};
  }
  return out;
}

// ---- the folder --------------------------------------------------------------------------------------------------
class Store {
 public:
  using Progress = std::function<void(const std::string& name, size_t done, size_t all)>;
  void Open(const fs::path& folder, const fs::path& data, pack::Game* game, glb::Decode decode) {
    std::lock_guard guard(work_);
    folder_ = folder; data_ = data; game_ = game; decode_ = std::move(decode);
    registry_ = detail::ReadJson(data_ / "registry.json");
    if (registry_.kind != json::Value::kMap) registry_ = json::Value::Map();
  }
  const fs::path& Folder() const { return folder_; }
  // Empty when it is there and can be written.
  std::string Prepare() {
    std::error_code ec;
    fs::create_directories(folder_, ec);
    if (!fs::is_directory(folder_, ec)) return "folder-create";
    const auto probe = folder_ / ".hth-test";
    { std::ofstream out(probe, std::ios::binary); out << 1; if (!out.flush()) return "folder-write"; }
    fs::remove(probe, ec);
    return {};
  }
  std::vector<Item> Items() { std::lock_guard guard(lock_); return items_; }
  // Why one more boat cannot come in, or nothing. A new version of one that is here always can.
  size_t most = Limits::kBoats;
  std::string Room(const std::string& id) {
    std::set<std::string> ids;
    for (const auto& i : Items()) if (i.error.empty()) ids.insert(i.about.id);
    return ids.contains(id) || ids.size() < most ? "" : "mod-full";
  }
  unsigned Turn() const { return turn_; }  // changes when Items does
  // Looks at the folder and builds what is new. Everything is published at the end, at once.
  void Scan(const Progress& progress = {}, const std::atomic<bool>* stop = nullptr) {
    std::lock_guard guard(work_);
    std::error_code ec;
    std::vector<fs::path> zips;
    for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec))
      if (it->is_regular_file(ec) && detail::Small(detail::Utf(it->path().extension())) == ".zip") zips.push_back(it->path());
    std::sort(zips.begin(), zips.end());
    if (zips.size() > 256) zips.resize(256);
    std::vector<Item> items(zips.size());
    Each(zips.size(), [&](size_t i) { if (!stop || !*stop) items[i] = Identify(zips[i]); });
    if (stop && *stop) return;
    // One of each id.
    std::map<std::string, std::vector<size_t>> by;
    for (size_t i = 0; i < items.size(); ++i) if (items[i].error.empty()) by[items[i].about.id].push_back(i);
    std::map<std::string, std::string> boats;
    std::vector<size_t> build;
    std::vector<uint8_t> twice(items.size());
    // More than the limit, put in the folder by hand: those that came last stay out, with the reason.
    if (by.size() > most) {
      std::vector<std::pair<fs::file_time_type, std::string>> age;
      for (const auto& [id, all] : by) {
        auto first = fs::file_time_type::max();
        for (const size_t i : all) { std::error_code none; if (const auto t = fs::last_write_time(items[i].from, none); !none) first = std::min(first, t); }
        age.emplace_back(first, id);
      }
      std::sort(age.begin(), age.end());
      for (size_t k = most; k < age.size(); ++k) {
        for (const size_t i : by[age[k].second]) { items[i].state = State::kError; items[i].error = "mod-full"; }
        by.erase(age[k].second);
      }
    }
    for (auto& [id, all] : by) {
      const auto picked = registry_["picks"][id].Text();
      size_t best = all[0];
      for (const size_t i : all) {
        const bool a = items[i].about.sha == picked, b = items[best].about.sha == picked;
        if (a != b ? a : Compare(items[i].about.version, items[best].about.version) > 0) best = i;
      }
      for (const size_t i : all) {
        items[i].state = State::kOther;
        twice[i] = i != best && items[i].about.sha == items[best].about.sha;
        if (twice[i]) items[best].copies.push_back(items[i].file);
      }
      auto& mine = items[best];
      if (const auto [it, fresh] = boats.emplace(mine.boat, id); !fresh) { mine.state = State::kError; mine.error = "id-taken"; continue; }
      mine.state = Off(id) ? State::kOff : State::kReady;
      build.push_back(best);
    }
    std::atomic<size_t> done = 0;
    Each(build.size(), [&](size_t k) {
      if (stop && *stop) return;
      auto& item = items[build[k]];
      if (progress) progress(item.about.name, done, build.size());
      Prepare(item);
      ++done;
      if (progress) progress(item.about.name, done, build.size());
    });
    if (stop && *stop) return;
    for (size_t i = items.size(); i-- > 0;) if (twice[i]) items.erase(items.begin() + ptrdiff_t(i));
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return detail::Small(a.about.name) < detail::Small(b.about.name); });
    SaveRegistry();
    Sweep(items);
    std::lock_guard publish(lock_);
    items_ = std::move(items);
    ++turn_;
  }
  // The boats for the game, whole.
  std::vector<Ready> Boats() {
    std::vector<Ready> out;
    for (const auto& i : Items())
      if (i.state == State::kReady || i.state == State::kReview) if (auto r = mods::Open(data_ / "cache" / detail::Path(i.build), true, true)) { r->photo = {}; out.push_back(std::move(*r)); }
    return out;
  }
  std::optional<Ready> Boat(const Item& i, bool files = true) { return i.build.empty() ? std::nullopt : mods::Open(data_ / "cache" / detail::Path(i.build), files); }

  // What the player does. Each one needs a Scan after it.
  void SetOff(const std::string& id, bool off) { std::lock_guard guard(work_); Switch(id, off); SaveRegistry(); }
  void Pick(const std::string& id, const std::string& sha) { std::lock_guard guard(work_); Table("picks", id, sha); SaveRegistry(); }
  void PickModel(const std::string& sha, const std::string& model) { std::lock_guard guard(work_); Table("models", sha, model); SaveRegistry(); }
  // A model that brought no id is a new version of a boat that is here: it keeps the garage of that one.
  // With its own id it is a boat apart again.
  static std::string OwnId(const About& a) { return "local." + a.content.substr(0, 16); }
  void Join(const About& a, const std::string& id) { std::lock_guard guard(work_); Table("links", a.content, id); Table("picks", id, a.sha); SaveRegistry(); }
  Plan Fix(const std::string& boat) { Plan p; ReadFix(detail::ReadJson(data_ / "fix" / (boat + ".json")), p); return p; }
  void SetFix(const std::string& boat, const Plan& plan) {
    const auto v = WriteFix(plan);
    std::error_code ec;
    fs::create_directories(data_ / "fix", ec);
    if (v.list.empty()) fs::remove(data_ / "fix" / (boat + ".json"), ec);
    else update::WriteDurable(data_ / "fix" / (boat + ".json"), json::Write(v) + "\n");
  }
  // Puts a ZIP in the folder, checked whole first. `want`, `version`: what it has to say it is, or empty. What was there is kept in old.
  // Returns why not, or nothing.
  std::string Install(const fs::path& zip, const std::string& want, std::string* id = nullptr, const std::string& version = {}) {
    std::lock_guard guard(work_);
    if (const auto e = Prepare(); !e.empty()) return e;
    auto item = Identify(zip);
    if (id) *id = item.about.id;
    if (!item.error.empty()) return item.error;
    if ((!want.empty() && item.about.id != want) || (!version.empty() && Compare(item.about.version, version))) return "mod-other";
    if (const auto e = Room(item.about.id); !e.empty()) return e;
    item.state = State::kReady;
    Prepare(item);
    if (item.state == State::kError) return item.error;
    std::error_code ec;
    const auto to = folder_ / detail::Path(FileName(item.about));
    auto temporary = to;
    temporary += ".part";
    if (!fs::copy_file(zip, temporary, fs::copy_options::overwrite_existing, ec)) return "folder-write";
    // The other versions of the same boat leave the folder.
    if (item.about.declared)
      for (const auto& i : Items()) if (i.about.id == item.about.id && i.about.sha != item.about.sha) Aside(i);
    if (fs::exists(to, ec) && update::Hash(update::Slurp(to).data(), size_t(fs::file_size(to, ec))) != item.about.sha) Away(to, item.boat);
    fs::rename(temporary, to, ec);
    if (ec) { fs::remove(temporary, ec); return "folder-write"; }
    registry_.kind = json::Value::kMap;
    Untable("picks", item.about.id);
    Untable("removed", item.boat);
    SaveRegistry();
    return {};
  }
  // Its ZIP goes, with the older version kept of it. What the player did with it stays (corrections, garage, points), and so
  // does its name in the list of the removed; with `all`, nothing at all.
  std::string Remove(const Item& item, bool all) {
    std::lock_guard guard(work_);
    std::error_code ec;
    bool other = false;  // another version of it is in the folder
    const auto drop = [&](const Item& i) {
      for (const auto& copy : i.copies) fs::remove(folder_ / detail::Path(copy), ec);
      const auto zip = folder_ / detail::Path(i.file);
      fs::remove(zip, ec);
      return !fs::exists(zip, ec);
    };
    if (!drop(item)) return "folder-write";
    if (item.boat.empty()) return {};
    for (const auto& i : Items()) if (i.boat == item.boat && i.file != item.file) { if (!all) other = true; else if (!drop(i)) return "folder-write"; else Untable("models", i.about.sha); }
    if (other) return {};
    fs::remove(data_ / "old" / (item.boat + ".zip"), ec);
    Switch(item.about.id, false);
    if (all) Untable("models", item.about.sha), Untable("links", item.about.content);
    else {
      const auto& a = item.about;
      auto m = json::Value::Map();
      m.Put("id", json::Value::Of(a.id)).Put("name", json::Value::Of(a.name)).Put("version", json::Value::Of(a.version)).Put("author", json::Value::Of(a.author)).Put("description", json::Value::Of(a.description));
      auto t = registry_["removed"].kind == json::Value::kMap ? registry_["removed"] : json::Value::Map();
      t.Put(item.boat, std::move(m));
      registry_.Put("removed", std::move(t));
    }
    if (all) return Forget(item.boat, item.about.id);
    SaveRegistry();
    return {};
  }
  // A boat that was taken out of the selection, now for good.
  std::string Forget(const std::string& boat, const std::string& id) {
    std::lock_guard guard(work_);
    std::error_code ec;
    if (!boat.starts_with("Mod_")) return {};
    fs::remove(data_ / "old" / (boat + ".zip"), ec);
    fs::remove(data_ / "fix" / (boat + ".json"), ec);
    Untable("removed", boat); Untable("picks", id);
    if (auto links = registry_["links"]; links.kind == json::Value::kMap) {
      for (const auto& key : registry_["links"].keys) if (links[key].text == id) links.Drop(key);
      registry_.Put("links", std::move(links));
    }
    SaveRegistry();
    std::ofstream out(data_ / "forget.txt", std::ios::app | std::ios::binary);
    out << boat << "\n";
    return out.flush() ? "" : "folder-write";
  }
  Item See(const fs::path& zip) { std::lock_guard guard(work_); return Identify(zip); }  // to look at a boat that is not installed
  bool HasOld(const std::string& boat) const { std::error_code ec; return fs::is_regular_file(data_ / "old" / (boat + ".zip"), ec); }
  // The version kept aside takes the place of the one in use.
  std::string Back(const std::string& boat) {
    const auto old = data_ / "old" / (boat + ".zip"), copy = data_ / "old" / (boat + ".back.zip");
    std::error_code ec;
    fs::rename(old, copy, ec);
    if (ec) return "folder-write";
    const auto e = Install(copy, "");
    if (e.empty()) fs::remove(copy, ec); else fs::rename(copy, old, ec);
    return e;
  }
  // Taken out of the selection: what they were. The ZIP has to come from somewhere again.
  std::vector<std::pair<std::string, About>> Gone() {
    std::lock_guard guard(work_);
    std::vector<std::pair<std::string, About>> out;
    std::set<std::string> here;
    for (const auto& i : Items()) here.insert(i.boat);
    const auto& t = registry_["removed"];
    for (size_t i = 0; i < t.keys.size(); ++i) if (!here.contains(t.keys[i])) {
      About a;
      const auto& v = t.list[i];
      a.id = v["id"].Text(); a.name = detail::Capitals(detail::Clean(v["name"].Text(), 40)); a.version = detail::Clean(v["version"].Text("1.0.0"), 24); a.author = detail::Clean(v["author"].Text(), 60); a.description = detail::Clean(v["description"].Text(), 240);
      if (!a.name.empty()) here.insert(t.keys[i]), out.push_back({t.keys[i], std::move(a)});
    }
    std::error_code ec;  // versions before 27/12/2026 kept the ZIP of a removed boat here
    for (fs::directory_iterator it(data_ / "old", ec), end; !ec && it != end; it.increment(ec)) {
      const auto boat = detail::Utf(it->path().stem());
      if (it->path().extension() == ".zip" && !boat.ends_with(".back") && !here.contains(boat)) if (auto a = Look(it->path(), ""); a.error.empty()) out.push_back({boat, std::move(a)});
    }
    return out;
  }

 private:
  void Switch(const std::string& id, bool off) {
    auto list = json::Value::List();
    for (const auto& v : registry_["off"].list) if (v.text != id) list.list.push_back(v);
    if (off) list.list.push_back(json::Value::Of(id));
    registry_.Put("off", std::move(list));
  }
  void Untable(const char* name, const std::string& key) { if (auto t = registry_[name]; t.kind == json::Value::kMap) { t.Drop(key); registry_.Put(name, std::move(t)); } }
  // Out of the folder, for another version to take its place; it can come back.
  bool Aside(const Item& item) {
    std::error_code ec;
    for (const auto& copy : item.copies) fs::remove(folder_ / detail::Path(copy), ec);
    return Away(folder_ / detail::Path(item.file), item.boat);
  }
  // What was built of a ZIP that is no longer here.
  void Sweep(const std::vector<Item>& items) {
    std::error_code ec;
    if (!fs::is_directory(folder_, ec)) return;
    std::set<std::string> used;
    for (const auto& i : items) used.insert(i.about.sha.substr(0, 20));
    std::vector<fs::path> gone;
    for (fs::directory_iterator it(data_ / "cache", ec), end; !ec && it != end; it.increment(ec)) if (!used.contains(detail::Utf(it->path().filename()))) gone.push_back(it->path());
    for (const auto& g : gone) fs::remove_all(g, ec);
  }
  static void Each(size_t count, const std::function<void(size_t)>& work) {
    std::atomic<size_t> next = 0;
    std::vector<std::thread> threads;
    const size_t n = std::min<size_t>({count, 4, std::max(1u, std::thread::hardware_concurrency() / 2)});
    const auto run = [&] { for (size_t i; (i = next++) < count;) work(i); };
    for (size_t k = 1; k < n; ++k) threads.emplace_back(run);
    run();
    for (auto& t : threads) t.join();
  }
  static std::string FileName(const About& a) {
    std::string out;
    for (const char c : a.declared ? a.id : a.name + "-" + a.content.substr(0, 8)) out += std::isalnum(uint8_t(c)) || c == '.' || c == '-' || c == '_' ? c : '_';
    return out.substr(0, 120) + ".zip";
  }
  bool Off(const std::string& id) const { for (const auto& v : registry_["off"].list) if (v.text == id) return true; return false; }
  void Table(const char* name, const std::string& key, const std::string& value) {
    auto t = registry_[name].kind == json::Value::kMap ? registry_[name] : json::Value::Map();
    t.Put(key, json::Value::Of(value));
    registry_.Put(name, std::move(t));
  }
  void SaveRegistry() {
    std::error_code ec;
    fs::create_directories(data_, ec);
    const auto text = json::Write(registry_) + "\n";
    if (text == saved_) return;
    try { update::WriteDurable(data_ / "registry.json", text); saved_ = text; } catch (const std::exception&) {}
  }
  bool Away(const fs::path& zip, const std::string& boat) {
    std::error_code ec;
    fs::create_directories(data_ / "old", ec);
    const auto to = data_ / "old" / detail::Path(boat + ".zip");
    fs::copy_file(zip, to, fs::copy_options::overwrite_existing, ec);  // MODS may be on another disk
    if (ec) return false;
    fs::remove(zip, ec);
    return !ec;
  }
  // The ZIP, by its content. A file still being copied is waited for.
  Item Identify(const fs::path& zip) {
    Item item;
    item.from = zip;
    item.file = detail::Utf(zip.filename());
    std::error_code ec;
    uint64_t size = fs::file_size(zip, ec);
    for (int tries = 0; tries < 40; ++tries) {
      const auto age = fs::file_time_type::clock::now() - fs::last_write_time(zip, ec);
      if (ec || age > std::chrono::seconds(2) || age < std::chrono::seconds(-2)) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(250));
      const auto now = fs::file_size(zip, ec);
      if (now == size && tries) break;
      size = now;
    }
    item.bytes = size;
    if (ec || size > Limits::kZip) { item.error = item.about.error = ec ? "zip-damaged" : "zip-too-big"; item.about.name = detail::Utf(zip.stem()); return item; }
    std::string text;
    try { text = update::Slurp(zip); } catch (const std::exception&) {}
    const auto sha = update::Hash(text.data(), text.size());
    text = {};
    item.about = Look(zip, registry_["models"][sha].Text());
    item.about.sha = sha;
    if (item.about.name.empty()) item.about.name = detail::Utf(zip.stem());
    if (const auto link = registry_["links"][item.about.content].Text(); !link.empty() && !item.about.declared && detail::Id(link)) item.about.id = link;
    item.error = item.about.error;
    if (item.about.id.empty()) return item;
    item.about.plan.id = item.about.id;
    item.boat = BoatId(item.about.id);
    item.old = HasOld(item.boat);
    return item;
  }
  // Finds or makes its .boat.
  void Prepare(Item& item) {
    auto plan = item.about.plan;
    const auto fix = detail::ReadJson(data_ / "fix" / (item.boat + ".json"));
    ReadFix(fix, plan);
    item.corrected = fix.kind == json::Value::kMap;
    const auto how = json::Write(WriteFix(plan)) + item.about.id + item.about.model + std::to_string(kBuilder) + "." + std::to_string(kReader);
    const auto key = update::Hash(how.data(), how.size()).substr(0, 12);
    const auto name = item.about.sha.substr(0, 20) + "/" + key;
    const auto file = data_ / "cache" / (name + ".boat"), bad = data_ / "cache" / (name + ".why");
    std::error_code ec;
    std::optional<Ready> r;
    if (fs::is_regular_file(file, ec)) r = mods::Open(file, false);
    if (!r) {
      if (const auto why = fs::is_regular_file(bad, ec) ? update::Slurp(bad) : std::string(); !why.empty()) { item.state = State::kError; item.error = why; return; }
      if (!game_ || !game_->Ready()) { item.state = State::kError; item.error = "no-game"; return; }
      std::vector<uint8_t> model, photo;
      const auto again = Look(item.from, registry_["models"][item.about.sha].Text(), &model, &photo);
      std::string error = again.error;
      std::optional<Built> built;
      try {
        if (error.empty()) if (const auto scene = glb::Read(model, decode_, error, Beside(item.from, item.about.model))) built = Build(*scene, plan, *game_, item.about.sha.substr(0, 10) + key.substr(0, 6), error);
      } catch (const std::exception&) { error = "mod-memory"; }
      fs::create_directories(file.parent_path(), ec);
      if (!built) {
        if (error != "mod-memory" && error != "mod-game-files" && error != "zip-damaged") try { update::WriteDurable(bad, error); } catch (const std::exception&) {}
        item.state = State::kError; item.error = error.empty() ? "glb-damaged" : error;
        return;
      }
      texture::Image picture;
      if (!photo.empty()) if (const auto p = decode_(photo); p && p->width > 8) picture = Fit(*p, 480, 270);
      if (!picture.width) picture = Portrait(*built);
      try { update::WriteDurable(file, Pack(*built, item.about, picture)); } catch (const std::exception&) { item.state = State::kError; item.error = "folder-write"; return; }
      r = mods::Open(file, false);
      if (!r) { item.state = State::kError; item.error = "folder-write"; return; }
    }
    item.build = name + ".boat";
    item.notes = r->report.notes; item.shape = r->report.shape; item.looks = r->looks; item.wears = r->report.wears; item.size = r->report.high - r->report.low; item.jets = int(r->report.jets.size()); item.triangles = r->report.triangles;
    if (item.state == State::kReady && r->report.Review()) item.state = State::kReview;
  }
 public:
  // The boat as a plan would make it, without keeping anything: for the screen that corrects it. Slow.
  std::optional<Built> Try(const Item& item, const Plan& plan, std::string& error) {
    std::vector<uint8_t> model;
    error = Look(item.from, item.about.model, &model).error;
    if (error.empty() && (!game_ || !game_->Ready())) error = "no-game";
    try {
      if (error.empty()) if (const auto scene = glb::Read(model, decode_, error, Beside(item.from, item.about.model))) return Build(*scene, plan, *game_, "view", error);
    } catch (const std::exception&) { error = "mod-memory"; }
    return {};
  }
  static texture::Image Portrait(const Built& b) {  // three quarters, on the blue of the launcher
    const render::Scene scene{&b.shape, &b.sheet, {}, {}};
    const Vec middle = (b.report.low + b.report.high) * 0.5f;
    const float k = std::max(1.0f, (b.report.high.y - b.report.low.y) / 7.6f);
    render::Camera c{middle + Vec{5.6f, 7.2f, 3.1f} * k, middle, 32};
    auto shot = render::Draw(scene, c, 960, 540).image;
    for (int y = 0; y < shot.height; ++y) for (int x = 0; x < shot.width; ++x) if (auto& p = shot.At(x, y); p.a < 255) {
      const int g = y * 34 / shot.height, a = p.a;
      p = {uint8_t((p.r * a + (16 + g / 2) * (255 - a)) / 255), uint8_t((p.g * a + (34 + g) * (255 - a)) / 255), uint8_t((p.b * a + (58 + g * 3 / 2) * (255 - a)) / 255), 255};
    }
    return texture::Half(shot);
  }

 private:
  fs::path folder_, data_;
  pack::Game* game_ = nullptr;
  glb::Decode decode_;
  json::Value registry_;
  std::string saved_;
  std::recursive_mutex work_;
  std::mutex lock_;
  std::vector<Item> items_;
  std::atomic<unsigned> turn_ = 0;
};
inline Store& Mine() { static Store store; return store; }
}  // namespace ht::mods
