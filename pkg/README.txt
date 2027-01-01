NATIVE HDR BETA 2 (KCDHDR)
Kingdom Come: Deliverance (Steam, 1.9.8)
Author: mrtaxerman

Real HDR10 output, not Auto HDR. The game already renders in HDR inside and
cuts it down to a normal picture at the end. This mod keeps what was cut off:
sun, sky and fire get brighter than white and keep their real colour instead of
being bleached, and strong colours go beyond what a normal picture can show.
Shadows and mid tones stay as the game shows them.

THIS IS A BETA
It was checked with measured pictures on Windows and Linux and played on
Linux. If you see a problem, please report it and attach KCDHDR.log from the
folder with KingdomCome.exe (Bin\Win64, on Epic
Bin\Win64MasterMasterEpicPGO; this text says Bin\Win64 for both).

YOU NEED
- An HDR display.
- Windows: HDR switched on in the display settings (the mod can switch it on
  from its own window). With HDR off the game shows its normal picture.
- Steam Deck OLED / Linux: Steam's Game Mode with HDR on for the display.

SETTINGS IN THE GAME
Press F10, or both controller sticks at once. Close with F10, Esc or B.
- Show the original picture: to compare. F9 does the same while you play.
- Look: Neutral, Balanced or Strong. Sets highlights, colours and glow at once.
- Set up for your display: three test pictures, step by step.
- Brightness: everything that is not a highlight (205 nits by default).
- Highlights: how far sun, fire and sky go above it.
- Colours: how much colour bright parts keep, and how far strong colours go
  beyond the normal range. 0 % for both = colours as in the original.
- Glow: the soft light around bright parts. 100 % = as in the original.
- Peak brightness: taken from the display. On Linux it is often unknown and
  set to 1000 nits: use "Set up for your display".
- Game menus and HUD: dims texts, icons and maps, not the scene.
- Advanced, HDR analysis: measures the picture in nits, with a colour diagram
  and a brightness graph. For testing, off after a restart.
All sliders move in steps of 5, with RB held in steps of 25.
The settings are saved in Bin\Win64\KCDHDR.ini as you change them.
The keys can be changed there too.

INSTALL (WINDOWS)
1. Extract the archive anywhere, for example to Downloads.
2. Double-click Install-Windows.bat in the extracted folder.
If it can't find the game, drag the game folder (the one with Bin, Data and
Engine) onto Install-Windows.bat. Windows needs no launch options.
Updating: run the new installer, your settings are kept.

INSTALL ON STEAM DECK / LINUX
1. Switch to Desktop Mode and extract the archive, for example to Downloads.
2. Exit Steam: right-click the Steam icon in the taskbar > Exit Steam.
3. Right-click an empty spot in the extracted folder > Open Terminal Here,
   type
     bash Install-Linux-SteamDeck.sh
   and press Enter.
It copies the files and tells Proton to load version.dll from the game
folder (Steam launch options and the game's Proton prefix). For a game
somewhere else, add its folder:
  bash Install-Linux-SteamDeck.sh "/path/to/KingdomComeDeliverance"
Heroic / Lutris: set the environment variable WINEDLLOVERRIDES to version=n,b
for the game yourself.

INSTALL BY HAND
1. Copy install\KCDHDR.asi, install\KCDHDR.ini and install\version.dll into
   Bin\Win64 (the folder with KingdomCome.exe).
2. Windows only: copy version.dll a second time as dinput8.dll.
3. Steam Deck / Linux only: set the game's launch options to
     WINEDLLOVERRIDES="version=n,b" %command%

CHECK THAT IT WORKS
Bin\Win64\KCDHDR.log has a line "output: HDR10".

OTHER MODS
- Native DLSS Support: needs version 1.2.0 or newer, best the newest. HDR then
  works with upscaling, sharpening and frame generation. Next to an older
  version this mod stays off and says so in KCDHDR.log.
- Another ASI loader as version.dll or dinput8.dll is left alone by the
  installer, the mod loads through it.
- Do not use Windows Auto HDR, RTX HDR or a ReShade HDR add-on at the same
  time.

GOOD TO KNOW
- Videos and loading screens stay in SDR brightness and are not dimmed.
- Cost: under 0.5 ms per frame at 1080p on an RTX 4070.
- Made for game version 1.9.8 and tested with the Steam version. The installer
  also finds GOG and Epic copies, which I can't test: please tell me if it
  works.
- Mac (CrossOver): not supported. With D3DMetal there is no HDR, the game stays
  as without this mod. With DXMT the mod turns HDR on, but nobody has judged
  that picture by eye yet. Enabled=0 in KCDHDR.ini turns the mod off.
- No game file is changed.

UNINSTALL
In the game folder, double-click KCDHDR-Uninstall.bat (Windows), or run
  bash KCDHDR-Uninstall.sh
(Steam Deck / Linux, with Steam closed). By hand: delete KCDHDR.asi,
KCDHDR.ini and KCDHDR.log from Bin\Win64, and version.dll and dinput8.dll if
you use no other .asi mod.

FILES
- install\KCDHDR.asi: the mod, a small plugin. install\KCDHDR.ini: settings.
- install\version.dll: Ultimate ASI Loader 10.0.2 by ThirteenAG (MIT
  license, install\Ultimate-ASI-Loader-LICENSE.txt).
- The settings window uses Dear ImGui 1.93.1 by Omar Cornut (MIT license,
  install\Dear-ImGui-LICENSE.txt).
- The way bright colours are kept follows an idea from RenoDX. No RenoDX code
  is used.
- The HDR analysis view is modelled on Lilium's HDR analysis shader
  (github.com/EndlesslyFlowering/ReShade_HDR_shaders). None of its code is used.
