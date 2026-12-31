#pragma once
// The photo mode, from the pause menu: the race stands still, the player walks a camera of its own around it and keeps
// pictures. The camera of the game is not touched: only the copy it hands to its renderer each frame (sub_8212E5A8).
// Included by ht_native_menu.h, whose tools it uses.
#include <atomic>
#include <chrono>
#include <ctime>
#include <fstream>

#include <SDL3/SDL_misc.h>

#include "ht_menu_pad.h"
#include "ht_notice.h"
#include "ht_nxr_trace.h"
#include "ht_pad_state.h"
#include "ht_player_folder.h"
#include "ht_png.h"

REXCVAR_DEFINE_STRING(ht_photo_at, "", "Hydro Thunder", "Diagnostic: \"x,y,z,yaw,pitch\" of the camera of the photography mode");
namespace ht::photo {
using model::Vec;
inline constexpr float kFar = 120;  // metres the camera may go from where the race stopped
inline constexpr uint32_t kSizes[] = {0, 1080, 1440, 2160, 4320};
struct Mode {
  bool on = false, placed = false, clean = false, reset = false;
  uint32_t view = 0, screen = 0;  // whose part of a split screen; our screen of the game
  int away = 0;                   // frames without our screen in front
  Vec eye, start, target;
  float yaw = 0, pitch = 0, roll = 0, fov = 100, first_yaw = 0, first_pitch = 0, first_fov = 100;
  float speed = 12, exposure = 0, blur = 0, focus = 0, near_at = 1, far_at = 600;  // focus 0: the boat
  size_t size = 0;
  uint16_t held = 0xFFFF;
  bool quiet = false;  // a button of the clean screen is still held
  uint8_t hud = 1;
  bool shooting = false;
  std::chrono::steady_clock::time_point last;
  std::string said;
};
inline Mode& Now() { static Mode mode; return mode; }

// ---- keyboard and mouse ------------------------------------------------------------------------------------------
struct Hands {
  std::mutex lock;
  std::map<int, bool> keys;  // virtual keys, down
  float dx = 0, dy = 0, wheel = 0;
  int x = 0, y = 0;
  bool look = false;
};
inline Hands& Input() { static Hands hands; return hands; }
std::atomic<bool>& Active() { static std::atomic<bool> on{false}; return on; }
inline void Key(int key, bool down) { auto& h = Input(); std::lock_guard guard(h.lock); h.keys[key] = down; }
inline void Button(bool down, int x, int y) { auto& h = Input(); std::lock_guard guard(h.lock); h.look = down; h.x = x; h.y = y; }
inline void Moved(int x, int y) { auto& h = Input(); std::lock_guard guard(h.lock); if (h.look) h.dx += float(x - h.x), h.dy += float(y - h.y); h.x = x; h.y = y; }
inline void Wheel(float notches) { auto& h = Input(); std::lock_guard guard(h.lock); h.wheel += notches; }
struct Steer { Vec move; float yaw = 0, pitch = 0, roll = 0, zoom = 0, fast = 1; bool keys = false; };
inline Steer Hold(float dt) {
  Steer s;
  auto& h = Input();
  std::lock_guard guard(h.lock);
  const auto down = [&](int k) { const auto it = h.keys.find(k); return it != h.keys.end() && it->second ? 1.0f : 0.0f; };
  s.move = {down('D') - down('A'), down('W') - down('S'), down('E') - down('Q')};
  s.roll = down('C') - down('Z');
  s.keys = s.move.x || s.move.y || s.move.z || s.roll;
  if (down(0x10) || down(0xA0) || down(0xA1)) s.fast = 3;
  s.yaw = -h.dx * 0.12f; s.pitch = -h.dy * 0.12f; s.zoom = -h.wheel * 3;
  h.dx = h.dy = h.wheel = 0;
  const auto p = pad::Read();
  const bool arrows = down(0x25) || down(0x26) || down(0x27) || down(0x28);  // they walk the rows
  if (!s.keys && !arrows) { s.move = {p.lx, p.ly, p.rt - p.lt}; s.roll = float(bool(p.buttons & 0x200)) - float(bool(p.buttons & 0x100)); }
  s.yaw -= p.rx * std::fabs(p.rx) * 110 * dt; s.pitch += p.ry * std::fabs(p.ry) * 80 * dt;
  return s;
}
// What the game may read of a controller while the camera has the sticks: the rows and the buttons, nothing else.
uint16_t Filter(uint16_t buttons, float lx, float ly) {
  auto& h = Input();
  bool camera = false, arrows = false;
  {
    std::lock_guard guard(h.lock);
    for (const int k : {'W', 'A', 'S', 'D', 'Q', 'E', 'Z', 'C'}) if (const auto it = h.keys.find(k); it != h.keys.end() && it->second) camera = true;
    for (const int k : {0x25, 0x26, 0x27, 0x28}) if (const auto it = h.keys.find(k); it != h.keys.end() && it->second) arrows = true;
  }
  if (camera || Now().clean || Now().shooting) return 0;
  if (Now().quiet) buttons &= menu::kDirections;
  if (arrows) buttons |= menu::StickDirection(int(lx), int(ly));
  return uint16_t(buttons & (menu::kDirections | 0xF000));
}

// ---- the picture -------------------------------------------------------------------------------------------------
struct Keeper {  // writes the file aside
  std::mutex lock;
  bool busy = false, done = false, good = false;
  std::string name;
  int width = 0, height = 0;
};
inline Keeper& Saving() { static Keeper k; return k; }
inline std::filesystem::path NewName() {
  const std::time_t t = std::time(nullptr);
  std::tm now{};
#ifdef _WIN32
  localtime_s(&now, &t);
#else
  localtime_r(&t, &now);
#endif
  char stamp[64];
  std::strftime(stamp, sizeof stamp, "HydroThunder_%Y-%m-%d_%H-%M-%S", &now);
  const auto folder = PlayerFolder("FOTOS");
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  auto file = folder / (std::string(stamp) + ".png");
  for (int i = 2; std::filesystem::exists(file, ec) && i < 1000; ++i) file = folder / (std::string(stamp) + "-" + std::to_string(i) + ".png");
  return file;
}
inline void Keep(std::vector<uint8_t> pixels, int width, int height) {
  auto& k = Saving();
  { std::lock_guard guard(k.lock); k.busy = true; k.done = false; }
  std::thread([pixels = std::move(pixels), width, height] {
    const auto start = std::chrono::steady_clock::now();
    const auto file = NewName();
    auto part = file; part += ".part";
    const char* test = std::getenv("HT_TEST_PHOTO_DISK");  // the disk is full after this many bytes
    const size_t most = test ? size_t(std::strtoull(test, nullptr, 10)) : ~size_t(0);
    size_t written = 0;
    bool good = false;
    {
      std::ofstream out(part, std::ios::binary);
      good = out && png::Write(width, height, false, [&](int y) { return pixels.data() + size_t(y) * size_t(width) * 4; },
                               [&](const uint8_t* p, size_t n) { written += n; return written <= most && bool(out.write(reinterpret_cast<const char*>(p), std::streamsize(n))); });
      out.close();
      good = good && bool(out);
    }
    std::error_code ec;
    if (good) { std::filesystem::rename(part, file, ec); good = !ec; }
    if (!good) std::filesystem::remove(part, ec);
    REXLOG_INFO("[ht-photo] {} {}x{}, {} KB in {} ms: {}", file.filename().string(), width, height, written >> 10, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), good ? "kept" : "could not be written");
    auto& k = Saving();
    std::lock_guard guard(k.lock);
    k.busy = false; k.done = true; k.good = good; k.name = file.filename().string(); k.width = width; k.height = height;
  }).detach();
}
inline std::string FolderUrl(const std::filesystem::path& folder) {
  std::error_code ec;
  std::string url = "file:///";
  for (const auto c8 : std::filesystem::absolute(folder, ec).u8string()) {
    const auto c = static_cast<unsigned char>(c8);
    if (c == '\\') url += '/';
    else if (c <= 0x20 || c >= 0x7F || c == '%' || c == '#' || c == '?') { char hex[4]; std::snprintf(hex, sizeof hex, "%%%02X", c); url += hex; }
    else url += char(c);
  }
  return url;
}
inline void OpenFolder() {
  const auto folder = PlayerFolder("FOTOS");
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  const auto url = FolderUrl(folder);
  if (std::getenv("HT_BOOT_TEST")) { REXLOG_INFO("[ht-photo] folder {}", url); return; }
  SDL_OpenURL(url.c_str());
}
inline std::string Size(uint32_t lines) { return std::to_string(lines * 16 / 9) + " x " + std::to_string(lines); }
}  // namespace ht::photo

REX_EXTERN(sub_8216B048);
REX_EXTERN(sub_8216AEB0);

namespace ht::menu_screens {
using photo::Now; using garage::Vec; using garage::GetVec; using garage::PutVec;
inline const std::vector<GarageRow>& PhotoRows() {
  static const auto number = [](const char* form, float v) { char t[32]; std::snprintf(t, sizeof t, form, v); return std::string(t); };
  static const auto quick = [](float v, int dir, float step, float least, float most) { return std::clamp(std::round(v / step) * step + float(dir) * step, least, most); };
  static const std::vector<GarageRow> rows = {
    {"p_fov", [] { return Tr("Campo de visão", "Field of view", "Campo de visión"); }, [] { return number("%.0f°", Now().fov); },
     [] { return Tr("Menos graus aproxima, mais graus mostra mais da cena.", "Fewer degrees bring it closer, more show more of the scene.", "Menos grados acercan, más grados muestran más escena."); },
     [](int dir) { Now().fov = quick(Now().fov, dir, 5, 20, 120); }},
    {"p_light", [] { return Tr("Exposição", "Exposure", "Exposición"); }, [] { return Now().exposure ? number("%+.2f EV", Now().exposure) : std::string("0 EV"); },
     [] { return Tr("Clareia ou escurece só a foto.", "Makes only the picture brighter or darker.", "Aclara u oscurece solo la foto."); },
     [](int dir) { Now().exposure = quick(Now().exposure, dir, 0.25f, -2, 2); }},
    {"p_blur", [] { return Tr("Desfoque", "Blur", "Desenfoque"); }, [] { return Now().blur ? number("%.0f%%", Now().blur * 100) : Tr("Desligado", "Off", "Apagado"); },
     [] { return Tr("Deixa fora de foco o que está longe do ponto escolhido.", "Puts out of focus what is far from the chosen point.", "Desenfoca lo que está lejos del punto elegido."); },
     [](int dir) { Now().blur = quick(Now().blur, dir, 0.1f, 0, 1); }},
    {"p_focus", [] { return Tr("Foco", "Focus", "Foco"); }, [] { return Now().focus ? number(Now().focus < 10 ? "%.1f m" : "%.0f m", Now().focus) : Tr("No barco", "The boat", "En la lancha"); },
     [] { return Tr("A distância que fica nítida quando o desfoque está ligado.", "The distance that stays sharp when the blur is on.", "La distancia que queda nítida con el desenfoque."); },
     [](int dir) { auto& f = Now().focus; f = !f ? (dir > 0 ? 1.0f : 0.0f) : f * (dir > 0 ? 1.25f : 0.8f); if (f < 1) f = 0; f = std::min(f, 300.0f); }},
    {"p_size", [] { return Tr("Tamanho", "Size", "Tamaño"); }, [] { return Now().size ? photo::Size(photo::kSizes[Now().size]) : Tr("Da tela", "Of the screen", "De la pantalla"); },
     [] { const auto most = PhotoMost(); const auto now = photo::kSizes[Now().size];
          return now > most && most ? Tr("Não cabe na memória livre desta placa. O máximo agora é ", "Does not fit the free memory of this GPU. The most now is ", "No cabe en la memoria libre de esta GPU. El máximo ahora es ") + photo::Size(most) + "."
                                    : Tr("Os maiores que a tela são desenhados de novo nesse tamanho, sem esticar.", "Those larger than the screen are drawn again at that size, not stretched.", "Los mayores que la pantalla se dibujan de nuevo a ese tamaño, sin estirar."); },
     [](int dir) { Now().size = size_t(garage::Wrap(int(Now().size) + dir, int(std::size(photo::kSizes)))); }},
  };
  return rows;
}
inline const GarageRow* FindPhotoRow(std::string_view id) {
  for (const auto& r : PhotoRows()) if (id == r.id) return &r;
  return nullptr;
}
inline const bool kPhotoRows = (MoreRows() = &FindPhotoRow, true);

inline std::string PhotoWords(const std::string& rest) {
  if (rest == "t") return Tr("Fotografia", "Photo mode", "Fotografía");
  if (rest == "t_i") return Tr("Passeie com a câmera pela corrida parada e guarde fotos.", "Walk the camera around the paused race and keep pictures.", "Pasea la cámara por la carrera en pausa y guarda fotos.");
  if (rest == "shoot") return Tr("Fazer a foto", "Take the picture", "Hacer la foto");
  if (rest == "shoot_i") return Tr("Guarda um PNG na pasta FOTOS, ao lado do jogo.", "Keeps a PNG in the FOTOS folder, beside the game.", "Guarda un PNG en la carpeta FOTOS, junto al juego.");
  if (rest == "reset") return Tr("Voltar a câmera", "Reset the camera", "Restablecer la cámara");
  if (rest == "reset_i") return Tr("Põe a câmera onde a corrida parou.", "Puts the camera back where the race stopped.", "Pone la cámara donde se detuvo la carrera.");
  if (rest == "folder") return Tr("Abrir a pasta", "Open the folder", "Abrir la carpeta");
  if (rest == "folder_i") return Tr("Mostra a pasta FOTOS no computador.", "Shows the FOTOS folder on the computer.", "Muestra la carpeta FOTOS en la computadora.");
  if (rest == "x") return Tr("FOTO", "PHOTO", "FOTO");
  if (rest == "y") return Tr("ESCONDER", "HIDE", "OCULTAR");
  if (rest == "keys0") return Tr("Analógico esquerdo ou WASD: mover", "Left stick or WASD: move", "Stick izquierdo o WASD: mover");
  if (rest == "keys1") return Tr("Analógico direito ou arrastar o mouse: olhar", "Right stick or mouse drag: look", "Stick derecho o arrastrar el ratón: mirar");
  if (rest == "keys2") return Tr("RT e LT, ou E e Q: subir e descer", "RT and LT, or E and Q: up and down", "RT y LT, o E y Q: subir y bajar");
  if (rest == "keys3") return Tr("RB e LB, ou C e Z: inclinar. Shift: mais rápido", "RB and LB, or C and Z: tilt. Shift: faster", "RB y LB, o C y Z: inclinar. Shift: más rápido");
  return rest;
}
inline Tree PhotoScreen() {
  auto t = Blank("RwPhoto", "Rwh_t", "Rwt_menu", {{"Common_Back", "ButtonCancel"}, {"Rwh_x", "Button_X"}, {"Rwh_y", "Button_Y"}}, false);
  t.Remove("Actions/SetCamera");
  std::erase_if(t.Children(t.root)->list, [](Value& v) { const auto* name = v.Find("name"); return name && name->text == "ScreenHeader"; });
  Command(t, "In", "p:in");
  t.Connect("Events/Enter", "Trigger", "Actions/In", "Trigger");
  Command(t, "Back", "p:back");
  t.Connect("Events/Back", "Trigger", "Actions/Back", "Trigger");
  t.Add("Events", "Pop", "AkUIEventEntity", {{"Event", T("RwPop")}});
  t.Connect("Events/Pop", "Trigger", "Actions/PopScreen", "Trigger");
  std::vector<std::string> chain;
  int y = 196;
  GarageButtonsOn(t, {{"Shoot", "Rwh_shoot", "Rwh_shoot_i", "", "p:shoot"}}, y, chain, 910, 40);
  GarageRowsOn(t, {"p_fov", "p_light", "p_blur", "p_focus", "p_size"}, y, chain, 40);
  GarageButtonsOn(t, {{"Reset", "Rwh_reset", "Rwh_reset_i", "", "p:reset"}, {"Folder", "Rwh_folder", "Rwh_folder_i", "", "p:folder"}}, y, chain, 910, 40);
  Chain(t, chain);
  t.Add("", "List", "AkUIContainerEntity");
  Picture(t, "List", "Back", art::Panel(452, 112), 76, 474, 452, 112, 2);
  for (int i = 0; i < 4; ++i)
    t.Add("List", "Keys" + std::to_string(i), "AkUITextEntity", {{"Font", T("FooterInfoText")}, {"Height", N(24)}, {"Single Line", Value::Bool(true)}, {"Screen Scale", Scale()}, {"String ID", T("Rwh_keys" + std::to_string(i))},
                                                                  {"UI Draw / Depth", N(-1)}, {"Vertical Alignment", T("center")}, {"Width", N(430)}, {"X", N(88)}, {"Y", N(480 + i * 25)}});
  On(t, "PadX", "p:shoot"); On(t, "PadY", "p:hide");
  return t;
}

inline float PhotoFocus() {
  auto& m = Now();
  if (m.focus) return m.focus;
  const Vec d = m.target - m.eye;  // the boat is about where the race's camera looked
  return std::max(1.0f, std::sqrt(model::Dot(d, d)));
}
inline void PhotoShow() {
  const auto& m = Now();
  SetPhotoView({m.on, m.clean, m.exposure, m.blur, PhotoFocus(), m.near_at, m.far_at});
}
inline void PhotoLeave(uint8_t* base) {
  auto& m = Now();
  if (!m.on) return;
  m.on = false;
  photo::Active() = false;
  REX_STORE_U8(0x8281AB7D, m.hud);
  PhotoShow();
  REXLOG_INFO("[ht-photo] left");
}
inline void PhotoShoot(const PPCContext& ctx, uint8_t* base) {
  auto& m = Now();
  bool busy;
  { auto& k = photo::Saving(); std::lock_guard guard(k.lock); busy = k.busy; }
  if (m.shooting || busy) return Say(ctx, base, Tr("A foto anterior ainda está sendo guardada.", "The last picture is still being kept.", "La foto anterior aún se está guardando."));
  const uint32_t lines = photo::kSizes[m.size];
  if (!AskPhoto(lines ? lines : 1)) return Say(ctx, base, Tr("As fotos precisam do Vulkan nativo.", "Pictures need the native Vulkan renderer.", "Las fotos necesitan Vulkan nativo."));
  m.shooting = true;
}
inline void PhotoRun(const PPCContext& ctx, uint8_t* base, const std::string& c) {
  auto& m = Now();
  if (c == "in") {
    if (m.on) return;
    const auto speed = m.speed; const auto size = m.size;
    m = {};
    m.speed = speed; m.size = size;
    m.on = true;
    m.screen = Front();
    m.view = pad::Last();
    m.hud = REX_LOAD_U8(0x8281AB7D);
    m.last = std::chrono::steady_clock::now();
    REX_STORE_U8(0x8281AB7D, 0);
    { auto& h = photo::Input(); std::lock_guard guard(h.lock); h.keys.clear(); h.look = false; h.dx = h.dy = h.wheel = 0; }
    photo::Active() = true;
    REXLOG_INFO("[ht-photo] entered, view {}", m.view);
    return;
  }
  if (!m.on) return;
  if (c == "back") { if (m.shooting) return; PhotoLeave(base); return Emit(ctx, base, "RwPop"); }
  if (c == "hide") { m.clean = true; m.held = 0xFFFF; return; }
  if (c == "reset") { m.reset = true; return; }
  if (c == "folder") return photo::OpenFolder();
  if (c == "shoot") return PhotoShoot(ctx, base);
}
// Once a frame, from the pad of the screen in front.
inline void PhotoFrame(const PPCContext& ctx, uint8_t* base) {
  auto& m = Now();
  if (!m.on) return;
  m.away = Front() == m.screen ? 0 : m.away + 1;
  if (m.away > 30) return PhotoLeave(base);
  // A button held since the screen was clean or the picture was taken is no press of the panel's.
  if (m.clean || m.shooting) m.quiet = true;
  else if (!(pad::Read().buttons & 0xF000)) m.quiet = false;
  if (m.clean && !m.shooting) {  // only the picture is on the screen: any of these brings the panel back, X takes one
    const uint16_t now = pad::Read().buttons & 0xF000, edge = m.held == 0xFFFF ? 0 : now & ~m.held;
    m.held = now;
    if (edge & 0x4000) PhotoShoot(ctx, base);
    else if (edge) m.clean = false;
  }
  if (m.shooting) {
    const int state = PhotoState();
    if (state == 2) {
      std::vector<uint8_t> pixels; int width = 0, height = 0;
      m.shooting = !TakePhoto(pixels, width, height);
      if (!m.shooting) photo::Keep(std::move(pixels), width, height);
    } else if (state >= 3) {
      m.shooting = m.clean = false;
      const auto most = PhotoMost();
      size_t fits = 0;
      for (size_t i = 1; i < std::size(photo::kSizes); ++i) if (photo::kSizes[i] <= most && photo::kSizes[i] < photo::kSizes[m.size]) fits = i;
      if (state == 3 && m.size) {
        m.size = fits;
        Say(ctx, base, Tr("Sem memória livre para esse tamanho. Troquei para: ", "Not enough free memory for that size. Changed to: ", "Sin memoria libre para ese tamaño. Cambié a: ") + FindPhotoRow("p_size")->value() + ".");
      } else Say(ctx, base, Tr("Não foi possível fazer a foto. Tente de novo.", "The picture could not be taken. Try again.", "No se pudo hacer la foto. Inténtalo de nuevo."));
    }
  }
  std::string said;
  {
    auto& k = photo::Saving();
    std::lock_guard guard(k.lock);
    if (k.done) {
      k.done = false;
      said = k.good ? Tr("Guardada em FOTOS: ", "Kept in FOTOS: ", "Guardada en FOTOS: ") + k.name + " (" + std::to_string(k.width) + " x " + std::to_string(k.height) + ")"
                    : Tr("Não foi possível gravar. Veja se há espaço livre no disco.", "It could not be written. Check the free space on the disk.", "No se pudo guardar. Revisa el espacio libre en el disco.");
    }
  }
  if (!said.empty()) notice::Say(Tr("Foto", "Picture", "Foto"), said);
  PhotoShow();
}
// The camera of a view, as the game just handed it over.
inline void PhotoCamera(const PPCContext& ctx, uint8_t* base, uint32_t view, uint32_t camera, uint32_t views) {
  auto& m = Now();
  if (!m.on || view != std::min(m.view, views - 1)) return;
  const auto now = std::chrono::steady_clock::now();
  const float dt = std::clamp(std::chrono::duration<float>(now - m.last).count(), 0.0f, 0.1f);
  m.last = now;
  if (!m.placed) {
    m.eye = m.start = GetVec(base, camera); m.target = GetVec(base, camera + 16);
    const Vec d = model::Unit(m.target - m.eye);
    m.yaw = m.first_yaw = std::atan2(d.y, d.x) * 57.29578f; m.pitch = m.first_pitch = std::asin(std::clamp(d.z, -1.0f, 1.0f)) * 57.29578f;
    m.fov = m.first_fov = upgrades::Get(base, camera + 432) * 57.29578f;
    m.near_at = upgrades::Get(base, camera + 440); m.far_at = upgrades::Get(base, camera + 444);
    m.placed = true;
  }
  if (m.reset) { m.reset = false; m.eye = m.start; m.yaw = m.first_yaw; m.pitch = m.first_pitch; m.fov = m.first_fov; m.roll = 0; }
  const auto s = photo::Hold(dt);
  if (!m.shooting) {
    m.yaw = std::remainder(m.yaw + s.yaw * m.fov / 100, 360.0f); m.pitch = std::clamp(m.pitch + s.pitch * m.fov / 100, -88.0f, 88.0f);
    m.roll = std::remainder(m.roll + s.roll * 45 * dt, 360.0f); m.fov = std::clamp(m.fov + s.zoom, 20.0f, 120.0f);
  }
  // For tests: "x,y,z,yaw,pitch" puts the camera anywhere on the track, once.
  if (static std::string put; put != REXCVAR_GET(ht_photo_at)) {
    put = REXCVAR_GET(ht_photo_at);
    float v[5];
    if (std::sscanf(put.c_str(), "%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) { m.eye = m.start = {v[0], v[1], v[2]}; m.yaw = v[3]; m.pitch = v[4]; m.roll = 0; }
    REXLOG_INFO("[ht-photo] camera at {} {} {} {} {}", m.eye.x, m.eye.y, m.eye.z, m.yaw, m.pitch);
  }
  const float yaw = m.yaw / 57.29578f, pitch = m.pitch / 57.29578f, roll = m.roll / 57.29578f;
  const Vec ahead{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
  const Vec right{std::sin(yaw), -std::cos(yaw), 0}, up = model::Cross(right, ahead);
  if (!m.shooting) {
    m.eye = m.eye + (right * s.move.x + ahead * s.move.y + Vec{0, 0, 1} * s.move.z) * (m.speed * s.fast * dt);
    const Vec off = m.eye - m.start;
    if (const float far_from = std::sqrt(model::Dot(off, off)); far_from > photo::kFar) m.eye = m.start + off * (photo::kFar / far_from);
  }
  // The game's own functions fill in the rest: the projection, the axes and what is in sight.
  PPCContext c = ctx;
  c.r1.u32 -= 1024;
  const uint32_t at = c.r1.u32 + 512;
  PutVec(base, at, m.eye); PutVec(base, at + 16, m.eye + ahead); PutVec(base, at + 32, up * std::cos(roll) + right * std::sin(roll));
  for (const uint32_t k : {12u, 28u, 44u}) upgrades::Put(base, at + k, 0);
  PPCContext p = c;
  p.r3.u64 = camera; p.r8.u64 = 0;
  p.f1.f64 = m.fov / 57.29578f; p.f2.f64 = upgrades::Get(base, camera + 436); p.f3.f64 = m.near_at; p.f4.f64 = m.far_at;
  sub_8216AEB0(p, base);
  c.r3.u64 = camera; c.r4.u64 = at; c.r5.u64 = at + 16; c.r6.u64 = at + 32;
  sub_8216B048(c, base);
}
}  // namespace ht::menu_screens

namespace ht::cover { void Camera(uint8_t* base, uint32_t camera); }  // ht_shadow_cover.h
// (viewports, which, camera): the renderer gets a copy of the camera of a view.
REX_EXTERN(rex_original_sub_8212E5A8);
REX_HOOK_RAW(sub_8212E5A8) {
  const PPCContext local = ctx;
  rex_original_sub_8212E5A8(ctx, base);
  const uint32_t copy = local.r3.u32 + local.r4.u32 * 720 + 48;
  if (!ht::photo::Active()) return ht::cover::Camera(base, copy);
  const PPCContext after = ctx;
  ht::menu_screens::PhotoCamera(local, base, local.r4.u32, copy, std::max(1u, REX_LOAD_U32(local.r3.u32 + 4)));
  ht::cover::Camera(base, copy);
  ctx = after;
}
