#pragma once
// What the workshop of a mod has in common in the launcher (ht_mods_page.h) and in the game (ht_mods_menu.h): the turbo played,
// the jets drawn over the picture and what is kept of a correction.
#include <imgui.h>

#include "ht_mod_view.h"
#include "ht_mod_words.h"
#include "ht_wallet.h"

namespace ht::mods {
// The corrections of a boat over what its package says.
inline void Correct(const Plan& from, Plan& to) {
  if (from.turn >= 0) to.turn = from.turn;
  if (from.scale > 0) to.scale = from.scale;
  to.height = from.height;
  if (!from.shape.empty()) to.shape = from.shape;
  to.own_jets = from.own_jets; to.jets = from.jets;
}
inline Plan Untouched(const Item& item) { auto p = item.about.plan; p.id = item.about.id; return p; }
// Only what the player changed is kept, not what the package says already.
inline Plan Changes(const Plan& plan, const Plan& clean) {
  Plan fix;
  if (plan.turn != clean.turn) fix.turn = plan.turn;
  if (plan.scale != clean.scale) fix.scale = plan.scale;
  fix.height = plan.height;
  if (plan.shape != clean.shape) fix.shape = plan.shape;
  fix.own_jets = plan.own_jets; fix.jets = plan.jets;
  return fix;
}
inline std::string Text(const Plan& p) { return json::Write(WriteFix(p)); }

// "Sasuke - Legendary": a skin on a list.
inline std::string SkinTitle(const std::string& name, std::string_view tier, int lang) { const auto rare = TierName(tier, lang); return rare.empty() ? name : name.empty() ? rare : name + " - " + rare; }
// "5 skins, 150 to 450 credits each": the first one is free.
inline std::string SkinsLine(int n, bool paid, const std::vector<std::string>& tiers, int lang) {
  const auto say = [&](const char* pt, const char* en, const char* es) { return std::string(Say(pt, en, es, lang)); };
  std::string text = std::to_string(n) + say(" skins", " skins", " skins");
  if (!paid) return text + say(" grátis", ", free", " gratis");
  int low = 1 << 20, high = 0;
  for (int k = 2; k <= n; ++k) { const int p = wallet::SkinPrice(k, size_t(k) <= tiers.size() ? tiers[size_t(k) - 1] : std::string()); low = std::min(low, p); high = std::max(high, p); }
  return text + ", " + std::to_string(low) + (high > low ? say(" a ", " to ", " a ") + std::to_string(high) : std::string()) + say(" créditos cada", " credits each", " créditos cada una");
}
inline std::vector<std::string> Tiers(const std::vector<Wear>& wears) { std::vector<std::string> out; for (const auto& w : wears) out.push_back(w.tier); return out; }
// The same boat with the times of the turbo of one of its skins.
inline Report Worn(Report r, int skin) {
  if (skin >= 0 && size_t(skin) < r.wears.size()) { const auto& w = r.wears[size_t(skin)]; r.open = w.open; r.close = w.close; r.loop = w.loop; }
  return r;
}
// The turbo of a boat: opens, holds, closes. Its own loop, as in the game: it turns with energy in the tank, faster while it
// blows, and closes with the tank empty.
// The name of a bar (kSpecs) and its ten steps, leaning as those of the game do.
inline const char* BarName(int k, int lang) {
  static constexpr const char* kNames[5][3] = {{"Velocidade", "Speed", "Velocidad"}, {"Aceleração", "Acceleration", "Aceleración"}, {"Direção", "Handling", "Dirección"}, {"Ar", "Air", "Aire"}, {"Nitro", "Nitro", "Nitro"}};
  return Say(kNames[k], lang);
}
inline void DrawBar(ImDrawList* draw, ImVec2 at, float step, float high, int value) {
  for (int i = 0; i < 10; ++i) {
    const float x = at.x + step * float(i), lean = high * .5f, wide = step - high * .22f;
    draw->AddQuadFilled(ImVec2(x, at.y), ImVec2(x + wide, at.y), ImVec2(x + wide + lean, at.y + high), ImVec2(x + lean, at.y + high), i < value ? IM_COL32(255, 206, 44, 255) : IM_COL32(8, 30, 56, 190));
  }
}
inline std::string DownloadsLine(int n, int lang) {
  static constexpr const char* kMany[3] = {" downloads", " downloads", " descargas"};
  static constexpr const char* kOne[3] = {" download", " download", " descarga"};
  return std::to_string(n) + Say(n == 1 ? kOne : kMany, lang);
}
struct TurboPlay {
  double since = -1, until = -1;
  bool On() const { return since >= 0; }
  bool Blowing() const { return since >= 0 && until < 0; }
  void Toggle(const Report& r, double now) {
    if (since < 0) { since = now; until = -1; }
    else if (until < 0) until = std::max(now, since + r.open);
  }
  // Puts the moment in `look`; `rest`: how open it is when nothing plays. Returns whether there is a flame.
  bool Play(const Report& r, double now, float rest, Look3D& look) {
    const float opens = r.open > 0 ? r.open : .2f, closes = r.close > 0 ? r.close : opens;
    look.open = rest; look.looping = look.closing = 0;
    if (since < 0) return rest >= .98f;
    const float t = float(now - since);
    if (r.loop <= 0) {
      if (until < 0 || now < until) { look.open = std::min(1.f, t / opens); return true; }
      look.open = std::max(0.f, 1 - float(now - until) / closes);
      if (look.open <= 0) since = until = -1;
      return false;
    }
    const float calm = .9f;
    const auto place = [&] { const float u = std::max(0.f, t - opens); return std::fmod(u < calm ? u : calm + (u - calm) * kBlowFaster, r.loop); };
    if (until < 0 || now < until) {
      look.open = std::min(1.f, t / opens);
      if (t >= opens) { look.looping = 1; look.loop = place(); }
      return t >= opens + calm;
    }
    const float c = float(now - until);
    look.looping = 1; look.loop = place(); look.close = c; look.closing = std::min(1.f, c / .18f);
    look.open = 1;
    if (c >= closes) { look.open = 0; look.looping = look.closing = 0; since = until = -1; }
    return false;
  }
};

// The jets over the picture they belong to, which is at `at`, w by h. `picked`: the one being changed, or -1; -2 for
// the flames alone, without the marks.
inline void DrawJets(ImDrawList* draw, const Shown& picture, ImVec2 at, float w, float h, int picked, bool flame, float scale) {
  const render::View view(picture.camera, picture.look.width, picture.look.height);
  const float sx = w / float(picture.look.width), sy = h / float(picture.look.height);
  const auto place = [&](Vec p) { const auto q = view.Project(p); return ImVec2(at.x + q.x * sx, at.y + q.y * sy); };
  draw->PushClipRect(at, ImVec2(at.x + w, at.y + h), true);
  for (size_t i = 0; i < picture.jets.size(); ++i) {
    const auto& n = picture.jets[i];
    const auto side = model::Unit(model::Cross(n.way, std::fabs(n.way.z) < .9f ? Vec{0, 0, 1} : Vec{1, 0, 0})), up = model::Cross(side, n.way);
    ImVec2 ring[24];
    for (int a = 0; a < 24; ++a) ring[a] = place(n.at + side * (std::cos(a * .2617994f) * n.size) + up * (std::sin(a * .2617994f) * n.size));
    const bool mine = int(i) == picked;
    const ImVec2 from = place(n.at), tip = place(n.at + n.way * (flame ? 1.5f : .7f));
    if (flame) for (int k = 3; k; --k) for (int a = 0; a < 24; ++a) {
      const auto cone = place(n.at + n.way * (.5f * k));
      const auto in = [&](ImVec2 p) { const float f = .35f + .25f * k; return ImVec2(from.x + (p.x - from.x) * f, from.y + (p.y - from.y) * f); };
      draw->AddTriangleFilled(in(ring[a]), in(ring[(a + 1) % 24]), cone, k == 3 ? IM_COL32(255, 110, 20, 70) : k == 2 ? IM_COL32(255, 170, 40, 95) : IM_COL32(205, 232, 255, 150));
    }
    if (picked == -2) continue;
    const ImU32 color = mine ? IM_COL32(255, 214, 70, 255) : IM_COL32(70, 225, 255, 220);
    draw->AddPolyline(ring, 24, color, ImDrawFlags_Closed, scale * (mine ? 2.5f : 1.6f));
    draw->AddLine(from, tip, color, scale * 1.6f);
    draw->AddCircleFilled(tip, scale * 3, color);
    draw->AddText(ImVec2(ring[6].x + scale * 3, ring[6].y - scale * 16), color, std::to_string(i + 1).c_str());
  }
  draw->PopClipRect();
}
}  // namespace ht::mods
