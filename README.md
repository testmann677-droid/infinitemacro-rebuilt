# Infinity 1.1 - source rebuild

Clean C++ source rebuild of **Infinity 1.1** (`Infinity.exe`), reconstructed from the original Windows
binary: Ghidra pseudocode, strings, fonts, icon and shaders. The work.ink time key is removed: every
macro is unlocked and the app runs fully offline.

**Download the exe:** [Releases](../../releases/latest) -> `Infinity.exe` (Windows x64). The exe is
compiled on GitHub's machine by `.github/workflows/build.yml` (`windows-latest`, MSVC, Release), not on
the author's PC. Every push to `main` rebuilds it, runs the self-test, renders offscreen screenshots,
uploads the `Infinity-windows-x64` artifact and updates the `v1.1.0` Release.

## What is rebuilt

- All pages and macros: Editing (Drag/Single/Double/Simple edit, Quick reset, Edit assist), Building
  (Instant build, Prefire, Wall Retake), Movement (Click sprint, Zenn Mantle, Crouch Peek, Anti Aim),
  Utility (Weapon Pullout, Quick Fire, Fast Heal, Pickup, Own Combo), Aim (Dynamic sensitivity), Keys,
  Colours, Profiles, Visuals over the game, Settings and the Tutorial.
- Single instance (`Local\MacrosImGui`), window class `InfiniteMacro`, title `Infinity`, version 1.1,
  D3D11 + DirectComposition overlay, Dear ImGui 1.93.2 WIP, Inter Regular/Medium as RCDATA 101/102.
- Original shaders: background (FX 1..14), blur chain, glass A/B panels and shadows, liquid geometry
  blobs (`src/assets/shaders/*.hlsl`). Default keys: menu `Insert`, master `F8`, panic `F12`.
- Config `Macros.json` + `profiles/<Name>.json`; 31 key binds; 14 background effects.

## Build locally (Windows)

Requirements: Windows 10/11 x64, Visual Studio 2022 (Desktop C++), CMake 3.24+, Git, PowerShell. CMake
fetches Dear ImGui (`34e18a4`, 1.93.2 WIP) and nlohmann/json 3.12.0.

```powershell
pwsh tools/fetch-assets.ps1
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
./build/Release/Infinity.exe --selftest
./build/Release/Infinity.exe
```

## Known differences from the original

- **Dynamic sensitivity**: page, keys and mouse scaling while the aim key is held work; the two-minute
  measurement calibration is UI only.
- **Visuals over the game**: all five parts and look settings work; free placement ("arrange") is not.
- **Own Combo**: record + playback work; the exported combo share format is simplified.
- Share codes use the `infinity-profile:` + base64url format of this rebuild.
- **Glass look**: the original glass, blur and blob shaders are used; small anti-aliasing and font
  rasterisation differences remain.

## Credits

Rebuilt from `Infinity.exe` 1.1 by testmann677-droid. Third-party: Dear ImGui (MIT, ocornut),
nlohmann/json (MIT), Inter (SIL OFL 1.1, rsms).
