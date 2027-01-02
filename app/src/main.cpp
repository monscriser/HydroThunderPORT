// htrecomp - Hydro Thunder Hurricane, ReXGlue recompiled project
//
// This file is yours to edit. 'rexglue migrate' will NOT overwrite it.

#include "hydrothunder_init.h"
#include "ht_app_common.h"
#include "ht_cpu.h"
#include "ht_update_fetch.h"
#if HT_D3D_OBSERVER_PROBE
#include "ht_d3d_probe.h"
#endif
#if HT_NXR_TRACE
#include "ht_nxr_trace.h"
#endif
#include <rex/input/input_system.h>
#include <rex/ui/window.h>
#include <rex/ui/ui_event.h>
#include "ht_boot_test.h"

#include "ht_achievement_notice.h"
#include "ht_fps_overlay.h"
#include "ht_shader_progress.h"
#include "ht_shader_seed.h"
#include "ht_owned_content_labels.h"
#include "ht_diag.h"
#include "ht_rest.h"
#include "ht_autopilot.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

#include <chrono>
#if defined(HT_PGO_GEN) && HT_PGO_GEN
// PGO profiling build only (CMake HT_PGO=GEN): tests end the game by killing it, so the
// profile counters are written every 10 s to LLVM_PROFILE_FILE (each write is cumulative).
extern "C" int __llvm_profile_write_file(void);
namespace {
struct HtPgoDumper {
  HtPgoDumper() {
    std::thread([] {
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        __llvm_profile_write_file();
      }
    }).detach();
  }
} g_ht_pgo_dumper;
}  // namespace
#endif
#include <rex/logging.h>
#include <rex/ppc.h>
#include <rex/cvar.h>
#include <rex/runtime.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/xnotifylistener.h>
extern "C" void rex_original_XamShowMarketplaceUI(PPCContext&, uint8_t*);
extern "C" void rex_original_XGetLanguage(PPCContext&, uint8_t*);
#include <rex/ui/keybinds.h>
#include <imgui.h>

#include "ht_crash_report.h"
#include "ht_launch.h"
#include "ht_pad_state.h"
#include <rex/hook.h>
#include <mutex>

namespace {
// The SDK keeps one list of devices and expects one caller at a time.
std::recursive_mutex device_lock;
std::atomic<int64_t> game_read_at{0};

int64_t SteadyMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

// The generated wrapper calls XamInputGetState(user, 1, state). Preserve
// its return code and packet number. Filter only the gamepad payload.
namespace ht::photo { std::atomic<bool>& Active(); uint16_t Filter(uint16_t buttons, float lx, float ly); }  // ht_photo.h
REX_EXTERN(rex_original_sub_823EFDD0);
REX_HOOK_RAW(sub_823EFDD0) {
  const uint32_t slot = (ctx.r3.u32 & 255) == 255 ? 0 : ctx.r3.u32;
  const uint32_t address = ctx.r4.u32;
  {
    std::lock_guard devices(device_lock);
    rex_original_sub_823EFDD0(ctx, base);
  }
  if (slot >= 4 || !address) return;
  if (!game_read_at.exchange(SteadyMs(), std::memory_order_relaxed)) {
    // Once: the game is past its loading. Away from this thread, so the first frame does not wait for the disk.
    std::thread([] { ht::session::Current().Playing(); }).detach();
    ht::crash::TestCrash(true);
  }
  if (ctx.r3.u32 == 0) {
    ht::pad::Seen(slot, REX_LOAD_U16(address + 4), REX_LOAD_U8(address + 6), REX_LOAD_U8(address + 7), int16_t(REX_LOAD_U16(address + 8)), int16_t(REX_LOAD_U16(address + 10)),
                  int16_t(REX_LOAD_U16(address + 12)), int16_t(REX_LOAD_U16(address + 14)));
  }
  if (ctx.r3.u32 == 0 && ht::autopilot::Allowed() && slot == ht::pad::Last()) {
    if (const auto pad = ht::autopilot::Run::Get().Read(REX_LOAD_U16(address + 4)); pad.ours) {
      REX_STORE_U32(address + 4, 0); REX_STORE_U32(address + 8, 0); REX_STORE_U32(address + 12, 0);
      REX_STORE_U16(address + 4, pad.buttons); REX_STORE_U8(address + 7, pad.gas); REX_STORE_U16(address + 8, uint16_t(pad.steer));
      return;
    }
  }
  if (ht::photo::Active() && ctx.r3.u32 == 0) {  // the camera has the sticks
    const uint16_t left = ht::photo::Filter(REX_LOAD_U16(address + 4), float(int16_t(REX_LOAD_U16(address + 8))), float(int16_t(REX_LOAD_U16(address + 10))));
    REX_STORE_U32(address + 4, 0); REX_STORE_U32(address + 8, 0); REX_STORE_U32(address + 12, 0);
    REX_STORE_U16(address + 4, left);
  }
}

// The game's other calls into the same list: capabilities and vibration.
#define HT_ONE_DEVICE_CALLER(name)               \
  REX_EXTERN(rex_original_##name);               \
  REX_HOOK_RAW(name) {                           \
    std::lock_guard devices(device_lock);        \
    rex_original_##name(ctx, base);              \
  }
HT_ONE_DEVICE_CALLER(sub_823EFDC8)
HT_ONE_DEVICE_CALLER(sub_823EFDE0)
HT_ONE_DEVICE_CALLER(sub_826A0708)
#undef HT_ONE_DEVICE_CALLER

// NVIDIA Optimus / AMD PowerXpress discrete-GPU opt-in. The drivers only read
// these from the executable's export table; copies inside rexruntime.dll are
// invisible to them, which leaves hybrid-graphics laptops rendering on the
// integrated GPU. They must live here, in the exe image itself.
#if defined(_WIN32)
#include <windows.h>
#include <timeapi.h>
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) unsigned long AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#if defined(_WIN32)
namespace {

// First-chance exception logger.
//
// SetUnhandledExceptionFilter is not enough on its own: it only runs for
// exceptions nothing else handles, and never for __fastfail (which is how
// STATUS_HEAP_CORRUPTION aborts). A vectored handler registered first sees every
// exception before any SEH frame or handler inside the recompiled code can
// swallow it. That is how the boot crash was found, and it costs nothing while
// nothing is throwing.
//
// Levels are deliberately low: a first-chance exception is often normal guest
// behaviour, so this must not read as a fault.
LONG CALLBACK HtVectoredHandler(EXCEPTION_POINTERS* info) {
  if (!info || !info->ExceptionRecord) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  const DWORD code = info->ExceptionRecord->ExceptionCode;

  // Noise that is normal and not worth a line each time.
  switch (code) {
    case 0x406D1388:            // SetThreadName marker
    case DBG_PRINTEXCEPTION_C:  // OutputDebugString
    case 0x4001000A:            // DBG_PRINTEXCEPTION_WIDE_C
      return EXCEPTION_CONTINUE_SEARCH;
    default:
      break;
  }

  const void* addr = info->ExceptionRecord->ExceptionAddress;
  const char* kind = "";
  switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:    kind = " ACCESS_VIOLATION"; break;
    case 0xE06D7363:                    kind = " C++ exception";    break;
    case 0xC0000374:                    kind = " HEAP_CORRUPTION";  ht::crash::Report(info); break;
    case EXCEPTION_STACK_OVERFLOW:      kind = " STACK_OVERFLOW";   break;
    case EXCEPTION_ILLEGAL_INSTRUCTION: kind = " ILLEGAL_INSN";     break;
    default: break;
  }

  if (code == EXCEPTION_ACCESS_VIOLATION &&
      info->ExceptionRecord->NumberParameters >= 2) {
    // An AV is worth surfacing even when something downstream handles it.
    REXLOG_WARN("[ht] VEH tid={} code=0x{:08X}{} at {} - {} of 0x{:X}",
                ::GetCurrentThreadId(), static_cast<uint32_t>(code), kind, addr,
                info->ExceptionRecord->ExceptionInformation[0] ? "write" : "read",
                static_cast<uint64_t>(info->ExceptionRecord->ExceptionInformation[1]));
    // Name the module and offset of the fault and of a few callers, so a crash
    // inside a DLL can be located without a debugger.
    auto describe = [](DWORD64 pc) {
      HMODULE module = nullptr;
      char name[MAX_PATH] = "?";
      if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCSTR>(pc), &module) &&
          module) {
        char path[MAX_PATH];
        if (GetModuleFileNameA(module, path, MAX_PATH)) {
          const char* base = strrchr(path, '\\');
          strncpy(name, base ? base + 1 : path, MAX_PATH - 1);
          name[MAX_PATH - 1] = 0;
        }
      }
      return fmt::format("{}+0x{:X}", name,
                         module ? pc - reinterpret_cast<DWORD64>(module) : pc);
    };
    if (info->ContextRecord) {
      CONTEXT ctx = *info->ContextRecord;
      std::string frames;
      for (int frame = 0; frame < 12 && ctx.Rip; ++frame) {
        frames += (frame ? " <- " : "") + describe(ctx.Rip);
        DWORD64 image_base = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(ctx.Rip, &image_base, nullptr);
        if (!function) {
          // Leaf function: the return address is on top of the stack.
          if (!ctx.Rsp || IsBadReadPtr(reinterpret_cast<void*>(ctx.Rsp), 8)) break;
          ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
          ctx.Rsp += 8;
          continue;
        }
        void* handler_data = nullptr;
        DWORD64 establisher = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, ctx.Rip, function, &ctx, &handler_data,
                         &establisher, nullptr);
      }
      REXLOG_WARN("[ht] VEH stack: {}", frames);
    }
  } else {
    REXLOG_DEBUG("[ht] VEH tid={} code=0x{:08X}{} at {}", ::GetCurrentThreadId(),
                 static_cast<uint32_t>(code), kind, addr);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}

}  // namespace
#endif

// ---------------------------------------------------------------------------
// Guest-function tracing.
//
// Development tooling, off by default. Flip to 1 to pull in the hooks that
// found the boot bug (see src/ht_debug_hooks.h and investigation-map.md).
// Leave it at 0 for anything you intend to play: every hook logs synchronously
// on the guest thread and the volume is enough to hurt frame pacing, audio
// continuity and input latency.
// ---------------------------------------------------------------------------
#define HT_TRACE_GUEST_ENTRY 0

#if HT_TRACE_GUEST_ENTRY
#include "ht_debug_hooks.h"
#endif

// CPU: a real pause in the game's spin-wait step (see the header).
#include "ht_spin_backoff.h"
#include "ht_water.h"
#include "ht_aspect.h"
#include "ht_shadow_cover.h"
#include "ht_boost_can.h"
#include "ht_draw_distance.h"
#include "ht_boat_at.h"
#include "ht_prop_animation.h"
#include "ht_native_math.h"
#include "ht_cheats.h"
#include "ht_shared_memory.h"
#include "ht_window_icon.h"
#include "ht_achievement_trace.h"
#include "ht_reworked.h"
#include "ht_fx_shaders.h"
#include "ht_economy.h"
#include "ht_upgrades_hooks.h"
#include "ht_spin.h"
#include "ht_native_menu.h"
#include "ht_offline_feats.h"

REXCVAR_DEFINE_BOOL(ht_auto_hide_cursor, true, "Game",
                    "Hide the idle mouse pointer during gameplay");

REXCVAR_DEFINE_INT32(ht_button_icons, 0, "Input", "Buttons on screen: 0 automatic, 1 keyboard, 2 PlayStation, 3 Xbox, 4 Nintendo Switch")
    .range(0, 4);
REXCVAR_DEFINE_INT32(ht_analyzer, 0, "Game", "Performance analyzer: 0 off, 1 light, 2 detailed (from the next start of the game)").range(0, 2);
REXCVAR_DEFINE_BOOL(ht_update_check, true, "Game", "The launcher looks for a new version when it opens");
REXCVAR_DEFINE_BOOL(ht_save_auto_backup, true, "Game", "Keep automatic copies of the saves, made when the game starts");
REXCVAR_DEFINE_BOOL(ht_daily_challenge, true, "Game", "Reworked: show the challenge of the day in the main menu");
REXCVAR_DEFINE_BOOL(ht_new_boat_notice, true, "Game", "A dot on the button Reworked when the site has a boat not seen yet");
REXCVAR_DEFINE_BOOL(ht_achievement_notice, true, "Game", "Show a notice when the game unlocks an achievement");
REXCVAR_DEFINE_BOOL(ht_achievement_rewards, true, "Game", "Reworked: each achievement pays credits, the hardest also free points for the boats");
REXCVAR_DEFINE_BOOL(ht_achievement_sound, true, "Game", "Play a short chime with the achievement notice");

REXCVAR_DEFINE_BOOL(ht_show_fps, false, "Game",
                    "Show the frame rate overlay during play");
REXCVAR_DEFINE_BOOL(ht_guest_exit_hard, true, "Hydro Thunder",
                    "When the game quits by itself, exit like a window close (skip the crashing teardown)");

// 1.1 BETA: local player names (split screen), set in the launcher.
#include "ht_player_names.h"
#include "ht_theme.h"
REXCVAR_DEFINE_STRING(ht_player_name_1, "Player 1", "Hydro Thunder", "Player 1 name (up to 15 letters)");
REXCVAR_DEFINE_STRING(ht_player_name_2, "Player 2", "Hydro Thunder", "Player 2 name (up to 15 letters)");
REXCVAR_DEFINE_STRING(ht_player_name_3, "Player 3", "Hydro Thunder", "Player 3 name (up to 15 letters)");
REXCVAR_DEFINE_STRING(ht_player_name_4, "Player 4", "Hydro Thunder", "Player 4 name (up to 15 letters)");

class HtPureApp : public HtBaseApp {
 public:
  using HtBaseApp::HtBaseApp;

  bool SetupEnvironment() override {
#if defined(_WIN32)
    // Also cover presentation setup, which happens before runtime construction.
    AddVectoredExceptionHandler(1,HtVectoredHandler);
#endif
    auto crash_file=ht::session::NewCrashFile(ht::SettingsDirectory());
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
    // In the folder the player sends.
    {std::error_code ec;const auto sent=ht::AnalysesFolder(ht::SettingsDirectory());if(std::filesystem::create_directories(sent,ec);!ec)crash_file=sent/crash_file.filename();}
#endif
    ht::crash::Install(crash_file);
    return HtBaseApp::SetupEnvironment();
  }

  // A screen mode nobody confirmed, from a start that never reached the menu: the old one comes back.
  void BeforePlay() override {
    try {
      if (ht::options::Model::CheckStart(config_path_, config_path_.parent_path())) spdlog::warn("[ht-menu] the old screen mode is back");
    } catch (const std::exception& error) { spdlog::warn("[ht-menu] {}", error.what()); }
  }

  std::string_view GetBuildTitle() const override {
    return HT_BUILD_TITLE;
  }

  std::string_view GetBuildStamp() const override {
    return HT_BUILD_STAMP;
  }

  std::filesystem::path ConfigFile() const override { return config_path_; }

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    // RecompLauncher starts this program itself, not HydroThunder.exe: ask for the processor here too, and close with
    // the code its file explains.
    if (!ht::RecompLauncherData().empty() && !ht::cpu::Supported()) std::_Exit(22);
    return std::unique_ptr<HtPureApp>(
        new HtPureApp(ctx, "hydrothunder", PPCImageConfig));
  }

 protected:
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    ht::theme::LoadFonts(atlas, rex::filesystem::GetExecutableFolder() / "ui", ht::PortLocale(ht::UiLanguage()));
  }

  void OnConfigureStyle(ImGuiStyle& style, rex::ui::Style& sdk_style) override {
    ht::theme::Apply(style);
    sdk_style.toast.text = ht::theme::kText;
    sdk_style.toast.title = ht::theme::kAccent;
    sdk_style.toast.rounding = style.WindowRounding;
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
#if defined(HT_DIAG_BUILD) && HT_DIAG_BUILD
    // From the launcher on: its log, the downloads and the shaders' preparation are recorded too.
    ht::diag::Telemetry::Get().Start();
#endif
    ht::update::fetch_note = [](const std::string& line) { REXLOG_INFO("[ht-net] {}", line); };
    // Vulkan Native is the only renderer offered. A development test can still start the SDK's path to compare.
    const char* test = std::getenv("HT_BOOT_TEST");
    if (config.gpu_plugin.empty() || !test || *test != '1') {
      config.gpu_plugin = "native";
    }
    rex::cvar::SetFlagByName("gpu_plugin", config.gpu_plugin);
#if defined(_WIN32)
    // Raise the process timer resolution to 1 ms.
    //
    // The guest vblank generator (graphics_system.cpp, "GPU VSync" thread)
    // paces itself with Sleep(1ms). Windows' default timer resolution is
    // ~15.6 ms, so that sleep overshoots badly and guest vblanks arrive
    // irregularly - measured gaps of up to 32 ms against a 16.67 ms target.
    // Nothing else in the process raises it: the SDL audio driver explicitly
    // sets SDL_HINT_TIMER_RESOLUTION to "0", and timeBeginPeriod is called
    // nowhere in the SDK.
    //
    // This was found because maximising the window made the audio stutter
    // disappear - a window resize makes DWM raise the system timer resolution,
    // which accidentally fixed the vblank pacing.
    if (timeBeginPeriod(1) != TIMERR_NOERROR) {
      REXLOG_WARN("[ht] timeBeginPeriod(1) failed; guest vblank pacing will be coarse");
    }

    // Needed to turn a faulting RIP back into a guest function via the PDB.
    REXLOG_DEBUG("[ht] host image base = {}", fmt::ptr(::GetModuleHandleW(nullptr)));
#endif
    HtBaseApp::OnPreSetup(config);
  }

  // Shader pre-compilation for all tracks: merge the shipped shader LIST into the player's storage
  // right before the SDK loads it; the game then compiles everything for this GPU (progress screen).
  void OnPreLaunchModule() override {
    HtBaseApp::OnPreLaunchModule();
    ht::ReleaseMemoryNames();
    if (runtime() && !runtime()->cache_root().empty() && ht::fx::On()) ht::fx::Store::Get().Open(runtime()->cache_root() / "native_x_renderer", rex::filesystem::GetExecutableFolder() / ht::fx::Store::kFile);
    if (rex::cvar::GetFlagByName("gpu_plugin") == "native") {
      return;
    }
    if (rex::cvar::GetFlagByName("ht_shader_precompile") == "false" || !runtime() ||
        runtime()->cache_root().empty()) {
      return;
    }
    try {
      const auto r = ht::shaderseed::Merge(rex::filesystem::GetExecutableFolder(), runtime()->cache_root());
      REXLOG_WARN("[ht-shaders] shader list: found={} added shaders={} pipelines={} format_mismatch={}",
                  r.seed_found, r.shaders, r.pipelines, r.format_mismatch);
    } catch (const std::exception& e) {
      REXLOG_WARN("[ht-shaders] shader list merge failed: {}", e.what());
    }
  }

  void OnPostLaunchModule(rex::system::XThread* thread) override {
    HtBaseApp::OnPostLaunchModule(thread);
    ht::crash::InstallFaults();
    ht::crash::TestCrash();
#if HT_D3D_OBSERVER_PROBE
    ht::AttachD3dObserverProbe(runtime()->graphics_system());
#endif
#if HT_NXR_TRACE
    ht::InitializeNxrTrace(*runtime(), window());
#endif

    // The release window title.
    //
    // Set here rather than by renaming the app, because GetName() also builds
    // the config filename (rex_app.cpp:112) - and the release title contains a
    // colon, which is illegal in a Windows path. The SDK sets its own title
    // during setup (rex_app.cpp:291), so this has to run afterwards; this hook
    // does, and window() is public.
    if (auto* win = window()) {
      win->SetTitle(HT_WINDOW_TITLE);
    }

    // Player names: given to the four local profiles before the guest starts.
    GivePlayerNames();

    // Suspend mouse-and-keyboard controller emulation while the settings panel
    // is open.
    //
    // With mnk_mode on, MnkInputDriver::UpdateMouseCapture hides the cursor and
    // re-centres it EVERY FRAME (mnk_input_driver.cpp:296). The pointer can
    // therefore never rest on a widget, so the panel looks like it ignores the
    // mouse entirely. InputDriver::is_active() exists for exactly this and
    // nothing in the SDK ever supplies it - InputSystem::SetActiveCallback has
    // no callers - so the default is "always active".
    //
    // Suspending also stops keystrokes reaching the game as controller input
    // while a text box has focus, which is wanted in its own right: typing a
    // window width should not steer the boat.
    // Persist installed DLC metadata and its full configured entitlement before
    // the guest starts, so re-opening the app doesn't require marketplace UI.
    if (const int restored = ht::dlc::RestoreSounds(user_data_root_))
      REXLOG_WARN("[ht-content] sounds of {} DLC tracks put back where the game reads them", restored);
    auto* content = runtime()->kernel_state()->content_manager();
    const auto packages = content->ListContent(
        1, 0, rex::system::XContentType::kMarketplaceContent, 0x5841096A);
    REXLOG_WARN("[ht-content] Full XBLA license active; update 0.0.2.1; {} installed DLC packages", packages.size());
    bool installed_content_owned=!packages.empty();
    for (const auto& package : packages) {
      const auto header_result = content->WriteContentHeaderFile(0, package, 0xFFFFFFFFu);
      uint32_t license = 0;
      const auto open_result = content->OpenContent("ht-installed-content-check", 0, package, license);
      REXLOG_WARN("[ht-content] {} header={:08X} open={:08X} license={:08X}",
                  package.file_name(), uint32_t(header_result), uint32_t(open_result), license);
      installed_content_owned &= header_result == 0 && open_result == 0 && license == 0xFFFFFFFFu;
      // A folder without the archive still counts as installed content here, and the game then shows no DLC track.
      std::error_code missing;
      if (package.file_name() == "Pack01" &&
          !std::filesystem::is_regular_file(user_data_root_ / "0000000000000000/5841096A/00000002/Pack01/Pack01.apf", missing)) {
        REXLOG_ERROR("[ht-content] Pack01 is incomplete: Pack01.apf is missing, the DLC tracks will not appear");
        installed_content_owned = false;
      }
      if (open_result == 0) content->CloseContent("ht-installed-content-check");
    }
    const auto content_root=library_root_;
    bool content_caption_active=false;
    // pt-BR texts apply whether or not the DLC is owned; the "purchased" caption only when it is.
    if(ht::ReadyForLaunch(content_root))
      ht::language::Folder()=content_root/"content_ui";
      content_caption_active=ht::InstallOwnedContentLabels(runtime(),content_root,installed_content_owned) &&
                             installed_content_owned;

    if (const char* flow_test = std::getenv("HT_CONTENT_FLOW_TEST");
        flow_test && std::strcmp(flow_test, "1") == 0) {
      auto* kernel = runtime()->kernel_state();
      auto listener = rex::system::object_ref<rex::system::XNotifyListener>(
          new rex::system::XNotifyListener(kernel));
      listener->Initialize(3, 10);
      uint32_t id = 0, data = 0;
      bool startup_owned = false;
      while (listener->DequeueNotification(&id, &data))
        startup_owned |= id == 0x02000007;
      PPCContext call{};
      call.r3.u64 = 0;
      call.r4.u64 = 1;
      call.r5.u64 = (uint64_t(0x5841096A) << 32) | 1;
      call.r6.u64 = 0xFFFFFFFF;
      rex_original_XamShowMarketplaceUI(call, runtime()->memory()->virtual_membase());
      bool saw_open = false, saw_owned = false, saw_closed = false;
      while (listener->DequeueNotification(&id, &data)) {
        saw_open |= id == 9 && data == 1;
        saw_owned |= id == 0x02000007;
        saw_closed |= id == 9 && data == 0;
      }
      PPCContext language_call{};
      rex_original_XGetLanguage(language_call, runtime()->memory()->virtual_membase());
      const auto configured_language=std::stoul(rex::cvar::GetFlagByName("user_language"));
      const bool passed = language_call.r3.u32 == configured_language &&
                          call.r3.u32 == 0 && startup_owned && saw_open && saw_owned && saw_closed &&
                          rex::cvar::GetFlagByName("license_mask") == "4294967295";
      kernel->UnregisterNotifyListener(listener.get());
      std::ofstream result(rex::filesystem::GetExecutableFolder() / "content-flow-test.json");
      result << "{\"passed\":" << (passed ? "true" : "false")
             << ",\"startupOwned\":" << (startup_owned ? "true" : "false")
             << ",\"uiOpened\":" << (saw_open ? "true" : "false")
             << ",\"contentInstalled\":" << (saw_owned ? "true" : "false")
             << ",\"uiClosed\":" << (saw_closed ? "true" : "false")
             << ",\"returnCode\":" << call.r3.u32
             << ",\"gameLanguage\":" << language_call.r3.u32
             << ",\"contentCaptionActive\":" << (content_caption_active ? "true" : "false") << "}";
      result.flush();
      REXLOG_WARN("[ht-content-test] passed={} startup={} open={} installed={} closed={} result={:08X}",
                  passed, startup_owned, saw_open, saw_owned, saw_closed, call.r3.u32);
      std::exit(passed ? 0 : 20);
    }

    auto* input = dynamic_cast<rex::input::InputSystem*>(runtime()->input_system());
    if (input) {
      const char* boot_test = std::getenv("HT_BOOT_TEST");
      if (boot_test && std::strcmp(boot_test, "1") == 0) {
        const char* players = std::getenv("HT_TEST_PLAYERS");
        uint32_t count = 2;
        if (players && (std::strcmp(players, "3") == 0 || std::strcmp(players, "4") == 0)) {
          count = static_cast<uint32_t>(players[0] - '0');
        }
        for (uint32_t player = 0; player < count; ++player) {
          input->AddDriver(std::make_unique<rex::input::HtBootTestDriver>(player));
        }
        auto* kernel = runtime()->kernel_state();
        auto* content = kernel->content_manager();
        for (uint32_t i = 0; i < 4; ++i) {
          auto* p = kernel->user_profile(i);
          if (!p || !p->signin_state() || p->storage_name() != ht::players::DefaultName(int(i)))
            throw std::runtime_error("Local player profile validation failed");
          for (uint32_t j = 0; j < i; ++j) {
            auto* q = kernel->user_profile(j);
            if (p->xuid() == q->xuid() ||
                content->ResolveGameUserContentPath(p->xuid()) == content->ResolveGameUserContentPath(q->xuid()))
              throw std::runtime_error("Local player storage is not independent");
          }
        }
        if (kernel->user_profile(4))
          throw std::runtime_error("Local player profile validation failed");
        REXLOG_WARN("[ht-boot-test] Players 1-4 identities and independent storage verified");
          const auto packages = content->ListContent(
              1, 0, rex::system::XContentType::kMarketplaceContent, 0x5841096A);
          for (const auto& package : packages) {
            uint32_t mask = 0;
            const auto result = content->OpenContent("ht-license-probe", 0, package, mask);
            REXLOG_WARN("[ht-boot-test] DLC {} result={:08X} mask={:08X} configured={}", package.file_name(), uint32_t(result), mask, rex::cvar::GetFlagByName("license_mask"));
            if (result != 0 || mask != 0xFFFFFFFFu)
              throw std::runtime_error("Installed DLC license validation failed");
            content->CloseContent("ht-license-probe");
            REXLOG_WARN("[ht-boot-test] DLC {} opened with license FFFFFFFF", package.file_name());
          }
        REXLOG_WARN("[ht-boot-test] integration input enabled");
      }
    }
  }

  void OnShutdown() override {
    HtBaseApp::OnShutdown();
  }

  // Match the SDK window-close policy: end the title cooperatively and flush logs
  // before leaving the host. On Windows even std::_Exit runs DLL detach callbacks.
  // Releasing live Vulkan queries there can re-enter an already unloaded layer.
  [[noreturn]] void FinishHostExit() {
    ht::diag::Telemetry::Get().Finish();
    ht::disk::Files().Flush(std::chrono::seconds(5));
    ht::session::Current().Closed();
    if (restarting_) {
      REXLOG_INFO("[ht-exit] Starting the game again");
      rex::FlushLogging();
      ht::Relaunch();
    }
    rex::FlushLogging();
#if defined(_WIN32)
    ::TerminateProcess(::GetCurrentProcess(), 0);
#endif
    std::_Exit(0);
  }

  void OnClosing(rex::ui::UIEvent&) override {
    if (closing_.exchange(true)) return;
    REXLOG_INFO("[ht-exit] Window closing, shutting down...");
    ht::session::Current().Closed();
    // A driver or a thread that does not answer can't keep the window on screen.
    std::thread([] {
      std::this_thread::sleep_for(std::chrono::seconds(5));
      ht::disk::Files().Flush(std::chrono::seconds(5));
#if defined(_WIN32)
      ::TerminateProcess(::GetCurrentProcess(), 0);
#endif
      std::_Exit(0);
    }).detach();
    if (runtime() && runtime()->kernel_state()) {
      runtime()->kernel_state()->TerminateTitle();
    }
    REXLOG_INFO("[ht-exit] Title terminated, closing host");
    FinishHostExit();
  }

  void OnGuestThreadExit(rex::system::XThread* thread) override {
    HtBaseApp::OnGuestThreadExit(thread);
    // Let OnClosing finish TerminateTitle when it woke this thread.
    if (closing_.load() || !REXCVAR_GET(ht_guest_exit_hard)) return;
    REXLOG_WARN("[ht-exit] game exited by itself; closing host");
    FinishHostExit();
  }

  void OnConfigurePaths(rex::PathConfig& paths) override {
    const char* test = std::getenv("HT_BOOT_TEST");
    if (rex::cvar::GetFlagByName("gpu_plugin").empty() || !test || *test != '1') {
      rex::cvar::SetFlagByName("gpu_plugin", "native");
    }
    HtBaseApp::OnConfigurePaths(paths);
    if (rex::cvar::GetFlagByName("gpu_plugin") == "native") {
      if (!paths.cache_root.empty()) {
        paths.cache_root += "-native";
      }
    }
    config_path_ = paths.config_path;
    user_data_root_ = paths.user_data_root;
  }

  // Ignore auto-repeat for overlay keybinds.
  //
  // Windows sends repeated WM_KEYDOWN while a key is held, and the SDK's
  // rex::ui::ProcessKeyEvent fires a bind's callback on every one of them
  // without consulting KeyEvent::prev_state(). Every overlay bind is a toggle,
  // so a single held keypress flips the overlay open/closed several times and
  // an even count leaves it closed - which looks exactly like the keybind not
  // working at all. Measured: one F5 press produced four toggles.
  //
  // ReXApp::OnKeyDown does nothing but call ProcessKeyEvent, so filtering
  // repeats here fixes every bind (F3 debug, F4 settings, backtick console, F5)
  // without patching the SDK. Guest input is unaffected: it arrives through the
  // MnK driver's own listener, not this one.
  void OnKeyDown(rex::ui::KeyEvent& e) override {
    // The SDK resolves bindings by virtual key alone. Keep Alt+F4 out of the F4 binding.
    if (e.virtual_key() == rex::ui::VirtualKey::kF4 && e.is_alt_pressed()) {
      e.set_handled(true);
      if (!e.prev_state()) RequestGameClose();
      return;
    }
    if (e.prev_state()) {
      return;
    }
    if (ht::garage::Typing()) {  // the name of a boat, on the keyboard
      const int key = int(e.virtual_key());
      bool capital = e.is_shift_pressed();
#ifdef _WIN32
      if (GetKeyState(VK_CAPITAL) & 1) capital = !capital;
#endif
      if (const int lan = ht::menu_screens::LanTyping()) {  // the number pad for an address or a code, the dot for an address
        if (lan == ht::menu_screens::kTypeAddress && ((key == 0xBE && !e.is_shift_pressed()) || key == 0x6E)) { ht::garage::Type('.'); e.set_handled(true); return; }
        if (key >= 0x60 && key <= 0x69) { ht::garage::Type('0' + key - 0x60); e.set_handled(true); return; }
      }
      if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') || key == 0x20 || key == 0x08 || key == 0x0D) { ht::garage::Type(key >= 'A' && key <= 'Z' && !capital ? key + 0x20 : key); e.set_handled(true); return; }
    }
    // The native menu waits for the new key of an action.
    if (auto& menu = ht::options::Menu(); menu.Capturing()) {
      if (e.virtual_key() == rex::ui::VirtualKey::kEscape) menu.Key("");
      for (const auto& [unused, name] : ht::keys::kCapturable)
        if (rex::ui::ParseVirtualKey(name) == e.virtual_key()) { menu.Key(name); break; }
      e.set_handled(true);
      return;
    }
    if (ht::photo::Active()) ht::photo::Key(int(e.virtual_key()), true);
    // ReXApp::OnKeyDown is private, so call what it calls. Overriding a private
    // virtual is fine; only invoking the base version is not.
    rex::ui::ProcessKeyEvent(e);
  }

  // The camera of the photo mode, from the keyboard and the mouse.
  void OnKeyUp(rex::ui::KeyEvent& e) override { ht::photo::Key(int(e.virtual_key()), false); }
  void OnMouseDown(rex::ui::MouseEvent& e) override { if (ht::photo::Active()) ht::photo::Button(true, e.x(), e.y()); }
  void OnMouseUp(rex::ui::MouseEvent& e) override { ht::photo::Button(false, e.x(), e.y()); }
  void OnMouseMove(rex::ui::MouseEvent& e) override { if (ht::photo::Active()) ht::photo::Moved(e.x(), e.y()); }
  void OnMouseWheel(rex::ui::MouseEvent& e) override { if (ht::photo::Active()) ht::photo::Wheel(float(e.scroll_y()) / 120.0f); }

  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog() override {
    if (!imgui_drawer() || !runtime()) return nullptr;
    return std::make_unique<ht::AchievementNotice>(imgui_drawer(), runtime());
  }

  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
#if !defined(_WIN32)
    ht::SetWindowIcons(rex::filesystem::GetExecutableFolder() / "steam_art" / "icon.png");
#endif
    if (const char* test = std::getenv("HT_BOOT_TEST"); test && std::string_view(test) == "1") {
      rex::ui::RegisterBind("bind_ht_portal_test", "F9", "Toggle portal depth test (validation)", [] {
        const auto previous = rex::cvar::GetFlagByName("force_additive_depth_test");
        const bool enabled = previous != "true" && previous != "1";
        rex::cvar::SetFlagByName("force_additive_depth_test", enabled ? "true" : "false");
        REXLOG_WARN("[ht-portal-ab] depth workaround={}", enabled);
      });
      // Draws the notice of the first achievement without unlocking anything.
      rex::ui::RegisterBind("bind_ht_notice_test", "F12", "Show an achievement notice (validation)", [this] {
        if (!runtime() || !runtime()->kernel_state()) return;
        const auto list = achievements().ListAchievements();
        if (!list.empty()) achievements().ShowAchievementNotification(list.front().id);
      });
    }
    auto toggle_fps = [this, drawer](bool on) {
      if (on && !ht_fps_) {
        ht_fps_ = std::make_unique<HtFpsOverlay>(drawer);
      } else if (!on) {
        ht_fps_.reset();
      }
    };

    ApplyCursorPolicy();
    {
      auto& host = ht::options::Menu().host;
      host.config = config_path_;
      host.settings = config_path_.parent_path();
      host.changed = [this, toggle_fps](const std::string& name) {
        if (name == "ht_button_icons" || name.starts_with("keybind_")) {
          app_context().CallInUIThreadDeferred([] { HtDrawButtonIcons(true); });
          return;
        }
        if (name.starts_with("ht_player_name_")) { GivePlayerNames(); return; }  // on the thread of the game, which reads them
        if (name.starts_with("ht_fx_")) { ht::fx::Apply(); return; }
        if (name != "ht_show_fps" && name != "ht_auto_hide_cursor") return;
        app_context().CallInUIThreadDeferred([this, toggle_fps] {
          if (closing_.load()) return;
          toggle_fps(rex::cvar::GetFlagByName("ht_show_fps") == "true");
          ApplyCursorPolicy();
        });
      };
      host.window = [this] {
        app_context().CallInUIThreadDeferred([this] {
          if (closing_.load()) return;
          ApplyGameWindow();
          ht::options::Menu().WindowReady();
        });
      };
      app_context().CallInUIThreadDeferred([] {
        int count = 0;
        SDL_Window** windows = SDL_GetWindows(&count);
        if (windows && count) KeepDisplayRate(windows[0]);
        SDL_free(windows);
      });
      host.picture = [] { return ht::image::Apply(true); };
      host.boats = [this, drawer](bool on) {
        app_context().CallInUIThreadDeferred([this, drawer, on] {
          if (closing_.load()) return;
          if (on && !ht_boats_) ht_boats_ = std::make_unique<ht::mods_tab::Frame>(drawer);
          else if (!on) ht_boats_.reset();
        });
      };
      host.restart = [this] { app_context().CallInUIThreadDeferred([this] { restarting_ = true; RequestGameClose(); }); };
      auto& trophies = ht::menu_screens::Achievements();
      trophies.xex = ht::GameDirectory(library_root_) / "default.xex";
      trophies.user_data = ht::UserDataRoot(library_root_);
      ht::options::Menu().Open();
    }
    rex::ui::RegisterBind("bind_ht_fps", "F6", "Toggle frame rate overlay", [this, toggle_fps] {
      const bool on = !ht_fps_;
      rex::cvar::SetFlagByName("ht_show_fps", on ? "true" : "false");
      toggle_fps(on);
    });

    // Restore the overlay if it was on when the config was written.
    if (rex::cvar::GetFlagByName("ht_show_fps") == "true") {
      toggle_fps(true);
    }

    // "Preparando shaders… N de M" while the cached pipelines are created before the game starts.
    ht_shader_progress_ = std::make_unique<HtShaderProgress>(drawer);
    ht_effects_progress_ = std::make_unique<HtEffectsProgress>(drawer, +[]() -> HtEffectsProgressNow {
      const auto& ahead = ht::fx::Ahead::Get();
      if (ahead.held || !ht::fx::Wanted()) return {};
      return {ahead.done, ahead.total};
    });
    HtBaseApp::OnCreateDialogs(drawer);
  }

 private:
  void GivePlayerNames() {
    auto* kernel = runtime()->kernel_state();
    for (int i = 0; i < ht::players::kCount; ++i) {
      auto* profile = kernel->user_profile(uint32_t(i));
      const auto name = ht::players::Effective(i, rex::cvar::GetFlagByName(ht::players::Cvar(i)));
      if (!profile || profile->name() == name) continue;
      profile->set_name(name);
      REXLOG_INFO("[ht-players] player {}: \"{}\"", i + 1, name);
    }
  }
  void RequestGameClose() {
    if (window() && OnWindowCloseRequested()) window()->RequestClose();
  }

  void ApplyCursorPolicy() {
    if (!window()) return;
    using Visibility = rex::ui::Window::CursorVisibility;
    const bool hide = rex::cvar::GetFlagByName("ht_auto_hide_cursor") == "true";
    window()->SetCursorVisibility(hide ? Visibility::kAutoHidden : Visibility::kVisible);
  }

  std::atomic<bool> closing_{false};
  std::atomic<bool> restarting_{false};
  std::filesystem::path config_path_;
  std::filesystem::path user_data_root_;
  std::unique_ptr<HtShaderProgress> ht_shader_progress_;
  std::unique_ptr<HtEffectsProgress> ht_effects_progress_;
  std::unique_ptr<HtFpsOverlay> ht_fps_;
  std::unique_ptr<ht::mods_tab::Frame> ht_boats_;
};

REX_DEFINE_APP(hydrothunder, HtPureApp::Create)

// ---------------------------------------------------------------------------
// Kept as a note so it is not reinvented.
//
// An earlier revision hooked the guest entry point from OnPreLaunchModule by
// rewriting PPCImageConfig.func_mappings in place. That could never work:
// func_mappings is consumed by Runtime::Setup() (runtime.cpp:185), which runs
// during ConstructRuntime, well before LaunchModule() calls OnPreLaunchModule()
// (rex_app.cpp:346-348). By the time the hook ran, the dispatcher table had
// already been built from the array. The hook also targeted 0x821201D0, which is
// not the entry point - both the XEX ENTRY_POINT header and the PE
// AddressOfEntryPoint give 0x823EC9F8, generated as xstart.
//
// To hook a guest function, pick one of:
//   * define a strong symbol with REX_HOOK_RAW - this overrides codegen's weak
//     __imp__ alias and is the ONLY option that catches direct calls
//     (see src/ht_debug_hooks.h);
//   * edit PPCFuncMappings[] before Runtime::Setup() consumes it;
//   * override OnPostLaunchModule(XThread*), which runs while the main guest
//     thread is still suspended and is the SDK's documented attach point.
// ---------------------------------------------------------------------------

