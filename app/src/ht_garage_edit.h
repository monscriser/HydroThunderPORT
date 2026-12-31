#pragma once
// The boat being made in the garage: its paint, its stickers and its name, with undo; and the screens that change them.
// Nothing here touches the game: ht_garage_live.h shows the result on the boat, moves the camera and reads the pad.
// Included by ht_native_menu.h, inside its tools.
#include "ht_disk.h"
#include <sstream>
#include "ht_hull.h"
#include "ht_paint_share.h"
#include "ht_stickers.h"

namespace ht::garage {
using paint::Design;
using paint::Sticker;
struct Edit {
  std::string boat, skin;             // by the names of the game; a paint saved from a skin of the game gets a place of its own
  std::string shown;                  // the skin of the boat on the screen
  std::string title;                  // of the paint
  std::string problem;                // why the last Save() did not
  bool list = false;                  // the list of skins changed
  Design now, saved;
  std::vector<Design> past, future;
  int sticker = 0, part = 0;          // the ones picked
  std::string name;                   // of the boat, as typed
  std::string text;                   // of the letters screen
  bool text_is_name = true, text_is_paint = false, text_is_title = false;  // or a sticker
  unsigned turn = 0;                  // goes up with every change
  std::string last_row;               // a run of changes of one row is one step to undo
  std::chrono::steady_clock::time_point last_at{};
};
inline Edit& Now() { static Edit e; return e; }
inline bool Dirty() { return !(Now().now == Now().saved); }
inline void Open(const std::string& boat, const std::string& skin) {
  auto& e = Now();
  if (e.boat == boat && e.shown == skin && !e.boat.empty()) return;
  const auto turn = e.turn;
  const bool list = e.list;
  e = {};
  e.list = list;
  e.shown = skin;
  e.title = paint::Mine().TitleOf(skin);
  e.turn = turn + 1;
  e.boat = boat; e.skin = skin;
  e.now = e.saved = paint::Mine().Of(boat, skin);
  e.name = paint::Mine().Get(boat).name;
}
inline void Alter(const std::string& row, const std::function<void(Design&)>& how) {
  auto& e = Now();
  auto next = e.now;
  how(next);
  if (next == e.now) return;
  const auto at = std::chrono::steady_clock::now();
  if (row.empty() || row != e.last_row || at - e.last_at > std::chrono::milliseconds(1200)) {
    e.past.push_back(e.now);
    if (e.past.size() > 60) e.past.erase(e.past.begin());
  }
  e.future.clear();
  e.last_row = row; e.last_at = at;
  e.now = std::move(next);
  ++e.turn;
}
inline bool Step(std::vector<Design>& from, std::vector<Design>& to) {
  auto& e = Now();
  if (from.empty()) return false;
  to.push_back(e.now);
  e.now = std::move(from.back());
  from.pop_back();
  e.last_row.clear();
  e.sticker = std::clamp(e.sticker, 0, std::max(0, int(e.now.stickers.size()) - 1));
  ++e.turn;
  return true;
}
inline bool Undo() { return Step(Now().past, Now().future); }
inline bool Redo() { return Step(Now().future, Now().past); }
inline bool Save() {
  auto& e = Now();
  e.problem.clear();
  auto look = paint::Mine().Get(e.boat);
  look.name = e.name;
  auto place = e.skin, title = e.title;
  if (e.now.Empty()) {
    if (paint::OwnSkin(place)) { look.skins.erase(place); look.titles.erase(place); place = paint::BaseSkin(place); title.clear(); }
  } else {
    place = look.Place(e.skin);
    if (place.empty()) {
      e.problem = menu_screens::Tr("Esta skin já tem 2 pinturas suas.\nEscolha uma delas na lista de skins para mudar, ou volte uma delas ao visual original para abrir lugar.",
                                   "This skin already has 2 paints of yours.\nPick one of them on the list of skins to change it, or give one its original look to make room.",
                                   "Esta skin ya tiene 2 pinturas tuyas.\nElige una de ellas en la lista de skins para cambiarla, o devuélvele su aspecto original para dejar lugar.");
      return false;
    }
    if (title.empty()) title = look.Free(menu_screens::Tr("Minha pintura", "My paint", "Mi pintura"), place);
    look.skins[place] = e.now;
    look.titles[place] = title;
  }
  if (!paint::Mine().Set(e.boat, look)) {
    e.problem = menu_screens::Tr("Não foi possível salvar.\nVeja se há espaço livre no disco.", "It could not be saved.\nCheck the free space on the disk.", "No se pudo guardar.\nRevisa el espacio libre en el disco.");
    return false;
  }
  e.list |= place != e.skin || title != e.title;
  e.skin = place;
  e.title = title;
  e.saved = e.now;
  ++e.turn;
  return true;
}
inline void Discard() { auto& e = Now(); e.now = e.saved; e.past.clear(); e.future.clear(); e.sticker = 0; ++e.turn; }
inline Sticker* Picked() { auto& e = Now(); return e.sticker >= 0 && e.sticker < int(e.now.stickers.size()) ? &e.now.stickers[size_t(e.sticker)] : nullptr; }

inline int Language() { const auto t = menu_screens::Tr("0", "1", "2"); return t[0] - '0'; }
// "Minhas pinturas": the ones kept for this boat. 0 is what is on the boat.
struct Shelf { std::vector<share::Paint> list; int at = 0; bool images = true, custom = false; Design before; std::string said; };
inline Shelf& Kept() { static Shelf s; return s; }
inline const share::Paint* Chosen() { auto& s = Kept(); return s.at > 0 && s.at <= int(s.list.size()) ? &s.list[size_t(s.at - 1)] : nullptr; }
inline void WearKept(int at) {
  auto& s = Kept();
  s.at = at;
  s.said.clear();
  Design d = s.before;
  if (const auto* p = Chosen()) s.said = share::Suit(*p, Now().skin, d, Language());
  Alter("kept", [&](Design& now) { now = d; });
  Now().sticker = 0;
}
inline void ReadKept(const std::string& file = {}) {  // `file`: the one to be the chosen one
  auto& s = Kept();
  const auto old = Chosen() ? Chosen()->file : std::string();
  s.list = share::Mine(Now().boat);
  s.at = 0;
  for (size_t i = 0; i < s.list.size(); ++i) if (s.list[i].file == (file.empty() ? old : file)) s.at = int(i) + 1;
}

// ---- colours -----------------------------------------------------------------------------------------------------
struct Named { uint32_t rgb; const char *pt, *en, *es; };
inline constexpr Named kPalette[] = {
  {0xF2F2F0, "Branco", "White", "Blanco"}, {0xB8BCC2, "Prata", "Silver", "Plata"}, {0x5A6068, "Grafite", "Graphite", "Grafito"}, {0x141518, "Preto", "Black", "Negro"},
  {0xC8102E, "Vermelho", "Red", "Rojo"}, {0x7A0F1C, "Vinho", "Wine", "Vino"}, {0xFF5A1F, "Laranja", "Orange", "Naranja"}, {0xFFB000, "Âmbar", "Amber", "Ámbar"}, {0xFFE100, "Amarelo", "Yellow", "Amarillo"},
  {0xD4A437, "Dourado", "Gold", "Dorado"}, {0x9BE000, "Limão", "Lime", "Lima"}, {0x1FA34A, "Verde", "Green", "Verde"}, {0x0B4D2C, "Verde escuro", "Dark green", "Verde oscuro"}, {0x12C2A9, "Turquesa", "Turquoise", "Turquesa"},
  {0x25B7F0, "Azul claro", "Light blue", "Azul claro"}, {0x1E5FE0, "Azul", "Blue", "Azul"}, {0x10235E, "Azul-marinho", "Navy", "Azul marino"}, {0x7A35D8, "Roxo", "Purple", "Morado"}, {0xE83FA8, "Rosa", "Pink", "Rosa"}, {0x6B4226, "Marrom", "Brown", "Marrón"}};
struct Hsv { float h, s, v; };
inline Hsv ToHsv(uint32_t c) {
  const float r = (c >> 16 & 255) / 255.0f, g = (c >> 8 & 255) / 255.0f, b = (c & 255) / 255.0f, high = std::max({r, g, b}), low = std::min({r, g, b}), d = high - low;
  float h = d <= 0 ? 0 : high == r ? (g - b) / d : high == g ? 2 + (b - r) / d : 4 + (r - g) / d;
  return {h < 0 ? h * 60 + 360 : h * 60, high > 0 ? d / high : 0, high};
}
inline uint32_t FromHsv(Hsv c) {
  const auto f = [&](float n) { const float k = std::fmod(n + c.h / 60, 6.0f); return uint32_t(std::lround(255 * (c.v - c.v * c.s * std::max(0.0f, std::min({k, 4 - k, 1.0f}))))); };
  return f(5) << 16 | f(3) << 8 | f(1);
}
inline std::vector<uint32_t>& Recent() { static std::vector<uint32_t> list; return list; }
inline std::filesystem::path RecentFile() { return paint::Mine().Folder() / "recent.txt"; }
inline void LoadRecent() {
  Recent().clear();
  std::ifstream in(RecentFile());
  std::string word;
  while (in >> word && Recent().size() < 8) if (word.size() == 6 && word.find_first_not_of("0123456789ABCDEF") == word.npos) Recent().push_back(uint32_t(std::strtoul(word.c_str(), nullptr, 16)));
}
inline void Used(const Design& d) {  // kept when the paint is saved
  auto& list = Recent();
  std::vector<uint32_t> now;
  for (const int32_t c : d.colours) if (c >= 0) now.push_back(uint32_t(c));
  for (const auto& s : d.stickers) if (s.tint != 0xFFFFFF) now.push_back(s.tint);
  for (const uint32_t c : now) { std::erase(list, c); list.insert(list.begin(), c); }
  if (list.size() > 8) list.resize(8);
  std::ostringstream out;
  for (const uint32_t c : list) { char hex[8]; std::snprintf(hex, sizeof hex, "%06X", c); out << hex << '\n'; }
  disk::Files().Put(RecentFile(), out.str());
}

// ---- the library -------------------------------------------------------------------------------------------------
struct Art { const char *id, *pt, *en, *es; };
inline constexpr Art kArt[] = {
  {"fx-chamas", "Chamas", "Flames", "Llamas"}, {"fx-chamas-azuis", "Chamas azuis", "Blue flames", "Llamas azules"}, {"fx-chamas-verdes", "Chamas verdes", "Green flames", "Llamas verdes"}, {"fx-chamas-roxas", "Chamas roxas", "Purple flames", "Llamas moradas"},
  {"fx-chamas-longas", "Chamas longas", "Long flames", "Llamas largas"}, {"fx-raio-azul", "Raio azul", "Blue lightning", "Rayo azul"}, {"fx-raio-roxo", "Raio roxo", "Purple lightning", "Rayo morado"}, {"fx-raio-dourado", "Raio dourado", "Golden lightning", "Rayo dorado"},
  {"fx-respingo-agua", "Respingo de água", "Water splash", "Salpicadura de agua"}, {"fx-respingo-lava", "Respingo de lava", "Lava splash", "Salpicadura de lava"}, {"fx-tinta", "Tinta", "Ink", "Tinta"}, {"fx-fumaca", "Fumaça", "Smoke", "Humo"}, {"fx-garras", "Garras", "Claws", "Garras"},
  {"tat-boca-tubarao", "Boca de tubarão", "Shark mouth", "Boca de tiburón"}, {"tat-olho-tubarao", "Olho de fera", "Beast eye", "Ojo de fiera"}, {"tat-tribal-lamina", "Tribal lâmina", "Tribal blade", "Tribal cuchilla"}, {"tat-tribal-simetrico", "Tribal duplo", "Twin tribal", "Tribal doble"},
  {"tat-tribal-onda", "Tribal onda", "Tribal wave", "Tribal ola"}, {"tat-sol-maori", "Sol maori", "Maori sun", "Sol maorí"}, {"tat-asa", "Asa", "Wing", "Ala"}, {"tat-onda", "Ondas", "Waves", "Olas"}, {"tat-escamas", "Escamas", "Scales", "Escamas"},
  {"sym-caveira", "Caveira", "Skull", "Calavera"}, {"sym-rosa-dos-ventos", "Rosa dos ventos", "Compass rose", "Rosa de los vientos"}, {"sym-ancora", "Âncora", "Anchor", "Ancla"}, {"sym-tridente", "Tridente", "Trident", "Tridente"}, {"sym-tubarao", "Tubarão", "Shark", "Tiburón"},
  {"sym-estrela", "Estrela", "Star", "Estrella"}, {"sym-raio", "Raio", "Bolt", "Rayo"}, {"sym-faixas", "Faixas", "Stripes", "Franjas"}, {"sym-xadrez", "Xadrez", "Checkers", "Cuadros"}, {"sym-divisas", "Setas", "Chevrons", "Flechas"}, {"sym-coroa", "Coroa", "Crown", "Corona"},
  {"flag-br", "Brasil", "Brazil", "Brasil"}, {"flag-pt", "Portugal", "Portugal", "Portugal"}, {"flag-ar", "Argentina", "Argentina", "Argentina"}, {"flag-uy", "Uruguai", "Uruguay", "Uruguay"}, {"flag-py", "Paraguai", "Paraguay", "Paraguay"}, {"flag-cl", "Chile", "Chile", "Chile"},
  {"flag-co", "Colômbia", "Colombia", "Colombia"}, {"flag-pe", "Peru", "Peru", "Perú"}, {"flag-us", "Estados Unidos", "United States", "Estados Unidos"}, {"flag-ca", "Canadá", "Canada", "Canadá"}, {"flag-jm", "Jamaica", "Jamaica", "Jamaica"}, {"flag-gb", "Reino Unido", "United Kingdom", "Reino Unido"},
  {"flag-ie", "Irlanda", "Ireland", "Irlanda"}, {"flag-fr", "França", "France", "Francia"}, {"flag-es", "Espanha", "Spain", "España"}, {"flag-it", "Itália", "Italy", "Italia"}, {"flag-de", "Alemanha", "Germany", "Alemania"}, {"flag-nl", "Holanda", "Netherlands", "Países Bajos"},
  {"flag-be", "Bélgica", "Belgium", "Bélgica"}, {"flag-ch", "Suíça", "Switzerland", "Suiza"}, {"flag-at", "Áustria", "Austria", "Austria"}, {"flag-se", "Suécia", "Sweden", "Suecia"}, {"flag-no", "Noruega", "Norway", "Noruega"}, {"flag-dk", "Dinamarca", "Denmark", "Dinamarca"},
  {"flag-fi", "Finlândia", "Finland", "Finlandia"}, {"flag-pl", "Polônia", "Poland", "Polonia"}, {"flag-cz", "Tchéquia", "Czechia", "Chequia"}, {"flag-ua", "Ucrânia", "Ukraine", "Ucrania"}, {"flag-gr", "Grécia", "Greece", "Grecia"}, {"flag-tr", "Turquia", "Turkey", "Turquía"},
  {"flag-jp", "Japão", "Japan", "Japón"}, {"flag-kr", "Coreia do Sul", "South Korea", "Corea del Sur"}, {"flag-cn", "China", "China", "China"}, {"flag-in", "Índia", "India", "India"}, {"flag-au", "Austrália", "Australia", "Australia"}, {"flag-za", "África do Sul", "South Africa", "Sudáfrica"},
  {"flag-ng", "Nigéria", "Nigeria", "Nigeria"}, {"flag-cv", "Cabo Verde", "Cape Verde", "Cabo Verde"}, {"flag-il", "Israel", "Israel", "Israel"}, {"flag-ru", "Rússia", "Russia", "Rusia"}};
inline constexpr int kGroups = 6;  // effects, tattoos, symbols, flags, letters and numbers, the player's
inline int GroupOf(const std::string& image) {
  if (image.starts_with("png:")) return 5;
  if (image.starts_with("text:")) return 4;
  return image.starts_with("lib:tat-") ? 1 : image.starts_with("lib:sym-") ? 2 : image.starts_with("lib:flag-") ? 3 : 0;
}
inline std::vector<std::string> InGroup(int group) {
  std::vector<std::string> out;
  if (group == 5) { for (const auto& n : stickers::Own()) out.push_back("png:" + n); return out; }
  if (group == 4) { for (const char c : std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")) out.push_back(std::string("text:") + c); return out; }
  static const char* const kPrefix[] = {"fx-", "tat-", "sym-", "flag-"};
  for (const auto& a : kArt) if (std::string_view(a.id).starts_with(kPrefix[group])) out.push_back(std::string("lib:") + a.id);
  return out;
}
inline int Wrap(int i, int n) { return n > 0 ? (i % n + n) % n : 0; }

// ---- the other side ---------------------------------------------------------------------------------------------
inline Sticker OtherSide(Sticker s) {
  s.at.x = -s.at.x; s.facing.x = -s.facing.x; s.turn = -s.turn;
  if (!s.image.starts_with("text:") && !s.image.starts_with("lib:flag-")) s.mirror = !s.mirror;  // words are read from both sides
  return s;
}
}  // namespace ht::garage

namespace ht::menu_screens {
using garage::Edit;
// ---- rows --------------------------------------------------------------------------------------------------------
// A row whose choice goes on for ever: three equal choices with the middle one picked; moving off it is a step.
struct GarageRow { const char* id; std::function<std::string()> title, value, help; std::function<void(int)> step; };
inline std::string Hex(uint32_t c) { char t[8]; std::snprintf(t, sizeof t, "#%06X", c & 0xFFFFFF); return t; }
inline std::string ColourName(int32_t c, const std::string& none) {
  if (c < 0) return none;
  for (const auto& n : garage::kPalette) if (n.rgb == uint32_t(c)) return Tr(n.pt, n.en, n.es);
  return Hex(uint32_t(c));
}
inline int NearestColour(int32_t c) {
  int best = 0; long long least = 1ll << 40;
  for (int i = 0; i < int(std::size(garage::kPalette)); ++i) { long long d = 0; for (int s : {16, 8, 0}) { const int e = int(c >> s & 255) - int(garage::kPalette[i].rgb >> s & 255); d += e * e; } if (d < least) least = d, best = i; }
  return best;
}
inline std::string PartName(int k) { return k == 0 ? Tr("Principal", "Main", "Principal") : k == 1 ? Tr("Secundária", "Secondary", "Secundario") : Tr("Detalhes", "Details", "Detalles"); }
inline std::string ArtName(const std::string& image) {
  if (image.starts_with("text:")) return image.substr(5);
  const auto id = image.substr(std::min<size_t>(4, image.size()));
  for (const auto& a : garage::kArt) if (id == a.id) return Tr(a.pt, a.en, a.es);
  const auto dash = id.rfind('-');
  return dash == id.npos ? id : id.substr(0, dash);
}
inline std::string GroupName(int g) {
  switch (g) {
    case 0: return Tr("Efeitos", "Effects", "Efectos");
    case 1: return Tr("Tatuagens", "Tattoos", "Tatuajes");
    case 2: return Tr("Símbolos", "Symbols", "Símbolos");
    case 3: return Tr("Bandeiras", "Flags", "Banderas");
    case 4: return Tr("Letras", "Letters", "Letras");
    default: return Tr("Minhas imagens", "My pictures", "Mis imágenes");
  }
}
inline const std::vector<GarageRow>& GarageRows() {
  using namespace garage;
  static const auto colour = [](const std::function<uint32_t()>& now, const std::function<void(const std::string&, uint32_t)>& set, int what, int dir) {
    auto c = ToHsv(now());
    if (what == 0) c.h = std::fmod(c.h + dir * 10 + 360, 360.0f), c.s = std::max(c.s, 0.35f), c.v = std::max(c.v, 0.25f);
    if (what == 1) c.s = std::clamp(std::round(c.s * 20 + dir) / 20, 0.0f, 1.0f);
    if (what == 2) c.v = std::clamp(std::round(c.v * 20 + dir) / 20, 0.0f, 1.0f);
    set(std::string("hsv") + char('0' + what), FromHsv(c));
  };
  static const auto part = [] { const int32_t c = Now().now.colours[size_t(Now().part)]; return c < 0 ? 0x888888u : uint32_t(c); };
  static const auto set_part = [](const std::string& row, uint32_t c) { Alter(row, [&](Design& d) { d.colours[size_t(Now().part)] = int32_t(c); }); };
  static const auto edit = [](const char* row, const std::function<void(Sticker&)>& how) { Alter(row, [&](Design& d) { const size_t i = size_t(Now().sticker); if (i < d.stickers.size()) how(d.stickers[i]); }); };
  static const auto percent = [](float v) { return std::to_string(int(std::lround(v * 100))) + "%"; };
  static const auto none = [] { return Tr("Nenhum", "None", "Ninguno"); };
  static const auto original = [] { return Tr("Original", "Original", "Original"); };
  static const auto recent = [](int dir) { static int at = -1; if (!Recent().empty()) { at = Wrap(at + dir, int(Recent().size())); set_part("recent", Recent()[size_t(at)]); } };
  static const std::vector<GarageRow> rows = {
    {"hull", [] { return Tr("Casco", "Hull", "Casco"); }, [] { return Now().now.clean ? Tr("Liso", "Plain", "Liso") : original(); },
     [] { return Tr("Original usa o desenho da skin. Liso pinta tudo com a cor principal, para os adesivos.", "Original keeps the drawing of the skin. Plain paints it all in the main colour, for stickers.", "Original usa el dibujo de la skin. Liso pinta todo con el color principal, para las pegatinas."); },
     [](int) { Alter("", [](Design& d) { d.clean = !d.clean; }); }},
    {"part", [] { return Tr("Parte", "Part", "Parte"); }, [] { return PartName(Now().part); }, [] { return Tr("Qual das três cores da pintura vai mudar.", "Which of the three colours of the paint changes.", "Cuál de los tres colores de la pintura cambia."); },
     [](int dir) { Now().part = Wrap(Now().part + dir, paint::kColours); ++Now().turn; }},
    {"colour", [] { return Tr("Cor", "Colour", "Color"); }, [] { return ColourName(Now().now.colours[size_t(Now().part)], original()); },
     [] { return Tr("Cores prontas. Antes do branco está a cor original.", "Ready colours. The original one is before white.", "Colores listos. Antes del blanco está el original."); },
     [](int dir) { const int32_t c = Now().now.colours[size_t(Now().part)]; const int n = int(std::size(kPalette)), i = Wrap((c < 0 ? 0 : NearestColour(c) + 1) + dir, n + 1);
                   Alter("colour", [&](Design& d) { d.colours[size_t(Now().part)] = i ? int32_t(kPalette[i - 1].rgb) : -1; }); }},
    {"recent", [] { return Tr("Recentes", "Recent", "Recientes"); }, [] { return Recent().empty() ? none() : ColourName(Now().now.colours[size_t(Now().part)], original()); }, [] { return Tr("As últimas cores que você salvou.", "The last colours you saved.", "Los últimos colores que guardaste."); }, [](int dir) { recent(dir); }},
    {"hue", [] { return Tr("Matiz", "Hue", "Tono"); }, [] { return std::to_string(int(std::lround(ToHsv(part()).h))) + "°"; }, [] { return Tr("Gira a cor pelo arco-íris.", "Turns the colour around the rainbow.", "Gira el color por el arcoíris."); }, [](int dir) { colour(part, set_part, 0, dir); }},
    {"saturation", [] { return Tr("Saturação", "Saturation", "Saturación"); }, [] { return percent(ToHsv(part()).s); }, [] { return Tr("De cinza até a cor viva.", "From grey to vivid.", "De gris a color vivo."); }, [](int dir) { colour(part, set_part, 1, dir); }},
    {"light", [] { return Tr("Brilho", "Brightness", "Brillo"); }, [] { return percent(ToHsv(part()).v); }, [] { return Tr("De escuro até claro.", "From dark to light.", "De oscuro a claro."); }, [](int dir) { colour(part, set_part, 2, dir); }},

    {"which", [] { return Tr("Adesivo", "Sticker", "Pegatina"); }, [] { const auto* s = Picked(); return s ? std::to_string(Now().sticker + 1) + "/" + std::to_string(Now().now.stickers.size()) + "  " + ArtName(s->image) : none(); },
     [] { return Tr("Escolhe qual adesivo do casco você vai mudar.", "Picks which sticker of the hull you change.", "Elige qué pegatina del casco vas a cambiar."); }, [](int dir) { Now().sticker = Wrap(Now().sticker + dir, int(Now().now.stickers.size())); ++Now().turn; }},
    {"group", [] { return Tr("Tipo", "Kind", "Tipo"); }, [] { const auto* s = Picked(); return s ? GroupName(GroupOf(s->image)) : none(); },
     [] { return Tr("Suas imagens: PNG com fundo transparente na pasta ADESIVOS, ao lado do jogo.", "Your pictures: PNG with a clear background in the ADESIVOS folder, beside the game.", "Tus imágenes: PNG con fondo transparente en la carpeta ADESIVOS, junto al juego."); },
     [](int dir) { edit("group", [&](Sticker& s) { int g = GroupOf(s.image); for (int k = 0; k < kGroups; ++k) { g = Wrap(g + dir, kGroups); if (const auto list = InGroup(g); !list.empty()) { s.image = list[0]; return; } } }); }},
    {"art", [] { return Tr("Desenho", "Picture", "Dibujo"); }, [] { const auto* s = Picked(); return s ? ArtName(s->image) : none(); }, [] { return Tr("Muda o desenho e mostra na hora no barco.", "Changes the picture, shown on the boat at once.", "Cambia el dibujo y lo muestra al instante."); },
     [](int dir) { edit("art", [&](Sticker& s) { const auto list = InGroup(GroupOf(s.image)); const auto it = std::find(list.begin(), list.end(), s.image); if (!list.empty()) s.image = list[size_t(Wrap((it == list.end() ? 0 : int(it - list.begin())) + dir, int(list.size())))]; }); }},
    {"tint", [] { return Tr("Cor", "Colour", "Color"); }, [] { const auto* s = Picked(); return s ? s->tint == 0xFFFFFF ? original() : ColourName(int32_t(s->tint), "") : none(); }, [] { return Tr("Tinge o desenho. Os brancos tomam a cor inteira.", "Tints the picture. White ones take the whole colour.", "Tiñe el dibujo. Los blancos toman todo el color."); },
     [](int dir) { edit("tint", [&](Sticker& s) { const int n = int(std::size(kPalette)), i = Wrap((s.tint == 0xFFFFFF ? 0 : NearestColour(int32_t(s.tint)) + 1) + dir, n + 1); s.tint = i ? kPalette[i - 1].rgb : 0xFFFFFF; }); }},
    {"size", [] { return Tr("Tamanho", "Size", "Tamaño"); }, [] { const auto* s = Picked(); char t[16] = "-"; if (s) std::snprintf(t, sizeof t, "%.2f m", s->size); return std::string(t); }, [] { return Tr("Largura do adesivo.", "Width of the sticker.", "Ancho de la pegatina."); },
     [](int dir) { edit("size", [&](Sticker& s) { s.size = std::clamp(s.size * (dir > 0 ? 1.08f : 1 / 1.08f), 0.15f, 9.0f); }); }},
    {"turn", [] { return Tr("Giro", "Turn", "Giro"); }, [] { const auto* s = Picked(); return s ? std::to_string(int(std::lround(s->turn))) + "°" : none(); }, [] { return Tr("Gira de 5 em 5 graus.", "Turns 5 degrees at a time.", "Gira de 5 en 5 grados."); },
     [](int dir) { edit("turn", [&](Sticker& s) { s.turn = std::remainder(std::round(s.turn / 5) * 5 + dir * 5.0f, 360.0f); }); }},
    {"opacity", [] { return Tr("Opacidade", "Opacity", "Opacidad"); }, [] { const auto* s = Picked(); return s ? percent(s->opacity) : none(); }, [] { return Tr("Menos opacidade deixa a pintura aparecer por baixo.", "Less opacity lets the paint show through.", "Con menos opacidad se ve la pintura de abajo."); },
     [](int dir) { edit("opacity", [&](Sticker& s) { s.opacity = std::clamp(std::round(s.opacity * 20 + dir) / 20, 0.1f, 1.0f); }); }},
    {"mirror", [] { return Tr("Espelhar", "Mirror", "Reflejar"); }, [] { const auto* s = Picked(); return s ? s->mirror ? Tr("Sim", "Yes", "Sí") : Tr("Não", "No", "No") : none(); }, [] { return Tr("Vira o desenho para o outro lado.", "Turns the picture the other way.", "Voltea el dibujo."); }, [](int) { edit("", [](Sticker& s) { s.mirror = !s.mirror; }); }},
    {"order", [] { return Tr("Camada", "Layer", "Capa"); }, [] { return Picked() ? std::to_string(Now().sticker + 1) + "/" + std::to_string(Now().now.stickers.size()) : none(); }, [] { return Tr("Para a direita, o adesivo fica por cima dos outros.", "To the right, the sticker goes over the others.", "A la derecha, la pegatina queda encima de las demás."); },
     [](int dir) { const int i = Now().sticker, j = i + dir; if (Picked() && j >= 0 && j < int(Now().now.stickers.size())) { Alter("order", [&](Design& d) { std::swap(d.stickers[size_t(i)], d.stickers[size_t(j)]); }); Now().sticker = j; } }},
    {"kept", [] { return Tr("Pintura", "Paint", "Pintura"); }, [] { const auto* p = Chosen(); return p ? p->name : Tr("A do barco", "On the boat", "La de la lancha"); },
     [] { const auto& k = Kept(); if (!k.said.empty()) return k.said; return k.list.empty() ? Tr("Nenhuma guardada ainda. Use Salvar como.", "None kept yet. Use Save as.", "Ninguna guardada aún. Usa Guardar como.") : Tr("Escolha e veja no barco. Só vale depois de SALVAR.", "Pick one and see it on the boat. It only counts after SAVE.", "Elige una y mírala en la lancha. Solo cuenta después de GUARDAR."); }, [](int dir) { WearKept(Wrap(Kept().at + dir, int(Kept().list.size()) + 1)); }},
    {"images", [] { return Tr("Suas imagens", "Your pictures", "Tus imágenes"); }, [] { return Kept().images ? Tr("Vão junto", "Go along", "Van incluidas") : Tr("Só o nome", "Name only", "Solo el nombre"); },
     [] { return Tr("Ao exportar: leve junto só imagens que você pode distribuir.", "When exporting: send along only pictures you may share.", "Al exportar: incluye solo imágenes que puedas distribuir."); }, [](int) { Kept().images = !Kept().images; }},
    {"custom", [] { return Tr("Nome do barco", "Boat name", "Nombre"); }, [] { return Kept().custom ? Tr("Vai junto", "Goes along", "Va incluido") : Tr("Não vai", "Left out", "No va"); },
     [] { return Tr("Ao exportar: o nome que você deu ao barco pode ir ou não.", "When exporting: the name you gave the boat may go or not.", "Al exportar: el nombre que diste a la lancha puede ir o no."); }, [](int) { Kept().custom = !Kept().custom; }},
  };
  return rows;
}
inline const GarageRow* (*&MoreRows())(std::string_view) { static const GarageRow* (*more)(std::string_view) = nullptr; return more; }  // the photo mode's
inline const GarageRow* FindGarageRow(std::string_view id) {
  for (const auto& r : GarageRows()) if (id == r.id) return &r;
  return MoreRows() ? MoreRows()(id) : nullptr;
}

// ---- letters -----------------------------------------------------------------------------------------------------
inline constexpr int kLetterColumns = 10;
struct LetterGrid { int at = 0, shown = -1, most = 20; bool plain = false, small = false; };  // plain: only what the name of a player may have; small: lower case
inline LetterGrid& OnLetters() { static LetterGrid g; return g; }
inline constexpr int kWideKeys = 4;
inline const std::vector<std::string>& LetterKeys() {  // the last four: lower case, space, delete, done
  static const auto keys = [](const std::string& line) {
    std::vector<std::string> v;
    for (size_t i = 0; i < line.size();) { const size_t n = uint8_t(line[i]) >= 0xC0 ? 2 : 1; v.push_back(line.substr(i, n)); i += n; }
    v.push_back("_case"); v.push_back("_space"); v.push_back("_delete"); v.push_back("_done");
    return v;
  };
  static const auto all = keys("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.&!ÁÀÂÃÉÊÍÓÔÕÚÜÇÑ#"), plain = keys("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.&!_#@+*=()?'");
  return OnLetters().plain ? plain : all;
}

// The letter as it is typed now. The accented ones here are all C3 80..9E, their lower case 0x20 above.
inline std::string InCase(std::string l) {
  if (!OnLetters().small || l[0] == '_') return l;
  if (l.size() == 1 && l[0] >= 'A' && l[0] <= 'Z') l[0] = char(l[0] + 0x20);
  else if (l.size() == 2 && uint8_t(l[0]) == 0xC3 && uint8_t(l[1]) >= 0x80 && uint8_t(l[1]) <= 0x9E) l[1] = char(uint8_t(l[1]) + 0x20);
  return l;
}

inline std::string EditWords(const std::string& id) {  // Rwg_R<row>, V<row>.k, H<row>.turn, L<letter>, and the texts of these screens
  const char kind = id[4];
  auto rest = id.substr(5);
  if (const auto dot = rest.find('.'); dot != rest.npos) rest.resize(dot);
  auto& e = garage::Now();
  if (kind == 'R' || kind == 'V' || kind == 'H') {
    const auto* r = FindGarageRow(rest);
    return !r ? "" : kind == 'R' ? r->title() : kind == 'V' ? r->value() : r->help();
  }
  if (kind == 'K') { const auto title = paint::Mine().TitleOf(rest); return title.empty() ? Tr("Minha pintura", "My paint", "Mi pintura") : title; }
  if (kind == 'N') { const auto name = paint::Mine().Get(rest).name; return name; }
  if (kind == 'L') {
    const auto& l = LetterKeys()[size_t(std::clamp(std::atoi(rest.c_str()), 0, int(LetterKeys().size()) - 1))];
    return l == "_case" ? (OnLetters().small ? "ABC" : "abc") : l == "_space" ? Tr("ESPAÇO", "SPACE", "ESPACIO") : l == "_delete" ? Tr("APAGAR", "DELETE", "BORRAR") : l == "_done" ? "OK" : InCase(l);
  }
  if (rest == "typed") return e.text + "_";
  if (rest == "count") return std::to_string(std::count_if(e.text.begin(), e.text.end(), [](char c) { return (c & 0xC0) != 0x80; })) + "/" + std::to_string(OnLetters().most);
  if (rest == "boat") return Tr("Seu barco", "Your boat", "Tu lancha");
  if (rest == "paint") return Tr("Pintura", "Paint", "Pintura");
  if (rest == "paint_i") return Tr("As cores do barco, prontas ou do seu jeito.", "The colours of the boat, ready made or your own.", "Los colores de la lancha, listos o a tu gusto.");
  if (rest == "stickers") return Tr("Adesivos", "Stickers", "Pegatinas");
  if (rest == "stickers_i") return Tr("Tatuagens, efeitos, bandeiras, letras e as suas imagens.", "Tattoos, effects, flags, letters and your own pictures.", "Tatuajes, efectos, banderas, letras y tus imágenes.");
  if (rest == "upgrades_i") return Tr("Velocidade, aceleração, dirigibilidade, estabilidade e nitro.", "Speed, acceleration, handling, stability and nitro.", "Velocidad, aceleración, manejo, estabilidad y nitro.");
  if (rest == "name") return Tr("Nome do barco", "Boat name", "Nombre de la lancha");
  if (rest == "name_i") return Tr("O nome que aparece nas listas, na corrida e nos resultados.", "The name shown in the lists, in the race and in the results.", "El nombre que aparece en las listas, la carrera y los resultados.");
  if (rest == "papername") return Tr("Nome da pintura", "Paint name", "Nombre de la pintura");
  if (rest == "papername_i") return Tr("O nome da sua pintura na lista de skins.", "The name of your paint on the list of skins.", "El nombre de tu pintura en la lista de skins.");
  if (rest == "hullname") return Tr("Nome no casco", "Name on the hull", "Nombre en el casco");
  if (rest == "hullname_i") return Tr("Escreve o nome dos dois lados. Depois mova como qualquer adesivo.", "Writes the name on both sides. Then move it like any sticker.", "Escribe el nombre en ambos lados. Luego muévelo como cualquier pegatina.");
  if (rest == "view") return Tr("Ver o barco", "See the boat", "Ver la lancha");
  if (rest == "view_i") return Tr("Gire, aproxime e veja o turbo abrir.", "Turn it, zoom in and see the turbo open.", "Gírala, acércala y mira cómo se abre el turbo.");
  if (rest == "turbo") return "TURBO";
  if (rest == "new") return Tr("Novo adesivo", "New sticker", "Nueva pegatina");
  if (rest == "new_i") return Tr("Põe um adesivo no lado do barco que está na tela.", "Puts a sticker on the side of the boat in view.", "Pone una pegatina en el lado visible de la lancha.");
  if (rest == "write") return Tr("Escrever", "Write", "Escribir");
  if (rest == "write_i") return Tr("Um adesivo com o texto que você quiser.", "A sticker with any words you like.", "Una pegatina con el texto que quieras.");
  if (rest == "place") return Tr("Posicionar", "Move it", "Colocar");
  if (rest == "place_i") return Tr("Arraste pelo casco com o analógico. LB e RB giram, LT e RT mudam o tamanho.", "Drag it over the hull with the stick. LB and RB turn it, LT and RT change the size.", "Arrástrala por el casco con el stick. LB y RB giran, LT y RT cambian el tamaño.");
  if (rest == "change") return Tr("Desenho e ajustes", "Picture and settings", "Dibujo y ajustes");
  if (rest == "change_i") return Tr("Desenho, cor, tamanho, giro, opacidade e camada.", "Picture, colour, size, turn, opacity and layer.", "Dibujo, color, tamaño, giro, opacidad y capa.");
  if (rest == "copy") return Tr("Duplicar", "Duplicate", "Duplicar");
  if (rest == "copy_i") return Tr("Outro igual, um pouco ao lado.", "Another one like it, a little to the side.", "Otra igual, un poco al lado.");
  if (rest == "other") return Tr("Copiar no outro lado", "Copy to the other side", "Copiar al otro lado");
  if (rest == "other_i") return Tr("O mesmo adesivo do outro lado do casco. Textos continuam legíveis.", "The same sticker on the other side of the hull. Words can still be read.", "La misma pegatina al otro lado del casco. Los textos siguen legibles.");
  if (rest == "remove") return Tr("Excluir", "Delete", "Eliminar");
  if (rest == "remove_i") return Tr("Tira este adesivo. Desfazer traz de volta.", "Takes this sticker off. Undo brings it back.", "Quita esta pegatina. Deshacer la recupera.");
  if (rest == "mine") return Tr("Minhas pinturas", "My paints", "Mis pinturas");
  if (rest == "mine_i") return Tr("Guarde várias pinturas, troque entre elas, envie e receba.", "Keep several paints, switch between them, send and receive.", "Guarda varias pinturas, cambia entre ellas, envía y recibe.");
  if (rest == "keepas") return Tr("Salvar como", "Save as", "Guardar como");
  if (rest == "keepas_i") return Tr("Guarda a pintura que está no barco com um nome novo.", "Keeps the paint on the boat under a new name.", "Guarda la pintura de la lancha con un nombre nuevo.");
  if (rest == "over") return Tr("Atualizar esta", "Update this one", "Actualizar esta");
  if (rest == "over_i") return Tr("Troca a pintura escolhida pela que estava no barco.", "Replaces the picked paint with the one the boat had.", "Cambia la pintura elegida por la que tenía la lancha.");
  if (rest == "over_q") return Tr("Trocar a pintura guardada ", "Replace the kept paint ", "¿Cambiar la pintura guardada ") + (garage::Chosen() ? garage::Chosen()->name : "") + Tr(" pela que estava no barco?", " with the one the boat had?", " por la que tenía la lancha?");
  if (rest == "export") return Tr("Exportar pintura", "Export paint", "Exportar pintura");
  if (rest == "export_i") return Tr("Faz um ZIP na pasta PINTURAS, ao lado do jogo. Nada é publicado.", "Makes a ZIP in the PINTURAS folder, beside the game. Nothing is published.", "Crea un ZIP en la carpeta PINTURAS, junto al juego. No se publica nada.");
  if (rest == "import") return Tr("Importar pintura", "Import paint", "Importar pintura");
  if (rest == "import_i") return Tr("Recebe as pinturas em ZIP que estão na pasta PINTURAS, ao lado do jogo.", "Takes in the paint ZIPs that are in the PINTURAS folder, beside the game.", "Recibe las pinturas en ZIP de la carpeta PINTURAS, junto al juego.");
  if (rest == "away") return Tr("Remover da lista", "Take off the list", "Quitar de la lista");
  if (rest == "away_i") return Tr("Tira a pintura escolhida da lista. O barco não muda.", "Takes the picked paint off the list. The boat stays the same.", "Quita la pintura elegida de la lista. La lancha no cambia.");
  if (rest == "away_q") return Tr("Remover a pintura guardada ", "Take off the kept paint ", "¿Quitar la pintura guardada ") + (garage::Chosen() ? garage::Chosen()->name : "") + "?";
  if (rest == "pick") return Tr("Escolha uma pintura guardada primeiro.", "Pick a kept paint first.", "Elige una pintura guardada primero.");
  if (rest == "said") return garage::Kept().said;
  if (rest == "undo") return Tr("Desfazer", "Undo", "Deshacer") + " (" + std::to_string(e.past.size()) + ")";
  if (rest == "redo") return Tr("Refazer", "Redo", "Rehacer") + " (" + std::to_string(e.future.size()) + ")";
  if (rest == "undo_i") return Tr("Volta uma mudança.", "Goes one change back.", "Vuelve un cambio atrás.");
  if (rest == "redo_i") return Tr("Refaz a mudança desfeita.", "Does the undone change again.", "Rehace el cambio deshecho.");
  if (rest == "factory") return Tr("Visual original", "Original look", "Aspecto original");
  if (rest == "factory_i") return Tr("Tira cores e adesivos desta skin. Não mexe nas melhorias.", "Takes the colours and stickers off this skin. The upgrades stay.", "Quita colores y pegatinas de esta skin. No toca las mejoras.");
  if (rest == "save") return Tr("SALVAR", "SAVE", "GUARDAR");
  if (rest == "undo_x") return Tr("DESFAZER", "UNDO", "DESHACER");
  if (rest == "saved") return garage::Now().title.empty() ? Tr("Skin original de volta.", "Original skin back.", "Skin original de vuelta.") : Tr("Salva na lista de skins: ", "Saved on the list of skins: ", "Guardada en la lista de skins: ") + garage::Now().title;
  if (rest == "none") return Tr("Escolha ou crie um adesivo primeiro.", "Pick or make a sticker first.", "Elige o crea una pegatina primero.");
  if (rest == "full") return Tr("O casco já tem 24 adesivos, o limite.", "The hull already has 24 stickers, the limit.", "El casco ya tiene 24 pegatinas, el límite.");
  if (rest == "ask") return Tr("Você mudou a pintura. Quer salvar?", "You changed the paint. Save it?", "Cambiaste la pintura. ¿Quieres guardarla?");
  if (rest == "letters_i" && !e.text_is_name) return Tr("Até 20 letras.", "Up to 20 letters.", "Hasta 20 letras.");
  if (rest == "letters_i") return Tr("Até 20 letras. Vazio volta ao nome original.", "Up to 20 letters. Empty goes back to the original name.", "Hasta 20 letras. Vacío vuelve al nombre original.");
  if (rest == "erase") return Tr("APAGAR", "DELETE", "BORRAR");
  if (rest == "space") return Tr("ESPAÇO", "SPACE", "ESPACIO");
  if (rest == "mirror") return Tr("ESPELHAR", "MIRROR", "REFLEJAR");
  if (rest == "next") return Tr("OUTRO DESENHO", "NEXT PICTURE", "OTRO DIBUJO");
  return id;
}

// ---- screens -----------------------------------------------------------------------------------------------------
inline void GarageRowsOn(Tree& t, const std::vector<const char*>& ids, int& y, std::vector<std::string>& chain, int step = 36) {
  for (const char* id : ids) {
    t.Add("Buttons", id, "AkUIUnitsSettingEntity",
          {{"Heading String ID", T(std::string("Rwg_R") + id)}, {"HeadingFont", T("ButtonLabel")}, {"HeadingSelectedTextColor", Color(1, 110, 255)},
           {"HeadingSelectedTexture", T("UI/Button_selected")}, {"HeadingTextHeight", N(29)}, {"HeadingTextWidth", N(264)},
           {"HeadingUnselectedTexture", T("UI/Button_unselected")}, {"LeftArrowPositionX", N(356)}, {"LeftArrowPositionY", N(8)},
           {"LeftArrowTexture", T("UI/Arrow_selector_left")}, {"Position X", N(596)}, {"Position Y", N(y)}, {"RightArrowPositionX", N(588)},
           {"RightArrowPositionY", N(8)}, {"RightArrowTexture", T("UI/Arrow_selector_right")}, {"Screen Scale", Scale()}, {"ValueFont", T("ComboBoxValue")},
           {"ValueLockedSelectedTextColor", Color(128, 100, 0)}, {"ValueLockedTextColor", Color(129, 129, 129)}, {"ValueSelectedTextColor", Color(255, 200, 0)},
           {"ValueTextHeight", N(22)}, {"ValueTextWidth", N(210)}, {"ValueTextX", N(378)}, {"ValueTextY", N(4)}, {"ValueTexture", T("UI/Button_selector")},
           {"ValueTexturePositionX", N(320)}, {"ValueTexturePositionY", N(0)}});
    chain.push_back(std::string("Buttons/") + id);
    y += step;
  }
}
inline void GarageButtonsOn(Tree& t, const std::vector<Button>& list, int& y, std::vector<std::string>& chain, int x = 756, int step = 36) {
  for (const auto& b : list) {
    t.Add("Buttons", b.id, "#UIButton", {{"String ID", T(b.text)}, {"X", N(x)}, {"Y", N(y)}});
    t.Add("Actions", "Info" + b.id, "AkSetInfoStringUIAction", {{"Info String ID", T(b.info)}});
    t.Connect("Buttons/" + b.id, "OnFocus", "Actions/Info" + b.id, "Trigger");
    Command(t, "Go" + b.id, b.command);
    t.Connect("Buttons/" + b.id, "Pressed", "Actions/Go" + b.id, "Trigger");
    chain.push_back("Buttons/" + b.id);
    y += step;
  }
}
inline void On(Tree& t, const std::string& event, const std::string& command) {
  t.Add("Events", "On" + event, "AkUIEventEntity", {{"Event", T(event)}});
  Command(t, "Do" + event, command);
  t.Connect("Events/On" + event, "Trigger", "Actions/Do" + event, "Trigger");
}
inline void Goes(Tree& t, const std::string& screen) {  // the event RwGo<screen> opens it
  t.Add("Events", "RwGo" + screen, "AkUIEventEntity", {{"Event", T("RwGo" + screen)}});
  t.Add("Actions", "RwGo" + screen, "AkPushScreenUIAction", {{"Screen", T("Screens/" + screen)}});
  t.Connect("Events/RwGo" + screen, "Trigger", "Actions/RwGo" + screen, "Trigger");
}
// Over the boat: no camera of its own (ht_garage_live.h moves it) and B as a command, so nothing is lost by leaving.
inline Tree OverBoat(const std::string& id, const std::string& title, const std::string& sub, std::vector<Footer> footer, bool plain_back) {
  auto t = Blank(id, title, sub, std::move(footer), plain_back);
  t.Remove("Actions/SetCamera");
  Command(t, "In", "g:in:" + id);
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  if (plain_back) return t;
  Command(t, "Back", "g:back");
  t.Connect("Events/Back", "Trigger", "Actions/Back", "Trigger");
  t.Add("Events", "Pop", "AkUIEventEntity", {{"Event", T("RwPop")}});
  t.Connect("Events/Pop", "Trigger", "Actions/PopScreen", "Trigger");
  return t;
}
inline void AsksToSave(Tree& t) {
  t.Add("Events", "Ask", "AkUIEventEntity", {{"Event", T("RwAsk")}});
  t.Add("Actions", "Question", "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Confirm")}, {"String ID", T("Rwg_Zask")}, {"Type", T("YesNo")}});
  t.Connect("Events/Ask", "Trigger", "Actions/Question", "Show");
  Command(t, "Keep", "g:save");
  Command(t, "Drop", "g:discard");
  t.Connect("Actions/Question", "OnYes", "Actions/Keep", "Trigger");
  t.Connect("Actions/Question", "OnNo", "Actions/Drop", "Trigger");
  t.Connect("Actions/Question", "OnYes", "Actions/PopScreen", "Trigger");
  t.Connect("Actions/Question", "OnNo", "Actions/PopScreen", "Trigger");
}
inline Tree BoatHub() {
  auto t = OverBoat("RwBoat", "Rwg_t", "Rwg_Zboat", {{"Common_Back", "ButtonCancel"}, {"Common_Accept", "ButtonAccept"}}, true);
  std::vector<std::string> chain;
  int y = 196;
  GarageButtonsOn(t, {{"Upgrades", "Rwt_upgrades", "Rwg_Zupgrades_i", "", "g:go:RwUpgrades"}, {"Paint", "Rwg_Zpaint", "Rwg_Zpaint_i", "", "g:go:RwPaint"}, {"Stickers", "Rwg_Zstickers", "Rwg_Zstickers_i", "", "g:go:RwStickers"},
                      {"Name", "Rwg_Zname", "Rwg_Zname_i", "", "g:name"}, {"HullName", "Rwg_Zhullname", "Rwg_Zhullname_i", "", "g:hullname"}, {"PaintName", "Rwg_Zpapername", "Rwg_Zpapername_i", "", "g:papername"}, {"Mine", "Rwg_Zmine", "Rwg_Zmine_i", "", "g:go:RwMine"}, {"View", "Rwg_Zview", "Rwg_Zview_i", "", "g:go:RwView"}, {"Stats", "Rwg_e", "Rwg_f", "", "g:go:RwStats"}}, y, chain, 756, 40);
  Chain(t, chain);
  for (const char* s : {"RwUpgrades", "RwPaint", "RwStickers", "RwName", "RwMine", "RwView", "RwStats"}) Goes(t, s);
  return t;
}
inline Tree PaintScreen() {
  auto t = OverBoat("RwPaint", "Rwg_Zpaint", "Rwg_t", {{"Common_Back", "ButtonCancel"}, {"Rwg_Zsave", "Button_X"}, {"Rwg_Zundo_x", "Button_Y"}}, false);
  std::vector<std::string> chain;
  int y = 200;
  GarageRowsOn(t, {"hull", "part", "colour", "recent", "hue", "saturation", "light"}, y, chain);
  y += 12;
  GarageButtonsOn(t, {{"Undo", "Rwg_Zundo", "Rwg_Zundo_i", "", "g:undo"}, {"Redo", "Rwg_Zredo", "Rwg_Zredo_i", "", "g:redo"}, {"Factory", "Rwg_Zfactory", "Rwg_Zfactory_i", "", "g:factory"}}, y, chain, 910);
  Chain(t, chain);
  On(t, "PadX", "g:save"); On(t, "PadY", "g:undo");
  AsksToSave(t);
  return t;
}
inline void Asks(Tree& t, const std::string& event, const std::string& words, const std::string& command) {  // yes or no
  t.Add("Events", event, "AkUIEventEntity", {{"Event", T(event)}});
  t.Add("Actions", event, "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Confirm")}, {"String ID", T(words)}, {"Type", T("YesNo")}});
  t.Connect("Events/" + event, "Trigger", "Actions/" + event, "Show");
  Command(t, "Yes" + event, command);
  t.Connect("Actions/" + event, "OnYes", "Actions/Yes" + event, "Trigger");
}
inline Tree MineScreen() {
  auto t = OverBoat("RwMine", "Rwg_Zmine", "Rwg_t", {{"Common_Back", "ButtonCancel"}, {"Rwg_Zsave", "Button_X"}, {"Rwg_Zundo_x", "Button_Y"}}, false);
  std::vector<std::string> chain;
  int y = 214;
  GarageRowsOn(t, {"kept"}, y, chain);
  y += 10;
  GarageButtonsOn(t, {{"KeepAs", "Rwg_Zkeepas", "Rwg_Zkeepas_i", "", "g:keepas"}, {"Over", "Rwg_Zover", "Rwg_Zover_i", "", "g:ask:RwAskOver"}, {"Away", "Rwg_Zaway", "Rwg_Zaway_i", "", "g:ask:RwAskAway"}, {"Import", "Rwg_Zimport", "Rwg_Zimport_i", "", "g:import"}}, y, chain, 910);
  y += 10;
  GarageRowsOn(t, {"images", "custom"}, y, chain);
  y += 10;
  GarageButtonsOn(t, {{"Export", "Rwg_Zexport", "Rwg_Zexport_i", "", "g:export"}}, y, chain, 910);
  Chain(t, chain);
  On(t, "PadX", "g:save"); On(t, "PadY", "g:undo");
  Goes(t, "RwName");
  Asks(t, "RwAskOver", "Rwg_Zover_q", "g:over"); Asks(t, "RwAskAway", "Rwg_Zaway_q", "g:away");
  AsksToSave(t);
  return t;
}
inline Tree StickersScreen() {
  auto t = OverBoat("RwStickers", "Rwg_Zstickers", "Rwg_t", {{"Common_Back", "ButtonCancel"}, {"Rwg_Zsave", "Button_X"}, {"Rwg_Zundo_x", "Button_Y"}}, false);
  std::vector<std::string> chain;
  int y = 196;
  GarageRowsOn(t, {"which"}, y, chain);
  y += 6;
  GarageButtonsOn(t, {{"New", "Rwg_Znew", "Rwg_Znew_i", "", "g:new"}, {"Write", "Rwg_Zwrite", "Rwg_Zwrite_i", "", "g:write"}, {"Place", "Rwg_Zplace", "Rwg_Zplace_i", "", "g:sticker:RwPlace"}, {"Change", "Rwg_Zchange", "Rwg_Zchange_i", "", "g:sticker:RwSticker"},
                      {"Copy", "Rwg_Zcopy", "Rwg_Zcopy_i", "", "g:copy"}, {"Other", "Rwg_Zother", "Rwg_Zother_i", "", "g:other"}, {"Remove", "Rwg_Zremove", "Rwg_Zremove_i", "", "g:remove"},
                      {"Undo", "Rwg_Zundo", "Rwg_Zundo_i", "", "g:undo"}, {"Redo", "Rwg_Zredo", "Rwg_Zredo_i", "", "g:redo"}, {"Factory", "Rwg_Zfactory", "Rwg_Zfactory_i", "", "g:factory"}}, y, chain, 910);
  Chain(t, chain);
  On(t, "PadX", "g:save"); On(t, "PadY", "g:undo");
  for (const char* s : {"RwPlace", "RwSticker", "RwName"}) Goes(t, s);
  AsksToSave(t);
  return t;
}
inline Tree StickerScreen() {
  auto t = OverBoat("RwSticker", "Rwg_Zchange", "Rwg_Zstickers", {{"Common_Back", "ButtonCancel"}, {"Rwg_Zundo_x", "Button_Y"}}, true);
  std::vector<std::string> chain;
  int y = 214;
  GarageRowsOn(t, {"group", "art", "tint", "size", "turn", "opacity", "mirror", "order"}, y, chain, 42);
  Chain(t, chain);
  On(t, "PadY", "g:undo");
  return t;
}
inline Tree PlaceScreen() {
  auto t = OverBoat("RwPlace", "Rwg_Zplace", "Rwg_Zstickers", {{"Common_Accept", "ButtonAccept"}, {"Common_Back", "ButtonCancel"}, {"Rwg_Zmirror", "Button_X"}, {"Rwg_Znext", "Button_Y"}}, false);
  t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwg_Zplace_i")}});
  t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
  On(t, "PadA", "g:placed"); On(t, "PadX", "g:mirror"); On(t, "PadY", "g:next");
  return t;
}
inline Tree ViewScreen() {
  auto t = OverBoat("RwView", "Rwg_t", "Rwg_Zview", {{"Rwg_Zturbo", "ButtonAccept"}, {"Common_Back", "ButtonCancel"}}, true);
  t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwg_Zview_i")}});
  t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
  On(t, "PadA", "g:turbo");
  return t;
}
inline void LetterGridOn(Tree& t);  // the words being typed and the letters
inline Tree NameScreen() {
  auto t = OverBoat("RwName", garage::Now().text_is_title ? "Rwg_Zpapername" : garage::Now().text_is_paint ? "Rwg_Zkeepas" : garage::Now().text_is_name ? "Rwg_Zname" : "Rwg_Zwrite", "Rwg_t", {{"Common_Accept", "ButtonAccept"}, {"Common_Back", "ButtonCancel"}, {"Rwg_Zerase", "Button_X"}, {"Rwg_Zspace", "Button_Y"}}, false);
  t.Add("Actions", "Info", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwg_Zletters_i")}});
  t.Connect("Events/Enter", "Trigger", "Actions/Info", "Trigger");
  LetterGridOn(t);
  return t;
}
inline void LetterGridOn(Tree& t) {
  t.Add("", "Grid", "AkUIContainerEntity");
  const auto& all = LetterKeys();
  const int plain = int(all.size()) - kWideKeys, lines = (plain + kLetterColumns - 1) / kLetterColumns;
  // Each line starts a little to the left of the one above, so that the keys stand in leaning columns.
  constexpr int w = 53, h = 46, step = 11, head = 62, edge = 16;
  const int x0 = 604, y0 = 262, wide = w * kLetterColumns, tall = head + 12 + h * (lines + 1) + 14, lean = step * tall / h;
  const auto left = [&](int line) { return x0 + (lines - line) * step; };
  const auto text = [&](const std::string& name, const std::string& id, const char* font, int x, int y, int width, int depth, bool shown = true, const char* side = "center") {
    t.Add("Grid", name, "AkUITextEntity", {{"Font", T(font)}, {"Height", N(34)}, {"Horizontal Alignment", T(side)}, {"Single Line", Value::Bool(true)}, {"No Clip", Value::Bool(true)}, {"Screen Scale", Scale()}, {"String ID", T(id)},
                                           {"UI Draw / Depth", N(depth)}, {"Vertical Alignment", T("center")}, {"Visible", Value::Bool(shown)}, {"Width", N(width)}, {"X", N(x)}, {"Y", N(y)}});
  };
  const int top = y0 - head - 12, board = x0 - edge - step / 2;
  Picture(t, "Grid", "Back", art::KeyBoard(float(wide + lean + edge * 2), float(tall), float(lean), float(head)), board, top, wide + lean + edge * 2, tall, 4);
  const int typed = left(-1) + 6;
  Picture(t, "Grid", "Line", art::Groove(430, 42), typed, top + 10, 430, 42, 2);
  text("Typed", "Rwg_Ztyped", "RwTyped", typed + 40, top + 13, 350, -2);
  text("Count", "Rwg_Zcount", "RwWait", typed + 436, top + 13, 78, -2);
  for (int i = 0; i < int(all.size()); ++i) {
    const bool last = i >= plain;
    const int line = last ? lines : i / kLetterColumns, width = last ? 129 : w - 1, high = h - 5, n = last ? i - plain : i % kLetterColumns;
    const int x = left(line) + n * (last ? 133 : w), y = y0 + line * h + (last ? 6 : 0), slant = step * high / h;
    const auto k = std::to_string(i);
    Picture(t, "Grid", "K" + k, art::LetterKey(float(width), float(high), float(slant), last), x, y, width, high, 2);
    Picture(t, "Grid", "On" + k, art::LetterKey(float(width), float(high), float(slant), 2), x, y, width, high, 0, i == OnLetters().at);
    text("T" + k, "Rwg_L" + k, last ? "RwKeyWide" : "RwKey", x, y + 3, width, -2);
    for (const char* what : {"Show", "Hide"}) {
      const auto event = "RwCell" + k + what;
      t.Add("Events", event, "AkUIEventEntity", {{"Event", T(event)}});
      t.Connect("Events/" + event, "Trigger", "Grid/On" + k, what);
    }
  }
  OnLetters().shown = OnLetters().at;
}
}  // namespace ht::menu_screens
