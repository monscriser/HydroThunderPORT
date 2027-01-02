#pragma once
// Reads files out of the packs of the game (Base.apf and the DLC's Pack01.apf), for the launcher and for the garage. The
// packs are never written. A pack: "AKPF", version 5, where its table is, how many files; the table has the name, the
// place, the size, the packed size, a version, the CRC of the file and whether it is packed (LZX, blocks of 32 KB).
#include <rex/system/lzx.h>

#include <algorithm>
#include <bit>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "ht_own_skins.h"
#include "ht_akjb.h"
#include "ht_balance.h"
#include "ht_upgrades.h"

namespace ht::pack {
using Bytes = std::vector<uint8_t>;
inline uint32_t Word(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

class Pack {
 public:
  explicit Pack(const std::filesystem::path& file) : in_(file, std::ios::binary) {
    uint8_t head[16];
    if (!Get(0, head, 16) || std::memcmp(head, "AKPF", 4) || Word(head + 4) != 5) return;
    const uint32_t count = Word(head + 12);
    in_.seekg(Word(head + 8));
    for (uint32_t i = 0; i < count && i < 200000; ++i) {
      uint8_t n[4], v[24];
      if (!in_.read(reinterpret_cast<char*>(n), 4) || Word(n) > 1024) return;
      std::string name(Word(n), '\0');
      if (!in_.read(name.data(), std::streamsize(name.size())) || !in_.read(reinterpret_cast<char*>(v), 24)) return;
      files_[name] = {Word(v), Word(v + 4), Word(v + 8), (Word(v + 20) & 1) != 0};
    }
  }
  explicit operator bool() const { return !files_.empty(); }
  bool Has(const std::string& name) const { return files_.count(name) != 0; }
  // Empty when it is not there or is damaged.
  Bytes Read(const std::string& name) {
    const auto it = files_.find(name);
    if (it == files_.end() || it->second.size > (64u << 20) || it->second.packed > (64u << 20)) return {};
    Bytes in(it->second.packed);
    if (!Get(it->second.at, in.data(), in.size())) return {};
    if (!it->second.lzx) return in;
    Bytes raw, out(it->second.size);
    raw.reserve(in.size());
    for (size_t at = 0; at + 2 <= in.size();) {
      size_t size;
      if (in[at] == 0xFF) {
        if (at + 5 > in.size()) return {};
        size = size_t(in[at + 3]) << 8 | in[at + 4]; at += 5;
      } else { size = size_t(in[at]) << 8 | in[at + 1]; at += 2; }
      if (!size) break;
      if (at + size > in.size()) return {};
      raw.insert(raw.end(), in.begin() + at, in.begin() + at + size);
      at += size;
    }
    if (lzx_decompress(raw.data(), raw.size(), out.data(), out.size(), 1u << 17, nullptr, 0)) return {};
    return out;
  }

 private:
  struct Entry { uint32_t at, size, packed; bool lzx; };
  bool Get(uint64_t at, uint8_t* to, size_t size) {
    in_.clear();
    in_.seekg(std::streamoff(at));
    return bool(in_.read(reinterpret_cast<char*>(to), std::streamsize(size)));
  }
  std::ifstream in_;
  std::map<std::string, Entry> files_;
};

// The base and the DLC as one.
class Game {
 public:
  void Open(const std::filesystem::path& base, const std::filesystem::path& dlc) {
    std::lock_guard guard(lock_);
    packs_.clear();
    std::error_code ec;
    for (const auto& file : {base, dlc})
      if (std::filesystem::is_regular_file(file, ec)) if (auto p = std::make_unique<Pack>(file); *p) packs_.push_back(std::move(p));
  }
  bool Ready() const { return !packs_.empty(); }
  // Files and entries of the mods, which are in no pack (ht_mods.h). Set once, before the game starts.
  std::function<std::optional<Bytes>(const std::string& name, bool whole)> more;  // not whole: only whether it is there
  std::function<void(const std::string& database, akjb::Value& entries)> amend;
  bool Has(const std::string& name) {
    std::lock_guard guard(lock_);
    return (more && more(name, false)) || std::any_of(packs_.begin(), packs_.end(), [&](auto& p) { return p->Has(name); });
  }
  Bytes Read(const std::string& name) {
    std::lock_guard guard(lock_);
    if (more) if (auto b = more(name, true)) return std::move(*b);
    for (auto& p : packs_) if (p->Has(name)) return p->Read(name);
    return {};
  }
  Bytes Read(const std::string& type, const std::string& name) { return Read(type + "/" + name); }
  // A database: the entries of every pack.
  akjb::Value Database(const std::string& name) {
    std::lock_guard guard(lock_);
    auto all = akjb::Value::Map();
    for (auto& p : packs_) {
      const auto data = p->Read("AkDBAsset/" + name);
      if (data.size() < 8) continue;
      auto tree = akjb::Reader(std::span(data).subspan(4)).Read();
      if (auto* entries = tree ? tree->Find("AkDBAsset") : nullptr)
        for (auto& [key, value] : entries->map) {
          auto* have = all.Find(key);  // one list in both (UnlockDB): the items of the DLC follow those of the base
          if (have && !have->list.empty() && !value.list.empty()) have->list.insert(have->list.end(), value.list.begin(), value.list.end());
          else all.Set(key, std::move(value));
        }
    }
    if (amend) amend(name, all);
    return all;
  }

 private:
  std::mutex lock_;
  std::vector<std::unique_ptr<Pack>> packs_;
};
inline Game& Files() { static Game game; return game; }

// The boats of the game and their skins.
struct Skin { std::string id, text, diffuse, gloss; };
struct Boat { std::string id, model, lod1, lod2; std::vector<Skin> skins; };
inline std::string TextOf(akjb::Value* v) { return v && v->kind == akjb::Value::kString ? v->text : std::string(); }
inline std::vector<Boat> Boats(Game& game) {
  std::vector<Boat> boats;
  auto bodies = game.Database("BoatBodyDB"), skins = game.Database("BoatSkinDB"), options = akjb::Value::Map();
  for (auto& [id, body] : bodies.map) {
    Boat b{id, TextOf(body.Find("Model Asset")), TextOf(body.Find("LOD 1 Model Asset")), TextOf(body.Find("LOD 2 Model Asset")), {}};
    for (auto& [skin, entry] : skins.map)
      if (skin.starts_with(paint::FileName(id) + "Skin")) b.skins.push_back({skin, "BoatSkin_" + skin, TextOf(entry.At({"Textures", "DiffuseTexture"})), TextOf(entry.At({"Textures", "GlossTexture"}))});
    for (size_t i = 0, n = b.skins.size(); i < n; ++i)
      if (const auto s = b.skins[i]; !paint::OwnSkin(s.id) && !s.id.ends_with("Team")) for (int k = 0; k < paint::kOwn; ++k) b.skins.push_back({paint::OwnName(s.id, k), "", s.diffuse, s.gloss});
    boats.push_back(std::move(b));
  }
  return boats;
}
// The bars every boat comes with, for the limits of its upgrades, and what is behind them, for the balance of the races.
inline void ReadBars(Game& game, bool limits = true) {
  auto bodies = game.Database("BoatBodyDB");
  auto& all = upgrades::Factory();
  auto& known = balance::Boats();
  all.clear(); known.clear();
  const auto number = [](const akjb::Value* v) { return !v ? 0.0f : v->kind == akjb::Value::kFloat ? std::bit_cast<float>(uint32_t(v->bits)) : float(int32_t(v->bits)); };
  for (auto& [id, body] : bodies.map) {
    if (!body.Find("Class")) continue;  // the police and the like, which nobody drives
    upgrades::Bars bars{5, 5, 5, 5};
    static constexpr const char* kNames[] = {"TopSpeed", "Acceleration", "Handling", "AirControl"};
    for (size_t i = 0; i < bars.size(); ++i) if (const auto* v = body.At({"Stats", kNames[i]}); v && v->kind == akjb::Value::kInt) bars[i] = int(v->bits);
    if (limits) all[id] = bars;
    const auto group = TextOf(body.Find("Class"));
    const float mass = number(body.Find("Mass"));
    known[id] = {bars, group.empty() ? char(0) : group[0], number(body.At({"Engine", "Max Forward Speed"})), mass > 0 ? number(body.At({"Engine", "Max Thrust"})) / mass : 0};
  }
}
}  // namespace ht::pack
