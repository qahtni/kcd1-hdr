#!/usr/bin/env bash
# KCD HDR BETA 1 - uninstaller for Steam Deck / Linux (Proton).
#   bash KCDHDR-Uninstall.sh            (in the game folder, put there by the installer)
#   bash Uninstall-Linux-SteamDeck.sh [game folder] (in the extracted archive)
# What it does (nothing else):
#   1. Checks the game is closed.
#   2. Deletes Bin/Win64/KCDHDR.asi, KCDHDR.ini, KCDHDR.log and KCDHDR.cmd.
#   3. Deletes Bin/Win64/version.dll if it is the loader this mod installed and no other .asi
#      plugin is left there (another plugin would still need it).
#   4. If the loader was deleted: removes the line "version"="native,builtin" from the game's
#      Proton prefix and WINEDLLOVERRIDES="version=n,b" from its Steam launch options (Steam has to
#      be closed for that; backups kept).
set -u

if [ ! -t 1 ] && [ -z "${KHD_TERM:-}" ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ]; }; then
  command -v konsole >/dev/null && KHD_TERM=1 exec konsole --hold -e bash "$0" "$@"
  command -v xterm >/dev/null && KHD_TERM=1 exec xterm -hold -e bash "$0" "$@"
fi

UAL_SHA=57ec56390c92a18b82f58855e63c93985e254d1e29d5f75cbc28dc08f96c8a12   # the version.dll this mod installs
die() { echo; echo "ERROR: $*"; echo "Nothing more was changed."; exit 1; }
@KCD_COMMON@
@KCD_STEPS@

SELF=$(cd "$(dirname "$0")" && pwd -P)
echo "KCD HDR BETA 1 - uninstall"
[ $# = 0 ] && [ "$(basename "$0")" = KCDHDR-Uninstall.sh ] && set -- "$SELF"   # the installed copy: only its own game folder, never another copy of the game
if [ $# -ge 1 ]; then
  is_game "$1" || die "No Kingdom Come: Deliverance in $1 (it is the folder with Bin, Data and Engine)."
  GAME=$(cd "$1" && pwd -P)
else
  mapfile -t found < <(find_game | awk '!seen[$0]++')
  [ ${#found[@]} -ge 1 ] || die "Kingdom Come: Deliverance not found. Run it with the game folder as the first argument."
  [ ${#found[@]} -eq 1 ] || die "Found more than one copy of the game. Run it with the game folder as the first argument."
  GAME=${found[0]}
fi
echo "Game folder: $GAME"
B=$(bin_dir "$GAME"); BN=${B#"$GAME"/}
pgrep -f '[K]ingdomCome\.exe' >/dev/null && die "The game is running. Close it first."

rm -f "$B/KCDHDR.asi" "$B/KCDHDR.ini" "$B/KCDHDR.log" "$B/KCDHDR.cmd" "$B/KCDHDR.prev.log" "$B/KCDHDR_trace.txt" "$B/KCDHDR_shot_out.raw" "$B/KCDHDR_shot_scene.raw"
[ -e "$B/KCDHDR.asi" ] && die "Could not delete $BN/KCDHDR.asi (no permission?)."
echo "Plugin: $BN/KCDHDR.asi removed."
LOADER_GONE=0
if [ ! -e "$B/version.dll" ]; then
  echo "Loader: no version.dll there."; LOADER_GONE=1
elif [ "$(sha "$B/version.dll")" != "$UAL_SHA" ]; then
  echo "Loader: $BN/version.dll is not the file this mod installs. Left alone."
elif other_asi; then
  echo "Loader: another .asi plugin is still in $BN. version.dll left in place for it."
else
  rm -f "$B/version.dll" "$B/Ultimate-ASI-Loader-LICENSE.txt"
  [ -e "$B/version.dll" ] && die "Could not delete $BN/version.dll (no permission?)."
  echo "Loader: $BN/version.dll removed."; LOADER_GONE=1
fi

if [ $LOADER_GONE = 1 ] && ! steam_copy; then
  echo "Heroic, Lutris or another launcher: you can take WINEDLLOVERRIDES (version=n,b) out of the game's settings"
  echo "there. Left in place it does nothing without the loader."
elif [ $LOADER_GONE = 1 ] && other_steam_copy; then
  echo "Steam settings: left alone, another copy of the game in Steam still has a loader and needs them."
elif [ $LOADER_GONE = 1 ] && [ -n "$(lost_steam_copy)" ]; then
  echo "Steam settings: left alone. Steam also has the game in $(lost_steam_copy | head -n 1), a drive that is not"
  echo "connected now, and a copy there may still need them. Left in place they do nothing without the loader."
elif [ $LOADER_GONE = 1 ]; then
  prefix_remove
  mapfile -t cfgs < <(user_configs)
  if [ ${#cfgs[@]} -gt 0 ] && command -v python3 >/dev/null && { lo_py check "${cfgs[@]}"; [ $? = 3 ]; }; then
    echo "Steam launch option: not set, nothing to remove."
  elif [ ${#cfgs[@]} -gt 0 ]; then
    if ! command -v python3 >/dev/null || ! wait_steam_closed; then
      echo "Steam launch option: not changed. Remove WINEDLLOVERRIDES=\"version=n,b\" from the game's launch options"
      echo "yourself (Properties > General > Launch Options). Left in place it does nothing without the loader."
    else
      echo "Steam launch option:"
      lo_py remove "${cfgs[@]}"
    fi
  fi
fi

rm -f "$GAME/KCDHDR-Uninstall.sh"
echo
echo "Done. The game shows its normal picture again."
