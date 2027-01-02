#pragma once
// A boat opened from the packs, and its sheet with a design on it. For the garage (ht_boat_paint.h) and the launcher.
#include <rex/logging.h>

#include "ht_pack.h"
#include "ht_render.h"
#include "ht_stickers.h"

namespace ht::paint {
// All that is needed to paint a boat, read once from the packs.
struct Boat {
  pack::Boat about;
  model::Model model, wide;
  std::map<std::string, Image> skins;      // by the name of their texture
  std::map<std::string, Palette> palettes;
  std::vector<uint8_t> surface;
  bool own = false;                        // a mod: each side has its own place on its sheet from the start
  std::map<std::string, model::Model> worn;  // the skins with pieces of their own, by the name of their texture
  const model::Model& Model(const std::string& texture, bool twice = false) const { const auto it = worn.find(texture); return it != worn.end() ? it->second : twice ? wide : model; }
  const model::Model& Worn(const std::string& skin) const {  // the shape with that skin on: some bring pieces of their own
    for (const auto& s : about.skins) if (s.id == skin) return Model(s.diffuse);
    return model;
  }
  const Image* Base(const std::string& texture) const { const auto it = skins.find(texture); return it == skins.end() ? nullptr : &it->second; }
};
// What is paint on the sheet of a mod (ht_mods.h); nothing for the boats of the game.
inline std::optional<std::vector<uint8_t>> (*OwnSurface)(const std::string& boat) = nullptr;
// Skins of a mod with pieces or a turbo of their own have their own files: which ones, 0 for those of the boat (ht_mods.h).
inline int (*OwnSet)(const std::string& boat, const std::string& skin) = nullptr;
inline bool OwnFile(const std::string& path) { return path.starts_with("Rw/B/"); }
inline std::string InSet(const std::string& path, int set) {  // "Rw/B/x/0" to "Rw/B/x/2/0"
  const auto cut = path.rfind('/');
  return set && OwnFile(path) && std::count(path.begin(), path.end(), '/') == 3 && cut + 2 == path.size() ? path.substr(0, cut + 1) + std::to_string(set) + path.substr(cut) : path;
}
inline std::string LikeOf(const std::string& path) { return OwnFile(path) ? "Boats/Banshee" : path; }
inline std::vector<pack::Boat>& Catalogue() { static std::vector<pack::Boat> boats; return boats; }
struct Kept { std::mutex lock; std::vector<std::pair<std::string, std::shared_ptr<const Boat>>> boats; };  // the last two: about 25 MB each
inline Kept& Recent() { static Kept kept; return kept; }
inline void Forget() { auto& k = Recent(); std::lock_guard guard(k.lock); k.boats.clear(); Catalogue().clear(); }  // the mods are others now (launcher)
inline std::shared_ptr<const Boat> Open(const std::string& id) {
  auto& [lock, kept] = Recent();
  std::lock_guard guard(lock);
  for (auto& [name, boat] : kept) if (name == id) return boat;
  if (Catalogue().empty()) Catalogue() = pack::Boats(pack::Files());
  const auto it = std::find_if(Catalogue().begin(), Catalogue().end(), [&](auto& b) { return b.id == id; });
  std::shared_ptr<Boat> boat;
  if (it != Catalogue().end())
    if (auto m = model::Model::Read(pack::Files().Read("AkAnimatedModelAsset", it->model), true)) {
      boat = std::make_shared<Boat>();
      boat->about = *it;
      boat->model = std::move(*m);
      const auto mask = OwnSurface ? OwnSurface(id) : std::nullopt;
      boat->own = mask.has_value();
      boat->wide = mask ? boat->model : Widen(boat->model);
      for (const auto& s : it->skins)
        if (!s.diffuse.empty() && !boat->skins.count(s.diffuse)) if (auto i = texture::Read(pack::Files().Read("AkTextureAsset", s.diffuse))) boat->skins.emplace(s.diffuse, std::move(*i));
      if (boat->own && OwnSet) for (const auto& s : it->skins)
        if (const int set = OwnSet(id, s.id); set && !s.diffuse.empty() && !boat->worn.count(s.diffuse))
          if (auto own = model::Model::Read(pack::Files().Read("AkAnimatedModelAsset", InSet(it->model, set)), true)) boat->worn.emplace(s.diffuse, std::move(*own));
      std::vector<const Image*> all;
      for (auto& [name, i] : boat->skins) if (all.empty() || (i.width == all[0]->width && i.height == all[0]->height)) all.push_back(&i);
      if (all.empty()) boat.reset();
      else {
        boat->surface = mask && mask->size() == all[0]->pixels.size() ? *mask : Surface(all);
        const auto seen = render::Seen(boat->model);
        for (auto& [name, i] : boat->skins) if (i.width == all[0]->width && i.height == all[0]->height) boat->palettes[name] = Colours(i, boat->surface, seen);
      }
    }
  if (!boat) REXLOG_ERROR("[ht-paint] {} cannot be opened: {} of {}", id, it == Catalogue().end() ? "unknown" : it->model + ", " + std::to_string(it->skins.size()) + " skins", Catalogue().size());
  if (kept.size() > 1) kept.erase(kept.begin());
  kept.push_back({id, boat});
  return boat;
}
// The sheet of a design. `wide`: each side its own; `times`: how much finer than the one of the game.
inline Image Bake(const Boat& boat, const std::string& texture, const Design& design, bool wide, int times) {
  const Image* base = boat.Base(texture);
  if (!base) return {};
  const auto palette = boat.palettes.find(texture);
  Image sheet = palette == boat.palettes.end() ? *base : Recolour(*base, boat.surface, palette->second, design);
  if (!design.stickers.empty()) sheet = Enlarge(sheet, boat.own ? 1 : times);
  if (wide && !boat.own) sheet = Twice(sheet);
  Stick(sheet, boat.Model(texture, wide), design.stickers, [](const Sticker& s) { return stickers::Get(s); });
  return sheet;
}
// A picture of the boat with its sheet, from the side of the bow.
inline Image Shown(const Boat& boat, const Image& sheet, bool wide, float yaw, int width, int height, bool fit = false, const std::string& texture = {}) {
  const auto& m = boat.Model(texture, wide);
  model::Vec low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
  for (const auto& v : m.vertices) { low = {std::min(low.x, v.at.x), std::min(low.y, v.at.y), std::min(low.z, v.at.z)}; high = {std::max(high.x, v.at.x), std::max(high.y, v.at.y), std::max(high.z, v.at.z)}; }
  const auto size = high - low;
  const float turn = yaw * .01745329f, pitch = .38f;
  render::Camera c;
  c.fov = 28; c.target = (low + high) * .5f;
  c.eye = c.target + model::Vec{std::sin(turn) * std::cos(pitch), std::cos(turn) * std::cos(pitch), std::sin(pitch)} * (std::sqrt(model::Dot(size, size)) * .5f / std::tan(c.fov * .5f * .01745329f) * .62f);
  if (fit && width > 0 && height > 0) {
    // Keep the usual zoom unless a vertex would leave the preview at this angle.
    const render::View view(c, width, height);
    float distance = model::Dot(c.target - c.eye, view.ahead);
    for (const auto& v : m.vertices) {
      const auto p = v.at - c.target;
      const float x = std::abs(model::Dot(p, view.right)) / view.cx;
      const float y = std::abs(model::Dot(p, view.up)) / view.cy;
      distance = std::max(distance, view.scale * std::max(x, y) / .94f - model::Dot(p, view.ahead));
    }
    c.eye = c.target - view.ahead * distance;
  }
  return render::Draw({&m, &sheet, {}, {}}, c, width, height, 2).image;
}
inline Image Shown(const Boat& boat, const std::string& texture, const Design& design, float yaw, int width, int height) {
  const bool wide = !design.stickers.empty();
  const auto sheet = Bake(boat, texture, design, wide, 2);
  return sheet.width ? Shown(boat, sheet, wide, yaw, width, height, false, texture) : Image{};
}
}  // namespace ht::paint
