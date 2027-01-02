#include <tuple>
#include "ht_setup_wizard.h"
#include "ht_content_install.h"
#include "ht_auto_backup.h"
#include "ht_save_backup.h"
#include "ht_trophies.h"
#include "ht_steam_shortcut.h"
#include "ht_launch.h"
#include "ht_library_paths.h"
#include "ht_setup.h"
#include "ht_shader_cache.h"
#include "ht_video_policy.h"
#include "ht_config_edit.h"
#include "ht_keyboard_binds.h"
#include "ht_user_data.h"
#include "ht_reworked_profile.h"
#include "ht_player_names.h"
#include "ht_touch_scroll.h"
#include "ht_save_editor.h"
#include "ht_wallet.h"
#include "ht_version.h"
#include "ht_launcher_fonts.h"
#include "ht_launcher_news.h"
#include "ht_image_options.h"
#include "ht_dlss_fetch.h"
#include "ht_fx_options.h"
#include "ht_options.h"
#include "ht_instance.h"
#include "ht_session.h"
#include "ht_diagnostic.h"
#include "ht_cpu.h"
#include "ht_updater.h"
#include "ht_hd_pack.h"
#include "ht_launcher_view.h"
#include "ht_error_text.h"
#include "ht_dlc.h"
#include "ht_mod_catalog.h"
#include "ht_mod_account.h"
#include "ht_mod_place.h"
#include "ht_mod_draw.h"
#include "ht_mod_words.h"
#include "ht_save_desk.h"
#include "ht_paint_share.h"
#include "ht_mod_forget.h"
#include <condition_variable>
#include <deque>
#include <future>
#include <map>
#include <set>
#include <rex/ui/image_decode.h>
#include <rex/ui/imgui_drawer.h>
#include <SDL3/SDL.h>
#include <imgui.h>
#include <array>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include <rex/cvar.h>
#include <rex/string.h>
#if defined(_WIN32)
REXCVAR_DEFINE_BOOL(ht_import_on_start, false, "Hydro Thunder", "Show the game setup screen on launch");
#else
REXCVAR_DEFINE_BOOL(ht_import_on_start, true, "Hydro Thunder", "Show the game setup screen on launch");
#endif
REXCVAR_DEFINE_BOOL(ht_launcher_animated, true, "Hydro Thunder",
                    "Animate the launcher background (stops when minimized, unfocused or when the game starts)");
REXCVAR_DEFINE_BOOL(ht_launcher_light, false, "Hydro Thunder",
                    "Plain launcher background: the picture is not even loaded");
REXCVAR_DEFINE_BOOL(ht_reworked_tried, false, "Hydro Thunder",
                    "The Reworked button of the launcher was pressed once: it stops shining");
REXCVAR_DEFINE_STRING(ht_game_mode, "", "Hydro Thunder", "original or reworked; each has its own saves");
REXCVAR_DEFINE_BOOL(ht_direct_launch, false, "Hydro Thunder", "Open the game directly, including from Steam");
REXCVAR_DEFINE_BOOL(ht_game_fullscreen, true, "Hydro Thunder", "Use fullscreen after clicking Play");
REXCVAR_DEFINE_INT32(ht_output_width, 1280, "Hydro Thunder", "Selected game output width");
REXCVAR_DEFINE_INT32(ht_aspect, 0, "Hydro Thunder", "Aspect ratio: 0 the screen's, 1 16:9, 2 16:10, 3 21:9, 4 32:9");
REXCVAR_DEFINE_BOOL(ht_present_tearing, false, "Hydro Thunder",
                    "Allow the immediate (tearing) present mode for the lowest latency");
REXCVAR_DEFINE_BOOL(ht_compat_memexport_readback, false, "Hydro Thunder",
                    "Re-enable memexport CPU readback (slow; only for debugging)");
REXCVAR_DEFINE_BOOL(ht_compat_page_state, false, "Hydro Thunder",
                    "Re-enable per-frame GPU page state refresh (slow; only for debugging)");
REXCVAR_DEFINE_STRING(ht_graphics_profile, "quality", "Hydro Thunder",
                      "quality or performance (lighter GPU settings for Steam Deck/ROG Ally/iGPUs)");
REXCVAR_DEFINE_STRING(ht_ui_language, "", "Hydro Thunder",
                      "Launcher language: pt, en, es, fr, it, de, pl, tr, ru, ja, ko, zh-hans or zh-hant (empty = follow the game language)");
REXCVAR_DEFINE_INT32(ht_internal_resolution, 0, "Hydro Thunder",
                     "Lines the 3D scene is drawn at: 0 the output's, 1 540, 2 720, 3 900, 4 1080, 5 1440, 6 2160");
REXCVAR_DEFINE_INT32(ht_antialiasing, 2, "Hydro Thunder",
                     "Antialiasing: 0 off, 1 FXAA, 2 SMAA, 3 MSAA 2x, 4 MSAA 4x, 5 FSR 3.1, 6 DLSS, 7 XeSS");
REXCVAR_DEFINE_INT32(ht_upscale_mode, 0, "Hydro Thunder",
                     "With FSR, DLSS or XeSS: 0 native size, 1 quality, 2 balanced, 3 performance, 4 ultra performance");
REXCVAR_DEFINE_INT32(ht_frame_generation, 0, "Hydro Thunder", "Generated frames: 0 off, 1 AMD FSR 3.1, 2 NVIDIA DLSS");
REXCVAR_DEFINE_INT32(ht_image_sharpness, 0, "Hydro Thunder", "Sharpening of the finished picture, 0 to 10");
REXCVAR_DEFINE_INT32(ht_draw_distance, 0, "Hydro Thunder", "How far away the scenery is drawn: 0 as the game does, 1 intermediate, 2 maximum");
REXCVAR_DEFINE_INT32(ht_shadows, 0, "Hydro Thunder", "Shadow detail: 0 follows the internal resolution, 1 light, 2 high");
REXCVAR_DEFINE_BOOL(ht_hd_textures, true, "Hydro Thunder", "Use the HD textures in the hd_textures folder, if any");
REXCVAR_DEFINE_INT32(ht_fx_light, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_shadows, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_occlusion, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_water, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_caustics, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_shore, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_fog, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_shafts, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_bloom, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_tone, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_exposure, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_vignette, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_motion, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_grain, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_aberration, 0, "Hydro Thunder", "Enhanced Graphics: level, 0 off (ht_fx_options.h)");
REXCVAR_DEFINE_INT32(ht_fx_colors, 0, "Hydro Thunder", "Colours, Reworked only: 0 the game's at any preset, 1 livelier");
REXCVAR_DEFINE_INT32(ht_fx_track_hydroelectric, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_tropical, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_stadium, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_asgard, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_area51, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_sewers, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_babylon, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_city, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_dlc1, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_dlc2, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_INT32(ht_fx_track_dlc3, -1, "Hydro Thunder", "Effects preset of this track, -1 the same as the others");
REXCVAR_DEFINE_STRING(ht_mod_catalog, ht::mods::kCatalog, "Hydro Thunder", "Address of the list of boats of the site; empty = never ask");
namespace ht {
namespace {
constexpr int kOutputWidths[]={960,1280,1600,1920,2560,3840},kOutputHeights[]={540,720,900,1080,1440,2160};
constexpr int kOutputCount=6,kOutputDefault=1;
// The language of the texts: 0 Portuguese, 1 English, 2 Spanish; any other is the English with the lines of its translations/port-
// file (ht_say.h), and g_ui_id says which: the number of the console.
int g_ui_lang=0,g_ui_id=9;
inline const char* TR(const char* pt,const char* en,const char* es){
  return Say(pt,en,es,g_ui_lang);
}
// A text of the panel in the language of the launcher; options::Panel answers in that of the game.
inline std::string PanelText(const char* en){return PanelWordsBy([](const char* pt,const char* e,const char* es){return TR(pt,e,es);},en);}
// What the player reads for an error caught here; the log keeps the original.
std::string Failure(const std::exception& error){
  REXLOG_WARN("[ht-launcher] {}",error.what());
  return ErrorText(error.what(),g_ui_lang);
}
// Why an anti-aliasing choice is greyed out.
const char* UnavailableText(image::Reason reason){
  if(reason==image::kMissingRuntime)return TR("precisa do Microsoft Visual C++ 2015-2022 (x64)","needs Microsoft Visual C++ 2015-2022 (x64)","necesita Microsoft Visual C++ 2015-2022 (x64)");
  if(reason==image::kNeedsRtx)return TR("precisa de placa NVIDIA RTX","needs an NVIDIA RTX card","necesita tarjeta NVIDIA RTX");
  if(reason==image::kNeedsRtx40)return TR("precisa de placa NVIDIA RTX 40 ou mais nova","needs an NVIDIA RTX 40 card or newer","necesita tarjeta NVIDIA RTX 40 o más nueva");
  return reason==image::kWindowsOnly ? TR("só no Windows","Windows only","solo en Windows")
                                     : TR("não vem nesta versão","not included in this version","no incluido en esta versión");
}
// The launcher in a language of the game. UpdateScale brings its letters in the next frame.
void UseLanguage(int id){
  g_ui_id=id;g_ui_lang=id==9?0:id==5?2:1;
  g_added=*PortLocale(id)?+[](const char* en){return Added(en,PortLocale(g_ui_id));}:nullptr;
}
// The languages of the game and their number on the console.
constexpr struct {int id;const char* name;} kGameLanguages[]={{1,"English"},{9,"Português (Brasil)"},{5,"Español"},{4,"Français"},{6,"Italiano"},{3,"Deutsch"},{2,"Japanese"},{7,"Korean"},{8,"Chinese (Traditional)"},{17,"Chinese (Simplified)"},{12,"Russian"},{11,"Polski"},{14,"Türkçe"}};
// The renderer of 2.0 keeps its shaders beside the older cache, as Main::OnConfigurePaths does.
std::filesystem::path NativeCache(const std::filesystem::path& root){
  auto path=ShaderCacheDirectory(root);path+="-native";return path;
}
struct State {
  std::mutex mutex;
  std::array<std::string, 3> sources;
  std::string status;
  std::atomic<bool> warning{false};  // the status is a refusal or an error
  std::atomic<bool> busy{false};
  std::atomic<bool> importing{false};  // busy with files that can be cancelled
  ImportControl control;
  std::atomic<bool> succeeded{false};
  std::atomic<bool> user_data_changed{false};
  std::string save_folder;
  int save_action=0;
};
// Shows the import's progress and its Cancel button while it lives.
struct ImportScope {
  State& state;
  explicit ImportScope(State& s):state(s){state.control.cancel=false;state.control.done=0;state.control.total=0;state.importing=true;}
  ~ImportScope(){state.importing=false;}
};
// The files chosen for an import that did not finish, so the player does not choose them again.
std::filesystem::path PendingFile(){return SettingsDirectory()/"import-sources.txt";}
void SavePending(const std::array<std::string,3>& sources){
  std::error_code ec;std::filesystem::create_directories(SettingsDirectory(),ec);
  std::ofstream out(PendingFile(),std::ios::binary);
  out<<"HTH-IMPORT-1\n";for(const auto& source:sources)out<<std::quoted(source)<<"\n";
}
std::array<std::string,3> LoadPending(){
  std::ifstream in(PendingFile(),std::ios::binary);std::string version;std::array<std::string,3> sources;
  if(!std::getline(in,version)||version!="HTH-IMPORT-1")return {};
  for(auto& source:sources)if(!(in>>std::quoted(source)))return {};
  return sources;
}
// A prepared game beside the program, for a library that was never registered or has moved.
std::filesystem::path FindPrepared(const std::filesystem::path& program){
  std::error_code ec;int left=200;
  const auto parent=program.parent_path();
  for(const auto& folder:{program,parent})if(!folder.empty()&&ReadyForLaunch(folder))return folder;
  if(parent.empty()||parent==parent.root_path())return {};
  for(std::filesystem::directory_iterator it(parent,ec),end;!ec&&it!=end&&left--;it.increment(ec))
    if(std::error_code each;it->is_directory(each)&&ReadyForLaunch(it->path()))return it->path();
  return {};
}
struct Picker { std::shared_ptr<State> state; int slot; };
void Selected(void* opaque, const char* const* files, int) {
  std::unique_ptr<Picker> picker(static_cast<Picker*>(opaque));
  if (!files || !files[0]) return;
  std::lock_guard lock(picker->state->mutex);
  if(picker->slot<0){picker->state->save_folder=files[0];picker->state->save_action=-picker->slot;}
  else picker->state->sources[picker->slot] = files[0];
}
// Fixed presets set the console clock and swap limiter together. Unlimited
// removes only the swap limiter; high rates remain experimental.
constexpr auto& kEngineRates=video::Rates;
const ImVec4 kAccent=theme::kPrimary,kAccentHover=theme::kAccent;
constexpr int kAnisoCount=7;
// anisotropic_override: -1 = the game's own filtering, 2..5 = 2x/4x/8x/16x.
constexpr int kAnisoValues[kAnisoCount]={-1,0,1,2,3,4,5};
const ImVec4 kGreen=theme::kReady,kMuted=theme::kTextMuted,kWarn=theme::kAttention;
const ImVec4 kCardBg=theme::kCard,kCardBorder=theme::kCardBorder;
// ---- Resolution-aware size. Everything is laid out for a 900x700 window ("virtual" units) and
// multiplied by g_scale: fonts through style.FontScaleMain (+ exact bakes in ht_launcher_fonts.h),
// spacing through ImGuiStyle::ScaleAllSizes and every hard-coded size through S(). The scale is
// the smaller of the width and height ratios, so the virtual canvas is never smaller than
// 900x700 and nothing that fits at 900x700 can be clipped at another size. io.DisplaySize is
// already in logical (DPI-independent) units, so the Windows display scale is applied on top.
constexpr float kBaseW=900,kBaseH=700,kMinScale=.75f,kMaxScale=1.6f;
float g_scale=1;
inline float S(float v){return v*g_scale;}
inline ImVec2 S2(float x,float y){return ImVec2(x*g_scale,y*g_scale);}
inline float UiScale(ImVec2 display){return std::clamp(std::min(display.x/kBaseW,display.y/kBaseH),kMinScale,kMaxScale);}
// Font sizes (px at scale 1) and the scene drawing live in ht_launcher_view.h/.cpp.
using launcher_view::kFontBadge;using launcher_view::kFontSmall;using launcher_view::kFontBody;using launcher_view::kFontTitle;
using launcher_view::kFontPlay;using launcher_view::kFontPage;using launcher_view::kFontHero;
namespace lv=launcher_view;
// Layout, in virtual units.
constexpr float kLogoW=232,kLogoH=66,kMenuH=58,kButtonH=38;
ImU32 Col(float r,float g,float b,float a=1){return ImGui::GetColorU32(ImVec4(r,g,b,a));}
using theme::PushSize;  // px at scale 1; FontScaleMain scales it
void CheckMark(ImDrawList* draw,ImVec2 c,float r,ImU32 color,float thickness){ImVec2 pts[3]={ImVec2(c.x-r*.45f,c.y+r*.02f),ImVec2(c.x-r*.12f,c.y+r*.36f),ImVec2(c.x+r*.48f,c.y-r*.34f)};draw->AddPolyline(pts,3,color,ImDrawFlags_None,thickness);}
void FilledCheck(ImDrawList* draw,ImVec2 c,float r){draw->AddCircleFilled(c,r,Col(.122f,.620f,.404f),32);CheckMark(draw,c,r,Col(1,1,1),r*.22f);}
void Warning(ImDrawList* draw,ImVec2 c,float r){draw->AddCircleFilled(c,r,Col(.92f,.55f,.12f),32);draw->AddLine(ImVec2(c.x,c.y-r*.5f),ImVec2(c.x,c.y+r*.15f),Col(.08f,.05f,.02f),r*.22f);draw->AddCircleFilled(ImVec2(c.x,c.y+r*.45f),r*.13f,Col(.08f,.05f,.02f));}
void Flag(ImDrawList* draw,ImVec2 p,int language){  // the number of the console
  const float w=S(24),h=S(16);const ImVec2 q(p.x+w,p.y+h),c(p.x+w/2,p.y+h/2);const float rr=S(2);
  const ImU32 white=IM_COL32(255,255,255,255);
  const auto box=[&](float x0,float y0,float x1,float y1,ImU32 color){draw->AddRectFilled(ImVec2(p.x+w*x0,p.y+h*y0),ImVec2(p.x+w*x1,p.y+h*y1),color);};
  const auto three=[&](bool across,ImU32 a,ImU32 b,ImU32 d){const ImU32 k[]={a,b,d};for(int i=0;i<3;++i)across?box(0,i/3.f,1,(i+1)/3.f,k[i]):box(i/3.f,0,(i+1)/3.f,1,k[i]);};
  const auto star=[&](float x,float y,float r,ImU32 color){
    const ImVec2 o(p.x+w*x,p.y+h*y);ImVec2 points[10];
    for(int i=0;i<10;++i){const float a=-1.5708f+i*.62832f,d=h*r*(i%2?.4f:1);points[i]=ImVec2(o.x+std::cos(a)*d,o.y+std::sin(a)*d);}
    for(int i=0;i<10;i+=2)draw->AddTriangleFilled(points[(i+9)%10],points[i],points[i+1],color);
    draw->AddConvexPolyFilled(std::array<ImVec2,5>{points[1],points[3],points[5],points[7],points[9]}.data(),5,color);
  };
  switch(language){
    case 9:box(0,0,1,1,IM_COL32(0,151,57,255));draw->AddQuadFilled(ImVec2(c.x,p.y+h*.1f),ImVec2(q.x-w*.1f,c.y),ImVec2(c.x,q.y-h*.1f),ImVec2(p.x+w*.1f,c.y),IM_COL32(254,221,0,255));draw->AddCircleFilled(c,h*.27f,IM_COL32(1,33,105,255),20);break;
    case 5:box(0,0,1,1,IM_COL32(170,21,27,255));box(0,.25f,1,.75f,IM_COL32(241,191,0,255));break;
    case 4:three(false,IM_COL32(0,38,84,255),white,IM_COL32(206,17,38,255));break;
    case 6:three(false,IM_COL32(0,146,70,255),white,IM_COL32(206,43,55,255));break;
    case 3:three(true,IM_COL32(0,0,0,255),IM_COL32(221,0,0,255),IM_COL32(255,206,0,255));break;
    case 12:three(true,white,IM_COL32(0,57,166,255),IM_COL32(213,43,30,255));break;
    case 11:box(0,0,1,.5f,white);box(0,.5f,1,1,IM_COL32(220,20,60,255));break;
    case 14:box(0,0,1,1,IM_COL32(227,10,23,255));draw->AddCircleFilled(ImVec2(p.x+w*.38f,c.y),h*.27f,white,20);draw->AddCircleFilled(ImVec2(p.x+w*.43f,c.y),h*.21f,IM_COL32(227,10,23,255),20);star(.62f,.5f,.15f,white);break;
    case 2:box(0,0,1,1,white);draw->AddCircleFilled(c,h*.3f,IM_COL32(188,0,45,255),20);break;
    case 7:box(0,0,1,1,white);draw->PathArcTo(c,h*.28f,3.6652f,6.8068f,12);draw->PathFillConvex(IM_COL32(205,46,58,255));draw->PathArcTo(c,h*.28f,.5236f,3.6652f,12);draw->PathFillConvex(IM_COL32(0,71,160,255));
      for(const float x:{.14f,.86f})for(const float y:{.22f,.78f})box(x-.06f,y-.08f,x+.06f,y+.08f,IM_COL32(0,0,0,255));break;
    case 17:box(0,0,1,1,IM_COL32(222,41,16,255));star(.22f,.35f,.24f,IM_COL32(255,222,0,255));for(const float y:{.15f,.32f,.5f,.66f})star(y==.15f||y==.66f?.42f:.5f,y,.07f,IM_COL32(255,222,0,255));break;
    case 8:box(0,0,1,1,IM_COL32(254,0,0,255));box(0,0,.5f,.5f,IM_COL32(0,0,149,255));draw->AddCircleFilled(ImVec2(p.x+w*.25f,p.y+h*.25f),h*.15f,white,16);break;
    default:box(0,0,1,1,white);for(int i=0;i<7;i+=2)box(0,i/7.f,1,(i+1)/7.f,IM_COL32(178,34,52,255));box(0,0,.45f,4/7.f,IM_COL32(60,59,110,255));
  }
  draw->AddRect(p,q,IM_COL32(0,0,0,90),rr);
}
bool StyledButton(const char* label,ImVec2 size,bool primary){return theme::Button(label,size,primary);}
// Buttons that share a line while they fit and wrap to the next line otherwise, so a long
// translation never runs out of its card.
// Esc, or B on a controller, leaves the window that is open.
void CloseOnBack(){
  if(!ImGui::IsWindowAppearing()&&ImGui::IsWindowFocused()&&(ImGui::IsKeyPressed(ImGuiKey_Escape,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight,false)))ImGui::CloseCurrentPopup();
}
struct ButtonFlow{
  float right;bool first=true;
  ButtonFlow(){right=ImGui::GetCursorScreenPos().x+ImGui::GetContentRegionAvail().x;}
  bool Button(const char* label,bool primary,float height=kButtonH){
    const float w=ImGui::CalcTextSize(label,nullptr,true).x+ImGui::GetStyle().FramePadding.x*2;
    if(!first&&ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+w<=right)ImGui::SameLine();
    first=false;
    return StyledButton(label,ImVec2(w,S(height)),primary);
  }
};
void Muted(const char* text){PushSize(kFontSmall);ImGui::PushStyleColor(ImGuiCol_Text,kMuted);ImGui::TextWrapped("%s",text);ImGui::PopStyleColor();ImGui::PopFont();}
void Colored(const ImVec4& color,const char* text){ImGui::PushStyleColor(ImGuiCol_Text,color);ImGui::TextWrapped("%s",text);ImGui::PopStyleColor();}
void CardTitle(const char* title,const char* subtitle){PushSize(kFontTitle);ImGui::PushStyleColor(ImGuiCol_Text,kAccentHover);ImGui::TextWrapped("%s",title);ImGui::PopStyleColor();ImGui::PopFont();if(subtitle&&*subtitle)Muted(subtitle);}
// One line of a long path: keeps the end (the folder names) and shows the rest on hover.
void ElidedPath(const std::string& text){
  PushSize(kFontSmall);
  const float avail=ImGui::GetContentRegionAvail().x;
  std::string shown=text;
  if(ImGui::CalcTextSize(text.c_str()).x>avail){
    size_t cut=0;
    while(cut<text.size()){
      do ++cut; while(cut<text.size()&&(static_cast<unsigned char>(text[cut])&0xC0)==0x80);
      shown="..."+text.substr(cut);
      if(ImGui::CalcTextSize(shown.c_str()).x<=avail)break;
    }
  }
  ImGui::PushStyleColor(ImGuiCol_Text,kMuted);ImGui::TextUnformatted(shown.c_str());ImGui::PopStyleColor();
  if(shown!=text&&ImGui::IsItemHovered())ImGui::SetTooltip("%s",text.c_str());
  ImGui::PopFont();
}
// ---- The pages stand on the water: columns and groups without boxes ----
bool g_narrow=false;                         // little width for the height: 900x700
rex::ui::ImmediateTexture* g_scene=nullptr;  // the scene, also behind the boats of the Save editor and of Mods
void PushName(){ImGui::PushFont(theme::GetFonts().controls,theme::kSizeName);}
void BeginCard(const char* id,ImVec2=ImVec2(0,0),ImGuiWindowFlags=0,const ImVec4& =kCardBorder){ImGui::PushID(id);ImGui::BeginGroup();}
float EndCard(){ImGui::EndGroup();ImGui::PopID();ImGui::Dummy(ImVec2(1,S(8)));return 0;}
// A column that scrolls by itself. The padding is the room of the focus outline.
void BeginColumn(const char* id,ImVec2 size=ImVec2(0,0)){
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,S2(8,7));
  ImGui::BeginChild(id,size,ImGuiChildFlags_AlwaysUseWindowPadding|ImGuiChildFlags_NavFlattened,ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar();
}
void EndColumn(){ImGui::EndChild();}
// The window around has no padding of its own, and a modal would inherit that.
bool BeginModal(const char* title,bool* open,ImGuiWindowFlags flags){
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,S2(16,14));
  const bool shown=ImGui::BeginPopupModal(title,open,flags);
  ImGui::PopStyleVar();
  return shown;
}
// "< value >" of a list. missing: why an entry cannot be picked, or null.
lv::Row Choice(const char* id,const char* label,int* value,const char* const* names,int count,const std::function<const char*(int)>& missing={}){
  const auto row=lv::OptionRow(id,label,*value>=0&&*value<count?names[*value]:"-",g_scale);
  const auto can=[&](int i){return !missing||!missing(i);};
  if(row.step)for(int i=*value+row.step;i>=0&&i<count;i+=row.step)if(can(i)){*value=i;break;}
  ImGui::PushID(id);
  if(row.open)ImGui::OpenPopup("##list");
  if(ImGui::IsPopupOpen("##list")){
    const float line=ImGui::GetTextLineHeight()+S(14),need=count*line+S(16),bottom=ImGui::GetIO().DisplaySize.y-S(8);
    ImGui::SetNextWindowPos(ImVec2(row.b.x,std::max(S(8),std::min(row.b.y+S(4),bottom-need))),ImGuiCond_Appearing,ImVec2(1,0));
    ImGui::SetNextWindowSizeConstraints(ImVec2(row.b.x-row.a.x,0),ImVec2(S(560),bottom-S(8)));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,S2(10,8));ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(S(10),S(14)));
    if(ImGui::BeginPopup("##list")){
      for(int i=0;i<count;++i){
        const char* why=missing?missing(i):nullptr;
        ImGui::PushID(i);
        if(ImGui::Selectable((why?std::string(names[i])+" - "+why:std::string(names[i])).c_str(),i==*value,why?ImGuiSelectableFlags_Disabled:0))*value=i;
        if(i==*value&&ImGui::IsWindowAppearing())ImGui::SetItemDefaultFocus();
        ImGui::PopID();
      }
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
  }
  ImGui::PopID();
  return row;
}
// - value +, with the value open to typing. Returns whether it changed.
bool Stepper(const char* id,int* value,int low,int high,int step,float field=70){
  const int before=*value;
  const ImVec2 side=S2(38,36);
  ImGui::PushID(id);ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,S2(8,8));
  ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat,true);
  ImGui::BeginDisabled(*value<=low);if(StyledButton("-###less",side,false))*value-=step;ImGui::EndDisabled();
  ImGui::PopItemFlag();ImGui::SameLine();
  char text[16];std::snprintf(text,sizeof text,"%d",*value);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(std::max(S(4),(S(field)-ImGui::CalcTextSize(text).x)/2),(side.y-ImGui::GetFontSize())/2));
  ImGui::SetNextItemWidth(S(field));ImGui::InputInt("##value",value,0,0);
  ImGui::PopStyleVar();ImGui::SameLine();
  ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat,true);
  ImGui::BeginDisabled(*value>=high);if(StyledButton("+###more",side,false))*value+=step;ImGui::EndDisabled();
  ImGui::PopItemFlag();ImGui::PopStyleVar();ImGui::PopID();
  *value=std::clamp(*value,low,high);
  return *value!=before;
}
// A name of up to two lines in the middle of a width, smaller when it does not fit.
void CenteredName(ImDrawList* draw,ImVec2 at,float width,float bottom,ImU32 colour,const std::string& name){
  PushSize(kFontSmall);ImGui::PopFont();
  ImGui::PushFont(theme::GetFonts().controls,theme::kSizeSmall);
  auto* font=ImGui::GetFont();float size=ImGui::GetFontSize();
  const auto wide=[&](const std::string& t){return font->CalcTextSizeA(size,FLT_MAX,0,t.c_str()).x;};
  std::vector<std::string> lines;
  const auto split=[&]{
    lines.assign(1,"");std::istringstream in(name);
    for(std::string word;in>>word;){auto& l=lines.back();if(l.empty())l=word;else if(wide(l+" "+word)<=width)l+=" "+word;else lines.push_back(word);}
  };
  split();
  for(int i=0;i<6&&(lines.size()>2||std::ranges::any_of(lines,[&](auto& l){return wide(l)>width;}));++i){size*=.95f;split();}
  if(lines.size()>2)lines.resize(2);
  float y=bottom-float(lines.size())*size*1.12f;
  for(const auto& l:lines){draw->AddText(font,size,ImVec2(at.x+(width-wide(l))/2,y),colour,l.c_str());y+=size*1.12f;}
  ImGui::PopFont();
}
void DrawFitted(ImDrawList* draw,rex::ui::ImmediateTexture* t,ImVec2 a,ImVec2 b){
  if(!t)return;
  const float k=std::min((b.x-a.x)/float(t->width),(b.y-a.y)/float(t->height)),w=t->width*k,h=t->height*k,x=(a.x+b.x-w)/2,y=(a.y+b.y-h)/2;
  draw->AddImage(reinterpret_cast<ImTextureID>(t),ImVec2(x,y),ImVec2(x+w,y+h));
}
// One boat of the list at the left. plus: the card that adds one.
bool g_from_list=false;
bool BoatCard(const char* id,rex::ui::ImmediateTexture* picture,const std::string& name,bool chosen,const char* tag=nullptr,ImU32 tag_colour=0,bool plus=false){
  const ImVec2 size=S2(136,110);
  const bool pressed=lv::HitArea(id,size);
  if(!ImGui::IsItemVisible())return pressed;
  const ImVec2 a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
  const bool lit=ImGui::IsItemHovered(),focus=lv::Focused();
  auto* draw=ImGui::GetWindowDrawList();const float r=S(4),line=std::max(1.f,g_scale);
  draw->AddRectFilled(a,b,chosen?IM_COL32(15,112,198,255):lit?IM_COL32(16,72,116,255):IM_COL32(10,53,88,255),r);
  if(plus){
    const ImU32 edge=IM_COL32(166,220,255,210);const float dash=S(5);
    for(float x=a.x;x<b.x;x+=dash*2)for(const float y:{a.y,b.y})draw->AddLine(ImVec2(x,y),ImVec2(std::min(b.x,x+dash),y),edge,line);
    for(float y=a.y;y<b.y;y+=dash*2)for(const float x:{a.x,b.x})draw->AddLine(ImVec2(x,y),ImVec2(x,std::min(b.y,y+dash)),edge,line);
    const ImVec2 c((a.x+b.x)/2,a.y+S(36));
    draw->AddLine(ImVec2(c.x-S(12),c.y),ImVec2(c.x+S(12),c.y),IM_COL32_WHITE,S(2.4f));draw->AddLine(ImVec2(c.x,c.y-S(12)),ImVec2(c.x,c.y+S(12)),IM_COL32_WHITE,S(2.4f));
  }else draw->AddRect(a,b,chosen?IM_COL32(166,220,255,255):IM_COL32(91,156,201,lit?220:112),r,0,line);
  if(picture)DrawFitted(draw,picture,ImVec2(a.x+S(6),a.y+S(5)),ImVec2(b.x-S(6),a.y+S(70)));
  else if(!plus)lv::DrawIcon(draw,lv::Icon::Mods,ImVec2((a.x+b.x)/2,a.y+S(36)),S(14),IM_COL32(140,190,225,150));
  CenteredName(draw,ImVec2(a.x+S(6),0),size.x-S(12),b.y-S(8),IM_COL32(240,248,255,255),name);
  if(tag){PushSize(kFontBadge);draw->AddText(ImVec2(b.x-ImGui::CalcTextSize(tag).x-S(6),a.y+S(4)),tag_colour,tag);ImGui::PopFont();}
  if(focus)lv::FocusRect(draw,a,b,g_scale,r);
  if(focus)for(const auto key:{ImGuiKey_RightArrow,ImGuiKey_GamepadDpadRight,ImGuiKey_GamepadLStickRight})g_from_list|=ImGui::IsKeyPressed(key,false);
  return pressed;
}
// Right on a boat of the list goes to what can be done with it: Dear ImGui looks only at the same height.
void FromList(){
  if(!std::exchange(g_from_list,false))return;
  lv::FocusNext();
}
// The frame of the boat picked: the water of the scene, darker, and the boat over it.
void Stage(rex::ui::ImmediateTexture* boat,ImVec2 size,bool whole=false,bool frame=true){
  const ImVec2 a=ImGui::GetCursorScreenPos(),b(a.x+size.x,a.y+size.y);
  auto* draw=ImGui::GetWindowDrawList();const float r=S(4);
  draw->AddRectFilled(a,b,IM_COL32(7,42,72,255),r);
  if(g_scene&&!whole){
    const float w=1/2.3f,h=std::min(1.f,w*(size.y/size.x)*float(g_scene->width)/float(g_scene->height)),u=.34f*(1-w),v=.47f*(1-h);
    draw->AddImageRounded(reinterpret_cast<ImTextureID>(g_scene),a,b,ImVec2(u,v),ImVec2(u+w,v+h),IM_COL32_WHITE,r);
    draw->AddRectFilledMultiColor(a,b,IM_COL32(3,20,37,40),IM_COL32(3,20,37,40),IM_COL32(3,20,37,130),IM_COL32(3,20,37,130));
  }
  if(boat&&whole){
    const float have=float(boat->width)/float(boat->height),want=size.x/size.y,cut=have>want?(1-want/have)/2:0,trim=have<want?(1-have/want)/2:0;
    draw->AddImageRounded(reinterpret_cast<ImTextureID>(boat),a,b,ImVec2(cut,trim),ImVec2(1-cut,1-trim),IM_COL32_WHITE,r);
  }else DrawFitted(draw,boat,ImVec2(a.x+size.x*.03f,a.y+size.y*.05f),ImVec2(b.x-size.x*.03f,b.y-size.y*.05f));
  if(frame)draw->AddRect(a,b,IM_COL32(91,156,201,255),r,0,std::max(1.f,g_scale));
}
void Rule(){const ImVec2 p=ImGui::GetCursorScreenPos();ImGui::GetWindowDrawList()->AddLine(p,ImVec2(p.x+ImGui::GetContentRegionAvail().x,p.y),IM_COL32(255,255,255,38),std::max(1.f,std::floor(g_scale)));ImGui::Dummy(ImVec2(1,S(4)));}
// Two groups side by side.
template<class A,class B> void CardRow(const char* id,float left_weight,A left,B right){
  if(ImGui::BeginTable(id,2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_PadOuterX)){
    ImGui::TableSetupColumn("a",ImGuiTableColumnFlags_WidthStretch,left_weight);
    ImGui::TableSetupColumn("b",ImGuiTableColumnFlags_WidthStretch,1-left_weight);
    ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);left();
    ImGui::TableSetColumnIndex(1);right();
    ImGui::EndTable();
  }
}
// Opens a folder in the system file manager (Explorer / the desktop's default).
void OpenFolder(const std::filesystem::path& folder){
  std::error_code ec;std::filesystem::create_directories(folder,ec);
  auto u8=std::filesystem::absolute(folder,ec).u8string();std::string url="file:///";
  for(const auto c8:u8){const unsigned char c=static_cast<unsigned char>(c8);
    if(c=='\\')url+='/';
    else if(c<=0x20||c>=0x7F||c=='%'||c=='#'||c=='?'){char hex[4];std::snprintf(hex,sizeof hex,"%%%02X",c);url+=hex;}
    else url+=char(c);}
  SDL_OpenURL(url.c_str());
}
std::string U8(const std::filesystem::path& p){return rex::path_to_utf8(p);}
const char* NT(const news::Text& t){return TR(t.pt,t.en,t.es);}
struct LauncherLanguage{int id;const char* name;};
// As in the options of the game: in letters the launcher has in every language.
constexpr LauncherLanguage kLauncherLanguages[]={{9,"Português (Brasil)"},{1,"English"},{5,"Español"},{4,"Français"},{6,"Italiano"},{3,"Deutsch"},{11,"Polski"},{14,"Türkçe"},{12,"Russian"},{2,"Japanese"},{7,"Korean"},{17,"Chinese (Simplified)"},{8,"Chinese (Traditional)"}};

#include "ht_mods_page.h"
#include "ht_save_page.h"

class SetupWizard final : public rex::ui::ImGuiDialog {
 public:
  SetupWizard(rex::ui::ImGuiDrawer* drawer, rex::PathConfig paths,
              std::function<void(rex::PathConfig)> resume)
      : ImGuiDialog(drawer), paths_(std::move(paths)), resume_(std::move(resume)),
        state_(std::make_shared<State>()) {
    // The library (game) folder; user_data may live elsewhere now, so not its parent.
    root_=paths_.game_data_root.filename()=="game_data" ? paths_.game_data_root.parent_path() : paths_.game_data_root;
    binary_root_=rex::filesystem::GetExecutableFolder();
    user_data_=UserDataRoot(root_);
    state_->succeeded=ReadyForLaunch(root_);
    if(!state_->succeeded){
      state_->sources=LoadPending();
      try{found_=FindPrepared(binary_root_);}catch(const std::exception&){}
      if(std::any_of(state_->sources.begin(),state_->sources.end(),[](const std::string& s){return !s.empty();}))resuming_=true;
    }
    try{known_=config::Read(paths_.config_path);}catch(const std::exception&){}  // unreadable now: SaveAll reports it
    std::error_code ec;config_time_=std::filesystem::last_write_time(paths_.config_path,ec);
    LoadSettings();
    update_reply_=update::RequestedReply();
#if defined(_WIN32)
    for(const wchar_t* name:{L"HT_UPDATE_REPLY",L"HT_UPDATE_NONCE"})_wputenv_s(name,L"");
#else
    for(const char* name:{"HT_UPDATE_REPLY","HT_UPDATE_NONCE"})unsetenv(name);
#endif
    updater_.Open(binary_root_);
    if(updater_.TakeFailure())
      SetStatus(TR("A atualização não deu certo. A versão anterior voltou e nada se perdeu.","The update did not work. The previous version is back and nothing was lost.","La actualización no funcionó. Volvió la versión anterior y no se perdió nada."),true);
    if(auto_update_)updater_.Check(false);
    if(state_->succeeded&&!instance::Running(OriginalData()))last_run_=session::Read(SettingsDirectory());
    open_recovery_=last_run_.end!=session::End::kFine;
    steam_profiles_=steam::Profiles();
    if(const char* tab=std::getenv("HT_LAUNCHER_TAB"))select_tab_=std::clamp(std::atoi(tab),0,kTabCount-1);  // screenshots only
    // Tests only: act as if a user_data folder was picked (or "Back to default" pressed),
    // and answer the "folder already has data" question with bring/use.
    if(const char* pick=std::getenv("HT_TEST_PICK_USER_DATA")){state_->save_folder=pick;state_->save_action=std::string(pick)=="default"?8:7;select_tab_=kSettings;sub_[kSettings]=1;}
    if(const char* zip=std::getenv("HT_TEST_EXPORT_ZIP")){state_->save_folder=zip;state_->save_action=10;}
    if(const char* answer=std::getenv("HT_TEST_USER_DATA_ANSWER"))test_answer_=answer;
    // Tests only: zero = the first time in Reworked, answered; ask = only its window.
    if(const char* start=std::getenv("HT_TEST_REWORKED_START")){
      const std::string how=start;
      if(how=="ask")open_profile_modal_=true;
      else try{reworked_profile::Start(root_);UseMode(mode::Mode::kReworked);}catch(const std::exception& error){SetStatus(std::string("[test] ")+error.what());}
    }
    if(const char* xenia=std::getenv("HT_TEST_IMPORT_XENIA")){state_->save_folder=xenia;state_->save_action=9;select_tab_=kSettings;sub_[kSettings]=1;}
    // Tests only: "<player 1-4>:<credits>" runs the save editor's credit change at start.
    if(const char* credits=std::getenv("HT_TEST_SET_CREDITS")){
      int player=0,value=-1;
      if(std::sscanf(credits,"%d:%d",&player,&value)==2&&player>=1&&player<=players::kCount){
        if(mode::Reworked())SaveBalance(value);
        else try{saveedit::SetCredits(root_,player-1,value);SetStatus("[test] credits "+std::to_string(value));}
        catch(const std::exception& error){SetStatus(std::string("[test] credits failed: ")+error.what());}
        edit_player_=player-1;
      }
      select_tab_=kSettings;sub_[kSettings]=1;
    }
    if(const char* sub=std::getenv("HT_LAUNCHER_SUB")){const int page=std::clamp(select_tab_>=0?select_tab_:0,0,kTabCount-1);sub_[page]=std::clamp(std::atoi(sub),0,4);desk_.Page()=sub_[page];}  // screenshots only
    if(std::getenv("HT_LAUNCHER_NEWS")){news_open_=true;select_tab_=kHome;}  // screenshots only
    force_animation_=std::getenv("HT_LAUNCHER_ANIM")!=nullptr;  // tests: animate even without window focus
    timing_=std::getenv("HT_LAUNCHER_TIMING")!=nullptr;
    {const auto device=rex::cvar::GetFlagByName("vulkan_device");gpu_.Start(device.empty()?-1:std::atoi(device.c_str()));}
  }
  ~SetupWizard() override {
    dlss_stop_.store(true);
    if(dlss_worker_.joinable()) dlss_worker_.join();
    if(worker_.joinable()) worker_.join();
  }
 protected:
  void OnDraw(ImGuiIO& io) override {
    HandlePickedFolders();
    FollowConfig();
    if(state_->user_data_changed.exchange(false))user_data_=UserDataRoot(root_);
    if(!nav_enabled_once_){
      // Arrow keys / Enter / Space move through the launcher (Steam Input maps the handheld
      // d-pad and A button to them in desktop mode).
      io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;nav_enabled_once_=true;
    }
    if(select_tab_>=0){
      if(select_tab_!=tab_)reset_scroll_=true;
      tab_=select_tab_;select_tab_=-1;
    }
    UpdateScale(io);
    touch::Scroll(g_scale);
    ImGuiStyle& style=ImGui::GetStyle();
    const ImGuiStyle saved_style=style;
    style=base_style_;style.ScaleAllSizes(g_scale);style.FontScaleMain=g_scale;
    PushSize(kFontBody);
    ImGui::SetNextWindowPos(ImVec2(0,0),ImGuiCond_Always);
    ImGui::SetNextWindowSize(io.DisplaySize,ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::Begin("###ht_setup",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleVar(2);  // only this window goes without padding: the open lists and the hints need theirs
    // Left the tab while waiting for a key: drop the capture, instead of binding a key pressed later on another tab.
    if(tab_!=kControls&&keys_.waiting())keys_.Cancel();
    LoadArt();
    DrawLauncher(io);
    UserDataModal();
    DlcModal();
    RecoveryModal();
    ProfileModal();
    HdModal();
    UpdateModal();
    AnswerUpdate();
    ImGui::End();
    ImGui::PopFont();
    style=saved_style;
    {
      // Save every change immediately, so starting the game directly (Steam
      // shortcut, desktop shortcut, AppImage) uses what was chosen here even
      // if "Jogar" is never pressed.
      const auto snapshot=std::make_tuple(show_fps_,write_logs_,analyzer_,hd_textures_,show_on_start_,mode_,language_,
                                          resolution_,aspect_,video::SwapLimit(fps_,own_rate_),internal_,antialiasing_,upscale_mode_,sharpness_,ui_lang_,aniso_,shadows_,distance_,player_names_,background_,button_icons_,auto_backup_,auto_update_,generation_,cheat_boost_,cheat_credits_,cheat_intro_,cheat_skins_,cheat_specials_,prizes_,fx_);
      if(!snapshot_valid_){last_saved_=snapshot;snapshot_valid_=true;}
      else if(snapshot!=last_saved_){SaveAll();last_saved_=snapshot;}
    }
  }
  // UI scale from the window size, the style it scales and exact font bakes for it.
  void UpdateScale(ImGuiIO& io){
    g_scale=UiScale(io.DisplaySize);
    if(!base_style_ready_){
      base_style_=ImGui::GetStyle();
      base_style_ready_=true;
    }
    const double now=ImGui::GetTime();
    if(io.DisplaySize.x!=last_display_.x||io.DisplaySize.y!=last_display_.y){last_display_=io.DisplaySize;display_changed_at_=now;}
    // Bake on the first frame, then once a resize has settled (not on every step of a drag).
    if(theme::Letters()!=PortLocale(g_ui_id)){theme::LoadFonts(io.Fonts,rex::filesystem::GetExecutableFolder()/"ui",PortLocale(g_ui_id));fonts_baked_=false;}
    if(!fonts_baked_||(baked_scale_!=g_scale&&now-display_changed_at_>.25)){
      fonts_.Ensure(imgui_drawer(),theme::FontSizes(g_scale),lv::WindowDensity());
      baked_scale_=g_scale;fonts_baked_=true;
    }
  }
  // Folder/file pickers answer on another thread; their choice is acted on here.
  // The launcher's options, from the settings the program holds now.
  std::filesystem::path OriginalData()const{return OriginalUserDataRoot(root_);}
  // ---- Original / Reworked ----
  void UseMode(mode::Mode m){
    mode::Current()=m;user_data_=UserDataRoot(root_);
    snapshot_valid_=false;auto_copies_next_=0;bring_next_=0;profile_next_=0;
  }
  void PickMode(mode::Mode m){
    if(m==mode::Current()||GameRunning())return;
    if(m==mode::Mode::kReworked&&!tried_){tried_=true;SaveAll();}
    if(m==mode::Mode::kReworked&&!reworked_profile::Exists(root_)){open_profile_modal_=true;return;}
    UseMode(m);SaveAll();
  }
  void ProfileModal(){
    if(open_profile_modal_){ImGui::OpenPopup("###reworked_profile");open_profile_modal_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Primeira vez no Reworked###reworked_profile","First time in Reworked###reworked_profile","Primera vez en Reworked###reworked_profile"),nullptr,ImGuiWindowFlags_NoResize))return;
    CloseOnBack();
    ImGui::TextWrapped("%s",TR("O Reworked tem o próprio save e começa do zero: barcos, pistas e melhorias são comprados com os créditos ganhos nele.","Reworked has a save of its own and starts from zero: boats, tracks and upgrades are bought with the credits won in it.","Reworked tiene su propia partida y empieza de cero: las lanchas, las pistas y las mejoras se compran con los créditos ganados en él."));
    Muted(TR("O save do Original não muda. Você pode trocar de modo quando quiser.","The save of Original does not change. You can switch modes whenever you like.","La partida de Original no cambia. Puedes cambiar de modo cuando quieras."));
    ImGui::Spacing();
    if(StyledButton(TR("Começar###rw_new","Start###rw_new","Empezar###rw_new"),S2(150,38),true)){
      try{
        reworked_profile::Start(root_);UseMode(mode::Mode::kReworked);SaveAll();
        SetStatus(TR("Reworked pronto, começando do zero.","Reworked is ready, starting from zero.","Reworked listo, empezando de cero."));
      }catch(const std::exception& error){SetStatus(Failure(error),true);}
      ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    if(StyledButton(TR("Cancelar###cancel_rw","Cancel###cancel_rw","Cancelar###cancel_rw"),S2(120,32),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  // The two modes, over PLAY.
  void ModeSelector(ImVec2 at,ImVec2 size){
    const float gap=S(2),w=(size.x-gap)/2;
    for(int i=0;i<2;++i){
      const auto m=i?mode::Mode::kReworked:mode::Mode::kOriginal;
      ImGui::SetCursorScreenPos(ImVec2(at.x+i*(w+gap),at.y));
      lv::SlantLook look;look.on=mode::Current()==m;look.enabled=!state_->busy;look.shine=i&&!tried_;
      if(lv::SlantButton(i?"Reworked###mode_reworked":"Original###mode_original",ImVec2(w,size.y),g_scale,look))PickMode(m);
    }
  }
  // Which profile the mode opens, and its credits.
  void ProfileLine(){
    if(ImGui::GetTime()<profile_next_)return;
    profile_next_=ImGui::GetTime()+3;
    profile_line_=player_names_[0];
    try{
      const auto info=saveedit::Load(user_data_,0);
      wallet::Wallet wallet;
      if(mode::Reworked())wallet.Open(user_data_);
      if(wallet.Started())profile_line_+=" · "+Thousands(wallet.Balance())+TR(" créditos"," credits"," créditos");
      else profile_line_+=info.exists?" · "+Thousands(info.total)+TR(" créditos"," credits"," créditos"):TR(" · sem progresso"," · no progress yet"," · sin progreso");
    }catch(const std::exception&){}
  }
  static std::string Thousands(int64_t value){
    auto text=std::to_string(value);
    for(int i=int(text.size())-3;i>0;i-=3)text.insert(size_t(i),g_ui_lang==1?",":".");
    return text;
  }
  void LoadSettings(){
    game_fullscreen_=rex::cvar::GetFlagByName("ht_game_fullscreen")=="true";
    show_on_start_=rex::cvar::GetFlagByName("ht_import_on_start")=="true";
    {int id=std::atoi(rex::cvar::GetFlagByName("user_language").c_str());if(id==10)id=17;
     language_=0;for(int i=0;i<int(std::size(kGameLanguages));++i)if(kGameLanguages[i].id==id)language_=i;}
    // The guest vblank (video_mode_refresh_rate) is the engine clock: the game
    // renders and simulates once per vblank, so it is what the selector sets.
    const auto rate=std::atoi(rex::cvar::GetFlagByName("video_mode_refresh_rate").c_str());
    own_rate_=rate>0?rate:60;
    fps_=video::Selection(video::Current(std::atoi(rex::cvar::GetFlagByName("fps_limit").c_str()),rate));
    {const auto a=std::atoi(rex::cvar::GetFlagByName("anisotropic_override").c_str());
     aniso_=6;for(int i=0;i<kAnisoCount;++i)if(kAnisoValues[i]==a)aniso_=i;}
    for(int i=0;i<players::kCount;++i)player_names_[i]=players::Effective(i,rex::cvar::GetFlagByName(players::Cvar(i)));
    mode_=rex::cvar::GetFlagByName("ht_game_fullscreen")=="true" ?
        (rex::cvar::GetFlagByName("fullscreen_mode")=="exclusive" ? 2 : 1) : 0;
    const auto width=std::atoi(rex::cvar::GetFlagByName("ht_output_width").c_str());
    resolution_=kOutputDefault;for(int i=0;i<kOutputCount;++i)if(kOutputWidths[i]==width)resolution_=i;
    aspect_=image::Number("ht_aspect");if(aspect_<0||aspect_>=image::kAspectCount)aspect_=0;
    internal_=std::clamp(image::Number("ht_internal_resolution"),0,image::kInternalCount-1);
    antialiasing_=std::clamp(image::Number("ht_antialiasing"),0,image::kAntialiasingCount-1);
    upscale_mode_=std::clamp(image::Number("ht_upscale_mode"),0,image::kUpscaleModeCount-1);
    generation_=std::clamp(image::Number("ht_frame_generation"),0,image::kGenerationCount-1);
    cheat_boost_=rex::cvar::GetFlagByName("ht_cheat_boost")=="true";
    cheat_credits_=rex::cvar::GetFlagByName("ht_cheat_credits")=="true";
    prizes_=rex::cvar::GetFlagByName("ht_achievement_rewards")!="false";
    cheat_intro_=rex::cvar::GetFlagByName("ht_cheat_intro")=="true";
    cheat_skins_=rex::cvar::GetFlagByName("ht_cheat_skins")=="true";
    cheat_specials_=rex::cvar::GetFlagByName("ht_cheat_specials")=="true";
    for(const auto& e:fx::kEffects)fx_[e.cvar]=std::clamp(image::Number(e.cvar),0,e.levels);
    fx_[fx::kColors]=std::clamp(image::Number(fx::kColors),0,1);
    for(const auto& t:fx::kTracks)fx_[t.cvar]=std::clamp(image::Number(t.cvar),-1,fx::kPresets-1);
    shadows_=std::clamp(image::Number("ht_shadows"),0,image::kShadowsCount-1);
    distance_=std::clamp(image::Number("ht_draw_distance"),0,2);
    hd_textures_=rex::cvar::GetFlagByName("ht_hd_textures")!="false";
    show_fps_=rex::cvar::GetFlagByName("ht_show_fps")=="true";
    analyzer_=std::clamp(std::atoi(rex::cvar::GetFlagByName("ht_analyzer").c_str()),0,2);
    write_logs_=rex::cvar::GetFlagByName("ht_write_logs")=="true";  // off by default (FINAL BUILD)
    sharpness_=std::clamp(image::Number("ht_image_sharpness"),0,10);
    tried_=rex::cvar::GetFlagByName("ht_reworked_tried")=="true"||mode::Reworked()||reworked_profile::Exists(root_);
    background_=rex::cvar::GetFlagByName("ht_launcher_light")=="true"?kLight:rex::cvar::GetFlagByName("ht_launcher_animated")=="false"?kStill:kAnimated;
    {const auto ui=rex::cvar::GetFlagByName("ht_ui_language");
     ui_lang_=UiLanguageOf(ui,kGameLanguages[language_].id);  // without a choice, the language of the game
     UseLanguage(ui_lang_);}
    binds_=keys::Load();
    auto_update_=rex::cvar::GetFlagByName("ht_update_check")!="false";
    auto_backup_=rex::cvar::GetFlagByName("ht_save_auto_backup")!="false";
    button_icons_=buttons::Choice(rex::cvar::GetFlagByName("ht_button_icons"));
    shown_=Options();
  }
  // The menu of a running game writes the same file. Show its changes instead of undoing them later.
  void FollowConfig(){
    const auto now=std::chrono::steady_clock::now();
    if(now<next_config_check_||keys_.waiting()||ImGui::GetIO().WantTextInput)return;
    next_config_check_=now+std::chrono::seconds(1);
    std::error_code ec;const auto time=std::filesystem::last_write_time(paths_.config_path,ec);
    if(ec||time==config_time_)return;
    try{
      auto values=config::Read(paths_.config_path);
      config_time_=time;
      bool changed=false;
      for(const auto& [key,value]:values){
        const auto old=known_.find(key);
        if(old!=known_.end()&&config::Same(old->second,value))continue;
        // These belong to the launcher's own window while it is open.
        if(key=="fullscreen"||key=="window_width"||key=="window_height")continue;
        rex::cvar::SetFlagByName(key,config::Unquoted(value));changed=true;
      }
      known_=std::move(values);
      if(changed){LoadSettings();snapshot_valid_=false;}
    }catch(const std::exception&){}  // being replaced right now: the next check reads it
  }
  void HandlePickedFolders(){
    std::string save_folder; int save_action=0;
    { std::lock_guard lock(state_->mutex);if(!state_->busy){save_action=state_->save_action;save_folder=state_->save_folder;state_->save_action=0;} }
    if(!save_action)return;
    if(save_action==4){
      auto selected=std::filesystem::u8path(save_folder);
      if(selected.filename()=="game_data" && std::filesystem::is_directory(selected.parent_path()/"user_data"))selected=selected.parent_path();
      try{
        if(!ReadyForLaunch(selected))throw std::runtime_error(TR("Selecione uma pasta com o jogo e o update preparados. Para pacotes originais, use as etapas Jogo/DLC/Update.",
          "Select a folder with the game and update already prepared. For original packages, use the Game/DLC/Update steps.",
          "Selecciona una carpeta con el juego y la actualización ya preparados. Para paquetes originales, usa los pasos Juego/DLC/Update."));
        RememberLibrary(selected);root_=selected;paths_.cache_root=NativeCache(root_);state_->succeeded=true;user_data_=UserDataRoot(root_);
        SetStatus(std::string(TR("Pasta do jogo registrada, sem copiar arquivos: ","Game folder registered, no files copied: ","Carpeta del juego registrada, sin copiar archivos: "))+U8(root_));
      }catch(const std::exception& error){SetStatus(Failure(error),true);}
      return;
    }
    if((save_action==2||save_action==5||save_action==6||save_action==7||save_action==8||save_action==9||save_action==11)&&GameRunning())return;
    if(save_action==10){
      try{
        const auto now=std::time(nullptr);char name[48];std::strftime(name,sizeof name,"HydroThunder-%Y%m%d-%H%M%S.zip",std::localtime(&now));
        const auto file=std::filesystem::u8path(save_folder)/name;
        diagnostic::WriteNew(file,diagnostic::Archive(diagnostic::Report([](const char* key){return rex::cvar::GetFlagByName(key);},session::LastCrash(SettingsDirectory()))));
        try{diagnostic::Remember(SettingsDirectory(),save_folder);}catch(const std::exception&){}
        SetStatus(std::string(TR("Diagnóstico salvo em: ","Diagnostics saved to: ","Diagnóstico guardado en: "))+U8(file));
      }catch(const std::exception& error){SetStatus(Failure(error),true);}
      return;
    }
    if(save_action==8){RequestUserData(DefaultUserDataRoot(root_),true);return;}
    if(save_action==7){
      // A folder for user_data was picked.
      const auto target=userdata::TargetFor(std::filesystem::u8path(save_folder));
      RequestUserData(target,userdata::Same(target,DefaultUserDataRoot(root_)));
      return;
    }
    if(worker_.joinable())worker_.join();
    state_->busy=true;
    worker_=std::thread([state=state_,root=root_,binary=binary_root_,save_action,save_folder]{
      std::string message;
      try {
        if(save_action==1){auto path=saves::Export(root,std::filesystem::u8path(save_folder));message=std::string(TR("Cópia dos saves criada em: ","Saves backup created in: ","Copia de partidas creada en: "))+rex::path_to_utf8(path);}
        else if(save_action==2){autosave::Check(autosave::Saves(std::filesystem::u8path(save_folder)/"user_data"));saves::Import(root,std::filesystem::u8path(save_folder));message=TR("Saves importados. Os saves anteriores foram guardados em save_backups.",
          "Saves imported. The previous saves were kept in save_backups.","Partidas importadas. Las anteriores se guardaron en save_backups.");}
        else if(save_action==11){reworked_profile::Bring(root);message=TR("Progresso trazido do outro modo. O que você tinha aqui foi guardado antes, na pasta de cópias.",
          "Progress brought from the other mode. What you had here was copied to the backup folder first.","Progreso traído del otro modo. Lo que tenías aquí se guardó antes, en la carpeta de copias.");}
        else if(save_action==3){steam::Export(binary,std::filesystem::u8path(save_folder));message=TR("Atalho criado. Abra a Steam: o jogo inicia direto, sem passar pelo configurador.",
          "Shortcut created. Open Steam: the game starts directly, skipping the launcher.","Acceso directo creado. Abre Steam: el juego inicia directamente, sin pasar por el configurador.");}
        else if(save_action==5){const auto count=ClearShaderCache(std::filesystem::u8path(save_folder));message=std::string(TR("Cache de shaders limpo: ","Shader cache cleared: ","Caché de shaders limpia: "))+std::to_string(count)+
          TR(" arquivos. Será recompilado na próxima corrida; saves preservados."," files. It will be rebuilt in the next race; saves kept."," archivos. Se recompilará en la próxima carrera; partidas conservadas.");}
        else if(save_action==9){
          const auto picked=std::filesystem::u8path(save_folder),found=saves::FindXeniaSave(picked);
          if(!found.empty())autosave::Check({found});
          saves::ImportXenia(root,found.empty()?picked:found);
          message=TR("Save do Xenia importado. O save anterior foi guardado em save_backups.",
            "Xenia save imported. The previous save was kept in save_backups.","Partida de Xenia importada. La anterior se guardó en save_backups.");}
        else if(save_action==6){
          const std::array<std::filesystem::path,3> sources{std::filesystem::path{},std::filesystem::u8path(save_folder),std::filesystem::path{}};
          if(const auto problem=CheckSource(kSourceDlc,sources[1]);!problem.empty())throw std::runtime_error(problem);
          ImportScope scope(*state);
          PrepareContent(root,sources,[state](std::string text){const char* own=FindMessage(text,g_ui_lang);std::lock_guard lock(state->mutex);state->status=own?own:std::move(text);},&state->control);
          message=TR("DLC instalada. Ela aparece no jogo na próxima abertura.","DLC installed. It shows up in the game the next time it starts.","DLC instalado. Aparece en el juego la próxima vez que se abra.");
        }
      }catch(const std::exception& error){message=Failure(error);state->warning=true;}
      {std::lock_guard lock(state->mutex);state->status=std::move(message);}
      state->busy=false;
    });
  }
  void SetStatus(std::string text,bool warning=false){std::lock_guard lock(state_->mutex);state_->status=std::move(text);state_->warning=warning;}
  // Moving user_data: when both places hold data, the player chooses which to keep.
  void RequestUserData(const std::filesystem::path& target,bool to_default){
    if(userdata::Same(target,OriginalData())){SetStatus(TR("Os dados já estão nessa pasta.","The data is already in that folder.","Los datos ya están en esa carpeta."));return;}
    pending_target_=target;pending_default_=to_default;
    if(userdata::HasData(target)&&userdata::HasData(OriginalData())){
      if(test_answer_=="bring")StartUserData(userdata::Mode::kCopyCurrent);
      else if(test_answer_=="use")StartUserData(userdata::Mode::kUseExisting);
      else open_user_data_modal_=true;
    }
    else StartUserData(userdata::Mode::kCopyCurrent);
  }
  void StartUserData(userdata::Mode mode){
    if(worker_.joinable())worker_.join();
    state_->busy=true;
    SetStatus(TR("Copiando a pasta de dados... aguarde.","Copying the data folder... please wait.","Copiando la carpeta de datos... espera."));
    worker_=std::thread([state=state_,root=root_,target=pending_target_,to_default=pending_default_,mode]{
      std::string message;
      try{
        const auto r=userdata::Change(root,target,to_default,mode);
        if(r.used_existing)message=TR("Pasta trocada. Os dados que já estavam lá serão usados; a pasta anterior não foi alterada.",
          "Folder changed. The data already there will be used; the previous folder was not changed.",
          "Carpeta cambiada. Se usarán los datos que ya estaban allí; la carpeta anterior no se modificó.");
        else{
          message=std::string(TR("Pasta trocada: ","Folder changed: ","Carpeta cambiada: "))+std::to_string(r.files)+
            TR(" arquivos copiados. A pasta anterior ficou como cópia de segurança."," files copied. The previous folder was kept as a backup."," archivos copiados. La carpeta anterior quedó como copia de seguridad.");
          if(!r.kept_aside.empty())message+=TR(" O que havia no destino virou user_data-anterior."," What was at the destination became user_data-anterior."," Lo que había en el destino pasó a user_data-anterior.");
        }
      }catch(const std::exception& error){message=Failure(error);state->warning=true;}
      {std::lock_guard lock(state->mutex);state->status=std::move(message);}
      state->user_data_changed=true;state->busy=false;
    });
  }
  void DlcModal(){
    if(open_dlc_modal_){ImGui::OpenPopup("###dlc_confirm");open_dlc_modal_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(520),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Remover a DLC?###dlc_confirm","Remove the DLC?###dlc_confirm","¿Quitar el DLC?###dlc_confirm"),nullptr,ImGuiWindowFlags_NoResize))return;
    char text[400];std::snprintf(text,sizeof text,TR("As pistas e os barcos extras saem do jogo (%d MB). Os saves continuam iguais. Os arquivos vão para a pasta dlc_removida, dentro de user_data, e você pode restaurar depois.",
      "The extra tracks and boats leave the game (%d MB). Your saves stay the same. The files go to the dlc_removida folder, inside user_data, and you can restore them later.",
      "Las pistas y los barcos extra salen del juego (%d MB). Tus partidas no cambian. Los archivos van a la carpeta dlc_removida, dentro de user_data, y puedes restaurarlos después."),int(dlc_bytes_>>20));
    if(ImGui::IsWindowAppearing())dlc_bytes_=dlc::Bytes(OriginalData());
    else ImGui::TextWrapped("%s",text);
    ImGui::Spacing();
    ButtonFlow flow;
    if(flow.Button(TR("Remover###dlc_yes","Remove###dlc_yes","Quitar###dlc_yes"),true,38)){
      if(!GameRunning())try{dlc::Remove(OriginalData());SetStatus(TR("DLC removida. Para voltar, use Restaurar DLC removida.","DLC removed. To bring it back, use Restore removed DLC.","DLC quitado. Para recuperarlo, usa Restaurar DLC quitado."));}
      catch(const std::exception& error){SetStatus(Failure(error),true);}
      ImGui::CloseCurrentPopup();
    }
    if(flow.Button(TR("Cancelar###dlc_no","Cancel###dlc_no","Cancelar###dlc_no"),false,38))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  void UserDataModal(){
    if(open_user_data_modal_){ImGui::OpenPopup("###user_data_choice");open_user_data_modal_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("A pasta escolhida já tem dados###user_data_choice","The chosen folder already has data###user_data_choice","La carpeta elegida ya tiene datos###user_data_choice"),nullptr,ImGuiWindowFlags_NoResize))return;
    ImGui::TextWrapped("%s",U8(pending_target_).c_str());
    ImGui::Spacing();
    ImGui::TextWrapped("%s",TR("Já existe uma pasta user_data com arquivos nesse lugar. O que você quer fazer? Nada será apagado.",
      "There is already a user_data folder with files there. What do you want to do? Nothing will be deleted.",
      "Ya hay una carpeta user_data con archivos allí. ¿Qué quieres hacer? No se borrará nada."));
    ImGui::Spacing();
    {
      ButtonFlow flow;
      if(flow.Button(TR("Levar meus dados atuais###bring","Bring my current data###bring","Llevar mis datos actuales###bring"),true,38)){StartUserData(userdata::Mode::kCopyCurrent);ImGui::CloseCurrentPopup();}
      if(flow.Button(TR("Usar os dados de lá###use","Use the data there###use","Usar los datos de allí###use"),false,38)){StartUserData(userdata::Mode::kUseExisting);ImGui::CloseCurrentPopup();}
    }
    Muted(TR("Levar: o que está lá vira uma cópia (user_data-anterior-...). Usar: seus dados atuais ficam onde estão.",
      "Bring: what is there becomes a copy (user_data-anterior-...). Use: your current data stays where it is.",
      "Llevar: lo que hay allí pasa a ser una copia (user_data-anterior-...). Usar: tus datos actuales se quedan donde están."));
    if(StyledButton(TR("Cancelar###cancel_ud","Cancel###cancel_ud","Cancelar###cancel_ud"),S2(120,32),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  // Back to video settings that open here. The saves and every other option stay.
  bool UseVideo(const config::Values& video,bool safe){
    if(GameRunning())return false;
    try{
      session::Use(paths_.config_path,video);
      next_config_check_={};FollowConfig();
      SetStatus(safe?TR("Vídeo seguro em uso: 720p em janela, sem efeitos. Mude em Gráficos quando quiser.","Safe video in use: 720p in a window, without effects. Change it in Graphics whenever you like.","Video seguro en uso: 720p en ventana, sin efectos. Cámbialo en Gráficos cuando quieras.")
                    :TR("Voltaram as opções de vídeo da última vez que o jogo funcionou.","The video options from the last time the game worked are back.","Volvieron las opciones de video de la última vez que el juego funcionó."));
      return true;
    }catch(const std::exception& error){SetStatus(Failure(error),true);return false;}
  }
  // The front program waits for this on the first start of a new version: the window draws, so the version works.
  void AnswerUpdate(){
    if(!update_reply_)return;
    if(!reply_frames_)reply_since_=std::chrono::steady_clock::now();
    if(++reply_frames_<60||std::chrono::steady_clock::now()-reply_since_<std::chrono::seconds(2))return;
    update::SendReply(update_reply_,HT_BUILD_VERSION);
    update_reply_={};
    SetStatus(TR("Atualizado para a versão ","Updated to version ","Actualizado a la versión ")+std::string(HT_BUILD_VERSION)+".");
  }
  // Closes the launcher; the front program does the rest and opens the launcher again.
  void StartUpdate(bool back){
    if(GameRunning()||!SaveAll())return;
    try{
      updater_.Start(OriginalData(),back);
      launching_=true;
      SDL_Event quit{};quit.type=SDL_EVENT_QUIT;SDL_PushEvent(&quit);
    }catch(const std::exception& error){SetStatus(Failure(error),true);}
  }
  void OpenUpdate(){
    open_update_=true;
    const auto phase=updater_.Now().phase;
    if(phase==update::Updater::Phase::kIdle||phase==update::Updater::Phase::kCurrent||phase==update::Updater::Phase::kError)updater_.Check(true);
  }
  void UpdateModal(){
    using Phase=update::Updater::Phase;
    if(open_update_){ImGui::OpenPopup("###update");open_update_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Atualização###update","Update###update","Actualización###update"),nullptr,ImGuiWindowFlags_NoResize))return;
    const auto view=updater_.Now();
    const auto close=[&](const char* label){if(StyledButton(label,ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();};
    const char* later=TR("Agora não###later","Not now###later","Ahora no###later");
    const char* done=TR("Fechar###close_update","Close###close_update","Cerrar###close_update");
    char text[200];
    switch(view.phase){
      case Phase::kAvailable:
        std::snprintf(text,sizeof text,TR("A versão %s está disponível (%.0f MB). Você usa a %s.","Version %s is available (%.0f MB). You have %s.","La versión %s está disponible (%.0f MB). Usas la %s."),
          view.version.c_str(),double(view.bytes)/1048576,HT_BUILD_VERSION);
        ImGui::TextWrapped("%s",text);
        Muted(TR("Saves, jogo, texturas e opções não mudam. Se a versão nova não abrir, a atual volta sozinha.",
                 "Saves, game, textures and options stay the same. If the new version does not open, the current one comes back by itself.",
                 "Las partidas, el juego, las texturas y las opciones no cambian. Si la versión nueva no abre, la actual vuelve sola."));
        ImGui::Spacing();
        if(StyledButton(TR("Atualizar###do_update","Update###do_update","Actualizar###do_update"),ImVec2(0,S(kButtonH)),true))updater_.Download();
        ImGui::SameLine();close(later);
        break;
      case Phase::kDownloading:case Phase::kPreparing:
        ImGui::TextWrapped("%s",view.phase==Phase::kDownloading?TR("Baixando...","Downloading...","Descargando..."):TR("Conferindo os arquivos...","Checking the files...","Comprobando los archivos..."));
        ImGui::ProgressBar(float(view.progress),ImVec2(-1,S(24)));
        ImGui::Spacing();
        if(StyledButton(TR("Cancelar###stop_update","Cancel###stop_update","Cancelar###stop_update"),ImVec2(0,S(kButtonH)),false))updater_.Cancel();
        break;
      case Phase::kReady:
        if(!launching_)StartUpdate(false);
        ImGui::TextWrapped("%s",TR("Pronto. O configurador vai fechar e abrir na versão nova.","Ready. The launcher will close and open in the new version.","Listo. El configurador se cerrará y se abrirá en la versión nueva."));
        ImGui::Spacing();
        if(!launching_)close(later);  // the game is open: it says so in the status line
        break;
      case Phase::kError:
        ImGui::TextWrapped("%s",ErrorText(view.error,ui_lang_).c_str());
        Muted(TR("Nada foi alterado.","Nothing was changed.","No se modificó nada."));
        ImGui::Spacing();
        if(StyledButton(TR("Tentar de novo###retry_update","Try again###retry_update","Intentar de nuevo###retry_update"),ImVec2(0,S(kButtonH)),true))updater_.Check(true);
        ImGui::SameLine();close(done);
        break;
      case Phase::kCurrent:
        ImGui::TextWrapped("%s",TR("Você já tem a versão mais recente.","You already have the latest version.","Ya tienes la versión más reciente."));
        ImGui::Spacing();close(done);
        break;
      default:
        ImGui::TextWrapped("%s",TR("Procurando...","Looking...","Buscando..."));
        ImGui::Spacing();close(done);
    }
    ImGui::EndPopup();
  }
  void UpdateCard(){
    BeginCard("UpdateCard",ImVec2(0,0));
    CardTitle(TR("Atualizações","Updates","Actualizaciones"),(std::string(TR("Versão instalada: ","Installed version: ","Versión instalada: "))+HT_BUILD_VERSION).c_str());
    ButtonFlow flow;
    if(updater_.Available()){
      ImGui::Checkbox(TR("Procurar ao abrir o configurador###auto_update","Look when the launcher opens###auto_update","Buscar al abrir el configurador###auto_update"),&auto_update_);
      if(flow.Button(TR("Procurar atualização###check_update","Look for an update###check_update","Buscar actualización###check_update"),true))OpenUpdate();
      if(const auto previous=updater_.Previous();!previous.empty()&&flow.Button((std::string(TR("Voltar à versão ","Go back to version ","Volver a la versión "))+previous+"###previous").c_str(),false))StartUpdate(true);
    }else{
      if(flow.Button(TR("Abrir a página de versões###releases","Open the versions page###releases","Abrir la página de versiones###releases"),false)&&!SDL_OpenURL(update::kReleases))
        SetStatus(TR("Não foi possível abrir o navegador.","Could not open the browser.","No se pudo abrir el navegador."),true);
      Muted(TR("Esta cópia não se atualiza sozinha.","This copy does not update itself.","Esta copia no se actualiza sola."));
    }
    EndCard();
  }
  // Both choices, here and on the Diagnostics page. Returns whether one was used.
  bool VideoButtons(ButtonFlow& flow){
    if(const double now=ImGui::GetTime();now>=good_next_){good_next_=now+2;good_video_=session::LastGood(SettingsDirectory(),paths_.config_path);}
    bool used=false;
    if(!good_video_.empty()&&flow.Button(TR("Voltar ao vídeo que funcionava###good_video","Back to the video that worked###good_video","Volver al video que funcionaba###good_video"),true))used=UseVideo(good_video_,false);
    if(flow.Button(TR("Usar vídeo seguro###safe_video","Use safe video###safe_video","Usar video seguro###safe_video"),good_video_.empty()))used=UseVideo(session::Safe(),true);
    if(used)good_next_=0;
    return used;
  }
  void RecoveryModal(){
    if(open_recovery_){ImGui::OpenPopup("###recovery");open_recovery_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(560),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("O jogo não fechou direito###recovery","The game did not close properly###recovery","El juego no se cerró bien###recovery"),nullptr,ImGuiWindowFlags_NoResize))return;
    ImGui::TextWrapped("%s",last_run_.end==session::End::kNeverOpened
      ?TR("Na última vez ele não chegou a abrir. Se foi por causa do vídeo, escolha uma opção abaixo.","Last time it did not get to open. If the video was the cause, choose an option below.","La última vez no llegó a abrirse. Si fue por el video, elige una opción abajo.")
      :TR("Na última vez ele parou no meio. Se a tela ficou preta ou travou, escolha uma opção abaixo.","Last time it stopped midway. If the screen went black or froze, choose an option below.","La última vez se detuvo a la mitad. Si la pantalla quedó negra o se congeló, elige una opción abajo."));
    Muted(TR("Os saves e as outras opções não mudam.","Saves and other options stay the same.","Las partidas y las demás opciones no cambian."));
    ImGui::Spacing();
    bool done=false;
    {
      ButtonFlow flow;
      done=VideoButtons(flow);
      if(const auto previous=updater_.Previous();last_run_.end==session::End::kNeverOpened&&!previous.empty()&&
         flow.Button((std::string(TR("Voltar à versão ","Go back to version ","Volver a la versión "))+previous+"###recovery_back").c_str(),false)){StartUpdate(true);done=true;}
      if(flow.Button(TR("Continuar sem mudar###keep_video","Continue without changes###keep_video","Continuar sin cambios###keep_video"),false))done=true;
    }
    if(done){
      last_run_={};
      try{session::Forget(SettingsDirectory());}catch(const std::exception&){}
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
  }
  void LanguageList(ImVec2 right){
    if(!ImGui::IsPopupOpen("##languages"))return;
    ImGui::SetNextWindowPos(right,ImGuiCond_Always,ImVec2(1,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,S2(10,8));
    if(ImGui::BeginPopup("##languages")){
      for(const auto& l:kLauncherLanguages){
        const int i=l.id;ImGui::PushID(i);const ImVec2 q=ImGui::GetCursorScreenPos();const float h=S(32);
        if(ImGui::Selectable("##item",ui_lang_==i,0,ImVec2(S(200),h))){ui_lang_=i;UseLanguage(i);profile_next_=0;help_title_.clear();if(!state_->busy)SetStatus({});}
        if(ui_lang_==i&&ImGui::IsWindowAppearing())ImGui::SetItemDefaultFocus();
        auto* popup=ImGui::GetWindowDrawList();Flag(popup,ImVec2(q.x+S(6),q.y+(h-S(16))/2),i);
        popup->AddText(ImVec2(q.x+S(42),q.y+(h-ImGui::GetFontSize())/2),ImGui::GetColorU32(ImGuiCol_Text),l.name);ImGui::PopID();
      }
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
  }
  void LoadArt(){
    if(art_attempted_)return;
    art_attempted_=true;
    const auto decode=[&](const char* file,int& w,int& h){
      const auto bytes=ReadBytes(binary_root_/file);
      return rex::ui::DecodeImageRGBA(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),w,h);
    };
    logo_pixels_=decode("ui/launcher/logo.png",logo_w_,logo_h_);
    if(logo_pixels_.empty())logo_pixels_=decode("steam_art/logo.png",logo_w_,logo_h_);
    int w=0,h=0;
    if(const auto race=decode("ui/launcher/race.png",w,h);!race.empty())race_art_=imgui_drawer()->CreateTextureRGBA(w,h,race.data());
  }
  // The first screen of the game with the effects chosen: the same frame for each preset, with the game's colours and the livelier.
  rex::ui::ImmediateTexture* EffectsArt(){
    fx::Levels now{};
    for(int i=0;i<fx::kIdCount;++i)now[i]=fx_[fx::kEffects[i].cvar];
    const std::string file="ui/launcher/fx-"+std::to_string(fx::Nearest(now))+(fx_[fx::kColors]?"-c.jpg":".jpg");
    auto [art,first]=fx_art_.try_emplace(file);
    if(first){
      int w=0,h=0;
      const auto bytes=ReadBytes(binary_root_/file);
      if(const auto pixels=rex::ui::DecodeImageRGBA(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),w,h);!pixels.empty())art->second=imgui_drawer()->CreateTextureRGBA(w,h,pixels.data());
    }
    return art->second?art->second.get():race_art_.get();
  }
  // The picture is only read when a background that shows it is chosen.
  static std::string ReadBytes(const std::filesystem::path& file){std::ifstream in(file,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};}
  void LoadBackground(){
    if(background_==kLight){scene_art_.reset();scene_attempted_=false;return;}
    if(scene_attempted_)return;
    scene_attempted_=true;
    const auto bytes=ReadBytes(binary_root_/"ui/launcher/background.png");int w=0,h=0;
    const auto pixels=rex::ui::DecodeImageRGBA(reinterpret_cast<const uint8_t*>(bytes.data()),bytes.size(),w,h);
    if(!pixels.empty())scene_art_=imgui_drawer()->CreateTextureRGBA(w,h,pixels.data());
  }
  // The logo is much larger than it is drawn: average it down to the exact size on screen, again only
  // when the launcher's scale changes.
  void FitLogo(){
    if(logo_pixels_.empty()||logo_scale_==baked_scale_)return;
    logo_scale_=baked_scale_;
    const float density=std::clamp(lv::WindowDensity(),1.f,3.f);int w=0,h=0;
    const auto out=lv::Downsize(reinterpret_cast<const uint8_t*>(logo_pixels_.data()),logo_w_,logo_h_,S(kLogoW)*density,S(kLogoH)*density,w,h);
    if(auto texture=imgui_drawer()->CreateTextureRGBA(w,h,out.data()))header_logo_=std::move(texture);
    else logo_scale_=0;
  }
  // ---- Shell (concept 2): the scene, the water over it, slanted buttons at the top, the menu and PLAY at the bottom ----
  static constexpr int kTabCount=8;
  enum Tab{kHome,kGraphics,kSaveEditor,kControls,kTrophies,kMods,kSettings,kDiagnostics};
  void ChangeTab(int tab){if(tab!=tab_){tab_=tab;reset_scroll_=true;help_title_.clear();}}
  bool AtHome()const{return tab_==kHome&&!news_open_&&state_->succeeded;}
  void DrawLauncher(ImGuiIO& io){
    if(!size_hook_done_){
      // Screenshots only: HT_LAUNCHER_SIZE=1280x720 resizes the launcher window (the app opens it at 900x700).
      size_hook_done_=true;
      int w=0,h=0,n=0;
      if(const char* size=std::getenv("HT_LAUNCHER_SIZE");size&&std::sscanf(size,"%dx%d",&w,&h)==2&&w>0&&h>0)
        if(SDL_Window** windows=SDL_GetWindows(&n)){if(n>0){SDL_SetWindowSize(windows[0],w,h);SDL_SetWindowPosition(windows[0],0,0);}SDL_free(windows);}
    }
    pad_.Poll(io);
    const ImVec2 o=ImGui::GetWindowPos();
    const float W=io.DisplaySize.x,H=io.DisplaySize.y;
    g_narrow=W/g_scale<1000;
    auto* draw=ImGui::GetWindowDrawList();
    // Scene: animation runs only while the window is visible and focused and the game has not started.
    const bool animate=background_==kAnimated&&!launching_&&(force_animation_||lv::WindowActive());
    LoadBackground();FitLogo();
    g_scene=scene_art_.get();
    scene_.Advance(animate,io.DeltaTime,!AtHome());
    const auto t0=std::chrono::steady_clock::now();
    const int vertices_before=draw->VtxBuffer.Size;
    scene_.Draw(draw,o,ImVec2(o.x+W,o.y+H),reinterpret_cast<ImTextureID>(scene_art_.get()),background_==kAnimated,g_scale);
    if(timing_){
      const double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t0).count();
      timing_us_+=us;timing_vertices_=draw->VtxBuffer.Size-vertices_before;
      if(++timing_frames_>=120){std::fprintf(stderr,"[ht-launcher-view] scene build avg %.1f us/frame, %d vertices, animating=%d\n",timing_us_/timing_frames_,timing_vertices_,animate?1:0);timing_us_=0;timing_frames_=0;}
    }
    // LB / RB (and Ctrl+Tab) switch pages while no text box has the keyboard.
    if(!io.WantTextInput&&!keys_.waiting()){
      int delta=0;
      if(ImGui::IsKeyPressed(ImGuiKey_GamepadL1,false))delta=-1;
      else if(ImGui::IsKeyPressed(ImGuiKey_GamepadR1,false))delta=1;
      else if(io.KeyCtrl&&ImGui::IsKeyPressed(ImGuiKey_Tab,false))delta=io.KeyShift?-1:1;
      if(delta){
        select_tab_=(tab_+delta+kTabCount)%kTabCount;help_title_.clear();enter_page_=select_tab_!=kHome;
      }
    }
    pad_kind_=buttons::PadKind(button_icons_,pads_.Poll());
    TopBar(io,o);
    // The save editor reads the game in the background, so that its page opens at once.
    if(const double now=ImGui::GetTime();now>next_prepare_&&mode::Reworked()&&state_->succeeded&&!state_->busy&&!launching_){
      next_prepare_=now+1;
      if(now>2&&!desk_.Prepared(root_)&&!instance::Running(OriginalData()))desk_.Prepare(root_);
    }
    if(AtHome())HomeOverlay(io,o);else Panel(io,o);
    StatusStrip(io,o);
    const lv::MenuItem items[kTabCount]={
      {TR("Início","Home","Inicio"),lv::Icon::Home},{TR("Gráficos","Graphics","Gráficos"),lv::Icon::Graphics},
      {TR("Editor de save","Save editor","Editor de partida"),lv::Icon::Edit},{TR("Controles","Controls","Controles"),lv::Icon::Controls},
      {TR("Conquistas","Achievements","Logros"),lv::Icon::Trophy},{TR("Mods","Mods","Mods"),lv::Icon::Mods},
      {TR("Configurações","Settings","Configuración"),lv::Icon::Settings},{TR("Diagnóstico","Diagnostics","Diagnóstico"),lv::Icon::Diagnostics}};
    // Switch in this frame so a click never waits for another input event to show the new page.
    const float side=S(16),h=S(kMenuH),top=o.y+H-S(14)-h,play_w=S(g_narrow?136:150);
    const bool sony=pad_kind_==buttons::kPlayStation,nintendo=pad_kind_==buttons::kNintendo;
    const int pressed=lv::DrawMenu(draw,ImVec2(o.x+side,top),W-2*side-S(18)-play_w,h,items,kTabCount,tab_,g_scale,sony?"L1":nintendo?"L":"LB",sony?"R1":nintendo?"R":"RB");
    if(pressed>=0){
      if(pressed==kHome)news_open_=false;
      ChangeTab(pressed);
    }
    if(lv::PlayButton("###play",TR("JOGAR","PLAY","JUGAR"),ImVec2(o.x+W-side-play_w,top),ImVec2(play_w,h),g_scale,state_->succeeded&&!state_->busy,AtHome()))StartGame();
    lv::FocusFound();
    // Up from PLAY goes to the page and not past it; so does an arrow while nothing has the focus.
    const bool up=ImGui::IsKeyPressed(ImGuiKey_UpArrow,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadDpadUp,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadLStickUp,false);
    const bool down=ImGui::IsKeyPressed(ImGuiKey_DownArrow,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadDpadDown,false)||ImGui::IsKeyPressed(ImGuiKey_GamepadLStickDown,false);
    if((up||down)&&!AtHome()&&!io.WantTextInput&&!keys_.waiting()&&!ImGui::IsPopupOpen("",ImGuiPopupFlags_AnyPopup)&&((up&&ImGui::IsItemFocused())||!nav_seen_))enter_page_=true;
    nav_seen_=io.NavVisible;
  }
  void TopBar(ImGuiIO& io,ImVec2 o){
    auto* draw=ImGui::GetWindowDrawList();
    const bool home=AtHome();
    const float W=io.DisplaySize.x,h=S(40),y=o.y+S(17),gap=S(6),logo_h=S(home?66:g_narrow?44:52);
    const ImVec2 at(o.x+S(22),o.y+S(home||!g_narrow?13:16));
    if(header_logo_){
      const float logo_w=logo_h*float(header_logo_->width)/float(header_logo_->height);
      lv::DrawLogo(draw,at,logo_w+1,logo_h,g_scale,reinterpret_cast<ImTextureID>(header_logo_.get()),int(header_logo_->width),int(header_logo_->height));
    }else lv::DrawLogo(draw,at,S(200),logo_h,g_scale,ImTextureID(0),0,0);
    if(ImGui::IsMouseHoveringRect(at,ImVec2(at.x+S(170),at.y+logo_h)))ImGui::SetTooltip("Hydro Thunder Hurricane: Recompiled\n%s",HT_BUILD_STAMP);
    // From the right: the language, and on Home what's new and the HD textures.
    float x=o.x+W-S(22);
    const auto place=[&](const char* label,const lv::SlantLook& look){
      const float w=lv::SlantWidth(label,g_scale,look);x-=w;
      ImGui::SetCursorScreenPos(ImVec2(x,y));
      const bool pressed=lv::SlantButton(label,ImVec2(w,h),g_scale,look);
      x-=gap;return pressed;
    };
    std::string code=UiCode(ui_lang_);for(char& c:code)c=char(std::toupper(static_cast<unsigned char>(c)));
    code=code.substr(0,2)+"###language";
    lv::SlantLook flag;flag.lead=33;flag.value=ui_lang_;flag.draw=[](ImDrawList* d,ImVec2 c,float,int language){Flag(d,ImVec2(c.x-S(12),c.y-S(8)),language);};
    if(place(code.c_str(),flag))ImGui::OpenPopup("##languages");
    LanguageList(ImVec2(o.x+W-S(22),y+h+S(6)));
    if(home){
      lv::SlantLook star;star.lead=26;star.draw=[](ImDrawList* d,ImVec2 c,float,int){lv::DrawIcon(d,lv::Icon::News,c,S(8),IM_COL32(76,195,247,255));};
      if(place(TR("Novidades###news","What's new###news","Novedades###news"),star)){news_open_=true;reset_scroll_=true;}
      const auto hd=HdLabel()+"###hd_textures";
      if(place(hd.c_str(),{}))open_hd_=true;
      if(updater_.Now().phase==update::Updater::Phase::kAvailable){
        const auto fresh=TR("Atualização ","Update ","Actualización ")+updater_.Now().version+"###update";
        lv::SlantLook look;look.on=true;
        const float w=lv::SlantWidth(fresh.c_str(),g_scale,look);
        ImGui::SetCursorScreenPos(ImVec2(o.x+W-S(22)-w-S(10),y+h+S(8)));
        if(lv::SlantButton(fresh.c_str(),ImVec2(w,h),g_scale,look))OpenUpdate();
      }
      return;
    }
    // The parts of the page, or its name.
    const ImVec2 tabs(o.x+S(g_narrow?168:200),y);
    ImGui::SetCursorScreenPos(tabs);
    const char* title=nullptr;
    const auto pick=[&](const char* id,const char* const* labels,int count,int now){
      const int next=lv::SubTabs(id,labels,count,now,g_scale,x-tabs.x);
      if(next!=now){reset_scroll_=true;help_title_.clear();}
      return next;
    };
    if(tab_==kGraphics){
      const char* subs[]={TR("Tela e imagem","Display and image","Pantalla e imagen"),TR("Quadros e perfil","Frames and profile","Cuadros y perfil"),TR("Efeitos","Effects","Efectos")};
      const int count=3;
      sub_[kGraphics]=pick("graphics_sub",subs,count,std::min(sub_[kGraphics],count-1));
    }else if(tab_==kSaveEditor&&mode::Reworked()&&state_->succeeded){
      const auto subs=SavePage::Tabs();
      desk_.Page()=pick("desk_sub",subs.data(),int(subs.size()),desk_.Page());
    }else if(tab_==kMods&&!mods_.Configuring()){
      const std::string installed=std::string(TR("Barcos instalados","Installed boats","Barcos instalados"))+(mods_.Updates()?" ("+std::to_string(mods_.Updates())+TR(" para atualizar"," to update"," para actualizar")+")":"");
      const char* subs[]={installed.c_str(),TR("Descobrir","Discover","Descubrir")};
      sub_[kMods]=pick("mods_sub",subs,2,std::min(sub_[kMods],1));
    }else if(tab_==kSettings){
      const char* subs[]={TR("Geral","General","General"),TR("Saves e dados","Saves and data","Partidas y datos"),TR("Jogo e DLC","Game and DLC","Juego y DLC")};
      sub_[kSettings]=pick("settings_sub",subs,3,std::min(sub_[kSettings],2));
    }else title=tab_==kHome?news_open_?TR("Novidades","What's new","Novedades"):TR("Preparar o jogo","Prepare the game","Preparar el juego"):tab_==kControls?TR("Controles","Controls","Controles"):
        tab_==kTrophies?TR("Conquistas","Achievements","Logros"):tab_==kDiagnostics?TR("Diagnóstico","Diagnostics","Diagnóstico"):tab_==kMods?mods_.Title():TR("Editor de save","Save editor","Editor de partida");
    if(title){PushName();const float fs=ImGui::GetFontSize();draw->AddText(ImVec2(tabs.x+S(6),y+(h-fs)/2),IM_COL32(240,248,255,255),title);ImGui::PopFont();}
  }
  // Two games would write the same save, and a running game writes over a save changed here.
  bool GameRunning(){
    if(!instance::Running(OriginalData()))return false;
    SetStatus(TR("O jogo está aberto. Feche-o antes de continuar.","The game is running. Close it before continuing.","El juego está abierto. Ciérralo antes de continuar."),true);
    return true;
  }
  void StartGame(){
    if(GameRunning()||!SaveAll())return;
    try{
      desk_.Settle();
      LaunchGame(binary_root_);
      launching_=true;  // the scene stops now; the launcher closes right after
      SDL_Event quit{};quit.type=SDL_EVENT_QUIT;SDL_PushEvent(&quit);
    }catch(const std::exception& error){SetStatus(Failure(error),true);}
  }
  // Home when the game is ready: the scene, how things are at the left and the mode at the right, over PLAY.
  void HomeOverlay(ImGuiIO& io,ImVec2 o){
    auto* draw=ImGui::GetWindowDrawList();
    const float W=io.DisplaySize.x,bottom=o.y+io.DisplaySize.y-S(88),left=o.x+S(28);
    const ImVec2 pair=S2(g_narrow?236:266,44);
    const ImVec2 mode_at(o.x+W-S(g_narrow?22:26)-pair.x,bottom-pair.y);
    ModeSelector(mode_at,pair);
    ProfileLine();
    const std::string gpu=gpu_.Name();
    std::string lines[2]={profile_line_,std::to_string(kOutputHeights[resolution_])+"p · Vulkan Native · "+(gpu.empty()?TR("detectando a GPU...","detecting the GPU...","detectando la GPU..."):gpu)};
    const float room=mode_at.x-S(20)-left;
    const auto text=[&](ImVec2 p,ImU32 colour,const std::string& t){const auto shown=lv::Shorten(t,room);draw->AddText(ImVec2(p.x+S(1),p.y+S(1)),IM_COL32(0,12,26,200),shown.c_str());draw->AddText(p,colour,shown.c_str());};
    ImGui::PushFont(theme::GetFonts().body,theme::kSizeSmall);
    const float fs=ImGui::GetFontSize(),step=fs*1.45f;
    for(int i=0;i<2;++i)text(ImVec2(left,bottom-S(3)-step*float(2-i)+(step-fs)),IM_COL32(211,229,243,255),lines[i]);
    ImGui::PopFont();
    PushSize(kFontPage);
    const float hs=ImGui::GetFontSize(),y=bottom-S(9)-2*step-hs;
    FilledCheck(draw,ImVec2(left+S(10),y+hs/2),S(10));
    text(ImVec2(left+S(30),y),IM_COL32(244,250,255,255),TR("PRONTO PARA JOGAR","READY TO PLAY","LISTO PARA JUGAR"));
    ImGui::PopFont();
  }
  // The pages other than Home: straight on the water.
  void Panel(ImGuiIO& io,ImVec2 o){
    const float W=io.DisplaySize.x,H=io.DisplaySize.y,width=std::min(W-S(52),S(1400));
    ImGui::SetCursorScreenPos(ImVec2(o.x+(W-width)/2-S(8),o.y+S(94)-S(7)));
    ImGui::BeginChild("LauncherBody",ImVec2(width+S(16),std::max(S(120),H-S(94)-S(122)+S(7))),ImGuiChildFlags_NavFlattened,ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
    if(enter_page_){enter_page_=false;lv::FocusNext();}
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,S2(10,9));
    if(tab_!=kSaveEditor)loaded_tab_=-1;  // re-read the saves when that page is opened again
    const auto page=[&](float most,auto draw){
      if(reset_scroll_){ImGui::SetNextWindowScroll(ImVec2(0,0));reset_scroll_=false;}
      BeginColumn("page",ImVec2(std::min(ImGui::GetContentRegionAvail().x,S(most)+S(16)),0));draw();EndColumn();
    };
    switch(tab_){
      case kHome:page(1000,[&]{if(news_open_){
          if(StyledButton(TR("Voltar ao início###news_back","Back to Home###news_back","Volver al inicio###news_back"),ImVec2(0,S(kButtonH)),false))news_open_=false;
          ImGui::Dummy(ImVec2(1,S(4)));News();
        }else PrepareCard();});
        break;
      case kGraphics:sub_[kGraphics]==2?TwoColumns([&]{EffectsPage();}):sub_[kGraphics]==1?TwoColumns([&]{FramesPage();}):TwoColumns([&]{GraphicsPage();});break;
      case kSaveEditor:
        if(mode::Reworked()&&state_->succeeded&&desk_.Page()==0)SaveTab();  // three columns of its own
        else page(1400,[&]{SaveTab();});
        break;
      case kControls:page(1400,[&]{Controls();});break;
      case kTrophies:TrophiesPage();break;
      case kMods:
        mods_.Follow(imgui_drawer(),binary_root_,root_);
        if(const int go=mods_.Go();go>=0)sub_[kMods]=go;
        if(mods_.Configuring())page(1400,[&]{mods_.Workshop();});
        else{if(sub_[kMods]==0)mods_.Installed(state_->succeeded);else page(1400,[&]{mods_.Discover(state_->succeeded);});mods_.Modals();}
        break;
      case kSettings:if(sub_[kSettings]==0)TwoColumns([&]{SettingsPage();},false);else page(sub_[kSettings]==2?1400:900,[&]{SettingsPage();});break;
      default:DiagnosticsPage();break;
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
  }
  // Options at the left, and at the right what the one in focus is.
  template<class F> void TwoColumns(F left,bool picture=true){
    const float all=ImGui::GetContentRegionAvail().x,gap=S(g_narrow?6:16),a=(all-gap)*(1.62f/2.62f);
    if(reset_scroll_){ImGui::SetNextWindowScroll(ImVec2(0,0));reset_scroll_=false;}
    BeginColumn("options",ImVec2(a,0));left();EndColumn();
    ImGui::SameLine(0,gap);
    BeginColumn("help");
    if(const auto* art=picture?EffectsArt():nullptr){
      const float w=ImGui::GetContentRegionAvail().x,h=w*float(art->height)/float(art->width);
      const ImVec2 p=ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddImageRounded(reinterpret_cast<ImTextureID>(art),p,ImVec2(p.x+w,p.y+h),ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,S(4));
      ImGui::Dummy(ImVec2(w,h));
      if(tab_==kGraphics&&sub_[kGraphics]==0)Muted(SceneLine().c_str());
      ImGui::Dummy(ImVec2(1,S(4)));
    }
    if(!help_title_.empty()){
      PushSize(kFontTitle);ImGui::TextWrapped("%s",help_title_.c_str());ImGui::PopFont();
      ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,S2(10,6));Muted(help_text_.c_str());ImGui::PopStyleVar();
    }
    EndColumn();
  }
  void Lit(const lv::Row& row,const char* title,const std::string& text){if(row.lit||help_title_.empty()||help_title_==title){help_title_=title;help_text_=text;}}
  static const char* const* OffOn(){static const char* names[2];names[0]=TR("Não","No","No");names[1]=TR("Sim","Yes","Sí");return names;}
  // Yes or no, as an option row: any press turns it over.
  void Toggle(const char* id,const char* label,bool* value,const std::string& help){
    const auto row=lv::OptionRow(id,label,OffOn()[*value],g_scale);
    if(row.open||row.step)*value=!*value;
    Lit(row,label,help);
  }
  // Line above the menu: the last message, or the race keys.
  std::string status_seen_;double status_since_=0;
  void StatusStrip(ImGuiIO& io,ImVec2 o){
    auto* draw=ImGui::GetWindowDrawList();
    const float W=io.DisplaySize.x,H=io.DisplaySize.y,h=S(34);
    std::string status;
    {std::lock_guard lock(state_->mutex);
      // What was done is told for some seconds, a warning for longer. While files are prepared, or missing, it stays.
      const double now=ImGui::GetTime();
      if(state_->status!=status_seen_){status_seen_=state_->status;status_since_=now;}
      else if(!status_seen_.empty()&&state_->succeeded&&!state_->busy&&now-status_since_>(5+status_seen_.size()*.04)*(state_->warning?3:1)){state_->status.clear();status_seen_.clear();state_->warning=false;}
      status=state_->status;}
    const bool ok=state_->succeeded,home=AtHome(),desk=tab_==kSaveEditor&&ok&&mode::Reworked();
    float top=o.y+H-S(83)-h,right=o.x+W-S(26);
    if(desk)right=desk_.Buttons(ImVec2(right,top),h)-S(16);
    if(status.empty()&&(home||ok))return;  // Home stays clean; there the fields and the buttons need the room
    if(home)top-=S(94);  // over the lines of Home
    const float icon_r=S(10),icon_x=o.x+S(26)+icon_r,text_x=icon_x+icon_r+S(10),text_w=std::max(S(80),right-text_x);
    std::string text=status;
    if(status.empty()&&!ok)text=TR("Prepare os arquivos do jogo para liberar o botão Jogar.","Prepare the game files to enable Play.","Prepara los archivos del juego para activar Jugar.");
    PushSize(kFontSmall);
    const float fs=ImGui::GetFontSize(),text_h=ImGui::CalcTextSize(text.c_str(),nullptr,false,text_w).y;
    if(home){
      const ImVec2 size=ImGui::CalcTextSize(text.c_str(),nullptr,false,text_w);
      draw->AddRectFilled(ImVec2(icon_x-icon_r-S(8),top+(h-size.y)/2-S(8)),ImVec2(text_x+size.x+S(12),top+(h+size.y)/2+S(8)),IM_COL32(3,20,37,225),S(4));
    }
    if(ok&&!(state_->warning&&!status.empty()))FilledCheck(draw,ImVec2(icon_x,top+h/2),icon_r);else Warning(draw,ImVec2(icon_x,top+h/2),icon_r);
    if(!text.empty())draw->AddText(ImGui::GetFont(),fs,ImVec2(text_x,top+(h-text_h)/2),IM_COL32(240,248,255,255),text.c_str(),nullptr,text_w);
    ImGui::PopFont();
  }
  bool DlcInstalled()const{return dlc::Installed(OriginalData());}
  void GameCard(){
    BeginCard("GameCard");
    CardTitle(TR("Jogo e update","Game and title update","Juego y actualización"),nullptr);
    Colored(kGreen,TR("Prontos para jogar (update 0.0.2.1)","Ready to play (title update 0.0.2.1)","Listos para jugar (actualización 0.0.2.1)"));
    ElidedPath(U8(root_));
    ImGui::Spacing();
    ImGui::BeginDisabled(state_->busy);
    ButtonFlow flow;
    if(flow.Button(TR("Trocar pasta do jogo...###existing","Change game folder...###existing","Cambiar carpeta del juego...###existing"),false))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-4},nullptr,nullptr,false);
    if(flow.Button(TR("Gerenciar instalação###manage","Manage installation###manage","Administrar instalación###manage"),false))manage_install_=true;
    ImGui::EndDisabled();
    EndCard();
  }
  void DlcCard(){
    BeginCard("DlcCard");
    CardTitle(TR("Conteúdo adicional (DLC)","Additional content (DLC)","Contenido adicional (DLC)"),nullptr);
    if(DlcInstalled()){
      Colored(kGreen,TR("Instalado: pistas e barcos extras ativos.","Installed: extra tracks and boats active.","Instalado: pistas y barcos extra activos."));
      ImGui::Spacing();
      ImGui::BeginDisabled(state_->busy);
      if(StyledButton(TR("Remover DLC...###dlc_remove","Remove DLC...###dlc_remove","Quitar DLC...###dlc_remove"),ImVec2(0,S(kButtonH)),false)&&!GameRunning())open_dlc_modal_=true;
      ImGui::EndDisabled();
    }else{
      Muted(TR("Opcional: pacote LIVE/CON/PIRS ou pasta com Pack01.apf. Os arquivos escolhidos são apenas lidos.",
               "Optional: LIVE/CON/PIRS package or a folder with Pack01.apf. The chosen files are only read.",
               "Opcional: paquete LIVE/CON/PIRS o carpeta con Pack01.apf. Los archivos elegidos solo se leen."));
      ImGui::Spacing();
      ImGui::BeginDisabled(state_->busy);
      ButtonFlow flow;
      if(flow.Button(TR("Instalar DLC (arquivo)...###dlc_file","Install DLC (file)...###dlc_file","Instalar DLC (archivo)...###dlc_file"),true))SDL_ShowOpenFileDialog(Selected,new Picker{state_,-6},nullptr,nullptr,0,nullptr,false);
      if(flow.Button(TR("Pasta...###dlc_folder","Folder...###dlc_folder","Carpeta...###dlc_folder"),false))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-6},nullptr,nullptr,false);
      if(dlc::CanRestore(OriginalData())&&flow.Button(TR("Restaurar DLC removida###dlc_restore","Restore removed DLC###dlc_restore","Restaurar DLC quitado###dlc_restore"),false)&&!GameRunning())
        try{dlc::Restore(OriginalData());SetStatus(TR("DLC de volta. Ela aparece no jogo na próxima abertura.","DLC restored. It shows up in the game the next time it starts.","DLC restaurado. Aparece en el juego la próxima vez que se abra."));}
        catch(const std::exception& error){SetStatus(Failure(error),true);}
      ImGui::EndDisabled();
    }
    EndCard();
  }
  // The folder the game will be prepared in for this choice (the same rule as the Prepare button).
  std::filesystem::path RootFor(const std::string& source)const{
    if(source.empty())return root_;
    const auto path=std::filesystem::u8path(source);std::error_code ec;
    auto selected=std::filesystem::is_directory(path,ec) ? path : path.parent_path();
    if(selected.filename()=="game_data" && std::filesystem::is_directory(selected.parent_path()/"user_data",ec))selected=selected.parent_path();
    return selected;
  }
  // Looks at a chosen file as soon as it is chosen, without holding the window.
  void ShowCheck(int slot,const std::string& source){
    auto& c=checks_[slot];
    const double now=ImGui::GetTime();
    if(source!=c.seen){c.seen=source;c.since=now;}
    const bool running=c.result.valid();
    if(running&&c.result.wait_for(std::chrono::seconds(0))==std::future_status::ready){c.problem=c.result.get();c.known=true;}
    // Half a second after the last key, so a typed path is not checked letter by letter.
    if(!c.result.valid()&&c.path!=source&&(source.empty()||now-c.since>.5)){
      c.path=source;c.known=false;c.problem.clear();
      if(!source.empty())c.result=std::async(std::launch::async,[slot,source]()->std::string{
        try{return CheckSource(slot,std::filesystem::u8path(source));}catch(const std::exception& error){return error.what();}});
    }
    if(source.empty())return;
    PushSize(kFontSmall);
    if(c.path!=source||!c.known)Colored(kMuted,TR("Conferindo...","Checking...","Comprobando..."));
    else if(c.problem.empty())Colored(kGreen,TR("Pode ser usado.","Can be used.","Se puede usar."));
    else Colored(kWarn,ErrorText(c.problem,g_ui_lang).c_str());
    ImGui::PopFont();
  }
  // Why the Prepare button is off; empty when it can be pressed.
  std::string MissingSources(const std::array<std::string,3>& sources){
    bool any=false;
    for(int i=0;i<3;++i)if(!sources[i].empty()){
      any=true;
      if(checks_[i].path!=sources[i]||!checks_[i].known)return TR("Conferindo os arquivos...","Checking the files...","Comprobando los archivos...");
      if(!checks_[i].problem.empty())return TR("Troque o arquivo marcado em laranja.","Replace the file marked in orange.","Cambia el archivo marcado en naranja.");
    }
    const std::string key=sources[0]+"\n"+sources[2]+(state_->busy?"b":"");
    if(key!=need_key_){  // the disk is looked at only when a choice changes
      need_key_=key;need_.clear();
      const auto root=RootFor(sources[0]);std::error_code ec;
      if(!ReadyForLaunch(root)){
        if(sources[0].empty()&&!std::filesystem::exists(root/"imports/jogo/default-original.xex",ec))need_=TR("Falta escolher o jogo.","The game is still missing.","Falta elegir el juego.");
        if(sources[2].empty()&&!std::filesystem::exists(root/"imports/update/default.xexp",ec)){if(!need_.empty())need_+=' ';need_+=TR("Falta escolher o update.","The title update is still missing.","Falta elegir la actualización.");}
      }else if(!any&&state_->succeeded)need_=TR("Escolha acima o que quer instalar ou trocar.","Choose above what to install or replace.","Elige arriba qué instalar o cambiar.");
    }
    return need_;
  }
  void PrepareCard(){
    std::array<std::string,3> sources;
    { std::lock_guard lock(state_->mutex); sources=state_->sources; }
    BeginCard("PrepareCard",ImVec2(0,0));
    CardTitle(TR("Preparar os arquivos","Prepare the files","Preparar los archivos"),
              TR("Use sua cópia do jogo. Os arquivos escolhidos só são lidos; a versão pronta fica numa pasta separada.",
                 "Use your copy of the game. The chosen files are only read; the prepared version goes to a separate folder.",
                 "Usa tu copia del juego. Los archivos elegidos solo se leen; la versión preparada queda en una carpeta aparte."));
    ImGui::BeginDisabled(state_->busy);
    {
      ButtonFlow flow;
      if(state_->succeeded&&flow.Button(TR("Voltar ao início###back_home","Back to Home###back_home","Volver al inicio###back_home"),false))manage_install_=false;
      if(flow.Button(TR("Usar pasta do jogo já preparada...###existing2","Use an already prepared game folder...###existing2","Usar carpeta del juego ya preparada...###existing2"),false))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-4},nullptr,nullptr,false);
      if(!state_->succeeded&&!found_.empty()&&flow.Button(TR("Usar o jogo encontrado aqui perto###found","Use the game found nearby###found","Usar el juego encontrado cerca###found"),true)){
        std::lock_guard lock(state_->mutex);state_->save_folder=U8(found_);state_->save_action=4;
      }
    }
    if(!state_->succeeded&&!found_.empty())ElidedPath(U8(found_));
    if(!state_->succeeded)Muted(resuming_ ?
      TR("A preparação anterior não terminou. Os arquivos que você tinha escolhido estão abaixo: confira e clique em Preparar arquivos.",
         "The previous preparation did not finish. The files you had chosen are below: check them and click Prepare files.",
         "La preparación anterior no terminó. Los archivos que habías elegido están abajo: compruébalos y pulsa Preparar archivos.") :
      TR("Você pode pular esta parte: as outras abas já funcionam sem o jogo.","You can skip this for now: the other tabs already work without the game.","Puedes omitir esto por ahora: las otras pestañas ya funcionan sin el juego."));
    const char* titles[]={TR("1. Jogo","1. Game","1. Juego"),"2. DLC",TR("3. Update","3. Title update","3. Actualización")};
    const char* help[]={TR("Pasta com default.xex e Base.apf, ISO de Xbox 360 ou pacote original.",
                           "Folder with default.xex and Base.apf, Xbox 360 ISO or original package.",
                           "Carpeta con default.xex y Base.apf, ISO de Xbox 360 o paquete original."),
                        TR("Pacote LIVE/CON/PIRS, mesmo sem extensão, ou pasta com Pack01.apf. Opcional.",
                           "LIVE/CON/PIRS package, even without an extension, or a folder with Pack01.apf. Optional.",
                           "Paquete LIVE/CON/PIRS, aunque no tenga extensión, o carpeta con Pack01.apf. Opcional."),
                        TR("Arquivo UPDATE, default.xexp ou pasta extraída. Esta build usa o update 0.0.2.1.",
                           "UPDATE file, default.xexp or extracted folder. This build uses title update 0.0.2.1.",
                           "Archivo UPDATE, default.xexp o carpeta extraída. Esta build usa la actualización 0.0.2.1.")};
    for(int slot=0;slot<3;++slot) {
      ImGui::PushID(slot); ImGui::Separator();
      const bool installed=slot==1 ? DlcInstalled() : ReadyForLaunch(root_);
      PushSize(kFontTitle);ImGui::TextUnformatted(titles[slot]);ImGui::PopFont();ImGui::SameLine();
      Colored(installed ? kGreen : ImVec4(.7f,.74f,.8f,1),installed ? TR("instalado","installed","instalado") :
              slot==1 ? TR("opcional","optional","opcional") : TR("necessário","required","necesario"));
      Muted(help[slot]);
      std::array<char,4096> path{};
      std::strncpy(path.data(),sources[slot].c_str(),path.size()-1);
      ImGui::SetNextItemWidth(std::max(S(120),ImGui::GetContentRegionAvail().x-S(200)));
      if(ImGui::InputText("##path",path.data(),path.size())) {
        std::lock_guard lock(state_->mutex);state_->sources[slot]=path.data();
      }
      ImGui::SameLine();
      if(StyledButton(TR("Arquivo###file","File###file","Archivo###file"),ImVec2(S(90),0),false)) SDL_ShowOpenFileDialog(Selected,new Picker{state_,slot},nullptr,nullptr,0,nullptr,false);
      ImGui::SameLine();
      if(StyledButton(TR("Pasta###folder","Folder###folder","Carpeta###folder"),ImVec2(S(90),0),false)) SDL_ShowOpenFolderDialog(Selected,new Picker{state_,slot},nullptr,nullptr,false);
      ShowCheck(slot,sources[slot]);
      ImGui::PopID();
    }
    ImGui::EndDisabled();
    ImGui::Spacing();
    if(state_->importing){
      const uint64_t done=state_->control.done,total=state_->control.total;
      ImGui::ProgressBar(total?float(double(done)/double(total)):-float(ImGui::GetTime()),ImVec2(std::max(S(120),ImGui::GetContentRegionAvail().x-S(140)),S(kButtonH)),total?nullptr:"");
      ImGui::SameLine();
      ImGui::BeginDisabled(state_->control.cancel);
      if(StyledButton(TR("Cancelar###import_cancel","Cancel###import_cancel","Cancelar###import_cancel"),ImVec2(S(120),S(kButtonH)),false))state_->control.cancel=true;
      ImGui::EndDisabled();
    }
    const std::string missing=MissingSources(sources);
    ImGui::BeginDisabled(state_->busy||!missing.empty());
    if(StyledButton(TR("Preparar arquivos###prepare","Prepare files###prepare","Preparar archivos###prepare"),S2(200,36),true)&&!GameRunning()) {
      SavePending(sources);
      if(worker_.joinable()) worker_.join();
      std::array<std::filesystem::path,3> paths;
      { std::lock_guard lock(state_->mutex); for(int i=0;i<3;++i) paths[i]=std::filesystem::u8path(state_->sources[i]); }
      bool start=true;
      if(!paths[0].empty()){
        root_=RootFor(sources[0]);
        paths_.cache_root=NativeCache(root_);
        user_data_=UserDataRoot(root_);
        if (ReadyForLaunch(root_)) {
          try {
            extras::RememberSource(root_, paths[0]);
            RememberLibrary(root_);
            paths[0].clear();
          } catch (const std::exception& error) {
            SetStatus(Failure(error),true);
            start=false;
          }
        }
      }
      if(start){
      state_->busy=true;state_->succeeded=false;state_->warning=false;
      worker_=std::thread([state=state_,root=root_,paths] {
        auto report=[state](std::string message) { const char* text=FindMessage(message,g_ui_lang);std::lock_guard lock(state->mutex);state->status=text?text:std::move(message); };
        try {ImportScope scope(*state);if(!ReadyForLaunch(root) || !paths[0].empty() || !paths[1].empty() || !paths[2].empty())PrepareContent(root,paths,report,&state->control);RememberLibrary(root);{std::error_code ec;std::filesystem::remove(PendingFile(),ec);}{std::lock_guard lock(state->mutex);state->sources={};}state->succeeded=true;
          report(TR("Pasta do jogo registrada. Os saves ficam junto do jogo (dá para mudar em Saves e registros).",
                    "Game folder registered. Saves stay next to the game (you can change it in Saves and logs).",
                    "Carpeta del juego registrada. Las partidas quedan junto al juego (se puede cambiar en Partidas y registros)."));}
        catch(const std::exception& error) {report(Failure(error));state->warning=true;}
        state->busy=false;
      });
      }
    }
    ImGui::EndDisabled();
    if(!state_->busy&&!missing.empty())Muted(missing.c_str());
    EndCard();
  }
  // ---- Pages (E09). The controls are the ones the launcher always had; only their place changed. ----
  // The game, the title update and the DLC.
  void GamePage(){
    if(state_->succeeded && !manage_install_){
      CardRow("GameAndDlc",.52f,[&]{GameCard();},[&]{DlcCard();});
      return;
    }
    PrepareCard();
  }
  std::string SceneLine()const{
    const int lines=image::Lines(internal_,kOutputHeights[resolution_]),out=kOutputHeights[resolution_];
    char line[200];
    std::snprintf(line,sizeof line,lines==out ? TR("A cena é desenhada em %dx%d, igual à saída.","The scene is drawn at %dx%d, same as the output.","La escena se dibuja en %dx%d, igual a la salida.") :
                  lines<out ? TR("A cena é desenhada em %dx%d e ampliada para a saída.","The scene is drawn at %dx%d and enlarged to the output.","La escena se dibuja en %dx%d y se amplía a la salida.") :
                              TR("A cena é desenhada em %dx%d e reduzida para a saída.","The scene is drawn at %dx%d and reduced to the output.","La escena se dibuja en %dx%d y se reduce a la salida."),lines*16/9,lines);
    return line;
  }
  void GraphicsPage(){
    CardTitle(TR("Tela","Display","Pantalla"),nullptr);
    const char* next=TR("Aplicado na próxima abertura do jogo.","Applied the next time the game starts.","Se aplica al abrir el juego.");
    {const char* modes[]={TR("Janela","Windowed","Ventana"),TR("Sem bordas","Borderless","Sin bordes"),TR("Tela cheia","Fullscreen","Pantalla completa")};
     const char* label=TR("Modo de exibição","Display mode","Modo de pantalla");
     Lit(Choice("display",label,&mode_,modes,3),label,std::string(TR("Sem bordas ocupa a tela toda e deixa trocar de programa na hora. Tela cheia usa a tela só para o jogo.","Borderless fills the screen and lets you switch programs at once. Fullscreen keeps the screen for the game alone.","Sin bordes ocupa toda la pantalla y permite cambiar de programa al instante. Pantalla completa usa la pantalla solo para el juego."))+"\n"+next);}
    {const char* shapes[image::kAspectCount]={TR("Automática (a da sua tela)","Automatic (your screen's)","Automática (la de tu pantalla)")};
     for(int i=1;i<image::kAspectCount;++i)shapes[i]=image::kAspects[i].text;
     const char* label=TR("Proporção da tela","Aspect ratio","Proporción de la pantalla");
     Lit(Choice("aspect",label,&aspect_,shapes,image::kAspectCount),label,std::string(TR("Uma imagem mais larga mostra mais dos lados; uma mais alta, mais em cima e embaixo. Nada fica esticado.","A wider picture shows more to the sides; a taller one, more above and below. Nothing is stretched.","Una imagen más ancha muestra más a los lados; una más alta, más arriba y abajo. Nada se estira."))+"\n"+next);}
    {std::string texts[kOutputCount];const char* sizes[kOutputCount];
     for(int i=0;i<kOutputCount;++i)sizes[i]=(texts[i]=image::SizeText(kOutputWidths[i],image::Aspect(aspect_))+" ("+std::to_string(kOutputHeights[i])+"p)").c_str();
     const char* label=TR("Resolução de saída","Output resolution","Resolución de salida");
     Lit(Choice("output",label,&resolution_,sizes,kOutputCount),label,std::string(TR("Tamanho da imagem que vai para a tela. O melhor é o da sua tela.","Size of the picture sent to the screen. Your screen's own size is best.","Tamaño de la imagen que va a la pantalla. Lo mejor es el de tu pantalla."))+"\n"+next);}
    MenuRows({"monitor","ht_present_tearing"});
    ImGui::Dummy(ImVec2(1,S(8)));
    CardTitle(TR("Imagem","Image","Imagen"),nullptr);
    {char native_label[64];std::snprintf(native_label,sizeof native_label,TR("Igual à saída (%dp)","Same as the output (%dp)","Igual a la salida (%dp)"),kOutputHeights[resolution_]);
     const char* labels[image::kInternalCount]={native_label,"960 x 540 (540p)","1280 x 720 (720p)","1600 x 900 (900p)","1920 x 1080 (1080p)","2560 x 1440 (1440p)","3840 x 2160 (2160p)"};
     const char* label=TR("Resolução interna","Internal resolution","Resolución interna");
     Lit(Choice("internal",label,&internal_,labels,image::kInternalCount),label,TR(
        "Tamanho em que o jogo desenha a cena 3D.\nIgual à saída: cada ponto da tela é desenhado de verdade.\nMaior que a saída: bordas ainda mais lisas, GPU bem mais carregada.\nMenor: mais leve e menos nítido.",
        "Size the game draws the 3D scene at.\nSame as the output: every pixel of the screen is really drawn.\nLarger than the output: even smoother edges, much heavier GPU load.\nSmaller: lighter and less sharp.",
        "Tamaño en que el juego dibuja la escena 3D.\nIgual a la salida: cada punto de la pantalla se dibuja de verdad.\nMayor que la salida: bordes aún más suaves, GPU mucho más cargada.\nMenor: más ligero y menos nítido."));}
    {// First which one, then its quality; the same setting as the anti-aliasing, whose work they do too.
     const char* labels[]={TR("Desligado","Off","Desactivado"),"AMD FSR 3.1","NVIDIA DLSS","Intel XeSS"};
     const char* label=TR("Upscaling","Upscaling","Upscaling");
     const auto why=[](int i)->const char*{const auto missing=i?image::Unavailable(image::kFsr+i-1):image::kUsable;return missing?UnavailableText(missing):nullptr;};
     const int before=image::Temporal(antialiasing_)?antialiasing_-image::kFsr+1:0;int now=before;
     Lit(Choice("upscaler",label,&now,labels,4,why),label,TR(
        "Junta vários quadros para alisar as bordas e pode desenhar a cena menor, com mais FPS.\nDLSS precisa de placa NVIDIA RTX. Quando um deles não está disponível, o motivo aparece ao lado.",
        "Combines several frames to smooth the edges and can draw the scene smaller, with more FPS.\nDLSS needs an NVIDIA RTX card. When one is not available, the reason is beside it.",
        "Combina varios cuadros para suavizar los bordes y puede dibujar la escena más pequeña, con más FPS.\nDLSS necesita una tarjeta NVIDIA RTX. Cuando uno no está disponible, el motivo aparece al lado."));
     if(now!=before)antialiasing_=now?image::kFsr+now-1:image::kSmaa;
     if(const auto missing=image::Unavailable(antialiasing_))
       Colored(kWarn,(std::string(labels[now])+": "+UnavailableText(missing)+TR(". O jogo vai usar SMAA.",". The game will use SMAA.",". El juego usará SMAA.")).c_str());}
#ifdef _WIN32
    if(image::RtxCard()!=0){
      const bool dlss_ok=ht::dlss::Installed(binary_root_);
      const bool dlss_busy=dlss_busy_.load();
      if(dlss_busy){
        const float frac=dlss_progress_.load();
        std::string st;{std::lock_guard lk(dlss_mutex_);st=dlss_status_;}
        if(st.starts_with("Downloading "))st=TR("Baixando ","Downloading ","Descargando ")+st.substr(12);
        else if(st.starts_with("Verified "))st=TR("Verificado: ","Verified ","Verificado: ")+st.substr(9);
        else if(st=="NVIDIA DLSS ready")st=TR("NVIDIA DLSS pronto","NVIDIA DLSS ready","NVIDIA DLSS listo");
        ImGui::TextWrapped("%s",st.c_str());
        ImGui::ProgressBar(frac,ImVec2(-1,S(14)),"");
        if(StyledButton(TR("Cancelar download do DLSS###cancel_dlss","Cancel DLSS download###cancel_dlss","Cancelar descarga de DLSS###cancel_dlss"),ImVec2(0,S(kButtonH)),false))dlss_stop_.store(true);
      }else if(dlss_ok){
        Colored(kMuted,TR("NVIDIA DLSS instalado (nvngx_dlss.dll e nvngx_dlssg.dll).","NVIDIA DLSS installed (nvngx_dlss.dll and nvngx_dlssg.dll).","NVIDIA DLSS instalado (nvngx_dlss.dll y nvngx_dlssg.dll)."));
        if(std::filesystem::is_regular_file(ht::dlss::InstallDir()/"nvngx_dlss.dll")){
          ImGui::SameLine();
          if(StyledButton(TR("Remover DLSS###rm_dlss","Remove DLSS###rm_dlss","Quitar DLSS###rm_dlss"),ImVec2(0,S(26)),false)){
            ht::dlss::Remove();
            if(antialiasing_==image::kDlss)antialiasing_=image::kSmaa;
            if(generation_==image::kGenerationDlss)generation_=0;
          }
        }
      }else{
        ImGui::Checkbox(TR("Aceito a licença do NVIDIA RTX SDK para baixar o DLSS###dlss_lic","I accept the NVIDIA RTX SDK license to download DLSS###dlss_lic","Acepto la licencia de NVIDIA RTX SDK para descargar DLSS###dlss_lic"),&dlss_accept_);
        ImGui::BeginDisabled(!dlss_accept_);
        if(StyledButton(TR("Baixar NVIDIA DLSS (63 MB)###get_dlss","Download NVIDIA DLSS (63 MB)###get_dlss","Descargar NVIDIA DLSS (63 MB)###get_dlss"),ImVec2(0,S(kButtonH)),false)){
          if(dlss_worker_.joinable())dlss_worker_.join();
          dlss_stop_.store(false);dlss_progress_.store(0.0f);dlss_busy_.store(true);
          {std::lock_guard lk(dlss_mutex_);dlss_error_.clear();dlss_status_=TR("Conectando à NVIDIA...","Connecting to NVIDIA...","Conectando con NVIDIA...");}
          dlss_worker_=std::thread([this]{
            try{
              ht::dlss::Download(ht::dlss::InstallDir(),[this](double f,const std::string& label){
                dlss_progress_.store(float(f));
                std::lock_guard lk(dlss_mutex_);dlss_status_=label;
              },&dlss_stop_);
            }catch(const std::exception& e){
              std::lock_guard lk(dlss_mutex_);dlss_error_=e.what();
            }
            dlss_busy_.store(false);
          });
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if(StyledButton(TR("Ver licença###dlss_lic_url","View license###dlss_lic_url","Ver licencia###dlss_lic_url"),ImVec2(0,S(kButtonH)),false))
          SDL_OpenURL(ht::dlss::kLicenseUrl);
      }
      std::string err;{std::lock_guard lk(dlss_mutex_);err=dlss_error_;}
      if(!err.empty())Colored(kWarn,err.c_str());
    }
#endif
    if(image::Temporal(antialiasing_)){
      const char* labels[image::kUpscaleModeCount]={TR("Tamanho nativo","Native size","Tamaño nativo"),TR("Qualidade","Quality","Calidad"),TR("Equilibrado","Balanced","Equilibrado"),TR("Desempenho","Performance","Rendimiento"),TR("Ultra desempenho","Ultra performance","Ultra rendimiento")};
      const char* label=TR("Qualidade do upscaling","Upscaling quality","Calidad del upscaling");
      Lit(Choice("upscale_mode",label,&upscale_mode_,labels,image::kUpscaleModeCount),label,TR("Tamanho nativo é a máxima qualidade. Os outros desenham a cena menor e ampliam: mais leves a cada passo.","Native size is the maximum quality. The others draw the scene smaller and enlarge it: lighter at each step.","Tamaño nativo es la máxima calidad. Los demás dibujan la escena más pequeña y la amplían: más ligeros en cada paso."));
    }
    {const char* label=TR("Nitidez","Sharpness","Nitidez");lv::Row row;
     lv::SliderRow("sharpness",label,&sharpness_,0,10,g_scale,&row);
     Lit(row,label,TR(
        "Realça os detalhes da imagem pronta. 0 = sem nitidez extra (a imagem como foi desenhada).",
        "Enhances the detail of the finished picture. 0 = no extra sharpening (the picture as drawn).",
        "Realza los detalles de la imagen final. 0 = sin nitidez extra (la imagen como fue dibujada)."));}
    if(image::HdTexturesInstalled(root_))Toggle("hd",TR("Texturas em HD","HD textures","Texturas en HD"),&hd_textures_,TR("Texturas refeitas em alta resolução, da pasta hd_textures. Usa mais memória de vídeo; desligue para ver as originais.",
             "Textures remade in high resolution, from the hd_textures folder. Uses more video memory; turn off to see the originals.",
             "Texturas rehechas en alta resolución, de la carpeta hd_textures. Usa más memoria de video; desactívalo para ver las originales."));
  }
  // The HD texture pack, at the top of Home: one button that says how it is, and a window with the rest (ht_hd_pack.h).
  void FollowHdPack(){
    using Phase=hd::Pack::Phase;
    // Another game folder, or a pack put in or taken out by hand.
    if(hd_root_!=root_||(!hd_pack_.Busy()&&hd_pack_.Now().installed!=image::HdTexturesInstalled(root_))){
      if(!hd_pack_.Busy()){
        hd_root_=root_;
        {const auto folder=extras::HdFolder(root_,binary_root_);if(folder.parent_path()==extras::BesideGame(root_))extras::PlayerFolder(root_,"hd_textures_download",{extras::GameFolder(root_)/"hd_textures_download"});hd_pack_.Open(folder,folder);}
        if(auto_update_)hd_pack_.Check();
      }
    }
    const auto view=hd_pack_.Now();
    if(view.phase==Phase::kDone&&hd_phase_!=Phase::kDone)hd_textures_=true;
    hd_phase_=view.phase;
  }
  std::string HdLabel(){
    const auto view=hd_pack_.Now();
    if(hd_pack_.Busy()){char label[96];std::snprintf(label,sizeof label,TR("Texturas HD: %d%%","HD textures: %d%%","Texturas HD: %d%%"),int(view.progress*100));return label;}
    return view.phase==hd::Pack::Phase::kError?TR("Texturas HD: ver o erro","HD textures: see the error","Texturas HD: ver el error"):
      view.partial?TR("Continuar texturas HD","Go on with HD textures","Continuar texturas HD"):
      view.update?TR("Atualizar texturas HD","Update HD textures","Actualizar texturas HD"):
      !view.installed?TR("Baixar texturas HD","Download HD textures","Descargar texturas HD"):
      hd_textures_?TR("Texturas HD ligadas","HD textures on","Texturas HD activadas"):TR("Texturas HD desligadas","HD textures off","Texturas HD desactivadas");
  }
  void HdModal(){
    using Phase=hd::Pack::Phase;
    FollowHdPack();
    if(open_hd_){ImGui::OpenPopup("###hd_pack");open_hd_=false;}
    ImGui::SetNextWindowSize(ImVec2(std::min(S(620),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(!BeginModal(TR("Texturas HD###hd_pack","HD textures###hd_pack","Texturas HD###hd_pack"),nullptr,ImGuiWindowFlags_NoResize))return;
    CloseOnBack();
    const auto view=hd_pack_.Now();
    const char* size=TR("Baixa cerca de 3,4 GB e ocupa 4,5 GB. Precisa de 6 GB livres durante a instalação.",
                        "Downloads about 3.4 GB and takes 4.5 GB. Needs 6 GB free while installing.",
                        "Descarga unos 3,4 GB y ocupa 4,5 GB. Necesita 6 GB libres durante la instalación.");
    if(!hd_pack_.Busy())ImGui::TextWrapped("%s",
      view.update?TR("Há uma versão nova do pacote. A atual continua valendo até a nova ficar pronta.","There is a new version of the pack. The current one stays until the new one is ready.","Hay una versión nueva del paquete. La actual sigue hasta que la nueva esté lista."):
      view.installed?(view.ours?TR("Instalado. Ligue ou desligue quando quiser.","Installed. Turn it on or off whenever you want.","Instalado. Actívalo o desactívalo cuando quieras."):
        TR("Há um pacote instalado por você na pasta hd_textures. Ligue ou desligue quando quiser.","There is a pack you installed in the hd_textures folder. Turn it on or off whenever you want.","Hay un paquete que instalaste en la carpeta hd_textures. Actívalo o desactívalo cuando quieras.")):
      view.partial?TR("O download parou no meio. Ele continua de onde parou.","The download stopped midway. It goes on from where it stopped.","La descarga se detuvo a la mitad. Continúa desde donde quedó."):size);
    if(view.phase==Phase::kError)Colored(kWarn,ErrorText(view.error,ui_lang_).c_str());
    if(view.installed&&!hd_pack_.Busy())ImGui::Checkbox(TR("Usar as texturas HD###use_hd","Use the HD textures###use_hd","Usar las texturas HD###use_hd"),&hd_textures_);
    ImGui::Spacing();
    ButtonFlow flow;
    if(hd_pack_.Busy()){
      char text[160];
      if(view.phase==Phase::kDownloading&&view.parts){
        std::snprintf(text,sizeof text,TR("Baixando a parte %d de %d: %.0f de %.0f MB","Downloading part %d of %d: %.0f of %.0f MB","Descargando la parte %d de %d: %.0f de %.0f MB"),
          int(view.part)+1,int(view.parts),double(view.bytes)/1048576,double(std::max(view.total,view.bytes))/1048576);
      }else if(view.phase==Phase::kUnpacking)
        std::snprintf(text,sizeof text,TR("Extraindo a parte %d de %d: %d de %d arquivos","Unpacking part %d of %d: %d of %d files","Extrayendo la parte %d de %d: %d de %d archivos"),int(view.part)+1,int(view.parts),int(view.bytes),int(view.total));
      else std::snprintf(text,sizeof text,"%s",view.phase==Phase::kRemoving?TR("Removendo...","Removing...","Quitando..."):view.phase==Phase::kInstalling?TR("Finalizando...","Finishing...","Finalizando..."):TR("Conectando...","Connecting...","Conectando..."));
      ImGui::TextWrapped("%s",text);
      if(view.phase!=Phase::kRemoving){
        // While unpacking, the bar is of this part alone: of everything, it would hardly move.
        ImGui::ProgressBar(view.phase==Phase::kUnpacking&&view.total?float(double(view.bytes)/double(view.total)):float(view.progress),ImVec2(-1,S(24)));
        Muted(TR("Se fechar o configurador ou abrir o jogo, o download para e depois continua de onde parou.","If you close the launcher or open the game, the download stops and later goes on from there.","Si cierras el configurador o abres el juego, la descarga se detiene y después continúa desde ahí."));
        ImGui::BeginDisabled(hd_pack_.Stopping());
        if(flow.Button(hd_pack_.Stopping()?TR("Cancelando...###stop_hd","Cancelling...###stop_hd","Cancelando...###stop_hd"):TR("Cancelar###stop_hd","Cancel###stop_hd","Cancelar###stop_hd"),false))hd_pack_.Cancel();
        ImGui::EndDisabled();
      }
    }else{
      ImGui::BeginDisabled(state_->busy);
      if(view.partial){
        if(flow.Button(TR("Continuar o download###get_hd","Go on with the download###get_hd","Continuar la descarga###get_hd"),true))hd_pack_.Download();
        if(flow.Button(TR("Descartar o que foi baixado###discard_hd","Discard what was downloaded###discard_hd","Descartar lo descargado###discard_hd"),false))hd_pack_.Discard();
      }else if(view.update){
        if(flow.Button(TR("Atualizar texturas HD###get_hd","Update HD textures###get_hd","Actualizar texturas HD###get_hd"),true))hd_pack_.Download();
      }else if(!view.installed){
        if(flow.Button(TR("Baixar texturas HD###get_hd","Download HD textures###get_hd","Descargar texturas HD###get_hd"),true))hd_pack_.Download();
      }
      if(view.ours&&flow.Button(TR("Remover texturas HD###remove_hd","Remove HD textures###remove_hd","Quitar texturas HD###remove_hd"),false))ImGui::OpenPopup("###confirm_hd");
      ImGui::EndDisabled();
      if(view.update)Muted(size);
    }
    if(flow.Button(TR("Fechar###close_hd","Close###close_hd","Cerrar###close_hd"),false))ImGui::CloseCurrentPopup();
    ImGui::SetNextWindowSize(ImVec2(std::min(S(520),ImGui::GetIO().DisplaySize.x-S(40)),0));
    if(BeginModal(TR("Remover texturas HD###confirm_hd","Remove HD textures###confirm_hd","Quitar texturas HD###confirm_hd"),nullptr,ImGuiWindowFlags_NoResize)){
      ImGui::TextWrapped("%s",TR("O jogo volta às texturas originais e 4,5 GB ficam livres. Para usar de novo, será preciso baixar outra vez.","The game goes back to the original textures and 4.5 GB are freed. To use them again you will have to download them again.","El juego vuelve a las texturas originales y se liberan 4,5 GB. Para usarlas de nuevo habrá que descargarlas otra vez."));
      ImGui::Spacing();
      if(StyledButton(TR("Remover###yes_hd","Remove###yes_hd","Quitar###yes_hd"),ImVec2(0,S(kButtonH)),true)){if(!GameRunning())hd_pack_.Remove();ImGui::CloseCurrentPopup();}
      ImGui::SameLine();
      if(StyledButton(TR("Manter###no_hd","Keep###no_hd","Conservar###no_hd"),ImVec2(0,S(kButtonH)),false))ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
    }
    ImGui::EndPopup();
  }
  // The picture's own options that Ian wants among the effects (27/12/2026).
  void ImageEffects(){
    CardTitle(TR("Imagem","Image","Imagen"),nullptr);
    if(image::Temporal(antialiasing_)){
      const char* labels[]={TR("Pelo upscaling","By the upscaling","Por el upscaling")};int only=0;
      const char* label=TR("Anti-serrilhado","Anti-aliasing","Antialiasing");
      Lit(Choice("antialiasing",label,&only,labels,1),label,TR("Com FSR, DLSS ou XeSS ligado, quem alisa as bordas é ele. Para escolher outro, desligue o Upscaling em Tela e imagem.",
        "With FSR, DLSS or XeSS on, that one smooths the edges. To pick another, turn Upscaling off in Display and image.",
        "Con FSR, DLSS o XeSS activado, ese suaviza los bordes. Para elegir otro, desactiva Upscaling en Pantalla e imagen."));
    }else{
     const char* labels[]={TR("Desligado","Off","Desactivado"),"FXAA","SMAA","MSAA 2x","MSAA 4x"};
     const char* label=TR("Anti-serrilhado","Anti-aliasing","Antialiasing");
     Lit(Choice("antialiasing",label,&antialiasing_,labels,image::kFsr),label,TR(
        "SMAA: contornos lisos com custo muito baixo.\nMSAA 2x e 4x: cada borda é desenhada com mais amostras; mais GPU.",
        "SMAA: smooth outlines at a very low cost.\nMSAA 2x and 4x: every edge is drawn with more samples; more GPU.",
        "SMAA: contornos suaves con un costo muy bajo.\nMSAA 2x y 4x: cada borde se dibuja con más muestras; más GPU."));
    }
    {const char* labels[image::kShadowsCount]={TR("Como a resolução interna","Same as the internal resolution","Como la resolución interna"),TR("Leves","Light","Ligeras"),TR("Altas","High","Altas")};
     const char* label=TR("Sombras","Shadows","Sombras");
     Lit(Choice("shadows",label,&shadows_,labels,image::kShadowsCount),label,TR("Definição do contorno das sombras.\nLeves: como no Xbox 360, aliviam a GPU. Altas: contorno mais nítido e mais memória de vídeo.\nEm 4K, \"Altas\" já é o que a resolução interna usa.",
         "How sharp the edges of the shadows are.\nLight: as on the Xbox 360, easier on the GPU. High: sharper edges and more video memory.\nAt 4K, \"High\" is already what the internal resolution uses.",
         "Definición del contorno de las sombras.\nLigeras: como en Xbox 360, alivian la GPU. Altas: contorno más nítido y más memoria de video.\nEn 4K, \"Altas\" ya es lo que usa la resolución interna."));}
    {const char* labels[]={"Original",TR("Intermediária","Intermediate","Intermedia"),TR("Máxima","Maximum","Máxima")};
     const char* label=TR("Distância de visão","Draw distance","Distancia de visión");
     Lit(Choice("distance",label,&distance_,labels,3),label,TR("De quão longe o cenário e os detalhes aparecem.\nOriginal: como no Xbox 360. Intermediária e Máxima: menos coisas surgindo de repente e mais uso da GPU.",
         "From how far the scenery and its details appear.\nOriginal: as on the Xbox 360. Intermediate and Maximum: fewer things popping up and more GPU use.",
         "Desde qué distancia aparecen el escenario y sus detalles.\nOriginal: como en Xbox 360. Intermedia y Máxima: menos cosas que aparecen de golpe y más uso de la GPU."));}
    {const char* labels[kAnisoCount]={TR("Do jogo","Game default","Del juego"),TR("Desligado","Off","Desactivado"),"1x","2x","4x","8x","16x"};
     const char* label=TR("Filtro anisotrópico","Anisotropic filtering","Filtro anisotrópico");
     Lit(Choice("aniso",label,&aniso_,labels,kAnisoCount),label,TR("Deixa a pista e as texturas vistas de lado mais nítidas à distância.\n16x é o máximo; custo de GPU muito baixo. \"Do jogo\" usa a filtragem original.",
         "Keeps the track and textures seen at an angle sharp in the distance.\n16x is the maximum; very low GPU cost. \"Game default\" uses the original filtering.",
         "Mantiene nítidas a distancia la pista y las texturas vistas de lado.\n16x es el máximo; costo de GPU muy bajo. \"Del juego\" usa el filtrado original."));}
    ImGui::Dummy(ImVec2(1,S(8)));
  }
  // Enhanced Graphics (ht_fx_options.h): the groups, and each effect by itself for who opens the rest.
  void EffectsPage(){
    // Said in the language and for the resolution of now.
    const std::string key=std::to_string(g_ui_id)+"|"+std::to_string(internal_)+"|"+std::to_string(resolution_);
    if(fx_key_!=key){
      fx_key_=key;
      fx_rows_=fx::MakeRows(TR,image::Lines(internal_,kOutputHeights[resolution_]));
    }
    const auto rows=[&](const std::vector<fx::Row>& list){
      for(const auto& row:list){
        std::vector<const char*> names;for(const auto& pick:row.picks)names.push_back(pick.text.c_str());
        const auto now=[&]{
          for(size_t i=0;i<row.picks.size();++i)
            if(std::all_of(row.picks[i].writes.begin(),row.picks[i].writes.end(),[&](const auto& w){return fx_[w.first]==w.second;}))return int(i);
          return int(row.picks.size());
        }();
        const std::string own=fx::PresetName(fx::kPresets,TR);
        if(now==int(names.size()))names.push_back(own.c_str());
        int picked=now;
        const auto drawn=Choice(row.id.c_str(),row.text.c_str(),&picked,names.data(),int(names.size()));
        if(picked!=now&&picked<int(row.picks.size()))for(const auto& [name,value]:row.picks[picked].writes)fx_[name]=value;
        const std::string cost=picked<int(row.picks.size())?row.picks[picked].cost:"";
        Lit(drawn,row.text.c_str(),row.help+(cost.empty()?"":"\n"+cost));
      }
    };
    ImageEffects();
    CardTitle(TR("Efeitos gráficos","Graphics effects","Efectos gráficos"),TR("Com tudo em \"Do jogo\", a imagem é exatamente a original. Na primeira vez, cada pista demora alguns segundos a mais para abrir.",
      "With everything on \"The game's\", the picture is exactly the original one. The first time, each track takes a few seconds more to open.",
      "Con todo en \"Del juego\", la imagen es exactamente la original. La primera vez, cada pista tarda unos segundos más en abrir."));
    rows(fx_rows_.main);
    ImGui::Dummy(ImVec2(1,S(8)));
    if(StyledButton(fx_more_?TR("Ocultar configurações avançadas###fx_more","Hide advanced settings###fx_more","Ocultar ajustes avanzados###fx_more")
                            :TR("Configurações avançadas###fx_more","Advanced settings###fx_more","Ajustes avanzados###fx_more"),ImVec2(0,S(kButtonH)),false))fx_more_=!fx_more_;
    if(!fx_more_)return;
    ImGui::Dummy(ImVec2(1,S(4)));
    CardTitle(TR("Um a um","One by one","Uno a uno"),nullptr);rows(fx_rows_.more);
    ImGui::Dummy(ImVec2(1,S(8)));
    CardTitle(TR("Perfil por pista","Preset for each track","Perfil por pista"),nullptr);rows(fx_rows_.tracks);
  }
  // Read the live menu definitions only when the language changes.
  std::vector<options::Section> menu_sections_;
  int menu_language_=-1;
  const std::vector<options::Section>& MenuSections(){
    if(menu_language_!=g_ui_id){
      // The menu is written in the language of the game: here it is read in that of the launcher.
      const std::string game=rex::cvar::GetFlagByName("user_language");
      rex::cvar::SetFlagByName("user_language",std::to_string(g_ui_id));
      menu_sections_=options::Build();
      rex::cvar::SetFlagByName("user_language",game);
      menu_language_=g_ui_id;
    }
    return menu_sections_;
  }
  // Options of the menu of the game, as rows of the page they belong to.
  void MenuRows(const std::set<std::string>& ids){
    for(const auto& section:MenuSections()){
      for(const auto& row:section.options){
        if(!ids.contains(row.id)||row.choices.empty())continue;
        const auto it=known_.find(row.id);
        const auto current=it==known_.end()?(row.id=="mnk_mode"?std::string("true"):rex::cvar::GetFlagByName(row.id)):config::Unquoted(it->second);
        std::vector<const char*> names;
        int now=-1;
        for(const auto& pick:row.choices){
          if(config::Same(current,pick.writes.at(row.id)))now=int(names.size());
          names.push_back(pick.text.c_str());
        }
        if(now<0){now=int(names.size());names.push_back(current.c_str());}
        int picked=now;
        const auto drawn=Choice(row.id.c_str(),row.text.c_str(),&picked,names.data(),int(names.size()));
        Lit(drawn,row.text.c_str(),row.help);
        if(picked!=now&&picked>=0&&picked<int(row.choices.size()))
          SaveAll(&row.choices[picked].writes);
      }
    }
  }
  // The same for a Yes or No option, as a box to tick where a row does not fit.
  void MenuCheck(const char* id){
    for(const auto& section:MenuSections())for(const auto& row:section.options)if(row.id==id){
      const auto it=known_.find(row.id);
      bool on=(it==known_.end()?rex::cvar::GetFlagByName(row.id):config::Unquoted(it->second))=="true";
      if(ImGui::Checkbox((row.text+"###"+row.id).c_str(),&on)){const config::Values now{{row.id,on?"true":"false"}};SaveAll(&now);}
      Muted(row.help.c_str());
    }
  }
  void FramesPage(){
    CardTitle(TR("Taxa de quadros","Frame rate","Tasa de cuadros"),nullptr);
    for(const auto& section:MenuSections())for(const auto& row:section.options)if(row.id=="fps_limit"){
      std::vector<const char*> names;
      int now=-1;
      for(const auto& pick:row.choices){
        if(std::stoi(pick.writes.at("fps_limit"))==video::SwapLimit(fps_,own_rate_))now=int(names.size());
        names.push_back(pick.text.c_str());
      }
      const auto custom=std::to_string(own_rate_)+" FPS";
      if(now<0){now=int(names.size());names.push_back(custom.c_str());}
      int picked=now;
      const auto drawn=Choice("rate",row.text.c_str(),&picked,names.data(),int(names.size()));
      if(picked!=now&&picked>=0&&picked<int(row.choices.size())){
        own_rate_=std::stoi(row.choices[picked].writes.at("fps_limit"));
        fps_=video::Selection(own_rate_);
      }
      Lit(drawn,row.text.c_str(),row.help);
    }
    Toggle("fps",TR("Contador de FPS (F6)","FPS counter (F6)","Contador de FPS (F6)"),&show_fps_,TR("Mostra os quadros por segundo no canto da tela. F6 liga e desliga durante o jogo.","Shows the frames per second in the corner of the screen. F6 turns it on and off during the game.","Muestra los cuadros por segundo en la esquina de la pantalla. F6 lo activa y desactiva durante el juego."));
    FrameGeneration();
    ImGui::Dummy(ImVec2(1,S(8)));
    CardTitle(TR("Perfil gráfico","Graphics profile","Perfil gráfico"),nullptr);
    const int lines=kOutputHeights[resolution_];
    const char* presets[image::kPresetCount+1]={TR("Qualidade máxima","Maximum quality","Calidad máxima"),
      TR("Equilibrado (padrão)","Balanced (default)","Equilibrado (predeterminado)"),
      TR("Desempenho (Deck, Ally, GPU fraca)","Performance (Deck, Ally, weak GPU)","Rendimiento (Deck, Ally, GPU débil)"),
      TR("Personalizado","Custom","Personalizado")};
    const int before=image::MatchPreset(internal_,antialiasing_,kAnisoValues[aniso_],lines);int preset=before;
    const char* label=TR("Perfil","Profile","Perfil");
    Lit(Choice("profile",label,&preset,presets,image::kPresetCount+(before==image::kPresetCount)),label,TR("Ajusta de uma vez a resolução interna, o anti-serrilhado e o filtro de texturas. Máxima usa MSAA 4x; Equilibrado, SMAA; Desempenho desenha a cena menor, com FXAA.",
             "Sets the internal resolution, anti-aliasing and texture filtering at once. Maximum uses MSAA 4x; Balanced, SMAA; Performance draws the scene smaller, with FXAA.",
             "Ajusta a la vez la resolución interna, el antialiasing y el filtro de texturas. Máxima usa MSAA 4x; Equilibrado, SMAA; Rendimiento dibuja la escena más pequeña, con FXAA."));
    if(preset!=before&&preset<image::kPresetCount){
      const auto p=image::MakePreset(preset,lines);
      internal_=p.internal;antialiasing_=p.antialiasing;upscale_mode_=p.upscale_mode;
      for(int k=0;k<kAnisoCount;++k)if(kAnisoValues[k]==p.anisotropic)aniso_=k;
    }
  }
  void Controls(){
    BeginCard("PadCard",ImVec2(0,0));
    if(ImGui::BeginTable("pad",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_PadOuterX)){
      ImGui::TableSetupColumn("a",0,.52f);ImGui::TableSetupColumn("b",0,.48f);ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
      const char* names[]={TR("Automático","Automatic","Automático"),TR("Teclado","Keyboard","Teclado"),"PlayStation","Xbox / Steam","Nintendo Switch"};
      ImGui::Dummy(ImVec2(1,S(2)));
      Choice("button_icons",TR("Botões na tela","Buttons on screen","Botones en pantalla"),&button_icons_,names,buttons::kKindCount);
      ImGui::TableSetColumnIndex(1);
      Muted(TR("No Automático, aparecem os botões do controle conectado; sem controle, as teclas. Xbox mantém os ícones originais do jogo.",
             "On Automatic, the buttons of the connected controller are shown; with no controller, the keys. Xbox keeps the game's original icons.",
             "En Automático, se muestran los botones del mando conectado; sin mando, las teclas. Xbox mantiene los iconos originales del juego."));
      ImGui::EndTable();
    }
    ImGui::Spacing();
    {
      using enum buttons::Button;
      struct Hint{std::initializer_list<buttons::Button> pads;const char* text;};
      const Hint hints[]={{{A},TR("confirma","confirms","confirma")},{{B},TR("volta","goes back","vuelve")},
                          {{LB,RB},TR("trocam de página","switch pages","cambian de página")}};
      const float h=ImGui::GetFontSize()*1.35f,gap=S(6);
      const ImVec2 start=ImGui::GetCursorScreenPos();
      const float right=start.x+ImGui::GetContentRegionAvail().x;
      float x=start.x,y=start.y;
      auto* draw=ImGui::GetWindowDrawList();
      for(const auto& hint:hints){
        float w=ImGui::CalcTextSize(hint.text).x;
        for(auto pad:hint.pads)w+=buttons::DrawPad(nullptr,pad_kind_,pad,0,0,h)+gap;
        if(x>start.x&&x+w>right){x=start.x;y+=h+S(8);}
        for(auto pad:hint.pads)x+=buttons::DrawPad(draw,pad_kind_,pad,x,y+h/2,h)+gap;
        draw->AddText(ImVec2(x,y+(h-ImGui::GetFontSize())/2),ImGui::GetColorU32(ImGuiCol_Text),hint.text);
        x+=ImGui::CalcTextSize(hint.text).x+S(22);
      }
      ImGui::Dummy(ImVec2(1,y+h-start.y));
    }
    Muted(TR("Controles Xbox, PlayStation e Nintendo funcionam sem configurar. Os botões do controle não podem ser trocados nesta versão.",
             "Xbox, PlayStation and Nintendo controllers work without setup. Controller buttons cannot be remapped in this version.",
             "Los mandos Xbox, PlayStation y Nintendo funcionan sin configurar. Los botones del mando no se pueden reasignar en esta versión."));
    Colored(pad_.connected()?kGreen:kMuted,pad_.connected()?TR("Controle detectado.","Controller detected.","Mando detectado."):TR("Nenhum controle detectado agora.","No controller detected right now.","Ningún mando detectado ahora."));
    EndCard();
    BeginCard("InputCard",ImVec2(0,0));
    CardTitle(TR("Mouse e controle","Mouse and controller","Ratón y mando"),nullptr);
    MenuRows({"mnk_mode","mnk_sensitivity","mnk_user_index","ht_auto_hide_cursor","guide_button"});
    EndCard();
    BeginCard("ControlsCard",ImVec2(0,0));
    CardTitle(TR("Teclado","Keyboard","Teclado"),TR("Clique numa tecla, no desenho ou na tabela, e aperte a nova. Cada ação aceita duas teclas; se a tecla já estiver em outra ação, as duas trocam. Esc cancela.",
      "Click a key, on the drawing or in the table, and press the new one. Each action takes two keys; if the key is already used by another action, the two swap. Esc cancels.",
      "Haz clic en una tecla, en el dibujo o en la tabla, y pulsa la nueva. Cada acción admite dos teclas; si la tecla ya está en otra acción, se intercambian. Esc cancela."));
    DrawKeyboardTab();
    EndCard();
  }
  void TrophiesPage(){
    // Looked at when the page opens, and read again only when a race just played gave one.
    std::string key=U8(root_)+"|"+U8(user_data_)+"|"+std::to_string(g_ui_id)+(state_->succeeded?"":"|");
    BeginColumn("total",ImVec2(S(g_narrow?270:320)+S(16),0));
    if(ImGui::IsWindowAppearing()){std::error_code ec;trophies_seen_=std::to_string((long long)(std::filesystem::last_write_time(user_data_/"achievements"/"5841096A.toml",ec).time_since_epoch().count()));}
    key+="|"+trophies_seen_;
    if(trophies_key_!=key){
      trophies_key_=key;trophies_view_.Set(trophies::Load(GameDirectory(root_)/"default.xex",user_data_,g_ui_lang,g_ui_id));
    }
    if(trophies_view_.empty())
      Colored(kWarn,TR("As conquistas aparecem aqui depois que o jogo for preparado.","Achievements appear here once the game is set up.",
                       "Los logros aparecen aquí cuando el juego esté preparado."));
    else trophies_view_.DrawTotal(g_ui_lang,g_scale);
    ImGui::Dummy(ImVec2(1,S(8)));
    if(mode::Reworked()){
      ImGui::Checkbox((PanelText("Achievement prizes")+"###prizes").c_str(),&prizes_);
      Muted(PanelText("Each achievement pays credits, the hardest also boat points. Those already done are paid when the game opens.").c_str());
      ImGui::Dummy(ImVec2(1,S(8)));
    }
    MenuCheck("ht_achievement_notice");
    MenuCheck("ht_achievement_sound");
    ImGui::Dummy(ImVec2(1,S(8)));
    Muted(TR("As conquistas são gravadas junto dos seus saves, nesta pasta:",
             "Achievements are saved next to your saves, in this folder:",
             "Los logros se guardan junto a tus partidas, en esta carpeta:"));
    ElidedPath(U8(user_data_));
    ImGui::Spacing();
    if(StyledButton(TR("Abrir pasta###open_ud_trophies","Open folder###open_ud_trophies","Abrir carpeta###open_ud_trophies"),ImVec2(0,S(kButtonH)),false))OpenFolder(user_data_);
    EndColumn();
    ImGui::SameLine(0,S(12));
    BeginColumn("list");
    if(!trophies_view_.empty())trophies_view_.DrawList(imgui_drawer(),g_ui_lang,g_scale,mode::Reworked()&&prizes_);
    EndColumn();
  }
  void SettingsPage(){
    if(sub_[kSettings]==1){SavesPage();return;}
    if(sub_[kSettings]==2){GamePage();return;}
    CardTitle(TR("Idioma e abertura","Language and startup","Idioma e inicio"),nullptr);
    {const char* languages[std::size(kGameLanguages)];for(size_t i=0;i<std::size(languages);++i)languages[i]=PanelWords(kGameLanguages[i].name);
     const char* label=TR("Idioma do jogo","Game language","Idioma del juego");
     Lit(Choice("game_language",label,&language_,languages,int(std::size(languages))),label,TR("Também muda dentro do jogo, na hora, em Som e idiomas. O idioma do configurador fica no canto superior direito.",
             "It also changes inside the game, at once, in Sound and languages. The launcher language is at the top right.",
             "También cambia dentro del juego, al instante, en Sonido e idiomas. El idioma del configurador está arriba a la derecha."));}
#if defined(_WIN32)
    Toggle("show_on_start",TR("Abrir o configurador ao iniciar","Open the launcher on start","Abrir el configurador al iniciar"),&show_on_start_,TR("Desligado, o HydroThunder.exe abre o jogo direto. O Launcher-Config.exe sempre abre esta janela.","When off, HydroThunder.exe opens the game directly. Launcher-Config.exe always opens this window.","Si está desactivado, HydroThunder.exe abre el juego directamente. Launcher-Config.exe siempre abre esta ventana."));
#endif
    {const char* backgrounds[]={TR("Animado","Animated","Animado"),TR("Estático","Still","Estático"),TR("Leve (sem imagem)","Light (no picture)","Ligero (sin imagen)")};
     const char* label=TR("Fundo do configurador","Launcher background","Fondo del configurador");
     Lit(Choice("background",label,&background_,backgrounds,3),label,TR("A animação para sozinha com a janela minimizada ou sem foco e quando o jogo abre.",
             "The animation stops by itself when the window is minimized or unfocused and when the game starts.",
             "La animación se detiene sola con la ventana minimizada o sin foco y al abrir el juego."));}
#if !defined(_WIN32)
    Muted(TR("No Linux, o configurador sempre abre primeiro. O atalho da Steam abre o jogo direto.",
             "On Linux the launcher always opens first. The Steam shortcut starts the game directly.",
             "En Linux el configurador siempre abre primero. El acceso directo de Steam abre el juego directamente."));
#endif
    if(mode::Reworked())MenuCheck("ht_daily_challenge");
    MenuCheck("ht_new_boat_notice");
    ImGui::Dummy(ImVec2(1,S(8)));
    UpdateCard();
    BeginCard("SteamCard",ImVec2(0,0));
    CardTitle("Steam",TR("Cria um atalho do jogo na Steam que abre o jogo direto, sem passar pelo configurador.",
                         "Creates a Steam shortcut that opens the game directly, skipping the launcher.",
                         "Crea un acceso directo en Steam que abre el juego directamente, sin pasar por el configurador."));
    ImGui::BeginDisabled(state_->busy||!state_->succeeded);
    ButtonFlow flow;
    if(flow.Button(TR("Adicionar à Steam###steam","Add to Steam###steam","Añadir a Steam###steam"),true))AddToSteam();
    DrawSteamAccountPopup();
    ImGui::EndDisabled();
    EndCard();
  }
  void DiagnosticsPage(){
    static const std::string cpu_name=cpu::Name();static const unsigned threads=cpu::Threads();
    const float all=ImGui::GetContentRegionAvail().x;
    BeginColumn("system",ImVec2(all*.55f,0));
    BeginCard("SystemCard",ImVec2(0,0));
    CardTitle(TR("Este computador","This computer","Este equipo"),TR("O que o jogo vai usar na próxima abertura.","What the game will use the next time it starts.","Lo que usará el juego al abrirse la próxima vez."));
    const std::string gpu=gpu_.Name();
    const std::string rows[][2]={
      {TR("Versão","Version","Versión"),std::string(HT_BUILD_STAMP)},
      {TR("Backend gráfico","Graphics backend","Backend gráfico"),"Vulkan Native"},
      {"GPU",gpu.empty()?std::string(TR("não detectada (Vulkan indisponível?)","not detected (Vulkan unavailable?)","no detectada (¿Vulkan no disponible?)")):gpu},
      {TR("Processador","Processor","Procesador"),cpu_name+" ("+std::to_string(threads)+" threads)"},
      {TR("Resolução de saída","Output resolution","Resolución de salida"),image::SizeText(kOutputWidths[resolution_],image::Aspect(aspect_))},
      {TR("Pasta do jogo","Game folder","Carpeta del juego"),U8(root_)},
      {TR("Pasta de dados","Data folder","Carpeta de datos"),U8(user_data_)},
      {TR("Preferências","Preferences","Preferencias"),U8(paths_.config_path)}};
    if(ImGui::BeginTable("SystemRows",2,ImGuiTableFlags_SizingStretchProp|ImGuiTableFlags_BordersInnerH)){
      ImGui::TableSetupColumn("a",ImGuiTableColumnFlags_WidthStretch,.34f);ImGui::TableSetupColumn("b",ImGuiTableColumnFlags_WidthStretch,.66f);
      for(const auto& row:rows){
        ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);ImGui::PushStyleColor(ImGuiCol_Text,kMuted);ImGui::TextUnformatted(row[0].c_str());ImGui::PopStyleColor();
        ImGui::TableSetColumnIndex(1);ImGui::TextWrapped("%s",row[1].c_str());
      }
      ImGui::EndTable();
    }
    if(threads&&threads<cpu::kThreads)Colored(kWarn,TR("O jogo foi feito para 6 threads. Com menos, ele abre, mas pode engasgar.","The game was made for 6 threads. With fewer it opens, but may stutter.","El juego se hizo para 6 hilos. Con menos se abre, pero puede dar tirones."));
    EndCard();
    EndColumn();
    ImGui::SameLine(0,S(8));
    BeginColumn("help");
    BeginCard("VideoHelpCard",ImVec2(0,0));
    CardTitle(TR("A tela ficou preta?","Black screen?","¿Pantalla negra?"),TR("Troca só as opções de vídeo. Os saves e o resto ficam como estão.","Changes the video options only. Saves and everything else stay as they are.","Cambia solo las opciones de video. Las partidas y lo demás quedan como están."));
    {ButtonFlow flow;VideoButtons(flow);}
    EndCard();
    BeginCard("AnalyzerCard",ImVec2(0,0));
    CardTitle(TR("Analisador de desempenho","Performance analyzer","Analizador de rendimiento"),
              TR("Mede as corridas e gera uma página com gráficos, quedas e a causa provável de cada uma.","Measures the races and makes a page with charts, drops and the likely cause of each.","Mide las carreras y crea una página con gráficos, caídas y la causa probable de cada una."));
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
    Colored(kGreen,TR("Sempre ligado nesta build de medição","Always on in this measuring build","Siempre activo en esta build de medición"));
#else
    {
      const char* levels[]={TR("Desligado","Off","Apagado"),TR("Leve: pode ficar ligado","Light: can stay on","Ligero: puede quedar activo"),TR("Detalhado: para investigar","Detailed: to investigate","Detallado: para investigar")};
      ImGui::SetNextItemWidth(-1);
      ImGui::Combo("###analyzer",&analyzer_,levels,3);
    }
#endif
    {
      ButtonFlow flow;
      if(flow.Button(TR("Abrir análises###analyses","Open analyses###analyses","Abrir análisis###analyses"),false))OpenFolder(AnalysesFolder(SettingsDirectory()));
    }
    Muted(TR("O ZIP de cada sessão fica pronto ao fim da corrida e ao fechar o jogo, sem o seu nome nem as suas pastas.","The ZIP of each session is ready after a race and when the game closes, without your name or folders.","El ZIP de cada sesión queda listo al terminar la carrera y al cerrar el juego, sin tu nombre ni tus carpetas."));
    EndCard();
    BeginCard("LogsCard",ImVec2(0,0));
    CardTitle(TR("Registros","Logs","Registros"),TR("Para investigar um problema.","To investigate a problem.","Para investigar un problema."));
    ImGui::Checkbox(TR("Gravar registros (logs)###write_logs","Write log files###write_logs","Guardar registros (logs)###write_logs"),&write_logs_);
    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",TR("Os registros ajudam a investigar problemas. Desligado, o jogo não grava arquivos de log (vale na próxima abertura).",
      "Logs help investigate problems. When off, the game writes no log files (applies the next time it starts).",
      "Los registros ayudan a investigar problemas. Desactivado, el juego no guarda archivos de log (se aplica la próxima vez que abra)."));
    ButtonFlow flow;
    if(flow.Button(TR("Abrir registros###logs","Open logs###logs","Abrir registros###logs"),false))OpenFolder(SettingsDirectory()/"logs");
    ImGui::BeginDisabled(state_->busy);
    if(flow.Button(TR("Exportar diagnóstico (ZIP)...###zip","Export diagnostics (ZIP)...###zip","Exportar diagnóstico (ZIP)...###zip"),true)){
      zip_start_=diagnostic::LastFolder(SettingsDirectory());
      SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-10},nullptr,zip_start_.empty()?nullptr:zip_start_.c_str(),false);
    }
    ImGui::EndDisabled();
    if(flow.Button(TR("Relatar um problema (GitHub)###issues","Report a problem (GitHub)###issues","Informar de un problema (GitHub)###issues"),false)&&!SDL_OpenURL("https://github.com/monscriser/HydroThunderPORT/issues"))
      SetStatus(TR("Não foi possível abrir o navegador.","Could not open the browser.","No se pudo abrir el navegador."),true);
    Muted(TR("O ZIP leva só versão, sistema, opções gráficas e o último erro. Nada é enviado: você escolhe se anexa.",
             "The ZIP holds only the version, system, graphics options and the last error. Nothing is sent: attaching it is up to you.",
             "El ZIP lleva solo versión, sistema, opciones gráficas y el último error. No se envía nada: tú decides si lo adjuntas."));
    EndCard();
    EndColumn();
  }
  void SavesPage(){
    const bool custom=!userdata::Same(OriginalData(),DefaultUserDataRoot(root_));
    BeginCard("UserDataCard",ImVec2(0,0));
    CardTitle(TR("Pasta de dados (user_data)","Data folder (user_data)","Carpeta de datos (user_data)"),
              TR("Guarda os saves, a DLC instalada e as conquistas. Padrão: ao lado do jogo. Você pode escolher qualquer outra pasta; ao trocar, os dados são copiados e a pasta antiga fica como cópia de segurança.",
                 "Holds the saves, the installed DLC and the achievements. Default: next to the game. You can pick any other folder; when you change it the data is copied and the old folder stays as a backup.",
                 "Guarda las partidas, el DLC instalado y los logros. Predeterminado: junto al juego. Puedes elegir cualquier otra carpeta; al cambiar, los datos se copian y la carpeta anterior queda como copia de seguridad."));
    ImGui::Spacing();
    PushSize(kFontBody);ImGui::TextWrapped("%s",U8(user_data_).c_str());ImGui::PopFont();
    Colored(custom?kAccentHover:kGreen,custom?TR("Pasta escolhida por você","Folder chosen by you","Carpeta elegida por ti"):TR("Padrão: ao lado do jogo","Default: next to the game","Predeterminado: junto al juego"));
    ImGui::Spacing();
    ImGui::BeginDisabled(state_->busy||!state_->succeeded);
    {
      ButtonFlow flow;
      if(flow.Button(TR("Escolher outra pasta...###pick_ud","Choose another folder...###pick_ud","Elegir otra carpeta...###pick_ud"),true))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-7},nullptr,nullptr,false);
      ImGui::BeginDisabled(!custom);
      if(flow.Button(TR("Voltar ao padrão###default_ud","Back to default###default_ud","Volver al predeterminado###default_ud"),false))RequestUserData(DefaultUserDataRoot(root_),true);
      ImGui::EndDisabled();
      if(flow.Button(TR("Abrir pasta###open_ud","Open folder###open_ud","Abrir carpeta###open_ud"),false))OpenFolder(user_data_);
    }
    ImGui::EndDisabled();
    EndCard();
    BeginCard("BackupCard",ImVec2(0,0));
    CardTitle(TR("Cópia dos saves","Saves backup","Copia de partidas"),TR("Exporta só os saves para uma pasta, ou traz de volta um backup.","Exports just the saves to a folder, or brings a backup back.","Exporta solo las partidas a una carpeta, o restaura una copia."));
    ImGui::BeginDisabled(state_->busy||!state_->succeeded);
    {
      ButtonFlow flow;
      if(flow.Button(TR("Exportar...###export","Export...###export","Exportar...###export"),false))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-1},nullptr,nullptr,false);
      if(flow.Button(TR("Importar...###import","Import...###import","Importar...###import"),false))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-2},nullptr,nullptr,false);
      if(flow.Button(TR("Importar do Xenia...###import_xenia","Import from Xenia...###import_xenia","Importar de Xenia...###import_xenia"),true))SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-9},nullptr,nullptr,false);
      if(ImGui::IsItemHovered())ImGui::SetTooltip("%s",TR("Escolha a pasta do Xenia (ou a pasta content dele). O ht2save.dat é encontrado sozinho;\no save atual vai antes para save_backups.",
        "Pick the Xenia folder (or its content folder). The ht2save.dat is found automatically;\nthe current save goes to save_backups first.",
        "Elige la carpeta de Xenia (o su carpeta content). El ht2save.dat se encuentra solo;\nla partida actual va antes a save_backups."));
    }
    if(!mode::Reworked()){
      if(ImGui::GetTime()>=bring_next_){bring_next_=ImGui::GetTime()+2;can_bring_=reworked_profile::CanBring(root_);}
      ButtonFlow flow;
      ImGui::BeginDisabled(!can_bring_);
      if(flow.Button(TR("Trazer o progresso do Reworked...###bring_other","Bring the progress of Reworked...###bring_other","Traer el progreso de Reworked...###bring_other"),false))ImGui::OpenPopup("###confirm_bring");
      ImGui::EndDisabled();
      ImGui::SetNextWindowSize(ImVec2(std::min(S(520),ImGui::GetIO().DisplaySize.x-S(40)),0));
      if(BeginModal(TR("Trazer o progresso?###confirm_bring","Bring the progress?###confirm_bring","¿Traer el progreso?###confirm_bring"),nullptr,ImGuiWindowFlags_NoResize)){
        ImGui::TextWrapped("%s",TR("O save do Reworked entra no lugar do save do Original. O que você tem no Original é guardado antes, na pasta de cópias.","The save of Reworked takes the place of the one of Original. What you have in Original is copied to the backup folder first.","La partida de Reworked ocupa el lugar de la de Original. Lo que tienes en Original se guarda antes, en la carpeta de copias."));
        ImGui::Spacing();
        if(StyledButton(TR("Trazer###yes_bring","Bring###yes_bring","Traer###yes_bring"),S2(120,32),true)){std::lock_guard lock(state_->mutex);state_->save_action=11;ImGui::CloseCurrentPopup();}
        ImGui::SameLine();if(StyledButton(TR("Cancelar###no_bring","Cancel###no_bring","Cancelar###no_bring"),S2(120,32),false))ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
      }
      Muted(TR("O arquivo do save é o mesmo na FINAL BUILD, no Original e no Reworked: uma cópia feita em qualquer um deles pode ser importada nos outros.",
               "The save file is the same in the FINAL BUILD, in Original and in Reworked: a copy made in any of them can be imported in the others.",
               "El archivo de la partida es el mismo en la FINAL BUILD, en Original y en Reworked: una copia hecha en cualquiera de ellos puede importarse en los demás."));
    }
    ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
    ImGui::Checkbox(TR("Cópia automática ao abrir o jogo###auto_backup","Automatic copy when the game starts###auto_backup","Copia automática al abrir el juego###auto_backup"),&auto_backup_);
    Muted(TR("Só quando o save mudou. Ficam as 10 últimas, em save_backups/automatic; as suas cópias não são apagadas.",
             "Only when the save changed. The last 10 are kept in save_backups/automatic; your own copies are never deleted.",
             "Solo si la partida cambió. Quedan las 10 últimas, en save_backups/automatic; tus copias no se borran."));
    if(!state_->busy&&ImGui::GetTime()>=auto_copies_next_){
      auto_copies_next_=ImGui::GetTime()+2;auto_copies_=autosave::List(root_);
      auto_copy_=std::clamp(auto_copy_,0,std::max(0,int(auto_copies_.size())-1));
    }
    if(!auto_copies_.empty()){
      const auto when=[](const std::filesystem::path& copy){
        const auto name=extras::Utf8(copy.filename());
        return trophies::Date(std::strtoull(name.c_str()+name.rfind('-')+1,nullptr,10)/100+116444736000000000ull,g_ui_lang);
      };
      ImGui::SetNextItemWidth(S(220));
      if(ImGui::BeginCombo("##auto_copies",when(auto_copies_[auto_copy_]).c_str())){
        for(int i=0;i<int(auto_copies_.size());++i){
          ImGui::PushID(i);
          if(ImGui::Selectable(when(auto_copies_[i]).c_str(),i==auto_copy_))auto_copy_=i;
          if(i==auto_copy_)ImGui::SetItemDefaultFocus();
          ImGui::PopID();
        }
        ImGui::EndCombo();
      }
      ImGui::SameLine();
      if(StyledButton(TR("Restaurar esta cópia###restore_auto","Restore this copy###restore_auto","Restaurar esta copia###restore_auto"),ImVec2(0,S(kButtonH)),false)){
        std::lock_guard lock(state_->mutex);
        state_->save_folder=U8(auto_copies_[auto_copy_]);state_->save_action=2;
      }
    }
    ImGui::EndDisabled();
    EndCard();
    BeginCard("ShadersCard",ImVec2(0,0));
    CardTitle(TR("Shaders","Shaders","Shaders"),TR("O jogo guarda os shaders já preparados para a sua placa. Limpe só se a imagem tiver defeito depois de trocar o driver.","The game keeps the shaders already prepared for your card. Clear them only if the picture is wrong after a driver change.","El juego guarda los shaders ya preparados para tu tarjeta. Bórralos solo si la imagen falla tras cambiar el controlador."));
    {
      ButtonFlow flow;
      ImGui::BeginDisabled(state_->busy);
      if(flow.Button(TR("Limpar shaders###clear_cache","Clear shaders###clear_cache","Borrar shaders###clear_cache"),false))ImGui::OpenPopup("###confirm_cache");
      ImGui::EndDisabled();
      ClearCacheModal();
    }
    EndCard();
    BeginCard("PrefsCard",ImVec2(0,0));
    CardTitle(TR("Arquivo de preferências","Preferences file","Archivo de preferencias"),TR("Todas as opções do configurador são gravadas aqui assim que você muda.","Every launcher option is saved here as soon as you change it.","Todas las opciones del configurador se guardan aquí al cambiarlas."));
    ElidedPath(U8(paths_.config_path));
    EndCard();
  }
  static int NameFilter(ImGuiInputTextCallbackData* data){return players::Allowed(data->EventChar)?0:1;}
  void RefreshSaves(){
    for(int i=0;i<players::kCount;++i)save_info_[i]=saveedit::Load(user_data_,i);
    if(!save_info_[edit_player_].valid)for(int i=0;i<players::kCount;++i)if(save_info_[i].valid){edit_player_=i;break;}
    edit_credits_=save_info_[edit_player_].total;
    wallet_.Open(user_data_);
    edit_balance_=int(wallet_.Balance());
    loaded_user_data_=user_data_;
  }
  // Save editor: the four player names (the game shows them as gamertags) and the credits
  // of a player's save (credits unlock tracks and boats).
  // In Reworked the credits are spent: what can be changed is the balance, an operation of its own in the wallet. The
  // credits earned in a life stay as they are in the save.
  void BalanceEditor(){
    if(!wallet_.Started()){
      Muted(TR("O saldo aparece aqui depois que o jogo for aberto uma vez no Reworked.",
               "The balance shows up here once the game has been opened in Reworked.",
               "El saldo aparece aquí cuando el juego se haya abierto una vez en Reworked."));
      return;
    }
    Colored(kGreen,(TR("Saldo agora: ","Balance now: ","Saldo ahora: ")+Thousands(int(wallet_.Balance()))).c_str());
    Muted((TR("Ganhos desde o começo: ","Earned since the start: ","Ganados desde el principio: ")+Thousands(int(wallet_.Life()))+
           TR(" · gastos: "," · spent: "," · gastados: ")+Thousands(int(wallet_.Spent()))).c_str());
    ImGui::SetNextItemWidth(-1);
    ImGui::InputInt("##balance",&edit_balance_,100,1000);
    edit_balance_=std::clamp(edit_balance_,0,int(wallet::kMost));
    ImGui::BeginDisabled(state_->busy||edit_balance_==wallet_.Balance());
    if(StyledButton(TR("Salvar saldo###save_balance","Save balance###save_balance","Guardar saldo###save_balance"),ImVec2(0,S(kButtonH)),true)&&!GameRunning())SaveBalance(edit_balance_);
    ImGui::EndDisabled();
    Muted(TR("O que você já comprou não muda. Cada alteração fica anotada à parte das corridas e das compras.",
             "What you already bought does not change. Every change is noted apart from races and purchases.",
             "Lo que ya compraste no cambia. Cada cambio queda anotado aparte de las carreras y las compras."));
  }
  void SaveBalance(int balance){
    wallet_.Open(user_data_);  // as it is now
    if(wallet_.Edit(balance))SetStatus(TR("Saldo salvo: ","Balance saved: ","Saldo guardado: ")+Thousands(balance));
    else SetStatus(TR("Não foi possível mudar o saldo. Nada mudou.","The balance could not be changed. Nothing changed.","No se pudo cambiar el saldo. Nada cambió."),true);
    RefreshSaves();
  }
  // In Reworked the whole profile; the names of the players and the cheats are the same in both modes.
  void SaveTab(){
    if(!mode::Reworked()||!state_->succeeded){SaveEditorCard();CheatsCard();return;}
    const bool fresh=loaded_tab_!=3&&loaded_tab_!=4;
    if(const double now=ImGui::GetTime();fresh||now>next_instance_look_){next_instance_look_=now+1;game_open_=instance::Running(OriginalData());}
    const auto rest=desk_.Draw(imgui_drawer(),root_,player_names_[0],game_open_,fresh,[this](const std::string& text,bool bad){SetStatus(text,bad);});
    if(int(rest)==1)SaveEditorCard();
    else if(int(rest)==2){CheatsCard();loaded_tab_=4;}
    else loaded_tab_=4;  // the page of the players reads the save when it is picked
  }
  void SaveEditorCard(){
    if(loaded_tab_!=3||loaded_user_data_!=user_data_)RefreshSaves();
    loaded_tab_=3;
    BeginCard("SaveEditorCard",ImVec2(0,0));
    CardTitle(TR("Editor de save","Save editor","Editor de partida"),
              TR("Nomes dos jogadores (tela dividida) e créditos do save. Feche o jogo antes de mudar os créditos.",
                 "Player names (split screen) and the save's credits. Close the game before changing credits.",
                 "Nombres de los jugadores (pantalla dividida) y créditos de la partida. Cierra el juego antes de cambiar los créditos."));
    ImGui::Spacing();
    if(ImGui::BeginTable("SaveEditorGrid",2,ImGuiTableFlags_SizingStretchSame)){
      ImGui::TableNextRow();ImGui::TableSetColumnIndex(0);
      ImGui::TextUnformatted(TR("Nomes dos jogadores","Player names","Nombres de los jugadores"));
      for(int i=0;i<players::kCount;++i){
        ImGui::PushID(i);
        char label[32];std::snprintf(label,sizeof label,TR("Jogador %d","Player %d","Jugador %d"),i+1);
        ImGui::AlignTextToFramePadding();ImGui::TextUnformatted(label);ImGui::SameLine(S(96));
        char buffer[players::kMaxLength+1]={};std::snprintf(buffer,sizeof buffer,"%s",player_names_[i].c_str());
        ImGui::SetNextItemWidth(-S(12));
        if(ImGui::InputText("##name",buffer,sizeof buffer,ImGuiInputTextFlags_CallbackCharFilter,NameFilter))player_names_[i]=buffer;
        // Empty is allowed while typing; leaving the box empty restores "Player N".
        if(ImGui::IsItemDeactivatedAfterEdit())player_names_[i]=players::Effective(i,player_names_[i]);
        ImGui::PopID();
      }
      Muted(TR("Até 15 letras, sem acentos (a fonte do jogo não tem). Valem na próxima abertura do jogo.",
               "Up to 15 letters, no accents (the game font lacks them). Applied the next time the game starts.",
               "Hasta 15 letras, sin acentos (la fuente del juego no los tiene). Se aplican al abrir el juego."));
      ImGui::TableSetColumnIndex(1);
      if(!mode::Reworked()||!state_->succeeded)ImGui::TextUnformatted(TR("Créditos","Credits","Créditos"));
      const bool any=std::any_of(save_info_.begin(),save_info_.end(),[](const saveedit::Info& s){return s.valid;});
      if(mode::Reworked()){if(!state_->succeeded)BalanceEditor();}
      else if(!any){
        // An unreadable save has its own line below.
        if(std::all_of(save_info_.begin(),save_info_.end(),[](const saveedit::Info& s){return s.error.empty();}))
        Muted(TR("Nenhum save encontrado. Jogue uma corrida para o jogo criar o save, depois volte aqui.",
                 "No save found. Play one race so the game creates the save, then come back here.",
                 "No se encontró ninguna partida. Juega una carrera para que el juego la cree y vuelve aquí."));
      }else{
        const std::string prefix=TR("Save do jogador ","Player save ","Partida del jugador ");
        const std::string preview=prefix+std::to_string(edit_player_+1)+" ("+player_names_[edit_player_]+")";
        ImGui::SetNextItemWidth(-1);
        if(ImGui::BeginCombo("##save_player",preview.c_str())){
          for(int i=0;i<players::kCount;++i){
            if(!save_info_[i].valid)continue;
            const std::string item=prefix+std::to_string(i+1)+" ("+player_names_[i]+")";
            if(ImGui::Selectable(item.c_str(),edit_player_==i)){edit_player_=i;edit_credits_=save_info_[i].total;}
          }
          ImGui::EndCombo();
        }
        char current[96];std::snprintf(current,sizeof current,TR("No save agora: %d créditos","In the save now: %d credits","En la partida ahora: %d créditos"),save_info_[edit_player_].total);
        Colored(kGreen,current);
        ImGui::SetNextItemWidth(-1);
        ImGui::InputInt("##credits",&edit_credits_,1000,10000);
        edit_credits_=std::clamp(edit_credits_,0,int(saveedit::kMaxCredits));
        ImGui::BeginDisabled(state_->busy||edit_credits_==save_info_[edit_player_].total);
        if(StyledButton(TR("Salvar créditos###save_credits","Save credits###save_credits","Guardar créditos###save_credits"),ImVec2(0,S(kButtonH)),true)){
          if(!GameRunning())try{
            saveedit::SetCredits(root_,edit_player_,edit_credits_);
            SetStatus(std::string(TR("Créditos salvos: ","Credits saved: ","Créditos guardados: "))+std::to_string(edit_credits_)+
                      TR(". O save anterior foi guardado em save_backups.",". The previous save was kept in save_backups.",". La partida anterior se guardó en save_backups."));
          }catch(const std::exception& error){
            SetStatus(std::string(TR("Não foi possível mudar os créditos: ","Could not change the credits: ","No se pudieron cambiar los créditos: "))+Failure(error),true);
          }
          RefreshSaves();
        }
        ImGui::EndDisabled();
        Muted(TR("Os créditos liberam pistas e barcos novos. Antes de salvar, uma cópia do save vai para save_backups, ao lado de default.xex ou da ISO.",
                 "Credits unlock new tracks and boats. Before saving, a copy goes to save_backups beside default.xex or the ISO.",
                 "Los créditos desbloquean pistas y barcos nuevos. Antes de guardar, una copia va a save_backups junto a default.xex o la ISO."));
      }
      for(int i=0;i<players::kCount;++i)if(save_info_[i].exists&&!save_info_[i].valid){
        char text[200];std::snprintf(text,sizeof text,TR("O save do jogador %d não pôde ser lido (%s); ele não será alterado.","Player %d's save could not be read (%s); it will not be changed.","La partida del jugador %d no se pudo leer (%s); no se modificará."),i+1,ErrorText(save_info_[i].error,g_ui_lang).c_str());
        Colored(kWarn,text);
      }
      ImGui::EndTable();
    }
    EndCard();
  }
  void ClearCacheModal(){
    const std::string title=std::string(TR("Confirmar limpeza de shaders","Confirm shader cache cleanup","Confirmar limpieza de shaders"))+"###confirm_cache";
    if(!BeginModal(title.c_str(),nullptr,ImGuiWindowFlags_AlwaysAutoResize))return;
    ImGui::TextUnformatted(TR("Feche outras janelas do jogo antes de continuar.\nOs shaders serão recompilados e podem causar engasgos no começo.\nSaves, jogo, DLC e update ficam preservados.",
      "Close other game windows before continuing.\nShaders will be rebuilt and may cause some stutter at first.\nSaves, game, DLC and update are kept.",
      "Cierra otras ventanas del juego antes de continuar.\nLos shaders se recompilarán y pueden causar tirones al principio.\nPartidas, juego, DLC y actualización se conservan."));
    if(StyledButton(TR("Limpar agora###clear_now","Clear now###clear_now","Limpiar ahora###clear_now"),ImVec2(0,S(32)),true)){std::lock_guard lock(state_->mutex);state_->save_folder=U8(paths_.cache_root);state_->save_action=5;ImGui::CloseCurrentPopup();}
    ImGui::SameLine();if(StyledButton(TR("Cancelar###cancel","Cancel###cancel","Cancelar###cancel"),ImVec2(0,S(32)),false))ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  // The renderer's own frame generation (ht_image_options.h).
  void FrameGeneration(){
    const char* names[image::kGenerationCount]={TR("Desligada","Off","Desactivada"),"AMD FSR 3.1","NVIDIA DLSS (RTX 40+)"};
    const char* label=TR("Geração de quadros","Frame generation","Generación de cuadros");
    const auto why=[](int i)->const char*{const auto missing=image::GenerationUnavailable(i);return missing?UnavailableText(missing):nullptr;};
    Lit(Choice("generation",label,&generation_,names,image::kGenerationCount,why),label,std::string(TR("Cria um quadro novo entre cada dois do jogo: 30 viram 60, 60 viram 120.",
      "Makes a new frame between each two of the game's: 30 become 60, 60 become 120.","Crea un cuadro nuevo entre cada dos del juego: 30 pasan a 60, 60 pasan a 120."))+"\n"+TR("Os comandos continuam no ritmo dos quadros do jogo. O contador (F6) mostra os dois números.","Controls keep the pace of the game's own frames. The counter (F6) shows both numbers.","Los controles siguen el ritmo de los cuadros del juego. El contador (F6) muestra ambos números."));
    if(generation_){
      Colored(kMuted,TR("O jogo desenha no máximo a metade dos Hz da sua tela, mesmo com um limite de FPS maior: em 120 Hz, 60 desenhados viram 120. Numa tela de 60 Hz, só funciona com o limite em 30 FPS.",
        "The game draws at most half of your screen's Hz, even with a higher FPS limit: on 120 Hz, 60 drawn become 120. On a 60 Hz screen it only works with the limit at 30 FPS.",
        "El juego dibuja como máximo la mitad de los Hz de tu pantalla, aunque el límite de FPS sea mayor: a 120 Hz, 60 dibujados pasan a 120. En una pantalla de 60 Hz solo funciona con el límite en 30 FPS."));
      if(antialiasing_==image::kMsaa2||antialiasing_==image::kMsaa4)
        Colored(kWarn,TR("Com a geração ligada, o MSAA vira SMAA.","With generation on, MSAA becomes SMAA.","Con la generación activada, MSAA pasa a SMAA."));
    }
  }
  // Cheats: also in the menu of the game. They are read while the game runs (ht_cheats.h).
  void CheatsCard(){
    BeginCard("CheatsCard",ImVec2(0,0));
    CardTitle(TR("Trapaças","Cheats","Trucos"),TR("Valem enquanto estiverem ligadas. Também ficam nas opções do jogo.","They work while they are on. Also in the options of the game.","Funcionan mientras están activados. También están en las opciones del juego."));
    const auto cheat=[](const char* name,const char* what,bool& on){  // what it does is always seen under the name
      const std::string label=PanelText(name)+"###"+name;ImGui::Checkbox(label.c_str(),&on);
      const float side=ImGui::GetFrameHeight()+ImGui::GetStyle().ItemInnerSpacing.x;
      ImGui::Indent(side);Muted(PanelText(what).c_str());ImGui::Unindent(side);ImGui::Spacing();
    };
    cheat("Infinite boost","The boost tank never empties. Works at once, even during a race.",cheat_boost_);
    cheat("All boat skins","Every skin of every boat can be picked. Turn it on before opening the boat screen.",cheat_skins_);
    cheat("Buy the special skins","Skins that need a special feat can also be bought with credits. They cost more than the common ones.",cheat_specials_);
    cheat("Double credits","Every prize in credits pays twice. Works from the next race on.",cheat_credits_);
    cheat("Skip the intro","The game opens straight at the title, without the logos of the companies.",cheat_intro_);
    EndCard();
  }
  // What's new: release notes from ht_launcher_news.h, newest first.
  void News(){
    for(size_t e=0;e<std::size(news::kNews);++e){
      const news::Entry& entry=news::kNews[e];
      // Older news exist only in the first three languages: beside another one they stay out.
      const bool other=*PortLocale(g_ui_id)!=0;
      if(other&&std::any_of(entry.items,entry.items+entry.count,[](const news::Text& t){return !std::strcmp(NT(t),t.en);}))continue;
      ImGui::PushID(int(e));
      BeginCard("NewsCard",ImVec2(0,0),0,e==0?ImVec4(kAccent.x,kAccent.y,kAccent.z,.85f):kCardBorder);
      PushSize(kFontTitle);ImGui::TextUnformatted(NT(entry.title));ImGui::PopFont();
      if(*entry.date.pt){
        ImGui::SameLine(0,S(12));
        PushSize(kFontSmall);
        // Date as a small pill, vertically centered on the title line.
        PushSize(kFontTitle);const float line=ImGui::GetFontSize();ImGui::PopFont();
        const ImVec2 text=ImGui::CalcTextSize(NT(entry.date)),p=ImGui::GetCursorScreenPos();
        const ImVec2 a(p.x,p.y+(line-text.y)/2-S(3)),b(a.x+text.x+S(16),a.y+text.y+S(6));
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(a,b,e==0?ImGui::GetColorU32(ImVec4(kAccent.x,kAccent.y,kAccent.z,.22f)):IM_COL32(255,255,255,14),S(8));
        draw->AddText(ImVec2(a.x+S(8),a.y+S(3)),ImGui::GetColorU32(e==0?kAccentHover:kMuted),NT(entry.date));
        ImGui::Dummy(ImVec2(b.x-a.x,line));
        ImGui::PopFont();
      }
      ImGui::Spacing();
      for(size_t i=0;i<entry.count;++i){
        const ImVec2 p=ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x+S(5),p.y+ImGui::GetFontSize()*.55f),S(3),ImGui::GetColorU32(kAccentHover));
        ImGui::Indent(S(18));ImGui::TextWrapped("%s",NT(entry.items[i]));ImGui::Unindent(S(18));
      }
      EndCard();
      ImGui::PopID();
      ImGui::Spacing();
    }
  }
  // What the controls on screen mean, as settings.
  config::Values Options() const {
    config::Values options;
    auto SaveValue=[&](const std::string& key,const std::string& value){options[key]=value;};
    auto SaveBool=[&](const std::string& key,bool value){options[key]=value?"true":"false";};
    SaveValue("ht_game_mode",std::string("\"")+mode::Name(mode::Current())+"\"");
    SaveBool("ht_show_fps",show_fps_);
    SaveBool("ht_write_logs",write_logs_);
    SaveValue("ht_analyzer",std::to_string(analyzer_));
    SaveBool("ht_save_auto_backup",auto_backup_);
    SaveBool("ht_update_check",auto_update_);
    SaveBool("ht_reworked_tried",tried_);
    SaveBool("ht_launcher_animated",background_==kAnimated);
    SaveBool("ht_launcher_light",background_==kLight);
    SaveValue("ht_button_icons",std::to_string(button_icons_));
    SaveValue("ht_internal_resolution",std::to_string(internal_));
    SaveValue("ht_antialiasing",std::to_string(antialiasing_));
    SaveValue("ht_upscale_mode",std::to_string(upscale_mode_));
    SaveValue("ht_frame_generation",std::to_string(generation_));
    SaveBool("ht_cheat_boost",cheat_boost_);
    SaveBool("ht_cheat_skins",cheat_skins_);
    SaveBool("ht_cheat_specials",cheat_specials_);
    SaveBool("ht_cheat_credits",cheat_credits_);
    SaveBool("ht_achievement_rewards",prizes_);
    SaveBool("ht_cheat_intro",cheat_intro_);
    SaveValue("ht_image_sharpness",std::to_string(sharpness_));
    SaveBool("ht_hd_textures",hd_textures_);
    SaveValue("ht_shadows",std::to_string(shadows_));
    SaveValue("ht_draw_distance",std::to_string(distance_));
    for(const auto& [name,value]:fx_)SaveValue(name,std::to_string(value));
    SaveBool("ht_import_on_start",
#if defined(_WIN32)
        show_on_start_
#else
        true
#endif
    );
    SaveBool("ht_game_fullscreen",mode_!=0);
    SaveBool("fullscreen",mode_!=0);
    SaveValue("user_language",std::to_string(kGameLanguages[language_].id));
    SaveValue("fullscreen_mode",mode_==2 ? "\"exclusive\"" : "\"borderless\"");
    SaveValue("window_width",std::to_string(kOutputWidths[resolution_]));
    SaveValue("ht_output_width",std::to_string(kOutputWidths[resolution_]));
    SaveValue("window_height",std::to_string(kOutputHeights[resolution_]));
    SaveValue("ht_aspect",std::to_string(aspect_));
    // Engine clock and swap limiter move together: the game draws one frame
    // per guest vblank, and the limiter only guards against bursts.
    SaveValue("video_mode_refresh_rate",std::to_string(video::ClockRate(fps_,own_rate_))+".0");
    SaveValue("fps_limit",std::to_string(video::SwapLimit(fps_,own_rate_)));
    SaveBool("vsync",true);
    const bool performance=image::MatchPreset(internal_,antialiasing_,kAnisoValues[std::clamp(aniso_,0,kAnisoCount-1)],kOutputHeights[resolution_])==image::kLight;
    SaveValue("ht_graphics_profile",performance ? "\"performance\"" : "\"quality\"");
    SaveValue("anisotropic_override",std::to_string(kAnisoValues[std::clamp(aniso_,0,kAnisoCount-1)]));
    for(int i=0;i<players::kCount;++i)SaveValue(players::Cvar(i),"\""+players::Effective(i,player_names_[i])+"\"");
    SaveValue("texture_cache_memory_limit_soft",performance ? "256" : "384");
    SaveValue("texture_cache_memory_limit_hard",performance ? "512" : "768");
    SaveValue("ht_ui_language",std::string("\"")+(ui_lang_==1&&*PortLocale(kGameLanguages[language_].id)?"en-us":UiCode(ui_lang_))+"\"");
    // Default for a new profile. Keep an explicit choice from either menu.
    SaveBool("mnk_mode",true);
    for(int i=0;i<keys::kActionCount;++i)SaveValue(keys::kActions[i].cvar,keys::Value(binds_,i));
    return options;
  }
  // Writes what the player changed here and what the file never had. A value the launcher cannot show exactly, such as
  // a window size or a 240 Hz clock chosen elsewhere, stays until its own control is used.
  bool SaveAll(const config::Values* extra=nullptr) {
    game_fullscreen_=mode_!=0;
    rex::cvar::SetFlagByName("user_language",std::to_string(kGameLanguages[language_].id));
    ConfigEdit edit(paths_.config_path);
    const auto options=Options();
    const auto changed=[&](const char* key){return options.at(key)!=shown_[key];};
    for(const auto& [key,value]:options){
      if(value!=shown_[key])edit.Set(key,value);
      else edit.SetDefault(key,value);
    }
    if(extra)for(const auto& [key,value]:*extra)edit.Set(key,value);
    // Settings that only make sense together.
    const auto together=[&](std::initializer_list<const char*> keys){
      if(std::any_of(keys.begin(),keys.end(),changed))for(const char* key:keys)edit.Set(key,options.at(key));
    };
    together({"video_mode_refresh_rate","fps_limit","vsync"});
    together({"ht_output_width","window_width","window_height"});
    together({"ht_game_fullscreen","fullscreen","fullscreen_mode"});
    together({"ht_graphics_profile","texture_cache_memory_limit_soft","texture_cache_memory_limit_hard"});
    try{
      known_=edit.Commit();
      shown_=options;
      // LoadSettings reads the cvars: without this, a later change of the file from outside brought the old values back.
      // The launcher's own window keeps its size and mode.
      for(const auto& [key,value]:known_)
        if(key!="fullscreen"&&key!="fullscreen_mode"&&key!="window_width"&&key!="window_height")rex::cvar::SetFlagByName(key,config::Unquoted(value));
      std::error_code ec;config_time_=std::filesystem::last_write_time(paths_.config_path,ec);
    }catch(const std::exception&){
      SetStatus(TR("Não foi possível salvar as opções. Confira se a pasta de preferências permite gravar.",
                   "Could not save the options. Check that the preferences folder can be written to.",
                   "No se pudieron guardar las opciones. Comprueba que se puede escribir en la carpeta de preferencias."));
      return false;
    }
    return true;
  }
  // Steam shortcut: with known accounts, pick one in a popup; none found asks for the
  // Steam userdata folder.
  void AddToSteam(){
    if(steam_profiles_.empty())SDL_ShowOpenFolderDialog(Selected,new Picker{state_,-3},nullptr,nullptr,false);
    else ImGui::OpenPopup("###steam_account");
  }
  void DrawSteamAccountPopup(){
    if(!ImGui::BeginPopup("###steam_account"))return;
    ImGui::TextUnformatted(TR("Feche a Steam antes de adicionar. Escolha a conta:","Close Steam before adding. Pick the account:",
                              "Cierra Steam antes de añadir. Elige la cuenta:"));
    for(const auto& profile:steam_profiles_){
      const auto label=std::string(TR("Conta ","Account ","Cuenta "))+profile.parent_path().filename().string();
      if(ImGui::Selectable(label.c_str())){std::lock_guard lock(state_->mutex);state_->save_folder=steam::Utf8(profile);state_->save_action=3;}
    }
    ImGui::EndPopup();
  }
  void DrawKeyboardTab(){if(keys_.Draw(binds_,g_ui_lang,g_scale,pad_kind_))SaveAll();}
 private:
  std::tuple<bool,bool,int,bool,bool,int,int,int,int,int,int,int,int,int,int,int,int,int,std::array<std::string,4>,int,int,bool,bool,int,bool,bool,bool,bool,bool,bool,std::map<std::string,int>> last_saved_{};
  bool snapshot_valid_=false;
  bool manage_install_=false,art_attempted_=false,open_user_data_modal_=false,open_dlc_modal_=false,open_profile_modal_=false,pending_default_=false,resuming_=false;
  uint64_t dlc_bytes_=0;
  std::filesystem::path found_;  // a prepared game beside the program
  struct SourceState{std::string seen,path,problem;double since=0;bool known=false;std::future<std::string> result;};
  std::array<SourceState,3> checks_;
  std::string need_key_="?",need_;
  int tab_=0,select_tab_=-1;
  std::array<int,8> sub_{};  // sub-page of each page (Performance, Settings)
  bool size_hook_done_=false,news_open_=false,launching_=false,force_animation_=false,timing_=false,scene_attempted_=false;
  double timing_us_=0;int timing_frames_=0,timing_vertices_=0;
  lv::Backdrop scene_;
  enum Background{kAnimated,kStill,kLight};
  std::map<std::string,int> fx_;fx::Rows fx_rows_;std::string fx_key_;bool fx_more_=false;
  int background_=kAnimated;
  bool tried_=true;  // Reworked was picked once: its button no longer shines
  lv::Gamepad pad_;
  buttons::Detector pads_;
  bool auto_backup_=true,auto_update_=true;
  update::Updater updater_;
  hd::Pack hd_pack_;
  hd::Pack::Phase hd_phase_=hd::Pack::Phase::kIdle;
  std::filesystem::path hd_root_;
  bool open_hd_=false;
  ModsPages mods_;
  SavePage desk_;
  double next_instance_look_=0,next_prepare_=0;
  bool game_open_=false;
  update::ReplyRequest update_reply_;  // set when this is the first start of a new version
  int reply_frames_=0;
  std::chrono::steady_clock::time_point reply_since_{};
  bool open_update_=false;
  int button_icons_=0;
  buttons::Kind pad_kind_=buttons::kXbox;  // controller buttons on screen
  lv::GpuProbe gpu_;
  // Layout / scaling state.
  ImGuiStyle base_style_;
  bool base_style_ready_=false,fonts_baked_=false,nav_enabled_once_=false,reset_scroll_=false,enter_page_=false,nav_seen_=false;
  float baked_scale_=0;
  double display_changed_at_=0;
  ImVec2 last_display_{0,0};
  launcher_fonts::SharpFonts fonts_;
  // Heights of paired cards, in virtual units (see CardRow).
  std::string help_title_,help_text_;  // of the option in focus
  std::unique_ptr<rex::ui::ImmediateTexture> race_art_;
  std::map<std::string,std::unique_ptr<rex::ui::ImmediateTexture>> fx_art_;
  session::Last last_run_;
  bool open_recovery_=false;
  config::Values good_video_;
  double good_next_=0;
  std::string zip_start_;
  std::string test_answer_;
  std::unique_ptr<rex::ui::ImmediateTexture> scene_art_,header_logo_;
  std::decay_t<decltype(rex::ui::DecodeImageRGBA(nullptr,0,std::declval<int&>(),std::declval<int&>()))> logo_pixels_;
  int logo_w_=0,logo_h_=0;float logo_scale_=0;
  rex::PathConfig paths_;
  config::Values known_;  // the settings file as this process last saw it
  config::Values shown_;  // what the controls meant then
  std::filesystem::file_time_type config_time_{};
  std::chrono::steady_clock::time_point next_config_check_{};
  std::filesystem::path root_,user_data_,pending_target_;
  std::filesystem::path binary_root_;
  std::function<void(rex::PathConfig)> resume_;
  std::shared_ptr<State> state_;
  std::thread worker_;
  std::thread dlss_worker_;
  std::atomic<bool> dlss_busy_{false},dlss_stop_{false};
  std::atomic<float> dlss_progress_{0.0f};
  std::mutex dlss_mutex_;
  std::string dlss_status_,dlss_error_;
  bool dlss_accept_=false;
  bool game_fullscreen_=true;
  bool show_on_start_=true;
  int language_=0;
  bool prizes_=true;
  bool cheat_boost_=false,cheat_skins_=false,cheat_specials_=false,cheat_credits_=false,cheat_intro_=false;
  int own_rate_=60,fps_=0,mode_=1,resolution_=kOutputDefault,aspect_=0,internal_=0,antialiasing_=2,upscale_mode_=0,generation_=0,sharpness_=0,ui_lang_=0;
  bool hd_textures_=true;int shadows_=0,distance_=0;
  bool show_fps_=false;
  bool write_logs_=false;
  int analyzer_=0;  // ht_diag.h: off, light, detailed
  keys::Binds binds_=keys::Load();
  keys::Editor keys_;
  int aniso_=6;  // index in kAnisoValues (16x: measured free, 05/11)
  std::array<std::string,4> player_names_;
  std::array<saveedit::Info,4> save_info_;
  std::vector<std::filesystem::path> auto_copies_;
  double auto_copies_next_=0,bring_next_=0;
  bool can_bring_=false;
  int auto_copy_=0;
  trophies::View trophies_view_;
  std::string trophies_key_,trophies_seen_;
  wallet::Wallet wallet_;  // of Reworked, for the save editor
  int edit_balance_=0;
  int edit_player_=0,edit_credits_=0,loaded_tab_=-1;
  std::filesystem::path loaded_user_data_;
  std::string profile_line_;
  double profile_next_=0;
  std::vector<std::filesystem::path> steam_profiles_;
};
}
void ShowSetupWizard(rex::ui::ImGuiDrawer* drawer,const rex::PathConfig& paths,
                     std::function<void(rex::PathConfig)> resume) {
  new SetupWizard(drawer,paths,std::move(resume));
}
}
