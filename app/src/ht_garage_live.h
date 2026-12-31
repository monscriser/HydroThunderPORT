#pragma once
// The garage on the screen: the camera around the boat, the paint shown as it is made, stickers dragged over the hull, the
// turbo shown at rest and the letters of a name. Runs once a frame, from the camera of the menus (sub_82254430).
#include <condition_variable>

#include "ht_menu_pad.h"
#include "ht_boat_paint.h"
#include "ht_pad_state.h"

namespace ht::mods::detail { inline std::string Capitals(std::string t); }  // ht_mod_store.h
namespace ht::garage {
using model::Vec;
// ---- the paint, made aside ---------------------------------------------------------------------------------------
struct Work { std::string boat, texture; Design design; unsigned turn = 0; };
class Painter {  // one job at a time, always the newest
 public:
  void Ask(Work work) {
    std::lock_guard guard(lock_);
    if (!started_) { started_ = true; std::thread([this] { Loop(); }).detach(); }
    next_ = std::move(work);
    wake_.notify_one();
  }
  std::optional<std::pair<Work, std::shared_ptr<std::vector<uint8_t>>>> Take() { std::lock_guard guard(lock_); return std::exchange(done_, std::nullopt); }

 private:
  void Loop() {
    for (;;) {
      Work work;
      { std::unique_lock guard(lock_); wake_.wait(guard, [&] { return next_.has_value(); }); work = std::move(*next_); next_.reset(); }
      const auto start = std::chrono::steady_clock::now();
      const auto boat = paint::Open(work.boat);
      const auto sheet = boat ? paint::Bake(*boat, work.texture, work.design, true, 1) : texture::Image();
      if (!sheet.width) continue;
      auto file = std::make_shared<std::vector<uint8_t>>(texture::Write(sheet));
      static double most = 0;
      if (const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); ms > most * 1.2) { most = ms; REXLOG_INFO("[ht-garage] sheet made in {:.0f} ms, {} stickers", ms, work.design.stickers.size()); }
      std::lock_guard guard(lock_);
      done_ = {std::move(work), std::move(file)};
    }
  }
  std::mutex lock_;
  std::condition_variable wake_;
  std::optional<Work> next_;
  std::optional<std::pair<Work, std::shared_ptr<std::vector<uint8_t>>>> done_;
  bool started_ = false;
};
inline Painter& Paints() { static Painter* p = new Painter; return *p; }  // its thread lives as long as the program

// ---- the camera --------------------------------------------------------------------------------------------------
struct Look { std::string screen; bool on = false; float yaw = 0, pitch = 0, dist = 7, shift = 1; Vec eye, target; bool turbo = false, blowing = false; float turbo_time = 0; unsigned asked = 0; float cx = 0, cy = 0; Design before; uint16_t held = 0xFFFF; float repeat = 0; };
inline Look& Seeing() { static Look l; return l; }
inline bool OverBoat() { const auto& s = Seeing().screen; return s.starts_with("Rw") && s != "RwGarage"; }
inline Vec GetVec(uint8_t* base, uint32_t at) { return {upgrades::Get(base, at), upgrades::Get(base, at + 4), upgrades::Get(base, at + 8)}; }
inline void PutVec(uint8_t* base, uint32_t at, Vec v) { upgrades::Put(base, at, v.x); upgrades::Put(base, at + 4, v.y); upgrades::Put(base, at + 8, v.z); }
struct Place { Vec right, bow, up, at; Vec In(Vec p) const { const Vec d = p - at; return {model::Dot(d, right), model::Dot(d, bow), model::Dot(d, up)}; } Vec Turn(Vec d) const { return {model::Dot(d, right), model::Dot(d, bow), model::Dot(d, up)}; }
               Vec Out(Vec p) const { return at + right * p.x + bow * p.y + up * p.z; } };
// The boat on show, if it is the one being made.
inline uint32_t Boat(uint8_t* base) {
  const uint32_t boat = paint::OnShow();
  if (!boat || reworked::Read(base, boat + 432) != "UI") return 0;
  return boat;
}
inline std::optional<Place> Where(uint8_t* base) {
  const uint32_t boat = Boat(base), m = boat ? REX_LOAD_U32(boat + 128) : 0;
  if (!m) return {};
  return Place{GetVec(base, m + 16), GetVec(base, m + 32), GetVec(base, m + 48), GetVec(base, m + 64)};
}
struct Axes { Vec ahead, right, up; };
inline Axes Eyes() { Axes a; a.ahead = model::Unit(Seeing().target - Seeing().eye); a.right = model::Unit(model::Cross(a.ahead, {0, 0, 1})); a.up = model::Cross(a.right, a.ahead); return a; }
inline std::optional<Touch> Under(uint8_t* base, float cx, float cy) {  // what the camera sees there
  const auto place = Where(base);
  const auto boat = paint::Open(Now().boat);
  if (!place || !boat) return {};
  const auto a = Eyes();
  const Vec ray = model::Unit(a.ahead + a.right * cx + a.up * cy);
  return Meet(boat->Worn(Now().skin), place->In(Seeing().eye), place->Turn(ray));
}
inline void CursorOn(uint8_t* base, const Sticker& s) {  // where it is on the screen
  const auto place = Where(base);
  if (!place) return;
  const auto a = Eyes();
  const Vec d = place->Out(s.at) - Seeing().eye;
  const float z = std::max(0.1f, model::Dot(d, a.ahead));
  Seeing().cx = model::Dot(d, a.right) / z; Seeing().cy = model::Dot(d, a.up) / z;
}
inline bool AddSticker(uint8_t* base, const std::string& image, float size) {  // in the middle of what is seen of the boat
  const auto place = Where(base);
  if (!place || Now().now.stickers.size() >= paint::kMostStickers) return false;
  const auto a = Eyes();
  std::optional<Touch> touch;
  for (const float high : {0.25f, 0.45f, 0.1f, 0.7f}) for (const float along : {0.8f, 0.2f, 1.6f, -0.8f}) {
    if (touch) break;
    const Vec d = place->Out({0, along, high}) - Seeing().eye;
    const float z = std::max(0.1f, model::Dot(d, a.ahead));
    touch = Under(base, model::Dot(d, a.right) / z, model::Dot(d, a.up) / z);
  }
  if (!touch) return false;
  Sticker s;
  s.image = image; s.at = touch->at; s.facing = touch->facing; s.bone = touch->bone; s.size = size;
  // The drawings look to the right: towards the bow on the side of the boat where that is not so.
  const auto f = paint::FrameOf(s);
  s.mirror = !image.starts_with("text:") && !image.starts_with("lib:flag-") && f.right.y < 0;
  Alter("", [&](Design& d) { d.stickers.push_back(s); });
  Now().sticker = int(Now().now.stickers.size()) - 1;
  { const auto image = stickers::Get(s); REXLOG_INFO("[ht-garage] {} at {:.2f} {:.2f} {:.2f} facing {:.2f} {:.2f} {:.2f}, part {}, {}x{}", s.image, s.at.x, s.at.y, s.at.z, s.facing.x, s.facing.y, s.facing.z, s.bone, image ? image->width : 0, image ? image->height : 0); }
  return true;
}
inline int NameOnHull(const model::Model& m, const std::string& words) {  // how many sides took it
  const auto [low, high] = m.Box();
  int placed = 0;
  Alter("", [&](Design& d) {
    for (const float side : {1.0f, -1.0f}) {
      std::optional<Touch> best;
      for (const float flat : {0.55f, 0.35f, 0.18f})  // the straightest side there is
        for (const float along : {0.30f, 0.45f, 0.15f, 0.6f, 0.0f, -0.2f, -0.45f}) for (const float up : {0.45f, 0.35f, 0.55f, 0.65f, 0.25f, 0.75f}) {
          if (best) break;
          const auto t = Meet(m, {side * 30, along > 0 ? high.y * along : -low.y * along, low.z + (high.z - low.z) * up}, {-side, 0, 0});
          if (t && t->facing.x * side > flat) best = t;
        }
      if (!best || d.stickers.size() >= paint::kMostStickers) continue;
      Sticker s;
      s.image = "text:" + words; s.at = best->at; s.facing = best->facing; s.bone = best->bone; s.size = std::min(2.6f, (high.y - low.y) * 0.045f * float(words.size() + 1));
      d.stickers.push_back(s);
      ++placed;
    }
  });
  return placed;
}

// ---- typing ------------------------------------------------------------------------------------------------------
inline std::mutex& KeyLock() { static std::mutex lock; return lock; }
inline std::vector<int>& Keys() { static std::vector<int> keys; return keys; }
inline std::atomic<bool>& TypingFlag() { static std::atomic<bool> on = false; return on; }
inline bool Typing() { return TypingFlag(); }
inline void Type(int key) { std::lock_guard guard(KeyLock()); Keys().push_back(key); }
}  // namespace ht::garage

HT_GUEST_CALL(sub_822514F8)
HT_GUEST_CALL(sub_82229248)
HT_GUEST_CALL(sub_821602C0)
namespace ht::menu_screens {
// What stops the player, or the result of something asked for, comes in a box; what was done and needs no answer, as a notice.
inline void GarageTell(const PPCContext& ctx, uint8_t* base, const std::string& what) { Tell(ctx, base, EditWords("Rwg_Z" + what)); }
inline void GarageSay(const PPCContext& ctx, uint8_t* base, const std::string& what) { static unsigned turn = 0; ShowInfo(ctx, base, "Rwg_Z" + what + "." + std::to_string(turn++ % 8)); }
// The list of the garage made again, with this skin picked: a paint was saved, named or taken away.
inline void Relist(const PPCContext& ctx, uint8_t* base, const std::string& skin) {
  const uint32_t screen = reworked::List();
  if (!screen) return;
  const uint32_t name = Object(ctx, base, "Skin"), value = Object(ctx, base, skin);
  sub_82229248_call(ctx, base, screen, name, value);
  const uint32_t config = reworked::Child(ctx, base, reworked::name::kRoot, {reworked::name::kGameConfig});  // the list shows what is here
  sub_821602C0_call(ctx, base, sub_8215FCC0_call(ctx, base, config, name), Plain(ctx, base, skin));
  sub_82274AA8_call(ctx, base, screen, 1);
  REXLOG_INFO("[ht-garage] list made again, on {}", skin);
}
inline void ImportPictures() {  // from ADESIVOS beside the game; the file stays there
  std::error_code ec;
  std::filesystem::path places[] = {PlayerFolder("ADESIVOS"), rex::filesystem::GetExecutableFolder() / "ADESIVOS"};
  for (const auto& place : places)
    for (std::filesystem::directory_iterator it(place, ec), end; !ec && it != end; it.increment(ec)) {
      auto ext = it->path().extension().string();
      std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      if (ext != ".png") continue;
      if (const auto r = stickers::Import(it->path()); !r.error.empty()) REXLOG_WARN("[ht-garage] sticker refused ({}): {}", r.error, extras::Utf8(it->path().filename()));
    }
}
// Backspace on the keyboard is also the B of the pad: while there is a letter to erase it does not leave the screen.
inline std::chrono::steady_clock::time_point& ErasedAt() { static std::chrono::steady_clock::time_point at{}; return at; }
inline bool Erasing() {
  if (std::chrono::steady_clock::now() - ErasedAt() < std::chrono::milliseconds(400)) return true;
  std::lock_guard guard(garage::KeyLock());
  return !garage::Now().text.empty() && std::count(garage::Keys().begin(), garage::Keys().end(), 0x08);
}
inline void TypeLetter(const std::string& l) {
  auto& e = garage::Now();
  if (l == "_case") OnLetters().small = !OnLetters().small;
  else if (l == "_delete") { while (!e.text.empty() && (uint8_t(e.text.back()) & 0xC0) == 0x80) e.text.pop_back(); if (!e.text.empty()) e.text.pop_back(); }
  else if (Letters(e.text) < OnLetters().most) e.text += l == "_space" ? " " : l;
  ++e.turn;
}
inline void LettersDone(const PPCContext& ctx, uint8_t* base) {
  auto& e = garage::Now();
  const auto words = paint::CleanName(e.text);
  if (e.text_is_title) {
    e.text_is_title = false;
    if (!words.empty()) {
      auto look = paint::Mine().Get(e.boat);
      e.title = look.titles[e.skin] = look.Free(words, e.skin);
      if (!paint::Mine().Set(e.boat, look)) return Tell(ctx, base, Tr("Não foi possível salvar o nome.", "The name could not be saved.", "No se pudo guardar el nombre."));
      e.list = true;
    }
  } else if (e.text_is_paint) {
    e.text_is_paint = false;
    if (!words.empty()) {
      share::Paint p;
      p.boat = e.boat; p.boat_name = InGarage().plain; p.skin = e.skin; p.name = words; p.custom = paint::Mine().NameOf(e.boat); p.design = e.now;
      const auto file = share::Keep(p);
      REXLOG_INFO("[ht-garage] paint kept: {}", file.empty() ? "failed" : file);
      if (file.empty()) { Tell(ctx, base, Words("Rwt_failed")); return; }
      garage::Kept().before = e.now;
      garage::ReadKept(file);
      garage::Kept().said = Tr("Pintura guardada: ", "Paint kept: ", "Pintura guardada: ") + words;
    }
  } else if (e.text_is_name) {
    auto look = paint::Mine().Get(e.boat);
    const auto old = look.name;
    look.name = words;
    if (!old.empty() && !words.empty())  // the name on the hull follows
      for (auto& [skin, d] : look.skins) for (auto& s : d.stickers) if (s.image == "text:" + old) s.image = "text:" + words;
    if (!paint::Mine().Set(e.boat, look)) { Tell(ctx, base, Words("Rwt_failed")); return; }
    e.boat.clear();  // read again
    TakeBoat(ctx, base);
  } else if (!words.empty() && !garage::AddSticker(base, "text:" + words, 0.28f * float(Letters(words) + 1))) GarageSay(ctx, base, "full");
  Emit(ctx, base, "RwPop");
}
inline void GarageRun(const PPCContext& ctx, uint8_t* base, const std::string& c) {
  using namespace garage;
  auto& e = Now();
  auto& l = Seeing();
  if (c.starts_with("in:")) {
    l.screen = c.substr(3);
    l.held = 0xFFFF;
    if (l.screen != "RwView") l.turbo = false;
    TypingFlag() = l.screen == "RwName";
    if (l.screen == "RwGarage") { l.on = false; paint::Trying() = {}; reworked::NoLevel() = true; if (std::exchange(e.list, false)) Relist(ctx, base, e.skin); return; }
    if (const uint32_t boat = Boat(base)) {
      const auto name = upgrades::BoatName(base, boat), skin = paint::SkinName(base, boat);
      if (e.boat != name || e.shown != skin) { Open(name, skin); l.asked = 0; paint::Trying() = {name, skin, "", true}; LoadRecent(); }
      paint::Trying().on = true;
    }
    if (l.screen == "RwStickers") ImportPictures();
    if (l.screen == "RwMine") {
      auto& k = Kept();
      if (!Chosen() || Chosen()->boat != e.boat || !(e.now == Chosen()->design)) { k.at = 0; k.before = e.now; }
      const auto said = k.said;
      ReadKept();
      if (!said.empty()) GarageSay(ctx, base, "said");
    } else if (l.screen != "RwName") Kept().said.clear();
    if (l.screen == "RwPlace") { l.before = e.now; if (const auto* s = Picked()) CursorOn(base, *s); }
    REXLOG_INFO("[ht-garage] {}: {} {}, {} stickers, wide {}", l.screen, e.boat, e.skin, e.now.stickers.size(), bool(paint::Wide()[Boat(base)]));
    return;
  }
  if (c == "leave") { reworked::NoLevel() = false; l.screen.clear(); l.on = false; paint::Trying() = {}; e.boat.clear(); TypingFlag() = false; return; }
  if (c.starts_with("go:")) return Emit(ctx, base, "RwGo" + c.substr(3));
  if (c.starts_with("sticker:")) return Picked() ? Emit(ctx, base, "RwGo" + c.substr(8)) : GarageTell(ctx, base, "none");
  if (c == "keepas") {
    e.text_is_paint = true; e.text_is_name = e.text_is_title = false;
    e.text = Chosen() ? Chosen()->name : "";
    OnLetters() = {};
    return Emit(ctx, base, "RwGoRwName");
  }
  if (c.starts_with("ask:")) return Chosen() ? Emit(ctx, base, c.substr(4)) : GarageTell(ctx, base, "pick");
  if (c == "over" || c == "away") {
    if (!Chosen()) return;
    auto p = *Chosen();
    auto& k = Kept();
    const auto before = k.before;
    p.design = before; p.skin = e.skin; p.missing.clear();
    const bool ok = c == "over" ? !share::Keep(p, p.file).empty() : share::Forget(p.file);
    WearKept(0);
    ReadKept(c == "over" ? p.file : "");
    if (!ok) { Tell(ctx, base, Words("Rwt_failed")); return; }
    k.said = c == "over" ? Tr("Pintura atualizada: ", "Paint updated: ", "Pintura actualizada: ") + p.name : Tr("Pintura removida da lista: ", "Paint taken off the list: ", "Pintura quitada de la lista: ") + p.name;
    return notice::Say(Tr("Minhas pinturas", "My paints", "Mis pinturas"), k.said);
  }
  if (c == "export") {
    auto& k = Kept();
    share::Paint p;
    if (Chosen()) p = *Chosen();
    else { p.boat = e.boat; p.skin = e.skin; p.name = Tr("Pintura", "Paint", "Pintura"); }
    p.boat_name = InGarage().plain; p.custom = paint::Mine().NameOf(e.boat); p.design = e.now;
    const auto start = std::chrono::steady_clock::now();
    const auto file = share::Export(p, k.images, k.custom);
    REXLOG_INFO("[ht-garage] export: {} in {} ms", share::Utf(file.filename()), std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
    k.said = file.empty() ? Tr("Não foi possível gravar na pasta PINTURAS.", "Could not write in the PINTURAS folder.", "No se pudo guardar en la carpeta PINTURAS.") : Tr("Pronta em PINTURAS: ", "Ready in PINTURAS: ", "Lista en PINTURAS: ") + share::Utf(file.filename());
    return GarageTell(ctx, base, "said");
  }
  if (c == "import") {
    auto& k = Kept();
    int here = 0, others = 0, without = 0, refused = 0, known = 0;
    std::string first;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(PlayerFolder("PINTURAS"), ec), end; !ec && it != end; it.increment(ec)) {
      if (it->path().extension() != ".zip") continue;
      const auto o = share::Open(it->path());
      if (!o.one) continue;
      std::string file;
      const auto why = share::Take(o, &file);
      REXLOG_INFO("[ht-garage] import {}: {}", share::Utf(it->path().filename()), why.empty() ? file : why);
      if (why == "paint-same") ++known;
      else if (!why.empty()) ++refused;
      else if (o.paint.boat == e.boat) { ++here; if (first.empty()) first = file; }
      else if (std::any_of(paint::Catalogue().begin(), paint::Catalogue().end(), [&](auto& b) { return b.id == o.paint.boat; })) ++others;
      else ++without;
    }
    ReadKept(first);
    if (!first.empty()) WearKept(k.at);
    const auto worn = k.said;
    k.said.clear();
    const auto part = [&](int n, const std::string& one, const std::string& many) { if (n) k.said += (k.said.empty() ? "" : ", ") + std::to_string(n) + (n == 1 ? one : many); };
    part(here, Tr(" nova", " new", " nueva"), Tr(" novas", " new", " nuevas"));
    part(others, Tr(" para outro barco", " for another boat", " para otra lancha"), Tr(" para outros barcos", " for other boats", " para otras lanchas"));
    part(without, Tr(" de um barco que falta instalar", " of a boat to be installed", " de una lancha por instalar"), Tr(" de barcos que falta instalar", " of boats to be installed", " de lanchas por instalar"));
    part(known, Tr(" já estava aqui", " was already here", " ya estaba aquí"), Tr(" já estavam aqui", " were already here", " ya estaban aquí"));
    part(refused, Tr(" recusada", " refused", " rechazada"), Tr(" recusadas", " refused", " rechazadas"));
    k.said = k.said.empty() ? Tr("Nenhuma pintura na pasta PINTURAS, ao lado do jogo.", "No paint in the PINTURAS folder, beside the game.", "Ninguna pintura en la carpeta PINTURAS, junto al juego.") : Tr("Pinturas: ", "Paints: ", "Pinturas: ") + k.said + ". " + worn;
    return GarageTell(ctx, base, "said");
  }
  if (c == "name" || c == "write") {
    e.text_is_paint = e.text_is_title = false;
    e.text_is_name = c == "name";
    e.text = e.text_is_name ? paint::Mine().NameOf(e.boat) : "";
    OnLetters() = {};
    return Emit(ctx, base, "RwGoRwName");
  }
  if (c == "papername") {
    if (!paint::OwnSkin(e.skin))
      return Tell(ctx, base, Tr("Esta é uma skin do jogo, e o nome dela não muda.\nMude as cores ou ponha adesivos e salve: sua pintura entra na lista de skins com o nome que você der.",
                                "This is a skin of the game, and its name stays.\nChange the colours or add stickers and save: your paint goes on the list of skins under the name you give it.",
                                "Esta es una skin del juego, y su nombre no cambia.\nCambia los colores o pon pegatinas y guarda: tu pintura entra en la lista de skins con el nombre que le des."));
    e.text_is_paint = e.text_is_name = false;
    e.text_is_title = true;
    e.text = e.title;
    OnLetters() = {};
    return Emit(ctx, base, "RwGoRwName");
  }
  if (c == "hullname") {
    const auto boat = paint::Open(e.boat);
    auto words = paint::CleanName(InGarage().name);
    if (!boat || words.empty()) return Tell(ctx, base, Tr("Não consegui abrir o modelo deste barco para escrever nele.", "The model of this boat could not be opened to write on it.", "No se pudo abrir el modelo de esta lancha para escribir en él."));
    words = mods::detail::Capitals(words);
    const auto written = std::count_if(e.now.stickers.begin(), e.now.stickers.end(), [&](auto& s) { return s.image == "text:" + words; });
    if (written) return Tell(ctx, base, "\"" + words + "\" " + Tr("já está escrito no casco.\nPara mover ou mudar o tamanho: Adesivos, Posicionar.", "is already on the hull.\nTo move or resize it: Stickers, Move it.", "ya está escrito en el casco.\nPara moverlo o cambiar su tamaño: Pegatinas, Colocar."));
    const int placed = NameOnHull(boat->Worn(e.skin), words);
    REXLOG_INFO("[ht-garage] name on the hull: {} sides", placed);
    if (!placed) return Tell(ctx, base, e.now.stickers.size() >= paint::kMostStickers ? EditWords("Rwg_Zfull") : Tr("Não achei um lado plano neste casco para escrever o nome.\nUse Adesivos, Escrever para pôr o texto onde quiser.", "No flat side was found on this hull for the name.\nUse Stickers, Write to put the words where you like.", "No encontré un lado plano en este casco para el nombre.\nUsa Pegatinas, Escribir para poner el texto donde quieras."));
    if (!Save()) return Tell(ctx, base, e.problem);
    Tell(ctx, base, "\"" + words + "\" " + (placed > 1 ? Tr("escrito nos dois lados do casco e salvo.", "written on both sides of the hull and saved.", "escrito en ambos lados del casco y guardado.") : Tr("escrito em um lado do casco e salvo.", "written on one side of the hull and saved.", "escrito en un lado del casco y guardado.")) + "\n" + Tr("Para mover: Adesivos, Posicionar.", "To move it: Stickers, Move it.", "Para moverlo: Pegatinas, Colocar."));
    return;
  }
  if (c == "back") {
    if (l.screen == "RwName" && Erasing()) return;
    if (l.screen == "RwPlace") { if (!(e.now == l.before)) Undo(); return Emit(ctx, base, "RwPop"); }
    return Emit(ctx, base, l.screen != "RwName" && Dirty() ? "RwAsk" : "RwPop");
  }
  if (c == "save") { if (!Save()) return Tell(ctx, base, e.problem); Used(e.now); return notice::Say(Tr("Pintura salva", "Paint saved", "Pintura guardada"), EditWords("Rwg_Zsaved")); }
  if (c == "discard") return Discard();
  if (c == "undo") { Undo(); return GarageSay(ctx, base, "undo"); }
  if (c == "redo") { Redo(); return GarageSay(ctx, base, "redo"); }
  if (c == "factory") { Alter("", [](Design& d) { d = {}; }); e.sticker = 0; return; }
  if (c == "new") { if (!AddSticker(base, Picked() ? Picked()->image : "lib:tat-tribal-lamina", 1.8f)) return GarageTell(ctx, base, "full"); return Emit(ctx, base, "RwGoRwSticker"); }
  if (c == "copy" || c == "other") {
    if (!Picked()) return GarageTell(ctx, base, "none");
    if (e.now.stickers.size() >= paint::kMostStickers) return GarageTell(ctx, base, "full");
    auto s = *Picked();
    if (c == "other") s = OtherSide(s); else s.at.y -= std::min(0.6f, s.size * 0.4f);
    Alter("", [&](Design& d) { d.stickers.push_back(s); });
    e.sticker = int(e.now.stickers.size()) - 1;
    return;
  }
  if (c == "remove") {
    if (!Picked()) return GarageTell(ctx, base, "none");
    Alter("", [&](Design& d) { d.stickers.erase(d.stickers.begin() + e.sticker); });
    e.sticker = std::clamp(e.sticker, 0, std::max(0, int(e.now.stickers.size()) - 1));
    return;
  }
  if (c == "placed") return Emit(ctx, base, "RwPop");
  if (c == "mirror") return FindGarageRow("mirror")->step(1);
  if (c == "next") return FindGarageRow("art")->step(1);
  if (c == "turbo") { l.turbo = !l.turbo; l.turbo_time = 0; }
}

// The grid of letters, from the pad.
inline void LettersFrame(const PPCContext& ctx, uint8_t* base, const pad::State& p, float dt, void (*done)(const PPCContext&, uint8_t*) = &LettersDone) {
  using namespace garage;
  auto& l = Seeing();
  auto& g = OnLetters();
  std::vector<int> typed;
  { std::lock_guard guard(KeyLock()); typed.swap(Keys()); }
  for (const int k : typed) {
    if (k == 0x0D) return done(ctx, base);
    if (k == 0x08 && !Now().text.empty()) ErasedAt() = std::chrono::steady_clock::now();
    TypeLetter(k == 0x08 ? "_delete" : k == 0x20 ? "_space" : std::string(1, char(k)));
  }
  if (!typed.empty()) l.repeat = 0.3f, l.held = 0xFFFF;  // the same key may also be a button of the pad
  uint16_t now = p.buttons;
  now |= menu::StickDirection(int(p.lx * 32767), int(p.ly * 32767));
  uint16_t edge = now & ~l.held;
  l.repeat -= dt;
  if (edge & menu::kDirections) l.repeat = 0.38f;
  else if (now & menu::kDirections && l.held != 0xFFFF && l.repeat <= 0) edge |= now & menu::kDirections, l.repeat = 0.09f;
  if (l.held == 0xFFFF && l.repeat > 0) return;
  l.held = now;
  const auto& all = LetterKeys();
  const int plain = int(all.size()) - kWideKeys, lines = (plain + kLetterColumns - 1) / kLetterColumns;
  int line = g.at >= plain ? lines : g.at / kLetterColumns, column = g.at >= plain ? (g.at - plain) * 3 : g.at % kLetterColumns;
  const auto at = [&](int y, int x) { y = Wrap(y, lines + 1); return y == lines ? plain + std::min(kWideKeys - 1, x * kWideKeys / kLetterColumns) : std::min(plain - 1, y * kLetterColumns + x); };
  if (edge & menu::kUp) g.at = at(line - 1, column);
  if (edge & menu::kDown) g.at = at(line + 1, column);
  if (edge & (menu::kWest | menu::kEast)) { const int d = edge & menu::kEast ? 1 : -1; g.at = g.at >= plain ? plain + Wrap(g.at - plain + d, kWideKeys) : at(line, Wrap(column + d, line == lines - 1 ? plain - (lines - 1) * kLetterColumns : kLetterColumns)); }
  if (g.at != g.shown) { Emit(ctx, base, "RwCell" + std::to_string(g.shown) + "Hide"); Emit(ctx, base, "RwCell" + std::to_string(g.at) + "Show"); g.shown = g.at; }
  if (edge & 0x4000) TypeLetter("_delete");
  if (edge & 0x8000) TypeLetter("_space");
  if (edge & menu::kStart) return done(ctx, base);
  if (edge & menu::kAccept) { if (all[size_t(g.at)] == "_done") return done(ctx, base); TypeLetter(InCase(all[size_t(g.at)])); }
}

inline void GarageFrame(const PPCContext& ctx, uint8_t* base, uint32_t camera, float dt) {
  using namespace garage;
  auto& l = Seeing();
  auto& e = Now();
  if (!garage::OverBoat() || !mode::Reworked()) return;
  const auto p = pad::Read();
  const uint32_t boat = Boat(base);
  const auto place = Where(base);
  if (!place) return;
  dt = std::clamp(dt, 0.0f, 0.1f);
  if (l.screen == "RwName") LettersFrame(ctx, base, p, dt);
  // The camera: around the boat, which stays to the left of the menus.
  const Vec middle = place->at + Vec{0, 0, 0.35f};
  if (!l.on) {
    l.eye = GetVec(base, camera + 784); l.target = GetVec(base, camera + 800);
    const Vec d = l.eye - middle;
    l.dist = std::clamp(std::sqrt(model::Dot(d, d)), 4.0f, 12.0f);
    l.yaw = std::atan2(d.y, d.x); l.pitch = std::clamp(std::asin(std::clamp(d.z / l.dist, -1.0f, 1.0f)), 0.10f, 1.35f);
    l.on = true;
    REXLOG_INFO("[ht-garage] boat at {:.2f} {:.2f} {:.2f}, bow {:.2f} {:.2f} {:.2f}, camera {:.2f} {:.2f} {:.2f}", place->at.x, place->at.y, place->at.z, place->bow.x, place->bow.y, place->bow.z, l.eye.x, l.eye.y, l.eye.z);
  }
  const bool view = l.screen == "RwView", moving = l.screen == "RwPlace";
  float turn = p.rx, lift = p.ry, zoom = 0;
  if (view) { if (!turn) turn = p.lx; if (!lift) lift = p.ly; zoom = p.lt - p.rt; }
  l.yaw += turn * dt * 2.0f; l.pitch = std::clamp(l.pitch + lift * dt * 1.4f, 0.06f, 1.42f); l.dist = std::clamp(l.dist * std::exp(zoom * dt * 1.2f), 3.2f, 14.0f);
  const Vec out{std::cos(l.pitch) * std::cos(l.yaw), std::cos(l.pitch) * std::sin(l.yaw), std::sin(l.pitch)};
  const Vec side = model::Unit(model::Cross(out * -1.0f, {0, 0, 1}));
  const Vec eye = middle + out * l.dist, target = middle + side * (view ? 0.0f : moving ? 0.0f : l.dist * 0.26f);
  const Vec shift = target - middle;
  const float near_in = 1 - std::exp(-dt * 7);
  l.eye = l.eye + (eye + shift - l.eye) * near_in; l.target = l.target + (target - l.target) * near_in;
  for (const uint32_t at : {688u, 784u}) { PutVec(base, camera + at, l.eye); PutVec(base, camera + at + 16, l.target); }
  upgrades::Put(base, camera + 832, 1); upgrades::Put(base, camera + 836, 0.9999f);
  // A sticker dragged over the hull.
  if (auto* s = moving ? Picked() : nullptr) {
    if (!p.lx && !p.ly) CursorOn(base, *s);  // the camera may still be on its way
    const float cx = std::clamp(l.cx + p.lx * dt * 0.42f, -0.9f, 0.9f), cy = std::clamp(l.cy + p.ly * dt * 0.42f, -0.6f, 0.6f);
    if (p.lx || p.ly) if (const auto t = Under(base, cx, cy)) { l.cx = cx; l.cy = cy; Alter("place", [&](Design& d) { auto& k = d.stickers[size_t(e.sticker)]; k.at = t->at; k.facing = t->facing; k.bone = t->bone; }); }
    const float grow = p.rt - p.lt, spin = float(bool(p.buttons & 0x200)) - float(bool(p.buttons & 0x100));
    if (grow || spin) Alter("place", [&](Design& d) { auto& k = d.stickers[size_t(e.sticker)]; k.size = std::clamp(k.size * std::exp(grow * dt * 0.9f), 0.15f, 9.0f); k.turn = std::remainder(k.turn + spin * dt * 70, 360.0f); });
  }
  // The turbo, at rest: its cover opens with energy to spend, then it blows.
  if (l.turbo) {
    l.turbo_time += dt;
    upgrades::Put(base, boat + 624, 5.0f); REX_STORE_U8(boat + 698, 0);  // 1: held shut
    REX_STORE_U8(boat + 656, l.turbo_time > 0.7f ? 1 : 0);
    l.blowing = true;
  } else if (l.blowing) { l.blowing = false; upgrades::Put(base, boat + 624, 0); REX_STORE_U8(boat + 656, 0); }
  // The paint.
  auto& t = paint::Trying();
  if (!t.on || t.boat != e.boat || t.skin != e.shown || !paint::Wide()[boat]) return;
  if (l.asked != e.turn && !(t.ready.empty() && !Dirty() && e.past.empty())) {
    l.asked = e.turn;
    const auto open = paint::Open(e.boat);
    if (open) for (const auto& s : open->about.skins) if (s.id == e.skin) { Paints().Ask({e.boat, s.diffuse, e.now, e.turn}); break; }
  }
  if (auto done = Paints().Take(); done && done->first.boat == e.boat) {
    static unsigned number = 0;
    static std::vector<std::string> older;
    const auto name = "Rw/T/" + std::to_string(++number);
    assets::Add(name, {paint::LikeOf(done->first.texture), [file = done->second] { return *file; }});
    t.ready = name;
    sub_822514F8_call(ctx, base, boat);
    older.push_back(name);
    if (older.size() > 6) { std::lock_guard guard(assets::Lock()); assets::All().erase(older.front()); older.erase(older.begin()); }
  }
}
}  // namespace ht::menu_screens

// The camera of the menus, every frame: (ticker, seconds).
REX_EXTERN(rex_original_sub_82254430);
REX_HOOK_RAW(sub_82254430) {
  const PPCContext local = ctx;
  ht::history::Mine().Menus();
  ht::cover::InMenus();
  ht::menu_screens::GarageFrame(local, base, REX_LOAD_U32(local.r3.u32 + 4), float(local.f1.f64));
  rex_original_sub_82254430(ctx, base);
}
