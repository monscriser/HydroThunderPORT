#pragma once
// The options of the native menu, as data: every function of the launcher that works inside the
// game. Nothing here knows how the menu is drawn (ht_native_menu.h does).
// A choice is a set of settings to write. What the game can change while it runs is in use at once and saved a moment
// later. What it reads only while it starts waits in `pending`: on the way out of the screen the player is asked to
// restart, now or later; "later" keeps it in the file (`saved_`) for the next start.
#include <rex/cvar.h>
#include <rex/logging.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "ht_config_edit.h"
#include "ht_disk.h"
#include "ht_fx_options.h"
#include "ht_image_options.h"
#include "ht_keyboard_binds.h"
#include "ht_lan.h"
#include "ht_notice.h"
#include "ht_player_names.h"
#include "ht_settings_text.h"
#include "ht_video_policy.h"

namespace ht::options {
using Values = std::map<std::string, std::string>;
struct Choice {
  std::string text;
  Values writes;             // empty: the player's own values, which no choice describes
  std::string unavailable;   // why it cannot be used here
  std::string cost = {};     // what it asks of the machine
};
struct Option {
  std::string id, text, help;
  std::vector<Choice> choices;
  bool next_start = false;   // read only while the game starts
  bool risky = false;        // may leave the screen unreadable: asks for confirmation afterwards
  int key = -1;              // a keyboard key: index in keys::kActions
  int player = -1;           // the name of this player, typed on a screen of its own
  bool settle = false;       // put in use when the player stops on a choice: it makes the picture or the window again
  std::string group = {};    // the heading it is under in the list
  std::string none = {};     // said when no choice is the one in use; "Custom" otherwise
  std::string screen = {};   // not a setting: accept opens this screen
  std::string note = {};     // a short line always seen under it in the menu of the game
};
// One list, from top to bottom; it scrolls when it is longer than the screen (Ian, 26/12/2026).
struct Section {
  std::string id, text, help;
  std::vector<Option> options;
  void Group(size_t from, const std::string& name) { for (; from < options.size(); ++from) options[from].group = name; }
};

inline std::string Tr(const char* pt, const char* en, const char* es) { return GameText()(pt, en, es); }
// After a change with the game open: whether frames are generated now, or why not. Called every frame by the menu.
inline void TellGeneration() {
  static int told = 0;
  static std::string last;
  const int done = image::Number("native_x_renderer_picture_done");
  if (done == told) return;
  told = done;
  // Both cannot run together: the renderer draws SMAA, and the menu would go on saying MSAA.
  static bool both = false;
  const int edges = image::Number("ht_antialiasing");
  const bool now = image::Number("ht_frame_generation") > 0 && (edges == 3 || edges == 4) &&
                   rex::cvar::GetFlagByName("native_x_renderer_frame_generation_state") == "on";
  if (now && !std::exchange(both, now))
    notice::Say(Tr("Anti-serrilhado", "Anti-aliasing", "Antialiasing"),
                Tr("MSAA não funciona junto com a geração de quadros. O jogo está usando SMAA.", "MSAA does not work together with frame generation. The game is using SMAA.", "MSAA no funciona junto con la generación de cuadros. El juego usa SMAA."));
  both = now;
  static int filled = 0;  // the scene comes in pieces the first time (renderer.cpp, `filling`)
  if (!now && (edges == 3 || edges == 4) && std::exchange(filled, edges) != edges)
    notice::Say(Tr("Anti-serrilhado", "Anti-aliasing", "Antialiasing"),
                Tr("MSAA ligado. Na primeira vez, o cenário pode aparecer aos poucos por alguns segundos.", "MSAA is on. The first time, the scenery may come in little by little for a few seconds.", "MSAA activado. La primera vez, el escenario puede aparecer poco a poco durante unos segundos."));
  const std::string state = image::Number("ht_frame_generation") > 0 ? rex::cvar::GetFlagByName("native_x_renderer_frame_generation_state") : "";
  if (std::exchange(last, state) == state || state.empty()) return;
  REXLOG_INFO("[ht-image] frame generation: {}", state);
  notice::Say(Tr("Geração de quadros", "Frame generation", "Generación de cuadros"),
              state == "on"        ? Tr("Ligada. Já vale agora.", "On. In use now.", "Activada. Ya está en uso.")
              : state == "display" ? Tr("Esta tela tem poucos Hz para o limite de FPS atual. Use o limite de 30 FPS.", "This screen has too few Hz for the FPS limit in use. Use the 30 FPS limit.", "Esta pantalla tiene pocos Hz para el límite de FPS actual. Usa el límite de 30 FPS.")
                                   : Tr("Não ligou nesta placa de vídeo. O jogo segue sem ela.", "It could not start on this graphics card. The game goes on without it.", "No se pudo activar en esta tarjeta gráfica. El juego sigue sin ella."));
}
inline std::string Panel(const char* en) { return PanelWordsBy(GameText(), en); }

inline rex::cvar::FlagEntry* Entry(const std::string& name) {
  for (auto& entry : rex::cvar::GetRegistry())
    if (entry.name == name) return &entry;
  return nullptr;
}

inline Option Toggle(const char* cvar, std::string text, std::string help, bool next_start = false) {
  return {cvar, std::move(text), std::move(help), {{Tr("Não", "No", "No"), {{cvar, "false"}}, {}}, {Tr("Sim", "Yes", "Sí"), {{cvar, "true"}}, {}}}, next_start};
}
inline Option Numbers(const char* cvar, std::string text, std::string help, int from, int to, int step, bool next_start = false) {
  Option option{cvar, std::move(text), std::move(help), {}, next_start};
  for (int i = from; i <= to; i += step) option.choices.push_back({std::to_string(i), {{cvar, std::to_string(i)}}, {}});
  return option;
}
struct Named { int value; const char* text; };
inline Option Opens(const char* id, std::string text, std::string help, std::string screen) {
  Option option{id, std::move(text), std::move(help), {{Tr("Abrir", "Open", "Abrir"), {}, {}}}};
  option.screen = std::move(screen);
  return option;
}
template <size_t N>
Option Names(const char* cvar, std::string text, std::string help, const Named (&names)[N], bool next_start = false) {
  Option option{cvar, std::move(text), std::move(help), {}, next_start};
  for (const auto& [value, label] : names) option.choices.push_back({Panel(label), {{cvar, std::to_string(value)}}, {}});
  return option;
}
inline std::string Reason(image::Reason reason) {
  return reason == image::kUsable ? std::string()
         : reason == image::kWindowsOnly ? Panel("Windows only")
         : reason == image::kNeedsRtx ? Tr("precisa de uma placa NVIDIA RTX", "needs an NVIDIA RTX card", "necesita una tarjeta NVIDIA RTX")
         : reason == image::kNeedsRtx40 ? Tr("precisa de uma placa NVIDIA RTX 40 ou mais nova", "needs an NVIDIA RTX 40 card or newer", "necesita una tarjeta NVIDIA RTX 40 o más nueva")
         : reason == image::kMissingRuntime ? Panel("needs Microsoft Visual C++ 2015-2022 (x64)")
                                            : Panel("not included in this version");
}

inline std::vector<Section> Build() {
  std::vector<Section> all;
  {
    Section s{"Video", Tr("Vídeo e gráficos", "Video and graphics", "Vídeo y gráficos"), Tr("Tela, resolução, quadros por segundo, texturas e efeitos gráficos.", "Screen, resolution, frames per second, textures and graphics effects.", "Pantalla, resolución, cuadros por segundo, texturas y efectos gráficos."), {}};
    s.options.push_back({"display_mode", Panel("Display mode"), Panel("Borderless switches to other windows faster. Applies the next time the game starts."),
      {{Panel("Windowed"), {{"ht_game_fullscreen", "false"}, {"fullscreen", "false"}, {"fullscreen_mode", "borderless"}}, {}},
       {Panel("Borderless"), {{"ht_game_fullscreen", "true"}, {"fullscreen", "true"}, {"fullscreen_mode", "borderless"}}, {}},
       {Panel("Fullscreen"), {{"ht_game_fullscreen", "true"}, {"fullscreen", "true"}, {"fullscreen_mode", "exclusive"}}, {}}}, true, true});
    Option size{"ht_output_width", Panel("Output resolution"), Panel("Size of the picture and of the window. Applies the next time the game starts."), {}, true, true};
    const double aspect = image::Aspect(image::Number("ht_aspect"));
    for (int w : {960, 1280, 1600, 1920, 2560, 3840})
      size.choices.push_back({image::SizeText(w, aspect),
                              {{"ht_output_width", std::to_string(w)}, {"window_width", std::to_string(w)}, {"window_height", std::to_string(w * 9 / 16)}}, {}});
    s.options.push_back(std::move(size));
    Option shape{"ht_aspect", Panel("Aspect ratio"), Panel("Automatic follows the screen. A wider picture shows more to the sides, a taller one more above and below. Applies the next time the game starts."), {}, true};
    for (int i = 0; i < image::kAspectCount; ++i) shape.choices.push_back({i ? image::kAspects[i].text : Panel("Automatic"), {{"ht_aspect", std::to_string(i)}}, {}});
    s.options.push_back(std::move(shape));
    auto monitor = Numbers("monitor", Panel("Monitor"), Panel("0 lets the OS decide. 1 is the primary display."), 0, 8, 1, true);
    monitor.choices[0].text = Panel("Automatic");
    monitor.risky = true;
    s.options.push_back(std::move(monitor));
    Option rate{"fps_limit", Panel("FPS limit"), Panel("Without a limit the game goes up to the Hz of the screen, or past them with V-Sync off. Race speed does not change. Applies the next time the game starts."), {}, true};
    for (int limit : {30, 40, 48, 50, 60, 72, 75, 90, 100, 120, 144, 165, 180, 200, 240, 0})
      rate.choices.push_back({limit ? std::to_string(limit) + " FPS" : Tr("Sem limite", "Unlimited", "Sin límite"),
                              {{"vsync", "true"}, {"fps_limit", std::to_string(limit)}, {"video_mode_refresh_rate", std::to_string(limit ? limit : 60)}}, {}});
    s.options.push_back(std::move(rate));
    auto generation = Names("ht_frame_generation", Panel("Frame generation"), Panel("Makes a new frame between each two of the game's. The game draws at most half of the screen's Hz: on 120 Hz, 60 drawn become 120."),
                            {{0, "Off"}, {1, "AMD FSR 3.1"}, {2, "NVIDIA DLSS"}}, true);
    for (int i = 0; i < 3; ++i) generation.choices[i].unavailable = Reason(image::GenerationUnavailable(i));
    s.options.push_back(std::move(generation));
    // Asked as V-Sync (Ian, 26/12/2026): the setting kept is still the tearing, its opposite.
    s.options.push_back({"ht_present_tearing", Tr("Sincronização vertical", "V-Sync", "Sincronización vertical"),
      Tr("Imagem inteira, no ritmo da tela. Desligada, os comandos respondem um pouco antes, mas a imagem pode rasgar. Com a geração de quadros, fica sempre ligada.",
         "Whole pictures, at the pace of the screen. Off, the controls answer a little sooner, but the picture may tear. With frame generation it is always on.",
         "Imagen entera, al ritmo de la pantalla. Desactivada, los mandos responden un poco antes, pero la imagen puede cortarse. Con la generación de cuadros siempre está activa."),
      {{Tr("Desligada", "Off", "Desactivada"), {{"ht_present_tearing", "true"}}, {}}, {Tr("Ligada", "On", "Activada"), {{"ht_present_tearing", "false"}}, {}}}, true});
    s.options.push_back(Toggle("ht_show_fps", Tr("Contador de FPS", "FPS counter", "Contador de FPS"), Tr("Mostra no canto os quadros por segundo e o tempo de cada quadro.", "Shows the frames per second and the time of each frame in the corner.", "Muestra en la esquina los cuadros por segundo y el tiempo de cada uno.")));
    s.Group(0, Tr("Vídeo", "Video", "Vídeo"));
    const size_t graphics = s.options.size();
    Option profile{"profile", Panel("Profile"), Panel("Sets the resolution, the anti-aliasing and the filter at once. Applies the next time the game starts."), {}, true};
    const int lines = std::max(image::Number("ht_output_width"), 960) * 9 / 16;
    const std::string names[] = {Panel("Maximum quality"), Panel("Balanced"), Panel("Performance")};
    for (int i = image::kPresetCount - 1; i >= 0; --i) {
      const auto p = image::MakePreset(i, lines);
      profile.choices.push_back({names[i], {{"ht_internal_resolution", std::to_string(p.internal)}, {"ht_antialiasing", std::to_string(p.antialiasing)},
                                            {"ht_upscale_mode", std::to_string(p.upscale_mode)}, {"anisotropic_override", std::to_string(p.anisotropic)}}, {}});
    }
    s.options.push_back(std::move(profile));
    s.options.push_back(Names("ht_internal_resolution", Panel("Internal resolution"), Panel("Size the 3D scene is drawn at."),
                              {{0, "Same as the output"}, {1, "960 x 540"}, {2, "1280 x 720"}, {3, "1600 x 900"}, {4, "1920 x 1080"}, {5, "2560 x 1440"}, {6, "3840 x 2160"}}, true));
    // First which one, then its quality (Ian, 26/12/2026). They are the same setting as the anti-aliasing: they do its work too.
    Option upscaler{"upscaler", Tr("Upscaling", "Upscaling", "Upscaling"), Tr("Junta vários quadros: bordas lisas e, nos modos abaixo de nativo, mais FPS. A qualidade se escolhe na linha de baixo.", "Combines several frames: smooth edges and, below the native size, more FPS. Its quality is picked in the line below.", "Combina varios cuadros: bordes suaves y, por debajo del nativo, más FPS. La calidad se elige en la línea de abajo."), {}, true};
    upscaler.choices.push_back({Panel("Off"), {{"ht_antialiasing", std::to_string(image::kSmaa)}}, {}});
    for (const auto& [value, name] : {std::pair{image::kFsr, "AMD FSR 3.1"}, {image::kDlss, "NVIDIA DLSS"}, {image::kXess, "Intel XeSS"}})
      upscaler.choices.push_back({name, {{"ht_antialiasing", std::to_string(value)}}, Reason(image::Unavailable(value))});
    s.options.push_back(std::move(upscaler));
    s.options.push_back(Names("ht_upscale_mode", Tr("Qualidade do upscaling", "Upscaling quality", "Calidad del upscaling"), Panel("Anything but the native size draws the scene smaller."),
                              {{0, "Native size"}, {1, "Quality"}, {2, "Balanced"}, {3, "Performance"}, {4, "Ultra performance"}}, true));
    s.options.back().none = Tr("Sem upscaling", "No upscaling", "Sin upscaling");
    auto aa = Names("ht_antialiasing", Panel("Anti-aliasing"), Tr("SMAA quase não pesa. MSAA desenha cada borda com mais amostras. Com FSR, DLSS ou XeSS ligado, quem alisa as bordas é ele.", "SMAA is nearly free. MSAA draws every edge with more samples. With FSR, DLSS or XeSS on, that one smooths the edges.", "SMAA casi no pesa. MSAA dibuja cada borde con más muestras. Con FSR, DLSS o XeSS, ese suaviza los bordes."),
                    {{0, "Off"}, {1, "FXAA"}, {2, "SMAA"}, {3, "MSAA 2x"}, {4, "MSAA 4x"}}, true);
    aa.none = Tr("Pelo upscaling", "By the upscaling", "Por el upscaling");
    s.options.push_back(std::move(aa));
    s.options.push_back(Numbers("ht_image_sharpness", Tr("Nitidez", "Sharpness", "Nitidez"), Panel("0 leaves the picture as drawn."), 0, 10, 1, true));
    s.options.push_back(Names("ht_shadows", Panel("Shadows"), Panel("Light is the Xbox 360's size. High has sharper edges and uses more video memory."),
                              {{0, "Same as the internal resolution"}, {1, "Light"}, {2, "High"}}, true));
    s.options.push_back(Names("ht_draw_distance", Tr("Distância de visão", "Draw distance", "Distancia de visión"), Tr("De quão longe o cenário e os detalhes aparecem. Intermediária e Máxima usam mais a GPU.", "From how far the scenery and its details appear. Intermediate and Maximum use the GPU more.", "Desde qué distancia aparecen el escenario y sus detalles. Intermedia y Máxima usan más la GPU."),
                              {{0, "Original"}, {1, "Intermediate"}, {2, "Maximum"}}));
    s.options.push_back(Toggle("ht_hd_textures", Panel("HD textures"), Tr("Precisam ser baixadas uma vez no launcher.", "They are downloaded once, in the launcher.", "Se descargan una vez en el launcher."), true));
    s.options.push_back(Names("anisotropic_override", Panel("Anisotropic filtering"), Panel("Sharpens the track surface ahead of you. Nearly free, and the best value here."),
                              {{-1, "Game default (no override)"}, {0, "Off"}, {1, "1x"}, {2, "2x"}, {3, "4x"}, {4, "8x"}, {5, "16x"}}, true));
    s.Group(graphics, Panel("Graphics"));
    // Under the effects, as in the launcher (Ian, 27/12/2026).
    const auto moved = std::stable_partition(s.options.begin(), s.options.end(), [](const Option& o) { return o.id != "ht_antialiasing" && o.id != "ht_shadows" && o.id != "ht_draw_distance" && o.id != "anisotropic_override"; });
    s.Group(size_t(moved - s.options.begin()), Tr("Efeitos gráficos: imagem", "Graphics effects: image", "Efectos gráficos: imagen"));
    all.push_back(std::move(s));
  }
  {
    const auto rows = fx::MakeRows(GameText(), fx::SceneLines());
    const auto put = [](Section& s, const std::vector<fx::Row>& from, size_t split, const std::string& first, const std::string& second) {
      const size_t start = s.options.size();
      for (const auto& row : from) {
        Option option{row.id, row.text, row.help, {}};
        for (const auto& pick : row.picks) {
          Choice choice{pick.text, {}, {}, pick.cost};
          for (const auto& [name, value] : pick.writes) choice.writes[name] = std::to_string(value);
          option.choices.push_back(std::move(choice));
        }
        option.group = s.options.size() - start < split ? first : second;
        s.options.push_back(std::move(option));
      }
    };
    auto& video = all.front();
    const auto scene = Tr("Efeitos gráficos: cena", "Graphics effects: scene", "Efectos gráficos: escena"), lens = Tr("Efeitos gráficos: câmera", "Graphics effects: camera", "Efectos gráficos: cámara");
    put(video, rows.main, 7, scene, lens);
    Section more{"EffectsMore", Tr("Efeitos, um a um", "Effects, one by one", "Efectos, uno a uno"), Tr("O que os grupos de cima juntam, separado.", "What the groups above put together, apart.", "Lo que juntan los grupos de arriba, por separado."), {}};
    put(more, rows.more, 5, Tr("Cena", "Scene", "Escena"), Tr("Câmera", "Camera", "Cámara"));
    Section tracks{"EffectsTracks", Tr("Perfil por pista", "Preset for each track", "Perfil por pista"), Tr("Uma pista mais pesada pode ter um perfil só dela.", "A heavier track can have a preset of its own.", "Una pista más pesada puede tener su propio perfil."), {}};
    put(tracks, rows.tracks, 8, Tr("Pistas do jogo", "Tracks of the game", "Pistas del juego"), Tr("Pistas da DLC", "Tracks of the DLC", "Pistas del DLC"));
    const size_t links = video.options.size();
    for (const auto* s : {&more, &tracks}) video.options.push_back(Opens(s->id.c_str(), s->text, s->help, "Rw" + s->id));
    video.Group(links, Tr("Efeitos gráficos: detalhes", "Graphics effects: details", "Efectos gráficos: detalles"));
    all.push_back(std::move(more));
    all.push_back(std::move(tracks));
  }
  {
    Section s{"Audio", Tr("Som e idiomas", "Sound and languages", "Sonido e idiomas"), Tr("Idioma do jogo, volumes, legendas e unidades.", "Language of the game, volumes, subtitles and units.", "Idioma del juego, volúmenes, subtítulos y unidades."), {}};
    auto language = Names("user_language", Panel("Language"), Tr("Vale para o jogo inteiro: textos, legendas, menus e launcher.", "For the whole game: texts, subtitles, menus and launcher.", "Para todo el juego: textos, subtítulos, menús y launcher."),
                          {{1, "English"}, {9, "Português"}, {5, "Español"}, {4, "Français"}, {6, "Italiano"}, {3, "Deutsch"}, {2, "Japanese"}, {7, "Korean"}, {8, "Chinese (Traditional)"}, {17, "Chinese (Simplified)"}, {12, "Russian"}, {11, "Polski"}, {14, "Türkçe"}});
    for (auto& c : language.choices) { const auto& code = c.writes["user_language"]; c.writes["ht_ui_language"] = UiCode(std::atoi(code.c_str())); }
    s.options.push_back(std::move(language));
    all.push_back(std::move(s));
  }
  {
    Section s{"Controls", Panel("Input"), Tr("Botões na tela, teclas, mouse e comandos do jogo.", "Buttons on screen, keys, mouse and the commands of the game.", "Botones en pantalla, teclas, ratón y comandos del juego."), {}};
    s.options.push_back(Names("ht_button_icons", Panel("Buttons on screen"), Panel("Automatic follows the controller or the keyboard in use."),
                              {{0, "Automatic"}, {1, "Keyboard"}, {2, "PlayStation"}, {3, "Xbox / Steam"}, {4, "Nintendo Switch"}}));
    s.options.push_back(Toggle("mnk_mode", Panel("Mouse & keyboard mode"), Panel("Keyboard and mouse as a controller. Steering is all-or-nothing, so harsh for driving.")));
    {
      Option sense{"mnk_sensitivity", Panel("Mouse sensitivity"), Panel("Scales mouse movement into right-stick travel."), {}};
      for (int i = 1; i <= 20; ++i) {
        const auto value = std::to_string(i / 4) + "." + std::string(i % 4 == 0 ? "00" : i % 4 == 1 ? "25" : i % 4 == 2 ? "50" : "75");
        sense.choices.push_back({value, {{"mnk_sensitivity", value}}, {}});
      }
      s.options.push_back(std::move(sense));
    }
    {
      auto slot = Numbers("mnk_user_index", Panel("Controller slot"), Panel("Which of the four pad slots the keyboard occupies."), 0, 3, 1);
      for (int i = 0; i < 4; ++i) slot.choices[i].text = std::to_string(i + 1);
      s.options.push_back(std::move(slot));
    }
    s.options.push_back(Toggle("ht_auto_hide_cursor", Tr("Esconder cursor parado", "Hide idle cursor", "Ocultar cursor inactivo"), Tr("Mova o mouse para mostrar de novo.", "Move the mouse to show it again.", "Mueve el ratón para mostrarlo de nuevo.")));
    s.options.push_back(Toggle("guide_button", Tr("Botão Guia no jogo", "Guide button in game", "Botón Guía en el juego"), Panel("Lets the game see the Guide button of the controller.")));
    s.options.push_back(Opens("Keys", Tr("Teclas do teclado", "Keyboard keys", "Teclas del teclado"), Tr("Escolha a tecla de cada ação do teclado.", "Pick the keyboard key of each action.", "Elige la tecla de cada acción."), "RwKeys"));
    s.options.push_back(Opens("Pad", Tr("Comandos do controle", "Controller commands", "Comandos del mando"), Tr("Veja o que cada botão do controle faz.", "See what each button of the controller does.", "Mira qué hace cada botón del mando."), "Controls"));
    all.push_back(std::move(s));
  }
  {
    Section s{"Keys", Tr("Teclas do teclado", "Keyboard keys", "Teclas del teclado"), Tr("Escolha a tecla de cada ação do teclado.", "Pick the keyboard key of each action.", "Elige la tecla de cada acción."), {}};
    for (int i = 0; i < keys::kActionCount; ++i) {
      const auto& action = keys::kActions[i];
      Option key{action.cvar, GameText()(action.pt, action.en, action.es), Tr("Aperte aceitar e depois a tecla nova. Esc cancela. Se outra ação usava essa tecla, as duas trocam.", "Press accept and then the new key. Esc cancels. If another action used it, the two swap.", "Pulsa aceptar y luego la tecla nueva. Esc cancela. Si otra acción la usaba, las dos se intercambian."), {{"", {}, {}}}};
      key.key = i;
      key.group = i < 8 ? Tr("Direção", "Driving", "Conducción") : Tr("Botões", "Buttons", "Botones");
      s.options.push_back(std::move(key));
    }
    all.push_back(std::move(s));
  }
  {  // opened from the screen of the achievements
    Section s{"Achieve", Tr("Opções de conquistas", "Achievement options", "Opciones de logros"), mode::Reworked()
                  ? Tr("Avisos, som e prêmios das conquistas.", "Notices, sound and prizes of the achievements.", "Avisos, sonido y premios de los logros.")
                  : Tr("Avisos e som das conquistas.", "Notices and sound of the achievements.", "Avisos y sonido de los logros."), {}};
    s.options.push_back(Toggle("ht_achievement_notice", Panel("Achievement notices"), Panel("Shown during play when the game unlocks one.")));
    s.options.push_back(Toggle("ht_achievement_sound", Panel("Achievement sound"), Panel("A short chime with the notice.")));
    if (mode::Reworked()) s.options.push_back(Toggle("ht_achievement_rewards", Panel("Achievement prizes"), Panel("Each achievement pays credits; the hardest, upgrade points too.")));
    all.push_back(std::move(s));
  }
  {
    Section s{"Game", Tr("Jogo e trapaças", "Game and cheats", "Juego y trucos"), Tr("Nomes dos jogadores, nitro, pinturas, créditos e abertura.", "Player names, boost, skins, credits and intro.", "Nombres de los jugadores, nitro, pinturas, créditos e introducción."), {}};
    for (int i = 0; i < players::kCount; ++i) {
      auto name = Opens(("player" + std::to_string(i + 1)).c_str(), Tr("Jogador ", "Player ", "Jugador ") + std::to_string(i + 1),
                        Tr("Aperte ACEITAR para digitar o nome mostrado na tela dividida.", "Press ACCEPT to type the name shown in split screen.", "Pulsa ACEPTAR para escribir el nombre que se ve en la pantalla dividida."), "RwPlayer");
      name.player = i;
      s.options.push_back(std::move(name));
    }
    s.Group(0, Tr("Nomes dos jogadores", "Player names", "Nombres de los jugadores"));
    if (!mode::Reworked()) {  // what the other players' games know nothing about is in Reworked: no LAN there
      s.options.push_back(Toggle("ht_lan_play", Tr("Jogar em rede local", "LAN play", "Juego en red local"),
                                 Tr("Multijogador abre também as partidas da rede local ou de uma VPN. Desligado, vai direto para a tela dividida.", "Multiplayer also opens the matches of the local network or a VPN. Off, it goes straight to split screen.", "Multijugador abre también las partidas de la red local o de una VPN. Apagado, va directo a la pantalla dividida."), true));
      s.Group(players::kCount, Tr("Rede local", "Local network", "Red local"));
    }
    const size_t cheats = s.options.size();
    s.options.push_back(Toggle("ht_cheat_boost", Panel("Infinite boost"), Panel("The boost tank never empties. Works at once, even during a race.")));
    s.options.push_back(Toggle("ht_cheat_skins", Panel("All boat skins"), Panel("Every skin of every boat can be picked. Turn it on before opening the boat screen.")));
    s.options.push_back(Toggle("ht_cheat_specials", Panel("Buy the special skins"), Panel("Skins that need a special feat can also be bought with credits. They cost more than the common ones.")));
    s.options.push_back(Toggle("ht_cheat_credits", Panel("Double credits"), Panel("Every prize in credits pays twice. Works from the next race on.")));
    s.options.push_back(Toggle("ht_cheat_intro", Panel("Skip the intro"), Panel("The game opens straight at the title, without the logos of the companies.")));
    const std::pair<const char*, const char*> notes[] = {{"ht_cheat_boost", "Your boost tank stays full."}, {"ht_cheat_skins", "Opens every skin of every boat."}, {"ht_cheat_specials", "Skins from feats can be bought with credits."},
                                                         {"ht_cheat_credits", "Every credit prize pays twice."}, {"ht_cheat_intro", "Opens at the title, without the logos."}};
    const size_t news = s.options.size();
    if (mode::Reworked()) s.options.push_back(Toggle("ht_daily_challenge", Tr("Desafio do dia", "Daily challenge", "Reto del día"), Tr("Mostra no menu principal um desafio por dia, com prêmio em créditos.", "Shows a challenge a day in the main menu, with a prize in credits.", "Muestra en el menú principal un reto al día, con premio en créditos.")));
    s.options.push_back(Toggle("ht_new_boat_notice", Tr("Aviso de barco novo", "New boat notice", "Aviso de lancha nueva"), Tr("Põe um sinal dourado no botão Reworked quando chega um barco novo no site.", "Puts a gold mark on the Reworked button when the site gets a new boat.", "Pone una señal dorada en el botón Reworked cuando llega una lancha nueva al sitio.")));
    for (auto& o : s.options) for (const auto& [id, note] : notes) if (o.id == id) o.note = Panel(note);
    s.Group(cheats, Tr("Trapaças", "Cheats", "Trucos"));
    s.Group(news, Tr("Avisos", "Notices", "Avisos"));
    all.push_back(std::move(s));
  }
  // Of the picture, all change with the game open; what only the start reads (the language) says so.
  for (auto& o : all.front().options) if (o.id != "ht_aspect" && std::exchange(o.next_start, false)) o.settle = true;
  // A setting this build does not have (or cannot change while it runs) leaves the menu instead of doing nothing.
  for (auto& s : all)
    std::erase_if(s.options, [](const Option& o) {
      for (const auto& c : o.choices)
        for (const auto& [name, value] : c.writes)
          if (const auto* e = Entry(name); !e || e->lifecycle == rex::cvar::Lifecycle::kInitOnly) {
            REXLOG_WARN("[ht-menu] {} is not available in this build", name);
            return true;
          }
      return false;
    });
  std::erase_if(all, [](const Section& s) { return s.options.empty(); });
  return all;
}

// What the host does for the menu; set once by main.cpp.
struct Host {
  std::filesystem::path config, settings;       // hydrothunder.toml and the folder of the launcher
  std::function<void(const std::string&)> changed;  // a setting was applied while the game runs
  std::function<void()> restart;
  std::function<void()> window;    // the screen mode, the size or the monitor changed
  std::function<void(bool)> boats;  // shows, or takes away, the pictures of the tab of the mods
  std::function<bool()> picture;   // gives the renderer the settings of now; false while it is busy with the last ones
};

// Used from the thread of the game and, for the key capture, from the one of the window.
class Model {
 public:
  Host host;
  std::atomic<bool> boats_changed = false;  // the mods in the folder are not the ones the game came up with
  void Open() {
    std::lock_guard lock(mutex_);
    if (sections_.empty()) sections_ = Build();
  }
  void Rebuild() {
    std::lock_guard lock(mutex_);
    sections_ = Build();
    ++generation;
  }
  const std::vector<Section>& Sections() { Open(); return sections_; }
  const Section* FindSection(std::string_view id) {
    for (const auto& s : Sections()) if (s.id == id) return &s;
    return nullptr;
  }
  const Option* Find(std::string_view id) {
    for (const auto& s : Sections())
      for (const auto& o : s.options) if (o.id == id) return &o;
    return nullptr;
  }
  std::string Get(const std::string& name) const {
    if (const auto it = pending_.find(name); it != pending_.end()) return it->second;
    return Kept(name);
  }
  bool Upscaling() const { return image::Temporal(std::atoi(Get("ht_antialiasing").c_str())); }
  // Why nothing can be picked in this one now.
  std::string Blocked(const Option& option) const {
    return option.id == "ht_upscale_mode" && !Upscaling() ? Tr("Ligue antes FSR, DLSS ou XeSS em Upscaling, na linha de cima.", "First turn on FSR, DLSS or XeSS in Upscaling, in the line above.", "Activa antes FSR, DLSS o XeSS en Upscaling, en la línea de arriba.") : "";
  }
  // The choice in use, or the number of choices when the values are the player's own.
  int Current(const Option& option) const {
    if (option.key >= 0 || !option.screen.empty()) return 0;
    if (option.id == "upscaler" && !Upscaling()) return 0;  // whatever the anti-aliasing is
    if (!Blocked(option).empty()) return int(option.choices.size());
    for (size_t i = 0; i < option.choices.size(); ++i) {
      bool same = !option.choices[i].writes.empty();
      for (const auto& [name, value] : option.choices[i].writes) same &= Same(Get(name), value) || name == "video_mode_refresh_rate" || name == "vsync" || name == "window_width" || name == "window_height" || name == "ht_ui_language";
      if (option.id == "display_mode" && i == 0) same = Get("ht_game_fullscreen") != "true";
      if (same) return int(i);
    }
    return int(option.choices.size());
  }
  bool Pick(const Option& option, int index) {
    if (index < 0 || index >= int(option.choices.size()) || !option.choices[index].unavailable.empty() || !Blocked(option).empty()) return false;
    if (option.id == "upscaler" && !index && !Upscaling()) return true;  // off already: the anti-aliasing stays
    for (const auto& [name, value] : option.choices[index].writes) Put(name, value);
    if (option.settle) picked_at_ = std::chrono::steady_clock::now();
    else if (!option.next_start) UseNow(option);
    ++generation;
    return true;
  }
  // What was typed for a player, in use and saved at once; empty gives "Player N" back.
  void Name(int player, const std::string& typed) {
    const std::string cvar = players::Cvar(player), name = players::Effective(player, typed);
    if (Get(cvar) == name) return;
    touched_ = true;
    pending_[cvar] = name;
    for (const auto& s : sections_) for (const auto& o : s.options) if (o.player == player) UseNow(o);
    ++generation;
  }
  // Something the menus remember that is in no list.
  void Remember(const std::string& cvar, const std::string& value) {
    if (Get(cvar) == value) return;
    rex::cvar::SetFlagByName(cvar, value);
    unsaved_[cvar] = Written(cvar, value);
    SaveSoon();
  }
  std::string NameOf(int player) const { return players::Effective(player, Get(players::Cvar(player))); }
  bool Changed(const Option& option) const {
    if (option.key >= 0) return pending_.count(keys::kActions[option.key].cvar) != 0;
    for (const auto& choice : option.choices)
      for (const auto& [name, value] : choice.writes) if (pending_.count(name)) return true;
    return false;
  }
  bool Pending() const { return !pending_.empty(); }
  // It was changed, and what the game runs with is still the old value.
  bool Waits(const Option& option) const {
    if (!option.next_start || option.id == "profile") return false;
    for (const auto& choice : option.choices)
      for (const auto& [name, value] : choice.writes) if (const auto it = pending_.find(name); it != pending_.end() ? !Same(it->second, rex::cvar::GetFlagByName(name)) : saved_.count(name) != 0) return true;
    return false;
  }
  // Something was changed since the last time this was asked.
  bool TakeTouched() { return touched_.exchange(false); }
  // To ask about the restart: once for each set of changes, not again when the same ones go on waiting.
  bool AskRestart() {
    std::string now;
    if (!Waiting().empty()) for (const auto& [name, value] : saved_) now += name + "=" + value + "\n";
    return std::exchange(asked_, now) != now && !now.empty();
  }
  void Discard() { pending_.clear(); ++generation; }
  void Defaults(const Section& section) {
    for (const auto& option : section.options) {
      if (option.key >= 0) {
        const auto quoted = keys::Value(keys::Defaults(), option.key);
        Put(keys::kActions[option.key].cvar, quoted.substr(1, quoted.size() - 2));
        UseNow(option);
        continue;
      }
      if (option.id == "user_language") continue;  // nobody asks for another language that way
      std::set<std::string> names;
      for (const auto& choice : option.choices) for (const auto& [name, value] : choice.writes) names.insert(name);
      for (const auto& name : names) {
        const auto* entry = Entry(name);
        // The package ships another value for these.
        const std::string value = name == "mnk_mode" ? "true" : name == "anisotropic_override" ? "5" : name == "window_width" ? "1280" : name == "window_height" ? "720" : entry->default_value;
        Put(name, value);
      }
      if (!option.next_start && !option.settle) UseNow(option);
    }
    picked_at_ = std::chrono::steady_clock::now();
    ++generation;
  }
  // The choices of the picture go in use together. The old values of the risky ones are kept until the player confirms.
  void Settle() {
    picked_at_ = {};
    bool any = false, window = false;
    std::string old;
    for (const auto& s : sections_) for (const auto& o : s.options) {
      if (!o.settle || !Changed(o)) continue;
      any = true;
      if (!o.risky) continue;
      window = true;
      for (const auto& name : Names(o)) old += name + "=" + InUse(name) + "\n";
    }
    if (!any) return;
    try { if (!old.empty()) KeepOld(old); } catch (const std::exception& error) { REXLOG_WARN("[ht-menu] {}", error.what()); }
    for (const auto& s : sections_) for (const auto& o : s.options) if (o.settle) UseNow(o);
    if (window && OnTrial()) {
      std::ifstream in(TrialFile());
      bool same = true;
      for (std::string line; std::getline(in, line);)
        if (const auto equal = line.find('='); equal != std::string::npos && line[0] != '#') same &= Same(InUse(line.substr(0, equal)), line.substr(equal + 1));
      in.close();
      if (same) Confirm();  // back to the mode of before: nothing to try
    }
    if (window && host.window) host.window();
    picture_ = true;
    ++generation;
  }
  // From the window's thread: it is where it was asked to be.
  void WindowReady() { picture_ = true; }
  // What is pending goes to the file; the next start reads it.
  bool Apply() {
    Settle();
    if (pending_.empty()) return true;
    SaveSoon();
    disk::Files().Flush(std::chrono::seconds(3));  // one at a time on the file
    ConfigEdit edit(host.config);
    for (const auto& [name, value] : pending_) {
      if (!Entry(name)) continue;
      edit.Set(name, Written(name, value));
    }
    try {
      edit.Commit();
    } catch (const std::exception& error) {
      REXLOG_ERROR("[ht-menu] {}", error.what());
      return false;
    }
    for (const auto& [name, value] : std::exchange(pending_, {})) {
      if (Same(rex::cvar::GetFlagByName(name), value)) saved_.erase(name); else saved_[name] = value;
      REXLOG_INFO("[ht-menu] {} = {} from the next start on", name, value);
    }
    ++generation;
    return true;
  }
  // The options that wait: chosen now, or saved for the next start.
  std::vector<std::string> Waiting() {
    std::vector<std::string> names;
    for (const auto& s : Sections()) for (const auto& o : s.options) if (Waits(o)) names.push_back(o.text);
    if (boats_changed) names.push_back("Mods");
    return names;
  }
  // The changes already in use go to the file, away from the game's thread.
  void SaveSoon() {
    if (unsaved_.empty()) return;
    disk::Files().Do([file = host.config, values = std::exchange(unsaved_, {})] {
      try {
        ConfigEdit edit(file);
        for (const auto& [name, value] : values) edit.Set(name, value);
        edit.Commit();
        return true;
      } catch (const std::exception& error) { REXLOG_WARN("[ht-menu] {}", error.what()); return false; }
    });
  }

  // --- a new screen mode has to be confirmed, or the old one comes back ---
  std::filesystem::path TrialFile() const { return host.settings / "video-anterior.txt"; }
  bool OnTrial() const { std::error_code ec; return !host.settings.empty() && std::filesystem::exists(TrialFile(), ec); }
  void Confirm() { std::error_code ec; std::filesystem::remove(TrialFile(), ec); trial_until_ = {}; }
  void StartTrial() { trial_until_ = std::chrono::steady_clock::now() + std::chrono::seconds(20); }
  bool TrialExpired() const { return trial_until_ != std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now() > trial_until_; }
  int TrialSeconds() const {
    const auto left = std::chrono::duration_cast<std::chrono::seconds>(trial_until_ - std::chrono::steady_clock::now()).count();
    return int(std::clamp<long long>(left + 1, 0, 20));
  }
  // The old mode comes back at once.
  void Revert() {
    std::ifstream in(TrialFile());
    for (std::string line; std::getline(in, line);)
      if (const auto equal = line.find('='); equal != std::string::npos && line[0] != '#' && Entry(line.substr(0, equal))) Put(line.substr(0, equal), line.substr(equal + 1));
    in.close();
    Settle();
    Confirm();
  }
  // Also used while the program starts: a trial that never reached the menu goes back by itself.
  static bool RevertFile(const std::filesystem::path& config, const std::filesystem::path& trial) {
    std::ifstream in(trial);
    std::string line;
    ConfigEdit edit(config);
    bool any = false;
    while (std::getline(in, line)) {
      const auto equal = line.find('=');
      if (equal == std::string::npos || line[0] == '#') continue;
      const auto name = line.substr(0, equal), value = line.substr(equal + 1);
      const auto* entry = Entry(name);
      if (!entry) continue;
      edit.Set(name, entry->type == rex::cvar::FlagType::String ? Quoted(value) : value);
      rex::cvar::SetFlagByName(name, value);
      any = true;
    }
    in.close();
    if (any) edit.Commit();
    std::error_code ec;
    std::filesystem::remove(trial, ec);
    return any;
  }
  // First start with the new mode: marked. A second start that still finds the mark means the menu was never reached.
  static bool CheckStart(const std::filesystem::path& config, const std::filesystem::path& settings) {
    const auto file = settings / "video-anterior.txt";
    std::ifstream in(file);
    if (!in) return false;
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    in.close();
    if (text.rfind("#1", 0) == 0) return RevertFile(config, file);
    std::ofstream(file, std::ios::trunc) << "#1\n" << text;
    return false;
  }

  // --- keyboard keys ---
  std::string KeyText(int action) const {
    if (capture_ == action) return Tr("Aperte a tecla...", "Press the key...", "Pulsa la tecla...");
    const auto binds = Binds();
    std::string text;
    for (const auto& key : binds[action]) if (!key.empty()) text += (text.empty() ? "" : "  /  ") + keys::Label(key, std::atoi(GameText()("0", "1", "2")));
    return text.empty() ? "-" : text;
  }
  bool Capturing() const { return capture_ >= 0 || std::chrono::steady_clock::now() < quiet_until_; }
  void Capture(int action) { capture_until_ = std::chrono::steady_clock::now() + std::chrono::seconds(8); capture_ = action; ++generation; }
  // Without a keyboard nobody could leave the question.
  void Tick() {
    const auto now = std::chrono::steady_clock::now();
    if (capture_ >= 0 && now > capture_until_) Key("");
    if (keys_changed_.exchange(false)) { for (const auto& s : sections_) for (const auto& o : s.options) if (o.key >= 0) UseNow(o); ++generation; }
    if (picked_at_ != std::chrono::steady_clock::time_point{} && now - picked_at_ > std::chrono::milliseconds(600)) Settle();
    if (picture_.exchange(false) && host.picture && !host.picture()) picture_ = true;
    TellGeneration();
    if (!unsaved_.empty() && now - changed_at_ > std::chrono::milliseconds(800)) SaveSoon();
  }
  // From the window: a key went down. Empty name: cancelled.
  void Key(const std::string& name) {
    if (capture_ < 0) return;
    if (!name.empty()) {
      auto binds = Binds();
      keys::Assign(binds, capture_, 0, name);
      for (int i = 0; i < keys::kActionCount; ++i) {
        const auto quoted = keys::Value(binds, i);
        Put(keys::kActions[i].cvar, quoted.substr(1, quoted.size() - 2));
      }
      keys_changed_ = true;  // put in use by Tick(), on the thread of the game
    }
    quiet_until_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
    capture_ = -1;
    ++generation;
  }

  std::atomic<unsigned> generation{1};

 private:
  static bool Same(const std::string& a, const std::string& b) {
    if (a == b) return true;
    char *ea, *eb;
    const double x = std::strtod(a.c_str(), &ea), y = std::strtod(b.c_str(), &eb);
    return !a.empty() && !b.empty() && !*ea && !*eb && x == y;
  }
  static std::string Quoted(const std::string& value) {
    std::string out = "\"";
    for (char c : value) { if (c == '\\' || c == '"') out += '\\'; out += c; }
    return out + '"';
  }
  keys::Binds Binds() const {
    std::array<std::string, keys::kActionCount> values;
    for (int i = 0; i < keys::kActionCount; ++i) {
      values[i] = Get(keys::kActions[i].cvar);
      if (values[i].empty()) values[i] = keys::kActions[i].fallback;
    }
    return keys::Parse(values);
  }
  static std::string Written(const std::string& name, const std::string& value) {
    const auto* entry = Entry(name);
    return entry && entry->type == rex::cvar::FlagType::String ? Quoted(value) : value;
  }
  std::string Kept(const std::string& name) const {
    const auto it = saved_.find(name);
    return it != saved_.end() ? it->second : rex::cvar::GetFlagByName(name);
  }
  void Put(const std::string& name, const std::string& value) {
    if (!Same(Get(name), value)) touched_ = true;
    if (Same(Kept(name), value)) pending_.erase(name);
    else pending_[name] = value;
  }
  static std::set<std::string> Names(const Option& option) {
    std::set<std::string> names;
    if (option.key >= 0) names.insert(keys::kActions[option.key].cvar);
    if (option.player >= 0) names.insert(players::Cvar(option.player));
    for (const auto& c : option.choices) for (const auto& [name, value] : c.writes) names.insert(name);
    return names;
  }
  // The window's cvars hold what was made of the player's choice: the choice itself is in ours.
  static std::string InUse(const std::string& name) {
    if (name == "fullscreen") return rex::cvar::GetFlagByName("ht_game_fullscreen");
    if (name == "window_width" || name == "window_height") {
      const int width = std::max(image::Number("ht_output_width"), 960);
      return std::to_string(name == "window_width" ? width : width * 9 / 16);
    }
    return rex::cvar::GetFlagByName(name);
  }
  void UseNow(const Option& option) {
    for (const auto& name : Names(option)) {
      const auto it = pending_.find(name);
      if (it == pending_.end()) continue;
      const auto value = it->second;
      pending_.erase(it);
      if (name != "fullscreen") rex::cvar::SetFlagByName(name, value);  // that one from the thread of the window
      unsaved_[name] = Written(name, value);
      changed_at_ = std::chrono::steady_clock::now();
      REXLOG_INFO("[ht-menu] {} = {}", name, value);
      if (host.changed) host.changed(name);
    }
  }
  void KeepOld(const std::string& text) {
    if (OnTrial()) return;  // the oldest one is the last confirmed
    std::ofstream out(TrialFile(), std::ios::trunc);
    out << text;
    out.flush();
    if (!out) throw std::runtime_error("Could not keep the old screen mode.");
  }
  std::vector<Section> sections_;
  Values pending_, saved_, unsaved_;  // the last one as written in the file
  std::atomic<bool> keys_changed_{false}, touched_{false};
  std::string asked_;
  std::chrono::steady_clock::time_point picked_at_{};
  std::atomic<bool> picture_ = false;  // the renderer has to be told
  std::chrono::steady_clock::time_point changed_at_{};
  std::atomic<int> capture_{-1};
  std::chrono::steady_clock::time_point quiet_until_{}, trial_until_{}, capture_until_{};
  std::mutex mutex_;
};
inline Model& Menu() { static Model model; return model; }
}  // namespace ht::options
