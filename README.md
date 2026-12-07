# KL2CleanCam

![KL2CleanCam](images/header.jpg)

ASI plugin for **Kane & Lynch 2: Dog Days** (Steam v1.2) that removes the camcorder post-processing, lens flares, light streaks, chromatic aberration, the timecode counter and camera shake, and adds an FOV multiplier.

## Features

- Removes the camcorder post-processing: film grain, compression blocks, motion smear, lens distortion, soft-focus blur and the rolling scanline band
- Removes lens flares, vertical light streaks, rain/blood on the lens and chromatic aberration
- Removes the recording/timecode counter and camera shake
- Adjustable FOV
- Optional data patches: no bullet spread (single-player) and no hit markers
- Every feature can be switched on or off in `KL2CleanCam.ini`

![Features](images/features.jpg)

## Installing (players)

1. Install [KL2Fix](https://github.com/Tervel1337/KL2Fix) first.
2. Download `KL2CleanCam_v1.1_GitHub.zip` from [Releases](https://github.com/HerbalZebra/KL2CleanCam/releases) (not the green Code > Download ZIP button, which is source code only).
3. Extract everything into the game folder, next to `KL2.exe`
   (usually `C:\Program Files (x86)\Steam\steamapps\common\Kane & Lynch 2 - Dog Days`).
4. Start the game. Settings are in `KL2CleanCam.ini`; every feature can be switched off.
5. Optional extras (no bullet spread, no hit markers) are in `KL2CleanCam_Extras`: run the Install `.bat` for the ones you want. Each has an Uninstall `.bat`.

Full instructions are in the `README.txt` inside the zip.

Loaded by the Ultimate ASI Loader that comes with [KL2Fix](https://github.com/Tervel1337/KL2Fix) by Tervel1337.

## What the plugin does

- On load it reads `KL2CleanCam.ini` (GetPrivateProfileIntA / GetPrivateProfileStringA).
- It uses `VirtualProtect` to patch a small number of bytes **inside the game's own kl2.exe in memory**: it swaps the pointers to some built-in pixel shaders for the replacement shaders in this source, stubs the timecode draw function, skips the camera-shake messages and points the FOV calculation at a scaled value.
- Each patch checks the original bytes first and is skipped if they don't match, so it does nothing on other game versions.
- It has **no network code**, creates no processes, and writes no files. It doesn't use the C runtime; the only imports are five kernel32 functions (see `src/kernel32.def`).

The `VirtualProtect` + memory-patching pattern is the same one every ASI game fix uses, and it is why some antivirus heuristics flag it.

## Building

You need clang, lld and llvm-dlltool (no Windows SDK needed). On Linux or WSL (Ubuntu/Debian):

```
sudo apt install clang lld llvm
cd src
sh build.sh
```

The output is `src/KL2CleanCam.asi`. It is byte-for-byte identical to the released file, except for the 4-byte PE link timestamp in the header (offset 0x88).

## Repository layout

- `src/` - plugin source (C with hand-assembled Shader Model 3 pixel shaders) and build script
- `KL2CleanCam.ini` - default settings
- `main.ini` - turns on the game's own hidden switches for removing the censorship and the explosion ringing
- `patcher/` - optional data patcher and its patch lists

## Optional data patcher (`patcher/`)

`KL2Patch.ps1` edits entries inside the game's level zips in place, with the .NET `System.IO.Compression` classes. It checks each region's SHA-256 before writing, makes a `.zip.bak` backup first, and can undo every change. The `.bat` files only run it with the right list (`-ExecutionPolicy Bypass` applies only to that one script). No game files are included in this repository; the lists only describe byte ranges to change. The lists in `patcher/data/` are plain text: `zip|entry|offset|length|sha256|new bytes|description`.

## Credits

Tervel1337 for KL2Fix. Made with AI assistance (Claude).

## Changelog

- **v1.1** - Also removes the timecode counter that pops up at checkpoints and on the death screen.
- **v1.0** - First release.
