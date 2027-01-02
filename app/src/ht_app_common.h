#pragma once
#include "ht_last_choice.h"

#include <rex/rex_app.h>
#include <rex/filesystem.h>
#include <rex/system.h>
#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/ui/window.h>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <SDL3/SDL.h>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>

// Defined in ht_version.h so the settings panel can show the build without
// pulling in the whole app framework. One definition, two consumers.
#include "ht_auto_backup.h"
#include "ht_error_text.h"
#include "ht_image_options.h"
#include "ht_library_paths.h"
#include "ht_reworked_profile.h"
#include "ht_save_backup.h"
#include "ht_settings_text.h"
#include "ht_shader_cache.h"
#include "ht_wallet.h"
#include "ht_trophies.h"
#include "ht_session.h"
#include "ht_launch.h"
#include "ht_setup.h"
#include "ht_boot_test.h"
#include "ht_setup_wizard.h"
#include "ht_content_install.h"
#include "ht_version.h"
#include "ht_garage_files.h"
#include "ht_notice.h"
#include "ht_mod_forget.h"
#include "ht_profile_change.h"
#include "ht_instance.h"
#include "ht_system_language.h"
#include "ht_ui_text.h"

// Debug console, off unless the build asks for it. See where it is used.
#ifndef HT_DEV_CONSOLE
#define HT_DEV_CONSOLE 0
#endif

class HtBaseApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  virtual std::string_view GetBuildTitle() const = 0;
  virtual std::string_view GetBuildStamp() const = 0;
  virtual std::filesystem::path ConfigFile() const = 0;
  // The settings are loaded and the window does not exist yet; only when this run is the game, not the launcher.
  virtual void BeforePlay() {}
  // Notes how this run goes. After two openings that never reached the game, offers video settings that work anywhere:
  // a shortcut that skips the launcher has no other way back.
  void WatchSession() {
    const auto settings=ht::SettingsDirectory();
    auto& run=ht::session::Current();
    const auto last=run.Begin(settings,ConfigFile());
    if(last.end!=ht::session::End::kFine)spdlog::warn("[ht-session] the previous run did not close in order; openings without a game: {}",last.failures);
    if(last.failures<2)return;
    const char* test=std::getenv("HT_BOOT_TEST");
    const char* answer=std::getenv("HT_TEST_SAFE_VIDEO");
    const auto tr=ht::UiText();
    int choice=0;
    if(test&&!std::strcmp(test,"1"))choice=answer&&*answer=='1';
    else {
      const SDL_MessageBoxButtonData buttons[]={{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT,0,tr("Abrir como está","Open as it is","Abrir como está")},
                                                {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT,1,tr("Usar vídeo seguro","Use safe video","Usar video seguro")}};
      const SDL_MessageBoxData box{SDL_MESSAGEBOX_WARNING,nullptr,"Hydro Thunder",tr(
          "O jogo não conseguiu abrir nas últimas vezes. O vídeo seguro usa 720p em janela, sem efeitos. Os saves e as outras opções não mudam.",
          "The game could not open the last few times. Safe video uses 720p in a window, without effects. Saves and other options stay the same.",
          "El juego no pudo abrirse las últimas veces. El video seguro usa 720p en ventana, sin efectos. Las partidas y las demás opciones no cambian."),
          2,buttons,nullptr};
      if(!SDL_ShowMessageBox(&box,&choice))choice=0;
    }
    if(choice!=1)return;
    try { ht::session::Use(ConfigFile(),ht::session::Safe()); }
    catch(const std::exception& error) { spdlog::warn("[ht-session] {}",error.what()); }
    for(const auto& [key,value]:ht::session::Safe())rex::cvar::SetFlagByName(key,ht::config::Unquoted(value));
    run.Restarted(ConfigFile());
    spdlog::warn("[ht-session] safe video in use");
  }
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto executable=rex::filesystem::GetExecutableFolder();
    library_root_=ht::LibraryRoot(executable);
    // Before the profile and any data of the game: everything below depends on it.
    const char* testing=std::getenv("HT_BOOT_TEST");
    if(!(testing && std::strcmp(testing,"1")==0 && ht::RecompLauncherData().empty())) {
      std::filesystem::path settings;
      try {
        settings=ht::SettingsDirectory();
        std::filesystem::create_directories(settings);
      } catch(...) {
        if(const char* rl=std::getenv("RECOMPLAUNCHER"); rl && std::strcmp(rl,"1")==0) std::_Exit(23);
        throw;
      }
      std::ofstream(settings/"build-version.txt")<<GetBuildStamp()<<"\n";
      paths.config_path=settings/"hydrothunder.toml";
      // Check if the player already saved a fullscreen preference before seeding defaults.
      const auto existing_cfg = ht::config::Read(paths.config_path);
      rl_has_fullscreen_choice_ = existing_cfg.find("ht_game_fullscreen") != existing_cfg.end();
      const bool fresh=!std::filesystem::exists(paths.config_path);
      ht::SeedSettings(paths.config_path,executable/"hydrothunder.toml");
      // RecompLauncher writes a language only once the player picks one, which can be before the first start.
      const bool picked=!ht::RecompLauncherData().empty() && existing_cfg.find("user_language")!=existing_cfg.end();
      try{ht::FollowSystemLanguage(paths.config_path,fresh,picked);}catch(const std::exception& error){spdlog::warn("[ht-language] {}",error.what());}
      paths.cache_root=ht::ShaderCacheDirectory(library_root_);
      paths.metadata_root=settings;
      if(!ht::ReadyForLaunch(library_root_) && library_root_==executable)
        library_root_=settings/"library";
    }
    ht::SettledLibrary()=library_root_;
    // The mode comes before the profile and any data of the game. The settings are loaded after this call, so the
    // choice is read from the file itself; the command line wins. No choice yet (the first run after 2.0): Original.
    auto game_mode=rex::cvar::GetFlagByName("ht_game_mode");
    if(game_mode.empty()) {
      const auto saved=ht::config::Read(paths.config_path);
      if(const auto it=saved.find("ht_game_mode");it!=saved.end())game_mode=ht::config::Unquoted(it->second);
    }
    ht::mode::Current()=ht::mode::Parse(game_mode);
    if(ht::mode::Reworked()){ht::mode::ShareTracks(ht::OriginalUserDataRoot(library_root_),ht::UserDataRoot(library_root_));}
    spdlog::info("[ht-mode] {}",ht::mode::Name(ht::mode::Current()));
    paths.game_data_root=ht::GameDirectory(library_root_);
    paths.user_data_root=ht::UserDataRoot(library_root_);
  }

  bool SetupEnvironment() override {
    FILE* f = nullptr;
#if HT_STARTUP_TRACE
    f = fopen("startup_debug.txt", "w");
#endif
    if (f) { fprintf(f, "Entered SetupEnvironment\n"); fflush(f); }

    // 1. Determine local paths
    auto exe_dir = rex::filesystem::GetExecutableFolder();
    if (f) { fprintf(f, "Got exe_dir: %s\n", exe_dir.string().c_str()); fflush(f); }

    auto game_data = (exe_dir / "game_data").string();
    auto user_data = (exe_dir / "user_data").string();
#if defined(_WIN32)
    auto cache_data = (exe_dir / "cache_windows").string();
#else
    auto cache_data = (exe_dir / "cache_linux").string();
#endif
    if (f) { fprintf(f, "Constructed path strings\n"); fflush(f); }

    // 2. Override CVARs to force portable mode and bypass the GetUserFolder() hang
    REXCVAR_SET(game_data_root, game_data);
    REXCVAR_SET(user_data_root, user_data);
    REXCVAR_SET(cache_root, cache_data);
    if (f) { fprintf(f, "Set CVARs\n"); fflush(f); }

    ht::WaitForPreviousGame();

    // 3. Call base implementation
    if (f) { fprintf(f, "Calling rex::ReXApp::SetupEnvironment()\n"); fflush(f); }
    bool res = rex::ReXApp::SetupEnvironment();
    const bool under_rl = [] { const char* rl = std::getenv("RECOMPLAUNCHER"); return rl && std::strcmp(rl, "1") == 0; }();
    if (under_rl && rex::cvar::GetFlagByName("ht_direct_launch") == "true" && !ht::ReadyForLaunch(library_root_)) {
      spdlog::error("[ht-recomp] game files not prepared in {}; exiting with code 20", rex::path_to_utf8(library_root_));
      if (f) fclose(f);
      std::_Exit(20);
    }
    if (!rl_has_fullscreen_choice_) {
      if (const char* rl_mode = std::getenv("RECOMPLAUNCHER_MODE"); rl_mode && std::strcmp(rl_mode, "bigpicture") == 0) {
        rex::cvar::SetFlagByName("ht_game_fullscreen", "true");
        rex::cvar::SetFlagByName("fullscreen", "true");
        spdlog::info("[ht-recomp] RECOMPLAUNCHER_MODE=bigpicture: starting fullscreen");
      }
    }
    const bool playing=ht::ReadyForLaunch(library_root_) &&
      (rex::cvar::GetFlagByName("ht_direct_launch")=="true" ||
       rex::cvar::GetFlagByName("ht_import_on_start")=="false");
    if(playing && ht::instance::Acquire(ht::OriginalUserDataRoot(library_root_))==ht::instance::State::Taken) {
      spdlog::error("[ht-instance] another game is using the same saves; closing this one");
      if(under_rl) { if(f)fclose(f); std::_Exit(21); }
      const char* test=std::getenv("HT_BOOT_TEST");
      if(!test || std::strcmp(test,"1")!=0)
        rex::ShowSimpleMessageBox(rex::SimpleMessageBoxType::Warning,ht::UiText()(
            "O Hydro Thunder já está aberto com estes saves. Feche a outra janela antes de abrir de novo.",
            "Hydro Thunder is already running with these saves. Close the other window before starting it again.",
            "Hydro Thunder ya está abierto con estas partidas. Cierra la otra ventana antes de abrirlo de nuevo."));
      if(f)fclose(f);
      return false;
    }
    if(playing) {
      const auto user_data=ht::UserDataRoot(library_root_);
      if(ht::trophies::RepairLedger(user_data))spdlog::warn("[ht-achievements] interrupted save of the achievements recovered");
      if(ht::mode::Reworked())try{
        if(ht::reworked_profile::Renew(library_root_))spdlog::info("[ht-mode] the progress copied from Original was put aside; Reworked starts from zero");
      }catch(const std::exception& error){spdlog::error("[ht-mode] {}",error.what());}
      if(ht::mode::Reworked()&&ht::profile_change::Recover(user_data))spdlog::warn("[ht-edit] a change of the save editor that was cut short was put back");
      ht::mods::ForgetBoats(ht::reworked_profile::Folder(library_root_),ht::OriginalUserDataRoot(library_root_),ht::SettingsDirectory()/"mods");
      ht::disk::Files().Start([](const std::filesystem::path& file){REXLOG_WARN("[ht-disk] {} was not written",rex::path_to_utf8(file.filename()));});
      // The profile of Reworked is read once, after a copy asked for in the menu took its place.
      ht::reworked::Choices().Open(user_data);
      if(ht::mode::Reworked()){
        // A profile that never raced has a wallet too: without one the free points of a boat were refused with no word.
        std::error_code ec;
        std::filesystem::create_directories(user_data,ec);
        auto& wallet=ht::wallet::Mine();
        wallet.Open(user_data);
        if(!wallet.Started())wallet.Loaded(0);
      }else{ht::wallet::Mine().Open(user_data);ht::wallet::Mine().Follow();}
      HtOpenMods(library_root_);
      if(ht::mode::Reworked()){HtOpenGarage(library_root_);ht::challenges::Mine().Open(user_data);}
      ht::mods::News().Open(ht::SettingsDirectory()/"mods",rex::cvar::GetFlagByName("ht_mod_catalog"),rex::cvar::GetFlagByName("ht_new_boat_notice")!="false");
      if(ht::mode::Reworked())if(const int gifts=ht::prizes::PayGifts()){  // reached before they paid
        spdlog::info("[ht-wallet] gifts already reached paid {}",gifts);
        const auto text=ht::UiText();
        ht::notice::Say(text("Bônus de carreira!","Career bonus!","¡Bono de carrera!"),ht::prizes::Words(gifts,0,std::atoi(text("0","1","2"))));
      }
      if(ht::mode::Reworked()&&rex::cvar::GetFlagByName("ht_achievement_rewards")!="false"){  // done before, or while the prizes were off
        const auto paid=ht::trophies::PayAll(user_data);
        if(paid.credits||paid.points){
          spdlog::info("[ht-prize] achievements already done paid {} credits and {} points",paid.credits,paid.points);
          const auto text=ht::UiText();
          ht::notice::Say(text("Prêmios das conquistas","Achievement prizes","Premios de los logros"),ht::prizes::Words(paid.credits,paid.points,std::atoi(text("0","1","2"))));
        }
      }
      if(rex::cvar::GetFlagByName("ht_save_auto_backup")!="false")try {
        static constexpr const char* kResults[]={"copied","unchanged","no save yet","the save is damaged, not copied"};
        spdlog::info("[ht-autosave] {}",kResults[int(ht::autosave::Make(library_root_))]);
      } catch(const std::exception& error) { spdlog::warn("[ht-autosave] {}",error.what()); }
    }
    if(playing){WatchSession();BeforePlay();}
    if (f) { fprintf(f, "Finished rex::ReXApp::SetupEnvironment(): %d\n", res); fflush(f); }

    rex::cvar::SetFlagByName("license_mask", "4294967295");
    // Same as the Xenia Canary profile this game is known to run well with on
    // the ROG Ally: memexport readback forces a GPU->CPU sync in the middle of
    // the frame and page-state refresh costs CPU every frame; Hydro Thunder
    // needs neither. ht_compat_* lets a player turn them back on.
    if (rex::cvar::GetFlagByName("ht_compat_memexport_readback") != "true")
      rex::cvar::SetFlagByName("readback_memexport", "false");
    if (rex::cvar::GetFlagByName("ht_compat_page_state") != "true")
      rex::cvar::SetFlagByName("clear_memory_page_state", "false");
    rex::cvar::SetFlagByName("primitive_processor_cache_min_indices", "4096");
    // Remaining Xenia Canary parity (the profile used on the ROG Ally):
    // 360-accurate non-seamless cube maps (also cheaper), CPU vertex shading
    // for unclipped draws, and dithered output for smoother gradients.
    rex::cvar::SetFlagByName("non_seamless_cube_map", "true");
    rex::cvar::SetFlagByName("execute_unclipped_draw_vs_on_cpu", "true");
    rex::cvar::SetFlagByName("present_dither", "true");
    rex::cvar::SetFlagByName("local_network_only", "true");
    // Avoid a busy presentation loop repeatedly displaying an unchanged guest
    // frame. The simulation's vblank remains independent of the host display.
    rex::cvar::SetFlagByName("vulkan_allow_present_mode_immediate",
                             rex::cvar::GetFlagByName("ht_present_tearing") == "true" ? "true" : "false");
    // Mailbox is safe now that the host only repaints on new guest frames
    // (no busy loop); it lowers latency without tearing. FIFO is the fallback.
    rex::cvar::SetFlagByName("vulkan_allow_present_mode_mailbox", "true");
    rex::cvar::SetFlagByName("vulkan_allow_present_mode_fifo_relaxed", "false");
    // No longer options: whoever had left the sound off would have no way to turn it on.
    rex::cvar::SetFlagByName("audio_mute", "false");
    rex::cvar::SetFlagByName("audio_maxqframes", "8");

    // Setup uses a regular desktop window; fullscreen is chosen when playing.
    const char* boot_test = std::getenv("HT_BOOT_TEST");
    const bool test_mode = boot_test && std::strcmp(boot_test, "1") == 0;
    // GPU A/B tests only (tools/test/gpu_race.ps1): "name=value;name=value"
    // applied over the forced values above, which the toml cannot change.
    if (const char* overrides = std::getenv("HT_TEST_CVARS"); test_mode && overrides) {
      std::string list = overrides;
      for (size_t start = 0; start < list.size();) {
        size_t end = list.find(';', start);
        if (end == std::string::npos) end = list.size();
        const std::string item = list.substr(start, end - start);
        if (const size_t eq = item.find('='); eq != std::string::npos) {
          rex::cvar::SetFlagByName(item.substr(0, eq), item.substr(eq + 1));
          spdlog::warn("[ht-test] cvar {}={}", item.substr(0, eq), item.substr(eq + 1));
        }
        start = end + 1;
      }
    }
    if (!test_mode && ((rex::cvar::GetFlagByName("ht_direct_launch") != "true" && rex::cvar::GetFlagByName("ht_import_on_start") == "true") ||
                       !ht::ReadyForLaunch(library_root_))) {
      rex::cvar::SetFlagByName("fullscreen", "false");
      FitLauncherWindow();
    } else {
      NoticeScreen();
      if (rex::cvar::GetFlagByName("fullscreen") != "true") FitGameWindow();
      else if (rex::cvar::GetFlagByName("fullscreen_mode") == "exclusive") FitExclusiveScreen();
    }

    if (!res) {
      if (f) fclose(f);
      return false;
    }

    // 4. Optional debug console.
    //
    // Off in a release build. AllocConsole gives the process a SECOND visible
    // window - a black console titled with the exe path - which looks broken
    // to a player and is the window most scripts and screenshot tools pick up
    // by mistake. Build with -DHT_DEV_CONSOLE=1 when you want the live log.
    // The rex_log.txt file sink below is always active either way, so nothing
    // is lost for bug reports.
#if HT_DEV_CONSOLE
#if defined(_WIN32)
    AllocConsole();
    freopen("CONOUT$", "w", stdout);
    freopen("CONOUT$", "w", stderr);
#endif
    auto console_sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    console_sink->set_pattern("[%l] [%n] %v");
    spdlog::default_logger()->sinks().push_back(console_sink);
#endif

    const auto logs=test_mode ? exe_dir : ht::SettingsDirectory()/"logs";
    // Launcher option "Gravar registros" (ht_write_logs): no rex_log.txt either.
    if (rex::cvar::GetFlagByName("ht_write_logs") == "true") try {
      std::filesystem::create_directories(logs);
      auto file_sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(rex::path_to_utf8(logs/"rex_log.txt"), true);
      file_sink->set_pattern("[%l] [%n] %v");
      spdlog::default_logger()->sinks().push_back(file_sink);
    } catch (const std::exception&) {
      // Read-only location: keep running without this extra log file.
    }

    // 5. Game files.
    //
    // This port ships no game content. If game_data is not there yet, walk the
    // player through importing it from their own copy - see src/ht_setup.h.
    // Does nothing once the files are in place.
    if(ht::ReadyForLaunch(library_root_))
      std::filesystem::create_directories(ht::GameDirectory(library_root_) / "DataCache");

    if (f) { fprintf(f, "SetupEnvironment complete\n"); fclose(f); }
    return true;
  }

  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
    const auto root = library_root_;
    const char* testing = std::getenv("HT_BOOT_TEST");
    if ((testing && std::strcmp(testing, "1") == 0) ||
        (ht::ReadyForLaunch(root) && (rex::cvar::GetFlagByName("ht_direct_launch") == "true" || rex::cvar::GetFlagByName("ht_import_on_start") == "false")))
      return defaults;
    if (window()) window()->SetTitle("Hydro Thunder Hurricane - Configurador");
    // Automated checks click the launcher on a desktop of their own; the game has its own switch for that.
    if (const char* input = std::getenv("HT_TEST_LAUNCHER_INPUT"); input && std::strcmp(input, "1") == 0)
      rex::input::HtBootTestFile::Get();
    ht::ShowSetupWizard(imgui_drawer(), defaults, std::move(resume));
    return std::nullopt;
  }
 protected:
  static SDL_DisplayID ChosenDisplay(SDL_DisplayID otherwise) {
    const int monitor = std::atoi(rex::cvar::GetFlagByName("monitor").c_str());
    int count = 0;
    SDL_DisplayID* displays = monitor > 0 ? SDL_GetDisplays(&count) : nullptr;
    if (displays && monitor <= count) otherwise = displays[monitor - 1];
    SDL_free(displays);
    return otherwise;
  }
  // The shape of the screen, for "Automatic" in the aspect ratio.
  static void NoticeScreen() {
    SDL_Rect bounds{};
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetDisplayBounds(ChosenDisplay(SDL_GetPrimaryDisplay()), &bounds) && bounds.w > 0 && bounds.h > 0)
      ht::image::g_screen_aspect = double(bounds.w) / bounds.h;
  }

  // Exclusive full screen: the smallest mode of the monitor that holds the picture and has the monitor's own shape. The
  // output sizes are 16:9, and an ultrawide monitor shows such a mode with black bars on the sides (issue 21).
  static bool ExclusiveMode(SDL_DisplayID display, int w, int h, SDL_DisplayMode* out) {
    const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(display);
    if (!desktop || desktop->w <= 0 || desktop->h <= 0) return false;
    const double shape = double(desktop->w) / desktop->h;
    *out = *desktop;
    int count = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(display, &count);
    for (int i = 0; modes && i < count; ++i) {  // the largest first, and of one size the fastest first
      const SDL_DisplayMode& m = *modes[i];
      if (m.h > 0 && m.w >= w && m.h >= h && m.w < out->w && std::abs(double(m.w) / m.h / shape - 1.0) < 0.015) *out = m;
    }
    SDL_free(modes);
    return true;
  }
  // At the start the window asks for the mode by window_width and window_height.
  void FitExclusiveScreen() {
    SDL_DisplayMode mode{};
    const auto [w, h] = ht::image::OutputSize(std::max(ht::image::Number("ht_output_width"), 640), ht::image::Aspect(ht::image::Number("ht_aspect")));
    if (!SDL_WasInit(SDL_INIT_VIDEO) || !ExclusiveMode(ChosenDisplay(SDL_GetPrimaryDisplay()), w, h, &mode)) return;
    rex::cvar::SetFlagByName("window_width", std::to_string(mode.w));
    rex::cvar::SetFlagByName("window_height", std::to_string(mode.h));
    spdlog::warn("[ht-window] exclusive: picture {}x{}, monitor at {}x{}", w, h, mode.w, mode.h);
  }

  // The launcher opens at 1280x720 (the shape of its picture), or smaller when the screen is.
  void FitLauncherWindow() {
    int w = 1280, h = 720;
    SDL_Rect usable{};
    NoticeScreen();
    if (SDL_WasInit(SDL_INIT_VIDEO) && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) && usable.w > 0 && usable.h > 0) {
      const float density = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
      // Room for the title bar and borders.
      w = std::clamp(int((usable.w - 16) / density), 640, w);
      h = std::clamp(int((usable.h - 48) / density), 480, h);
    }
    rex::cvar::SetFlagByName("window_width", std::to_string(w));
    rex::cvar::SetFlagByName("window_height", std::to_string(h));
  }

  // Windowed game: the launcher's resolution is in real pixels, but the SDK treats
  // window_width/height as logical size and multiplies by the Windows scale (150% turned
  // 1920x1080 into 2880x1620 and 2560x1440 into a full 4K screen - user report, 04/11).
  // Convert to logical with the same primary-display scale the SDK uses before the window
  // exists, and keep the window inside the monitor's usable area (16:9 kept).
  void FitGameWindow() {
    int w = std::atoi(rex::cvar::GetFlagByName("window_width").c_str());
    int h = std::atoi(rex::cvar::GetFlagByName("window_height").c_str());
    // Kept as 16:9 by the menus. A size of another shape was written by hand, and stays.
    if (w * 9 / 16 == h) std::tie(w, h) = ht::image::OutputSize(w, ht::image::Aspect(ht::image::Number("ht_aspect")));
    if (w <= 0 || h <= 0 || !SDL_WasInit(SDL_INIT_VIDEO)) return;
    float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (!(scale > 0.0f)) scale = 1.0f;
    const unsigned dpi = unsigned(scale * 96.0f + 0.5f);
    double pw = w, ph = h;
    const SDL_DisplayID display = ChosenDisplay(SDL_GetPrimaryDisplay());
    SDL_Rect usable{};
    if (SDL_GetDisplayUsableBounds(display, &usable) && usable.w > 0 && usable.h > 0) {
      // Room for the title bar and borders.
      const double fit = std::min({1.0, (usable.w - 16.0) / pw, (usable.h - 48.0) / ph});
      pw *= fit; ph *= fit;
    }
    const int lw = std::max(320, int(std::floor(pw * 96.0 / dpi)));
    const int lh = std::max(180, int(std::floor(ph * 96.0 / dpi)));
    rex::cvar::SetFlagByName("window_width", std::to_string(lw));
    rex::cvar::SetFlagByName("window_height", std::to_string(lh));
    spdlog::warn("[ht-window] windowed {}x{} px, display scale {:.2f}, usable {}x{} -> logical {}x{}",
                 w, h, scale, usable.w, usable.h, lw, lh);
  }
  // The screen mode, the size and the monitor chosen with the game open. From the thread of the window.
  // The renderer needs the screen's Hz for the generated frames; on Linux only this thread may ask.
  static void KeepDisplayRate(SDL_Window* game) {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(game));
    if (mode && mode->refresh_rate >= 1.0f) rex::cvar::SetFlagByName("native_x_renderer_display_hz", std::to_string(int(mode->refresh_rate + 0.5f)));
  }
  void ApplyGameWindow() {
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_Window* game = windows && count ? windows[0] : nullptr;
    SDL_free(windows);
    if (!game) return;
    const int asked = std::max(std::atoi(rex::cvar::GetFlagByName("ht_output_width").c_str()), 640);
    const auto [w, h] = ht::image::OutputSize(asked, ht::image::Aspect(ht::image::Number("ht_aspect")));
    const bool full = rex::cvar::GetFlagByName("ht_game_fullscreen") == "true";
    const SDL_DisplayID display = ChosenDisplay(SDL_GetDisplayForWindow(game));
    const bool was_full = (SDL_GetWindowFlags(game) & SDL_WINDOW_FULLSCREEN) != 0;
    const bool moves = display != SDL_GetDisplayForWindow(game);
    if (was_full && (moves || !full)) { SDL_SetWindowFullscreen(game, false); SDL_SyncWindow(game); }
    if (moves || !full) {
      double fit = 1.0;
      SDL_Rect usable{};
      if (SDL_GetDisplayUsableBounds(display, &usable) && usable.w > 0 && usable.h > 0)
        fit = std::min({1.0, (usable.w - 16.0) / w, (usable.h - 48.0) / h});
      const float density = std::max(SDL_GetWindowPixelDensity(game), 0.1f);  // the picture is in pixels
      SDL_RestoreWindow(game);
      SDL_SetWindowSize(game, int(w * fit / density), int(h * fit / density));
      SDL_SetWindowPosition(game, SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED_DISPLAY(display));
      SDL_SyncWindow(game);
    }
    rex::cvar::SetFlagByName("fullscreen", full ? "true" : "false");
    if (full) {
      SDL_DisplayMode mode{};
      const bool own = rex::cvar::GetFlagByName("fullscreen_mode") == "exclusive" && ExclusiveMode(display, w, h, &mode);
      SDL_SetWindowFullscreenMode(game, own ? &mode : nullptr);
      SDL_SetWindowFullscreen(game, true);
      SDL_SyncWindow(game);
    }
    KeepDisplayRate(game);
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(game, &pw, &ph);
    REXLOG_INFO("[ht-window] {} {}x{} on display {}: {}x{}", full ? rex::cvar::GetFlagByName("fullscreen_mode") : "window", w, h, display, pw, ph);
  }
  std::filesystem::path library_root_;
  bool rl_has_fullscreen_choice_ = false;
};
