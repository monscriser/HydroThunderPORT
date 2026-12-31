#pragma once
// The garage: its screens and texts. The boats, their paint and the 3D view are the game's own list ("#BoatConfig"); the
// upgrades (ht_upgrades.h) are a screen of ours over the same view. Included by ht_native_menu.h, whose tools it uses.

#include "ht_garage_edit.h"
#include "ht_stats_words.h"

namespace ht::menu_screens {
struct Garage { std::string boat, name, plain; bool mod = false; int row = 0, from = 0, price = 0; bool point = false; uint32_t screen = 0; };
inline Garage& InGarage() { static Garage g; return g; }

inline std::string AttributeName(int a) {
  switch (a) {
    case upgrades::kSpeed: return Tr("Velocidade", "Top speed", "Velocidad");
    case upgrades::kAcceleration: return Tr("Aceleração", "Acceleration", "Aceleración");
    case upgrades::kHandling: return Tr("Dirigibilidade", "Handling", "Manejo");
    case upgrades::kStability: return Tr("Estabilidade", "Stability", "Estabilidad");
    default: return "Nitro";
  }
}
inline std::string AttributeHelp(int a) {
  switch (a) {
    case upgrades::kSpeed: return Tr("Limite de velocidade", "Speed limit", "Límite de velocidad");
    case upgrades::kAcceleration: return Tr("Força do motor", "Engine thrust", "Fuerza del motor");
    case upgrades::kHandling: return Tr("Rapidez para virar", "Turning speed", "Rapidez al girar");
    case upgrades::kStability: return Tr("Firmeza nas ondas e nos saltos", "Steadiness on waves and jumps", "Firmeza en olas y saltos");
    default: return Tr("Força do nitro", "Boost strength", "Fuerza del nitro");
  }
}
inline std::string Percent(int a, int level) {  // what it adds to the boat as it left the factory
  auto levels = upgrades::kStock;
  levels[a] = level;
  char text[16];
  std::snprintf(text, sizeof text, "+%.1f%%", (upgrades::Gain(levels, upgrades::Attribute(a)) - 1.0f) * 100.0f);
  if (const auto dot = std::string_view(text).find('.'); dot != std::string_view::npos && Tr(",", ".", ",") == ",") text[dot] = ',';
  return text;
}
inline constexpr int kStats = history::kLines;
inline int Tongue() { return Tr("0", "1", "2")[0] - '0'; }
inline std::string GarageWords(const std::string& id) {  // Rwg_<what>[number][.turn]
  const auto& g = InGarage();
  const char what = id[4];
  if (std::isupper(uint8_t(what))) return EditWords(id);
  const int a = id.size() > 5 ? std::clamp(id[5] - '0', 0, what == 's' || what == 'w' ? int(kStats) - 1 : int(upgrades::kAttributes) - 1) : 0;
  const int level = upgrades::Bought(g.boat)[a], limit = upgrades::LimitsOf(g.boat)[a], points = upgrades::PointsLeft();
  const auto balance = wallet::Mine().Balance();
  if (what == 't') return g.name;
  if (what == 'a') return AttributeName(a);
  if (what == 'p') return Percent(a, level);
  if (what == 'c') return level >= limit ? Tr("MÁX", "MAX", "MÁX") : points ? Tr("1 ponto", "1 point", "1 punto") : Credits(upgrades::Cost(level + upgrades::kStep));
  if (what == 'u') return upgrades::Stock(g.boat) ? Tr("Usar as melhorias", "Use the upgrades", "Usar las mejoras") : Tr("Usar o original", "Use it as factory", "Usar el original");
  if (what == 'v') return upgrades::Stock(g.boat) ? Tr("O barco corre como saiu de fábrica. As melhorias estão guardadas.", "The boat races as it left the factory. The upgrades are kept.", "La lancha corre como salió de fábrica. Las mejoras están guardadas.")
                                                  : Tr("Corre com o barco original sem perder o que você comprou.", "Races with the factory boat without losing what you bought.", "Corre con la lancha original sin perder lo comprado.");
  if (what == 'i') {
    if (level >= limit)
      return AttributeHelp(a) + ": " + Percent(a, level) + ". " +
             (limit >= upgrades::kFull ? Tr("Já está no máximo.", "Already at its best.", "Ya está al máximo.")
                                       : Tr("Este é o limite deste barco: não é um dos pontos fortes dele.", "This is the limit of this boat: it is not one of its strengths.", "Este es el límite de esta lancha: no es uno de sus puntos fuertes."));
    return AttributeHelp(a) + ": " + Percent(a, level) + "  >  " + Percent(a, level + upgrades::kStep) + ". " +
           (points ? Tr("Pontos grátis: ", "Free points: ", "Puntos gratis: ") + std::to_string(points) : Tr("Custa ", "Costs ", "Cuesta ") + Credits(upgrades::Cost(level + upgrades::kStep))) + ".";
  }
  if (what == 'e') return Tr("Estatísticas", "Statistics", "Estadísticas");
  if (what == 'f') return Tr("Corridas, vitórias, distância e créditos deste barco.", "Races, wins, distance and credits of this boat.", "Carreras, victorias, distancia y créditos de esta lancha.");
  if (what == 's') return history::Name(a, Tongue());
  if (what == 'w') return history::Value(history::Mine().Of(g.boat), wallet::Mine(), g.boat, a, Tongue());
  if (what == 'y') return history::SinceWords(history::Mine().Since(), Tongue());
  // The questions, about the step picked.
  const auto step = g.name + ", " + AttributeName(g.row) + ": " + Percent(g.row, g.from) + "  >  " + Percent(g.row, g.from + upgrades::kStep);
  if (what == 'q' && g.point)
    return step + "\n" + Tr("Usar 1 ponto grátis? Você tem ", "Use 1 free point? You have ", "¿Usar 1 punto gratis? Tienes ") + std::to_string(points) + ".";
  if (what == 'q')
    return step + "\n" + Tr("Melhorar por ", "Upgrade for ", "¿Mejorar por ") + Credits(g.price) + Tr(" créditos?", " credits?", " créditos?") + "\n" +
           Tr("Saldo: ", "Balance: ", "Saldo: ") + Credits(balance) + Tr(". Depois: ", ". After: ", ". Después: ") + Credits(balance - g.price) + ".";
  if (what == 'n')
    return step + "\n" + Tr("Preço: ", "Price: ", "Precio: ") + Credits(g.price) + Tr(". Seu saldo: ", ". Your balance: ", ". Tu saldo: ") + Credits(balance) + Tr(". Faltam ", ". You need ", ". Te faltan ") +
           Credits(std::max<int64_t>(0, g.price - balance)) + Tr(". Corra para ganhar mais.", " more. Race to earn more.", ". Corre para ganar más.");
  return id;
}

// The boats, with their paint: A on one of yours opens what can be done to it.
inline Tree GarageScreen() {
  auto t = Blank("RwGarage", "Rwt_garage", "Rwt_garage_sub", {{"Common_Back", "ButtonCancel"}, {"Common_Accept", "ButtonAccept"}}, true);
  t.Remove("Actions/SetCamera");  // the list has its own
  const auto link = [](const std::string& to, const char* plug) {
    auto l = Value::Map(), list = Value::List(), end = Value::Map();
    l.Set("EntityName", T("RwGarage/" + to)); l.Set("PlugName", T(plug));
    list.list.push_back(std::move(l));
    end.Set("Connections", std::move(list));
    return end;
  };
  t.Add("Actions", "GoUpgrades", "AkPushScreenUIAction", {{"Screen", T("Screens/RwBoat")}});
  Command(t, "In", "g:in:RwGarage");
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  Command(t, "Leave", "g:leave");
  t.Connect("Events/Back", "Trigger", "Actions/Leave", "Trigger");
  t.Half("Actions/GoUpgrades", "Trigger", "BoatConfigTemplate/Logic/IfAvailable", "True");
  auto at = link("Actions/GoUpgrades", "Trigger");
  for (const char* key : {"True", "Plugs", "AkScriptComponent", "Components", "IfAvailable", "ChildEntities", "Logic"}) {
    auto up = Value::Map();
    up.Set(key, std::move(at));
    at = std::move(up);
  }
  auto entity = Value::Map(), data = Value::Map();
  data.Set("ChildEntities", std::move(at));
  entity.Set("data", std::move(data)); entity.Set("name", T("BoatConfigTemplate")); entity.Set("type", T("#BoatConfig"));
  t.Children(t.root)->list.push_back(std::move(entity));
  return t;
}
// Five attributes: the name, ten steps, how far it is and what the next step costs.
inline Tree UpgradeScreen() {
  auto t = Blank("RwUpgrades", "Rwg_t", "Rwt_upgrades", {{"Common_Back", "ButtonCancel"}, {"Rwt_improve", "ButtonAccept"}}, true);
  t.Remove("Actions/SetCamera");
  Command(t, "In", "g:in:RwUpgrades");
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  t.Add("", "Bars", "AkUIContainerEntity");
  const auto levels = upgrades::Bought(InGarage().boat), limits = upgrades::LimitsOf(InGarage().boat);
  const int x = 600, top = 224, step = 46, first = x + 304;
  for (const auto& [id, at, w] : {std::tuple{"Rwt_gain", x + 458, 90}, {"Rwt_cost", x + 532, 86}}) Line(t, "Bars", id, id, "RwLabel", at, top - 30, w, 26, "right");
  std::vector<std::string> chain;
  const auto on = [&](const std::string& event, const std::string& entity, const char* what) { t.Connect("Events/" + event, "Trigger", "Bars/" + entity, what); };
  for (int a = 0; a < upgrades::kAttributes; ++a) {
    const auto k = std::to_string(a);
    const int most = (limits[a] - upgrades::kFactory) / upgrades::kStep;  // the row ends where this boat does
    const int y = top + a * step, now = std::clamp((levels[a] - upgrades::kFactory) / upgrades::kStep, 0, 10);
    t.Add("Buttons", "Up" + k, "#UIButton", {{"String ID", T("Rwg_a" + k)}, {"X", N(x)}, {"Y", N(y)}});
    Command(t, "Info" + k, "up_info:" + k);
    Command(t, "Ask" + k, "up_ask:" + k);
    t.Connect("Buttons/Up" + k, "OnFocus", "Actions/Info" + k, "Trigger");
    t.Connect("Buttons/Up" + k, "Pressed", "Actions/Ask" + k, "Trigger");
    Picture(t, "Bars", "Groove" + k, art::Groove(384, 32), x + 274, y - 1, 384, 32, 2);
    // Up to ten steps, green when they are bought; the ball is on the last one bought and the clear one where the next would put it.
    for (int i = 0; i < most; ++i) {
      const auto n = k + std::to_string(i);
      for (const bool lit : {false, true})
        Picture(t, "Bars", (lit ? "On" : "Off") + n, lit ? art::GreenTick() : "UI/StatsTickOff", first + i * 17, y + 9, 32, 32, lit ? 0 : 1, !lit || i < now);
      t.Add("Events", "Tick" + n, "AkUIEventEntity", {{"Event", T("RwTick" + n)}});
      on("Tick" + n, "On" + n, "Show");
    }
    for (int i = 0; i <= most; ++i)
      for (const bool next : {false, true}) {
        if (next && !i) continue;
        const auto name = (next ? "Next" : "Ball") + k + "_" + std::to_string(i);
        Picture(t, "Bars", name, art::Ball(next), first - 18 + i * 17, y + 3, 24, 24, next ? -1 : -2, i == now + next);
        for (int e = 0; e < most; ++e)  // step e bought: e + 1 of them now
          if (const int d = i - next - e; d == 1 || d == 0) on("Tick" + k + std::to_string(e), name, d ? "Show" : "Hide");
      }
    Line(t, "Bars", "p" + k, "Rwg_p" + k, "RwGain", x + 476, y, 72, 29, "right");
    Line(t, "Bars", "c" + k, "Rwg_c" + k, "BoatStat", x + 536, y, 82, 29, "right");
    chain.push_back("Buttons/Up" + k);
  }
  t.Add("Buttons", "Use", "#UIButton", {{"String ID", T("Rwg_u")}, {"X", N(x)}, {"Y", N(top + step * upgrades::kAttributes + 16)}});
  Command(t, "InfoUse", "up_use_info");
  Command(t, "GoUse", "up_use");
  t.Connect("Buttons/Use", "OnFocus", "Actions/InfoUse", "Trigger");
  t.Connect("Buttons/Use", "Pressed", "Actions/GoUse", "Trigger");
  chain.push_back("Buttons/Use");
  Chain(t, chain);
  t.Add("Actions", "Ask_up", "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Confirm")}, {"String ID", T("Rwg_q")}, {"Type", T("YesNo")}});
  t.Add("Events", "Ask_up", "AkUIEventEntity", {{"Event", T("RwAsk_up")}});
  t.Connect("Events/Ask_up", "Trigger", "Actions/Ask_up", "Show");
  Command(t, "Do_up", "up_buy");
  t.Connect("Actions/Ask_up", "OnYes", "Actions/Do_up", "Trigger");
  t.Add("Actions", "RwPoor", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_poor")}, {"String ID", T("Rwg_n")}});
  t.Add("Events", "RwPoor", "AkUIEventEntity", {{"Event", T("RwPoor")}});
  t.Connect("Events/RwPoor", "Trigger", "Actions/RwPoor", "Show");
  return t;
}
// What this boat did in this profile.
inline Tree StatsScreen() {
  auto t = OverBoat("RwStats", "Rwg_t", "Rwg_e", {{"Common_Back", "ButtonCancel"}}, true);
  t.Add("", "Lines", "AkUIContainerEntity");
  const int x = 676, top = 200, gap = 10, plate = (560 - 2 * gap) / 3, table = top + 104, head = 34, step = 41;
  for (int i = 0; i < 3; ++i) {  // races, wins, podiums
    const auto k = std::to_string(i);
    const int at = x + i * (plate + gap);
    Picture(t, "Lines", "Plate" + k, art::Plate(float(plate), 94), at, top, plate, 94, 2);
    Line(t, "Lines", "w" + k, "Rwg_w" + k, "RwBig", at, top + 12, plate, 42, "center");
    Line(t, "Lines", "s" + k, "Rwg_s" + k, "RwLabel", at, top + 60, plate, 24, "center");
  }
  Picture(t, "Lines", "Table", art::Table(560, head, step, kStats - 3), x, table, 560, head + step * (kStats - 3), 2);
  Line(t, "Lines", "y", "Rwg_y", "RwLabel", x + 20, table + 2, 520, 29);
  for (int i = 3; i < kStats; ++i) {
    const auto k = std::to_string(i);
    const int y = table + head + (i - 3) * step + 6;
    Line(t, "Lines", "s" + k, "Rwg_s" + k, "RwRow", x + 20, y, 330, 29);
    Line(t, "Lines", "w" + k, "Rwg_w" + k, "RwRowValue", x + 300, y, 240, 29, "right");
  }
  return t;
}
// X in the screens where a boat is picked for an event, all but the one of the split screen.
inline void BoatScreen(Tree& t) {
  Command(t, "RwGarage", "garage");
  t.Add("Events", "RwOnX", "AkUIEventEntity", {{"Event", T("PadX")}});
  t.Connect("Events/RwOnX", "Trigger", "Actions/RwGarage", "Trigger");
  t.Add("Events", "RwGoUp", "AkUIEventEntity", {{"Event", T("RwGoUp")}});
  t.Add("Actions", "RwGoUp", "AkPushScreenUIAction", {{"Screen", T("Screens/RwGarage")}});
  t.Connect("Events/RwGoUp", "Trigger", "Actions/RwGoUp", "Trigger");
  if (auto* footer = t.At("ScreenFooter"))
    if (auto* words = footer->At({"data", "ChildEntities", "Footer", "Properties"})) {
      words->Set("Option 3 / String ID", T("Rwt_garage_x"));
      words->Set("Option 3 / Texture", T("UI/Button_X"));
    }
}
}  // namespace ht::menu_screens
