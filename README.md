# HydroThunderPORT: Hydro Thunder Hurricane on PC, Windows and Linux

**English** · [Português (Brasil)](README.pt-BR.md) · [Español](README.es.md)

Hydro Thunder Hurricane running as native code on Windows and Linux, with a Vulkan renderer made for it. Play the original game as it was, or the new Reworked mode with a garage, upgrades and boats made by players.

[**Download**](https://github.com/monscriser/HydroThunderPORT/releases/latest) · [Website](https://monscriser.github.io/HydroThunderPORT/) · [Boats and mods](https://hydrothunderport.pages.dev/) · [Report a problem](https://github.com/monscriser/HydroThunderPORT/issues)

[![Get it on RecompLauncher](https://img.shields.io/badge/RecompLauncher-HydroThunderPORT-ffc91f?labelColor=06263b)](https://recomplauncher.com/game/hydrothunderport)

<p align="center">
  <img src="docs/img/2.0/race-on.jpg" width="100%" alt="Effects on">
</p>

> The game is not included. You need your own copy, its update 0.0.2.1 and, if you have it, the DLC.

## Fixed in 2.2.1

- **Opening**: if something holds or blocks the start, such as an antivirus, repeated clicks no longer pile up and the program says what happened.
- **Mod boats**: the smoke of the exhausts now shows in the race when the boost blows, as in Brutus V8.
- **DLC tracks**: the sounds of the scenery are back for those who imported the DLC from a package. No need to import it again. Thank you to [Koufu765](https://github.com/Koufu765) for the report and the log.
- **Ultrawide monitors**: exclusive full screen no longer opens in 16:9 with black bars, and the tutorial fills the whole screen. Thank you to [ahmetmete2434-rgb](https://github.com/ahmetmete2434-rgb) for the report.
- **RecompLauncher**: the choice between Reworked and Original is at the top of the options.

## New in 2.2.0

- **Boat balance**: on Pro, Expert and Insane the weaker boats, original and mods, get speed and acceleration to compete. Novice does not change. In Original and in Reworked. Thank you to [avidichard](https://github.com/avidichard) for the idea.
- **Daily challenge** in Reworked: 365 of them, paid in credits or upgrade points. To turn it off: Reworked > Game and cheats > Notices > Daily challenge. The golden sign of new boats turns off there too, in New boat notice.
- **Mods**: a list that goes down, the most downloaded first, with the bars of each boat. Rate without an account, in the launcher and in the game. Up to 100 boats installed, with much less memory, and a golden sign when there is a new one.
- **13 languages** in the launcher and on the mods site, picked from your system.

## What changed since the FINAL BUILD

### Renderer

- New Vulkan renderer that reads the drawing calls of the game itself, in place of the emulated Xbox 360 graphics chip.
- The 3D scene is drawn at the resolution of your screen, or above it. MSAA 2x/4x, SMAA and FXAA.
- AMD FSR 3.1 on both systems, NVIDIA DLSS (RTX cards) and Intel XeSS on Windows. Frame generation with AMD FSR 3.1 or NVIDIA DLSS (Windows, RTX 40+): the game runs at half the refresh rate of your screen and the other half is generated (experimental).
- 16:10, 21:9 and 32:9 pictures show more of the track to the sides or above, with nothing stretched.
- What is hidden behind walls is not drawn, and equal draws in a row are joined. Draw distance has three levels.
- Optional HD textures (511), downloaded and removed in the launcher. They are ready before the race starts and leave memory when the track changes.

### Graphics effects

- Soft shadows, ambient occlusion, new water with reflections, caustics, fog, sun shafts, Bloom, tone, exposure and motion blur.
- All start off, and then the picture is the original one. There are six presets, a choice per track, and the cost of each effect on screen.
- They work in both modes, and can be changed during the race.

### Reworked mode

- A save of its own. The Original mode and its save stay as they were.
- Credits are spent on tracks, boats, championships and upgrades, with new prizes and prices.
- Garage: five upgrades per boat, colours, stickers, letters, flags, a name for the boat and statistics. Every save starts with 5 free upgrade points.
- Each achievement pays credits, and the hardest also pay upgrade points. You can turn this off.
- Insane difficulty: the rivals of Expert, and your boat blows up when it touches a wall.
- Photo mode with a free camera and pictures up to 8K.

### In both modes

- Any boat at any difficulty. The level changes the rivals, not your boat.
- Boats made by players: find them by category or rating, see them in 3D and install them without leaving the game, with just the controller. The launcher does it too.
- One boat can bring up to 8 skins, each with its own parts, turbo and rarity (common, epic or legendary).
- Options inside the game: most of the graphics change at once, even in the middle of a race. The button icons follow your controller (Xbox, PlayStation, Nintendo) or keyboard.
- 13 languages, in the text of the whole game: the game starts in the language of your system and changes at once in the options, even during a race. Russian, Polish, Turkish and Simplified Chinese are new. Voices stay in the languages the game already had.
- Achievements are kept on your computer and shown in the game and in the launcher. The one that asked for online wins now counts split screen wins.
- Split screen for 2 to 4 players on one computer, in both modes.

### Launcher

- New look, usable with just the controller. The first installation is guided.
- Automatic save backups with restore, save editor and paints shared as ZIP files.
- Performance analyzer: measures your races and makes a page with charts, drops and their likely cause. It starts off.
- On Linux the game closes cleanly when Steam ends it. The Lossless Scaling integration was removed.

### Fixed

- Wind trails beside a falling boat no longer start with a dry cut: they fade in.
- A can of boost that went past the camera was cut open and left a blue line on the screen for a moment. It is gone.
- The alien ship of Area 51 finishes its landing instead of jumping to the end of it.
- HD textures no longer show up late near the end of a race or on small signs.
- Water no longer covers part of the deck, and what it mirrors grows and fades instead of popping in.
- Shadows stay still while the camera moves.
- Textures are not lost after the first race with 4 players, and long sessions of 11 tracks in a row keep the memory in place.
- With effects on, the first race of a track has all of its scenery from the start.
- Installing and playing work in folders with Russian, Chinese or accented names.

## Photos

| Effects off | Effects on |
| --- | --- |
| ![Effects off](docs/img/2.0/race-off.jpg) | ![Effects on](docs/img/2.0/race-on.jpg) |

<p align="center">
  <img src="docs/img/2.0/stadium.jpg" width="49%" alt="Tsunami Cup">
  <img src="docs/img/2.0/paris.jpg" width="49%" alt="Seine">
</p>
<p align="center">
  <img src="docs/img/2.0/area51.jpg" width="49%" alt="Area 51">
  <img src="docs/img/2.0/lake-powell.jpg" width="49%" alt="Lake Powell">
</p>
<p align="center">
  <img src="docs/img/2.0/superwide.jpg" width="99%" alt="32:9 picture">
</p>
<p align="center">
  <img src="docs/img/2.0/ultrawide.jpg" width="99%" alt="21:9 picture">
</p>
<p align="center">
  <img src="docs/img/2.0/main-menu.jpg" width="32%" alt="Main menu">
  <img src="docs/img/2.0/garage.jpg" width="32%" alt="Garage">
  <img src="docs/img/2.0/upgrades.jpg" width="32%" alt="Upgrades">
</p>
<p align="center">
  <img src="docs/img/2.0/launcher-home.jpg" width="32%" alt="Launcher">
  <img src="docs/img/2.0/launcher-mods.jpg" width="32%" alt="Mods">
  <img src="docs/img/2.0/launcher-save.jpg" width="32%" alt="Save editor">
</p>

## Boats

Players model boats in Blender and publish them on the mods site, with up to 8 skins each. They show up in the game and in the launcher right away, for you to download, race and give 1 to 5 stars. The site has a guide and a kit to make a boat with the help of an AI. [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)

<p align="center">
  <img src="docs/img/2.0/boats/corsario-13.jpg" width="32%" alt="Corsário 13">
  <img src="docs/img/2.0/boats/santuario-20.jpg" width="32%" alt="Santuário 20">
  <img src="docs/img/2.0/boats/kyuubi-09.jpg" width="32%" alt="Kyuubi 09">
  <img src="docs/img/2.0/boats/grimorio-05.jpg" width="32%" alt="Grimório 05">
  <img src="docs/img/2.0/boats/kitsune-99.jpg" width="32%" alt="Kitsune 99">
  <img src="docs/img/2.0/boats/shenron-07.jpg" width="32%" alt="Shenron 07">
  <img src="docs/img/2.0/boats/shenlong-07.jpg" width="32%" alt="Shenlong 07">
  <img src="docs/img/2.0/boats/sol-pirata.jpg" width="32%" alt="Sol Pirata">
  <img src="docs/img/2.0/boats/vespera-13.jpg" width="32%" alt="Vespera 13">
</p>

## Performance

![Performance](docs/img/2.0/ally.svg)

Real races on a ROG Ally Z1 Extreme with CachyOS, limit of 120 FPS, with draw distance at the maximum, HD textures, SMAA and 16x filtering. Average of the 11 tracks at 1080p: 113.6 FPS at 20 W with effects off (December 29, 2026; from 102.9 to 119.9) and 87.8 FPS at 25 W with the Cinematic preset, the heaviest one (December 31, 2026; from 79.0 to 109.3). The chart is of Area 51, one of the heavy tracks: the bars with effects off are of December 28. The 1.3.0 FINAL BUILD had no average written down: its bar is the lowest FPS reported at the time on this track, where 1.2 went down to 55.

Both packages are PGO builds: the game code is compiled with a profile recorded in real races, so it runs faster.

## Requirements

| | |
| --- | --- |
| **System** | Windows 10/11 64-bit, or Linux with glibc 2.38 or newer |
| **Minimum: 720p, 60 FPS, effects off (estimate)** | Processor with 4 cores and 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB of RAM. Vulkan 1.3 graphics card with 2 GB (GeForce GTX 1050, Radeon RX 560) or an integrated Radeon 660M. |
| **Recommended: 4K, 120 FPS, Cinematic effects (estimate)** | Processor with 8 cores (Ryzen 7 5700X, Core i7-12700). 16 GB of RAM. Graphics card with 12 GB or more, of the level of a GeForce RTX 5070 Ti or Radeon RX 9070 XT. |
| **Disk** | 2 GB, and 4.5 GB more for the optional HD textures |
| **Where the estimates come from** | Measured on two machines. ROG Ally Z1 Extreme (CachyOS): 119.5 FPS at 720p with 20 W, 2.3 GB of memory in use, and up to 4.6 GB with Cinematic at 1080p. PC with a Ryzen 7 5700X, 32 GB and a GeForce RTX 5060 Ti (Windows): at 4K the card takes about 8 ms per frame with effects off, enough for 125 FPS, and 8 to 13 ms with Cinematic, enough for 75 to 125 FPS. The other models named here were not tested. |
| **Input** | Controller or keyboard, up to 4 local players |

## Install

1. **Windows:** Extract the ZIP to a folder of its own and open `Launcher-Config.exe`.<br>**Linux:** Allow the AppImage to run (`chmod +x HydroThunderPORT*.AppImage`) and open it.
2. Choose your game, the update 0.0.2.1 and the DLC. The launcher prepares a copy and does not change the originals.
3. Pick Original or Reworked and press Play. Settings can create a Steam shortcut.

Coming from an older version? Extract the new one to another folder. The launcher remembers where the game and the saves are.

From 1.3.0 to RecompLauncher: your saves are not moved by themselves. 1.3.0 kept them in a `user_data` folder next to your game (inside the folder you chose as the game, or beside the ISO or package you chose), unless you picked another place. The launcher's copy reads `recompdata\library\user_data` (Linux: `recompdata/library/user_data`) inside the folder the game is installed in: copy what is in the old folder there, with the game closed. In the same way, mods you put in `data\MODS` or beside your ISO go to `recompdata\library\MODS`.

## RecompLauncher

The package carries the integration file of RecompLauncher: guided setup, straight to the game, settings, saves in the cloud, check of your copy and the mods folder.

## Known limitations

- Frame generation is experimental: it was not confirmed yet on a handheld, and foam can look softer in the frames it makes.
- FSR 3.1 and XeSS can leave trails in the foam. NVIDIA DLSS needs Windows and an RTX card (RTX 40 or newer for frame generation).
- 21:9 and 32:9 were tested in windows of that shape, not yet on a real ultrawide screen.
- With effects on, the first opening of each track takes a few seconds more.
- There is no Xbox LIVE. In Original, Multiplayer also races over the local network, or over a VPN such as Radmin VPN, where a match can also be joined by its host's address. A lobby can have a code: it keeps out players who were not invited, but it is no strong password, as nothing is encrypted. Everyone needs the same version and, if the host has the DLC, the DLC too, and the firewall of each computer has to let UDP ports 36000 to 36016 through (Windows asks at the first match). We do not recommend opening ports on the router. Reworked has split screen only.

## Online play

This version has no online matches over the internet, only the local network and VPN. We looked into it seriously and it can be done, but it needs a server running all the time, which brings monthly costs that grow with the number of players. I cannot take on that cost now, so online is on hold, with no date promised.

## Versions

| | |
| --- | --- |
| **2.2.1 REWORKED** | Fixes: sounds of the DLC tracks, ultrawide monitors, RecompLauncher options, smoke of the mod boats |
| **2.2.0 REWORKED** | Boat balance by difficulty, challenge of the day, a better mods list, ratings without an account, 13 languages |
| **2.1.0 REWORKED** | LAN races in Original, the Xbox LIVE skins open offline, a guard against the full-screen freeze on Wayland, HD textures in RecompLauncher |
| **2.0.0 REWORKED** | Native Vulkan renderer, Reworked mode, graphics effects, boats made by players, new launcher |
| **1.3.0 FINAL BUILD** | Shaders of every track prepared before the menu |
| **1.2.0 BETA** | Less driver work per draw; the audio thread stopped spinning on Linux |
| **1.1.0 BETA** | Save editor, players 3 and 4, anisotropic filtering |
| **1.0.0 BETA** | PGO builds and the choice of the saves folder |

## Building from source

Everything written for this project builds from the repository, without any file of the game: launcher, importer, renderer and runtime, for Windows and Linux. [GitHub Actions](.github/workflows/build.yml) does it on every change. The recompiled code of the game is not here: you make it from your own copy. Follow [docs/BUILDING.md](docs/BUILDING.md).

## Report a problem

Open an [issue](https://github.com/monscriser/HydroThunderPORT/issues) with the version, system, graphics card and driver, the track, and what you did before the problem. Never attach game files.

## Support my work

If you would like to support my work as an independent developer, you can do so on [Patreon](https://www.patreon.com/monscriser). Support is entirely optional: every release stays free and identical for everyone, and no game files are ever offered.

## Credits

Thank you to every person and project below. The licenses are in [`licenses/`](licenses/).

**The game**

- [Vector Unit](https://www.vectorunit.com/): made Hydro Thunder Hurricane; Microsoft Game Studios published it
- Midway: made the first Hydro Thunder

**Foundation**

- [htrecomp](https://github.com/visibou/htrecomp), by visibou: the start of this port, and the notes on the save format
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), by Tom Clay and contributors: turns the Xbox 360 code into native code
- [Xenia](https://github.com/xenia-project/xenia), by Ben Vanik and contributors: the emulator ReXGlue comes from
- [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), by Gustavo Garcia (ElGuslml): the base of the new renderer
- [DiligentCore](https://github.com/DiligentGraphics/DiligentCore), by Diligent Graphics: the Vulkan layer of the renderer
- [XexTool-RE](https://github.com/mrtitanic777/XexTool-RE), by Logan Greer and contributors: reads your copy of the game

**Ideas and references**

- [Xenia Canary](https://github.com/xenia-canary/xenia-canary): ways to spend less processor time on drawing
- [Xenia Edge](https://github.com/has207/xenia-edge), by has207: faster texture uploads and constants
- [peerloomllc/xenia-canary](https://github.com/peerloomllc/xenia-canary): dynamic constant buffers
- [King Kong Recompiled](https://github.com/TekRantGaming/king-kong-recompiled), by TekRantGaming and contributors: finding the camera of the scene (adapted code)
- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp): the idea of a native renderer that NativeXRenderer follows
- [Hell's Gate](https://github.com/florinp93/hells-gate-recomp), by florinp93: that idea on ReXGlue with DiligentCore
- [PiratesAtWorldsEndRecomp](https://github.com/ElGuslml/PiratesAtWorldsEndRecomp) and [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), by ElGuslml: NativeXRenderer in other games
- [UFC3ReX](https://github.com/360recomper/UFC3ReX) and [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): projects studied during planning
- [UFC3MONS](https://github.com/monscriser/UFC3MONS): sister project: launcher and performance work
- [Lossless Scaling](https://store.steampowered.com/app/993090/): [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk) by PancakeTAS and its [Decky plugin](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): frame generation in the earlier versions

**Picture**

- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK): FSR 3.1 and frame generation, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) and [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)
- [NVIDIA DLSS](https://github.com/NVIDIA/DLSS) and [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)
- [Intel XeSS](https://github.com/intel/xess): upscaling on Windows
- [SMAA](https://github.com/iryoku/smaa), by Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro and Diego Gutierrez
- [hdtext](https://github.com/hdtext/hdtexthydrothunder): the optional HD textures

**Libraries and tools**

- [Dear ImGui](https://github.com/ocornut/imgui), by Omar Cornut: the launcher and the panels
- [SDL](https://github.com/libsdl-org/SDL) and [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): controllers
- [FFmpeg](https://ffmpeg.org/): sound of the game
- [LLVM](https://llvm.org/) and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) by Martin Storsjö: the compiler
- [Khronos](https://github.com/KhronosGroup): Vulkan Headers and Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers and glslang
- [volk](https://github.com/zeux/volk), Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap and aes_128
- [three.js](https://github.com/mrdoob/three.js) and [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): the mods site
- [RecompLauncher](https://github.com/elripalda/RecompLauncher), by elripalda: the integration format

**Art and letters**

- [SteamGridDB](https://www.steamgriddb.com/game/34946): art for Steam by CriticalComposer, JayTYo, mickeya42 and Monscriser
- [Barlow](https://github.com/jpt/barlow), Anybody, Roboto, Karla and Noto Sans SC: the fonts

**Community**

- [Xarishark](https://github.com/Xarishark): the RecompLauncher support and the LAN races
- [avidichard](https://github.com/avidichard): the idea of the boat balance by difficulty and of the bars of each mod
- [undecuple](https://github.com/undecuple): the frame rate limit that was not saved
- [Reports](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, KChito-HDMI and game713
- [Boats](https://hydrothunderport.pages.dev/): everyone who makes, rates and races them

Unofficial community project, not affiliated with Microsoft, Xbox or Vector Unit. Names and artwork of the game belong to their owners. No game files are distributed.
