# Building HydroThunderPORT

Everything written for this project is in this repository and builds from it: the launcher, the importer, the graphics renderer, the changes to the ReXGlue SDK and the code that surrounds the game.

Two things are not here, and never will be: the files of Hydro Thunder Hurricane, and the C++ code made from its program. You make that code from your own copy, on your computer.

| Part | Needs your copy of the game |
| --- | --- |
| Launcher (`ht-launcher`, `ht-game.exe`) and importer (`ht-import`) | No |
| Vulkan Native renderer (`rexgpu-native`), older renderer (`rexgpu-xenos`), runtime (`librexruntime`) | No |
| The game (`hydrothunder`) | Yes |

Both systems are compiled on Ubuntu 24.04: a PC, WSL on Windows, or GitHub Actions. The Windows programs come from the same place, with LLVM-MinGW. Keep about 10 GB free.

## 1. Prepare

```bash
git clone https://github.com/monscriser/HydroThunderPORT.git
cd HydroThunderPORT
sudo apt-get update && sudo apt-get install -y $(cat tools/wsl/packages.txt)
bash tools/wsl/setup_lab.sh
```

`setup_lab.sh` makes the build folder, `~/hth-lab` (choose another with `HTH_LAB`). It gets these, always at the same version, and applies the changes of this project:

| What | Version |
| --- | --- |
| [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) | commit in [`patches/provenance.json`](../patches/provenance.json) |
| [DiligentCore](https://github.com/DiligentGraphics/DiligentCore) | commit `074060cfd1db73064d7a18cf40df86af6531520c` |
| [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw) | 20261006, checked by SHA-256 |

The changes are in [`tools/wsl/native/`](../tools/wsl/native/), [`sdk-extra/`](../sdk-extra/) and [`native/nxr/diligent_patches/`](../native/nxr/diligent_patches/). Git LFS is not needed: the large `.patch` files at the root are only a record of older versions.

## 2. Build without the game

```bash
bash tools/wsl/build_lab.sh both      # or windows, or linux
```

The programs and the renderer are left in `~/hth-lab/windows` and `~/hth-lab/linux`; the runtime and the older renderer in `~/hth-lab/sdk/out/win-amd64` and `linux-amd64`. This is what [GitHub Actions](../.github/workflows/build.yml) does on every change, and it keeps the result of each run for download.

## 3. Build the game from your own copy

You need `default.xex` of the game with the update 0.0.2.1 already applied. The launcher leaves it in the `game_data` folder when it prepares your copy.

```bash
bash tools/wsl/generate.sh "/path/to/game_data"
bash tools/wsl/build_lab.sh both
```

`generate.sh` writes the code in `~/hth-lab/generated`, outside the repository. It belongs to the game: do not publish it, nor attach it to an issue. With it there, `build_lab.sh` also makes `hydrothunder`. The profiles in [`pgo/`](../pgo/) are used without any extra step.

## Optional parts

Without them the build works, and the options they add stay unavailable. They come from their makers, under their own licenses. Name their folders before `build_lab.sh`:

| Variable | What it holds |
| --- | --- |
| `HTH_XESS` | the `inc` folder of the Intel XeSS SDK |
| `HTH_DLSS` | the NVIDIA DLSS files |
| `HTH_FSR` | `amd_fidelityfx_vk.dll` of AMD FidelityFX 1.1.4 |

To keep such paths, write them in `tools/wsl/local.sh`, which Git ignores.

## Packages

[`tools/wsl/build_200.sh`](../tools/wsl/build_200.sh) makes the ZIP and the AppImage of a release: both hold the compiled game, so they are made on a computer that has a copy of it, not by GitHub Actions. Each release lists the SHA-256 of its files.
