#pragma once
// Enhanced Graphics as the player sees it: the settings, the presets, what each choice costs, and how the renderer is
// told. The launcher and the menu of the game draw the same rows from here. Only Reworked has them: Original never
// changes its picture. Everything starts off.
#include <rex/cvar.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "ht_image_options.h"
#include "ht_mode.h"
#include "ht_ui_text.h"

namespace ht::fx {
enum Id { kLight, kShadows, kOcclusion, kWater, kCaustics, kShore, kFog, kShafts, kBloom, kTone, kExposure, kVignette, kMotion, kGrain, kAberration, kIdCount };
struct Effect {
  const char* cvar;
  const char* native;      // of the renderer, after native_x_renderer_fx_
  int levels;              // besides off
  int value[4];            // what the renderer gets at each level
  float gpu[4];            // measured: more GPU time than the same frame without it, percent (docs/ENHANCED-GRAPHICS-ROTEIRO.md)
  float bytes[4];          // video memory for each pixel of the internal resolution
};
inline constexpr Effect kEffects[kIdCount] = {
#include "ht_fx_costs.inc"
};
inline constexpr float kPostBytes = 4;  // the copy of the picture that all of the second half share
inline bool Post(int id) { return id == kShafts || id >= kBloom; }
inline bool Lens(int id) { return id == kTone || id == kExposure || id == kVignette || id == kGrain || id == kAberration; }
inline bool Surface(int id) { return id == kLight || id == kShadows || id == kCaustics || id == kShore || id == kFog; }
inline constexpr float kSurfaceGpu = 6, kLensGpu = 1;  // what those share, once
// The surfaces in memory: -1 none yet, 0 the game's own shaders, 1 ours. An effect of theirs turned on waits for a track.
inline int& Surfaces() { static int loaded = -1; return loaded; }
inline int& Waters() { static int loaded = -1; return loaded; }  // the same of the water's, which also gives the camera to two others
inline bool OnWater(int id) { return id == kWater || id == kShafts || id == kMotion; }

using Levels = std::array<int, kIdCount>;
enum Preset { kOriginal, kHandheld, kLow, kMedium, kHigh, kUltra, kCinema, kPresets };
//                                     light shadow occl water caust shore fog shafts bloom tone expo vign motion grain aberr
inline constexpr Levels kPresetLevels[kPresets] = {{},
                                       {0,    0,    0,   1,    0,    1,   1,   0,     0,    1,   0,   0,   0,     0,    0},
                                       {1,    1,    0,   1,    0,    1,   1,   0,     1,    1,   0,   0,   0,     0,    0},
                                       {1,    1,    1,   1,    1,    1,   1,   1,     1,    1,   0,   0,   0,     0,    0},
                                       {2,    2,    2,   2,    2,    1,   2,   2,     2,    1,   1,   0,   0,     0,    0},
                                       {2,    2,    3,   2,    2,    1,   2,   3,     2,    1,   1,   1,   1,     0,    0},
                                       {2,    2,    3,   2,    2,    1,   2,   3,     3,    2,   1,   2,   1,     0,    0}};
inline int Match(const Levels& now) {
  for (int i = 0; i < kPresets; ++i) if (kPresetLevels[i] == now) return i;
  return kPresets;
}
// The preset that looks the most like these levels: whose picture the launcher shows.
inline int Nearest(const Levels& now) {
  int best = 0, least = 1 << 20;
  for (int p = 0; p < kPresets; ++p) {
    int apart = 0;
    for (int i = 0; i < kIdCount; ++i) apart += std::abs(kPresetLevels[p][i] - now[i]) * 4 / std::max(kEffects[i].levels, 1);
    if (apart < least) least = apart, best = p;
  }
  return best;
}
inline Levels Chosen() {
  Levels now{};
  for (int i = 0; i < kIdCount; ++i) now[i] = std::clamp(image::Number(kEffects[i].cvar), 0, kEffects[i].levels);
  return now;
}

inline constexpr const char* kColors = "ht_fx_colors";  // the colours: of no preset, the same with all of them

struct Track { const char *name, *cvar, *pt, *en, *es; };  // the game's name of the track and the setting of ours
inline constexpr Track kTracks[] = {
    {"Hydroelectric", "ht_fx_track_hydroelectric", "Lago Powell", "Lake Powell", "Lago Powell"},
    {"Tropical", "ht_fx_track_tropical", "Ilha dos Monstros", "Monster Island", "Isla de los Monstruos"},
    {"Stadium", "ht_fx_track_stadium", "Taça Tsunami", "Tsunami Bowl", "Copa Tsunami"},
    {"Asgard", "ht_fx_track_asgard", "Invasão de Asgard", "Storming Asgard", "Asalto a Asgard"},
    {"Area51", "ht_fx_track_area51", "Área 51", "Area 51", "Área 51"},
    {"Sewers", "ht_fx_track_sewers", "Esgotos de Paris", "Paris Sewers", "Alcantarillas de París"},
    {"Babylon", "ht_fx_track_babylon", "Babilônia Perdida", "Lost Babylon", "Babilonia Perdida"},
    {"City", "ht_fx_track_city", "Rio de Seul", "Seoul Stream", "Río de Seúl"},
    {"Pack01Track01", "ht_fx_track_dlc1", "Triângulo das Bermudas", "Bermuda Triangle", "Triángulo de las Bermudas"},
    {"Pack01Track02", "ht_fx_track_dlc2", "Castelo Von Boom", "Castle Von Boom", "Castillo Von Boom"},
    {"Pack01Track03", "ht_fx_track_dlc3", "Atlântida", "Atlantis", "Atlántida"}};

// ---- the rows ----------------------------------------------------------------------------------------------------
struct Pick { std::string text; std::vector<std::pair<std::string, int>> writes; std::string cost; };
struct Row { std::string id, text, help; std::vector<Pick> picks; };

using Words = std::function<const char*(const char* pt, const char* en, const char* es)>;
inline int SceneLines() { return image::Lines(image::Number("ht_internal_resolution"), std::max(image::Number("ht_output_width"), 960) * 9 / 16); }
inline std::string Cost(const std::vector<std::pair<int, int>>& levels, double lines, const Words& tr) {  // {effect, level}
  float gpu = 0, bytes = 0;
  bool post = false, lens = false, surface = false, water = false, any = false;
  for (const auto& [id, level] : levels) {
    gpu += kEffects[id].gpu[level];
    bytes += kEffects[id].bytes[level];
    post |= level && Post(id);
    lens |= level && Lens(id);
    surface |= level && Surface(id);
    water |= level && OnWater(id);
    any |= level != 0;
  }
  gpu += lens * kLensGpu + surface * kSurfaceGpu;
  const int mb = int(std::ceil((bytes + (post ? kPostBytes : 0)) * lines * lines * 16 / 9 / 1048576));
  const char* load = !any ? tr("nenhum", "none", "ninguno") : gpu < 0.5f ? tr("mínimo", "minimal", "mínimo") : gpu < 4 ? tr("baixo", "low", "bajo") : gpu < 10 ? tr("médio", "medium", "medio")
                     : gpu < 20 ? tr("alto", "high", "alto") : tr("muito alto", "very high", "muy alto");
  std::string text = std::string("GPU: ") + load;
  if (gpu >= 0.5f) text += " (+" + std::to_string(int(std::lround(gpu))) + "%)";
  text += std::string(" · CPU: ") + tr("nenhum", "none", "ninguno");
  text += " · VRAM: " + (mb ? "+" + std::to_string(mb) + " MB" : std::string(tr("nenhum", "none", "ninguno")));
  if ((surface && Surfaces() == 0) || (water && Waters() == 0)) text += tr(". Aparece na próxima pista que abrir.", ". Appears on the next track that opens.", ". Aparece en la próxima pista que se abra.");
  return text;
}
inline std::string PresetName(int preset, const Words& tr) {
  switch (preset) {
    case kOriginal: return "Original";
    case kHandheld: return tr("Portátil", "Handheld", "Portátil");
    case kLow: return tr("Baixo", "Low", "Bajo");
    case kMedium: return tr("Médio", "Medium", "Medio");
    case kHigh: return tr("Alto", "High", "Alto");
    case kUltra: return "Ultra";
    case kCinema: return tr("Cinemático", "Cinematic", "Cinemático");
  }
  return tr("Personalizado", "Custom", "Personalizado");
}

struct Rows { std::vector<Row> main, more, tracks; };
inline Rows MakeRows(const Words& tr, int lines) {
  const auto Make = [&](std::string text, const std::vector<std::pair<int, int>>& levels) {
    Pick pick{std::move(text), {}, Cost(levels, lines, tr)};
    for (const auto& [id, level] : levels) pick.writes.push_back({kEffects[id].cvar, level});
    return pick;
  };
  const std::string off = tr("Do jogo", "The game's", "Del juego"), no = tr("Não", "Off", "No"), low = tr("Baixo", "Low", "Bajo"), medium = tr("Médio", "Medium", "Medio"), high = tr("Alto", "High", "Alto"),
                    yes = tr("Sim", "On", "Sí"), soft = tr("Leve", "Light", "Leve"), strong = tr("Forte", "Strong", "Fuerte");
  Rows rows;
  Row preset{"fx_preset", tr("Perfil dos efeitos", "Effects preset", "Perfil de efectos"), tr("Ajusta todos os efeitos de uma vez. Original é a imagem do jogo, sem mudança nenhuma.", "Sets all the effects at once. Original is the picture of the game, with no change at all.", "Ajusta todos los efectos a la vez. Original es la imagen del juego, sin ningún cambio."), {}};
  for (int p = 0; p < kPresets; ++p) {
    std::vector<std::pair<int, int>> all;
    for (int i = 0; i < kIdCount; ++i) all.push_back({i, kPresetLevels[p][i]});
    preset.picks.push_back(Make(PresetName(p, tr), all));
  }
  rows.main.push_back(std::move(preset));
  rows.main.push_back({kColors, tr("Cores", "Colours", "Colores"), tr("Do jogo mantém a saturação original em qualquer perfil. Mais vivas deixa as cores mais fortes, também igual em todos.", "The game's keeps the original saturation with any preset. Livelier makes the colours stronger, also the same with all of them.", "Del juego conserva la saturación original con cualquier perfil. Más vivos hace los colores más fuertes, también igual en todos."),
                       {{off, {{kColors, 0}}, ""}, {tr("Mais vivas", "Livelier", "Más vivos"), {{kColors, 1}}, ""}}});
  const auto add = [&](std::vector<Row>& to, const char* id, const char* text, const char* help, std::vector<Pick> picks) { to.push_back({id, text, help, std::move(picks)}); };
  // One effect by itself: its row has the name of its setting.
  const auto one = [&](std::vector<Row>& to, int id, const char* text, const char* help, std::vector<std::string> names) {
    std::vector<Pick> picks;
    for (int i = 0; i < int(names.size()); ++i) picks.push_back(Make(names[i], {{id, i}}));
    to.push_back({kEffects[id].cvar, text, help, std::move(picks)});
  };
  one(rows.main, kLight, tr("Iluminação e materiais", "Lighting and materials", "Iluminación y materiales"),
      tr("Médio: brilhos e reflexos conforme o ângulo. Alto: também relevo, pedra molhada, verniz nos barcos e lâmpadas mais fortes.", "Medium: highlights and reflections by angle. High: also relief, wet rock, varnish on the boats and stronger lamps.", "Medio: brillos y reflejos según el ángulo. Alto: también relieve, roca mojada, barniz en las lanchas y lámparas más fuertes."), {off, medium, high});
  one(rows.main, kShadows, tr("Suavidade das sombras", "Shadow softness", "Suavidad de las sombras"),
      tr("Sombras do sol com borda macia, sem degraus.", "Shadows of the sun with a soft edge, without steps.", "Sombras del sol con borde suave, sin escalones."), {off, medium, high});
  one(rows.main, kOcclusion, tr("Oclusão de ambiente", "Ambient occlusion", "Oclusión ambiental"),
      tr("Escurece cantos e encontros de superfícies, no lugar da oclusão do jogo.", "Darkens corners and where surfaces meet, in place of the game's own.", "Oscurece esquinas y uniones de superficies, en lugar de la del juego."), {off, low, medium, high});
  add(rows.main, "fx_water_all", tr("Água", "Water", "Agua"), tr("Ondulação, brilho do sol, luz através das ondas, reflexos dançando e margem molhada.", "Ripples, glint of the sun, light through the waves, dancing reflections and wet shores.", "Ondas, brillo del sol, luz a través de las olas, reflejos y orillas mojadas."),
      {Make(off, {{kWater, 0}, {kCaustics, 0}, {kShore, 0}}), Make(low, {{kWater, 1}, {kCaustics, 0}, {kShore, 1}}), Make(medium, {{kWater, 1}, {kCaustics, 1}, {kShore, 1}}), Make(high, {{kWater, 2}, {kCaustics, 2}, {kShore, 1}})});
  add(rows.main, "fx_air", tr("Névoa e raios de sol", "Fog and sun shafts", "Niebla y rayos de sol"), tr("Névoa que segue a altura e o sol, e raios de luz quando ele aparece.", "Fog that follows height and the sun, and shafts of light when it is in view.", "Niebla según la altura y el sol, y rayos de luz cuando aparece."),
      {Make(off, {{kFog, 0}, {kShafts, 0}}), Make(low, {{kFog, 1}, {kShafts, 0}}), Make(medium, {{kFog, 1}, {kShafts, 1}}), Make(high, {{kFog, 2}, {kShafts, 2}}), Make("Ultra", {{kFog, 2}, {kShafts, 3}})});
  add(rows.main, "fx_post", tr("Pós-processamento", "Post-processing", "Posprocesado"), tr("Luz que transborda do que brilha, contraste de cinema e exposição automática.", "Light that spills from what is bright, film contrast and automatic exposure.", "Luz que desborda de lo brillante, contraste de cine y exposición automática."),
      {Make(off, {{kBloom, 0}, {kTone, 0}, {kExposure, 0}}), Make(low, {{kBloom, 0}, {kTone, 1}, {kExposure, 0}}), Make(medium, {{kBloom, 1}, {kTone, 1}, {kExposure, 0}}), Make(high, {{kBloom, 2}, {kTone, 1}, {kExposure, 1}}), Make(tr("Cinemático", "Cinematic", "Cinemático"), {{kBloom, 3}, {kTone, 2}, {kExposure, 1}})});
  one(rows.main, kMotion, tr("Desfoque de movimento", "Motion blur", "Desenfoque de movimiento"), tr("Borra o que passa rápido. O barco continua nítido.", "Blurs what goes by fast. The boat stays sharp.", "Desenfoca lo que pasa rápido. La lancha sigue nítida."), {no, soft, medium, strong});
  one(rows.main, kVignette, tr("Vinheta", "Vignette", "Viñeta"), tr("Escurece de leve os cantos da imagem.", "Darkens the corners of the picture a little.", "Oscurece un poco las esquinas de la imagen."), {no, soft, medium, strong});
  one(rows.main, kGrain, tr("Granulação", "Film grain", "Grano de película"), tr("Textura fina, como a de um filme.", "A fine texture, as in a film.", "Textura fina, como la de una película."), {no, soft, medium, strong});
  one(rows.main, kAberration, tr("Aberração cromática", "Chromatic aberration", "Aberración cromática"), tr("Separa as cores nas bordas, como uma lente antiga.", "Splits the colours near the edges, as an old lens does.", "Separa los colores en los bordes, como una lente antigua."), {no, soft, medium, strong});

  one(rows.more, kWater, tr("Superfície da água", "Water surface", "Superficie del agua"), tr("Ondulação fina, brilho do sol e luz através das ondas. Alto: mais ondas, céu refletido pelo ângulo e espuma com volume.", "Fine ripples, glint and light through the waves. High: more waves, sky reflected by angle and foam with volume.", "Ondas finas, brillo y luz a través de las olas. Alto: más olas, cielo reflejado según el ángulo y espuma con volumen."), {off, medium, high});
  one(rows.more, kCaustics, tr("Reflexos da água nas pedras", "Water light on rocks", "Luz del agua en las rocas"), tr("A luz das ondas dança no que está perto da água.", "The light of the waves dances on what is near the water.", "La luz de las olas baila en lo que está cerca del agua."), {no, soft, strong});
  one(rows.more, kShore, tr("Margem molhada", "Wet shore", "Orilla mojada"), tr("Terra e pedra mais escuras e brilhantes junto da água.", "Darker, shinier ground and rock beside the water.", "Tierra y roca más oscuras y brillantes junto al agua."), {no, yes});
  one(rows.more, kFog, tr("Névoa", "Fog", "Niebla"), tr("Névoa que segue a altura e fica clara na direção do sol.", "Fog that follows height and brightens towards the sun.", "Niebla según la altura, más clara hacia el sol."), {off, medium, high});
  one(rows.more, kShafts, tr("Raios de sol", "Sun shafts", "Rayos de sol"), tr("Raios de luz entre as pedras quando o sol está à frente.", "Shafts of light between the rocks when the sun is ahead.", "Rayos de luz entre las rocas cuando el sol está delante."), {no, soft, medium, strong});
  one(rows.more, kBloom, "Bloom", tr("A luz transborda do que é muito claro.", "Light spills from what is very bright.", "La luz desborda de lo muy claro."), {no, soft, medium, strong});
  one(rows.more, kTone, tr("Contraste de cinema", "Film contrast", "Contraste de cine"), tr("Escuros mais fundos e claros mais fortes, sem mudar as cores.", "Deeper darks and stronger lights, without changing the colours.", "Oscuros más profundos y claros más fuertes, sin cambiar los colores."), {no, soft, strong});
  one(rows.more, kExposure, tr("Exposição automática", "Automatic exposure", "Exposición automática"), tr("Clareia lugares escuros e segura os muito claros, como o olho.", "Brightens dark places and holds back very bright ones, as the eye does.", "Aclara lugares oscuros y contiene los muy claros, como el ojo."), {no, yes});

  for (const auto& track : kTracks) {
    Row row{track.cvar, tr(track.pt, track.en, track.es), tr("Um perfil só para esta pista. Vale quando ela abrir.", "A preset for this track alone. Used when it opens.", "Un perfil solo para esta pista. Se usa al abrirla."), {}};
    row.picks.push_back({tr("Igual às outras", "Same as the others", "Igual que las demás"), {{track.cvar, -1}}, ""});
    for (int p = 0; p < kPresets; ++p) row.picks.push_back({PresetName(p, tr), {{track.cvar, p}}, rows.main[0].picks[p].cost});
    rows.tracks.push_back(std::move(row));
  }
  return rows;
}

// ---- the renderer ------------------------------------------------------------------------------------------------
inline std::string& TrackNow() { static std::string track; return track; }  // empty: none was opened yet
// What the player chose, or the preset of the track in play. Each frame reads it: nothing is set up again.
inline void Apply() {
  static std::mutex lock;
  std::lock_guard guard(lock);
  Levels now{};
  {
    now = Chosen();
    for (const auto& track : kTracks)
      if (TrackNow() == track.name)
        if (const int own = image::Number(track.cvar); own >= 0 && own < kPresets) now = kPresetLevels[own];
  }
  const char *test = std::getenv("HT_BOOT_TEST"), *cvars = std::getenv("HT_TEST_CVARS");
  const std::string tested = test && *test == '1' && cvars ? cvars : "";
  for (int i = 0; i < kIdCount; ++i) {
    const auto& e = kEffects[i];
    const std::string name = std::string("native_x_renderer_fx_") + e.native;
    const auto was = rex::cvar::GetFlagByName(name);
    if (was.empty() || tested.find(name + "=") != std::string::npos) continue;
    const bool flag = was == "true" || was == "false";
    const std::string value = flag ? (now[i] ? "true" : "false") : std::to_string(e.value[now[i]]);
    if (value != was) rex::cvar::SetFlagByName(name, value);
  }
  const char* const colors = "native_x_renderer_fx_colors";
  const std::string wanted = image::Number(kColors) ? "true" : "false";
  if (tested.find(std::string(colors) + "=") == std::string::npos && rex::cvar::GetFlagByName(colors) != wanted) rex::cvar::SetFlagByName(colors, wanted);
}
inline void SetTrack(const std::string& track) {
  if (track == TrackNow()) return;
  TrackNow() = track;
  Apply();
}
}  // namespace ht::fx
