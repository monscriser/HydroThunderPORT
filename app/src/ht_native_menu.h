#pragma once
// The options of the port inside the game's own menus, with its own rows, buttons, footer and message boxes.
//
// The screens of the game are trees of entities joined by plugs. Screens named "Screens/Rw..." do not exist in its
// files: they are written here when the game asks for them (sub_82163118 reads a file of the pack). A row is the game's
// "Units" row (AkUIUnitsSettingEntity) whose heading is one of our keys; the hooks below fill it and take its choice.
// Texts: a key that starts with "Rw" is answered here instead of by the game's table of strings (sub_8213E328).
// From the menu to this file: a "set info string" action whose text starts with "Rw!" is a command.
// From this file to the menu: an event of the screen ("RwPop"), caught by an AkUIEventEntity.
#include "ht_art.h"
#include "ht_challenges.h"
#include "ht_dlc.h"
#include "ht_letters.h"
#include "ht_options.h"
#include "ht_reworked.h"
#include "ht_upgrades_hooks.h"
#include "ht_history_hooks.h"
#include "ht_trophies.h"
#include "ht_version.h"

namespace ht::mods { inline std::string Words(const std::string& id, const std::string& plain); }  // ht_mods.h
namespace ht::menu_screens {
using akjb::Value;
using options::Menu;
using options::Tr;

// ---- trees -------------------------------------------------------------------------------------------------------
struct Tree {
  Value root;           // the entity of the screen
  std::string name;     // the first part of the names in its connections
  Value* Children(Value& entity) { auto* v = entity.At({"data", "ChildEntities"}); return v && v->kind == Value::kList ? v : nullptr; }
  Value* At(const std::string& path) {
    Value* entity = &root;
    for (size_t from = 0; from <= path.size();) {
      const auto slash = std::min(path.find('/', from), path.size());
      const auto part = path.substr(from, slash - from);
      Value* list = Children(*entity);
      Value* found = nullptr;
      if (list) for (auto& child : list->list) if (auto* n = child.Find("name"); n && n->text == part) found = &child;
      if (!found) return nullptr;
      entity = found;
      from = slash + 1;
    }
    return entity;
  }
  void Add(const std::string& parent, const std::string& name, const char* type, std::vector<std::pair<const char*, Value>> properties = {}) {
    Value* to = parent.empty() ? &root : At(parent);
    if (!to) return;
    if (!to->Find("data")) to->Set("data", Value::Map());
    auto* data = to->Find("data");
    if (!data->Find("ChildEntities")) data->Set("ChildEntities", Value::List());
    auto entity = Value::Map(), own = Value::Map(), props = Value::Map();
    for (auto& [key, value] : properties) props.Set(key, std::move(value));
    if (!properties.empty()) own.Set("Properties", std::move(props));
    entity.Set("data", std::move(own));
    entity.Set("name", Value::Text(name));
    entity.Set("type", Value::Text(type));
    data->Find("ChildEntities")->list.push_back(std::move(entity));
  }
  void Half(const std::string& entity, const char* plug, const std::string& to, const char* to_plug) {
    Value* at = At(entity);
    if (!at) return;
    for (const char* key : {"data", "Components", "AkScriptComponent", "Plugs", plug}) {
      if (!at->Find(key)) at->Set(key, Value::Map());
      at = at->Find(key);
    }
    if (!at->Find("Connections")) at->Set("Connections", Value::List());
    auto link = Value::Map();
    link.Set("EntityName", Value::Text(name + "/" + to));
    link.Set("PlugName", Value::Text(to_plug));
    at->Find("Connections")->list.push_back(std::move(link));
  }
  void Connect(const std::string& from, const char* plug, const std::string& to, const char* to_plug) {
    if (!At(from) || !At(to)) { REXLOG_WARN("[ht-menu] {}: no {} -> {}", name, from, to); return; }
    Half(from, plug, to, to_plug);
    Half(to, to_plug, from, plug);
  }
  // Takes an entity out, with every connection to it.
  void Remove(const std::string& path) {
    const auto slash = path.rfind('/');
    Value* parent = slash == std::string::npos ? &root : At(path.substr(0, slash));
    if (!parent || !Children(*parent)) return;
    const auto leaf = slash == std::string::npos ? path : path.substr(slash + 1);
    std::erase_if(Children(*parent)->list, [&](Value& v) { auto* n = v.Find("name"); return n && n->text == leaf; });
    Unlink(root, name + "/" + path, nullptr);
  }
  static void Unlink(Value& v, const std::string& full, const char* plug) {
    if (auto* links = v.Find("Connections"); links && links->kind == Value::kList)
      std::erase_if(links->list, [&](Value& link) {
        auto* e = link.Find("EntityName"); auto* p = link.Find("PlugName");
        return e && e->text == full && (!plug || (p && p->text == plug));
      });
    for (auto& x : v.list) Unlink(x, full, plug);
    for (auto& [key, x] : v.map) Unlink(x, full, plug);
  }
  // Takes every connection of one plug out, both ends.
  void Cut(const std::string& path, const char* plug) {
    if (auto* at = At(path)) if (auto* plugs = at->At({"data", "Components", "AkScriptComponent", "Plugs"}))
      std::erase_if(plugs->map, [&](auto& e) { return e.first == plug; });
    Unlink(root, name + "/" + path, plug);
  }
  void Set(const std::string& path, const char* property, Value value) {
    if (auto* at = At(path)) if (auto* p = at->At({"data", "Properties"})) p->Set(property, std::move(value));
  }
};
inline Value T(std::string_view s) { return Value::Text(s); }
inline Value N(int v) { return Value::Int(v); }
inline Value Color(int r, int g, int b) { auto v = Value::Map(); v.Set("R", N(r)); v.Set("G", N(g)); v.Set("B", N(b)); return v; }
inline Value Scale() { auto v = Value::Map(); v.Set("X", N(1280)); v.Set("Y", N(720)); return v; }
inline Value Camera(double x, double y, double z) {
  auto v = Value::Map();
  v.Set("X", Value::Float(float(x))); v.Set("Y", Value::Float(float(y))); v.Set("Z", Value::Float(float(z)));
  return v;
}

struct Button { std::string id, text, info, screen, command; };

struct Footer { std::string text, texture; };
// Header, footer, back button and camera: what every screen of ours has. `sub` is the small line over the title.
inline Tree Blank(const std::string& id, const std::string& title, const std::string& sub, std::vector<Footer> footer, bool plain_back, bool wide = false) {
  Tree t;
  t.name = id;
  t.root = Value::Map();
  t.root.Set("data", Value::Map());
  t.root.Set("name", T(id));  // the game takes the name from the file instead: see sub_8217A2C8
  t.root.Set("type", T("AkUIScreenEntity"));
  t.Add("", "Actions", "AkSceneEntity");
  t.Add("", "Buttons", "AkUIContainerEntity");
  t.Add("", "Events", "AkUIContainerEntity");
  t.Add("Actions", "PopScreen", "AkPopScreenUIAction");
  t.Add("Actions", "SetCamera", "AkSetFrontEndCameraEntity",
        {{"Eye Position", Camera(-21.5, 34, 4)}, {"Interpolation Time", Value::Float(1.6f)}, {"Modify Eye Position", Value::Bool(true)},
         {"Modify Target Position", Value::Bool(true)}, {"Target Position", Camera(-23.6, 37, 4)}});
  t.Add("Events", "Enter", "AkUIEventEntity", {{"Event", T("ScreenEnter")}});
  t.Add("Events", "Back", "AkUIEventEntity", {{"Event", T("PadB")}});
  t.Connect("Events/Enter", "Trigger", "Actions/SetCamera", "Trigger");
  if (plain_back) t.Connect("Events/Back", "Trigger", "Actions/PopScreen", "Trigger");
  t.Add("Actions", "RwTell", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_tell")}, {"String ID", T("Rwx_t")}});
  t.Add("Events", "RwTell", "AkUIEventEntity", {{"Event", T("RwTell")}});
  t.Connect("Events/RwTell", "Trigger", "Actions/RwTell", "Show");
  // The two templates take their texts by the names of their children.
  const auto part = [&](const char* name, const char* type, std::vector<std::pair<std::string, std::vector<std::pair<std::string, Value>>>> children) {
    auto entity = Value::Map(), data = Value::Map(), list = Value::Map();
    for (auto& [child, props] : children) {
      auto c = Value::Map(), p = Value::Map();
      for (auto& [key, value] : props) p.Set(key, std::move(value));
      c.Set("Properties", std::move(p));
      list.Set(child, std::move(c));
    }
    data.Set("ChildEntities", std::move(list));
    entity.Set("data", std::move(data)); entity.Set("name", T(name)); entity.Set("type", T(type));
    t.Children(t.root)->list.push_back(std::move(entity));
  };
  std::vector<std::pair<std::string, Value>> words;
  words.push_back({"InfoTexture", T("UI/Footer_main")});
  for (size_t i = 0; i < footer.size(); ++i) {
    words.push_back({"Option " + std::to_string(i + 1) + " / String ID", T(footer[i].text)});
    words.push_back({"Option " + std::to_string(i + 1) + " / Texture", T("UI/" + footer[i].texture)});
  }
  part("ScreenFooter", "#ScreenFooter", {{"Footer", std::move(words)}});
  part("ScreenHeader", "#ScreenHeader", {{"Logo", wide ? decltype(words){{"DstWidth", N(2)}, {"DstHeight", N(2)}, {"Visible", Value::Bool(false)}} : decltype(words){{"UI Draw / Depth", N(20)}}}, {"Text", {{"String ID", T(title)}}}, {"TextSubhead", {{"String ID", T(sub)}}}});
  return t;
}
inline void Command(Tree& t, const std::string& name, const std::string& command) {
  t.Add("Actions", name, "AkSetInfoStringUIAction", {{"Info String ID", T("Rw!" + command)}});
}
// One under the other, the last one going back to the first.
inline void Chain(Tree& t, const std::vector<std::string>& items) {
  for (size_t i = 0; i < items.size() && items.size() > 1; ++i) {
    const auto& next = items[(i + 1) % items.size()];
    t.Connect(items[i], "NavDown", next, "SetFocus");
    t.Connect(next, "NavUp", items[i], "SetFocus");
  }
  if (!items.empty()) t.Connect("Events/Enter", "Trigger", items[0], "SetFocus");
}
inline void Buttons(Tree& t, const std::vector<Button>& buttons, int y = 189, int step = 40) {
  std::vector<std::string> chain;
  for (const auto& b : buttons) {
    const auto at = "Buttons/" + b.id;
    t.Add("Buttons", b.id, "#UIButton", {{"String ID", T(b.text)}, {"X", N(756)}, {"Y", N(y)}});
    t.Add("Actions", "Info" + b.id, "AkSetInfoStringUIAction", {{"Info String ID", T(b.info)}});
    t.Connect(at, "OnFocus", "Actions/Info" + b.id, "Trigger");
    if (!b.screen.empty()) t.Add("Actions", "Go" + b.id, "AkPushScreenUIAction", {{"Screen", T("Screens/" + b.screen)}});
    else Command(t, "Go" + b.id, b.command);
    t.Connect(at, "Pressed", "Actions/Go" + b.id, "Trigger");
    chain.push_back(at);
    y += step;
  }
  Chain(t, chain);
}

// ---- screens -----------------------------------------------------------------------------------------------------
inline bool InRace(bool set = false, bool value = false) { static bool race = false; if (set) race = value; return race; }

// A question before each of these commands: the event RwAsk_<command> opens it, "yes" runs the command.
inline void Asks(Tree& t, const std::vector<std::string>& commands) {
  for (const auto& what : commands) {
    const std::string box = "Ask_" + what;
    t.Add("Actions", box, "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Confirm")}, {"String ID", T("Rwm_" + what)}, {"Type", T("YesNo")}});
    t.Add("Events", box, "AkUIEventEntity", {{"Event", T("RwAsk_" + what)}});
    t.Connect("Events/" + box, "Trigger", "Actions/" + box, "Show");
    Command(t, "Do_" + what, what);
    t.Connect("Actions/" + box, "OnYes", "Actions/Do_" + what, "Trigger");
  }
}
inline void Picture(Tree& t, const std::string& group, const std::string& name, const std::string& texture, float x, float y, float w, float h, int depth, bool shown);
// The mark of a boat the player did not see yet, at one of the places of mods::Fresh; NewsFrame makes it breathe. It goes when
// `button` has the focus.
inline void Shown(Tree& t, const std::string& group, const std::string& name) {  // by the events Rw<name>Show and Rw<name>Hide
  for (const char* what : {"Show", "Hide"}) {
    const auto event = "Rw" + name + what;
    t.Add("Events", event, "AkUIEventEntity", {{"Event", T(event)}});
    t.Connect("Events/" + event, "Trigger", group + "/" + name, what);
  }
}
inline void DotSteps(Tree& t, const std::string& group, const std::string& dot, int x, int y, int depth, int all) {
  for (int i = 0; i < all; ++i) {
    const auto name = dot + "_" + std::to_string(i);
    Picture(t, group, name, art::Dot(i, all), x, y, 24, 24, depth, false);
    Shown(t, group, name);
  }
}
inline void NewsDot(Tree& t, int place, const std::string& button, const std::string& enter, int y) {
  t.Add("", "RwNew", "AkUIContainerEntity");  // not among the buttons: what is there takes a place in their column
  DotSteps(t, "RwNew", "Dot", 1039, y + 2, -8, art::kDots);
  Command(t, "RwDots", "dots_" + std::to_string(place));
  t.Connect(enter, "Trigger", "Actions/RwDots", "Trigger");
  Command(t, "RwPassed", "passed_" + std::to_string(place));
  t.Connect(button, "OnFocus", "Actions/RwPassed", "Trigger");
}
inline void Goes(Tree& t, const std::string& screen);
inline Tree Hub() {
  auto t = Blank("RwMenu", "Rwt_title", "Rwt_sub", {{"Common_Accept", "ButtonAccept"}, {"Common_Back", "ButtonCancel"}}, true);
  std::vector<Button> list;
  for (const char* id : {"Video", "Audio", "Controls", "Game"}) if (Menu().FindSection(id)) list.push_back({id, std::string("Rwn_") + id, std::string("Rwi_") + id, std::string("Rw") + id, ""});
  list.push_back({"Mods", "Rwb_t", "Rwb_t_i", "", "m:enter"});
  list.push_back({"How", "HelpOptions_010", "HelpOptions_InfoHow", "HowToPlay", ""});
  list.push_back({"Credits", "HelpOptions_013", "HelpOptions_InfoCredits", "Credits", ""});
  if (!Menu().Waiting().empty()) list.push_back({"Restart", "Rwt_restart", "Rwt_restart_i", "", "ask_restart"});
  Buttons(t, list);
  NewsDot(t, 1, "Buttons/Mods", "Events/Enter", 189 + 40 * int(std::find_if(list.begin(), list.end(), [](const Button& b) { return b.id == "Mods"; }) - list.begin()));
  Asks(t, {"restart"});
  Goes(t, "RwMods");
  return t;
}

// One row of the game's own kind: the name and, beside it, the choice between two arrows. `heading` is a key of texts.
inline constexpr int kRowWidth = 622;
// The list of a screen of options: as many rows as fit are seen, the others wait above and below. A row is put where the
// list is now each time the game updates it (Place); one that is not seen waits off the screen.
struct Scroll {
  static constexpr int kTop = 192, kStep = 42, kSeen = 9, kAway = -2000;
  std::map<std::string, int> lines;  // key of the heading -> its line
  int count = 0, first = 0;          // lines; the first one seen
  float now = 0;                     // where the list is, on its way to `first`
  std::chrono::steady_clock::time_point moved{};
  int Last() const { return std::max(0, count - kSeen); }
  void Show(const std::string& key) {
    const auto it = lines.find(key);
    if (it == lines.end()) return;
    // The line before and the one after stay in sight, so that the heading and what comes next are seen.
    if (it->second - 1 < first) first = it->second - 1;
    if (it->second + 1 >= first + kSeen) first = it->second + 2 - kSeen;
    first = std::clamp(first, 0, Last());
  }
  void Move() {
    const auto t = std::chrono::steady_clock::now();
    const float dt = std::min(0.1f, std::chrono::duration<float>(t - moved).count());
    moved = t;
    if (std::fabs(float(first) - now) > float(kSeen)) now = float(first);  // from one end to the other
    now += (float(first) - now) * (1 - std::exp(-dt * 24));
    if (std::fabs(float(first) - now) < 0.02f) now = float(first);
  }
  int Y(int line) const {
    const float at = (float(line) - now) * kStep;
    return at < -kStep * 0.4f || at > (kSeen - 0.6f) * kStep ? kAway : kTop + int(std::lround(at));
  }
};
inline std::string& Showing() { static std::string section; return section; }  // the list on the screen
inline std::map<std::string, Scroll>& Lists() { static std::map<std::string, Scroll> all; return all; }  // section -> its list
inline void Row(Tree& t, const std::string& id, const std::string& heading, int x, int y, const char* type = "AkUIUnitsSettingEntity") {
  t.Add("Buttons", id, type,
        {{"Heading String ID", T(heading)}, {"HeadingFont", T("ButtonLabel")}, {"HeadingSelectedTextColor", Color(1, 110, 255)},
         {"HeadingSelectedTexture", T("UI/Button_selected")}, {"HeadingTextHeight", N(29)}, {"HeadingTextWidth", N(264)},
         {"HeadingUnselectedTexture", T("UI/Button_unselected")}, {"LeftArrowPositionX", N(342)}, {"LeftArrowPositionY", N(8)},
         {"LeftArrowTexture", T("UI/Arrow_selector_left")}, {"Position X", N(x)}, {"Position Y", N(y)}, {"RightArrowPositionX", N(574)},
         {"RightArrowPositionY", N(8)}, {"RightArrowTexture", T("UI/Arrow_selector_right")}, {"Screen Scale", Scale()}, {"ValueFont", T("ComboBoxValue")},
         {"ValueLockedSelectedTextColor", Color(128, 100, 0)}, {"ValueLockedTextColor", Color(129, 129, 129)}, {"ValueSelectedTextColor", Color(255, 200, 0)},
         {"ValueTextHeight", N(22)}, {"ValueTextWidth", N(210)}, {"ValueTextX", N(364)}, {"ValueTextY", N(4)}, {"ValueTexture", T("UI/Button_selector")},
         {"ValueTexturePositionX", N(306)}, {"ValueTexturePositionY", N(0)}});
}
inline void Label(Tree& t, const std::string& name, const std::string& id, const char* font, int x, int y, int width, int height = 29, const char* side = "left", int depth = -2) {
  t.Add("Buttons", name, "AkUITextEntity", {{"Font", T(font)}, {"Height", N(height)}, {"Horizontal Alignment", T(side)}, {"Single Line", Value::Bool(true)}, {"No Clip", Value::Bool(true)}, {"Screen Scale", Scale()},
                                            {"String ID", T(id)}, {"UI Draw / Depth", N(depth)}, {"Vertical Alignment", T("center")}, {"Width", N(width)}, {"X", N(x)}, {"Y", N(y)}});
}
// One line over the footer, for all the options that wait.
inline void Waiting(Tree& t) { Label(t, "Waiting", "Rwt_waiting", "RwWait", 490, 598, 700); }
inline void Picture(Tree& t, const std::string& group, const std::string& name, const std::string& texture, float x, float y, float w, float h, int depth, bool shown = true) {
  t.Add(group, name, "AkUIImageEntity", {{"DstX", N(int(x))}, {"DstY", N(int(y))}, {"DstWidth", N(int(w))}, {"DstHeight", N(int(h))}, {"Screen Scale", Scale()}, {"Texture Asset", T(texture)},
                                         {"UI Draw / Depth", N(depth)}, {"Visible", Value::Bool(shown)}});
}
// A piece of the list that is no option: a heading, the thumb of the bar, the arrows. It is a row too, so that it moves as they do.
inline void Piece(Tree& t, const std::string& id, const std::string& heading, const std::string& texture, const char* font, int x, int y, int width) {
  const auto clear = art::Clear();
  t.Add("Buttons", id, "AkUIUnitsSettingEntity",
        {{"Heading String ID", T(heading)}, {"HeadingFont", T(font)}, {"HeadingSelectedTexture", T(texture.empty() ? clear : texture)}, {"HeadingTextHeight", N(34)}, {"HeadingTextWidth", N(width)},
         {"HeadingUnselectedTexture", T(texture.empty() ? clear : texture)}, {"LeftArrowTexture", T(clear)}, {"Position X", N(x)}, {"Position Y", N(y)}, {"RightArrowTexture", T(clear)},
         {"Screen Scale", Scale()}, {"ValueFont", T("ComboBoxValue")}, {"ValueTextHeight", N(22)}, {"ValueTextWidth", N(10)}, {"ValueTexture", T(clear)}});
}
inline constexpr int kThumb = 64, kBarX = 1088, kNoteUp = 7;  // a note stays closer to the row it explains
inline void Goes(Tree& t, const std::string& screen);
inline Tree SectionScreen(const options::Section& s) {
  const bool keys = s.id == "Keys", sound = s.id == "Audio";
  auto t = Blank("Rw" + s.id, "Rwn_" + s.id, keys ? "Rwn_Controls" : s.id == "Achieve" ? "Rwt_trophies" : s.id.starts_with("Effects") ? "Rwn_Video" : "Rwt_title", {{"Common_Back", "ButtonCancel"}, {keys ? "Rwt_change" : "Rwt_defaults", keys ? "ButtonAccept" : "Button_Y"}}, false);
  std::vector<std::string> chain;
  const int left = 442;
  auto& list = Lists()[s.id];
  list = {};
  const auto line = [&](const std::string& key) { list.lines[key] = list.count; return Scroll::kTop + list.count++ * Scroll::kStep; };
  const auto volumes = [&] {  // the rows of the game, with its own settings
    for (const auto& [id, heading, type] : {std::tuple{"SfxVolumeSetting", "Settings_011", "AkUISfxVolumeSettingEntity"}, {"MusicVolumeSetting", "Settings_012", "AkUIMusicVolumeSettingEntity"},
                                            {"SubtitlesSetting", "Settings_017", "AkUISubtitlesSettingEntity"}, {"UnitsSetting", "Settings_013", "AkUIUnitsSettingEntity"}}) {
      Row(t, id, heading, left, line(heading), type);
      chain.push_back(std::string("Buttons/") + id);
    }
  };
  const std::string* group = nullptr;
  bool opens = false;
  for (size_t i = 0; i < s.options.size(); ++i) {
    const auto& o = s.options[i];
    if (!o.group.empty() && (!group || *group != o.group)) {
      const auto key = "Rwl_" + s.id + "." + std::to_string(i);
      Piece(t, "Group" + std::to_string(i), key, art::Heading(), "CreditsSubHeader", left - 200, line(key), 464);  // it ends where the names of the rows do
    }
    group = &o.group;
    Row(t, o.id, "Rwo_" + o.id, left, line("Rwo_" + o.id));
    chain.push_back("Buttons/" + o.id);
    if (!o.note.empty()) Piece(t, "Note" + o.id, "Rwy_" + o.id, "", "RwNote", left, line("Rwy_" + o.id) - kNoteUp, 584);
    if (!o.screen.empty()) { if (o.player <= 0) Goes(t, o.screen); opens = true; }  // the players share one
  }
  if (sound) {
    volumes();
    t.Add("Actions", "Again", "AkReloadScreenUIAction");  // in another language
    t.Add("Events", "Again", "AkUIEventEntity", {{"Event", T("RwAgain")}});
    t.Connect("Events/Again", "Trigger", "Actions/Again", "Trigger");
  }
  if (opens) {
    Command(t, "Open", "open");
    t.Add("Events", "OnA", "AkUIEventEntity", {{"Event", T("PadA")}});
    t.Connect("Events/OnA", "Trigger", "Actions/Open", "Trigger");
  }
  if (list.Last()) {  // longer than the screen: a bar beside it, arrows at its ends and how many options are still below
    const int height = Scroll::kSeen * Scroll::kStep - 8;
    Picture(t, "Buttons", "Bar", art::Track(8, float(height)), kBarX, Scroll::kTop, 8, height, 15);
    for (const char* k : {"t", "u", "d"}) Piece(t, std::string("Bar") + k, "Rwz_" + s.id + "." + k, *k == 't' ? art::Thumb(kThumb) : art::Arrow(*k == 'u'), "RwWait", *k == 't' ? kBarX : kBarX - 12, Scroll::kAway, 10);
    Label(t, "More", "Rwz_" + s.id + ".m", "RwWait", left + 34, Scroll::kTop + Scroll::kSeen * Scroll::kStep - 4, 560);
  }
  Waiting(t);
  Chain(t, chain);
  Command(t, "Back", "back");
  t.Connect("Events/Back", "Trigger", "Actions/Back", "Trigger");
  // A change is said the way the game says its own, with its "saving" box: that one keeps the save, where the volumes are,
  // and it waits while a race is on.
  t.Add("Events", "Pop", "AkUIEventEntity", {{"Event", T("RwPop")}});
  t.Add("Events", "Save", "AkUIEventEntity", {{"Event", T("RwSave")}});
  t.Add("Actions", "SaveGame", "AkSaveGameStoreEntity");
  t.Add("Events", "Paused", "AkGetSettingsEntity");
  t.Add("Events", "IfPaused", "AkIfEntity");
  t.Connect("Events/Paused", "GetPauseMenuActive", "Events/IfPaused", "Operand");
  t.Connect("Events/Save", "Trigger", "Events/IfPaused", "Trigger");
  t.Connect("Events/IfPaused", "True", "Actions/PopScreen", "Trigger");
  t.Connect("Events/IfPaused", "False", "Actions/SaveGame", "Trigger");
  t.Connect("Actions/SaveGame", "Proceed", "Actions/PopScreen", "Trigger");
  t.Connect("Events/Pop", "Trigger", "Actions/PopScreen", "Trigger");
  if (keys) {
    Command(t, "Capture", "capture");
    t.Add("Events", "OnA", "AkUIEventEntity", {{"Event", T("PadA")}});
    t.Connect("Events/OnA", "Trigger", "Actions/Capture", "Trigger");
  }
  Command(t, "Defaults", "defaults:" + s.id);
  t.Add("Events", "OnY", "AkUIEventEntity", {{"Event", T("PadY")}});
  t.Connect("Events/OnY", "Trigger", "Actions/Defaults", "Trigger");
  if (sound) {
    t.Add("Actions", "GameDefaults", "AkSetDefaultSettingsEntity");
    t.Connect("Events/OnY", "Trigger", "Actions/GameDefaults", "Trigger");
    t.Add("Actions", "Reload", "AkReloadScreenUIAction");
    t.Connect("Events/OnY", "Trigger", "Actions/Reload", "Trigger");
  }
  return t;
}

// The achievements, those still to do and those done, all in sight: two columns, a title and what it asks in each.
struct Trophies { std::vector<trophies::Item> items; std::filesystem::path xex, user_data; };
inline Trophies& Achievements() { static Trophies t; return t; }
inline std::string Words(const std::string& id);
inline void Go(Tree& t, const std::string& button, const char* action, const char* screen);
inline int Letters(const std::string& text) {
  return int(std::count_if(text.begin(), text.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}
inline void Line(Tree& t, const std::string& group, const std::string& name, const std::string& id, const char* font, int x, int y, int w, int h, const char* side = "left", bool wrap = false) {
  t.Add(group, name, "AkUITextEntity", {{"Font", T(font)}, {"Height", N(h)}, {"Horizontal Alignment", T(side)}, {"No Clip", Value::Bool(true)}, {"Single Line", Value::Bool(!wrap)}, {"Wordbreak", Value::Bool(wrap)}, {"Screen Scale", Scale()},
                                        {"String ID", T(id)}, {"UI Draw / Depth", N(-6)}, {"Vertical Alignment", T(wrap ? "top" : "center")}, {"Width", N(w)}, {"X", N(x)}, {"Y", N(y)}});
}
// The picture of an achievement, kept by the game in its own executable; without colour while it is not done.
inline std::string TrophyPicture(const trophies::Item& item) {
  const auto name = "Rw/A/" + std::to_string(item.id) + (item.unlocked ? "y" : "n");
  if (!assets::Find(name))
    assets::Add(name, {"UI/StatsTickOn", [png = item.picture, done = item.unlocked] {
      int w = 0, h = 0;
      const auto rgba = rex::ui::DecodeImageRGBA(png.data(), png.size(), w, h);
      texture::Image image(64, 64, {40, 60, 80, 255});
      if (w > 0 && h > 0 && rgba.size() >= size_t(w) * h * 4)
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) {
          const auto* p = reinterpret_cast<const uint8_t*>(rgba.data()) + (size_t(y * h / 64) * w + x * w / 64) * 4;
          const uint8_t grey = uint8_t((p[0] * 3 + p[1] * 6 + p[2]) / 10 * 3 / 5 + 30);
          image.At(x, y) = done ? texture::Rgba{p[0], p[1], p[2], p[3]} : texture::Rgba{grey, grey, uint8_t(std::min(255, grey + 10)), p[3]};
        }
      return texture::WritePlain(image);
    }});
  return name;
}
// The list of the console: a picture, the name, what to do, the points. Those done come first.
inline Tree TrophyScreen() {
  auto& a = Achievements();
  a.items = trophies::Load(a.xex, a.user_data, std::atoi(ht::GameText()("0", "1", "2")), std::max(1, std::atoi(rex::cvar::GetFlagByName("user_language").c_str())));
  auto t = Blank("RwTrophies", "Rwt_trophies", "Rwt_none", {{"Common_Back", "ButtonCancel"}, {"Common_Accept", "ButtonAccept"}}, true);
  // Beside the bar, always with the focus: the options of the achievements.
  t.Add("Buttons", "Options", "#UIButton", {{"String ID", T("Rwn_Achieve")}, {"X", N(916)}, {"Y", N(175)}});
  t.Add("Actions", "InfoOptions", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwi_Achieve")}});
  t.Connect("Buttons/Options", "OnFocus", "Actions/InfoOptions", "Trigger");
  Go(t, "Buttons/Options", "GoToRwAchieve", "RwAchieve");
  Chain(t, {"Buttons/Options"});
  t.Add("", "List", "AkUIContainerEntity");
  std::vector<size_t> order;
  int points = 0, all = 0;
  for (const bool done : {true, false})
    for (size_t i = 0; i < a.items.size(); ++i) if (a.items[i].unlocked == done) order.push_back(i);
  for (const auto& item : a.items) { all += int(item.score); if (item.unlocked) points += int(item.score); }
  const int columns = order.size() > 12 ? 3 : 2, rows = std::max(1, (int(order.size()) + columns - 1) / columns), gap = 12, left = 64, room = 1152;
  const int width = (room - gap * (columns - 1)) / columns, step = std::min(67, 404 / rows), height = step - 5, icon = height - 10, top = 214;
  Picture(t, "List", "Bar", art::Bar(252, 24, points, all), left + room - 568, 179, 252, 24, -4);
  for (size_t n = 0; n < order.size(); ++n) {
    const auto& item = a.items[order[n]];
    const auto k = std::to_string(n), i = std::to_string(order[n]);
    // What stands at the right of the second line (the prize, or the day it was done) takes its place from what to do.
    const auto prize = prizes::Of(item.id);
    const int side = columns > 2 ? 0 : item.unlocked ? 98 : mode::Reworked() ? Letters(prizes::Words(prize.credits, prize.points, 0, true)) * 9 : 0;
    const int x = left + int(n) % columns * (width + gap), y = top + int(n) / columns * step, words = x + height + 34;
    Picture(t, "List", "Card" + k, art::Card(float(width), float(height), item.unlocked), x, y, width, height, -4);
    Picture(t, "List", "Icon" + k, item.secret && !item.unlocked ? "UI/Lock" : TrophyPicture(item), x + 7, y + 5, icon, icon, -5);
    Line(t, "List", "Name" + k, "Rwa_" + i, item.unlocked ? "RwCardOn" : "RwCardOff", words, y + 3, width - height - 150, 22);
    Line(t, "List", "What" + k, "Rwd_" + i, item.unlocked ? "RwCardOnText" : "RwCardOffText", words, y + 23, width - height - 34 - (side ? side + 44 : 32), height - 24, "left", true);
    Line(t, "List", "Points" + k, "Rwe_" + i, item.unlocked ? "RwScoreOn" : "RwScoreOff", x + width - 116, y + 3, 84, 24, "right");
    if (item.unlocked && columns < 3) Line(t, "List", "Date" + k, "Rwf_" + i, "RwCardOnText", x + width - 136, y + 28, 98, 22, "right");
    else if (side) Line(t, "List", "Prize" + k, "Rwr_" + i, "RwPrize", x + width - 34 - side, y + 28, side, 22, "right");
  }
  return t;
}

inline Tree GarageScreen();
inline Tree UpgradeScreen();
inline Tree StatsScreen();
inline Tree BoatHub();
inline Tree PaintScreen();
inline Tree StickersScreen();
inline Tree MineScreen();
inline Tree StickerScreen();
inline Tree PlaceScreen();
inline Tree ViewScreen();
inline Tree PhotoScreen();
inline Tree NameScreen();
inline Tree PlayerScreen();
inline std::optional<Tree> ModScreen(std::string_view name);
inline void BoatScreen(Tree& t);
inline std::optional<Tree> Screen(std::string_view name) {
  if (name == "RwGarage") return GarageScreen();
  if (name == "RwUpgrades") return UpgradeScreen();
  if (name == "RwStats") return StatsScreen();
  if (name == "RwBoat") return BoatHub();
  if (name == "RwPaint") return PaintScreen();
  if (name == "RwMine") return MineScreen();
  if (name == "RwStickers") return StickersScreen();
  if (name == "RwSticker") return StickerScreen();
  if (name == "RwPlace") return PlaceScreen();
  if (name == "RwView") return ViewScreen();
  if (name == "RwPhoto") return PhotoScreen();
  if (name == "RwName") return NameScreen();
  if (name == "RwPlayer") return PlayerScreen();
  if (name == "RwMenu") return Hub();
  if (auto mods = ModScreen(name)) return mods;
  if (name == "RwTrophies") return TrophyScreen();
  if (!name.starts_with("Rw")) return {};
  if (const auto* s = Menu().FindSection(name.substr(2))) return SectionScreen(*s);
  return {};
}
inline std::vector<uint8_t> File(Tree& tree) {
  auto top = Value::Map(), project = Value::Map();
  project.Set("RootEntity", std::move(tree.root));
  top.Set("AkProject", std::move(project));
  return akjb::Write(top);
}

// ---- the game's own screens --------------------------------------------------------------------------------------
inline void Adopt(Value& tree, const char* name, const std::function<void(Tree&)>& change) {
  auto* root = tree.At({"AkProject", "RootEntity"});
  if (!root) return;
  Tree t{std::move(*root), name};
  change(t);
  *root = std::move(t.root);
}
inline void Unhook(Tree& t, const std::string& button) {
  for (const char* plug : {"NavUp", "NavDown", "SetFocus"}) t.Cut(button, plug);
}
inline void Relink(Tree& t, const std::vector<std::string>& order, const std::vector<int>& ys, const char* enter) {
  for (const auto& b : order) Unhook(t, "Buttons/" + b);
  for (size_t i = 0; i < order.size(); ++i) {
    const auto at = "Buttons/" + order[i], next = "Buttons/" + order[(i + 1) % order.size()];
    t.Set(at, "Y", N(ys[i]));
    t.Connect(at, "NavDown", next, "SetFocus");
    t.Connect(next, "NavUp", at, "SetFocus");
  }
  t.Connect(enter, "Trigger", "Buttons/" + order[0], "SetFocus");
}
// The same distance between every row of a menu: the game's own lists have wider and narrower gaps.
inline void Even(Tree& t) {
  auto* buttons = t.At("Buttons");
  auto* list = buttons ? t.Children(*buttons) : nullptr;
  if (!list) return;
  std::map<float, std::vector<Value*>> rows;  // two buttons of which only one shows share a row
  for (auto& b : list->list) {
    auto* p = b.At({"data", "Properties"});
    auto* y = p ? p->Find("Y") : nullptr;
    if (!y) continue;
    float at = 0;
    if (y->kind == Value::kInt) at = float(int32_t(y->bits));
    else if (y->kind == Value::kFloat) std::memcpy(&at, &y->bits, 4);
    else continue;
    rows[at].push_back(p);
  }
  if (rows.size() < 3) return;
  const float first = rows.begin()->first, step = (rows.rbegin()->first - first) / float(rows.size() - 1);
  std::string was;
  int i = 0;
  for (auto& [at, own] : rows) {
    was += " " + std::to_string(int(at));
    for (auto* p : own) p->Set("Y", N(int(std::lround(first + step * float(i)))));
    ++i;
  }
  REXLOG_INFO("[ht-menu] {} rows evened, every {}:{}", t.name, step, was);
}
inline void Go(Tree& t, const std::string& button, const char* action, const char* screen) {
  t.Cut(button, "Pressed");
  t.Add("Actions", action, "AkPushScreenUIAction", {{"Screen", T(std::string("Screens/") + screen)}});
  t.Connect(button, "Pressed", std::string("Actions/") + action, "Trigger");
}
// Nothing of Xbox LIVE is left: Multiplayer opens the split screen, the only one of its options that works without it.
inline void LocalOnly(Tree& t) {
  Go(t, "Buttons/MultiPlayerButton", "GoToRwSplit", "StagingSplitScreen");
  t.Add("Actions", "RwMatch", "AkSetMatchTypeUIAction", {{"Match Type", T("Player")}});  // as the screen left out did
  t.Add("Actions", "RwRace", "AkSetGameModeUIAction", {{"Game Mode", T("Race")}});
  t.Connect("Buttons/MultiPlayerButton", "Pressed", "Actions/RwMatch", "Trigger");
  t.Connect("Buttons/MultiPlayerButton", "Pressed", "Actions/RwRace", "Trigger");
  t.Set("SetInfoString MP", "Info String ID", T("Rwt_split_i"));
}
// A series of the split screen that is ended goes back to the game's Multiplayer screen, whose list is of online matches.
// That screen is where the players join instead, as in StagingSplitScreen, piece by piece; back from it is the main menu.
inline void LocalStart(Tree& t) {
  std::vector<std::string> gone = {"Buttons", "MPTrial1", "SetInfoString Create", "SetInfoString Custom", "SetInfoString Loc", "SetInfoString Party", "SetInfoString Quick"};
  for (const char* n : {"CheckTrialTimer1", "CheckTrialTimer2", "CheckTrialTimer3", "GoToSell", "GoToStagingCreateMatch", "GoToStagingCustomMatch",
                        "GoToStagingQuickMatch", "GoToStagingSplitScreen", "MessageBox1", "MessageBox2", "ShowPartyUI1"})
    gone.push_back(std::string("Actions/") + n);
  for (const char* n : {"QuickMatchButton", "CustomMatchButton", "CreateMatchButton", "SplitScreenButton", "CommunitySessions"})
    t.Remove(std::string("Buttons/") + n);  // each with what is tied to it, before the group
  for (const auto& n : gone) t.Remove(n);
  if (auto* header = t.At("ScreenHeader")) {
    if (auto* text = header->At({"data", "ChildEntities", "Text", "Properties"})) text->Set("String ID", T("Staging_000"));
    if (auto* sub = header->At({"data", "ChildEntities", "TextSubhead", "Properties"})) { sub->Set("Visible", Value::Bool(true)); sub->Set("String ID", T("MultiPlayer_000")); }
  }
  const auto point = [](int x, int y, float z) { auto v = Value::Map(); v.Set("X", N(x)); v.Set("Y", N(y)); v.Set("Z", Value::Float(z)); return v; };
  t.Set("Actions/SetFrontEndCamera1", "Eye Position", point(-13, 25, 3.5f));
  t.Set("Actions/SetFrontEndCamera1", "Target Position", point(-1, 40, 2));
  t.Add("Actions", "RwInfo", "AkSetInfoStringUIAction", {{"Info String ID", T("Staging_002")}});
  t.Connect("Events/OnEvent ScreenEnter", "Trigger", "Actions/RwInfo", "Trigger");
  t.Connect("Events/OnEvent ScreenEnter", "Trigger", "Actions/SetGameModeRace", "Trigger");
  t.Connect("Events/OnPadB", "Trigger", "Actions/ClearStaging1", "Trigger");
  t.Add("", "Staging", "AkStagingEntity", {{"JoinFont", T("TableName")}, {"JoinTextX", N(180)}, {"NameFont", T("TableName")}, {"Position X", N(790)}, {"Position Y", N(224)},
                                           {"Screen Scale", Scale()}, {"Spacing", N(24)}, {"UI Draw / Depth", N(-1)}});
  t.Add("", "Elements", "AkUIContainerEntity");  // the list of the players takes its board and its heading from these two
  t.Add("Elements", "Image1", "AkUIImageEntity", {{"DstHeight", N(128)}, {"DstWidth", N(512)}, {"DstX", N(704)}, {"DstY", N(188)}, {"Screen Scale", Scale()},
                                                  {"Script / Enable", Value::Bool(false)}, {"Texture Asset", T("UI/Staging")}, {"UI Draw / Depth", N(1)}});
  t.Add("Elements", "Text1", "AkUITextEntity", {{"Font", T("TableHeading")}, {"Height", N(25)}, {"Screen Scale", Scale()}, {"Script / Enable", Value::Bool(false)},
                                                {"String ID", T("Staging_001")}, {"Vertical Alignment", T("center")}, {"Width", N(260)}, {"X", N(790)}, {"Y", N(189)}});
  t.Add("Events", "OnPadA", "AkUIEventEntity", {{"Event", T("PadA")}});
  t.Add("", "RwReady", "AkReadyForSplitScreenPlayEntity");
  t.Add("", "RwIf", "AkIfEntity");
  t.Add("", "RwAlone", "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Warning")}, {"String ID", T("SinglePlayer_192")}});
  t.Add("", "RwAll", "AkTriggerArrayEntity");
  t.Add("", "RwClear", "AkClearLocalSeriesDataUIAction");
  t.Add("", "RwLobby", "AkPushScreenUIAction", {{"Screen", T("Screens/LocalLobby")}});
  t.Add("", "RwTrack", "AkPushScreenUIAction", {{"Screen", T("Screens/TrackSelect")}});
  t.Connect("RwIf", "Operand", "RwReady", "Get");
  t.Connect("Events/OnPadA", "Trigger", "RwIf", "Trigger");
  t.Connect("RwIf", "False", "RwAlone", "Show");
  t.Connect("RwIf", "True", "RwAll", "Trigger");
  t.Connect("RwAll", "1", "RwClear", "Trigger");
  t.Connect("RwAll", "2", "RwLobby", "Trigger");
  t.Connect("RwAll", "3", "RwTrack", "Trigger");
}
// Original with LAN play: the game's list of matches is back, without the party of Xbox LIVE. A row of a match signs in before
// the game asks whether it is; the split screen and the main menu sign out.
inline void LanStart(Tree& t) {
  t.Remove("Buttons/CommunitySessions");
  t.Remove("Actions/ShowPartyUI1");
  t.Remove("SetInfoString Party");
  for (const auto& [button, command] : {std::pair{"QuickMatchButton", "lan_quick"}, {"CustomMatchButton", "lan_find"}, {"CreateMatchButton", "lan_host"}, {"SplitScreenButton", "lan_out"}}) {
    const auto at = std::string("Buttons/") + button;
    Command(t, command, command);
    t.Connect(at, "Pressed", std::string("Actions/") + command, "Trigger");
    if (auto* entity = t.At(at))
      if (auto* links = entity->At({"data", "Components", "AkScriptComponent", "Plugs", "Pressed", "Connections"}); links && links->list.size() > 1)
        std::rotate(links->list.begin(), links->list.end() - 1, links->list.end());  // ours first
  }
  t.Set("SetInfoString Quick", "Info String ID", T("Rwt_lan_quick"));
  t.Set("SetInfoString Custom", "Info String ID", T("Rwt_lan_find"));
  t.Set("SetInfoString Create", "Info String ID", T("Rwt_lan_host"));
  t.Set("SetInfoString Loc", "Info String ID", T("Rwt_split_i"));
  for (const auto& [id, text] : {std::pair{"RwAddress", "Rwt_lan_address"}, {"RwCode", "Rwt_lan_code"}, {"RwName", "Rwt_lan_name"}}) {
    const std::string button = std::string("Buttons/") + id, command = std::string("lan_") + id;
    t.Add("Buttons", id, "#UIButton", {{"String ID", T(text)}, {"X", N(756)}, {"Y", N(189)}});
    Command(t, command + "_i", command + "_i");
    t.Connect(button, "OnFocus", "Actions/" + command + "_i", "Trigger");
    Command(t, command, command);
    t.Connect(button, "Pressed", "Actions/" + command, "Trigger");
  }
  Goes(t, "RwPlayer");
  Goes(t, "StagingCustomMatch");  // after an address was typed
  Relink(t, {"QuickMatchButton", "CustomMatchButton", "RwAddress", "CreateMatchButton", "RwCode", "SplitScreenButton", "RwName"}, {189, 229, 269, 309, 349, 389, 429}, "Events/OnEvent ScreenEnter");
}
// The list of matches and the two lobbies: no Xbox LIVE in the small line, but the code of the lobby.
inline void LanScreen(Tree& t) {
  if (auto* sub = t.root.At({"data", "ChildEntities"}))
    for (auto& child : sub->list)
      if (auto* name = child.Find("name"); name && name->text == "ScreenHeader")
        if (auto* line = child.At({"data", "ChildEntities", "TextSubhead", "Properties"})) line->Set("String ID", T("Rwt_lan_sub"));
  if (t.name != "OnlineJoin") return;
  t.Add("", "Actions", "AkSceneEntity");
  t.Add("", "Events", "AkUIContainerEntity");
  Goes(t, "RwPlayer");  // to type the code
}
// The challenge of the day, under the last button of the main menu: to be read, not pressed.
// The game reads this menu once, so all it can show is here, hidden: the flag of each day and the words in some sizes. DayFrame picks.
inline constexpr float kDayText[] = {2.9f, 2.65f, 2.4f, 2.2f, 2.0f, 1.8f}, kDayTitle[] = {3.9f, 3.5f, 3.1f, 2.7f}, kDayPrize[] = {2.8f, 2.3f, 2.05f, 1.8f};
inline constexpr int kDayLeft = 782, kDayRight = 1080, kDayTextWide = 246;  // the words end with the buttons
inline std::vector<std::string>& DayParts() { static std::vector<std::string> names; return names; }
inline void DayCard(Tree& t) {
  constexpr int kX = 566, kY = 428, kWide = kDayRight - kDayLeft;
  const bool first = DayParts().empty();  // read again at each race, always with the same parts
  t.Add("", "RwDay", "AkUIContainerEntity");
  const auto part = [&](const std::string& name) { Shown(t, "RwDay", name); if (first) DayParts().push_back(name); };
  const auto line = [&](const std::string& name, const char* id, const std::string& font, int x, int y, int w, int h, const char* side, bool wrap = false) {
    Line(t, "RwDay", name, id, font.c_str(), x, y, w, h, side, wrap);
    t.Set("RwDay/" + name, "Visible", Value::Bool(false));
    part(name);
  };
  Picture(t, "RwDay", "DayWave", art::Wave(), kX, kY, 620, 110, 2, false); part("DayWave");
  for (int i = 0; i < challenges::kRound; ++i) { const auto name = "DayFlag" + std::to_string(i); Picture(t, "RwDay", name, art::Flag(i, challenges::kRound), kX + 104, kY + 2, 96, 96, 1, false); part(name); }
  for (size_t i = 0; i < std::size(kDayTitle); ++i) line("DayTitle" + std::to_string(i), "Rwj_title", "RwDayTitle" + std::to_string(i), kDayLeft, kY + 10, kWide, 28, "left");
  for (size_t i = 0; i < std::size(kDayText); ++i) line("DayText" + std::to_string(i), "Rwj_text", "RwDayText" + std::to_string(i), kDayLeft, kY + 42, kDayTextWide, 54, "left", true);
  for (size_t i = 0; i < std::size(kDayPrize); ++i) {  // one prize beside the title, or two, one under the other
    const auto n = std::to_string(i), font = "RwDayPrize" + n;
    line("DayPrize" + n, "Rwj_prize", font, kDayRight - 200, kY + 14, 200, 20, "right");
    line("DayFirst" + n, "Rwj_prize", font, kDayRight - 200, kY + 5, 200, 20, "right");
    line("DayMore" + n, "Rwj_more", font, kDayRight - 200, kY + 21, 200, 20, "right");
  }
}
inline std::string DayWords(std::string_view id);
inline constexpr int kWordPages = 3;
// Asked once to each save whose player 1 still has the factory name, old or new, after the words of the first time.
inline void AskName(Tree& t, const std::string& after) {
  t.Add("Actions", "RwAskName", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_newname")}, {"String ID", T("Rwm_newname")}, {"Type", T("YesNo")}});
  t.Add("Events", "RwAskName", "AkUIEventEntity", {{"Event", T("RwAskName")}});
  t.Connect("Events/RwAskName", "Trigger", "Actions/RwAskName", "Show");
  Command(t, "RwNameIt", "name_yes");
  t.Connect("Actions/RwAskName", "OnYes", "Actions/RwNameIt", "Trigger");
  Command(t, "RwNameNext", "name");
  t.Connect(after, "OnOk", "Actions/RwNameNext", "Trigger");
  Goes(t, "RwPlayer");
}
// The options take the place of the button of the store, which has nothing to sell here, and in the pause that of the boards of
// Xbox LIVE.
inline void OptionsButton(Tree& t) {
  t.Remove("Logic/SetString1");  // it renamed the button of the store
  t.Set("Buttons/DownloadContent", "String ID", T("Rwt_menu"));
  Go(t, "Buttons/DownloadContent", "GoToRwMenu", "RwMenu");
  t.Cut("Buttons/DownloadContent", "OnFocus");
  t.Set("SetInfoString DLC", "Info String ID", T("Rwt_menu_i"));
  t.Connect("Buttons/DownloadContent", "OnFocus", "SetInfoString DLC", "Trigger");
}
inline void PauseOptions(Tree& t) {
  t.Set("Buttons/Leaderboards", "String ID", T("Rwt_menu"));
  Go(t, "Buttons/Leaderboards", "GoToRwMenu", "RwMenu");
  t.Remove("Actions/GoToLeaderboards");
  t.Set("SetInfoString Leader", "Info String ID", T("Rwt_menu_i"));
}
inline void MainMenu(Tree& t) {
  t.Remove("Buttons/HelpOptionsButton");  // what it had is in Reworked
  t.Remove("Buttons/LeaderboardsButton");
  t.Remove("Actions/GoToLeaderboard");
  t.Remove("SetInfoString Leader");
  OptionsButton(t);
  t.Add("Buttons", "RwGarage", "#UIButton", {{"String ID", T("Rwt_garage")}, {"X", N(756)}, {"Y", N(269)}});
  t.Add("Actions", "RwGarageInfo", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwt_garage_i")}});
  t.Connect("Buttons/RwGarage", "OnFocus", "Actions/RwGarageInfo", "Trigger");
  Relink(t, {"SinglePlayerButton", "MultiPlayerButton", "RwGarage", "AchievementsButton", "DownloadContent", "QuitButton"},
         {189, 229, 269, 309, 349, 389}, "Events/OnEvent ScreenEnter");
  Go(t, "Buttons/RwGarage", "GoToRwGarage", "RwGarage");
  Go(t, "Buttons/AchievementsButton", "GoToRwTrophies", "RwTrophies");
  t.Set("SetInfoString Achieve", "Info String ID", T("Rwt_trophies_i"));
  t.Add("Actions", "RwDlc", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_dlc")}, {"String ID", T("Rwm_dlc")}});
  t.Add("Events", "RwDlc", "AkUIEventEntity", {{"Event", T("RwDlc")}});
  t.Connect("Events/RwDlc", "Trigger", "Actions/RwDlc", "Show");
  // What Reworked has, after the word about the DLC: its texts are in translations/reworked-*.txt (make_texts.py).
  Command(t, "RwNext", "word");
  t.Connect("Actions/RwDlc", "OnOk", "Actions/RwNext", "Trigger");
  t.Add("Events", "RwWord", "AkUIEventEntity", {{"Event", T("RwWord")}});
  for (int i = 1; i <= kWordPages; ++i) {
    const auto page = "RwWord" + std::to_string(i), n = std::to_string(i);
    t.Add("Actions", page, "AkMessageBoxEntity", {{"Heading String ID", T("Reworked_Word_" + n + "_Title")}, {"String ID", T("Reworked_Word_" + n)}});
    if (i == 1) t.Connect("Events/RwWord", "Trigger", "Actions/" + page, "Show");
    else t.Connect("Actions/RwWord" + std::to_string(i - 1), "OnOk", "Actions/" + page, "Show");
  }
  AskName(t, "Actions/RwWord" + std::to_string(kWordPages));
}
// In both modes: the menu tells this file that it is on screen, which may ask to confirm the screen mode.
inline void VideoTrial(Tree& t) {
  t.Add("Actions", "RwTrial", "AkMessageBoxEntity", {{"Heading String ID", T("Heading_Confirm")}, {"String ID", T("Rwm_trial")}, {"Type", T("YesNo")}});
  t.Add("Events", "RwTrial", "AkUIEventEntity", {{"Event", T("RwTrial")}});
  t.Connect("Events/RwTrial", "Trigger", "Actions/RwTrial", "Show");
  // Back from the options, and one of them waits for a restart.
  t.Add("Actions", "RwLater", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_needs")}, {"String ID", T("Rwm_pending")}, {"Type", T("YesNo")}});
  t.Add("Events", "RwLater", "AkUIEventEntity", {{"Event", T("RwLater")}});
  t.Connect("Events/RwLater", "Trigger", "Actions/RwLater", "Show");
  Command(t, "RwNow", "restart");
  t.Connect("Actions/RwLater", "OnYes", "Actions/RwNow", "Trigger");
  Command(t, "RwEnter", "main");
  t.Connect("Events/OnEvent ScreenEnter", "Trigger", "Actions/RwEnter", "Trigger");
  Command(t, "RwKeep", "keep");
  Command(t, "RwRevert", "revert");
  t.Connect("Actions/RwTrial", "OnYes", "Actions/RwKeep", "Trigger");
  t.Connect("Actions/RwTrial", "OnNo", "Actions/RwRevert", "Trigger");
}
// Original says once, on its menu, that Reworked is there to try.
inline void TryWord(Tree& t) {
  t.Add("Actions", "RwTry", "AkMessageBoxEntity", {{"Heading String ID", T("Reworked_Try_Title")}, {"String ID", T("Reworked_Try")}});
  t.Add("Events", "RwTry", "AkUIEventEntity", {{"Event", T("RwTry")}});
  t.Connect("Events/RwTry", "Trigger", "Actions/RwTry", "Show");
  AskName(t, "Actions/RwTry");
}
// Original: its button asked the console for its panel, which is not here, and nothing happened.
inline void OwnTrophies(Tree& t, const char* button) {
  Go(t, button, "GoToRwTrophies", "RwTrophies");
  t.Set("SetInfoString Achieve", "Info String ID", T("Rwt_trophies_i"));
}
// Original: the options in place of the store; what "Help & options" had is in them.
inline void OriginalMenu(Tree& t) {
  OptionsButton(t);
  OwnTrophies(t, "Buttons/AchievementsButton");
  TryWord(t);
  t.Remove("Buttons/HelpOptionsButton");
  t.Remove("Buttons/LeaderboardsButton");
  Relink(t, {"SinglePlayerButton", "MultiPlayerButton", "AchievementsButton", "DownloadContent", "QuitButton"}, {189, 229, 269, 309, 349}, "Events/OnEvent ScreenEnter");
}
inline void OriginalPause(Tree& t) {
  PauseOptions(t);
  OwnTrophies(t, "Buttons/Achievements");
  t.Remove("Buttons/HelpOptions");
  Relink(t, {"ResumeButton", "Restart", "Leaderboards", "Achievements", "QuitButton"}, {189, 229, 269, 309, 349}, "Events/OnEvent PauseMenuEnter");
}
inline void PauseMenu(Tree& t) {
  PauseOptions(t);
  Go(t, "Buttons/Achievements", "GoToRwTrophies", "RwTrophies");
  t.Set("SetInfoString Achieve", "Info String ID", T("Rwt_trophies_i"));
  t.Add("Buttons", "RwPhoto", "#UIButton", {{"String ID", T("Rwh_t")}, {"X", N(756)}, {"Y", N(389)}});
  t.Add("Actions", "RwPhotoInfo", "AkSetInfoStringUIAction", {{"Info String ID", T("Rwh_t_i")}});
  t.Connect("Buttons/RwPhoto", "OnFocus", "Actions/RwPhotoInfo", "Trigger");
  Go(t, "Buttons/RwPhoto", "GoToRwPhoto", "RwPhoto");
  t.Remove("Buttons/HelpOptions");
  Relink(t, {"ResumeButton", "Restart", "Leaderboards", "Achievements", "RwPhoto", "QuitButton"}, {189, 229, 269, 309, 349, 389}, "Events/OnEvent PauseMenuEnter");
}
// The two lists where tracks, championships and boats are picked: A on a locked one asks to buy it.
inline void ShopList(Tree& t) {
  Command(t, "RwAskBuy", "ask_buy");
  t.Connect("Logic/IfUnlocked", "False", "Actions/RwAskBuy", "Trigger");
  Asks(t, {"buy"});
  t.Connect("Actions/Ask_buy", "OnYes", "Logic/If lock", "Trigger");  // after the purchase: the lock goes away
  t.Add("Actions", "RwPoor", "AkMessageBoxEntity", {{"Heading String ID", T("Rwt_poor")}, {"String ID", T("Rwm_poor")}});
  t.Add("Events", "RwPoor", "AkUIEventEntity", {{"Event", T("RwPoor")}});
  t.Connect("Events/RwPoor", "Trigger", "Actions/RwPoor", "Show");
}
inline void Fonts(Value& tree) {  // the letters of our own pieces, beside those of the game
  auto* fonts = tree.Find("AkDBAsset");
  if (!fonts) return;
  struct Font { const char *name, *face; float size; int r, g, b; int a = 255; bool lean = false, edge = false; };
  std::vector<Font> all = {Font{"RwCardOn", "UIBold", 3.5f, 18, 62, 104}, {"RwCardOnText", "UI", 2.65f, 70, 78, 88}, {"RwCardOff", "UIBold", 3.5f, 255, 255, 255, 235}, {"RwCardOffText", "UI", 2.65f, 206, 226, 242, 235},
                        {"RwScoreOn", "Title", 4.2f, 196, 104, 0, 255, true}, {"RwScoreOff", "Title", 4.2f, 220, 232, 244, 200, true}, {"RwPrize", "UIBold", 2.9f, 255, 205, 20}, {"RwBig", "Title", 8.0f, 255, 205, 20, 255, true, true},
                        {"RwLabel", "UIBold", 3.1f, 255, 255, 255}, {"RwRow", "UIBold", 3.3f, 74, 82, 92}, {"RwRowValue", "UIBold", 3.5f, 18, 74, 128}, {"RwGain", "UIBold", 3.4f, 255, 205, 20}, {"RwWait", "UIBold", 3.3f, 255, 225, 90}, {"RwNote", "UIBold", 3.0f, 255, 255, 255},
                        {"RwKey", "UIBold", 4.0f, 255, 255, 255, 255, false, true}, {"RwKeyWide", "UIBold", 3.5f, 18, 74, 128}, {"RwTyped", "UIBold", 4.2f, 255, 205, 20}};
  std::list<std::string> names;
  const auto sizes = [&](const char* name, const auto& list, Font f) { for (size_t i = 0; i < std::size(list); ++i) { f.name = names.emplace_back(name + std::to_string(i)).c_str(); f.size = list[i]; all.push_back(f); } };
  sizes("RwDayTitle", kDayTitle, {"", "UIBold", 0, 255, 255, 255, 255, true});
  sizes("RwDayText", kDayText, {"", "UI", 0, 244, 249, 252});
  sizes("RwDayPrize", kDayPrize, {"", "UIBold", 0, 255, 214, 74, 255, true});
  for (const Font& f : all) {
    const auto colour = [](int r, int g, int b, int a) { auto c = Color(r, g, b); c.Set("A", N(a)); return c; };
    auto v = Value::Map();
    v.Set("Color", colour(f.r, f.g, f.b, f.a)); v.Set("FontAsset", T(f.face)); v.Set("Size", Value::Float(f.size)); v.Set("Stretch", Value::Float(f.lean ? 1.1f : 1.0f));
    if (f.lean) v.Set("Slant", Value::Float(0.3f)); else v.Set("Softness", Value::Float(1.5f));
    if (f.edge) { v.Set("OutlineColor", colour(20, 52, 88, 255)); v.Set("OutlineWeight", Value::Float(1.2f)); }
    fonts->Set(f.name, std::move(v));
  }
}
// REWORKED under the logo of the game, on the title and on the menus: a picture of its own over the game's, so that the
// logo keeps the one of the HD pack.
inline bool Logo(Value& v) {
  bool changed = false;
  if (v.kind == Value::kMap)  // a screen that hides the logo of its header (the results) hides this too
    if (auto* inner = v.Find("ChildEntities"); inner && inner->Find("Logo") && !inner->Find("RwLogo")) { auto same = *inner->Find("Logo");
      if (auto* p = same.Find("Properties"); p && p->Find("UI Draw / Depth")) p->Set("UI Draw / Depth", N(19));  // still in front of it
      inner->Set("RwLogo", std::move(same)); changed = true; }
  if (v.kind == Value::kList)
    for (size_t i = 0; i < v.list.size(); ++i) {
      auto* p = v.list[i].At({"data", "Properties"});
      const auto* picture = p ? p->Find("Texture Asset") : nullptr;
      if (!picture || (picture->text != "UI/HydroThunder_Logo" && picture->text != "UI/Menu_swooshes")) continue;
      const bool big = picture->text == "UI/HydroThunder_Logo";
      const auto number = [&](const char* key, float plain) {
        const auto* n = p->Find(key);
        float f = plain;
        if (n && n->kind == Value::kInt) f = float(int32_t(n->bits));
        if (n && n->kind == Value::kFloat) std::memcpy(&f, &n->bits, 4);
        return f;
      };
      const float side = 1024, tall = big ? 512.0f : 1024.0f, w = number("DstWidth", 0), h = number("DstHeight", 0), kx = w > 0 ? w / side : 1, ky = h > 0 ? h / tall : 1;
      const float cx = big ? 514 : 341, y = big ? 420 : 163, wide = big ? 440 : 150, high = big ? 78 : 27;
      auto one = v.list[i];
      auto* mine = one.At({"data", "Properties"});
      one.Set("name", T("RwLogo"));
      mine->Set("Texture Asset", T(art::Badge(wide, high, [] { return stickers::Words("REWORKED").value_or(texture::Image()); })));
      mine->Set("DstX", N(int(number("DstX", 0) + (cx - wide / 2) * kx))); mine->Set("DstY", N(int(number("DstY", 0) + y * ky)));
      mine->Set("DstWidth", N(int(wide * kx))); mine->Set("DstHeight", N(int(high * ky)));
      mine->Set("UI Draw / Depth", N(int(number("UI Draw / Depth", 0)) - 1));
      v.list.insert(v.list.begin() + long(i) + 1, std::move(one));
      changed = true;
      ++i;
    }
  for (auto& x : v.list) changed |= Logo(x);
  for (auto& e : v.map) changed |= Logo(e.second);
  return changed;
}
inline std::vector<uint8_t> Change(std::span<const uint8_t> data) {
  using reworked::Has;
  const bool logo = mode::Reworked() && (Has(data, "UI/HydroThunder_Logo") || Has(data, "UI/Menu_swooshes") || (Has(data, "#ScreenHeader") && Has(data, "Logo")));
  const bool fonts = Has(data, "ComboBoxValue") && Has(data, "HeaderSubTextYellow") && Has(data, "FontAsset");
  const bool tracks = Has(data, "AkGameConfigEntity") && Has(data, "Lock text"), boats = Has(data, "AkBoatConfigEntity") && Has(data, "Lock text");
  const bool main = Has(data, "SetMenuPresence1") && Has(data, "SinglePlayerButton");
  const bool pause = Has(data, "PauseMenuEnter") && Has(data, "RestartActionGame1");
  const bool shop = boats || (tracks && mode::Reworked());
  const bool pick = mode::Reworked() && Has(data, "BoatConfigTemplate") && Has(data, "ScreenFooter") && !Has(data, "BoatConfigMulti");
  const bool start = Has(data, "GoToStagingQuickMatch") && Has(data, "MultiPlayer/Buttons/");
  const char* match = nullptr;  // a screen of a LAN match
  if (lan::Available())
    for (const char* name : {"OnlineJoin", "OnlineLobbyHost", "OnlineLobbyPeer"}) if (Has(data, std::string(name) + "/")) match = name;
  if (!fonts && !logo && !main && !shop && !pick && !pause && !start && !match) return {};

  akjb::Reader reader(data);
  auto tree = reader.Read();
  if (!tree) return {};
  if (fonts) Fonts(*tree);
  const bool named = logo && Logo(*tree);  // never inside a log line: those do not run at the usual log level
  if (logo) REXLOG_INFO("[ht-menu] logo {}", named);
  if (main) Adopt(*tree, "Main", [](Tree& t) { if (mode::Reworked()) { MainMenu(t); DayCard(t); } else OriginalMenu(t); NewsDot(t, 0, "Buttons/DownloadContent", "Events/OnEvent ScreenEnter", mode::Reworked() ? 349 : 309); if (lan::Available()) t.Set("SetInfoString MP", "Info String ID", T("Rwt_lan_i")); else LocalOnly(t); Even(t); VideoTrial(t); });
  if (pause) Adopt(*tree, "PauseMenu", [](Tree& t) { if (mode::Reworked()) PauseMenu(t); else OriginalPause(t); Even(t); });
  if (start) Adopt(*tree, "MultiPlayer", lan::Available() ? LanStart : LocalStart);
  if (match) Adopt(*tree, match, LanScreen);
  if (pick)
    for (const char* name : {"BoatConfig", "BoatConfigSlalom", "BoatConfigTimeTrial", "BoatConfigChamp"})
      if (Has(data, std::string(name) + "/")) { Adopt(*tree, name, BoatScreen); break; }
  if (shop) Adopt(*tree, tracks ? "GameConfigElements" : "BoatConfigElements", ShopList);
  auto out = akjb::Write(*tree);
  out.insert(out.end(), data.begin() + reader.used(), data.end());
  REXLOG_INFO("[ht-menu] {} changed: {} -> {} bytes", shop ? (tracks ? "track list" : "boat list") : main ? "main menu" : pick ? "boat screen" : fonts ? "fonts" : start ? "multiplayer" : match ? match : "pause", data.size(), out.size());
  return out;
}

// ---- texts -------------------------------------------------------------------------------------------------------
inline std::string Info(const options::Option& o) {
  std::string text = o.help;
  if (const size_t now = size_t(Menu().Current(o)); o.key < 0 && now < o.choices.size() && !o.choices[now].cost.empty()) text += " " + o.choices[now].cost + ".";
  const std::string again = Tr("Vale na próxima vez que o jogo abrir.", "Applies the next time the game starts.", "Se aplica al volver a abrir el juego.");  // said by the launcher
  if (const auto at = text.find(again); at != std::string::npos) text.erase(at);
  if (o.next_start) text = (Menu().Waits(o) ? Tr("Escolhido: vale ao reiniciar o jogo. ", "Chosen: it applies when the game restarts. ", "Elegido: se aplica al reiniciar el juego. ")
                                              : Tr("Precisa reiniciar. ", "Needs a restart. ", "Requiere reiniciar. ")) + text;
  return text;
}
inline std::string& Refusal() { static std::string text; return text; }
inline std::string Credits(int64_t n) {  // 12.500 in Portuguese and Spanish, 12,500 in English
  auto text = std::to_string(n);
  for (int i = int(text.size()) - 3; i > 0; i -= 3) text.insert(size_t(i), Tr(".", ",", "."));
  return text;
}
inline std::string GarageWords(const std::string& id);
inline int PlayerTyping();
inline std::string LanTypingWords(const std::string& id);  // ht_lan_menu.h
inline std::string LanWords(const std::string& id);
inline std::string PhotoWords(const std::string& rest);
}  // namespace ht::menu_screens
namespace ht::mods_tab { inline std::string Words(std::string id); }
namespace ht::menu_screens {
inline std::string Words(const std::string& id) {
  const auto rest = id.size() > 4 ? id.substr(4) : std::string();
  const auto kind = id.substr(0, 4);
  if (kind == "Rwn_") { const auto* s = Menu().FindSection(rest); return s ? s->text : rest; }
  if (kind == "Rwl_") {
    const auto dot = rest.find('.');
    const auto* s = Menu().FindSection(rest.substr(0, dot));
    const size_t i = dot == std::string::npos ? 0 : size_t(std::atoi(rest.c_str() + dot + 1));
    return s && i < s->options.size() ? s->options[i].group : "";
  }
  if (kind == "Rwz_") {  // what the list still has below
    if (!rest.ends_with(".m")) return " ";
    const auto& list = Lists()[rest.substr(0, rest.size() - 2)];
    int below = 0;
    for (const auto& [key, line] : list.lines) below += line >= list.first + Scroll::kSeen && key.starts_with("Rwl_") + key.starts_with("Rwy_") == 0;
    return !below ? " " : below == 1 ? Tr("Mais 1 opção abaixo", "1 more option below", "1 opción más abajo") : Tr("Mais ", "", "") + std::to_string(below) + Tr(" opções abaixo", " more options below", " opciones más abajo");
  }
  if (kind == "Rwi_") { const auto* s = Menu().FindSection(rest); return s ? s->help : ""; }
  if (kind == "Rwy_") { const auto* o = Menu().Find(rest); return o ? o->note : ""; }
  if (kind == "Rwo_") { const auto* o = Menu().Find(rest); return o ? o->text : rest; }
  if (kind == "Rwf_") { const auto dot = rest.find('.'); const auto* o = Menu().Find(rest.substr(0, dot)); return o ? Info(*o) : ""; }
  if (kind == "Rwx_") return Refusal();
  if (kind == "Rwb_") return mods_tab::Words(rest);
  if (kind == "Rwj_") return DayWords(rest);
  if (kind == "Rwh_") return PhotoWords(rest);
  if (kind == "Rwq_") return mods::Words(rest, Tr("Original", "Original", "Original"));  // Body_Mod_x, Body_Mod_x_Info, Skin_Mod_xSkin01
  if (kind == "Rwg_") return GarageWords(id);
  if (kind == "Rwk_")  // a gift of the game that pays credits
    return Tr("Bônus de carreira!", "Career bonus!", "¡Bono de carrera!") + "\n+" + Credits(economy::GiftPaid()[rest]) + " " + Tr("CRÉDITOS", "CREDITS", "CRÉDITOS");
  if (kind == "Rwu_") {  // a locked item: Rwu_<key of the game>
    const auto* offer = economy::Asked(rest);
    if (!offer) return "";
    if (rest.ends_with("_Short")) return Credits(offer->price) + " \n" + Tr("CRÉDITOS", "CREDITS", "CRÉDITOS");
    const auto short_of = offer->price - wallet::Mine().Balance();
    return Tr("Preço: ", "Price: ", "Precio: ") + Credits(offer->price) + Tr(" créditos. ", " credits. ", " créditos. ") +
           (short_of > 0 ? Tr("Faltam ", "You need ", "Te faltan ") + Credits(short_of) + Tr(".", " more.", ".")
                         : Tr("Aperte ACEITAR para comprar.", "Press ACCEPT to buy it.", "Pulsa ACEPTAR para comprar."));
  }
  if (kind == "Rwc_") {
    const auto dot = rest.rfind('.');
    const auto* o = Menu().Find(rest.substr(0, dot));
    if (!o) return "";
    if (o->key >= 0) return Menu().KeyText(o->key);
    if (o->player >= 0) return Menu().NameOf(o->player);
    const size_t i = size_t(std::atoi(rest.c_str() + dot + 1));
    return i < o->choices.size() ? o->choices[i].text + (o->choices[i].unavailable.empty() ? "" : Tr(" (sem suporte)", " (unsupported)", " (sin soporte)")) : o->none.empty() ? options::Panel("Custom") : o->none;
  }
  if (kind == "Rwa_" || kind == "Rwd_" || kind == "Rwe_" || kind == "Rwf_" || kind == "Rwr_") {
    const auto& items = Achievements().items;
    const size_t i = size_t(std::atoi(rest.c_str()));
    if (i >= items.size()) return "";
    const auto& item = items[i];
    const bool hidden = item.secret && !item.unlocked;
    if (kind == "Rwa_") return hidden ? Tr("Conquista secreta", "Secret achievement", "Logro secreto") : item.title;
    if (kind == "Rwe_") return std::to_string(item.score) + " G";
    if (kind == "Rwr_") { const auto p = prizes::Of(item.id); return p.credits || p.points ? prizes::Words(p.credits, p.points, 0, true) : " "; }
    if (kind == "Rwf_") return trophies::Date(item.when, std::atoi(ht::GameText()("0", "1", "2")));
    return hidden ? Tr("Continue jogando para descobrir.", "Keep playing to find out.", "Sigue jugando para descubrirlo.") : item.unlocked ? item.unlocked_text : item.locked_text;
  }
  const bool reworked = mode::Reworked();
  if (id == "Rwt_split_i") return Tr("Corra com até 4 jogadores no mesmo aparelho, em tela dividida.", "Race with up to 4 players on this device, in split screen.", "Corre con hasta 4 jugadores en este dispositivo, a pantalla dividida.");
  if (id.starts_with("Rwt_lan_")) return LanWords(id.substr(8));
  if (id == "Rwt_garage") return Tr("Garagem", "Garage", "Garaje");
  if (id == "Rwt_garage_x") return Tr("GARAGEM", "GARAGE", "GARAJE");
  if (id == "Rwt_garage_sub") return Tr("Escolha um barco", "Pick a boat", "Elige una lancha");
  if (id == "Rwt_garage_i") return Tr("Veja seus barcos, troque a pintura e melhore cada um.", "See your boats, change their paint and upgrade each one.", "Mira tus lanchas, cambia la pintura y mejora cada una.");
  if (id == "Rwt_upgrades") return Tr("Melhorias", "Upgrades", "Mejoras");
  if (id == "Rwt_gain") return Tr("GANHO", "GAIN", "MEJORA");
  if (id == "Rwt_cost") return Tr("CUSTO", "COST", "COSTE");
  if (id == "Rwt_tell") return Tr("AVISO", "NOTICE", "AVISO");
  if (id == "Rwt_improve") return Tr("MELHORAR", "UPGRADE", "MEJORAR");
  if (id.starts_with("Rwt_player") && PlayerTyping() >= players::kCount) return LanTypingWords(id);
  if (id == "Rwt_player") return Tr("Nome do jogador ", "Name of player ", "Nombre del jugador ") + std::to_string(PlayerTyping() + 1);
  if (id == "Rwt_newname") return Tr("Seu nome", "Your name", "Tu nombre");
  if (id == "Rwm_newname") return Tr("Quer escolher o nome do jogador 1 agora? Você pode mudar depois em Reworked, Jogo e trapaças.", "Choose the name of player 1 now? You can change it later in Reworked, Game and cheats.", "¿Quieres elegir ahora el nombre del jugador 1? Puedes cambiarlo luego en Reworked, Juego y trucos.");
  if (id == "Rwt_player_i") return Tr("Até 15 letras. Vazio volta ao nome de fábrica.", "Up to 15 letters. Empty goes back to the factory name.", "Hasta 15 letras. Vacío vuelve al nombre de fábrica.");
  if (id == "Rwt_menu") return "Reworked";
  if (id == "Rwt_title") return "Reworked";
  if (id == "Rwt_sub") return Tr("Todas as opções", "All the options", "Todas las opciones");
  if (id == "Rwt_menu_i") return Tr("Vídeo, gráficos, som, controles, idioma, trapaças e ajuda.", "Video, graphics, sound, controls, language, cheats and help.", "Vídeo, gráficos, sonido, controles, idioma, trucos y ayuda.");
  if (id == "Rwt_pad") return Tr("Comandos do controle", "Controller commands", "Comandos del mando");
  if (id == "Rwt_change") return Tr("TROCAR A TECLA", "CHANGE THE KEY", "CAMBIAR LA TECLA");
  if (id == "Rwt_needs") return Tr("Precisa reiniciar", "Restart needed", "Hay que reiniciar");
  if (id == "Rwt_restart") return Tr("Reiniciar o jogo", "Restart the game", "Reiniciar el juego");
  if (id == "Rwt_waiting") {
    std::string names;
    for (const auto& name : Menu().Waiting()) names += (names.empty() ? "" : ", ") + name;
    return names.empty() ? " " : Tr("Aguardando reiniciar: ", "Waiting for a restart: ", "Esperando reinicio: ") + names;
  }
  if (id == "Rwt_restart_i") {
    std::string names;
    for (const auto& name : Menu().Waiting()) names += (names.empty() ? "" : ", ") + name;
    return names.empty() ? Tr("Nenhuma opção espera um reinício.", "No option is waiting for a restart.", "Ninguna opción espera un reinicio.")
                         : Tr("Esperando reiniciar: ", "Waiting for a restart: ", "Esperando reinicio: ") + names;
  }
  if (id == "Rwt_defaults") return Tr("PADRÕES", "DEFAULTS", "PREDETERMINADOS");
  if (id == "Rwt_failed") return Tr("Não foi possível salvar. Confira se a pasta de preferências permite gravar.", "Could not save. Check that the settings folder can be written to.", "No se pudo guardar. Comprueba que la carpeta de preferencias permite escribir.");
  if (id == "Rwt_reset") return Tr("Tudo desta tela voltou ao padrão.", "Everything on this screen is back to the default.", "Todo en esta pantalla volvió a lo predeterminado.");
  if (id == "Rwt_none") return " ";
  if (id == "Rwt_trophies") return options::Panel("Trophies");
  if (id == "Rwt_trophies_i") return Tr("Veja as conquistas que faltam e as que você já fez.", "See the achievements still to do and those you have done.", "Mira los logros que faltan y los que ya conseguiste.");
  if (id == "Rwt_dlc") return dlc::Installed(Achievements().user_data) ? Tr("DLC instalada", "DLC installed", "DLC instalada") : Tr("Falta a DLC", "DLC not installed", "Falta el DLC");
  if (id == "Rwm_dlc") return dlc::Installed(Achievements().user_data)
      ? Tr("O Tempest Pack está ativo. Ele acrescenta pistas, barcos, pinturas e conquistas novas ao jogo. Tudo já aparece nas corridas.",
           "The Tempest Pack is active. It adds new tracks, boats, skins and achievements to the game. Everything is already in the races.",
           "El Tempest Pack está activo. Añade pistas, lanchas, pinturas y logros nuevos al juego. Todo aparece ya en las carreras.")
      : Tr("Recomendamos instalar a DLC Tempest Pack: ela acrescenta pistas, barcos, pinturas e conquistas novas. Use o launcher, em Conteúdo adicional (DLC).",
           "We recommend installing the Tempest Pack DLC: it adds new tracks, boats, skins and achievements. Use the launcher, in Extra content (DLC).",
           "Recomendamos instalar el DLC Tempest Pack: añade pistas, lanchas, pinturas y logros nuevos. Usa el launcher, en Contenido adicional (DLC).");
  if (id == "Rwt_poor") return Tr("Créditos insuficientes", "Not enough credits", "Créditos insuficientes");
  if (id == "Rwm_poor" || id == "Rwm_buy") {
    const auto& offer = economy::Shop().picked;
    const auto balance = wallet::Mine().Balance();
    if (id == "Rwm_poor")
      return offer.name + "\n" + Tr("Preço: ", "Price: ", "Precio: ") + Credits(offer.price) + Tr(". Seu saldo: ", ". Your balance: ", ". Tu saldo: ") + Credits(balance) +
             Tr(". Faltam ", ". You need ", ". Te faltan ") + Credits(std::max<int64_t>(0, offer.price - balance)) +
             Tr(". Corra nas pistas que você já tem para ganhar mais.", " more. Race on the tracks you own to earn more.", ". Corre en las pistas que ya tienes para ganar más.");
    return Tr("Comprar ", "Buy ", "¿Comprar ") + offer.name + Tr(" por ", " for ", " por ") + Credits(offer.price) + Tr(" créditos?", " credits?", " créditos?") + "\n" +
           Tr("Saldo: ", "Balance: ", "Saldo: ") + Credits(balance) + Tr(". Depois da compra: ", ". After buying: ", ". Después: ") + Credits(balance - offer.price) + "." +
           (mode::Reworked() ? "" : "\n" + Tr("Os barcos e as pistas já abertos continuam abertos.", "The boats and tracks already open stay open.", "Las lanchas y pistas ya abiertas siguen abiertas."));
  }
  if (id == "Rwm_pending") {
    std::string names;
    const auto list = Menu().Waiting();
    for (size_t i = 0; i < list.size() && i < 4; ++i) names += (i ? ", " : "") + list[i];
    if (list.size() > 4) names += Tr(" e outras", " and others", " y otras");
    return names + "\n" + Tr("Reiniciar o jogo agora?", "Restart the game now?", "¿Reiniciar el juego ahora?") + "\n" +
           Tr("Se não, já está salvo e vale na próxima vez que você abrir.", "If not, it is already saved and applies the next time you open it.", "Si no, ya está guardado y se aplica la próxima vez que lo abras.");
  }
  if (id == "Rwm_restart") return Tr("O jogo fecha e abre de novo com as opções novas. A corrida em andamento é perdida. Reiniciar agora?", "The game closes and opens again with the new options. A race in progress is lost. Restart now?", "El juego se cierra y se abre de nuevo con las opciones nuevas. Se pierde la carrera en curso. ¿Reiniciar ahora?");
  if (id == "Rwm_trial" && !Menu().OnTrial()) return Tr("O modo de tela anterior voltou.", "The old screen mode is back.", "Volvió el modo de pantalla anterior.");
  if (id == "Rwm_trial") return Tr("Manter este modo de tela? Sem resposta, o anterior volta em ", "Keep this screen mode? Without an answer the old one returns in ", "¿Mantener este modo de pantalla? Sin respuesta, el anterior vuelve en ") + std::to_string(Menu().TrialSeconds()) + " s.";
  return id;
}
}  // namespace ht::menu_screens

#include "ht_garage.h"

// ---- the game's side ---------------------------------------------------------------------------------------------
HT_GUEST_CALL(sub_82125B80)
HT_GUEST_CALL(sub_82179030)
HT_GUEST_CALL(sub_8216BE20)
HT_GUEST_CALL(sub_8226C810)
HT_GUEST_CALL(sub_82274AA8)  // a list of tracks or boats reads its choices again
namespace ht::menu_screens {
inline uint32_t Plain(const PPCContext& ctx, uint8_t* base, const std::string& text) {  // a C string that stays
  static std::map<std::string, uint32_t> kept;
  auto& at = kept[text];
  if (!at) {
    at = sub_822F8BC0_call(ctx, base, uint32_t(text.size() + 1));
    for (size_t i = 0; i <= text.size(); ++i) REX_STORE_U8(at + uint32_t(i), uint8_t(text.c_str()[i]));
  }
  return at;
}
// A string of the game with the text of a key. The object stays; its text is replaced when it changes.
inline uint32_t Answer(const PPCContext& ctx, uint8_t* base, const std::string& id) {
  struct Kept { uint32_t object = 0, buffer = 0; std::string text; };
  static std::mutex lock;
  static std::map<std::string, Kept> kept;
  const auto words = Words(id);
  std::lock_guard guard(lock);
  auto& k = kept[id];
  if (k.object && k.text == words) return k.object;
  if (!k.object) k.object = sub_822F8BC0_call(ctx, base, 32);
  const uint32_t room = std::max<uint32_t>(uint32_t(words.size()), 16);
  const uint32_t buffer = sub_822F8BC0_call(ctx, base, room + 1);  // the old one may still be on its way to the screen
  for (size_t i = 0; i <= words.size(); ++i) REX_STORE_U8(buffer + uint32_t(i), uint8_t(words.c_str()[i]));
  REX_STORE_U32(k.object, buffer);
  REX_STORE_U32(k.object + 16, uint32_t(words.size()));
  REX_STORE_U32(k.object + 20, room);
  k.buffer = buffer;
  k.text = words;
  return k.object;
}
inline uint32_t Object(const PPCContext& ctx, uint8_t* base, const std::string& text) {
  static std::map<std::string, uint32_t> kept;
  auto& at = kept[text];
  if (!at) {
    at = sub_822F8BC0_call(ctx, base, 32);
    REX_STORE_U32(at, Plain(ctx, base, text));
    REX_STORE_U32(at + 16, uint32_t(text.size()));
    REX_STORE_U32(at + 20, uint32_t(std::max<size_t>(text.size(), 16)));
  }
  return at;
}
// A text of the game itself, in the language it is in.
inline uint32_t& TextTable() { static uint32_t table = 0; return table; }
inline std::string GameText(const PPCContext& local, uint8_t* base, const std::string& id);
inline std::string OfflineText(std::string text);
inline void FillShop(const PPCContext& local, uint8_t* base) {
  economy::Fill(local, base, [&](const std::string& id) { return id.starts_with("Body_Mod_") || id.starts_with("Skin_Mod_") ? mods::Words(id, "Skin " + id.substr(id.size() - 1)) : GameText(local, base, id); });
}
// The boat on the list: the last one chosen.
inline bool TakeBoat(const PPCContext& local, uint8_t* base) {
  auto& g = InGarage();
  g.boat = reworked::Shown();
  g.mod = g.boat.starts_with("Mod_");
  g.name = g.boat.starts_with("Mod_") ? mods::Words("Body_" + g.boat, "") : GameText(local, base, "BoatBody_" + paint::FileName(g.boat));
  std::replace(g.name.begin(), g.name.end(), '\n', ' ');
  g.plain = g.name;
  if (const auto own = paint::Mine().NameOf(g.boat); !own.empty()) g.name = own;
  FillShop(local, base);
  REXLOG_INFO("[ht-up] garage: {} ({})", g.boat, g.name);
  return !g.boat.empty() && !economy::Asked("Unlock_" + g.boat + "_Info");
}
inline uint32_t& Front() { static uint32_t screen = 0; return screen; }
inline uint32_t& MainFront() { static uint32_t screen = 0; return screen; }  // the main menu, under its boxes
// Parameters of the engine: up to 128 bytes of (type, data), then their size.
inline uint32_t Text4(const PPCContext& ctx, uint8_t* base, uint32_t at, const std::string& text) {
  REX_STORE_U32(at, 4);
  for (size_t i = 0; i <= text.size(); ++i) REX_STORE_U8(at + 4 + uint32_t(i), uint8_t(text.c_str()[i]));
  REX_STORE_U32(at + 128, uint32_t(text.size() + 5));
  return at;
}
inline void Emit(const PPCContext& ctx, uint8_t* base, const std::string& event) {
  if (!Front()) return;
  const uint32_t at = sub_822F8BC0_call(ctx, base, 144);
  sub_82179030_call(ctx, base, Front(), 0x820EBD90, Text4(ctx, base, at, event));
  sub_822C43A8_call(ctx, base, at);
}
inline void ShowInfo(const PPCContext& ctx, uint8_t* base, const std::string& id) {
  const uint32_t at = sub_822F8BC0_call(ctx, base, 144);
  sub_8216BE20_call(ctx, base, 0x820EA2BC, Text4(ctx, base, at, id));
  sub_822C43A8_call(ctx, base, at);
}
inline bool& OnSound() { static bool on = false; return on; }  // our sound screen was the last one made
inline std::string& Focused() { static std::string id; return id; }
// The footer keeps the width of a text it was given: a text that changed has to come under another key.
inline void ShowHelp(const PPCContext& ctx, uint8_t* base, const std::string& option) {
  static unsigned turn = 0;
  if (option.size() < 90) ShowInfo(ctx, base, "Rwf_" + option + "." + std::to_string(turn++ % 8));
}
// The word about the DLC is said once to each save: the mark is in the profile, and goes away with it. Until 2.1 it was in
// the settings, one for all; that one counts for the save in use now. False also when it cannot be kept: it would come back.
inline bool FirstDlcWord() {
  namespace fs = std::filesystem;
  const auto& profile = Achievements().user_data;
  if (profile.empty()) return false;
  const auto mark = profile / "aviso-dlc.txt";
  std::error_code ec;
  if (fs::exists(mark, ec)) return false;
  const auto old = Menu().host.settings.empty() ? fs::path() : Menu().host.settings / "aviso-dlc.txt";
  const bool told = !old.empty() && fs::exists(old, ec);
  { std::ofstream(mark) << "1\n"; }
  if (!fs::exists(mark, ec)) return false;
  if (told) fs::remove(old, ec);
  REXLOG_INFO("[ht-menu] word about the DLC: {}", told ? "said before" : "said now");
  return !told;
}
// So is the one about what Reworked brings together, right after it.
inline bool FirstWord(const char* file) {
  namespace fs = std::filesystem;
  const auto& profile = Achievements().user_data;
  if (profile.empty()) return false;
  const auto mark = profile / file;
  std::error_code ec;
  if (fs::exists(mark, ec)) return false;
  { std::ofstream(mark) << "1\n"; }
  if (!fs::exists(mark, ec)) return false;
  REXLOG_INFO("[ht-menu] word about Reworked: said now ({})", file);
  return true;
}
inline void Say(const PPCContext& ctx, uint8_t* base, const std::string& text) {
  static unsigned turn = 0;
  Refusal() = text;
  ShowInfo(ctx, base, "Rwx_" + std::to_string(turn++ % 8));
}
// A box with an answer that must not be missed; the line at the foot of the screen is for the small ones.
inline void Tell(const PPCContext& ctx, uint8_t* base, const std::string& text) { Refusal() = text; Emit(ctx, base, "RwTell"); }
inline void GarageRun(const PPCContext& ctx, uint8_t* base, const std::string& command);
inline void PhotoRun(const PPCContext& ctx, uint8_t* base, const std::string& command);
inline void PhotoFrame(const PPCContext& ctx, uint8_t* base);
inline void ModsRun(const PPCContext& ctx, uint8_t* base, const std::string& command);
inline void PlayerRun(const PPCContext& ctx, uint8_t* base, const std::string& command);
inline void PlayerFrame(const PPCContext& ctx, uint8_t* base);
inline void TypeFor(int player);
inline void LanRun(const PPCContext& ctx, uint8_t* base, const std::string& command);
inline void LanFrame(const PPCContext& ctx, uint8_t* base);
inline void ModsFrame(const PPCContext& ctx, uint8_t* base);
inline void NewsFrame(const PPCContext& ctx, uint8_t* base);
struct DotPlace { uint32_t screen = 0; int place = 0, shown = -1; };  // the strength on screen, 99 for none, -1: not known
inline DotPlace& Dots() { static DotPlace dots; return dots; }
inline void PassDot(int place);
inline bool ModsAim();
inline void Run(const PPCContext& ctx, uint8_t* base, const std::string& command) {
  if (command.starts_with("g:")) return GarageRun(ctx, base, command.substr(2));
  if (command.starts_with("p:")) return PhotoRun(ctx, base, command.substr(2));
  if (command.starts_with("m:")) return ModsRun(ctx, base, command.substr(2));
  if (command.starts_with("n:")) return PlayerRun(ctx, base, command.substr(2));
  auto& menu = Menu();
  REXLOG_INFO("[ht-menu] command {}", command);
  if (command == "back") {
    const bool touched = menu.TakeTouched() || OnSound();
    menu.SaveSoon();
    if (!menu.Apply()) { menu.Discard(); return Tell(ctx, base, Words("Rwt_failed")); }
    // The prizes may have been turned on: those of what is already done are paid now. None is ever paid twice.
    if (touched && mode::Reworked() && rex::cvar::GetFlagByName("ht_achievement_rewards") != "false")
      if (const auto paid = trophies::PayAll(Achievements().user_data); paid.credits || paid.points)
        notice::Say(Tr("Prêmios das conquistas", "Achievement prizes", "Premios de los logros"), prizes::Words(paid.credits, paid.points, std::atoi(ht::GameText()("0", "1", "2"))));
    if (touched && InRace()) notice::Say(Tr("Salvo", "Saved", "Guardado"), Tr("As opções foram guardadas.", "The options were saved.", "Las opciones se guardaron."));
    Emit(ctx, base, touched ? "RwSave" : "RwPop");
  } else if (command.starts_with("defaults:")) {
    if (const auto* s = menu.FindSection(command.substr(9))) menu.Defaults(*s);
    ShowInfo(ctx, base, "Rwt_reset");
  } else if (command == "capture") {
    if (const auto* o = menu.Find(Focused()); o && o->key >= 0) menu.Capture(o->key);
  }
  else if (command == "open") {
    if (const auto* o = menu.Find(Focused()); o && !o->screen.empty()) { if (o->player >= 0) TypeFor(o->player); Emit(ctx, base, "RwGo" + o->screen); }
  }
  else if (command == "ask_restart") Emit(ctx, base, "RwAsk_restart");
  else if (command == "garage") {
    if (TakeBoat(ctx, base)) Emit(ctx, base, "RwGoUp");
    else Say(ctx, base, Tr("Compre este barco para abrir a garagem dele.", "Buy this boat to open its garage.", "Compra esta lancha para abrir su garaje."));
  } else if (command.starts_with("up_info:")) {
    static unsigned turn = 0;
    ShowInfo(ctx, base, "Rwg_i" + command.substr(8) + "." + std::to_string(turn++ % 8));
  } else if (command.starts_with("up_ask:")) {
    auto& g = InGarage();
    g.screen = Front();  // the question will be the one in front
    g.row = std::clamp(command[7] - '0', 0, int(upgrades::kAttributes) - 1);
    g.from = upgrades::Bought(g.boat)[g.row];
    g.point = upgrades::PointsLeft() > 0;
    g.price = g.point ? 0 : upgrades::Cost(g.from + upgrades::kStep);
    if (g.from < upgrades::LimitsOf(g.boat)[g.row]) Emit(ctx, base, wallet::Mine().Balance() >= g.price ? "RwAsk_up" : "RwPoor");
  } else if (command == "up_buy") {
    auto& g = InGarage();
    const auto result = upgrades::Improve(g.boat, upgrades::Attribute(g.row), g.from, g.point);
    REXLOG_INFO("[ht-up] {} {} from {}: {}, balance {}", g.boat, upgrades::kIds[g.row], g.from, result == wallet::Bought::kYes ? "done" : "refused", wallet::Mine().Balance());
    if (result == wallet::Bought::kYes) {
      Front() = g.screen;
      Emit(ctx, base, "RwTick" + std::to_string(g.row) + std::to_string((g.from - upgrades::kFactory) / upgrades::kStep));
      Run(ctx, base, "up_info:" + std::to_string(g.row));
    } else if (result != wallet::Bought::kOwned) Tell(ctx, base, Words("Rwt_failed"));
  } else if (command == "up_use") {
    upgrades::SetStock(InGarage().boat, !upgrades::Stock(InGarage().boat));
    Run(ctx, base, "up_use_info");
  } else if (command == "up_use_info") {
    static unsigned turn = 0;
    ShowInfo(ctx, base, "Rwg_v." + std::to_string(turn++ % 8));
  }
  else if (command == "ask_buy") {
    if (ht::autopilot::Refuse()) return;
    if (!economy::Shop().picked.item.empty()) Emit(ctx, base, wallet::Mine().Balance() >= economy::Shop().picked.price ? "RwAsk_buy" : "RwPoor");
  } else if (command == "buy") {
    const auto offer = economy::Shop().picked;
    const auto result = wallet::Mine().Buy(offer.item, offer.price);
    REXLOG_INFO("[ht-wallet] buy {} for {}: {}, balance {}", offer.item, offer.price,
                result == wallet::Bought::kYes ? "done" : result == wallet::Bought::kOwned ? "already owned" : result == wallet::Bought::kPoor ? "not enough" : "not written", wallet::Mine().Balance());
    if (result == wallet::Bought::kYes) { economy::Shop().picked = {}; sub_82274AA8_call(ctx, base, reworked::List(), 1); }
    if (result == wallet::Bought::kFailed) Tell(ctx, base, Words("Rwt_failed"));
  }
  else if (command == "restart") { if (menu.host.restart) menu.host.restart(); }
  else if (command.starts_with("dots_")) Dots() = {Front(), command.back() - '0', -1};
  else if (command.starts_with("passed_")) PassDot(command.back() - '0');
  else if (command.starts_with("lan_")) LanRun(ctx, base, command.substr(4));
  else if (command == "main") {
    lan::Leave();
    reworked::NoLevel() = false;  // out of the garage
    if (menu.OnTrial()) { menu.StartTrial(); Emit(ctx, base, "RwTrial"); }
    else if (menu.AskRestart()) Emit(ctx, base, "RwLater");
    else {
      MainFront() = Front();
      if (mode::Reworked()) { if (FirstDlcWord()) Emit(ctx, base, "RwDlc"); else Run(ctx, base, "word"); }
      else if (FirstWord("aviso-conheca-reworked.txt")) Emit(ctx, base, "RwTry");
      else Run(ctx, base, "name");
    }
  }
  else if (command == "word") {
    if (!MainFront()) return;
    if (!FirstWord("aviso-reworked.txt")) return Run(ctx, base, "name");
    Front() = MainFront();  // the box about the DLC may still be the one in front
    Emit(ctx, base, "RwWord");
  }
  else if (command == "name") {
    if (!MainFront() || Menu().NameOf(0) != players::DefaultName(0) || !FirstWord("aviso-nome.txt")) return;
    Front() = MainFront();
    Emit(ctx, base, "RwAskName");
  }
  else if (command == "name_yes") { Front() = MainFront(); TypeFor(0); Emit(ctx, base, "RwGoRwPlayer"); }
  else if (command == "keep" || command == "revert") {
    if (command == "keep") menu.Confirm(); else menu.Revert();
    if (menu.AskRestart()) Emit(ctx, base, "RwLater");
  }
}
// The option of a row of ours, from its heading.
inline const options::Option* Mine(uint8_t* base, uint32_t row) {
  const uint32_t heading = row + 576, size = REX_LOAD_U32(heading + 16);
  if (size < 5 || size > 100) return nullptr;
  const auto id = reworked::Read(base, heading);
  return id.starts_with("Rwo_") ? Menu().Find(std::string_view(id).substr(4)) : nullptr;
}
// Puts a row or a piece of a list where the list is now: +132 is its "Position Y".
inline void Place(uint8_t* base, uint32_t row) {
  const uint32_t heading = row + 576, size = REX_LOAD_U32(heading + 16);
  if (size < 6 || size > 100 || Showing().empty()) return;
  auto& list = Lists()[Showing()];
  const auto key = reworked::Read(base, heading);
  const auto Put = [&](int y) { const float at = float(y); uint32_t bits; std::memcpy(&bits, &at, 4); REX_STORE_U32(row + 132, bits); };
  if (key.starts_with("Rwz_")) {
    if (!key.starts_with("Rwz_" + Showing() + ".")) return;
    const int height = Scroll::kSeen * Scroll::kStep - 8, end = Scroll::kTop + height;
    int y = Scroll::kAway;
    if (key.back() == 't' && list.Last()) y = Scroll::kTop + int(std::lround(float(height - kThumb) * std::clamp(list.now / float(list.Last()), 0.0f, 1.0f)));
    if (key.back() == 'u' && list.first > 0) y = Scroll::kTop - 26;
    if (key.back() == 'd' && list.first < list.Last()) y = end + 2;
    Put(y);
  } else if (const auto it = list.lines.find(key); it != list.lines.end()) Put(list.Y(it->second) - (key.starts_with("Rwy_") ? kNoteUp : 0));
}
inline const GarageRow* GarageRowOf(uint8_t* base, uint32_t row) {
  const uint32_t heading = row + 576, size = REX_LOAD_U32(heading + 16);
  if (size < 6 || size > 40) return nullptr;
  const auto id = reworked::Read(base, heading);
  return id.starts_with("Rwg_R") ? FindGarageRow(std::string_view(id).substr(5)) : nullptr;
}
inline void Select(uint8_t* base, uint32_t row, int index) {
  if (int(REX_LOAD_U32(row + 624)) == index) return;
  const float at = float(index);
  uint32_t bits;
  std::memcpy(&bits, &at, 4);
  REX_STORE_U32(row + 624, uint32_t(index));
  REX_STORE_U32(row + 632, bits);
}
}  // namespace ht::menu_screens

#include "ht_boat_paint.h"

// "Build this project": (object, tree, path of its file). The name of a screen is the one of its file, and the game
// gives the focus back by name: ours, which borrow a file, carry their own.
REX_EXTERN(rex_original_sub_8217A2C8);
REX_HOOK_RAW(sub_8217A2C8) {
  const PPCContext local = ctx;
  const auto name = ht::reworked::Text(local, base, local.r4.u32, {0x820CB748, 0x820CBB98});  // RootEntity, name
  if (const auto file = local.r5.u32 ? ht::reworked::Read(base, local.r5.u32) : std::string(); !file.empty()) {
    ht::autopilot::Opened(file);
    if (file.find("Projects/Games/") != file.npos) ht::fx::Hold(true), ht::can::Forget(base);  // an event of any kind
  }
  if (local.r5.u32 && ht::reworked::Read(base, local.r5.u32).ends_with("Screens/Background.akprj")) ht::fx::Hold(false), ht::can::Forget(base);  // the menus are back
  if (name.starts_with("Rw")) ctx.r5.u64 = ht::menu_screens::Object(local, base, "Data/Projects/Screens/" + name + ".akprj");
  rex_original_sub_8217A2C8(ctx, base);
}

// There is no Xbox LIVE to sign in to: the leaderboards open on the player's own times, without a warning before them.
// The text of a message is put in its arguments first, and the message is sent after.
inline thread_local bool g_live_warning = false;
REX_EXTERN(rex_original_sub_8216B830);
REX_HOOK_RAW(sub_8216B830) {
  if (ctx.r4.u32 == 4 && ctx.r5.u32 == 0x820EBC44) g_live_warning = true;  // Leaderboard_Disconnected
  rex_original_sub_8216B830(ctx, base);
}
REX_EXTERN(rex_original_sub_8216BE20);
REX_HOOK_RAW(sub_8216BE20) {
  if (std::exchange(g_live_warning, false)) return;
  rex_original_sub_8216BE20(ctx, base);
}

// "Is this asset in the pack?": (pack, type, name). Ours borrow the entry of a screen of the game.
REX_EXTERN(rex_original_sub_82129E08);
REX_HOOK_RAW(sub_82129E08) {
  const PPCContext local = ctx;
  if (local.r5.u32 && REX_LOAD_U32(local.r5.u32 + 16) > 4) {
    const auto name = ht::reworked::Read(base, local.r5.u32);
    if (name.starts_with("Screens/Rw")) ctx.r5.u64 = ht::menu_screens::Object(local, base, "Screens/HowToPlayBasics");
    else if (name.starts_with("Rw/")) if (const auto file = ht::assets::Find(name, ht::reworked::Read(base, local.r4.u32))) ctx.r5.u64 = ht::menu_screens::Object(local, base, file->like);
  }
  rex_original_sub_82129E08(ctx, base);
}

// "Give me this file of the pack": (pack, kind, name, extension, out, out, bytes). 1 when it was read.
namespace ht::language { inline thread_local int adding = 0; }  // the letters being read get: 1 those of Russian, Polish and Turkish, then those of the menus of the port in 2 simplified Chinese, 3 Japanese, 4 Korean, 5 traditional Chinese
REX_EXTERN(rex_original_sub_82163118);
REX_HOOK_RAW(sub_82163118) {
  const PPCContext local = ctx;
  const auto name = local.r5.u32 ? ht::reworked::Read(base, local.r5.u32) : std::string();  // a string object
  if (name.starts_with("Rw/")) {
    const auto kind = ht::paint::CText(base, local.r4.u32);
    const auto file = ht::assets::Find(name, kind);
    if (!file) REXLOG_ERROR("[ht-mods] no file {} {}", kind, name);
    const auto data = file ? file->bytes() : std::vector<uint8_t>();
    if (file) ctx.r5.u64 = ht::menu_screens::Object(local, base, file->like);
    rex_original_sub_82163118(ctx, base);
    if (ctx.r3.u32 != 1 || data.empty()) return;  // in another pack, or the file of the game stays
    sub_82125B80_call(local, base, local.r9.u32, uint32_t(data.size()));
    std::memcpy(reinterpret_cast<uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(local.r9.u32))), data.data(), data.size());
    return;
  }
  if (name == "Screens/RwGarage") ht::reworked::NoLevel() = true;  // the screens of the game were all read at the start
  ht::menu_screens::OnSound() = name == "Screens/RwAudio";
  if (!name.starts_with("Screens/Rw")) {
    rex_original_sub_82163118(ctx, base);
    if (ctx.r3.u32 != 1 || !local.r9.u32) return;
    const auto kind = ht::paint::CText(base, local.r4.u32);
    const bool words = kind == "AkFontAsset" && (name.ends_with("UI") || name.ends_with("UIBold"));
    if (words) ht::letters::Measure(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(local.r9.u32))), REX_LOAD_U32(local.r9.u32 + 4), name.ends_with("Bold"));
    if (kind == "AkFontAsset" && ht::language::adding) {
      const auto* data = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(local.r9.u32)));
      static const std::string more = ht::ReadAll(rex::filesystem::GetExecutableFolder() / "ui" / "letters.bin");
      const auto made = ht::letters::Extend(data, REX_LOAD_U32(local.r9.u32 + 4), name.ends_with("Title") ? 0 : name.ends_with("Bold") ? 2 : 1, ht::language::adding - 1, more);
      REXLOG_INFO("[ht-language] {}: {} -> {} bytes", name, REX_LOAD_U32(local.r9.u32 + 4), made.size());
      if (!made.empty()) {
        if (words) ht::letters::Measure(made.data(), made.size(), name.ends_with("Bold"));
        sub_82125B80_call(local, base, local.r9.u32, uint32_t(made.size()));
        std::memcpy(reinterpret_cast<uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(local.r9.u32))), made.data(), made.size());
      }
    }
    if (const bool cube = kind == "AkCubeTextureAsset"; cube || kind == "AkTextureAsset")
      ht::HdAhead(reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(local.r9.u32))), REX_LOAD_U32(local.r9.u32 + 4), cube);
    return;
  }
  if ((name.ends_with("RwUpgrades") || name.ends_with("RwBoat"))) ht::menu_screens::TakeBoat(local, base);
  auto screen = ht::menu_screens::Screen(std::string_view(name).substr(8));
  if (!screen) { REXLOG_ERROR("[ht-menu] no screen {}", name); rex_original_sub_82163118(ctx, base); return; }
  ctx.r5.u64 = ht::menu_screens::Object(local, base, "Screens/HowToPlayBasics");  // for its version numbers
  rex_original_sub_82163118(ctx, base);
  if (ctx.r3.u32 != 1) return;  // another pack has the model
  const auto data = ht::menu_screens::File(*screen);
  const uint32_t first = REX_LOAD_U32(REX_LOAD_U32(local.r9.u32));
  sub_82125B80_call(local, base, local.r9.u32, uint32_t(data.size() + 8));
  const uint32_t at = REX_LOAD_U32(local.r9.u32);
  REX_STORE_U32(at, first);
  REX_STORE_U32(at + 4, uint32_t(data.size()));
  std::memcpy(reinterpret_cast<uint8_t*>(REX_RAW_ADDR(at + 8)), data.data(), data.size());
  REXLOG_INFO("[ht-menu] {}: {} bytes", name, data.size());
}

#include "ht_language.h"

// What a skin of Xbox LIVE asks for, now that a Gold won here opens it (ht_offline_feats.h): the same words without the
// online part. The languages the game never had say it in their own files of translations/.
inline std::string ht::menu_screens::OfflineText(std::string text) {
  static constexpr std::pair<std::string_view, std::string_view> kWords[] = {
      {"an Xbox LIVE multiplayer Race", "a Race"}, {"Xbox LIVE-Multiplayer-Wettrennen", "Wettrennen"},
      {"en una carrera multijugador Xbox LIVE en el evento", "en el evento"}, {"carrera multijugador Xbox LIVE", "carrera"},
      {"Course multijoueur Xbox LIVE", "Course"}, {"gara multiplayer Xbox LIVE", "gara"},
      {"Xbox LIVE マルチプレイヤー ", ""}, {"Xbox LIVE 멀티 플레이의 ", ""},
      {"Corrida multijogador do Xbox LIVE", "Corrida"}, {"Xbox LIVE 多人遊戲競速賽", "競速賽"}};
  for (const auto& [online, here] : kWords)
    if (const auto at = text.find(online); at != std::string::npos) return text.replace(at, online.size(), here);
  return text;
}

// "The text of this key": (table, key).
REX_EXTERN(rex_original_sub_8213E328);
inline std::string ht::menu_screens::GameText(const PPCContext& local, uint8_t* base, const std::string& id) {
  if (!TextTable()) return id;
  if (const uint32_t own = language::Text(local, base, id)) return reworked::Read(base, own);
  PPCContext ask = local;
  ask.r1.u32 -= 512;
  ask.r3.u64 = TextTable();
  ask.r4.u64 = Plain(local, base, id);
  rex_original_sub_8213E328(ask, base);
  return ask.r3.u32 ? reworked::Read(base, ask.r3.u32) : id;
}
REX_HOOK_RAW(sub_8213E328) {
  ht::menu_screens::TextTable() = ctx.r3.u32;
  const auto* key = reinterpret_cast<const char*>(REX_RAW_ADDR(ctx.r4.u32));
  if (ctx.r4.u32 && key[0] == 'R' && key[1] == 'w' && key[2] && key[3]) {
    ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, key);
    return;
  }
  const std::string_view name = ctx.r4.u32 ? std::string_view(key) : std::string_view();
  if (name == "Common_DifficultyX") {  // the badge of Expert while a race loads: Insane is Expert to the game
    ctx.r4.u64 = ht::menu_screens::Plain(ctx, base, ht::reworked::Insane(ctx, base) ? "Common_DifficultyI" : "Common_DifficultyA");
    sub_8213E328(ctx, base);
    return;
  }
  if (name == "Heading_XboxLIVE" && ht::lan::Available()) { ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, "Rwt_lan_net"); return; }
  // The name the player gave, except on a rival's line in the lobby, in the results and on the board of a championship.
  const std::string body = name.starts_with("BoatBody_") ? name == "BoatBody_RubberDucky" ? "SuperDuck" : std::string(name.substr(9)) : std::string();
  bool given = !body.empty() && !name.ends_with("_Info") && ht::mode::Reworked() && !ht::paint::Mine().NameOf(body).empty();
  const uint32_t caller = uint32_t(ctx.lr), kLobby = 0x8221989C, kResults = 0x82225304, kBoard = 0x8221BF88;
  if (given && (caller == kLobby || caller == kResults || caller == kBoard)) {
    const auto line = ht::reworked::Dump(ctx, base, caller == kLobby ? REX_LOAD_U32(ctx.r30.u32) + ctx.r29.u32 : caller == kBoard ? REX_LOAD_U32(ctx.r29.u32) + ctx.r30.u32 : ctx.r28.u32);
    given = line.find("IsPlayer: true") != std::string::npos || line.find("IsHuman: true") != std::string::npos;
  }
  if (name.starts_with("BoatSkin_") && ht::paint::OwnSkin(name)) { ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, "Rwg_K" + std::string(name.substr(9))); return; }
  if ((name.starts_with("BoatBody_Mod_") || name.starts_with("BoatSkin_Mod_")) && !given) {
    ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, "Rwq_" + std::string(name.substr(4)));
    return;
  }
  if (given) {
    ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, "Rwg_N" + body);
    return;
  }
  if (name.starts_with("Unlock_") && (name.ends_with("_Info") || name.ends_with("_Info_Short"))) {
    const PPCContext local = ctx;
    ht::menu_screens::FillShop(local, base);
    const auto* offer = ht::economy::Asked(name);
    ht::economy::Shop().picked = offer ? *offer : ht::economy::Offer{};
    if (offer) { ctx.r3.u64 = ht::menu_screens::Answer(local, base, "Rwu_" + std::string(name)); return; }
  }
  if ((name == "Unlock_GamerPic" || name == "Unlock_AvatarAward") && ht::mode::Reworked() && ht::economy::GiftPaid()[std::string(name)] > 0) {
    ctx.r3.u64 = ht::menu_screens::Answer(ctx, base, "Rwk_" + std::string(name));
    return;
  }
  const PPCContext local = ctx;
  const bool skin = name.starts_with("Unlock_") && name.ends_with("_Info");
  if (const uint32_t own = ht::language::Text(ctx, base, name)) ctx.r3.u64 = own;
  else rex_original_sub_8213E328(ctx, base);
  if (!skin || !ctx.r3.u32) return;
  const auto text = ht::reworked::Read(base, ctx.r3.u32);
  if (const auto here = ht::menu_screens::OfflineText(text); here != text) ctx.r3.u64 = ht::menu_screens::Object(local, base, here);
}

// "Put this text in the footer": (result, action). Ours are commands.
REX_EXTERN(rex_original_sub_8222C0A8);
REX_HOOK_RAW(sub_8222C0A8) {
  const auto text = ht::reworked::Read(base, ctx.r4.u32 + 112);
  if (text.starts_with("Rw!")) {
    const PPCContext local = ctx;
    ht::menu_screens::Run(local, base, text.substr(3));
    REX_STORE_U32(local.r3.u32, 0);
    ctx.r3.u64 = local.r3.u32;
    return;
  }
  rex_original_sub_8222C0A8(ctx, base);
}

// A row is filled with its choices.
REX_EXTERN(rex_original_sub_8220DA88);
REX_HOOK_RAW(sub_8220DA88) {
  const PPCContext local = ctx;
  const uint32_t row = local.r3.u32;
  if (const auto* own = ht::menu_screens::GarageRowOf(base, row)) {
    for (int i = 0; i < 3; ++i) sub_8226C810_call(local, base, row + 572, ht::menu_screens::Object(local, base, std::string("Rwg_V") + own->id + "." + std::to_string(i)));
    ht::menu_screens::Select(base, row, 1);
    return;
  }
  if (REX_LOAD_U32(row + 576 + 16) > 5)
    if (const auto key = ht::reworked::Read(base, row + 576); key.starts_with("Rwl_") || key.starts_with("Rwy_") || key.starts_with("Rwz_")) {  // a piece of the list: nothing to pick
      sub_8226C810_call(local, base, row + 572, ht::menu_screens::Object(local, base, "Rwz_."));
      return;
    }
  const auto* option = ht::menu_screens::Mine(base, row);
  if (!option) { rex_original_sub_8220DA88(ctx, base); return; }
  const auto add = [&](size_t i, bool locked) {
    sub_8226C810_call(local, base, row + 572, ht::menu_screens::Object(local, base, "Rwc_" + option->id + "." + std::to_string(i)));
    if (locked) REX_STORE_U8(REX_LOAD_U32(row + 608) - 32 + 28, 1);
  };
  for (size_t i = 0; i < option->choices.size(); ++i) add(i, !option->choices[i].unavailable.empty());
  const int now = ht::options::Menu().Current(*option);
  if (now == int(option->choices.size()) || option->id == "profile" || !option->none.empty()) add(option->choices.size(), false);
  ht::menu_screens::Select(base, row, now);
}
// The player picked another choice of the row.
REX_EXTERN(rex_original_sub_8220DB70);
REX_HOOK_RAW(sub_8220DB70) {
  const PPCContext local = ctx;
  if (const auto* own = ht::menu_screens::GarageRowOf(base, local.r3.u32)) {
    if (const int dir = int(REX_LOAD_U32(local.r3.u32 + 624)) - 1) own->step(dir);  // sub_8226B978 puts it back in the middle
    return;
  }
  const auto* option = ht::menu_screens::Mine(base, local.r3.u32);
  if (!option) { rex_original_sub_8220DB70(ctx, base); return; }
  const int index = int(REX_LOAD_U32(local.r3.u32 + 624));
  if (option->id == "user_language") {  // the whole list is made again in it: nothing of the old one is used from here on
    if (ht::options::Menu().Pick(*option, index)) {
      ht::language::Now() = ht::language::Chosen();
      ht::options::Menu().Rebuild();
      ht::menu_screens::Emit(local, base, "RwAgain");
    }
    return;
  }
  if (ht::options::Menu().Pick(*option, index)) { ht::menu_screens::ShowHelp(local, base, option->id); return; }
  if (index < int(option->choices.size()) && !option->choices[index].unavailable.empty()) {
    ht::menu_screens::Say(local, base, option->choices[index].text + ": " + option->choices[index].unavailable + ".");
  } else {
    if (const auto why = ht::options::Menu().Blocked(*option); !why.empty()) ht::menu_screens::Say(local, base, why);
    ++ht::options::Menu().generation;  // "custom" cannot be picked: back to the one in use
  }
}
// A row got the focus: (result, row).
REX_EXTERN(rex_original_sub_8226B8B0);
REX_HOOK_RAW(sub_8226B8B0) {
  const PPCContext local = ctx;
  rex_original_sub_8226B8B0(ctx, base);
  if (const auto* own = ht::menu_screens::GarageRowOf(base, local.r4.u32)) {
    static unsigned turn = 0;
    ht::menu_screens::ShowInfo(local, base, std::string("Rwg_H") + own->id + "." + std::to_string(turn++ % 8));
  }
  if (ht::menu_screens::OnSound() && ht::reworked::Read(base, local.r4.u32 + 576).starts_with("Settings_0")) ht::menu_screens::ShowInfo(local, base, "Rwi_Audio");
  if (const auto* option = ht::menu_screens::Mine(base, local.r4.u32)) {
    ht::menu_screens::Focused() = option->id;
    for (auto& [section, list] : ht::menu_screens::Lists())
      if (const auto key = "Rwo_" + option->id; list.lines.count(key)) { ht::menu_screens::Showing() = section; list.Show(key); }
    ht::menu_screens::ShowHelp(local, base, option->id);
  }
}
// Every frame of a row: follows what discard, defaults or another row changed.
REX_EXTERN(rex_original_sub_8226B978);
REX_HOOK_RAW(sub_8226B978) {
  const uint32_t row = ctx.r3.u32;
  static std::map<uint32_t, unsigned> seen;
  ht::menu_screens::Place(base, row);
  if (ht::menu_screens::GarageRowOf(base, row)) ht::menu_screens::Select(base, row, 1);
  if (const auto* option = ht::menu_screens::Mine(base, row)) {
    // Back from another screen, the game puts the first row in focus and then the one of before, without a word: +636 is
    // set in the row that has it.
    if (REX_LOAD_U8(row + 636) && ht::menu_screens::Focused() != option->id && ht::menu_screens::Lists()[ht::menu_screens::Showing()].lines.count("Rwo_" + option->id)) {
      const PPCContext local = ctx;
      ht::menu_screens::Focused() = option->id;
      ht::menu_screens::Lists()[ht::menu_screens::Showing()].Show("Rwo_" + option->id);
      ht::menu_screens::ShowHelp(local, base, option->id);
    }
    const unsigned now = ht::options::Menu().generation;
    if (auto& last = seen[row]; last != now) {
      last = now;
      const int index = ht::options::Menu().Current(*option), count = int(REX_LOAD_U32(row + 608) - REX_LOAD_U32(row + 604)) / 32;
      if (count > 0) ht::menu_screens::Select(base, row, std::min(index, count - 1));
    }
  }
  rex_original_sub_8226B978(ctx, base);
}

// A screen was entered: (screen). The one in front receives our events.
REX_EXTERN(rex_original_sub_822E9D00);
REX_HOOK_RAW(sub_822E9D00) {
  const PPCContext local = ctx;
  ht::menu_screens::Front() = local.r3.u32;
  rex_original_sub_822E9D00(ctx, base);
}
// The pad of a screen, every frame: (screen, player). The keys that are being picked do not steer the menu.
REX_EXTERN(rex_original_sub_822EA058);
REX_HOOK_RAW(sub_822EA058) {
  ht::rest::Screen();
  const PPCContext local = ctx;
  ht::menu_screens::Front() = local.r3.u32;
  auto& menu = ht::options::Menu();
  menu.Tick();
  if (!ht::menu_screens::Showing().empty()) ht::menu_screens::Lists()[ht::menu_screens::Showing()].Move();
  if (!menu.Capturing() && !ht::menu_screens::ModsAim()) rex_original_sub_822EA058(ctx, base);
  ht::menu_screens::PhotoFrame(local, base);
  ht::menu_screens::ModsFrame(local, base);
  ht::menu_screens::NewsFrame(local, base);
  ht::menu_screens::PlayerFrame(local, base);
  ht::menu_screens::LanFrame(local, base);
  if (menu.TrialExpired()) menu.Revert();
}
#include "ht_garage_live.h"
#include "ht_photo.h"
#include "ht_mods.h"
#include "ht_mod_turbo.h"
#include "ht_mods_menu.h"
#include "ht_player_menu.h"
#include "ht_lan_menu.h"
namespace ht::menu_screens { inline const bool kChanges = (reworked::MenuChange = &Change, true); }
