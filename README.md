# Native HDR - Real HDR10 Output

A mod for **Kingdom Come: Deliverance** (1.9.8), by mrtaxerman. BETA.

The game renders in HDR inside, then cuts the picture down to SDR at the end. This mod keeps what gets cut off and sends it to the display as real HDR10. It is not Auto HDR, which only guesses from the finished SDR picture.

**Download:** [Releases](../../releases). How it works: [HOW-IT-WORKS.md](HOW-IT-WORKS.md). Changes: [CHANGELOG.md](CHANGELOG.md).

## What you get

- Sun, sky, fire and torches go above white and keep their real colour instead of turning pale. Strong colours can go beyond SDR, up to P3.
- Shadows and mid tones stay as the game shows them. 10-bit output.
- Settings window in the game: **F10**, or both controller sticks pressed. Changes show at once.
- Three looks (Neutral, Balanced, Strong) and sliders for brightness, highlights, colours, glow and peak brightness.
- Set-up for your display with three test pictures, and a slider that dims menus and HUD without touching the scene.
- **F9** switches between the original picture and HDR while you play.
- No game file is changed. No ReShade needed.

## Requirements

- An HDR display.
- Windows with HDR on (the mod's window can switch it on), or Steam Deck OLED / Linux in Steam's Game Mode with HDR on.
- Game version 1.9.8. Tested with the Steam version on Windows and Linux. The installer also finds GOG and Epic copies, which I can't test: please tell me if it works.
- With my [DLSS mod](https://github.com/qahtni/kcd1-dlss): version 1.2.0 or newer, best the newest. Upscaling and frame generation then run in HDR too. Next to an older version this mod stays off. Known issue: with DLSS mod 2.0.5 the game can crash when you change the resolution. Set the resolution before you install both. Fixed in DLSS mod 2.0.6.
- ENB: together with ENB **and** the DLSS mod up to version 2.0.5 the game crashes at the start. Use only two of the three until you have DLSS mod 2.0.6, which fixes it.
- Mac (CrossOver): not supported. With D3DMetal the game stays in SDR, as without this mod. With DXMT the mod turns HDR on, but nobody has judged that picture by eye yet. `Enabled=0` in `KCDHDR.ini` turns the mod off.

## Install

- **Windows:** extract the archive anywhere and double-click `Install-Windows.bat`. If it can't find the game, drag the game folder (the one with `Bin`, `Data` and `Engine`) onto it.
- **Steam Deck / Linux:** Desktop Mode, exit Steam, open a terminal in the extracted folder and run `bash Install-Linux-SteamDeck.sh`. In Heroic or Lutris, set the environment variable `WINEDLLOVERRIDES` to `version=n,b` for the game yourself.

Then start the game, press F10 and choose "Set up for your display". `README.txt` in the archive explains every setting and the installation by hand. To uninstall, run `KCDHDR-Uninstall` in the game folder.

## Good to know

- Turn off Auto HDR, RTX HDR and ReShade HDR add-ons for this game.
- Videos and loading screens stay in SDR.
- Normal screenshots can't show HDR. Judge it on your own display with F9.

## Reporting a problem

Attach `KCDHDR.log` from the folder with `KingdomCome.exe` and tell me your display, graphics card and Windows or Proton version. If that file is missing, the plugin was not loaded: please say so.

## Building from source

`./build.sh` (mingw-w64) makes `out/KCDHDR.asi`. The shaders are included compiled; `./build_shaders.sh` rebuilds them after a change in `shaders/` and needs Microsoft's shader compiler. `./make_package.sh` builds the release archive.

| Path | What |
|---|---|
| `src/hdr_*.h` | What this mod adds: 16-bit targets (`hdr_twins.h`), shader replacement (`hdr_shaders.h`, `hdr_hooks.h`), conversion and analysis (`hdr_pass.h`), swap chain and HDR10 output (`hdr_output.h`) |
| `src/kcd_hdr.c` | Puts the parts together and loads the plugin |
| `src/plugin_base.h`, `settings.h`, `trace.h`, `commands.h` | Log, `KCDHDR.ini`, debug tools |
| `src/kcd_*.h` | Code shared by all my KCD1 mods |
| `src/menu.cpp`, `src/input.c` | The settings window, and keeping its input away from the game |
| `src/uisat.h` | Keeps the game's menu shaders inside 0..1 in a 16-bit target |
| `shaders/` | Tone mapping, anti-aliasing and output shaders |
| `pkg/` | Installers and the archive's README |
| `third_party/imgui/` | Dear ImGui |

## License

The code in this repository is released into the public domain under [The Unlicense](LICENSE): do whatever you want with it. `third_party/imgui/` is Dear ImGui by Omar Cornut (MIT). The release archive also contains Ultimate ASI Loader by ThirteenAG (MIT). The way bright colours are kept follows an idea from RenoDX; no RenoDX code is used. Details: [THIRD_PARTY.md](THIRD_PARTY.md).
