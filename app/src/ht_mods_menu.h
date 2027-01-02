#pragma once
// The tab of the mods in the menu Reworked: what the launcher does with them (ht_mods_page.h), in screens of the game and with
// the pad alone. Nothing of it exists until the player enters: ht::mods::Desk, with its threads, is made there and goes away
// with the tab. The game's thread only asks and reads what is ready. Included by ht_native_menu.h, after ht_photo.h.
#include <imgui.h>
#include <rex/ui/imgui_dialog.h>

#include "ht_mod_draw.h"
#include "ht_history_hooks.h"
#include "ht_mod_fresh.h"
#include "ht_mods_desk.h"

REXCVAR_DECLARE(std::string, ht_mod_catalog);

namespace ht::mods_tab {
using mods::Item; using mods::Offer; using mods::State; using mods::Plan;
using menu_screens::Tr;
inline constexpr int kX = 64, kY = 204, kW = 512, kH = 240;  // the picture, on a page of 1280 x 720
inline constexpr int kWideY = 220, kWideW = 1152, kWideH = 348;  // alone on the page

struct Tab {
  std::recursive_mutex lock;  // the texts and the picture may be asked for from other threads
  std::unique_ptr<mods::Desk> desk;
  std::string screen;                 // the one of ours in front
  uint32_t front = 0;
  std::array<int, 10> dots{};  // of the lines of the site
  int quiet = 0;                      // frames since it is in front, with no box over it
  bool leaving = false;
  std::string until;                  // screens are closed until this one is in front
  std::chrono::steady_clock::time_point seen{};
  // Copies of what the store and the site have, made when they change.
  std::vector<Item> items;
  std::vector<Offer> offers;
  std::vector<size_t> listed;         // of the site, those that match
  std::vector<std::pair<std::string, mods::About>> gone;
  std::vector<mods::Desk::Zip> zips;
  bool zips_ready = false;
  unsigned turn = ~0u;
  std::string mine, site, search;     // the file, the id and the words
  bool best = false;  // the best rated first
  int rated = -1;     // stars on their way to the site, 0 to take them back; -1 for none
  int kind = -1;  // the category being shown, of mods::kCategories; -1 for all
  int zip = 0, removed = 0, model = 0, join = 0;
  Item boat;                          // the one things are done to
  std::string from;                   // the screen its removal was asked in
  std::string peek;                   // the boat of the site being looked at in 3D, by its id
  std::vector<std::pair<std::string, std::string>> joins;
  // The workshop.
  std::unique_ptr<mods::Bench> bench;
  mods::Report report;
  Plan plan, saved;
  std::vector<Plan> undo;
  std::string last_row;
  mods::Look3D look;
  mods::TurboPlay turbo;
  float length = 0, open_part = 0, cx = .5f, cy = .5f;
  int view = 0, jet = -1, run = 0;
  bool adding = false, hold = false;  // `hold`: the button that ended the aim is still down
  uint16_t held = 0xFFFF;
  std::chrono::steady_clock::time_point moved{}, stepped{}, frame{};
  // What is drawn over the screen.
  mods::Desk::Picture picture;
  std::shared_ptr<const mods::Shown> shown;
  bool drawn = false, flame = false;
  std::string note;
  // The list of the screen in front: one boat in each line, up and down.
  int first = 0, lit = -1;            // the first line seen; the one with the gold strip, -1 before the first frame
  uint16_t list_held = 0xFFFF;
  float repeat = 0;
  std::optional<std::array<int, 5>> bars;  // of the boat picked in it
};
inline Tab& Get() { static Tab tab; return tab; }

inline double Now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline std::string Comma(std::string t) { if (garage::Language() != 1) for (auto& c : t) if (c == '.') c = ','; return t; }
inline std::string Number(const char* form, double v) { char b[48]; std::snprintf(b, sizeof b, form, v); return Comma(b); }
inline std::string Metres(double v) { return Number("%.1f", v); }
inline std::string Megabytes(uint64_t bytes) { return Number("%.1f MB", double(bytes) / 1048576); }
inline std::string Downloads(int n) { return std::to_string(n) + (n == 1 ? Tr(" download", " download", " descarga") : Tr(" downloads", " downloads", " descargas")); }
inline std::string CategoryName(int k) { const auto& n = mods::kCategories[k].name; return Tr(n[0], n[1], n[2]); }
inline std::string Nozzles(int n) { return std::to_string(n) + (n == 1 ? Tr(" bocal de turbo", " turbo nozzle", " boquilla de turbo") : Tr(" bocais de turbo", " turbo nozzles", " boquillas de turbo")); }
inline std::string Short(const std::string& t, int most) {  // letters, not bytes
  if (menu_screens::Letters(t) <= most) return t;
  std::string out;
  int n = 0;
  for (const char c : t) { if ((uint8_t(c) & 0xC0) != 0x80 && ++n >= most) break; out += c; }
  return out + "...";
}
// The first sentence, in whole words.
inline std::string Brief(std::string t, int most) {
  if (const auto dot = t.find_first_of(".!?\n"); dot != t.npos) t.resize(dot + (t[dot] != '\n'));
  if (menu_screens::Letters(t) <= most) return t;
  t = Short(t, most - 2);
  t.resize(t.size() - 3);
  if (const auto space = t.rfind(' '); space != t.npos) t.resize(space);
  while (!t.empty() && (t.back() == ',' || t.back() == ' ')) t.pop_back();
  return t + "...";
}
inline std::string Place(int at, size_t all) { return std::to_string(at + 1) + Tr(" de ", " of ", " de ") + std::to_string(all); }

inline const Item* Mine(const Tab& t) {
  for (const auto& i : t.items) if (i.file == t.mine) return &i;
  return t.items.empty() ? nullptr : &t.items.front();
}
inline const Offer* Listed(const Tab& t) {
  for (const auto k : t.listed) if (t.offers[k].id == t.site) return &t.offers[k];
  return t.listed.empty() ? nullptr : &t.offers[t.listed.front()];
}
inline const Offer* OfferOf(const Tab& t, const std::string& id) { for (const auto& o : t.offers) if (o.id == id) return &o; return nullptr; }
inline const Item* Have(const Tab& t, const Offer& o) { for (const auto& i : t.items) if (i.about.id == o.id && i.error.empty() && i.state != State::kOther) return &i; return nullptr; }
inline bool Newer(const Offer& o, const Item& i) { return o.fresh && o.Whole() && i.error.empty() && mods::Compare(o.version, i.about.version) > 0; }
inline bool Matches(const Tab& t, const Offer& o) {
  if (t.kind >= 0 && o.category != t.kind) return false;
  const auto want = mods::detail::Small(t.search);
  if (want.empty()) return true;
  for (const auto* text : {&o.name, &o.author, &o.hull, &o.description}) if (mods::detail::Small(*text).find(want) != text->npos) return true;
  return false;
}
inline bool Kinds(const Tab& t, int k) { return k < 0 || std::any_of(t.offers.begin(), t.offers.end(), [k](const Offer& o) { return o.category == k; }); }
inline void List(Tab& t) {
  if (!t.offers.empty() && !Kinds(t, t.kind)) t.kind = -1;  // the last boat of it left the site
  t.listed.clear();
  for (size_t i = 0; i < t.offers.size(); ++i) if (Matches(t, t.offers[i])) t.listed.push_back(i);
}
// The game races with other boats than the ones that would come up now. It stays after the tab is closed.
inline std::atomic<bool>& Changed() { return options::Menu().boats_changed; }
inline void Follow(Tab& t) {
  if (!t.desk || t.turn == t.desk->Turn()) return;
  t.turn = t.desk->Turn();
  t.items = mods::Mine().Items();
  std::ranges::stable_partition(t.items, [](const Item& i) { return !i.error.empty(); });
  t.offers = t.desk->Site().Offers();
  mods::Order(t.offers, t.best);
  t.gone = t.desk->Gone();
  t.zips = t.desk->Zips(&t.zips_ready);
  t.zip = std::clamp(t.zip, 0, std::max(0, int(t.zips.size()) - 1));
  t.removed = std::clamp(t.removed, 0, std::max(0, int(t.gone.size()) - 1));
  if (t.desk->Site().State() == mods::Network::kWhole) mods::News().Look(t.offers);
  List(t);
  if (!t.desk->Busy()) Changed() = mods::Lineup(t.items) != mods::Loaded();
}
// A removed one that may come back: from the site, or from the ZIP an older version of the port kept.
inline bool Returns(const Tab& t, const std::pair<std::string, mods::About>& gone) { const auto* o = OfferOf(t, gone.second.id); return (o && o->fresh && o->Whole()) || mods::Mine().HasOld(gone.first); }
inline size_t Updates(const Tab& t) { size_t n = 0; for (const auto& i : t.items) if (const auto* o = OfferOf(t, i.about.id); o && Newer(*o, i)) ++n; return n; }
inline bool Site(const Tab& t) { return t.desk && !t.desk->Site().Origin().empty(); }

// ---- the workshop --------------------------------------------------------------------------------------------------
inline const std::vector<mods::Nozzle>& Jets(const Tab& t) { return t.plan.own_jets ? t.plan.jets : t.report.jets; }
inline mods::Nozzle* Jet(Tab& t) {  // the picked one, as the player's own
  if (t.jet < 0 || t.jet >= int(Jets(t).size())) return nullptr;
  if (!t.plan.own_jets) { t.plan.own_jets = true; t.plan.jets = t.report.jets; }
  return &t.plan.jets[size_t(t.jet)];
}
// One step to undo; a run of changes of one row is one.
inline void Keep(Tab& t, const std::string& row = {}) {
  const auto now = std::chrono::steady_clock::now();
  const bool same = !row.empty() && row == t.last_row && now - t.stepped < std::chrono::milliseconds(1200);
  t.last_row = row;
  if (same || (!t.undo.empty() && mods::Text(t.undo.back()) == mods::Text(t.plan))) return;
  t.undo.push_back(t.plan);
  if (t.undo.size() > 60) t.undo.erase(t.undo.begin());
}
inline void Push(Tab& t) { if (t.bench) t.bench->Set(t.plan); }
inline float Pace(Tab& t, const std::string& row) {  // held down it goes faster
  const auto now = std::chrono::steady_clock::now();
  t.run = row == t.last_row && now - t.stepped < std::chrono::milliseconds(260) ? t.run + 1 : 0;
  t.stepped = now;
  return t.run > 24 ? 10.0f : t.run > 8 ? 4.0f : 1.0f;
}
inline float Length(const Tab& t) { return t.length > 0 ? t.length : t.report.high.y - t.report.low.y; }
inline void Look(Tab& t, int view) {  // stern, bow, side, top, 3D
  static constexpr float kYaw[] = {145, 180, 0, 90, 180}, kPitch[] = {18, 0, 0, 0, 89}, kAway[] = {.74f, .42f, .42f, .7f, .7f};
  t.view = garage::Wrap(view, 5);
  t.look.yaw = kYaw[t.view]; t.look.pitch = kPitch[t.view]; t.look.flat = t.view != 0; t.look.away = kAway[t.view] * (t.screen != "RwModView" ? 1.f : t.view ? .8f : 1.1f);
}
inline void OpenBench(Tab& t) {
  if (t.bench) return;
  t.plan = mods::Untouched(t.boat);
  mods::Correct(mods::Mine().Fix(t.boat.boat), t.plan);
  t.saved = t.plan;
  t.undo.clear(); t.last_row.clear();
  t.report = {}; t.turbo = {}; t.length = t.open_part = 0; t.jet = -1; t.adding = false;
  t.look = {}; t.look.grid = t.screen != "RwModView"; Look(t, 0);
  t.bench = std::make_unique<mods::Bench>();
  t.bench->Open(&mods::Mine(), t.boat, t.plan);
}
inline void CloseBench(Tab& t) {  // it may be building: that is waited for somewhere else, and then a passing ZIP goes
  const auto passing = t.peek.empty() || !t.bench ? std::filesystem::path() : t.boat.from;
  if (t.bench) std::thread([b = std::move(t.bench), passing]() mutable { b.reset(); std::error_code ec; if (!passing.empty()) std::filesystem::remove(passing, ec); }).detach();
  t.peek.clear();
  t.bench.reset(); t.shown.reset(); t.adding = t.hold = false;
}
inline void Close(Tab& t) {
  CloseBench(t);
  garage::TypingFlag() = false;
  t.picture.reset(); t.drawn = false; t.screen.clear(); t.until.clear(); t.leaving = false; t.turn = ~0u;
  t.items.clear(); t.offers.clear(); t.listed.clear(); t.gone.clear(); t.zips.clear();
  mods::Desk::Away(std::move(t.desk));
  if (options::Menu().host.boats) options::Menu().host.boats(false);
}

// ---- the lists -----------------------------------------------------------------------------------------------------
inline constexpr int kRowDots = 6, kLines = 10, kListX = 604, kListW = 612, kLineY = 234, kLineH = 36, kBarsY = 539;
inline bool IsList(const std::string& screen) { return screen == "RwModSite" || screen == "RwModMine" || screen == "RwModZip" || screen == "RwModGone" || screen == "RwModPick" || screen == "RwModJoin"; }
inline int Lines(const Tab& t) {
  return int(t.screen == "RwModSite" ? t.listed.size() : t.screen == "RwModMine" ? t.items.size() : t.screen == "RwModZip" ? t.zips.size() : t.screen == "RwModGone" ? t.gone.size() : t.screen == "RwModPick" ? t.boat.about.models.size() : t.screen == "RwModJoin" ? t.joins.size() : 0);
}
inline int Picked(const Tab& t) {
  if (t.screen == "RwModSite") { const auto* o = Listed(t); for (size_t k = 0; o && k < t.listed.size(); ++k) if (&t.offers[t.listed[k]] == o) return int(k); return 0; }
  if (t.screen == "RwModMine") { const auto* i = Mine(t); return i ? int(i - t.items.data()) : 0; }
  return t.screen == "RwModZip" ? t.zip : t.screen == "RwModGone" ? t.removed : t.screen == "RwModPick" ? t.model : t.join;
}
inline void Pick(Tab& t, int k) {
  if (k < 0 || k >= Lines(t)) return;
  if (t.screen == "RwModSite") t.site = t.offers[t.listed[size_t(k)]].id;
  else if (t.screen == "RwModMine") t.mine = t.items[size_t(k)].file;
  else (t.screen == "RwModZip" ? t.zip : t.screen == "RwModGone" ? t.removed : t.screen == "RwModPick" ? t.model : t.join) = k;
}
inline void SawPicked(const Tab& t) { if (t.screen == "RwModSite" || t.screen == "RwModOffer") if (const auto* o = Listed(t)) mods::News().Saw(o->id); }
inline void Reveal(Tab& t) {  // the line before and the one after stay in sight
  const int at = Picked(t);
  if (at - 1 < t.first) t.first = at - 1;
  if (at + 1 >= t.first + kLines) t.first = at + 2 - kLines;
  t.first = std::clamp(t.first, 0, std::max(0, Lines(t) - kLines));
}
inline std::string LineName(const Tab& t, int k) {
  const auto file = [](const std::string& path) { return path.substr(path.rfind('/') + 1); };
  const size_t i = size_t(k);
  return Short(t.screen == "RwModSite" ? t.offers[t.listed[i]].name : t.screen == "RwModMine" ? t.items[i].about.name.empty() ? t.items[i].file : t.items[i].about.name : t.screen == "RwModZip" ? t.zips[i].name :
               t.screen == "RwModGone" ? t.gone[i].second.name : t.screen == "RwModPick" ? file(t.boat.about.models[i]) : t.joins[i].second, 26);
}
inline std::string LineNote(const Tab& t, int k) {
  const size_t i = size_t(k);
  if (t.screen == "RwModSite") {
    const auto& o = t.offers[t.listed[i]];
    const auto count = Downloads(o.downloads);
    if (const auto* have = Have(t, o)) return (Newer(o, *have) ? Tr("Versão nova", "New version", "Versión nueva") : Tr("Instalado", "Installed", "Instalada")) + "  -  " + count;
    return (mods::News().Is(o.id) ? Tr("Novo", "New", "Nueva") + "  -  " : std::string()) + count;
  }
  if (t.screen == "RwModMine") {
    const auto& it = t.items[i];
    const auto* o = it.about.declared ? OfferOf(t, it.about.id) : nullptr;
    return !it.error.empty() ? Tr("Com problema", "With a problem", "Con problemas") : o && Newer(*o, it) ? Tr("Versão nova", "New version", "Versión nueva") : it.state == State::kOff ? Tr("Desativado", "Turned off", "Desactivada") :
           it.state == State::kOther ? Tr("Outra versão", "Other version", "Otra versión") : it.state == State::kReview ? Tr("Revisar", "To review", "Revisar") : Tr("Em uso", "In use", "En uso");
  }
  if (t.screen == "RwModZip") return t.zips[i].paint ? Tr("Pintura", "Paint", "Pintura") : Tr("Barco", "Boat", "Lancha");
  if (t.screen == "RwModGone") return Returns(t, t.gone[i]) ? Tr("Pode voltar", "Can come back", "Puede volver") : std::string(" ");
  return " ";
}
inline std::optional<std::array<int, 5>> PickedBars(const Tab& t) {
  if (t.screen == "RwModSite") if (const auto* o = Listed(t)) return mods::Strength(o->bars, o->hull);
  if (t.screen == "RwModMine") if (const auto* i = Mine(t); i && i->error.empty()) return mods::Strength(i->about.plan.specs, i->shape);
  return {};
}

// ---- rows ----------------------------------------------------------------------------------------------------------
inline const std::vector<menu_screens::GarageRow>& Rows() {
  using garage::Wrap;
  static const auto with = [](auto how) { return [how] { auto& t = Get(); std::lock_guard guard(t.lock); return how(t); }; };
  static const auto step = [](auto how) { return [how](int dir) { auto& t = Get(); std::lock_guard guard(t.lock); how(t, dir); }; };
  static const auto none = [] { return Tr("Nenhum", "None", "Ninguno"); };
  static const auto on_off = [](bool on) { return on ? Tr("Ligada", "On", "Activada") : Tr("Desligada", "Off", "Apagada"); };
  // A number of the picked jet: how much a step is, and between what.
  static const auto jet = [](const char* id, std::function<std::string()> title, const char* form, float by, float low, float high, float (*get)(const mods::Nozzle&), void (*set)(mods::Nozzle&, float), std::function<std::string()> help) {
    return menu_screens::GarageRow{id, title, with([=](Tab& t) { return t.jet >= 0 && t.jet < int(Jets(t).size()) ? Number(form, get(Jets(t)[size_t(t.jet)])) : std::string("-"); }), help,
      step([=](Tab& t, int dir) {
        if (t.jet < 0 || t.jet >= int(Jets(t).size())) return;
        const float pace = Pace(t, id);
        Keep(t, id);
        auto* n = Jet(t);
        set(*n, std::clamp(get(*n) + float(dir) * by * pace, low, high));
        Push(t);
      })};
  };
  static const float deg = 57.29578f;
  static const auto aim = [](mods::Nozzle& n, float side, float up) { n.way = model::Unit({std::sin(side / deg) * std::cos(up / deg), -std::cos(side / deg) * std::cos(up / deg), std::sin(up / deg)}); };
  static const auto up_of = [](const mods::Nozzle& n) { return std::asin(std::clamp(n.way.z, -1.f, 1.f)) * deg; };
  static const auto side_of = [](const mods::Nozzle& n) { return std::atan2(n.way.x, -n.way.y) * deg; };
  static const std::vector<menu_screens::GarageRow> rows = {
    // The workshop: the boat.
    {"b_turn", [] { return Tr("Frente", "Front", "Frente"); }, with([](Tab& t) { return std::to_string((t.plan.turn >= 0 ? t.plan.turn : t.report.turn) * 90) + "°"; }),
     [] { return Tr("Gira o barco de 90 em 90 graus, se a proa estiver errada.", "Turns the boat 90 degrees at a time, if the bow is wrong.", "Gira la lancha de 90 en 90 grados, si la proa está mal."); },
     step([](Tab& t, int dir) { Keep(t); t.plan.turn = ((t.plan.turn >= 0 ? t.plan.turn : t.report.turn) + dir) & 3; Push(t); })},
    {"b_length", [] { return Tr("Comprimento", "Length", "Largo"); }, with([](Tab& t) { return Length(t) > 0 ? Number("%.2f m", Length(t)) : std::string("-"); }),
     [] { return Tr("O tamanho do barco inteiro. Os barcos do jogo têm perto de 7 metros.", "The size of the whole boat. The boats of the game have about 7 metres.", "El tamaño de toda la lancha. Las del juego miden cerca de 7 metros."); },
     step([](Tab& t, int dir) {
       const float size = t.report.high.y - t.report.low.y;
       if (size <= 0 || t.report.scale <= 0) return;
       const float pace = Pace(t, "b_length");
       Keep(t, "b_length");
       t.length = std::clamp(Length(t) + float(dir) * .02f * pace, 2.5f, 14.0f);
       t.plan.scale = t.report.scale * t.length / size;
       Push(t);
     })},
    {"b_height", [] { return Tr("Altura na água", "Height on water", "Altura en el agua"); }, with([](Tab& t) { return Number("%+.2f m", t.plan.height); }),
     [] { return Tr("Sobe ou desce o casco. O plano azul é a superfície da água.", "Raises or lowers the hull. The blue sheet is the water.", "Sube o baja el casco. El plano azul es la superficie del agua."); },
     step([](Tab& t, int dir) { const float pace = Pace(t, "b_height"); Keep(t, "b_height"); t.plan.height = std::clamp(t.plan.height + float(dir) * .01f * pace, -1.5f, 1.5f); Push(t); })},
    {"b_hull", [] { return Tr("Casco", "Hull", "Casco"); }, with([](Tab& t) { return t.plan.shape.empty() ? Tr("Automático", "Automatic", "Automático") : mods::ShapeName(t.plan.shape, garage::Language()); }),
     [] { return Tr("Muda a colisão e o jeito de cortar a água. Força e pontos não mudam.", "Changes collisions and how it cuts the water. Strength and points stay.", "Cambia la colisión y cómo corta el agua. Fuerza y puntos no cambian."); },
     step([](Tab& t, int dir) {
       static const char* const kCodes[] = {"", "DeepV", "Catamaran", "Flatbottom"};
       int k = 0;
       for (int i = 1; i < 4; ++i) if (t.plan.shape == kCodes[i]) k = i;
       Keep(t); t.plan.shape = kCodes[Wrap(k + dir, 4)]; Push(t);
     })},
    {"b_view", [] { return Tr("Vista", "View", "Vista"); }, with([](Tab& t) { return t.view == 1 ? Tr("Popa", "Stern", "Popa") : t.view == 2 ? Tr("Proa", "Bow", "Proa") : t.view == 3 ? Tr("Lado", "Side", "Lado") : t.view == 4 ? Tr("Cima", "Top", "Arriba") : std::string("3D"); }),
     [] { return Tr("O analógico direito gira. RT aproxima e LT afasta.", "The right stick turns it. RT comes closer and LT goes away.", "El stick derecho gira. RT acerca y LT aleja."); },
     step([](Tab& t, int dir) { Look(t, t.view + dir); })},
    {"b_water", [] { return Tr("Água", "Water", "Agua"); }, with([](Tab& t) { return on_off(t.look.water); }), [] { return Tr("Mostra a superfície da água na imagem.", "Shows the water in the picture.", "Muestra la superficie del agua en la imagen."); }, step([](Tab& t, int) { t.look.water = !t.look.water; })},
    {"b_grid", [] { return Tr("Grade de 1 m", "1 m grid", "Cuadrícula de 1 m"); }, with([](Tab& t) { return on_off(t.look.grid); }), [] { return Tr("Mostra quadrados de 1 metro, para comparar o tamanho.", "Shows squares of 1 metre, to compare the size.", "Muestra cuadros de 1 metro, para comparar el tamaño."); }, step([](Tab& t, int) { t.look.grid = !t.look.grid; })},
    {"b_open", [] { return Tr("Abertura do turbo", "Turbo opening", "Apertura del turbo"); }, with([](Tab& t) { return Number("%.0f%%", t.open_part * 100); }),
     [] { return Tr("Abre as peças do turbo aos poucos, para conferir os bocais.", "Opens the parts of the turbo little by little, to check the nozzles.", "Abre las piezas del turbo poco a poco, para revisar las boquillas."); },
     step([](Tab& t, int dir) { t.open_part = std::clamp(std::round(t.open_part * 10 + float(dir)) / 10, 0.f, 1.f); })},
    // The workshop: the jets.
    {"j_which", [] { return Tr("Bocal", "Nozzle", "Boquilla"); }, with([](Tab& t) { return Jets(t).empty() ? none() : t.jet < 0 || t.jet >= int(Jets(t).size()) ? Tr("Escolha", "Pick one", "Elige") : Place(t.jet, Jets(t).size()); }),
     with([](Tab& t) { return Jets(t).empty() ? t.plan.own_jets ? Tr("Confirmado: sem chama. O impulso continua funcionando.", "Confirmed: no flame. The boost keeps working.", "Confirmado: sin llama. El impulso sigue funcionando.") : mods::Reason("jets-none", garage::Language())
                                         : Tr("O bocal escolhido fica amarelo na imagem.", "The picked nozzle is yellow in the picture.", "La boquilla elegida queda amarilla en la imagen."); }),
     step([](Tab& t, int dir) { const int n = int(Jets(t).size()); t.jet = n ? Wrap(t.jet < 0 ? (dir > 0 ? 0 : -1) : t.jet + dir, n) : -1; })},
    jet("j_side", [] { return Tr("Lado", "Sideways", "Lado"); }, "%+.2f m", .01f, -5, 5, [](const mods::Nozzle& n) { return n.at.x; }, [](mods::Nozzle& n, float v) { n.at.x = v; }, [] { return Tr("Move o bocal para a esquerda ou a direita do barco.", "Moves the nozzle to the left or the right of the boat.", "Mueve la boquilla a la izquierda o la derecha."); }),
    jet("j_ahead", [] { return Tr("Frente", "Forward", "Frente"); }, "%+.2f m", .01f, -10, 10, [](const mods::Nozzle& n) { return n.at.y; }, [](mods::Nozzle& n, float v) { n.at.y = v; }, [] { return Tr("Move o bocal na direção da proa ou da popa.", "Moves the nozzle towards the bow or the stern.", "Mueve la boquilla hacia la proa o la popa."); }),
    jet("j_up", [] { return Tr("Altura", "Height", "Altura"); }, "%+.2f m", .01f, -4, 4, [](const mods::Nozzle& n) { return n.at.z; }, [](mods::Nozzle& n, float v) { n.at.z = v; }, [] { return Tr("Sobe ou desce o bocal.", "Raises or lowers the nozzle.", "Sube o baja la boquilla."); }),
    jet("j_turn", [] { return Tr("Virar", "Turn", "Girar"); }, "%+.0f°", 1, -80, 80, [](const mods::Nozzle& n) { return side_of(n); }, [](mods::Nozzle& n, float v) { aim(n, v, up_of(n)); }, [] { return Tr("Aponta a chama para um lado.", "Points the flame to a side.", "Apunta la llama hacia un lado."); }),
    jet("j_tilt", [] { return Tr("Inclinar", "Tilt", "Inclinar"); }, "%+.0f°", 1, -70, 70, [](const mods::Nozzle& n) { return up_of(n); }, [](mods::Nozzle& n, float v) { aim(n, side_of(n), v); }, [] { return Tr("Aponta a chama para cima ou para baixo.", "Points the flame up or down.", "Apunta la llama hacia arriba o abajo."); }),
    jet("j_size", [] { return Tr("Tamanho", "Size", "Tamaño"); }, "%.2f m", .01f, .04f, .8f, [](const mods::Nozzle& n) { return n.size; }, [](mods::Nozzle& n, float v) { n.size = v; }, [] { return Tr("A largura da chama.", "The width of the flame.", "El ancho de la llama."); }),
    {"j_part", [] { return Tr("Peça", "Part", "Pieza"); }, with([](Tab& t) { if (t.jet < 0 || t.jet >= int(Jets(t).size())) return std::string("-"); const auto& n = Jets(t)[size_t(t.jet)].node; return n.empty() ? Tr("Casco", "Hull", "Casco") : Short(n, 20); }),
     [] { return Tr("A peça que leva o bocal junto quando se move. O casco não se move.", "The part that carries the nozzle as it moves. The hull does not move.", "La pieza que lleva la boquilla al moverse. El casco no se mueve."); },
     step([](Tab& t, int dir) {
       if (!t.bench || t.jet < 0 || t.jet >= int(Jets(t).size())) return;
       auto all = t.bench->Carriers();
       all.insert(all.begin(), "");
       int at = 0;
       for (size_t k = 0; k < all.size(); ++k) if (all[k] == Jets(t)[size_t(t.jet)].node) at = int(k);
       Keep(t); Jet(t)->node = all[size_t(Wrap(at + dir, int(all.size())))]; Push(t);
     })},
  };
  return rows;
}

// ---- texts ---------------------------------------------------------------------------------------------------------
inline std::string Standing(const Item& i) {
  switch (i.state) {
    case State::kReady: return i.corrected ? Tr("Pronto, com as suas correções", "Ready, with your corrections", "Listo, con tus correcciones") : Tr("Pronto", "Ready", "Listo");
    case State::kReview: return Tr("Funciona, mas confira os propulsores em Configurar", "It works, but check the thrusters in Set up", "Funciona, pero revisa los propulsores en Configurar");
    case State::kOff: return Tr("Desativado", "Turned off", "Desactivada");
    case State::kOther: return Tr("Outra versão deste barco está em uso", "Another version of this boat is in use", "Otra versión de esta lancha está en uso");
    default: return Tr("Não pode ser usado", "It cannot be used", "No se puede usar");
  }
}
inline std::string SkinOn(const Tab& t) {  // "  -  Skin 2 de 5: Sasuke - Lendária"
  const auto names = t.bench ? t.bench->Looks() : std::vector<std::string>();
  if (names.size() < 2) return {};
  const size_t k = std::min(size_t(t.look.skin), names.size() - 1);
  return "  -  Skin " + std::to_string(k + 1) + "/" + std::to_string(names.size()) + ": " + mods::SkinTitle(names[k], k < t.report.wears.size() ? t.report.wears[k].tier : std::string(), garage::Language());
}
inline std::string Facts(const Tab& t, const Item& i) {
  if (!i.error.empty()) return mods::Reason(i.error, garage::Language());
  std::string text = Tr("Versão ", "Version ", "Versión ") + i.about.version + (i.about.author.empty() ? "" : "  -  " + i.about.author) + "\n";
  if (i.size.y > 0) text += mods::ShapeName(i.shape, garage::Language()) + "  -  " + Metres(i.size.y) + " x " + Metres(i.size.x) + " m  -  " + Nozzles(i.jets) + (i.looks.size() > 1 ? "  -  " + mods::SkinsLine(int(i.looks.size()), i.about.paid, mods::Tiers(i.wears), garage::Language()) : "") + "\n";
  const auto* o = i.about.declared ? OfferOf(t, i.about.id) : nullptr;
  if (o && Newer(*o, i)) text += Tr("Há uma versão nova no site: ", "There is a new version on the site: ", "Hay una versión nueva en el sitio: ") + o->version + "\n";
  else text += (o ? Tr("Do site", "From the site", "Del sitio") : Short(i.file, 44)) + "\n";
  if (i.state == State::kReady || i.state == State::kReview) for (const auto& n : i.notes) if (!n.starts_with("paint-")) { text += Short(mods::Reason(n, garage::Language()), 110); break; }
  return text;
}
inline std::string Facts(const Tab& t, const Offer& o) {
  // Four short lines; the rest is on the page of the boat, on the site.
  std::string text = Tr("Versão ", "Version ", "Versión ") + o.version;
  if (!o.author.empty()) text += "  -  " + Short(o.author, 28); else if (!o.community) text += Tr("  -  oficial", "  -  official", "  -  oficial");
  if (o.bytes) text += "  -  " + Megabytes(o.bytes);
  if (o.downloads) text += "  -  " + Downloads(o.downloads);
  std::string more = CategoryName(o.category);
  const auto add = [&](const std::string& s) { more += (more.empty() ? "" : "  -  ") + s; };
  // The site says the hull in Portuguese.
  if (!o.hull.empty()) add(mods::HullName(o.hull, garage::Language()));
  if (o.length > 0) add(Metres(o.length) + " x " + Metres(o.width) + " m");
  if (o.jets) add(Nozzles(o.jets));
  if (o.skins > 1) add(mods::SkinsLine(o.skins, o.paid, o.tiers, garage::Language()));
  text += "\n" + more + (more.empty() ? "" : "\n");
  if (o.votes) text += Tr("Nota ", "Rated ", "Nota ") + Metres(o.rating) + Tr(" de 5", " of 5", " de 5") + " (" + std::to_string(o.votes) + (o.votes == 1 ? Tr(" voto", " vote", " voto") : Tr(" votos", " votes", " votos")) + ")\n";
  return text + Brief(o.description, 60);
}
// Two lines: the bars are under them. All of it is in the screen of the options.
inline std::string Short2(const std::string& text) {
  const auto first = text.find('\n'), second = first == text.npos ? first : text.find('\n', first + 1);
  std::string out = text.substr(0, second);
  // Each in one line: what comes last, which the screen of the boat also says, goes first.
  constexpr float most = (kW - 16) / (2.65f * 7.2f);
  for (size_t at = 0; at != out.npos; at = out.find('\n', at), at += at != out.npos)
    for (size_t end; end = std::min(out.find('\n', at), out.size()), letters::Wide(out.substr(at, end - at), false) > most;) {
      const auto cut = out.rfind("  -  ", end);
      if (cut == out.npos || cut <= at) break;
      out.erase(cut, end - cut);
    }
  return out;
}
// The line over the footer: what is being done, or what is worth knowing.
inline std::string Line(const Tab& t) {
  if (const auto s = t.desk->Status(); !s.empty()) return s;
  if (t.screen == "RwModFix" || t.screen == "RwModJets" || t.screen == "RwModView") return " ";
  if (t.screen == "RwModSite" || t.screen == "RwModOffer" || t.screen == "RwMods") {
    const auto n = t.desk->Site().State();
    if (n == mods::Network::kAsking) return Tr("Procurando barcos no site...", "Looking for boats on the site...", "Buscando lanchas en el sitio...");
    if (n == mods::Network::kOffline) return Tr("Sem conexão com o site. Os barcos instalados continuam funcionando.", "No connection to the site. The installed boats keep working.", "Sin conexión con el sitio. Las lanchas instaladas siguen funcionando.");
    if (n == mods::Network::kPartial && t.screen == "RwModSite") return Tr("O site mandou só uma parte da lista.", "The site sent only part of the list.", "El sitio envió solo una parte de la lista.");
  }
  return Changed() ? Tr("As mudanças valem depois de reiniciar o jogo.", "The changes apply after a restart of the game.", "Los cambios valen al reiniciar el juego.") : " ";
}
inline std::string Words(std::string id) {
  if (const auto dot = id.find('.'); dot != id.npos) id.resize(dot);
  auto& t = Get();
  std::lock_guard guard(t.lock);
  if (id == "t") return Tr("Mods", "Mods", "Mods");
  if (id == "t_i") return Tr("Instale, atualize e configure barcos novos, tudo com o controle.", "Install, update and set up new boats, all with the pad.", "Instala, actualiza y configura lanchas nuevas, todo con el mando.");
  if (!t.desk) return " ";
  const auto* mine = Mine(t);
  const auto* offer = Listed(t);
  if (id == "line") return Line(t);
  // A line of a list: q<line><n: name, v: note><o: with the strip, f: without>.
  if (id.size() == 4 && id[0] == 'q' && id[1] >= '0' && id[1] <= '9') {
    const int k = t.first + id[1] - '0';
    if (!IsList(t.screen) || k >= Lines(t) || (k == Picked(t)) != (id[3] == 'o')) return " ";
    return id[2] == 'n' ? LineName(t, k) : LineNote(t, k);
  }
  if (id == "q_head") {
    if (t.screen == "RwModSite") return "<  " + (t.kind < 0 ? Tr("Todas", "All", "Todas") : CategoryName(t.kind)) + "  >   " + (t.best ? Tr("Melhores notas", "Best rated", "Mejor valoradas") : Tr("Mais baixados", "Most downloaded", "Más descargadas"));
    return t.screen == "RwModZip" && !t.zips_ready ? Tr("Procurando...", "Looking...", "Buscando...") : " ";
  }
  if (id == "q_count") return Lines(t) ? Place(Picked(t), size_t(Lines(t))) : " ";
  if (id == "q_i") return Tr("Cima e baixo: outro barco.  LB e RB: uma página.", "Up and down: another boat.  LB and RB: a page.", "Arriba y abajo: otra lancha.  LB y RB: una página.");
  if (id == "q_site_i") return Tr("Cima e baixo: outro barco.  Lados: categoria.  LB e RB: uma página.", "Up and down: another boat.  Sides: category.  LB and RB: a page.", "Arriba y abajo: otra lancha.  Lados: categoría.  LB y RB: una página.");
  if (id == "q_join_i") return Tr("Nome, pintura, melhorias e pontos deste barco passam para a versão nova.", "Name, paint, upgrades and points of this boat go to the new version.", "Nombre, pintura, mejoras y puntos de esta lancha pasan a la versión nueva.");
  if (id == "find_x") return t.search.empty() ? Tr("PROCURAR", "SEARCH", "BUSCAR") : Short(t.search, 10);
  if (id == "best_x") return Tr("ORDEM", "ORDER", "ORDEN");
  if (id == "seek_x") return Tr("PROCURAR DE NOVO", "LOOK AGAIN", "BUSCAR DE NUEVO");
  if (id == "take_x") return Tr("INSTALAR", "INSTALL", "INSTALAR");
  if (id == "bring_x") return Tr("BAIXAR DE NOVO", "DOWNLOAD AGAIN", "DESCARGAR");
  if (id == "wipe_x") return Tr("APAGAR TUDO", "DELETE ALL", "BORRAR TODO");
  if (id == "this_x") return Tr("USAR ESTE", "USE THIS", "USAR ESTE");
  if (id.size() == 2 && id[0] == 'v' && id[1] >= '0' && id[1] <= '4') return PickedBars(t) ? Tr(mods::BarName(id[1] - '0', 0), mods::BarName(id[1] - '0', 1), mods::BarName(id[1] - '0', 2)) : std::string(" ");
  // The pages.
  if (id == "mine") return Tr("Barcos instalados", "Installed boats", "Lanchas instaladas") + " (" + std::to_string(t.items.size()) + ")";
  if (id == "mine_t") return Tr("Barcos instalados", "Installed boats", "Lanchas instaladas");
  if (id == "mine_i") return Tr("Ative, atualize, configure ou remova os barcos que você tem.", "Turn on, update, set up or remove the boats you have.", "Activa, actualiza, configura o quita las lanchas que tienes.");
  if (id == "site") return Tr("Barcos da comunidade", "Community boats", "Lanchas de la comunidad");
  if (id == "site_t") return Tr("Barcos da comunidade", "Community boats", "De la comunidad");  // the title: the whole of it ran over the logo
  if (id == "site_i") return Tr("Veja e instale os barcos publicados no site.", "See and install the boats published on the site.", "Mira e instala las lanchas publicadas en el sitio.");
  if (id == "ask") return Tr("Pedidos de barcos", "Boat requests", "Pedidos de lanchas");
  if (id == "ask_i") return Tr("Abre no site os pedidos: peça um barco ou faça o que alguém pediu.", "Opens the requests on the site: ask for a boat or make one somebody asked for.", "Abre los pedidos en el sitio: pide una lancha o haz la que alguien pidió.");
  if (id == "zip") return Tr("Instalar ZIP", "Install a ZIP", "Instalar ZIP");
  if (id == "zip_i") return Tr("Barcos e pinturas em ZIP que já estão no seu aparelho.", "Boats and paints in ZIPs that are on your device.", "Lanchas y pinturas en ZIP que ya están en tu dispositivo.");
  if (id == "gone") return Tr("Removidos", "Removed", "Quitadas") + " (" + std::to_string(t.gone.size()) + ")";
  if (id == "gone_t") return Tr("Removidos", "Removed", "Quitadas");
  if (id == "gone_i") return Tr("A lista dos barcos que você tirou da seleção.", "The list of the boats you took out of the selection.", "La lista de las lanchas que quitaste de la selección.");
  if (id == "folder") return Tr("Abrir a pasta MODS", "Open the MODS folder", "Abrir la carpeta MODS");
  if (id == "folder_i") return Tr("Você também pode copiar um ZIP para ela; o jogo percebe sozinho.", "You can also copy a ZIP into it; the game notices by itself.", "También puedes copiar un ZIP en ella; el juego lo nota solo.");
  if (id == "restart") return Tr("Reiniciar o jogo", "Restart the game", "Reiniciar el juego");
  if (id == "restart_i") return Changed() ? Tr("Os barcos mudaram: reinicie para correr com eles.", "The boats changed: restart to race with them.", "Las lanchas cambiaron: reinicia para correr con ellas.") : Tr("Nada espera um reinício agora.", "Nothing waits for a restart now.", "Nada espera un reinicio ahora.");
  if (id == "restart_q") return Tr("Os barcos mudaram e aparecem depois de reiniciar o jogo.", "The boats changed and come up after a restart of the game.", "Las lanchas cambiaron y aparecen al reiniciar el juego.") + "\n" + (menu_screens::InRace() ? Tr("A corrida em andamento é perdida.", "The race in progress is lost.", "Se pierde la carrera en curso.") + "\n" : "") + Tr("Reiniciar agora?", "Restart now?", "¿Reiniciar ahora?");
  if (id == "stop_q") return Tr("Um download está em andamento. Cancelar e sair?", "A download is under way. Cancel it and leave?", "Hay una descarga en curso. ¿Cancelar y salir?");
  if (id == "sum_t") return Tr("Seus barcos de mod", "Your mod boats", "Tus lanchas de mod");
  if (id == "sum") {
    size_t on = 0, bad = 0;
    for (const auto& i : t.items) { on += i.state == State::kReady || i.state == State::kReview; bad += !i.error.empty(); }
    const auto news = Updates(t);
    return std::to_string(on) + Tr(" em uso", " in use", " en uso") + "\n" + (bad ? std::to_string(bad) + Tr(" com problema", " with a problem", " con problemas") + "\n" : "") + (news ? std::to_string(news) + Tr(" com versão nova no site", " with a new version on the site", " con versión nueva en el sitio") + "\n" : "") +
           (t.offers.empty() ? "" : std::to_string(t.offers.size()) + Tr(" barcos no site", " boats on the site", " lanchas en el sitio") + "\n");
  }
  // The boat that is here.
  if (id == "options_x") return Tr("OPÇÕES", "OPTIONS", "OPCIONES");
  if (id == "my_name") return mine ? mine->about.name : Tr("Nenhum barco instalado", "No boat installed", "Ninguna lancha instalada");
  if (id == "my_state") return mine ? Standing(*mine) : " ";
  if (id == "my_short") return mine ? mine->error.empty() ? Short2(Facts(t, *mine)) : Facts(t, *mine) : mods_tab::Words("my_facts");
  if (id == "o_short") return offer ? Short2(Facts(t, *offer)) : " ";
  if (id == "my_facts") return mine ? Facts(t, *mine) : Tr("Pegue barcos prontos em Barcos da comunidade ou instale um ZIP.", "Get ready boats in Community boats or install a ZIP.", "Consigue lanchas listas en Lanchas de la comunidad o instala un ZIP.");
  if (id == "b_name") return t.boat.about.name;
  if (id == "b_state") return Standing(t.boat);
  if (id == "b_facts") return Facts(t, t.boat);
  if (id == "update") { const auto* o = OfferOf(t, t.boat.about.id); return Tr("Atualizar para ", "Update to ", "Actualizar a ") + (o ? o->version : ""); }
  if (id == "update_i") return Tr("Baixa a versão nova do site. A atual fica guardada.", "Downloads the new version from the site. This one is kept.", "Descarga la versión nueva del sitio. La actual queda guardada.");
  if (id == "models") return Tr("Escolher o modelo", "Choose the model", "Elegir el modelo");
  if (id == "models_i") return Tr("O ZIP traz mais de um modelo: veja cada um e escolha.", "The ZIP brings more than one model: see each one and choose.", "El ZIP trae más de un modelo: mira cada uno y elige.");
  if (id == "split") return Tr("Separar", "Make it a boat apart", "Separar");
  if (id == "split_i") return Tr("Deixa de ser versão de outro barco e volta a ter a própria garagem.", "It stops being a version of another boat and has its own garage again.", "Deja de ser versión de otra lancha y vuelve a tener su garaje.");
  if (id == "join") return Tr("É versão nova de...", "New version of...", "Es versión nueva de...");
  if (id == "join_i") return Tr("Diz qual barco este modelo substitui, para manter a garagem dele.", "Says which boat this model replaces, to keep its garage.", "Dice qué lancha reemplaza este modelo, para conservar su garaje.");
  if (id == "join_do") return Tr("Usar como versão nova", "Use as a new version", "Usar como versión nueva");
  if (id == "use") return Tr("Usar esta versão", "Use this version", "Usar esta versión");
  if (id == "use_i") return Tr("Este barco tem mais de um arquivo na pasta; passa a valer este.", "This boat has more than one file in the folder; this one is used.", "Esta lancha tiene más de un archivo en la carpeta; pasa a valer este.");
  if (id == "fix") return Tr("Configurar em 3D", "Set up in 3D", "Configurar en 3D");
  if (id == "fix_i") return Tr("Corrija a frente, o tamanho, a altura na água e os propulsores.", "Correct the front, the size, the height on the water and the thrusters.", "Corrige el frente, el tamaño, la altura en el agua y los propulsores.");
  if (id == "toggle") return t.boat.state == State::kOff ? Tr("Ativar", "Turn on", "Activar") : Tr("Desativar", "Turn off", "Desactivar");
  if (id == "toggle_i") return Tr("Desativado, ele continua na pasta mas não aparece na seleção.", "Turned off, it stays in the folder but is not in the selection.", "Desactivada, sigue en la carpeta pero no aparece en la selección.");
  if (id == "old") return Tr("Voltar à versão anterior", "Go back a version", "Volver a la anterior");
  if (id == "old_i") return Tr("Traz de volta a versão que estava antes da última troca.", "Brings back the version from before the last change.", "Trae la versión que había antes del último cambio.");
  if (id == "drop") return Tr("Remover", "Remove", "Quitar");
  if (id == "drop_i") return Tr("Tira o barco da seleção ou apaga tudo dele. Você escolhe.", "Takes the boat out of the selection or deletes all of it. You choose.", "Saca la lancha de la selección o borra todo. Tú eliges.");
  if (id == "drop_q") return Tr("Apagar o arquivo ", "Delete the file ", "¿Borrar el archivo ") + Short(t.boat.file, 40) + "?";
  if (id == "drop_t") return Tr("Remover o barco", "Remove the boat", "Quitar la lancha");
  if (id == "d_list") return Tr("Só tirar da seleção", "Only from the selection", "Solo de la selección");
  if (id == "d_list_i") return Tr("Apaga o ZIP. Pintura, melhorias e ajustes ficam para quando ele voltar.", "Deletes the ZIP. Paint, upgrades and settings wait for its return.", "Borra el ZIP. Pintura, mejoras y ajustes quedan para cuando vuelva.");
  if (id == "d_all") return Tr("Remover para sempre", "Remove for good", "Quitar para siempre");
  if (id == "d_all_i") return Tr("Apaga tudo do barco: ZIP, pintura, melhorias, ajustes e estatísticas.", "Deletes all of the boat: ZIP, paint, upgrades, settings, statistics.", "Borra todo de la lancha: ZIP, pintura, mejoras, ajustes y estadísticas.");
  if (id == "d_all_q") return Tr("Apagar tudo de ", "Delete all of ", "¿Borrar todo de ") + (t.screen == "RwModGone" && !t.gone.empty() ? t.gone[size_t(t.removed)].second.name : t.boat.about.name) + "?\n" + Tr("Pintura, melhorias e estatísticas não voltam, nem os créditos gastos nele.", "Paint, upgrades and statistics do not come back, nor the credits spent on it.", "La pintura, las mejoras y las estadísticas no vuelven, ni los créditos gastados.");
  if (id == "pick_t") return Tr("Escolha o modelo", "Choose the model", "Elige el modelo");
  if (id == "pick") return Tr("Usar este modelo", "Use this model", "Usar este modelo");
  if (id == "pick_i") return Tr("Monta o barco com o modelo que está na imagem.", "Makes the boat with the model in the picture.", "Arma la lancha con el modelo de la imagen.");
  if (id == "pick_name") return t.boat.about.models.empty() ? " " : t.boat.about.models[size_t(t.model)].substr(t.boat.about.models[size_t(t.model)].rfind('/') + 1);
  // The site.
  if (id == "o_name") return offer ? offer->name : t.desk->Site().State() == mods::Network::kAsking ? Tr("Procurando...", "Looking...", "Buscando...") : Tr("Nenhum barco nesta lista", "No boat in this list", "Ninguna lancha en esta lista");
  if (id == "o_state") {
    const auto* i = offer ? Have(t, *offer) : nullptr;
    return !offer ? std::string(" ") : !i ? Tr("Ainda não instalado", "Not installed yet", "Aún no instalada") : Newer(*offer, *i) ? Tr("Instalado, com versão nova", "Installed, with a new version", "Instalada, con versión nueva") : Tr("Instalado", "Installed", "Instalada");
  }
  if (id == "o_facts") return offer ? Facts(t, *offer) : " ";
  if (id == "get") {
    const auto* i = offer ? Have(t, *offer) : nullptr;
    return t.desk->Downloading() ? Tr("Cancelar download", "Cancel the download", "Cancelar descarga") : !i ? Tr("Instalar", "Install", "Instalar") : Newer(*offer, *i) ? Tr("Atualizar", "Update", "Actualizar") : Tr("Remover", "Remove", "Quitar");
  }
  if (id == "get_i") {
    const auto* i = offer ? Have(t, *offer) : nullptr;
    if (i && !Newer(*offer, *i) && !t.desk->Downloading()) return mods_tab::Words("drop_i");
    return Tr("Baixa e prepara o barco. Você pode continuar olhando os outros.", "Downloads and makes the boat ready. You can go on looking at the others.", "Descarga y prepara la lancha. Puedes seguir mirando las otras.");
  }
  if (id == "rate") return Tr("Avaliar", "Rate", "Valorar");
  if (id == "rate_i") return Tr("Dê de 1 a 5 estrelas. Não precisa de conta.", "Give 1 to 5 stars. No account is needed.", "Da de 1 a 5 estrellas. No hace falta cuenta.");
  if (id == "rate_mine") { const int n = offer ? t.desk->Stars().Stars(offer->id) : 0; return n ? Tr("Sua nota: ", "Your rating: ", "Tu nota: ") + std::to_string(n) + Tr(" de ", " of ", " de ") + "5" : Tr("Dê sua nota", "Give your rating", "Da tu nota"); }
  if (id == "star0") return Tr("Retirar nota", "Remove rating", "Quitar nota");
  if (id == "star0_i") return Tr("Tira a nota que você deu a este barco.", "Takes back the rating you gave this boat.", "Quita la nota que le diste a este barco.");
  if (id.size() == 5 && id.starts_with("star")) return std::string(1, id[4]) + (id[4] == '1' ? Tr(" estrela", " star", " estrella") : Tr(" estrelas", " stars", " estrellas"));
  if (id.size() == 7 && id.starts_with("star")) return mods_tab::Words("rate_i");
  if (id == "see") return Tr("Ver em 3D", "See in 3D", "Ver en 3D");
  if (id == "see_i") return Tr("Gire o barco e veja com e sem o turbo.", "Turn the boat and see it with and without the turbo.", "Gira la lancha y mírala con y sin el turbo.");
  if (id == "see_facts") {
    const auto size = t.report.high - t.report.low;
    return (t.bench && size.y > 0 ? t.boat.about.name + "  -  " + mods::ShapeName(t.report.shape, garage::Language()) + "  -  " + Metres(size.y) + " x " + Metres(size.x) + " m  -  " + Nozzles(int(Jets(t).size())) + SkinOn(t) : t.boat.about.name) + "\n" +
           Tr("Analógicos: girar.  RT e LT: aproximar e afastar.", "Sticks: turn.  RT and LT: closer and away.", "Sticks: girar.  RT y LT: acercar y alejar.");
  }
  if (id == "see_skin") return "SKIN";
  if (id == "see_view") return Tr("VISTA", "VIEW", "VISTA");
  if (id == "find") return t.search.empty() ? Tr("Procurar por nome", "Search by name", "Buscar por nombre") : Tr("Procurando: ", "Searching: ", "Buscando: ") + Short(t.search, 12);
  if (id == "find_t") return Tr("Procurar barco", "Search a boat", "Buscar lancha");
  if (id == "find_i") return Tr("Nome, autor ou casco. Vazio mostra todos.", "Name, author or hull. Empty shows them all.", "Nombre, autor o casco. Vacío muestra todas.");
  if (id == "view") return Tr("Abrir no site", "Open on the site", "Abrir en el sitio");
  if (id == "view_i") return Tr("Abre o navegador no barco, com tudo sobre ele.", "Opens the browser at the boat, with all there is about it.", "Abre el navegador en la lancha, con todo sobre ella.");
  // A ZIP.
  if (id == "z_name") return t.zips.empty() ? Tr("Nenhum ZIP encontrado", "No ZIP found", "Ningún ZIP encontrado") : Short(t.zips[size_t(t.zip)].name, 40);
  if (id == "z_state") return t.zips.empty() ? " " : t.zips[size_t(t.zip)].paint ? Tr("Pintura", "Paint", "Pintura") : Tr("Barco", "Boat", "Lancha");
  if (id == "z_facts") return t.zips.empty() ? Tr("O jogo procura em Downloads, na área de trabalho e ao lado do jogo.", "The game looks in Downloads, on the desktop and beside the game.", "El juego busca en Descargas, en el escritorio y junto al juego.")
                                             : Tr("Está em: ", "It is in: ", "Está en: ") + t.zips[size_t(t.zip)].place + "\n" + Tr("O arquivo continua onde está. Ele é conferido antes de entrar no jogo.", "The file stays where it is. It is checked before it goes in the game.", "El archivo sigue donde está. Se revisa antes de entrar al juego.");
  if (id == "take") return Tr("Instalar este", "Install this one", "Instalar este");
  if (id == "take_i") return Tr("Confere o arquivo inteiro e prepara o barco ou a pintura.", "Checks the whole file and makes the boat or the paint ready.", "Revisa todo el archivo y prepara la lancha o la pintura.");
  if (id == "seek") return Tr("Procurar de novo", "Look again", "Buscar de nuevo");
  if (id == "seek_i") return Tr("Use depois de baixar ou copiar um arquivo.", "Use it after you download or copy a file.", "Úsalo después de descargar o copiar un archivo.");
  // Removed.
  if (id == "g_name") return t.gone.empty() ? Tr("Nenhum barco removido", "No boat removed", "Ninguna lancha quitada") : t.gone[size_t(t.removed)].second.name;
  if (id == "g_facts") { if (t.gone.empty()) return " "; const auto& a = t.gone[size_t(t.removed)].second; return Tr("Versão ", "Version ", "Versión ") + a.version + (a.author.empty() ? "" : "  -  " + a.author) + "\n" + (Returns(t, t.gone[size_t(t.removed)]) ? Tr("Disponível para baixar de novo.", "It can be downloaded again.", "Se puede descargar de nuevo.") : t.desk->Site().State() == mods::Network::kAsking ? Tr("Procurando no site...", "Looking on the site...", "Buscando en el sitio...") : Tr("Não está no site agora. Para voltar, instale o ZIP dele.", "Not on the site now. To bring it back, install its ZIP.", "No está en el sitio ahora. Para que vuelva, instala su ZIP.")) + "\n" + Brief(a.description, 90); }
  if (id == "bring") return Tr("Baixar de novo", "Download again", "Descargar de nuevo");
  if (id == "bring_i") return Tr("O barco volta com a pintura e as melhorias que tinha.", "The boat comes back with the paint and the upgrades it had.", "La lancha vuelve con la pintura y las mejoras que tenía.");
  // A paint that arrived.
  if (id.starts_with("p_")) {
    const auto p = t.desk->Paint();
    if (!p) return " ";
    const auto& o = p->opened.paint;
    if (id == "p_t") return Tr("Pintura recebida", "Paint received", "Pintura recibida");
    if (id == "p_name") return o.name.empty() ? Tr("Pintura", "Paint", "Pintura") : o.name;
    if (id == "p_state") return Tr("Barco: ", "Boat: ", "Lancha: ") + (o.boat_name.empty() ? o.boat : o.boat_name);
    if (id == "p_facts") return std::to_string(o.design.stickers.size()) + Tr(" adesivos", " stickers", " pegatinas") + "\n" + (o.missing.empty() ? "" : std::to_string(o.missing.size()) + Tr(" imagem não veio junto e fica vazia.", " picture did not come along and stays empty.", " imagen no vino incluida y queda vacía.") + "\n") +
                                (p->here ? "" : Tr("Você ainda não tem este barco. A pintura fica guardada e aparece quando ele for instalado.", "You do not have this boat yet. The paint is kept and shows up once it is installed.", "Aún no tienes esta lancha. La pintura se guarda y aparece cuando se instale."));
    if (id == "p_keep") return Tr("Guardar como nova", "Keep as a new one", "Guardar como nueva");
    if (id == "p_keep_i") return Tr("Vai para Minhas pinturas, na garagem do barco.", "It goes to My paints, in the garage of the boat.", "Va a Mis pinturas, en el garaje de la lancha.");
    if (id == "p_over") return Tr("Substituir a minha", "Replace mine", "Reemplazar la mía");
    if (id == "p_over_i") return Tr("Você já tem uma pintura com este nome neste barco.", "You already have a paint with this name on this boat.", "Ya tienes una pintura con este nombre en esta lancha.");
    if (id == "p_over_q") return Tr("Substituir a sua pintura ", "Replace your paint ", "¿Reemplazar tu pintura ") + o.name + Tr(" por esta?", " with this one?", " por esta?");
    if (id == "p_boat") return Tr("Ver o barco no site", "See the boat on the site", "Ver la lancha en el sitio");
    if (id == "p_boat_i") return Tr("Guarda a pintura e mostra o barco dela para instalar.", "Keeps the paint and shows its boat to install.", "Guarda la pintura y muestra su lancha para instalar.");
  }
  // The workshop.
  if (id == "f_facts") {
    if (!t.bench) return " ";
    if (const auto e = t.bench->Error(); !e.empty()) return mods::Reason(e, garage::Language());
    const auto size = t.report.high - t.report.low;
    if (size.y <= 0) return Tr("Abrindo o barco...", "Opening the boat...", "Abriendo la lancha...");
    return mods::ShapeName(t.report.shape, garage::Language()) + "  -  " + Metres(size.y) + " x " + Metres(size.x) + " x " + Metres(size.z) + " m  -  " + Nozzles(int(Jets(t).size())) + "\n" +
           (t.adding ? Tr("Analógico esquerdo: mira. A: põe o bocal. B: desiste.", "Left stick: aim. A: puts the nozzle. B: gives up.", "Stick izquierdo: mira. A: pone la boquilla. B: desiste.") : Tr("Analógico direito: girar. RT e LT: aproximar e afastar. X: turbo.", "Right stick: turn. RT and LT: closer and away. X: turbo.", "Stick derecho: girar. RT y LT: acercar y alejar. X: turbo."));
  }
  if (id == "f_x") return "TURBO";
  if (id == "f_y") return Tr("DESFAZER", "UNDO", "DESHACER");
  if (id == "f_jets") return Tr("Propulsores", "Thrusters", "Propulsores");
  if (id == "f_jets_i") return Tr("De onde sai a chama do turbo: mover, criar, espelhar e excluir.", "Where the flame of the turbo comes out: move, add, mirror and delete.", "De dónde sale la llama del turbo: mover, crear, reflejar y eliminar.");
  if (id == "f_reset") return Tr("Restaurar detecção", "Restore detection", "Restaurar detección");
  if (id == "f_reset_i") return Tr("Volta tudo ao que o jogo detectou sozinho. Desfazer traz de volta.", "Everything goes back to what the game detected. Undo brings it back.", "Todo vuelve a lo que el juego detectó. Deshacer lo recupera.");
  if (id == "f_save") return Tr("Salvar", "Save", "Guardar");
  if (id == "f_save_i") return Tr("Guarda as correções e prepara o barco de novo.", "Keeps the corrections and makes the boat again.", "Guarda las correcciones y prepara la lancha de nuevo.");
  if (id == "f_ask") return Tr("Você mudou o barco. Quer salvar?", "You changed the boat. Save it?", "Cambiaste la lancha. ¿Quieres guardar?");
  if (id == "j_add") return Tr("Adicionar", "Add", "Añadir");
  if (id == "j_add_i") return Tr("Mire no bocal com o analógico esquerdo e aperte A.", "Aim at the nozzle with the left stick and press A.", "Apunta a la boquilla con el stick izquierdo y pulsa A.");
  if (id == "j_mirror") return Tr("Espelhar", "Mirror", "Reflejar");
  if (id == "j_mirror_i") return Tr("Cria um igual do outro lado do barco.", "Makes one like it on the other side of the boat.", "Crea una igual al otro lado de la lancha.");
  if (id == "j_drop") return Tr("Excluir", "Delete", "Eliminar");
  if (id == "j_drop_i") return Tr("Tira o bocal escolhido. Desfazer traz de volta.", "Takes the picked nozzle off. Undo brings it back.", "Quita la boquilla elegida. Deshacer la recupera.");
  if (id == "j_none") return Tr("Sem chama", "No flame", "Sin llama");
  if (id == "j_none_i") return Tr("Tira todos. O impulso continua funcionando.", "Takes them all off. The boost keeps working.", "Quita todas. El impulso sigue funcionando.");
  return id;
}

// ---- the picture, drawn over the screen by the window --------------------------------------------------------------
class Frame : public rex::ui::ImGuiDialog {
 public:
  explicit Frame(rex::ui::ImGuiDrawer* drawer) : rex::ui::ImGuiDialog(drawer) {}
  bool WantsContinuousRepaint() const override { return false; }  // with the frames of the game

 protected:
  void OnDraw(ImGuiIO& io) override {
    std::shared_ptr<const mods::Shown> shown;
    mods::Desk::Picture picture;
    std::string note;
    bool flame, adding, wide, list, bare;
    int jet, first = 0, lines = 0;
    std::optional<std::array<int, 5>> bars;
    float cx, cy;
    {
      auto& t = Get();
      std::lock_guard guard(t.lock);
      if (!t.drawn) return;
      shown = t.shown; picture = t.picture; note = t.note; flame = t.flame; adding = t.adding; jet = t.jet; cx = t.cx; cy = t.cy; wide = t.screen == "RwModView";
      list = IsList(t.screen); bare = t.screen == "RwModZip" || t.screen == "RwModGone";
      if (list) first = t.first, lines = Lines(t), bars = t.bars;
    }
    if (shown) picture = {shown, &shown->image};
    if (picture != last_) {
      last_ = picture;
      texture_ = picture ? imgui_drawer()->CreateTextureRGBA(uint32_t(picture->width), uint32_t(picture->height), reinterpret_cast<const uint8_t*>(picture->pixels.data())) : nullptr;
    }
    const float across = float(aspect::Across()) * io.DisplaySize.x, down = float(aspect::Down()) * io.DisplaySize.y, k = across / 1280;
    const ImVec2 at((io.DisplaySize.x - across) / 2 + kX * k, (io.DisplaySize.y - down) / 2 + (wide ? kWideY : kY) * down / 720), to(at.x + (wide ? kWideW : kW) * k, at.y + (wide ? kWideH : kH) * down / 720);
    const float w = to.x - at.x, h = to.y - at.y;
    auto* draw = ImGui::GetBackgroundDrawList();
    const bool plain = bare;
    if (!plain) draw->AddRectFilled(at, to, IM_COL32(10, 28, 48, 255));
    if (texture_ && !plain) {
      const float have = float(picture->width) / float(picture->height), want = w / h, cut = have > want ? (1 - want / have) / 2 : 0, trim = have < want ? (1 - have / want) / 2 : 0;
      draw->AddImage(reinterpret_cast<ImTextureID>(texture_.get()), at, to, ImVec2(cut, trim), ImVec2(1 - cut, 1 - trim));
      if (shown) mods::DrawJets(draw, *shown, at, w, h, wide ? -2 : jet, flame, k);
    }
    if (!plain) draw->AddRect(at, to, IM_COL32(214, 224, 234, 255), 0, 0, 2 * k);
    if (adding) {
      const ImVec2 c(at.x + cx * w, at.y + cy * h);
      for (const auto& [color, wide] : {std::pair{IM_COL32(0, 0, 0, 200), 4 * k}, {IM_COL32(255, 214, 70, 255), 2 * k}}) {
        draw->AddCircle(c, 13 * k, color, 32, wide);
        for (const auto& [x, y] : {std::pair{1.f, 0.f}, {-1.f, 0.f}, {0.f, 1.f}, {0.f, -1.f}}) draw->AddLine(ImVec2(c.x + x * 7 * k, c.y + y * 7 * k), ImVec2(c.x + x * 20 * k, c.y + y * 20 * k), color, wide);
      }
    }
    const auto spot = [&](float x, float y) { return ImVec2((io.DisplaySize.x - across) / 2 + x * k, (io.DisplaySize.y - down) / 2 + y * down / 720); };
    if (bars) for (int i = 0; i < 5; ++i) mods::DrawBar(draw, spot(float(kX + 116 + i / 3 * 262), float(kBarsY + 4 + i % 3 * 17)), 13 * k, 10 * down / 720, (*bars)[size_t(i)]);
    if (list && lines > kLines) {  // where the list is
      const float top = float(kLineY), high = float(kLines * kLineH - 4), thumb = std::max(28.f, high * kLines / float(lines)), y = top + (high - thumb) * float(first) / float(lines - kLines);
      draw->AddRectFilled(spot(kListX + kListW - 16, top), spot(kListX + kListW - 10, top + high), IM_COL32(8, 30, 56, 190));
      draw->AddRectFilled(spot(kListX + kListW - 16, y), spot(kListX + kListW - 10, y + thumb), IM_COL32(255, 206, 44, 255));
    }
    if (!note.empty()) {
      const float size = 17 * k;
      auto* font = ImGui::GetFont();
      const auto box = font->CalcTextSizeA(size, w - 40 * k, w - 40 * k, note.c_str());
      const ImVec2 a(at.x + (w - box.x) / 2, texture_ ? at.y + 12 * k : at.y + (h - box.y) / 2);
      draw->AddRectFilled(ImVec2(a.x - 9 * k, a.y - 6 * k), ImVec2(a.x + box.x + 9 * k, a.y + box.y + 6 * k), IM_COL32(4, 14, 26, 205), 5 * k);
      draw->AddText(font, size, a, IM_COL32(232, 242, 252, 255), note.c_str(), nullptr, w - 40 * k);
    }
  }

 private:
  mods::Desk::Picture last_;
  std::unique_ptr<rex::ui::ImmediateTexture> texture_;
};
}  // namespace ht::mods_tab

namespace ht::menu_screens {
// ---- screens -------------------------------------------------------------------------------------------------------
inline Tree ModPage(const std::string& id, const std::string& title, const std::string& sub, std::vector<Footer> footer) {
  auto t = Blank(id, title, sub, std::move(footer), false);
  Command(t, "In", "m:in:" + id);
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  On(t, "PadB", "m:back");
  t.Add("Events", "Pop", "AkUIEventEntity", {{"Event", T("RwPop")}});
  t.Connect("Events/Pop", "Trigger", "Actions/PopScreen", "Trigger");
  t.Add("", "List", "AkUIContainerEntity");
  Label(t, "Waiting", "Rwb_line", "RwWait", 490, 604, 700);
  return t;
}
// The picture (drawn by mods_tab::Frame) and, under it, a name, a state and some lines.
inline void ModCard(Tree& t, const char* name, const char* state, const char* facts) {
  using namespace mods_tab;
  Picture(t, "List", "Back", art::Panel(float(kW + 24), 408), kX - 12, kY - 12, kW + 24, 408, 2);
  int y = kY + kH + 8;
  if (name) { Line(t, "List", "Name", std::string("Rwb_") + name, "RwCardOff", kX + 6, y, kW - 12, 24); y += 24; }
  if (state) { Line(t, "List", "State", std::string("Rwb_") + state, "RwCardOffText", kX + 6, y, kW - 12, 20); y += 21; }
  Line(t, "List", "Facts", std::string("Rwb_") + facts, "RwCardOffText", kX + 6, y, kW - 12, 596 - y, "left", true);
}
inline void ModButtons(Tree& t, const std::vector<std::pair<std::string, std::string>>& list, int& y, std::vector<std::string>& chain, int x = 910, int step = 36) {  // the text and its command
  std::vector<Button> all;
  for (const auto& [text, command] : list) all.push_back({"B_" + text, "Rwb_" + text, "Rwb_" + text + "_i", "", "m:" + command});
  GarageButtonsOn(t, all, y, chain, x, step);
}
// The list: its panel, its lines and the gold strip of the picked one (ModsFrame moves it).
inline void ModList(Tree& t, const char* help) {
  using namespace mods_tab;
  Picture(t, "List", "Rows", art::Panel(float(kListW), 408), kListX, kY - 12, kListW, 408, 2);
  Line(t, "List", "Head", "Rwb_q_head", "RwGain", kListX + 20, kY - 8, 400, 30);
  Line(t, "List", "Count", "Rwb_q_count", "RwCardOffText", kListX + kListW - 192, kY - 8, 170, 30, "right");
  for (int i = 0; i < kLines; ++i) {
    const auto k = std::to_string(i);
    const int y = kLineY + i * kLineH;
    Picture(t, "List", "On" + k, art::LetterKey(float(kListW - 34), float(kLineH - 3), 12, 2), kListX + 10, y, kListW - 34, kLineH - 3, 0, false);
    for (const auto& [end, name, note] : {std::tuple{"o", "RwCardOn", "RwCardOnText"}, {"f", "RwCardOff", "RwCardOffText"}}) {
      Line(t, "List", "N" + k + end, "Rwb_q" + k + "n" + end, name, kListX + 32, y + 2, 340, 30);
      Line(t, "List", "V" + k + end, "Rwb_q" + k + "v" + end, note, kListX + kListW - 276, y + 2, 230, 30, "right");
    }
    for (const char* what : {"Show", "Hide"}) {
      const auto event = "RwLine" + k + what;
      t.Add("Events", event, "AkUIEventEntity", {{"Event", T(event)}});
      t.Connect("Events/" + event, "Trigger", "List/On" + k, what);
    }
    if (t.name == "RwModSite") DotSteps(t, "List", "New" + k, kListX + 9, y + 5, -7, kRowDots);
  }
  t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T(std::string("Rwb_") + help)}});
  t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
}
inline void ModBars(Tree& t) {
  for (int i = 0; i < 5; ++i) Line(t, "List", "Bar" + std::to_string(i), "Rwb_v" + std::to_string(i), "RwCardOffText", mods_tab::kX + 6 + i / 3 * 262, mods_tab::kBarsY + i % 3 * 17, 108, 18);
}
inline std::optional<Tree> ModScreen(std::string_view name) {
  if (!name.starts_with("RwMod")) return {};
  auto& tab = mods_tab::Get();
  std::lock_guard guard(tab.lock);
  const Footer back{"Common_Back", "ButtonCancel"}, accept{"Common_Accept", "ButtonAccept"};
  const std::string id(name);
  std::vector<std::string> chain;
  int y = 196;
  if (id == "RwMods") {
    auto t = ModPage(id, "Rwb_t", "Rwt_title", {accept, back});
    y = 189;
    ModButtons(t, {{"mine", "go:RwModMine"}, {"site", "go:RwModSite"}, {"ask", "ask"}, {"zip", "go:RwModZip"}, {"gone", "go:RwModGone"}, {"folder", "folder"}, {"restart", "restart"}}, y, chain, 756, 40);
    Chain(t, chain);
    NewsDot(t, 2, "Buttons/B_site", "Events/Enter", 229);
    for (const char* s : {"RwModMine", "RwModSite", "RwModZip", "RwModGone"}) Goes(t, s);
    Asks(t, "RwAskRestart", "Rwb_restart_q", "m:restart_yes"); Asks(t, "RwAskLeave", "Rwb_restart_q", "m:restart_yes"); Asks(t, "RwAskStop", "Rwb_stop_q", "m:close");
    Command(t, "Later", "m:close");
    t.Connect("Actions/RwAskLeave", "OnNo", "Actions/Later", "Trigger");
    Picture(t, "List", "Back", art::Panel(452, 190), 76, 300, 452, 190, 2);
    Line(t, "List", "Name", "Rwb_sum_t", "RwCardOff", 100, 314, 404, 28);
    Line(t, "List", "Facts", "Rwb_sum", "RwCardOffText", 100, 346, 404, 130, "left", true);
    return t;
  }
  if (id == "RwModMine") {
    auto t = ModPage(id, "Rwb_mine_t", "Rwb_t", {{"Rwb_options_x", "ButtonAccept"}, back});
    ModList(t, "q_i");
    On(t, "PadA", "m:boat");
    Goes(t, "RwModBoat");
    ModCard(t, "my_name", "my_state", "my_short"); ModBars(t);
    return t;
  }
  if (id == "RwModBoat") {
    using mods::State;
    auto t = ModPage(id, "Rwb_mine_t", "Rwb_t", {accept, back});
    const auto& i = tab.boat;
    const bool good = i.state == State::kReady || i.state == State::kReview;
    const auto* offer = i.about.declared ? mods_tab::OfferOf(tab, i.about.id) : nullptr;
    std::vector<std::pair<std::string, std::string>> list;
    if (offer && mods_tab::Newer(*offer, i)) list.push_back({"update", "update"});
    if (i.error == "zip-many") list.push_back({"models", "models"});
    if (i.state == State::kOther) list.push_back({"use", "use"});
    if (good || i.state == State::kOff) list.push_back({"see", "see"});
    if (good) list.push_back({"fix", "go:RwModFix"});
    if (good || i.state == State::kOff) list.push_back({"toggle", "toggle"});
    if (!i.about.declared && good) { if (i.about.id != mods::Store::OwnId(i.about)) list.push_back({"split", "split"}); else list.push_back({"join", "joins"}); }
    if (i.old && i.error.empty()) list.push_back({"old", "old"});
    list.push_back({"drop", good || i.state == State::kOff ? "go:RwModDrop" : "ask:RwAskDrop"});
    ModButtons(t, list, y, chain, 756, 40);
    Chain(t, chain);
    for (const char* s : {"RwModFix", "RwModPick", "RwModJoin", "RwModView", "RwModDrop"}) Goes(t, s);
    Asks(t, "RwAskDrop", "Rwb_drop_q", "m:drop");
    ModCard(t, "b_name", "b_state", "b_facts");
    return t;
  }
  if (id == "RwModPick" || id == "RwModJoin") {
    const bool pick = id == "RwModPick";
    auto t = ModPage(id, pick ? "Rwb_pick_t" : "Rwb_join", "Rwb_t", {{"Rwb_this_x", "ButtonAccept"}, back});
    ModList(t, pick ? "pick_i" : "q_join_i");
    On(t, "PadA", pick ? "m:pick" : "m:join");
    ModCard(t, pick ? "pick_name" : "b_name", nullptr, pick ? "b_name" : "b_facts");
    return t;
  }
  if (id == "RwModGone") {
    auto t = ModPage(id, "Rwb_gone_t", "Rwb_t", {{"Rwb_bring_x", "ButtonAccept"}, {"Rwb_wipe_x", "Button_X"}, back});
    ModList(t, "bring_i");
    On(t, "PadA", "m:bring"); On(t, "PadX", "m:ask:RwAskWipe");
    Asks(t, "RwAskWipe", "Rwb_d_all_q", "m:wipe");
    Picture(t, "List", "Back", art::Panel(452, 190), 76, 196, 452, 190, 2);
    Line(t, "List", "Name", "Rwb_g_name", "RwCardOff", 100, 212, 404, 28);
    Line(t, "List", "Facts", "Rwb_g_facts", "RwCardOffText", 100, 246, 404, 130, "left", true);
    return t;
  }
  if (id == "RwModSite") {
    auto t = ModPage(id, "Rwb_site_t", "Rwb_t", {{"Rwb_options_x", "ButtonAccept"}, {"Rwb_find_x", "Button_X"}, {"Rwb_best_x", "Button_Y"}, back});
    ModList(t, "q_site_i");
    On(t, "PadA", "m:offer"); On(t, "PadX", "m:find"); On(t, "PadY", "m:best");
    for (const char* s : {"RwModSearch", "RwModOffer"}) Goes(t, s);
    ModCard(t, "o_name", "o_state", "o_short"); ModBars(t);
    return t;
  }
  if (id == "RwModOffer") {  // what can be done with a boat of the site
    auto t = ModPage(id, "Rwb_site_t", "Rwb_t", {accept, back});
    std::vector<std::pair<std::string, std::string>> list{{"get", "get"}, {"see", "see_site"}, {"rate", "go:RwModRate"}, {"view", "view"}};
    if (const auto* o = mods_tab::Listed(tab); o && !o->community) list.erase(list.begin() + 2);  // the site takes stars of the others only
    ModButtons(t, list, y, chain, 756, 40);
    Chain(t, chain);
    for (const char* s : {"RwModView", "RwModDrop", "RwModRate"}) Goes(t, s);
    ModCard(t, "o_name", "o_state", "o_facts");
    return t;
  }
  if (id == "RwModRate") {  // the stars of the player, without an account
    auto t = ModPage(id, "Rwb_rate", "Rwb_site_t", {accept, back});
    std::vector<std::pair<std::string, std::string>> list;
    for (const char* n : {"5", "4", "3", "2", "1"}) list.push_back({std::string("star") + n, std::string("star") + n});
    if (tab.desk) if (const auto* o = mods_tab::Listed(tab); o && tab.desk->Stars().Stars(o->id)) list.push_back({"star0", "star0"});
    ModButtons(t, list, y, chain, 756, 40);
    Chain(t, chain);
    ModCard(t, "o_name", "rate_mine", "o_facts");
    return t;
  }
  if (id == "RwModDrop") {
    auto t = ModPage(id, "Rwb_drop_t", "Rwb_t", {accept, back});
    ModButtons(t, {{"d_list", "drop"}, {"d_all", "ask:RwAskWipe"}}, y, chain, 756, 40);
    Chain(t, chain);
    Asks(t, "RwAskWipe", "Rwb_d_all_q", "m:drop_all");
    ModCard(t, "b_name", "b_state", "b_facts");
    return t;
  }
  if (id == "RwModView") {  // the boat and nothing else
    auto t = ModPage(id, "Rwb_see", "Rwb_t", {{"Rwb_f_x", "ButtonAccept"}, {"Rwb_see_view", "Button_X"}, {"Rwb_see_skin", "Button_Y"}, back});
    Picture(t, "List", "Back", art::Panel(float(mods_tab::kWideW + 24), 456), mods_tab::kX - 12, mods_tab::kWideY - 12, mods_tab::kWideW + 24, 416, 2);
    Line(t, "List", "Facts", "Rwb_see_facts", "RwCardOffText", mods_tab::kX + 6, mods_tab::kWideY + mods_tab::kWideH + 6, mods_tab::kWideW - 12, 48, "left", true);
    On(t, "PadA", "m:f_turbo"); On(t, "PadX", "m:see_next"); On(t, "PadY", "m:see_skin");
    return t;
  }
  if (id == "RwModZip") {
    auto t = ModPage(id, "Rwb_zip", "Rwb_t", {{"Rwb_take_x", "ButtonAccept"}, {"Rwb_seek_x", "Button_X"}, back});
    ModList(t, "take_i");
    On(t, "PadA", "m:take"); On(t, "PadX", "m:seek");
    Goes(t, "RwModPaint");
    Picture(t, "List", "Back", art::Panel(452, 190), 76, 196, 452, 190, 2);
    Line(t, "List", "Name", "Rwb_z_name", "RwCardOff", 100, 212, 404, 28);
    Line(t, "List", "State", "Rwb_z_state", "RwCardOffText", 100, 242, 404, 22);
    Line(t, "List", "Facts", "Rwb_z_facts", "RwCardOffText", 100, 270, 404, 110, "left", true);
    return t;
  }
  if (id == "RwModPaint") {
    auto t = ModPage(id, "Rwb_p_t", "Rwb_t", {accept, back});
    const auto p = tab.desk ? tab.desk->Paint() : nullptr;
    std::vector<std::pair<std::string, std::string>> list{{"p_keep", "keep"}};
    if (p && !p->over.empty()) list.push_back({"p_over", "ask:RwAskOver"});
    if (p && !p->here) for (const auto& o : tab.offers) if (mods::BoatId(o.id) == p->opened.paint.boat) { list.push_back({"p_boat", "keep_boat"}); break; }
    ModButtons(t, list, y, chain, 756, 40);
    Chain(t, chain);
    Goes(t, "RwModSite");
    Asks(t, "RwAskOver", "Rwb_p_over_q", "m:over");
    ModCard(t, "p_name", "p_state", "p_facts");
    return t;
  }
  if (id == "RwModSearch") {
    auto t = ModPage(id, "Rwb_find_t", "Rwb_site", {accept, back, {"Rwg_Zerase", "Button_X"}, {"Rwg_Zspace", "Button_Y"}});
    t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwb_find_i")}});
    t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
    LetterGridOn(t);
    return t;
  }
  if (id == "RwModFix" || id == "RwModJets") {
    const bool jets = id == "RwModJets";
    auto t = ModPage(id, jets ? "Rwb_f_jets" : "Rwb_fix", jets ? "Rwb_fix" : "Rwb_t", {back, {"Rwb_f_x", "Button_X"}, {"Rwb_f_y", "Button_Y"}});
    if (jets) {
      GarageRowsOn(t, {"j_which", "j_side", "j_ahead", "j_up", "j_turn", "j_tilt", "j_size", "j_part"}, y, chain, 34);
      ModButtons(t, {{"j_add", "j_add"}, {"j_mirror", "j_mirror"}, {"j_drop", "j_drop"}, {"j_none", "j_none"}}, y, chain, 910, 34);
    } else {
      GarageRowsOn(t, {"b_turn", "b_length", "b_height", "b_hull"}, y, chain);
      ModButtons(t, {{"f_jets", "go:RwModJets"}}, y, chain);
      GarageRowsOn(t, {"b_view", "b_water", "b_grid", "b_open"}, y, chain);
      ModButtons(t, {{"f_reset", "f_reset"}, {"f_save", "f_save"}}, y, chain);
      Goes(t, "RwModJets");
      Asks(t, "RwAskFix", "Rwb_f_ask", "m:f_save");
      Command(t, "Drop", "m:f_leave");
      t.Connect("Actions/RwAskFix", "OnNo", "Actions/Drop", "Trigger");
    }
    Chain(t, chain);
    On(t, "PadX", "m:f_turbo"); On(t, "PadY", "m:f_undo");
    ModCard(t, "b_name", nullptr, "f_facts");
    return t;
  }
  return {};
}
inline const GarageRow* FindModRow(std::string_view id) {
  if (id.size() > 2 && id[1] == '_' && (id[0] == 'b' || id[0] == 'j')) for (const auto& r : mods_tab::Rows()) if (id == r.id) return &r;
  return FindPhotoRow(id);
}
inline const bool kModRows = (MoreRows() = &FindModRow, true);

// ---- commands ------------------------------------------------------------------------------------------------------
inline void ModEmit(const PPCContext& ctx, uint8_t* base, const std::string& event) { if (const auto front = mods_tab::Get().front) Front() = front; Emit(ctx, base, event); }
inline void ModTell(const PPCContext& ctx, uint8_t* base, const std::string& text) { mods_tab::Get().quiet = 0; Refusal() = text; ModEmit(ctx, base, "RwTell"); }
inline void ModGo(const PPCContext& ctx, uint8_t* base, const std::string& screen) { auto& t = mods_tab::Get(); t.leaving = true; t.drawn = false; ModEmit(ctx, base, "RwGo" + screen); }
inline void ModPop(const PPCContext& ctx, uint8_t* base) { auto& t = mods_tab::Get(); t.leaving = true; t.drawn = false; ModEmit(ctx, base, "RwPop"); }
inline void ModOpenUrl(const PPCContext& ctx, uint8_t* base, const std::string& url) {
  if (std::getenv("HT_BOOT_TEST")) { REXLOG_INFO("[ht-mods] would open {}", url); return; }
  if (url.empty()) ModTell(ctx, base, Tr("Este barco não tem essa página.", "This boat has no such page.", "Esta lancha no tiene esa página."));
  else if (!SDL_OpenURL(url.c_str())) ModTell(ctx, base, Tr("Não foi possível abrir o navegador. O endereço é: ", "The browser could not be opened. The address is: ", "No se pudo abrir el navegador. La dirección es: ") + url);
}
inline std::vector<mods::Desk::Place> ZipPlaces() {
  std::vector<mods::Desk::Place> list;
  const auto add = [&](std::string name, const std::filesystem::path& at) { if (!at.empty()) list.push_back({std::move(name), at}); };
  const auto own = [](SDL_Folder which) { const char* at = SDL_GetUserFolder(which); return at ? mods::detail::Path(at) : std::filesystem::path(); };
  if (const char* test = std::getenv("HT_TEST_MOD_ZIPS")) { add("Teste", test); return list; }
  add("Downloads", own(SDL_FOLDER_DOWNLOADS));
  add(Tr("Área de trabalho", "Desktop", "Escritorio"), own(SDL_FOLDER_DESKTOP));
  add("PINTURAS", PlayerFolder("PINTURAS"));
  add(Tr("Pasta do jogo", "Folder of the game", "Carpeta del juego"), PlayerFolder("PINTURAS").parent_path());
  return list;
}
inline void ModLettersDone(const PPCContext& ctx, uint8_t* base) {
  auto& t = mods_tab::Get();
  t.search = paint::CleanName(garage::Now().text);
  mods_tab::List(t);
  ModPop(ctx, base);
}
inline void ModsRun(const PPCContext& ctx, uint8_t* base, const std::string& c) {
  using namespace mods_tab;
  auto& t = Get();
  std::lock_guard guard(t.lock);
  if (!c.starts_with("in:")) REXLOG_INFO("[ht-mods] tab: {}", c);
  if (c == "enter") {  // from the menu
    if (t.desk) Close(t);
    t.desk = std::make_unique<mods::Desk>(SettingsDirectory() / "mods", REXCVAR_GET(ht_mod_catalog), garage::Language());
    if (Menu().host.boats) Menu().host.boats(true);
    REXLOG_INFO("[ht-mods] tab opened");
    return Emit(ctx, base, "RwGoRwMods");
  }
  if (!t.desk) return Emit(ctx, base, "RwPop");
  auto& desk = *t.desk;
  if (c.starts_with("in:")) {
    t.screen = c.substr(3);
    t.dots.fill(99); t.front = Front(); t.quiet = 0; t.leaving = false; t.held = 0xFFFF;
    t.lit = -1; t.list_held = 0xFFFF; t.bars.reset();
    t.picture.reset(); t.note.clear();
    if (t.until == t.screen) t.until.clear();
    const bool typing = t.screen == "RwModSearch";
    garage::TypingFlag() = typing;
    if (typing) { garage::Seeing().held = 0xFFFF; garage::Now().text = t.search; OnLetters() = {}; OnLetters().shown = 0; }
    if (t.screen == "RwModFix" || (t.screen == "RwModView" && t.peek.empty())) OpenBench(t);
    else if (t.screen != "RwModJets" && t.screen != "RwModView") CloseBench(t);
    if (t.screen == "RwModZip") desk.FindZips(ZipPlaces());
    if (t.screen == "RwModSite" && desk.Site().State() == mods::Network::kOffline) desk.Site().Refresh();
    Follow(t);
    if (IsList(t.screen)) Reveal(t);
    return;
  }
  const auto busy = [&] {
    if (!desk.Busy()) return false;
    ModTell(ctx, base, Tr("Espere terminar: ", "Wait for this to end: ", "Espera a que termine: ") + desk.Status());
    return true;
  };
  const auto act = [&](const std::string& label, std::function<std::string()> work, std::string done = {}) { desk.Add(label, std::move(work), std::move(done)); t.until = "RwModMine"; ModPop(ctx, base); };
  auto& store = mods::Mine();
  const auto boat = t.boat;
  if (c == "back") {
    if (t.screen == "RwModSearch" && Erasing()) return;
    if (t.adding) { t.adding = false; return; }
    if (t.screen == "RwMods") {
      if (desk.Downloading()) return ModEmit(ctx, base, "RwAskStop");
      if (Changed() && !desk.Busy()) return ModEmit(ctx, base, "RwAskLeave");
      ModPop(ctx, base);
      return Close(t);
    }
    if (t.screen == "RwModFix") { if (mods::Text(t.plan) != mods::Text(t.saved)) return ModEmit(ctx, base, "RwAskFix"); }
    if (t.screen == "RwModPaint") desk.DropPaint();
    if (t.screen == "RwModView" && !t.bench && !t.peek.empty()) { desk.Cancel(); desk.DropPeek(); }
    return ModPop(ctx, base);
  }
  if (c == "close") { ModPop(ctx, base); return Close(t); }
  if (c == "ask:RwAskWipe" && t.screen == "RwModGone" && t.gone.empty()) return;
  if (c.starts_with("ask:")) { if (!busy()) ModEmit(ctx, base, c.substr(4)); return; }
  if (c.starts_with("go:")) {
    const auto to = c.substr(3);
    if (to == "RwModSite" && !Site(t)) return ModTell(ctx, base, Tr("O endereço do site está desligado nas opções.", "The address of the site is turned off in the options.", "La dirección del sitio está desactivada en las opciones."));
    if (to == "RwModFix" && busy()) return;
    if (to == "RwModSite") for (const auto k : t.listed) if (mods::News().Is(t.offers[k].id)) { t.site = t.offers[k].id; break; }  // straight to the new one
    return ModGo(ctx, base, to);
  }
  if (c == "ask") {
    const std::string catalog = REXCVAR_GET(ht_mod_catalog), site = catalog.empty() ? mods::kCatalog : catalog;  // the page beside the list of boats
    return ModOpenUrl(ctx, base, site.substr(0, site.rfind('/')) + "/#pedidos");
  }
  if (c == "folder") { if (const auto why = store.Prepare(); !why.empty()) return ModTell(ctx, base, mods::Reason(why, garage::Language())); return ModOpenUrl(ctx, base, photo::FolderUrl(store.Folder())); }
  if (c == "restart") { if (busy()) return; return Changed() ? ModEmit(ctx, base, "RwAskRestart") : Say(ctx, base, mods_tab::Words("restart_i")); }
  if (c == "restart_yes") { if (busy()) return; ModPop(ctx, base); Close(t); if (Menu().host.restart) Menu().host.restart(); return; }
  // The boat picked in the list.
  if (c == "boat") {
    const auto* i = Mine(t);
    if (!i) return ModTell(ctx, base, mods_tab::Words("my_facts"));
    if (busy()) return;
    t.boat = *i; t.from = "RwModMine";
    return ModGo(ctx, base, "RwModBoat");
  }
  if (c == "update" || c == "use" || c == "toggle" || c == "split" || c == "old" || c == "models" || c == "joins") {
    if (busy()) return;
    const auto a = boat.about;
    if (c == "update") { if (const auto* o = OfferOf(t, a.id)) { desk.Install(*o); t.until = "RwModMine"; ModPop(ctx, base); } return; }
    if (c == "use") return act(a.name, [&store, a] { store.Pick(a.id, a.sha); return std::string(); });
    if (c == "toggle") return act(a.name, [&store, a, off = boat.state != State::kOff] { store.SetOff(a.id, off); return std::string(); });
    if (c == "split") return act(a.name, [&store, a] { store.Join(a, mods::Store::OwnId(a)); return std::string(); });
    if (c == "old") return act(a.name, [&store, b = boat.boat] { return store.Back(b); }, a.name + desk.InGame());
    if (c == "models") { t.model = 0; return ModGo(ctx, base, "RwModPick"); }
    t.joins.clear(); t.join = 0;
    std::map<std::string, std::string> boats;
    for (const auto& i : t.items) if (i.error.empty() && i.about.id != a.id) boats[i.about.id] = i.about.name + " " + i.about.version;
    for (const auto& [name, about] : t.gone) if (mods::BoatId(about.id) == name) boats.emplace(about.id, about.name + " " + about.version);
    t.joins.assign(boats.begin(), boats.end());
    if (t.joins.empty()) return ModTell(ctx, base, Tr("Não há outro barco de mod instalado ou removido.", "There is no other mod boat, installed or removed.", "No hay otra lancha de mod, instalada o quitada."));
    return ModGo(ctx, base, "RwModJoin");
  }
  if (c == "pick" && !boat.about.models.empty()) { if (busy()) return; return act(boat.file, [&store, sha = boat.about.sha, model = boat.about.models[size_t(t.model)]] { store.PickModel(sha, model); return std::string(); }); }
  if (c == "join" && !t.joins.empty()) { if (busy()) return; return act(boat.about.name, [&store, a = boat.about, to = t.joins[size_t(t.join)].first] { store.Join(a, to); return std::string(); }); }
  if (c == "drop" || c == "drop_all") {
    if (busy()) return;
    act(boat.about.name, [&store, boat, all = c == "drop_all"] { return store.Remove(boat, all); });
    if (t.from == "RwModSite") t.until = t.from;
    return;
  }
  if (c == "wipe" && !t.gone.empty()) { if (busy()) return; const auto gone = t.gone[size_t(t.removed)]; return desk.Add(gone.second.name, [&store, gone] { return store.Forget(gone.first, gone.second.id); }); }
  if (c == "bring" && !t.gone.empty()) {
    if (busy()) return;
    const auto& [name, about] = t.gone[size_t(t.removed)];
    if (!Returns(t, t.gone[size_t(t.removed)])) return ModTell(ctx, base, Tr("Este barco não está no site agora. Se você tem o ZIP dele, use Instalar ZIP.", "This boat is not on the site now. If you have its ZIP, use Install a ZIP.", "Esta lancha no está en el sitio ahora. Si tienes su ZIP, usa Instalar ZIP."));
    if (const auto* o = OfferOf(t, about.id); o && o->fresh && o->Whole()) return desk.Install(*o);
    return desk.Add(about.name, [&store, b = name] { return store.Back(b); }, about.name + desk.InGame());
  }
  if (c == "see") { t.peek.clear(); return ModGo(ctx, base, "RwModView"); }
  if (c == "see_next") return Look(t, t.view + 1);
  if (c == "see_skin") { if (const auto names = t.bench ? t.bench->Looks() : std::vector<std::string>(); names.size() > 1) t.look.skin = (t.look.skin + 1) % int(names.size()); return; }
  // The site.
  const auto* offer = Listed(t);
  if (c == "offer") return offer ? ModGo(ctx, base, "RwModOffer") : ModTell(ctx, base, mods_tab::Words("o_name"));
  if (c == "best") { t.best = !t.best; mods::Order(t.offers, t.best); List(t); t.site = t.listed.empty() ? std::string() : t.offers[t.listed.front()].id; return Reveal(t); }
  if (c == "find") return ModGo(ctx, base, "RwModSearch");
  if (c == "get") {
    if (desk.Downloading()) return desk.Cancel();
    if (!offer || busy()) return;
    if (const auto* i = Have(t, *offer); i && !Newer(*offer, *i)) { t.boat = *i; t.from = "RwModSite"; return ModGo(ctx, base, "RwModDrop"); }
    if (!offer->fresh || !offer->Whole()) return ModTell(ctx, base, Tr("Sem conexão com o site agora. Saia de Mods e entre de novo para tentar outra vez.", "No connection to the site now. Leave Mods and come in again to retry.", "Sin conexión con el sitio ahora. Sal de Mods y vuelve a entrar para reintentar."));
    desk.Install(*offer);
    return ModPop(ctx, base);  // to the list: another one may be looked at meanwhile
  }
  if (c == "see_site") {
    if (!offer || busy()) return;
    if (const auto* i = Have(t, *offer); i && !Newer(*offer, *i)) { t.boat = *i; t.peek.clear(); return ModGo(ctx, base, "RwModView"); }
    if (!offer->fresh || !offer->Whole()) return ModTell(ctx, base, Tr("Sem conexão com o site agora. Saia de Mods e entre de novo para tentar outra vez.", "No connection to the site now. Leave Mods and come in again to retry.", "Sin conexión con el sitio ahora. Sal de Mods y vuelve a entrar para reintentar."));
    t.boat = {}; t.boat.about.name = offer->name; t.peek = offer->id; t.report = {};
    desk.Peek(*offer);
    return ModGo(ctx, base, "RwModView");
  }
  if (c.starts_with("star") && c.size() == 5) {
    if (!offer || desk.Stars().Busy()) return;
    if (!offer->fresh) return ModTell(ctx, base, Tr("Sem conexão com o site agora. Saia de Mods e entre de novo para tentar outra vez.", "No connection to the site now. Leave Mods and come in again to retry.", "Sin conexión con el sitio ahora. Sal de Mods y entra de nuevo para reintentar."));
    if (desk.Stars().Own(offer->id)) return ModTell(ctx, base, Tr("Este barco é seu. As estrelas vêm dos outros jogadores.", "This boat is yours. The stars come from the other players.", "Este barco es tuyo. Las estrellas vienen de los demás jugadores."));
    t.rated = c[4] - '0';
    desk.Stars().Vote(offer->id, t.rated);
    return ModPop(ctx, base);
  }
  if (c == "view") { if (offer) ModOpenUrl(ctx, base, offer->viewer.empty() ? offer->page : offer->viewer); return; }
  // A ZIP and a paint.
  if (c == "take" && !t.zips.empty()) { if (!busy()) desk.Install(t.zips[size_t(t.zip)].file); return; }
  if (c == "seek") return desk.FindZips(ZipPlaces());
  if (c == "keep" || c == "over" || c == "keep_boat") {
    const auto p = desk.Paint();
    if (!p || busy()) return;
    const auto name = p->opened.paint.name;
    desk.Add(name, [p, over = c == "over"] { return share::Take(p->opened, nullptr, over ? p->over : std::string()); }, name + Tr(" foi guardada. Use na garagem do barco, em Minhas pinturas.", " was kept. Use it in the garage of the boat, in My paints.", " se guardó. Úsala en el garaje de la lancha, en Mis pinturas."));
    desk.DropPaint();
    if (c != "keep_boat") return ModPop(ctx, base);
    t.kind = -1; t.search.clear(); List(t);
    for (const auto& o : t.offers) if (mods::BoatId(o.id) == p->opened.paint.boat) t.site = o.id;
    return ModGo(ctx, base, "RwModSite");
  }
  // The workshop.
  if (!t.bench) return;
  if (c == "f_turbo") return t.turbo.Toggle(mods::Worn(t.report, t.look.skin), mods_tab::Now());
  if (c == "f_undo") {
    if (t.undo.empty()) return Say(ctx, base, Tr("Nada para desfazer.", "Nothing to undo.", "Nada que deshacer."));
    t.plan = t.undo.back(); t.undo.pop_back(); t.last_row.clear(); t.length = 0;
    t.jet = std::min(t.jet, int(Jets(t).size()) - 1);
    return Push(t);
  }
  if (c == "f_reset") { Keep(t); t.plan = mods::Untouched(t.boat); t.jet = -1; t.length = 0; return Push(t); }
  if (c == "f_save") {
    if (mods::Text(t.plan) == mods::Text(t.saved)) return Say(ctx, base, Tr("Nada mudou.", "Nothing changed.", "Nada cambió."));
    if (const auto e = t.bench->Error(); !e.empty()) return ModTell(ctx, base, mods::Reason(e, garage::Language()));
    if (busy()) return;
    return act(boat.about.name, [&store, b = boat.boat, fix = mods::Changes(t.plan, mods::Untouched(boat))] { store.SetFix(b, fix); return std::string(); }, boat.about.name + desk.InGame());
  }
  if (c == "f_leave") return ModPop(ctx, base);
  if (t.report.high.y <= t.report.low.y) return;  // still opening
  if (c == "j_add") {
    if (Jets(t).size() >= 8) return Say(ctx, base, Tr("O limite é de 8 bocais.", "The limit is 8 nozzles.", "El límite es de 8 boquillas."));
    t.adding = true; t.cx = t.cy = .5f; t.held = 0xFFFF;
    return Say(ctx, base, mods_tab::Words("j_add_i"));
  }
  if (c == "j_none") { Keep(t); t.plan.own_jets = true; t.plan.jets.clear(); t.jet = -1; return Push(t); }
  if (t.jet < 0 || t.jet >= int(Jets(t).size())) return Say(ctx, base, Tr("Escolha um bocal na primeira linha.", "Pick a nozzle in the first line.", "Elige una boquilla en la primera línea."));
  if (c == "j_mirror") {
    if (Jets(t).size() >= 8) return Say(ctx, base, Tr("O limite é de 8 bocais.", "The limit is 8 nozzles.", "El límite es de 8 boquillas."));
    if (t.bench->Behind()) return;  // its answer waits for what is being built
    Keep(t); const auto n = t.bench->Mirror(*Jet(t)); t.plan.jets.push_back(n); t.jet = int(t.plan.jets.size()) - 1; return Push(t);
  }
  if (c == "j_drop") { Keep(t); Jet(t); t.plan.jets.erase(t.plan.jets.begin() + t.jet); t.jet = -1; return Push(t); }
}

inline void PassDot(int place) { mods::News().Pass(place); }
// It breathes: up and down in two seconds and a half.
inline int Breath(int all) {
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count() / 2.5;
  const float at = float(t - std::floor(t));
  return int(std::lround((0.5f - 0.5f * std::cos(at * 6.2831853f)) * float(all - 1)));
}
inline void ShowDot(const PPCContext& ctx, uint8_t* base, const std::string& dot, int now, int& shown) {
  if (now == shown) return;
  if (now != 99) Emit(ctx, base, "Rw" + dot + "_" + std::to_string(now) + "Show");
  if (shown != 99) Emit(ctx, base, "Rw" + dot + "_" + std::to_string(shown) + "Hide");
  shown = now;
}
inline std::string DayWords(std::string_view id);
inline bool DotsOn() { return rex::cvar::GetFlagByName("ht_new_boat_notice") != "false"; }
inline std::string DayWords(std::string_view id, const challenges::Challenges::Now& now) {
  if (id.starts_with("title")) return Tr("Desafio do dia", "Daily challenge", "Reto del día");
  if (id.starts_with("text")) return history::TaskWords(now.task);
  const bool more = id.starts_with("more");  // the second line of the prize
  if (now.paid) return more ? Tr("Amanhã tem outro.", "Another one tomorrow.", "Mañana hay otro.") : Tr("Cumprido!", "Done!", "¡Cumplido!");
  const bool both = now.prize.credits && now.prize.points;
  return prizes::Words(more ? 0 : now.prize.credits, more || !both ? now.prize.points : 0, std::atoi(ht::GameText()("0", "1", "2")));
}
inline std::string DayWords(std::string_view id) { return DayWords(id, challenges::Mine().Today()); }
// Which parts of the challenge of the day are seen: the words in the largest size that stays inside the wave.
inline std::vector<std::string> DayLook(const challenges::Challenges::Now& now, bool* inside = nullptr) {
  constexpr float kEm = 7.2f, kLean = 1.1f;  // units of the screen for an em of a letter of size 1
  const auto wide = [&](const char* id, float size) { return letters::Wide(DayWords(id, now), true) * size * kEm * kLean; };
  const bool two = now.paid || (now.prize.credits && now.prize.points);
  size_t title = 0, prize = two, text = 0;
  while (wide("title", kDayTitle[title]) + 12 + std::max(wide("prize", kDayPrize[prize]), two ? wide("more", kDayPrize[prize]) : 0.0f) > kDayRight - kDayLeft) {
    if (prize + 1 < std::size(kDayPrize) && prize <= title + two) ++prize; else if (title + 1 < std::size(kDayTitle)) ++title; else if (prize + 1 < std::size(kDayPrize)) ++prize; else { if (inside) *inside = false; break; }
  }
  for (const auto words = DayWords("text", now);; ++text) {
    const float em = kDayText[text] * kEm;
    const auto lines = letters::Lines(words, false, kDayTextWide / em);
    bool fits = lines.size() * em * 0.96f <= 52;  // the water ends at the foot, and narrows there
    for (size_t i = 0; i < lines.size(); ++i) fits &= lines[i] * em <= std::min(float(kDayTextWide), 306.0f - 1.1f * (i + 1) * em);
    if (fits) break;
    if (text + 1 == std::size(kDayText)) { if (inside) *inside = false; break; }
  }
  const auto n = [](const char* name, size_t i) { return name + std::to_string(i); };
  std::vector<std::string> look = {"DayWave", n("DayFlag", size_t(now.step)), n("DayTitle", title), n("DayText", text)};
  if (two) { look.push_back(n("DayFirst", prize)); look.push_back(n("DayMore", prize)); } else look.push_back(n("DayPrize", prize));
  return look;
}
inline void DayFrame(const PPCContext& ctx, uint8_t* base, bool fresh) {
  static std::string key;
  static std::vector<std::string> seen;
  const bool on = mode::Reworked() && rex::cvar::GetFlagByName("ht_daily_challenge") != "false";
  const auto now = challenges::Mine().Today();
  const auto next = on ? std::to_string(now.step) + (now.paid ? "p" : "-") + DayWords("title") + DayWords("text") + DayWords("prize") + DayWords("more") : std::string("off");
  if (!fresh && next == key) return;
  key = next;
  const auto look = on ? DayLook(now) : std::vector<std::string>{};
  const auto in = [](const std::vector<std::string>& list, const std::string& name) { return std::find(list.begin(), list.end(), name) != list.end(); };
  for (const auto& name : DayParts())
    if (in(look, name)) { if (fresh || !in(seen, name)) Emit(ctx, base, "Rw" + name + "Show"); }
    else if (fresh || in(seen, name)) Emit(ctx, base, "Rw" + name + "Hide");
  seen = look;
  if (std::getenv("HT_BOOT_TEST") && std::getenv("HT_TEST_DAYS")) {  // every challenge there is, in this language
    int out = 0, count[8] = {};
    for (int day = 0; day < 365; ++day) {
      bool inside = true;
      const challenges::Challenges::Now it{challenges::Year()[size_t(day)], day, day % challenges::kRound, 0, 1, false, challenges::kPrizes[day % challenges::kRound]};
      const auto parts = DayLook(it, &inside);
      ++count[parts[3].back() - '0'];
      if (!inside) { ++out; REXLOG_ERROR("[ht-day] {} passes the wave: {} {}", day + 1, DayWords("text", it), DayWords("more", it)); }
      if (parts[3].back() > '2') REXLOG_INFO("[ht-day] small {} {} {}: {}", day + 1, parts[3], parts[4], DayWords("text", it));
    }
    REXLOG_INFO("[ht-day] 365 days, {} outside; sizes {} {} {} {} {} {}", out, count[0], count[1], count[2], count[3], count[4], count[5]);
  }
  if (std::getenv("HT_BOOT_TEST") && on) REXLOG_INFO("[ht-day] look {} {} {} {}: text {:.1f} em, title {:.1f} em", look[1], look[2], look[3], look[4], letters::Wide(DayWords("text"), false), letters::Wide(DayWords("title"), true));
}
inline void NewsFrame(const PPCContext& ctx, uint8_t* base) {
  auto& d = Dots();
  if (!d.screen || Front() != d.screen) return;
  const bool fresh = d.shown < 0;
  if (fresh) { for (int i = 0; i < art::kDots; ++i) Emit(ctx, base, "RwDot_" + std::to_string(i) + "Hide"); d.shown = 99; }
  if (!d.place) DayFrame(ctx, base, fresh);
  ShowDot(ctx, base, "Dot", DotsOn() && mods::News().Count(d.place) ? Breath(art::kDots) : 99, d.shown);
}

// Once a frame, from the pad of the screen in front; true: the pad is for the picture, not for the menu.
inline bool ModsAim() {
  auto& t = mods_tab::Get();
  if (!t.desk) return false;
  std::lock_guard guard(t.lock);
  if (t.hold && !pad::Read().buttons) t.hold = false;
  return (t.adding || t.hold) && Front() == t.front;
}
inline void ModListFrame(const PPCContext& ctx, uint8_t* base, float dt) {
  using namespace mods_tab;
  auto& t = Get();
  const auto p = pad::Read();
  const uint16_t now = uint16_t(p.buttons | menu::StickDirection(int(p.lx * 32767), int(p.ly * 32767)));
  uint16_t edge = t.list_held == 0xFFFF ? 0 : now & ~t.list_held;
  constexpr uint16_t kHeld = menu::kUp | menu::kDown | 0x300;  // these repeat
  t.repeat -= dt;
  if (edge) t.repeat = 0.34f;
  else if (now & kHeld && t.list_held != 0xFFFF && t.repeat <= 0) edge = now & kHeld, t.repeat = 0.075f;
  t.list_held = t.list_held == 0xFFFF && now ? 0xFFFF : now;  // what opened the screen has to be let go first
  const int n = Lines(t);
  int at = Picked(t);
  if (n) {
    // One step goes around the ends, a repeated one and a page stop there.
    const bool first = edge & now && t.repeat > 0.3f;
    if (edge & menu::kUp) at = at > 0 ? at - 1 : first ? n - 1 : 0;
    if (edge & menu::kDown) at = at < n - 1 ? at + 1 : first ? 0 : n - 1;
    if (edge & 0x100) at = std::max(0, at - (kLines - 1));
    if (edge & 0x200) at = std::min(n - 1, at + kLines - 1);
    if (at != Picked(t)) { SawPicked(t); Pick(t, at); SawPicked(t); }  // passed over
  }
  if (t.screen == "RwModSite" && edge & (menu::kWest | menu::kEast)) {
    const int dir = edge & menu::kEast ? 1 : -1;
    do t.kind = garage::Wrap(t.kind + 1 + dir, mods::kCategoryCount + 1) - 1; while (!Kinds(t, t.kind));
    List(t);
  }
  Reveal(t);
  if (t.screen == "RwModSite") for (int i = 0; i < kLines; ++i) {
    const size_t k = size_t(t.first + i);
    ShowDot(ctx, base, "New" + std::to_string(i), DotsOn() && k < t.listed.size() && mods::News().Is(t.offers[t.listed[k]].id) ? Breath(kRowDots) : 99, t.dots[i]);
  }
  t.bars = PickedBars(t);
  const int lit = Lines(t) ? Picked(t) - t.first : kLines;  // kLines: none
  if (lit == t.lit) return;
  for (int i = 0; i < kLines; ++i) if (i != lit && (t.lit < 0 || i == t.lit)) ModEmit(ctx, base, "RwLine" + std::to_string(i) + "Hide");
  if (lit < kLines) ModEmit(ctx, base, "RwLine" + std::to_string(lit) + "Show");
  t.lit = lit;
}
inline void ModsFrame(const PPCContext& ctx, uint8_t* base) {
  using namespace mods_tab;
  auto& t = Get();
  if (!t.desk) return;
  std::lock_guard guard(t.lock);
  const auto now = std::chrono::steady_clock::now();
  const float dt = std::clamp(std::chrono::duration<float>(now - t.frame).count(), 0.0f, 0.1f);
  t.frame = now;
  if (Front() == t.front) { ++t.quiet; t.seen = now; } else t.quiet = 0;
  if (now - t.seen > std::chrono::minutes(3) && !t.screen.empty()) { REXLOG_INFO("[ht-mods] tab left behind"); return Close(t); }
  Follow(t);
  auto& desk = *t.desk;
  const bool ready = t.quiet > 3 && !t.leaving;
  t.drawn = ready && (t.screen == "RwModMine" || t.screen == "RwModBoat" || t.screen == "RwModPick" || t.screen == "RwModJoin" || t.screen == "RwModSite" || t.screen == "RwModOffer" || t.screen == "RwModRate" || t.screen == "RwModZip" || t.screen == "RwModGone" || t.screen == "RwModPaint" || t.screen == "RwModView" || t.screen == "RwModDrop" || t.bench);
  if (!ready) return;
  if (!t.until.empty() && t.until != t.screen) return ModPop(ctx, base);
  t.until.clear();
  if (t.screen == "RwModSearch") return LettersFrame(ctx, base, pad::Read(), dt, &ModLettersDone);
  if (IsList(t.screen)) ModListFrame(ctx, base, dt);
  if (t.screen == "RwModOffer" || (t.screen == "RwModSite" && t.quiet > 150)) mods_tab::SawPicked(t);  // stopped on it
  // What there is to say, one at a time.
  if (t.quiet > 12) {
    if (const auto w = desk.Said()) {
      if (w->bad) return ModTell(ctx, base, w->text);
      notice::Say(Tr("Mods", "Mods", "Mods"), w->text);
    }
    if (t.rated >= 0 && !desk.Stars().Busy()) {  // what the site said of the stars
      const int stars = std::exchange(t.rated, -1);
      const auto why = desk.Stars().Problem();
      if (why == mods::Account::Trouble::kRefused) return ModTell(ctx, base, Tr(mods::kVoteRefused[0], mods::kVoteRefused[1], mods::kVoteRefused[2]));
      if (why == mods::Account::Trouble::kEnded) return ModTell(ctx, base, Tr("A ligação com a conta do site terminou. Avalie de novo para enviar a nota sem conta.", "The link to the account of the site ended. Rate again to send the rating without an account.", "La vinculación con la cuenta del sitio terminó. Valora de nuevo para enviar la nota sin cuenta."));
      if (why != mods::Account::Trouble::kNone) return ModTell(ctx, base, Tr("Sem conexão com o site. A nota não foi enviada.", "No connection to the site. The rating was not sent.", "Sin conexión con el sitio. La nota no se envió."));
      notice::Say(Tr("Mods", "Mods", "Mods"), stars ? Tr("Nota enviada. Obrigado!", "Rating sent. Thank you!", "Nota enviada. ¡Gracias!") : Tr("Nota retirada.", "Rating removed.", "Nota quitada."));
      desk.Site().Refresh();
    }
    if (t.screen == "RwModZip" && desk.Paint()) return ModGo(ctx, base, "RwModPaint");
  }
  // The picture.
  const auto of_boat = [&](const Item& i) {
    t.picture = i.build.empty() ? nullptr : desk.Get("mine " + i.build, 0, [i]() -> std::optional<texture::Image> { auto r = mods::Mine().Boat(i, false); return r ? std::optional(std::move(r->photo)) : std::nullopt; });
    t.note = t.picture ? "" : i.build.empty() ? Tr("Sem imagem", "No picture", "Sin imagen") : Tr("Carregando...", "Loading...", "Cargando...");
  };
  if (t.screen == "RwModMine") { if (const auto* i = Mine(t)) of_boat(*i); else { t.picture.reset(); t.note = Tr("Nenhum barco", "No boat", "Ninguna lancha"); } }
  else if (t.screen == "RwModBoat" || t.screen == "RwModJoin" || t.screen == "RwModDrop") of_boat(t.boat);
  else if (t.screen == "RwModSite" || t.screen == "RwModOffer" || t.screen == "RwModRate") {
    const auto* o = Listed(t);
    t.picture = !o || o->preview.empty() ? nullptr : desk.Get("site " + o->id + " " + o->version, desk.Site().Turn(), [&site = desk.Site(), o = *o]() -> std::optional<texture::Image> { const auto bytes = site.Cover(o); return bytes.empty() ? std::nullopt : mods::Decoded(bytes); });
    t.note = t.picture ? "" : !o ? Tr("Nenhum barco", "No boat", "Ninguna lancha") : o->preview.empty() ? Tr("Sem imagem", "No picture", "Sin imagen") : Tr("Carregando...", "Loading...", "Cargando...");
  } else if (t.screen == "RwModPick" && !t.boat.about.models.empty()) {
    const auto model = t.boat.about.models[size_t(t.model)];
    t.picture = desk.Get("model " + t.boat.about.sha + model, 0, [item = t.boat, model]() -> std::optional<texture::Image> {
      auto one = item; one.about.model = model;
      std::string error;
      const auto built = mods::Mine().Try(one, mods::Look(item.from, model).plan, error);
      return built ? std::optional(mods::Store::Portrait(*built)) : std::nullopt;
    });
    t.note = t.picture ? "" : Tr("Preparando a imagem...", "Preparing the picture...", "Preparando la imagen...");
  } else if (t.screen == "RwModPaint") {
    if (const auto p = desk.Paint()) t.picture = desk.Get("paint " + std::to_string(reinterpret_cast<uintptr_t>(p.get())), 0, [p]() -> std::optional<texture::Image> { const auto& b = p->opened.picture; return b.empty() ? std::nullopt : stickers::Decode({b.begin(), b.end()}); });
  }
  if (t.screen == "RwModView" && !t.bench) {  // on its way from the site
    t.picture.reset();
    if (const auto item = desk.Peeked()) { t.boat = *item; OpenBench(t); }
    else { const auto s = desk.Status(); t.note = s.empty() ? Tr("Não foi possível abrir o barco.", "The boat could not be opened.", "No se pudo abrir la lancha.") : s; }
  }
  if (!t.bench) return;
  // The workshop.
  t.picture.reset();
  t.report = t.bench->About();
  if (t.length > 0 && !t.bench->Behind() && std::fabs(t.report.high.y - t.report.low.y - t.length) < .02f) t.length = 0;
  if (const auto touch = t.bench->Touched()) {
    if (touch->hit && Jets(t).size() < 8) {
      Keep(t);
      if (!t.plan.own_jets) { t.plan.own_jets = true; t.plan.jets = t.report.jets; }
      t.plan.jets.push_back(touch->nozzle); t.jet = int(t.plan.jets.size()) - 1;
      Push(t);
    } else Say(ctx, base, Tr("A mira não estava sobre o barco.", "The aim was not over the boat.", "La mira no estaba sobre la lancha."));
  }
  const bool alone = t.screen == "RwModView";
  auto p = pad::Read();
  if (alone) p.rx = std::clamp(p.rx + p.lx, -1.f, 1.f), p.ry = std::clamp(p.ry + p.ly, -1.f, 1.f);
  if (p.rx || p.ry || p.lt || p.rt) {
    t.look.yaw = std::fmod(t.look.yaw - p.rx * dt * 130 + 360, 360.f); t.look.pitch = std::clamp(t.look.pitch - p.ry * dt * 90, -60.f, 89.f);
    t.look.away = std::clamp(t.look.away * std::exp((p.lt - p.rt) * dt * 1.1f), .2f, 2.5f);
    t.moved = now;
  }
  const uint16_t pressed = t.held == 0xFFFF ? 0 : p.buttons & ~t.held;
  t.held = p.buttons;
  if (t.adding) {
    t.cx = std::clamp(t.cx + p.lx * dt * .5f, 0.f, 1.f); t.cy = std::clamp(t.cy - p.ly * dt * .8f, 0.f, 1.f);
    if (pressed & 0x1000) t.bench->Pick(t.cx, t.cy);
    if (pressed & 0x3000) t.adding = false, t.hold = true;
  }
  t.flame = t.turbo.Play(mods::Worn(t.report, t.look.skin), mods_tab::Now(), t.open_part, t.look);
  const bool moving = t.turbo.On() || now - t.moved < std::chrono::milliseconds(250);
  t.look.width = moving ? (alone ? 1152 : 480) : alone ? 1152 : 800; t.look.height = moving ? (alone ? 348 : 270) : alone ? 348 : 450; t.look.fine = !moving;
  t.bench->Set(t.look);
  t.shown = t.bench->Now();
  const auto error = t.bench->Error();
  if (alone && !t.peek.empty() && (t.shown || !error.empty()) && desk.Peeked()) desk.DropPeek();  // it is all in memory now
  t.note = !error.empty() ? mods::Reason(error, garage::Language()) : t.bench->Behind() || !t.shown ? Tr("Analisando...", "Analysing...", "Analizando...") : "";
}
}  // namespace ht::menu_screens
