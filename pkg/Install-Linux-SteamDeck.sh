#!/usr/bin/env bash
# KCD HDR BETA 2 - installer for Steam Deck / Linux (Proton).
#   bash Install-Linux-SteamDeck.sh [game folder]
# Run it from the extracted archive, wherever that is (for example Downloads).
# It finds the game itself: in every Steam library (native and Flatpak Steam, SD cards and other
# drives Steam knows about), else in ~/Games (Heroic, Lutris). A game folder given as the first
# argument wins over all of that.
# What it does (nothing else):
#   1. Checks the game is closed.
#   2. Copies install/KCDHDR.asi (the mod), install/KCDHDR.ini (its settings, kept if you
#      already have one) and install/version.dll (Ultimate ASI Loader) to Bin/Win64, next to
#      KingdomCome.exe. A different version.dll that is already there is left alone.
#   3. Steam/Proton: adds the line "version"="native,builtin" to the game's Proton prefix
#      (DLL overrides in user.reg, backup kept), so Proton loads version.dll from the game folder.
#   4. Steam: puts WINEDLLOVERRIDES="version=n,b" in front of the game's launch options (the same
#      setting, kept by Steam even if the prefix is reset). Steam has to be closed for this: it
#      rewrites its settings file when it exits. If Steam is running, the installer asks you to close
#      it, or tells you what to type into the launch options yourself. Backup kept.
#   5. Copies the uninstaller to the game folder as KCDHDR-Uninstall.sh.
# No game file is changed.
set -u

# Started by double-click (no terminal): reopen in a terminal so the messages stay readable.
if [ ! -t 1 ] && [ -z "${KHD_TERM:-}" ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  command -v konsole >/dev/null && KHD_TERM=1 exec konsole --hold -e bash "$0" "$@"
  command -v xterm >/dev/null && KHD_TERM=1 exec xterm -hold -e bash "$0" "$@"
fi

ASI_SHA=@ASI_SHA@   # install/KCDHDR.asi
UAL_SHA=57ec56390c92a18b82f58855e63c93985e254d1e29d5f75cbc28dc08f96c8a12   # install/version.dll
die() { echo; echo "ERROR: $*"; echo "Nothing more was changed."; exit 1; }
@KCD_COMMON@
@KCD_STEPS@

SELF=$(cd "$(dirname "$0")" && pwd -P)
echo "KCD HDR BETA 2 - install"
pick_game "$@"
pgrep -f '[K]ingdomCome\.exe' >/dev/null && die "The game is running. Close it first."
[ -f "$SELF/install/KCDHDR.asi" ] && [ -f "$SELF/install/KCDHDR.ini" ] && [ -f "$SELF/install/version.dll" ] || die "The install folder is missing from $SELF."
[ "$(sha "$SELF/install/KCDHDR.asi")" = "$ASI_SHA" ] || die "install/KCDHDR.asi is damaged. Download the mod again."
[ "$(sha "$SELF/install/version.dll")" = "$UAL_SHA" ] || die "install/version.dll is damaged. Download the mod again."

# 1. The two files next to KingdomCome.exe (--remove-destination: a file that is a link into another folder must not change that folder)
cp --remove-destination "$SELF/install/KCDHDR.asi" "$B/KCDHDR.asi" || die "Could not copy KCDHDR.asi to $B."
echo "Plugin: $BN/KCDHDR.asi copied."
if [ -e "$B/KCDHDR.ini" ]; then
  echo "Settings: $BN/KCDHDR.ini is already there. Kept."
else
  cp --remove-destination "$SELF/install/KCDHDR.ini" "$B/KCDHDR.ini" || die "Could not copy KCDHDR.ini to $B."
  echo "Settings: $BN/KCDHDR.ini copied."
fi
if [ -e "$B/version.dll" ] && [ "$(sha "$B/version.dll")" != "$UAL_SHA" ]; then
  echo "Loader: $BN/version.dll is already there and is a different file. Left alone."
  echo "        If it is an ASI loader, the mod loads through it. Check $BN/KCDHDR.log after a start."
else
  cp --remove-destination "$SELF/install/version.dll" "$B/version.dll" || die "Could not copy version.dll to $B."
  cp --remove-destination "$SELF/install/Ultimate-ASI-Loader-LICENSE.txt" "$B/Ultimate-ASI-Loader-LICENSE.txt" 2>/dev/null
  echo "Loader: $BN/version.dll copied (Ultimate ASI Loader)."
fi

# 2. Proton: let it load version.dll from the game folder (Wine prefers its own copy otherwise)
PFX=0; STEAMGAME=0
steam_copy && STEAMGAME=1
[ $STEAMGAME = 1 ] && prefix_add

# 3. Steam launch option (Steam must be closed)
LO=0; LOSKIP=
mapfile -t cfgs < <(user_configs)
if [ $STEAMGAME = 0 ]; then
  echo
  echo "IMPORTANT: one step is left. This copy of the game is not started by Steam, so the mod's loader has to be"
  echo "allowed where you start it (Heroic, Lutris or another launcher), or the mod will not load:"
  echo "  add the environment variable WINEDLLOVERRIDES with the value version=n,b to the game's settings there."
  echo "  Added to Steam as a non-Steam game: set its launch options to WINEDLLOVERRIDES=\"version=n,b\" %command%"
elif [ ${#cfgs[@]} -eq 0 ]; then
  echo "Steam launch option: no Steam user settings found."; LOSKIP=nosteam
elif ! command -v python3 >/dev/null; then
  echo "Steam launch option: python3 is missing, so it can't be added automatically."; LOSKIP=nopython
elif lo_py check "${cfgs[@]}"; then
  echo "Steam launch option: already set."; LO=1
elif ! wait_steam_closed; then
  LOSKIP=running
else
  echo "Steam launch option:"
  lo_py add "${cfgs[@]}" && LO=1
fi
if [ $STEAMGAME = 1 ] && [ $LO = 0 ]; then
  SUG=; CONFLICT=0
  if [ ${#cfgs[@]} -gt 0 ] && command -v python3 >/dev/null; then
    SUG=$(lo_py suggest "${cfgs[@]}" 2>/dev/null)
    lo_py conflict "${cfgs[@]}" && CONFLICT=1
  fi
  echo
  if [ $CONFLICT = 1 ]; then
    echo "IMPORTANT: the mod will not load yet. The game's launch options give version.dll another setting, and that one"
    echo "wins. Change the launch options yourself:"
  elif [ $PFX = 1 ]; then
    echo "Steam launch option: not added. The mod still loads through the Proton prefix setting."
    echo "To add the launch option as well (it survives a reset of the prefix), close Steam and run this"
    echo "again, or add it yourself:"
  else
    echo "IMPORTANT: the mod will not load yet. Close Steam and run this again, or add the launch option yourself:"
  fi
  if [ -n "$SUG" ]; then
    echo "  Steam: right-click Kingdom Come: Deliverance > Properties > General > Launch Options, and set it to:"
    echo "    $SUG"
  else
    echo "  Steam: right-click Kingdom Come: Deliverance > Properties > General > Launch Options."
    echo "  If the field is empty, enter: WINEDLLOVERRIDES=\"version=n,b\" %command%"
    echo "  If something is there already, keep it:"
    echo "  - without a WINEDLLOVERRIDES in it, put this directly in front of %command%: env WINEDLLOVERRIDES=version=n,b"
    echo "    (no %command% in it: put the line above in front of it);"
    echo "  - with one, put its whole value in single quotes and start it with version=n,b, for example"
    echo "    WINEDLLOVERRIDES='version=n,b;dxgi=n,b'"
  fi
fi

cp --remove-destination "$SELF/Uninstall-Linux-SteamDeck.sh" "$GAME/KCDHDR-Uninstall.sh" &&
  echo "Uninstaller copied to the game folder: KCDHDR-Uninstall.sh"

if [ -e "$B/KCDDLSS.asi" ] && ! LC_ALL=C grep -qaF KCDDLSS_OwnsSwapChain "$B/KCDDLSS.asi"; then
  echo "NOTE: the DLSS mod in $BN is older than 1.2.0. KCD HDR stays off next to it: update the DLSS mod to 1.2.0 or newer."
fi
echo
echo "Done. Start the game. $BN/KCDHDR.log then says \"output: HDR10\". Settings in the game: F10, or both controller sticks pressed."
echo "If that file does not appear, the loader did not start: see README.txt."
