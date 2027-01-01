# HydroThunderPORT 2.1.0 REWORKED

![HydroThunderPORT 2.1.0](https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/lake-powell.jpg)

## Download

| Windows | Linux |
| --- | --- |
| [`HydroThunderPORT-2.1.0-windows-x64.zip`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.1.0/HydroThunderPORT-2.1.0-windows-x64.zip) | [`HydroThunderPORT-2.1.0-linux-x64.AppImage`](https://github.com/monscriser/HydroThunderPORT/releases/download/v2.1.0/HydroThunderPORT-2.1.0-linux-x64.AppImage) |
| [VirusTotal](https://www.virustotal.com/gui/file/f33377064d3db098a621be543c421a8980dc142d328c536ab7a5e134a215895c) | [VirusTotal](https://www.virustotal.com/gui/file/fa140a0117734e4967fa2a2325e09db99400257858489caf990ac5132e3c82b5) |

VirusTotal, January 1, 2027: Windows 0 of 68, Linux 1 of 65. The one alert on Linux is from Microsoft (`Wacatac`, a name ending in "ml", an automatic guess). We believe it is a false alarm: Microsoft Defender, updated the same day, finds nothing in the package or in the files inside it. The source code is in this repository.


## Release notes · Notas da versão · Notas de la versión

Click your language to open · Clique no idioma para abrir · Haz clic en tu idioma para abrir

<details>
<summary><h3>English</h3></summary>

Hydro Thunder Hurricane running as native code on Windows and Linux, with a Vulkan renderer made for it. Play the original game as it was, or the new Reworked mode with a garage, upgrades and boats made by players.

The game is not included. You need your own copy, its update 0.0.2.1 and, if you have it, the DLC.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-off.jpg" width="49%" alt="Effects off">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-on.jpg" width="49%" alt="Effects on">
</p>
<p align="center"><sub>Effects off · Effects on</sub></p>

### New in 2.1.0

- **Races over the local network** in Original: in Multiplayer, search for a match, create one or join by address, also over a VPN, with a lobby code if you want. Tested with two games, Windows with Windows and Windows with Linux, on one computer; a VPN, more than two players and two separate devices are not tested yet. Work by Xarishark.
- **The five Xbox LIVE skins open offline**: Cutthroat, Razorback, Rad Hazard, Whiplash and Psyclone ask for Gold alone or in split screen, on the same track and with the same boat. If you already had that Gold, win the race once more. Cutthroat and Razorback were tested in the game; the other three use the same path.
- **Linux with Wayland**: a guard against the picture that froze in full screen. It was tested in a simulation; we still need to hear from players who had the problem.
- **RecompLauncher**: HD textures can be downloaded during setup, and mods, textures and save copies stay in the library it uses. If you put mods in `data\MODS` or beside your ISO, move them by hand to `recompdata\library\MODS`. Work by Xarishark.

### Online play

This version has no online matches over the internet, only the local network and VPN. We looked into it seriously and it can be done, but it needs a server running all the time, which brings monthly costs that grow with the number of players. I cannot take on that cost now, so online is on hold, with no date promised.

### Highlights

- **New Vulkan renderer**, made for this game: the 3D scene at the resolution of your screen, 16:10, 21:9 and 32:9.
- **Graphics effects**: water with reflections, soft shadows, sun shafts, fog and more, all optional and off at first.
- **Reworked mode**, with its own save: garage, upgrades, paints, statistics, photo mode and Insane difficulty. The Original stays as it was.
- **Boats made by players**, installed from inside the game, with skins, parts and turbo of their own.
- **Optional HD textures**, installed by the launcher.
- **ROG Ally at 1080p and 20 W: 113.6 FPS on average** over the 11 tracks with effects off, with a limit of 120.
- **13 languages** in the text of the game, chosen by your system, and a new launcher that works with just the controller.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/garage.jpg" width="49%" alt="Garage">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/upgrades.jpg" width="49%" alt="Upgrades">
</p>
<p align="center"><sub>Garage · Upgrades</sub></p>

### Boats and mods

Players model boats in Blender and publish them on the mods site, with up to 8 skins each. They show up in the game and in the launcher right away, for you to download, race and give 1 to 5 stars. The site has a guide and a kit to make a boat with the help of an AI.

**Mods site: [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)**

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-home.jpg" width="49%" alt="Launcher">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-mods.jpg" width="49%" alt="Mods">
</p>
<p align="center"><sub>Launcher · Mods</sub></p>

### Languages

13 languages, in the text of the whole game: the game starts in the language of your system and changes at once in the options, even during a race. Russian, Polish, Turkish and Simplified Chinese are new. Voices stay in the languages the game already had.

### Install

1. **Windows:** Extract the ZIP to a folder of its own and open `Launcher-Config.exe`.<br>**Linux:** Allow the AppImage to run (`chmod +x HydroThunderPORT*.AppImage`) and open it.
2. Choose your game, the update 0.0.2.1 and the DLC. The launcher prepares a copy and does not change the originals.
3. Pick Original or Reworked and press Play. Settings can create a Steam shortcut.

Coming from an older version? Extract the new one to another folder. The launcher remembers where the game and the saves are.

### Requirements

| | |
| --- | --- |
| **System** | Windows 10/11 64-bit, or Linux with glibc 2.38 or newer |
| **Minimum: 720p, 60 FPS, effects off (estimate)** | Processor with 4 cores and 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB of RAM. Vulkan 1.3 graphics card with 2 GB (GeForce GTX 1050, Radeon RX 560) or an integrated Radeon 660M. |
| **Recommended: 4K, 120 FPS, Cinematic effects (estimate)** | Processor with 8 cores (Ryzen 7 5700X, Core i7-12700). 16 GB of RAM. Graphics card with 12 GB or more, of the level of a GeForce RTX 5070 Ti or Radeon RX 9070 XT. |
| **Disk** | 2 GB, and 4.5 GB more for the optional HD textures |
| **Where the estimates come from** | Measured on two machines. ROG Ally Z1 Extreme (CachyOS): 119.5 FPS at 720p with 20 W, 2.3 GB of memory in use, and up to 4.6 GB with Cinematic at 1080p. PC with a Ryzen 7 5700X, 32 GB and a GeForce RTX 5060 Ti (Windows): at 4K the card takes about 8 ms per frame with effects off, enough for 125 FPS, and 8 to 13 ms with Cinematic, enough for 75 to 125 FPS. The other models named here were not tested. |
| **Input** | Controller or keyboard, up to 4 local players |

### Measured results

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.svg">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.light.svg" alt="Area 51, ROG Ally">
</picture>

Real races on a ROG Ally Z1 Extreme with CachyOS, limit of 120 FPS, with draw distance at the maximum, HD textures, SMAA and 16x filtering. Average of the 11 tracks at 1080p: 113.6 FPS at 20 W with effects off (December 29, 2026; from 102.9 to 119.9) and 87.8 FPS at 25 W with the Cinematic preset, the heaviest one (December 31, 2026; from 79.0 to 109.3). The chart is of Area 51, one of the heavy tracks: the bars with effects off are of December 28. The 1.3.0 FINAL BUILD had no average written down: its bar is the lowest FPS reported at the time on this track, where 1.2 went down to 55.

Both packages are PGO builds: the game code is compiled with a profile recorded in real races, so it runs faster.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/area51.jpg" width="49%" alt="Area 51">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/paris.jpg" width="49%" alt="Seine">
</p>
<p align="center"><sub>Area 51 · Seine</sub></p>

### What changed since the FINAL BUILD

<details>
<summary><b>Renderer</b></summary>

- New Vulkan renderer that reads the drawing calls of the game itself, in place of the emulated Xbox 360 graphics chip.
- The 3D scene is drawn at the resolution of your screen, or above it. MSAA 2x/4x, SMAA and FXAA.
- AMD FSR 3.1 on both systems, NVIDIA DLSS (RTX cards) and Intel XeSS on Windows. Frame generation with AMD FSR 3.1 or NVIDIA DLSS (Windows, RTX 40+): the game runs at half the refresh rate of your screen and the other half is generated (experimental).
- 16:10, 21:9 and 32:9 pictures show more of the track to the sides or above, with nothing stretched.
- What is hidden behind walls is not drawn, and equal draws in a row are joined. Draw distance has three levels.
- Optional HD textures (511), downloaded and removed in the launcher. They are ready before the race starts and leave memory when the track changes.

</details>

<details>
<summary><b>Graphics effects</b></summary>

- Soft shadows, ambient occlusion, new water with reflections, caustics, fog, sun shafts, Bloom, tone, exposure and motion blur.
- All start off, and then the picture is the original one. There are six presets, a choice per track, and the cost of each effect on screen.
- They work in both modes, and can be changed during the race.

</details>

<details>
<summary><b>Reworked mode</b></summary>

- A save of its own. The Original mode and its save stay as they were.
- Credits are spent on tracks, boats, championships and upgrades, with new prizes and prices.
- Garage: five upgrades per boat, colours, stickers, letters, flags, a name for the boat and statistics. Every save starts with 5 free upgrade points.
- Each achievement pays credits, and the hardest also pay upgrade points. You can turn this off.
- Insane difficulty: the rivals of Expert, and your boat blows up when it touches a wall.
- Photo mode with a free camera and pictures up to 8K.

</details>

<details>
<summary><b>In both modes</b></summary>

- Any boat at any difficulty. The level changes the rivals, not your boat.
- Boats made by players: find them by category or rating, see them in 3D and install them without leaving the game, with just the controller. The launcher does it too.
- One boat can bring up to 8 skins, each with its own parts, turbo and rarity (common, epic or legendary).
- Options inside the game: most of the graphics change at once, even in the middle of a race. The button icons follow your controller (Xbox, PlayStation, Nintendo) or keyboard.
- 13 languages, in the text of the whole game: the game starts in the language of your system and changes at once in the options, even during a race. Russian, Polish, Turkish and Simplified Chinese are new. Voices stay in the languages the game already had.
- Achievements are kept on your computer and shown in the game and in the launcher. The one that asked for online wins now counts split screen wins.
- Split screen for 2 to 4 players on one computer, in both modes.

</details>

<details>
<summary><b>Launcher</b></summary>

- New look, usable with just the controller. The first installation is guided.
- Automatic save backups with restore, save editor and paints shared as ZIP files.
- Performance analyzer: measures your races and makes a page with charts, drops and their likely cause. It starts off.
- On Linux the game closes cleanly when Steam ends it. The Lossless Scaling integration was removed.

</details>

<details>
<summary><b>Fixed</b></summary>

- Wind trails beside a falling boat no longer start with a dry cut: they fade in.
- A can of boost that went past the camera was cut open and left a blue line on the screen for a moment. It is gone.
- The alien ship of Area 51 finishes its landing instead of jumping to the end of it.
- HD textures no longer show up late near the end of a race or on small signs.
- Water no longer covers part of the deck, and what it mirrors grows and fades instead of popping in.
- Shadows stay still while the camera moves.
- Textures are not lost after the first race with 4 players, and long sessions of 11 tracks in a row keep the memory in place.
- With effects on, the first race of a track has all of its scenery from the start.
- Installing and playing work in folders with Russian, Chinese or accented names.

</details>

<p align="center"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/superwide.jpg" width="99%" alt="32:9 picture"></p>
<p align="center"><sub>32:9 picture</sub></p>

### Known limitations

- Frame generation is experimental: it was not confirmed yet on a handheld, and foam can look softer in the frames it makes.
- FSR 3.1 and XeSS can leave trails in the foam. NVIDIA DLSS needs Windows and an RTX card (RTX 40 or newer for frame generation).
- 21:9 and 32:9 were tested in windows of that shape, not yet on a real ultrawide screen.
- With effects on, the first opening of each track takes a few seconds more.
- There is no Xbox LIVE. In Original, Multiplayer also races over the local network, or over a VPN such as Radmin VPN, where a match can also be joined by its host's address. A lobby can have a code: it keeps out players who were not invited, but it is no strong password, as nothing is encrypted. Everyone needs the same version and, if the host has the DLC, the DLC too, and the firewall of each computer has to let UDP ports 36000 to 36016 through (Windows asks at the first match). We do not recommend opening ports on the router. Reworked has split screen only.

### Building from source

Everything written for this project builds from the repository, without any file of the game: launcher, importer, renderer and runtime, for Windows and Linux. [GitHub Actions](https://github.com/monscriser/HydroThunderPORT/blob/main/.github/workflows/build.yml) does it on every change. The recompiled code of the game is not here: you make it from your own copy. Follow [docs/BUILDING.md](https://github.com/monscriser/HydroThunderPORT/blob/main/docs/BUILDING.md).

### Credits

Thank you to every person and project below. The licenses are in [`licenses/`](https://github.com/monscriser/HydroThunderPORT/tree/main/licenses).

<details>
<summary><b>See all credits</b></summary>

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
- [undecuple](https://github.com/undecuple): the frame rate limit that was not saved
- [Reports](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, avidichard, KChito-HDMI and game713
- [Boats](https://hydrothunderport.pages.dev/): everyone who makes, rates and races them

</details>

Unofficial community project, not affiliated with Microsoft, Xbox or Vector Unit. Names and artwork of the game belong to their owners. No game files are distributed.

</details>

<details>
<summary><h3>Português (Brasil)</h3></summary>

Hydro Thunder Hurricane rodando como código nativo no Windows e no Linux, com um renderizador Vulkan feito para ele. Jogue o original como sempre foi ou o novo modo Reworked, com garagem, melhorias e barcos feitos por jogadores.

O jogo não vem junto. Você precisa da sua própria cópia, da atualização 0.0.2.1 e, se tiver, da DLC.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-off.jpg" width="49%" alt="Efeitos desligados">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-on.jpg" width="49%" alt="Efeitos ligados">
</p>
<p align="center"><sub>Efeitos desligados · Efeitos ligados</sub></p>

### Novo na 2.1.0

- **Corrida em rede local** no Original: em Multijogador, procure, crie ou entre numa partida pelo endereço, também por VPN, com código de sala se quiser. Testada com dois jogos, Windows com Windows e Windows com Linux, num computador só; VPN, mais de dois jogadores e dois aparelhos separados ainda não foram testados. Trabalho de Xarishark.
- **As cinco skins da Xbox LIVE abrem offline**: Cutthroat, Razorback, Rad Hazard, Whiplash e Psyclone pedem Ouro sozinho ou em tela dividida, na mesma pista e com o mesmo barco. Se você já tinha esse Ouro, vença a corrida mais uma vez. Cutthroat e Razorback foram testadas no jogo; as outras três usam o mesmo caminho.
- **Linux com Wayland**: proteção contra a imagem que congelava em tela cheia. Foi testada numa simulação; ainda falta a confirmação de quem tinha o problema.
- **RecompLauncher**: as texturas HD podem ser baixadas na instalação, e mods, texturas e cópias dos saves ficam na pasta que ele usa. Se você pôs mods em `data\MODS` ou ao lado da ISO, mova os arquivos à mão para `recompdata\library\MODS`. Trabalho de Xarishark.

### Jogo online

Esta versão não tem partidas online pela internet, só rede local e VPN. O online foi estudado a sério e dá para fazer, mas precisa de um servidor sempre ligado, o que traz custos mensais que crescem com o número de jogadores. Não posso assumir esse custo agora, então o online fica para depois, sem data prometida.

### Destaques

- **Renderizador Vulkan novo**, feito para este jogo: a cena 3D na resolução da sua tela, em 16:10, 21:9 e 32:9.
- **Efeitos gráficos**: água com reflexos, sombras suaves, raios de sol, névoa e mais, todos opcionais e desligados de início.
- **Modo Reworked**, com save próprio: garagem, melhorias, pinturas, estatísticas, modo fotografia e dificuldade Insana. O Original continua como era.
- **Barcos feitos por jogadores**, instalados de dentro do jogo, com skins, peças e turbo próprios.
- **Texturas HD opcionais**, instaladas pelo launcher.
- **ROG Ally em 1080p e 20 W: 113,6 FPS de média** nas 11 pistas, com os efeitos desligados e limite de 120.
- **13 idiomas** no texto do jogo, escolhidos pelo seu sistema, e um launcher novo que funciona só com o controle.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/garage.jpg" width="49%" alt="Garagem">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/upgrades.jpg" width="49%" alt="Melhorias">
</p>
<p align="center"><sub>Garagem · Melhorias</sub></p>

### Barcos e mods

Jogadores modelam barcos no Blender e publicam no site de mods, com até 8 skins cada. Eles aparecem na hora no jogo e no launcher, para você baixar, correr e dar de 1 a 5 estrelas. O site tem um guia e um kit para criar um barco com a ajuda de uma IA.

**Site de mods: [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)**

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-home.jpg" width="49%" alt="Launcher">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-mods.jpg" width="49%" alt="Mods">
</p>
<p align="center"><sub>Launcher · Mods</sub></p>

### Idiomas

13 idiomas, no texto do jogo inteiro: ele abre no idioma do seu sistema e troca na hora pelas opções, até durante a corrida. Russo, polonês, turco e chinês simplificado são novos. As vozes continuam nos idiomas que o jogo já tinha.

### Instalar

1. **Windows:** Extraia o ZIP numa pasta só dele e abra o `Launcher-Config.exe`.<br>**Linux:** Permita que o AppImage rode (`chmod +x HydroThunderPORT*.AppImage`) e abra.
2. Escolha o seu jogo, a atualização 0.0.2.1 e a DLC. O launcher prepara uma cópia e não muda os originais.
3. Escolha Original ou Reworked e aperte Jogar. Em Configurações dá para criar o atalho da Steam.

Vindo de uma versão antiga? Extraia a nova em outra pasta. O launcher lembra onde estão o jogo e os saves.

### Requisitos

| | |
| --- | --- |
| **Sistema** | Windows 10/11 de 64 bits, ou Linux com glibc 2.38 ou mais nova |
| **Mínimo: 720p, 60 FPS, efeitos desligados (estimativa)** | Processador de 4 núcleos e 8 threads (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Placa de vídeo com Vulkan 1.3 e 2 GB (GeForce GTX 1050, Radeon RX 560) ou Radeon 660M integrada. |
| **Recomendado: 4K, 120 FPS, efeitos no Cinemático (estimativa)** | Processador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Placa de vídeo com 12 GB ou mais, do nível de uma GeForce RTX 5070 Ti ou Radeon RX 9070 XT. |
| **Disco** | 2 GB, e mais 4,5 GB para as texturas HD opcionais |
| **De onde vêm as estimativas** | Medidas em duas máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS em 720p com 20 W, com 2,3 GB de memória em uso, e até 4,6 GB no Cinemático em 1080p. PC com Ryzen 7 5700X, 32 GB e GeForce RTX 5060 Ti (Windows): em 4K a placa leva cerca de 8 ms por quadro sem efeitos, o bastante para 125 FPS, e de 8 a 13 ms no Cinemático, o bastante para 75 a 125 FPS. Os outros modelos citados aqui não foram testados. |
| **Controles** | Controle ou teclado, até 4 jogadores locais |

### Resultados medidos

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.pt-BR.svg">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.pt-BR.light.svg" alt="Área 51, ROG Ally">
</picture>

Corridas reais num ROG Ally Z1 Extreme com CachyOS, limite de 120 FPS, com a distância de visão no máximo, texturas HD, SMAA e filtro 16x. Média das 11 pistas em 1080p: 113,6 FPS a 20 W com os efeitos desligados (29/12/2026; de 102,9 a 119,9) e 87,8 FPS a 25 W com o perfil Cinemático, o mais pesado (31/12/2026; de 79,0 a 109,3). O gráfico é da Área 51, uma das pistas pesadas: as barras sem efeitos são de 28/12. A 1.3.0 FINAL BUILD não teve média anotada: a barra é o menor FPS relatado na época nesta pista, onde a 1.2 caía a 55.

Os dois pacotes são PGO: o código do jogo é compilado com um perfil gravado em corridas reais, e por isso roda mais rápido.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/area51.jpg" width="49%" alt="Área 51">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/paris.jpg" width="49%" alt="Rio Sena">
</p>
<p align="center"><sub>Área 51 · Rio Sena</sub></p>

### O que mudou desde a FINAL BUILD

<details>
<summary><b>Renderizador</b></summary>

- Renderizador Vulkan novo, que lê os comandos de desenho do próprio jogo no lugar do chip gráfico emulado do Xbox 360.
- A cena 3D é desenhada na resolução da sua tela, ou acima dela. MSAA 2x/4x, SMAA e FXAA.
- AMD FSR 3.1 nos dois sistemas, NVIDIA DLSS (placas RTX) e Intel XeSS no Windows. Geração de quadros com AMD FSR 3.1 ou NVIDIA DLSS (Windows, RTX 40+): o jogo roda na metade dos Hz da sua tela e a outra metade é gerada (experimental).
- Imagens em 16:10, 21:9 e 32:9 mostram mais da pista dos lados ou em cima, sem esticar nada.
- O que está escondido atrás das paredes não é desenhado, e desenhos iguais seguidos são juntados. A distância de visão tem três níveis.
- Texturas HD opcionais (511), baixadas e removidas pelo launcher. Ficam prontas antes da largada e saem da memória quando a pista muda.

</details>

<details>
<summary><b>Efeitos gráficos</b></summary>

- Sombras suaves, oclusão de ambiente, água nova com reflexos, cáusticas, névoa, raios de sol, Bloom, tons, exposição e desfoque de movimento.
- Todos vêm desligados, e então a imagem é a original. Há seis perfis prontos, escolha por pista e o custo de cada efeito na tela.
- Valem nos dois modos e podem ser trocados durante a corrida.

</details>

<details>
<summary><b>Modo Reworked</b></summary>

- Save próprio. O modo Original e o save dele continuam como estavam.
- Os créditos são gastos em pistas, barcos, campeonatos e melhorias, com prêmios e preços refeitos.
- Garagem: cinco melhorias por barco, cores, adesivos, letras, bandeiras, nome do barco e estatísticas. Todo save começa com 5 pontos grátis de melhoria.
- Cada conquista paga créditos, e as mais difíceis também dão pontos de melhoria. Dá para desligar.
- Dificuldade Insana: os rivais do Especialista, e o seu barco explode ao tocar nas paredes.
- Modo fotografia com câmera livre e fotos de até 8K.

</details>

<details>
<summary><b>Nos dois modos</b></summary>

- Qualquer barco em qualquer dificuldade. O nível muda os rivais, não o seu barco.
- Barcos feitos por jogadores: ache por categoria ou nota, veja em 3D e instale sem sair do jogo, só com o controle. O launcher também faz isso.
- Um barco pode trazer até 8 skins, cada uma com peças, turbo e raridade próprios (comum, épica ou lendária).
- Opções dentro do jogo: quase todos os gráficos mudam na hora, até no meio da corrida. Os ícones dos botões seguem o seu controle (Xbox, PlayStation, Nintendo) ou o teclado.
- 13 idiomas, no texto do jogo inteiro: ele abre no idioma do seu sistema e troca na hora pelas opções, até durante a corrida. Russo, polonês, turco e chinês simplificado são novos. As vozes continuam nos idiomas que o jogo já tinha.
- As conquistas ficam no seu computador e aparecem no jogo e no launcher. A que pedia vitórias online agora vale com vitórias em tela dividida.
- Tela dividida para 2 a 4 jogadores no mesmo computador, nos dois modos.

</details>

<details>
<summary><b>Launcher</b></summary>

- Visual novo, que funciona só com o controle. A primeira instalação é guiada.
- Cópias automáticas do save com restauração, editor de save e pinturas em ZIP para compartilhar.
- Analisador de desempenho: mede as suas corridas e gera uma página com gráficos, quedas e a causa provável. Vem desligado.
- No Linux, o jogo fecha direito quando a Steam o encerra. A integração com o Lossless Scaling saiu.

</details>

<details>
<summary><b>Corrigido</b></summary>

- As fitas de vento ao lado do barco em queda não começam mais com um corte seco: surgem aos poucos.
- A lata de boost que passava rente à câmera era fatiada e deixava uma listra azul na tela por um instante. Sumiu.
- A nave da Área 51 termina a descida em vez de pular para o fim dela.
- As texturas HD não aparecem mais atrasadas no fim da corrida nem nas placas pequenas.
- A água não cobre mais parte do convés, e os reflexos surgem e somem aos poucos em vez de aparecer de repente.
- As sombras ficam paradas quando a câmera anda.
- As texturas não se perdem mais depois da primeira corrida com 4 jogadores, e sessões longas, de 11 pistas seguidas, mantêm a memória no lugar.
- Com os efeitos ligados, a primeira corrida de uma pista já tem todo o cenário desde o começo.
- Instalar e jogar funciona em pastas com nomes em russo, chinês ou com acentos.

</details>

<p align="center"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/superwide.jpg" width="99%" alt="Imagem em 32:9"></p>
<p align="center"><sub>Imagem em 32:9</sub></p>

### Limitações conhecidas

- A geração de quadros é experimental: ainda não foi confirmada num portátil, e a espuma pode ficar mais suave nos quadros criados.
- O FSR 3.1 e o XeSS podem deixar rastros na espuma. O NVIDIA DLSS precisa de Windows e placa RTX (RTX 40 ou mais nova para geração de quadros).
- 21:9 e 32:9 foram testados em janelas desse formato, ainda não numa tela ultrawide de verdade.
- Com os efeitos ligados, a primeira abertura de cada pista demora alguns segundos a mais.
- Não há Xbox LIVE. No Original, o Multijogador também corre pela rede local, ou por uma VPN como a Radmin VPN, onde também dá para entrar pelo endereço de quem criou a partida. Uma sala pode ter um código: ele deixa de fora quem não foi convidado, mas não é uma senha forte, pois nada é criptografado. Todos precisam da mesma versão e, se quem criou a partida tem a DLC, da DLC também, e o firewall de cada computador tem de liberar as portas UDP 36000 a 36016 (o Windows pergunta na primeira partida). Não recomendamos abrir portas no roteador. O Reworked tem só a tela dividida.

### Compilar

Tudo o que foi escrito para este projeto compila a partir do repositório, sem nenhum arquivo do jogo: launcher, importador, renderizador e runtime, para Windows e Linux. O [GitHub Actions](https://github.com/monscriser/HydroThunderPORT/blob/main/.github/workflows/build.yml) faz isso a cada mudança. O código recompilado do jogo não está aqui: você o gera da sua própria cópia. Siga o [docs/BUILDING.md](https://github.com/monscriser/HydroThunderPORT/blob/main/docs/BUILDING.md) (em inglês).

### Créditos

Obrigado a cada pessoa e projeto abaixo. As licenças estão em [`licenses/`](https://github.com/monscriser/HydroThunderPORT/tree/main/licenses).

<details>
<summary><b>Ver todos os créditos</b></summary>

**O jogo**

- [Vector Unit](https://www.vectorunit.com/): fez o Hydro Thunder Hurricane; a Microsoft Game Studios publicou
- Midway: fez o primeiro Hydro Thunder

**Base do projeto**

- [htrecomp](https://github.com/visibou/htrecomp), de visibou: o começo deste port e as anotações do formato do save
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), de Tom Clay e colaboradores: transforma o código do Xbox 360 em código nativo
- [Xenia](https://github.com/xenia-project/xenia), de Ben Vanik e colaboradores: o emulador de onde vem o ReXGlue
- [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), de Gustavo Garcia (ElGuslml): a base do renderizador novo
- [DiligentCore](https://github.com/DiligentGraphics/DiligentCore), da Diligent Graphics: a camada Vulkan do renderizador
- [XexTool-RE](https://github.com/mrtitanic777/XexTool-RE), de Logan Greer e colaboradores: lê a sua cópia do jogo

**Ideias e referências**

- [Xenia Canary](https://github.com/xenia-canary/xenia-canary): formas de gastar menos processador nos desenhos
- [Xenia Edge](https://github.com/has207/xenia-edge), de has207: envio mais rápido de texturas e constantes
- [peerloomllc/xenia-canary](https://github.com/peerloomllc/xenia-canary): buffers de constantes dinâmicos
- [King Kong Recompiled](https://github.com/TekRantGaming/king-kong-recompiled), de TekRantGaming e colaboradores: como achar a câmera da cena (código adaptado)
- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp): a ideia de renderizador nativo que o NativeXRenderer segue
- [Hell's Gate](https://github.com/florinp93/hells-gate-recomp), de florinp93: essa ideia no ReXGlue com o DiligentCore
- [PiratesAtWorldsEndRecomp](https://github.com/ElGuslml/PiratesAtWorldsEndRecomp) e [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: o NativeXRenderer em outros jogos
- [UFC3ReX](https://github.com/360recomper/UFC3ReX) e [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): projetos estudados no planejamento
- [UFC3MONS](https://github.com/monscriser/UFC3MONS): projeto irmão: launcher e desempenho
- [Lossless Scaling](https://store.steampowered.com/app/993090/): [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, e o [plugin do Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): geração de quadros nas versões anteriores

**Imagem**

- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK): FSR 3.1 e geração de quadros, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) e [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)
- [NVIDIA DLSS](https://github.com/NVIDIA/DLSS) e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)
- [Intel XeSS](https://github.com/intel/xess): ampliação de imagem no Windows
- [SMAA](https://github.com/iryoku/smaa), de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro e Diego Gutierrez
- [hdtext](https://github.com/hdtext/hdtexthydrothunder): as texturas HD opcionais

**Bibliotecas e ferramentas**

- [Dear ImGui](https://github.com/ocornut/imgui), de Omar Cornut: o launcher e os painéis
- [SDL](https://github.com/libsdl-org/SDL) e [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): controles
- [FFmpeg](https://ffmpeg.org/): som do jogo
- [LLVM](https://llvm.org/) e [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: o compilador
- [Khronos](https://github.com/KhronosGroup): Vulkan Headers e Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers e glslang
- [volk](https://github.com/zeux/volk), Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap e aes_128
- [three.js](https://github.com/mrdoob/three.js) e [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): o site de mods
- [RecompLauncher](https://github.com/elripalda/RecompLauncher), de elripalda: o formato da integração

**Artes e letras**

- [SteamGridDB](https://www.steamgriddb.com/game/34946): artes para a Steam de CriticalComposer, JayTYo, mickeya42 e Monscriser
- [Barlow](https://github.com/jpt/barlow), Anybody, Roboto, Karla e Noto Sans SC: as fontes

**Comunidade**

- [Xarishark](https://github.com/Xarishark): o suporte ao RecompLauncher e a corrida em rede local
- [undecuple](https://github.com/undecuple): o limite de FPS que não ficava salvo
- [Relatos](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, avidichard, KChito-HDMI e game713
- [Barcos](https://hydrothunderport.pages.dev/): todos que criam, dão nota e correm com eles

</details>

Projeto não oficial da comunidade, sem ligação com Microsoft, Xbox ou Vector Unit. Nomes e artes do jogo são dos seus donos. Nenhum arquivo do jogo é distribuído.

</details>

<details>
<summary><h3>Español</h3></summary>

Hydro Thunder Hurricane como código nativo en Windows y Linux, con un renderizador Vulkan hecho para él. Juega el original como siempre fue o el nuevo modo Reworked, con garaje, mejoras y lanchas hechas por jugadores.

El juego no está incluido. Necesitas tu propia copia, su actualización 0.0.2.1 y, si lo tienes, el DLC.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-off.jpg" width="49%" alt="Efectos apagados">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/race-on.jpg" width="49%" alt="Efectos activados">
</p>
<p align="center"><sub>Efectos apagados · Efectos activados</sub></p>

### Nuevo en la 2.1.0

- **Carreras en red local** en el Original: en Multijugador, busca una partida, créala o entra por dirección, también por VPN, con código de sala si quieres. Probadas con dos juegos, Windows con Windows y Windows con Linux, en un solo ordenador; una VPN, más de dos jugadores y dos equipos separados aún no se han probado. Trabajo de Xarishark.
- **Las cinco skins de Xbox LIVE se abren sin conexión**: Cutthroat, Razorback, Rad Hazard, Whiplash y Psyclone piden Oro en solitario o en pantalla dividida, en la misma pista y con la misma lancha. Si ya tenías ese Oro, gana la carrera una vez más. Cutthroat y Razorback se probaron en el juego; las otras tres usan el mismo camino.
- **Linux con Wayland**: protección contra la imagen que se congelaba en pantalla completa. Se probó en una simulación; aún falta la confirmación de quienes tenían el problema.
- **RecompLauncher**: las texturas HD se pueden descargar en la instalación, y los mods, texturas y copias de las partidas quedan en la carpeta que usa. Si pusiste mods en `data\MODS` o junto a tu ISO, mueve los archivos a mano a `recompdata\library\MODS`. Trabajo de Xarishark.

### Juego en línea

Esta versión no tiene partidas en línea por internet, solo red local y VPN. El juego en línea se estudió en serio y se puede hacer, pero necesita un servidor siempre encendido, lo que trae costes mensuales que crecen con el número de jugadores. No puedo asumir ese coste ahora, así que queda para más adelante, sin fecha prometida.

### Lo más destacado

- **Renderizador Vulkan nuevo**, hecho para este juego: la escena 3D a la resolución de tu pantalla, en 16:10, 21:9 y 32:9.
- **Efectos gráficos**: agua con reflejos, sombras suaves, rayos de sol, niebla y más, todos opcionales y apagados al inicio.
- **Modo Reworked**, con partida propia: garaje, mejoras, pinturas, estadísticas, modo fotografía y dificultad Demencial. El Original sigue como era.
- **Lanchas hechas por jugadores**, instaladas desde el juego, con skins, piezas y turbo propios.
- **Texturas HD opcionales**, instaladas por el launcher.
- **ROG Ally a 1080p y 20 W: 113,6 FPS de media** en las 11 pistas, con los efectos apagados y límite de 120.
- **13 idiomas** en el texto del juego, elegidos por tu sistema, y un launcher nuevo que funciona solo con el mando.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/garage.jpg" width="49%" alt="Garaje">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/upgrades.jpg" width="49%" alt="Mejoras">
</p>
<p align="center"><sub>Garaje · Mejoras</sub></p>

### Lanchas y mods

Los jugadores modelan lanchas en Blender y las publican en el sitio de mods, con hasta 8 skins cada una. Aparecen al momento en el juego y en el launcher, para descargarlas, correr y dar de 1 a 5 estrellas. El sitio tiene una guía y un kit para crear una lancha con la ayuda de una IA.

**Sitio de mods: [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)**

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-home.jpg" width="49%" alt="Launcher">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/launcher-mods.jpg" width="49%" alt="Mods">
</p>
<p align="center"><sub>Launcher · Mods</sub></p>

### Idiomas

13 idiomas, en el texto de todo el juego: empieza en el idioma de tu sistema y cambia al momento en las opciones, incluso en plena carrera. Ruso, polaco, turco y chino simplificado son nuevos. Las voces siguen en los idiomas que el juego ya tenía.

### Instalar

1. **Windows:** Extrae el ZIP en una carpeta propia y abre `Launcher-Config.exe`.<br>**Linux:** Permite que la AppImage se ejecute (`chmod +x HydroThunderPORT*.AppImage`) y ábrela.
2. Elige tu juego, la actualización 0.0.2.1 y el DLC. El launcher prepara una copia y no cambia los originales.
3. Elige Original o Reworked y pulsa Jugar. En Ajustes puedes crear el acceso directo de Steam.

¿Vienes de una versión anterior? Extrae la nueva en otra carpeta. El launcher recuerda dónde están el juego y las partidas.

### Requisitos

| | |
| --- | --- |
| **Sistema** | Windows 10/11 de 64 bits, o Linux con glibc 2.38 o posterior |
| **Mínimo: 720p, 60 FPS, efectos apagados (estimación)** | Procesador de 4 núcleos y 8 hilos (Ryzen 3 3100, Core i3-10100). 8 GB de RAM. Tarjeta gráfica con Vulkan 1.3 y 2 GB (GeForce GTX 1050, Radeon RX 560) o Radeon 660M integrada. |
| **Recomendado: 4K, 120 FPS, efectos en Cinemático (estimación)** | Procesador de 8 núcleos (Ryzen 7 5700X, Core i7-12700). 16 GB de RAM. Tarjeta gráfica con 12 GB o más, del nivel de una GeForce RTX 5070 Ti o Radeon RX 9070 XT. |
| **Disco** | 2 GB, y 4,5 GB más para las texturas HD opcionales |
| **De dónde salen las estimaciones** | Medidas en dos máquinas. ROG Ally Z1 Extreme (CachyOS): 119,5 FPS a 720p con 20 W, con 2,3 GB de memoria en uso, y hasta 4,6 GB con Cinemático a 1080p. PC con Ryzen 7 5700X, 32 GB y GeForce RTX 5060 Ti (Windows): a 4K la tarjeta tarda unos 8 ms por fotograma sin efectos, suficiente para 125 FPS, y de 8 a 13 ms con Cinemático, suficiente para 75 a 125 FPS. Los otros modelos citados aquí no se probaron. |
| **Controles** | Mando o teclado, hasta 4 jugadores locales |

### Resultados medidos

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.es.svg">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/ally.es.light.svg" alt="Área 51, ROG Ally">
</picture>

Carreras reales en una ROG Ally Z1 Extreme con CachyOS, límite de 120 FPS, con la distancia de visión al máximo, texturas HD, SMAA y filtro 16x. Media de las 11 pistas a 1080p: 113,6 FPS a 20 W con los efectos apagados (29/12/2026; de 102,9 a 119,9) y 87,8 FPS a 25 W con el perfil Cinemático, el más pesado (31/12/2026; de 79,0 a 109,3). El gráfico es del Área 51, una de las pistas pesadas: las barras sin efectos son del 28/12. De la 1.3.0 FINAL BUILD no se anotó una media: la barra es el FPS más bajo informado entonces en esta pista, donde la 1.2 bajaba a 55.

Los dos paquetes son PGO: el código del juego se compila con un perfil grabado en carreras reales, y por eso va más rápido.

<p align="center">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/area51.jpg" width="49%" alt="Área 51">
  <img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/paris.jpg" width="49%" alt="Sena">
</p>
<p align="center"><sub>Área 51 · Sena</sub></p>

### Qué cambió desde la FINAL BUILD

<details>
<summary><b>Renderizador</b></summary>

- Renderizador Vulkan nuevo, que lee las órdenes de dibujo del propio juego en lugar del chip gráfico emulado de Xbox 360.
- La escena 3D se dibuja a la resolución de tu pantalla, o por encima. MSAA 2x/4x, SMAA y FXAA.
- AMD FSR 3.1 en los dos sistemas, NVIDIA DLSS (tarjetas RTX) e Intel XeSS en Windows. Generación de fotogramas con AMD FSR 3.1 o NVIDIA DLSS (Windows, RTX 40+): el juego va a la mitad de los Hz de tu pantalla y la otra mitad se genera (experimental).
- Las imágenes en 16:10, 21:9 y 32:9 muestran más pista a los lados o arriba, sin estirar nada.
- Lo que está oculto detrás de las paredes no se dibuja, y los dibujos iguales seguidos se juntan. La distancia de visión tiene tres niveles.
- Texturas HD opcionales (511), que se descargan y se quitan en el launcher. Están listas antes de la salida y dejan la memoria al cambiar de pista.

</details>

<details>
<summary><b>Efectos gráficos</b></summary>

- Sombras suaves, oclusión ambiental, agua nueva con reflejos, cáusticas, niebla, rayos de sol, Bloom, tono, exposición y desenfoque de movimiento.
- Todos vienen apagados, y entonces la imagen es la original. Hay seis perfiles, elección por pista y el coste de cada efecto en pantalla.
- Funcionan en los dos modos y se pueden cambiar durante la carrera.

</details>

<details>
<summary><b>Modo Reworked</b></summary>

- Partida propia. El modo Original y su partida siguen como estaban.
- Los créditos se gastan en pistas, lanchas, campeonatos y mejoras, con premios y precios nuevos.
- Garaje: cinco mejoras por lancha, colores, pegatinas, letras, banderas, nombre de la lancha y estadísticas. Cada partida empieza con 5 puntos de mejora gratis.
- Cada logro paga créditos, y los más difíciles también dan puntos de mejora. Se puede desactivar.
- Dificultad Demencial: los rivales de Experto, y tu lancha explota al tocar las paredes.
- Modo fotografía con cámara libre y fotos de hasta 8K.

</details>

<details>
<summary><b>En los dos modos</b></summary>

- Cualquier lancha en cualquier dificultad. El nivel cambia a los rivales, no tu lancha.
- Lanchas hechas por jugadores: búscalas por categoría o nota, míralas en 3D e instálalas sin salir del juego, solo con el mando. El launcher también lo hace.
- Una lancha puede traer hasta 8 skins, cada una con sus piezas, turbo y rareza (común, épica o legendaria).
- Opciones dentro del juego: casi todos los gráficos cambian al momento, incluso en plena carrera. Los iconos de los botones siguen tu mando (Xbox, PlayStation, Nintendo) o el teclado.
- 13 idiomas, en el texto de todo el juego: empieza en el idioma de tu sistema y cambia al momento en las opciones, incluso en plena carrera. Ruso, polaco, turco y chino simplificado son nuevos. Las voces siguen en los idiomas que el juego ya tenía.
- Los logros se guardan en tu ordenador y se ven en el juego y en el launcher. El que pedía victorias en línea ahora cuenta las de pantalla dividida.
- Pantalla dividida para 2 a 4 jugadores en el mismo ordenador, en los dos modos.

</details>

<details>
<summary><b>Launcher</b></summary>

- Aspecto nuevo, que funciona solo con el mando. La primera instalación es guiada.
- Copias automáticas de la partida con restauración, editor de partida y pinturas en ZIP para compartir.
- Analizador de rendimiento: mide tus carreras y crea una página con gráficos, caídas y su causa probable. Viene apagado.
- En Linux el juego se cierra bien cuando Steam lo termina. Se quitó la integración con Lossless Scaling.

</details>

<details>
<summary><b>Corregido</b></summary>

- Las estelas de viento junto a la lancha en caída ya no empiezan con un corte seco: aparecen poco a poco.
- La lata de turbo que pasaba junto a la cámara quedaba cortada y dejaba una línea azul en la pantalla por un instante. Ya no ocurre.
- La nave del Área 51 termina su descenso en vez de saltar al final.
- Las texturas HD ya no aparecen tarde al final de la carrera ni en los carteles pequeños.
- El agua ya no cubre parte de la cubierta, y los reflejos aparecen y se van poco a poco en vez de saltar.
- Las sombras se quedan quietas cuando la cámara se mueve.
- Las texturas ya no se pierden tras la primera carrera con 4 jugadores, y las sesiones largas, de 11 pistas seguidas, mantienen la memoria en su sitio.
- Con los efectos activados, la primera carrera de una pista ya tiene todo el escenario desde el principio.
- Instalar y jugar funciona en carpetas con nombres en ruso, chino o con acentos.

</details>

<p align="center"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/superwide.jpg" width="99%" alt="Imagen en 32:9"></p>
<p align="center"><sub>Imagen en 32:9</sub></p>

### Limitaciones conocidas

- La generación de fotogramas es experimental: aún no se ha confirmado en una consola portátil, y la espuma puede verse más suave en los fotogramas creados.
- FSR 3.1 y XeSS pueden dejar rastros en la espuma. NVIDIA DLSS necesita Windows y una tarjeta RTX (RTX 40 o posterior para generación de fotogramas).
- 21:9 y 32:9 se probaron en ventanas de esa forma, todavía no en una pantalla ultrawide real.
- Con los efectos activados, la primera apertura de cada pista tarda unos segundos más.
- No hay Xbox LIVE. En Original, Multijugador también corre por la red local, o por una VPN como Radmin VPN, donde también se puede entrar por la dirección de quien creó la partida. Una sala puede tener un código: deja fuera a quien no fue invitado, pero no es una contraseña fuerte, pues nada va cifrado. Todos necesitan la misma versión y, si quien creó la partida tiene el DLC, también el DLC, y el cortafuegos de cada ordenador tiene que dejar pasar los puertos UDP 36000 a 36016 (Windows pregunta en la primera partida). No recomendamos abrir puertos en el router. Reworked solo tiene pantalla dividida.

### Compilar

Todo lo que se escribió para este proyecto se compila desde el repositorio, sin ningún archivo del juego: launcher, importador, renderizador y runtime, para Windows y Linux. [GitHub Actions](https://github.com/monscriser/HydroThunderPORT/blob/main/.github/workflows/build.yml) lo hace con cada cambio. El código recompilado del juego no está aquí: lo generas de tu propia copia. Sigue [docs/BUILDING.md](https://github.com/monscriser/HydroThunderPORT/blob/main/docs/BUILDING.md) (en inglés).

### Créditos

Gracias a cada persona y proyecto de abajo. Las licencias están en [`licenses/`](https://github.com/monscriser/HydroThunderPORT/tree/main/licenses).

<details>
<summary><b>Ver todos los créditos</b></summary>

**El juego**

- [Vector Unit](https://www.vectorunit.com/): hizo Hydro Thunder Hurricane; Microsoft Game Studios lo publicó
- Midway: hizo el primer Hydro Thunder

**Base del proyecto**

- [htrecomp](https://github.com/visibou/htrecomp), de visibou: el comienzo de este port y las notas del formato de la partida
- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), de Tom Clay y colaboradores: convierte el código de Xbox 360 en código nativo
- [Xenia](https://github.com/xenia-project/xenia), de Ben Vanik y colaboradores: el emulador del que viene ReXGlue
- [NativeXRenderer](https://github.com/ElGuslml/NativeXRenderer), de Gustavo Garcia (ElGuslml): la base del renderizador nuevo
- [DiligentCore](https://github.com/DiligentGraphics/DiligentCore), de Diligent Graphics: la capa Vulkan del renderizador
- [XexTool-RE](https://github.com/mrtitanic777/XexTool-RE), de Logan Greer y colaboradores: lee tu copia del juego

**Ideas y referencias**

- [Xenia Canary](https://github.com/xenia-canary/xenia-canary): formas de gastar menos procesador en los dibujos
- [Xenia Edge](https://github.com/has207/xenia-edge), de has207: envío más rápido de texturas y constantes
- [peerloomllc/xenia-canary](https://github.com/peerloomllc/xenia-canary): búferes de constantes dinámicos
- [King Kong Recompiled](https://github.com/TekRantGaming/king-kong-recompiled), de TekRantGaming y colaboradores: cómo encontrar la cámara de la escena (código adaptado)
- [Unleashed Recompiled](https://github.com/hedge-dev/UnleashedRecomp): la idea de renderizador nativo que sigue NativeXRenderer
- [Hell's Gate](https://github.com/florinp93/hells-gate-recomp), de florinp93: esa idea en ReXGlue con DiligentCore
- [PiratesAtWorldsEndRecomp](https://github.com/ElGuslml/PiratesAtWorldsEndRecomp) y [GHWoRRecomp](https://github.com/ElGuslml/GHWoRRecomp), de ElGuslml: NativeXRenderer en otros juegos
- [UFC3ReX](https://github.com/360recomper/UFC3ReX) y [WWE-SVR2010-RECOMP](https://github.com/nefariousjosiah/WWE-SVR2010-RECOMP): proyectos estudiados en la planificación
- [UFC3MONS](https://github.com/monscriser/UFC3MONS): proyecto hermano: launcher y rendimiento
- [Lossless Scaling](https://store.steampowered.com/app/993090/): [lsfg-vk](https://github.com/PancakeTAS/lsfg-vk), de PancakeTAS, y su [plugin de Decky](https://github.com/eugeniosegala/decky-lsfg-vk-experimental): generación de fotogramas en las versiones anteriores

**Imagen**

- [AMD FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK): FSR 3.1 y generación de fotogramas, [FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) y [CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS)
- [NVIDIA DLSS](https://github.com/NVIDIA/DLSS) e [Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling)
- [Intel XeSS](https://github.com/intel/xess): escalado de imagen en Windows
- [SMAA](https://github.com/iryoku/smaa), de Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro y Diego Gutierrez
- [hdtext](https://github.com/hdtext/hdtexthydrothunder): las texturas HD opcionales

**Bibliotecas y herramientas**

- [Dear ImGui](https://github.com/ocornut/imgui), de Omar Cornut: el launcher y los paneles
- [SDL](https://github.com/libsdl-org/SDL) y [SDL_GameControllerDB](https://github.com/mdqinc/SDL_GameControllerDB): mandos
- [FFmpeg](https://ffmpeg.org/): sonido del juego
- [LLVM](https://llvm.org/) y [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), de Martin Storsjö: el compilador
- [Khronos](https://github.com/KhronosGroup): Vulkan Headers y Loader, SPIRV-Cross, SPIRV-Tools, SPIRV-Headers y glslang
- [volk](https://github.com/zeux/volk), Vulkan Memory Allocator, libmspack, fmt, spdlog, toml++, UTF8-CPP, SIMDe, xxHash, o1heap y aes_128
- [three.js](https://github.com/mrdoob/three.js) y [SimpleWebAuthn](https://github.com/MasterKale/SimpleWebAuthn): el sitio de mods
- [RecompLauncher](https://github.com/elripalda/RecompLauncher), de elripalda: el formato de la integración

**Arte y letras**

- [SteamGridDB](https://www.steamgriddb.com/game/34946): arte para Steam de CriticalComposer, JayTYo, mickeya42 y Monscriser
- [Barlow](https://github.com/jpt/barlow), Anybody, Roboto, Karla y Noto Sans SC: las fuentes

**Comunidad**

- [Xarishark](https://github.com/Xarishark): el soporte de RecompLauncher y las carreras en red local
- [undecuple](https://github.com/undecuple): el límite de FPS que no se guardaba
- [Informes](https://github.com/monscriser/HydroThunderPORT/issues?q=is%3Aissue): I-IALIL, CasePB85, suxel33, FaboDiaz, LanderExtremo, ncflagg, socraiorio-max, avidichard, KChito-HDMI y game713
- [Lanchas](https://hydrothunderport.pages.dev/): todos los que las crean, puntúan y corren con ellas

</details>

Proyecto no oficial de la comunidad, sin relación con Microsoft, Xbox ni Vector Unit. Los nombres y el arte del juego son de sus dueños. No se distribuye ningún archivo del juego.

</details>

## Boats and mods · Barcos e mods · Lanchas y mods

### [hydrothunderport.pages.dev](https://hydrothunderport.pages.dev/)

<p align="center">
  <a href="https://hydrothunderport.pages.dev/"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/boats/corsario-13.jpg" width="32%" alt="Corsário 13"></a>
  <a href="https://hydrothunderport.pages.dev/"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/boats/kyuubi-09.jpg" width="32%" alt="Kyuubi 09"></a>
  <a href="https://hydrothunderport.pages.dev/"><img src="https://raw.githubusercontent.com/monscriser/HydroThunderPORT/main/docs/img/2.0/boats/kitsune-99.jpg" width="32%" alt="Kitsune 99"></a>
</p>

- **English:** get boats made by players, or publish yours. They install from inside the game or in the launcher.
- **Português:** baixe barcos feitos por jogadores ou publique o seu. Eles são instalados dentro do jogo ou pelo launcher.
- **Español:** descarga lanchas hechas por jugadores o publica la tuya. Se instalan dentro del juego o en el launcher.

## 13 languages · 13 idiomas

| English | Português (Brasil) | Español | Français |
| --- | --- | --- | --- |
| Italiano | Deutsch | 日本語 | 한국어 |
| 繁體中文 | 简体中文 **(new)** | Русский **(new)** | Polski **(new)** |
| Türkçe **(new)** | | | |

- **English:** text of the whole game. The launcher is in English, Portuguese and Spanish.
- **Português:** texto do jogo inteiro. O launcher está em português, inglês e espanhol.
- **Español:** texto de todo el juego. El launcher está en español, inglés y portugués.

## SHA-256

```text
f33377064d3db098a621be543c421a8980dc142d328c536ab7a5e134a215895c  HydroThunderPORT-2.1.0-windows-x64.zip
fa140a0117734e4967fa2a2325e09db99400257858489caf990ac5132e3c82b5  HydroThunderPORT-2.1.0-linux-x64.AppImage
```
