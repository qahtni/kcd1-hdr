#!/usr/bin/env bash
# KCD HDR BETA 1 - installer for Steam Deck / Linux (Proton).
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
LINE='"version"="native,builtin"'
die() { echo; echo "ERROR: $*"; echo "Nothing more was changed."; exit 1; }
sha() { sha256sum "$1" | cut -d' ' -f1; }
sub() { find "$1" -maxdepth 1 -type d -iname "$2" 2>/dev/null | head -n 1; }   # folder by name, any case (GOG has "bin")
bin_dir() {  # the folder in Bin that holds KingdomCome.exe (its name differs: Win64, on Epic Win64MasterMasterEpicPGO)
  # more than one: the known names win, Epic's first (some have a copy of it named Win64); the others are backups
  local b l; b=$(sub "$1" bin); [ -n "$b" ] || return 1
  l=$(find "$b" -mindepth 2 -maxdepth 2 -type f -iname kingdomcome.exe -printf '%h\n' 2>/dev/null | sort); [ -n "$l" ] || return 1
  { grep -i '/win64mastermasterepicpgo$' <<< "$l"; grep -i '/win64$' <<< "$l"; echo "$l"; } | head -n 1
}
is_game() { bin_dir "$1" >/dev/null; }
heroic_dirs() {  # install folders of the Epic and GOG games in Heroic (native and Flatpak)
  local c
  for c in "$HOME/.config/heroic" "$HOME/.var/app/com.heroicgameslauncher.hgl/config/heroic"; do
    cat "$c/legendaryConfig/legendary/installed.json" "$c/gog_store/installed.json" 2>/dev/null |
      grep -oE '"install_path"[[:space:]]*:[[:space:]]*"[^"]+"' | sed 's/^.*:[[:space:]]*"//; s/"$//'
  done
}
steam_libs() {  # every Steam library folder, one per line
  local r
  for r in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.steam/root" \
           "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam" "$HOME/.var/app/com.valvesoftware.Steam/data/Steam"; do
    [ -d "$r/steamapps" ] || continue
    echo "$r"; sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)"[[:space:]]*$/\1/p' "$r/steamapps/libraryfolders.vdf" 2>/dev/null
  done
}
find_game() {  # candidate game folders, one per line
  local d lib
  for d in "$SELF/../.." "$SELF"; do is_game "$d" && { (cd "$d" && pwd -P); return; }; done
  steam_libs | while IFS= read -r lib; do d=$lib/steamapps/common/KingdomComeDeliverance; is_game "$d" && (cd "$d" && pwd -P); done
  heroic_dirs | while IFS= read -r d; do is_game "$d" && (cd "$d" && pwd -P); done
  find "$HOME/Games" -maxdepth 6 -type f -ipath '*/bin/*/kingdomcome.exe' -printf '%h\n' 2>/dev/null |
    while IFS= read -r d; do d=$(dirname "$(dirname "$d")"); is_game "$d" && (cd "$d" && pwd -P); done
}
steam_roots() {  # Steam installs (not libraries), each once
  local r
  for r in "$HOME/.local/share/Steam" "$HOME/.steam/steam" "$HOME/.steam/root" \
           "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam" "$HOME/.var/app/com.valvesoftware.Steam/data/Steam"; do
    [ -d "$r/userdata" ] && (cd "$r" && pwd -P)
  done | awk '!seen[$0]++'
}
user_configs() {  # every Steam user's localconfig.vdf
  local r f
  steam_roots | while IFS= read -r r; do
    for f in "$r"/userdata/*/config/localconfig.vdf; do
      [ -f "$f" ] && [ "$(basename "$(dirname "$(dirname "$f")")")" != 0 ] && echo "$(stat -c %Y "$f") $f"
    done
  done | sort -rn | cut -d' ' -f2-   # newest first: the account in use
}
steam_running() { pgrep -x steam >/dev/null; }
lo_py() {  # Steam launch option editor (source: tools/release/launch_option.py)
  python3 -I - "$@" <<'GAF_PY'
# KCD HDR: Steam launch option for Kingdom Come: Deliverance (app 379430).
#   python3 -I launch_option.py add|remove|suggest|check LOCALCONFIG.vdf...
# add     puts WINEDLLOVERRIDES="version=n,b" in front of the launch options (merged into an
#         existing WINEDLLOVERRIDES), so Proton loads version.dll from the game folder.
# remove  takes exactly that entry out again.
# suggest only prints what the launch options would become (read-only).
# check   read-only: exit 0 = set for every file, 3 = set for none, 1 = some.
# Steam must be closed for add/remove: it rewrites localconfig.vdf when it exits.
# Only the one LaunchOptions value changes; the rest of the file stays byte for byte.
# Backup: localconfig.vdf.kcdhdr-backup. Exit 0 = done for every file, 1 = not.
import os, re, shutil, sys

APP = "379430"
ENTRY = "version=n,b"
PATH = ["UserLocalConfigStore", "Software", "Valve", "Steam", "apps"]
WDO = re.compile(r'(^|\s)WINEDLLOVERRIDES=(?:"([^"]*)"|\'([^\']*)\'|([^\s"\']*))')


def unesc(raw):
    out, i = [], 0
    while i < len(raw):
        c = raw[i]
        if c == "\\" and i + 1 < len(raw):
            n = raw[i + 1]
            out.append({"n": "\n", "t": "\t", "\\": "\\", '"': '"'}.get(n, c + n))
            i += 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def esc(s):
    return s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n").replace("\t", "\\t")


def tokens(s):
    i, n = 0, len(s)
    while i < n:
        c = s[i]
        if c in " \t\r\n\ufeff":
            i += 1
        elif s.startswith("//", i):
            j = s.find("\n", i)
            i = n if j < 0 else j
        elif c in "{}":
            yield c, None, i, i + 1
            i += 1
        elif c == '"':
            j = i + 1
            while j < n and s[j] != '"':
                j += 2 if s[j] == "\\" else 1
            if j >= n:
                raise ValueError("unterminated text at byte %d" % i)
            yield "s", unesc(s[i + 1:j]), i, j + 1
            i = j + 1
        else:
            raise ValueError("unexpected text at byte %d" % i)


class Node:
    def __init__(self, key, kpos):
        self.key, self.kpos = key, kpos
        self.value = None      # text value, or list of child Nodes for a block
        self.vpos = None       # (start, end) of the quoted value, or of the { } block


def parse(s):
    toks = list(tokens(s))
    pos = 0

    def items(inner):
        nonlocal pos
        out = []
        while True:
            if pos >= len(toks):
                if inner:
                    raise ValueError("missing }")
                return out, None
            kind, val, a, b = toks[pos]
            if kind == "}":
                if not inner:
                    raise ValueError("extra } at byte %d" % a)
                pos += 1
                return out, a
            if kind != "s" or pos + 1 >= len(toks):
                raise ValueError("bad layout at byte %d" % a)
            node = Node(val, a)
            pos += 1
            kind2, val2, a2, b2 = toks[pos]
            if kind2 == "s":
                node.value, node.vpos = val2, (a2, b2)
                pos += 1
            elif kind2 == "{":
                pos += 1
                node.value, close = items(True)
                node.vpos = (a2, close + 1)
            else:
                raise ValueError("bad layout at byte %d" % a2)
            out.append(node)

    return items(False)[0]


def child(nodes, key):
    for n in nodes:
        if isinstance(n.value, list) and n.key.lower() == key.lower():
            return n
    return None


def find_opts(s):
    """-> (apps block node or None, app block node or None, LaunchOptions node or None)"""
    nodes, node = parse(s), None
    for k in PATH:
        node = child(nodes, k)
        if node is None:
            return None, None, None
        nodes = node.value
    app = child(nodes, APP)
    if app is None:
        return node, None, None
    for n in app.value:
        if not isinstance(n.value, list) and n.key.lower() == "launchoptions":
            return node, app, n
    return node, app, None


def wdo_match(v):
    m = None
    for m2 in WDO.finditer(v):
        m = m2
        break
    if m is None:
        return None
    cmd = v.find("%command%")
    if cmd >= 0 and m.start() > cmd:
        return None            # after %command% it is a game argument, not a variable
    return m


def entries_of(m):
    val = next(g for g in (m.group(2), m.group(3), m.group(4)) if g is not None)
    return [e for e in val.split(";") if e.strip()]


def version_entry(entries):
    for e in entries:
        dlls = e.split("=", 1)[0]
        if "version" in [d.strip().lower() for d in dlls.split(",")]:
            return e.strip()
    return None


def add_value(v):
    """-> (new value, state) state: added / already / other"""
    m = wdo_match(v)
    if m:
        ent = entries_of(m)
        cur = version_entry(ent)
        if cur is not None:
            return v, ("already" if cur.replace(" ", "") in ("version=n,b", "version=native,builtin", "version=n", "version=native") else "other")
        new = m.group(1) + 'WINEDLLOVERRIDES="' + ";".join(ent + [ENTRY]) + '"'
        return v[:m.start()] + new + v[m.end():], "added"
    pre = 'WINEDLLOVERRIDES="%s" ' % ENTRY
    if "%command%" in v:
        return pre + v.lstrip(), "added"
    rest = v.strip()
    return pre + "%command%" + (" " + rest if rest else ""), "added"


def remove_value(v):
    m = wdo_match(v)
    if not m:
        return v
    ent = entries_of(m)
    keep = [e for e in ent if e.strip() != ENTRY]
    if len(keep) == len(ent):
        return v
    if keep:
        new = v[:m.start()] + m.group(1) + 'WINEDLLOVERRIDES="' + ";".join(keep) + '"' + v[m.end():]
    else:
        tail = v[m.end():]
        new = v[:m.start()] + m.group(1) + tail.lstrip()
        if not v[:m.start()]:
            new = new.lstrip()
    s = new.strip()
    if s == "%command%":
        return ""
    if s.startswith("%command% ") and not new[:new.find("%command%")].strip():
        return s[len("%command% "):].lstrip()
    return new


def line_bounds(s, a):
    ls = s.rfind("\n", 0, a) + 1
    le = s.find("\n", a)
    return ls, (len(s) if le < 0 else le + 1)


def edit(path, mode):
    s = open(path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in s else "\n"
    apps, app, lo = find_opts(s)
    if apps is None:
        return False, "no Steam app settings in this file, left alone"
    old = lo.value if lo else ""
    if mode == "remove":
        new = remove_value(old)
        if lo is None or new == old:
            return True, "not set"
        if new == "":
            ls, le = line_bounds(s, lo.kpos)
            if s[ls:lo.kpos].strip() == "" and s[lo.vpos[1]:le].strip() == "":
                out = s[:ls] + s[le:]
            else:
                out = s[:lo.vpos[0]] + '""' + s[lo.vpos[1]:]
        else:
            out = s[:lo.vpos[0]] + '"' + esc(new) + '"' + s[lo.vpos[1]:]
        state = "removed"
    else:
        new, state = add_value(old)
        if mode == "suggest":
            return True, new if state != "other" else "(already has a different version.dll setting: %s)" % old
        if state == "already":
            return True, "already set"
        if state == "other":
            return False, "the launch options already give version.dll a different setting, left alone: " + old
        if lo is not None:
            out = s[:lo.vpos[0]] + '"' + esc(new) + '"' + s[lo.vpos[1]:]
        elif app is not None:
            close = app.vpos[1] - 1
            ls, _ = line_bounds(s, close)
            ind = s[ls:close] if s[ls:close].strip() == "" else ""
            out = s[:ls] + ind + '\t"LaunchOptions"\t\t"' + esc(new) + '"' + nl + s[ls:]
        else:
            close = apps.vpos[1] - 1
            ls, _ = line_bounds(s, close)
            ind = s[ls:close] if s[ls:close].strip() == "" else ""
            out = (s[:ls] + ind + '\t"' + APP + '"' + nl + ind + "\t{" + nl + ind + '\t\t"LaunchOptions"\t\t"'
                   + esc(new) + '"' + nl + ind + "\t}" + nl + s[ls:])
    # check the result before it replaces the file
    _, _, lo2 = find_opts(out)
    got = lo2.value if lo2 else ""
    if got != new:
        return False, "edit check failed, file left alone"
    shutil.copy2(path, path + ".kcdhdr-backup")
    tmp = path + ".kcdhdr-tmp"
    with open(tmp, "w", encoding="utf-8", newline="") as f:
        f.write(out)
        f.flush()
        os.fsync(f.fileno())
    shutil.copymode(path, tmp)
    os.replace(tmp, path)
    return True, state


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "check":
        got = []
        for p in sys.argv[2:]:
            try:
                _, _, lo = find_opts(open(p, encoding="utf-8", newline="").read())
                got.append(lo is not None and add_value(lo.value)[1] == "already")
            except (OSError, ValueError, UnicodeDecodeError):
                got.append(False)
        return 0 if all(got) else (3 if not any(got) else 1)
    if len(sys.argv) < 3 or sys.argv[1] not in ("add", "remove", "suggest"):
        print("usage: launch_option.py add|remove|suggest localconfig.vdf...")
        return 2
    ok = True
    for p in sys.argv[2:]:
        try:
            good, msg = edit(p, sys.argv[1])
        except (OSError, ValueError, UnicodeDecodeError) as e:
            good, msg = False, "could not read or write it (%s), left alone" % e
        user = os.path.basename(os.path.dirname(os.path.dirname(os.path.abspath(p))))
        print(msg if sys.argv[1] == "suggest" else "  Steam user %s: %s" % (user, msg))
        ok = ok and good
        if sys.argv[1] == "suggest":
            break
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
GAF_PY
}
wait_steam_closed() {  # 0 = Steam is closed now, 1 = the user skipped or nobody can answer
  local a i
  while steam_running; do
    echo "Steam is running. Steam saves its settings when it closes, which would undo this change."
    [ -t 0 ] || return 1
    echo "Close Steam now: Steam menu > Exit (Desktop Mode: right-click the Steam icon in the taskbar > Exit Steam)."
    read -r -p "Press Enter when Steam is closed, or type S and press Enter to skip this step: " a || return 1
    case $a in s|S) return 1;; esac
    for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do steam_running || break; read -r -t 1 _ < /dev/null; done
  done
  return 0
}
prefix_busy() {  # is a wineserver of this prefix still alive? (it rewrites user.reg when it exits)
  local p
  for p in $(pgrep -x wineserver); do
    tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qxF "WINEPREFIX=$1" && return 0
  done
  return 1
}

SELF=$(cd "$(dirname "$0")" && pwd -P)
echo "KCD HDR BETA 1 - install"
if [ $# -ge 1 ]; then
  is_game "$1" || die "No Kingdom Come: Deliverance in $1 (it is the folder with Bin, Data and Engine)."
  GAME=$(cd "$1" && pwd -P)
else
  mapfile -t found < <(find_game | awk '!seen[$0]++')
  if [ ${#found[@]} -eq 0 ]; then
    die "Kingdom Come: Deliverance not found. Run it with the game folder:
  bash Install-Linux-SteamDeck.sh \"/path/to/KingdomComeDeliverance\""
  elif [ ${#found[@]} -eq 1 ]; then
    GAME=${found[0]}
  else
    echo "Found more than one copy of the game:"; for i in "${!found[@]}"; do echo "  $((i + 1))) ${found[$i]}"; done
    [ -t 0 ] || die "Run it again with the game folder as the first argument."
    read -r -p "Install into which one? Number: " n
    [[ "$n" =~ ^[0-9]+$ ]] && [ "$n" -ge 1 ] && [ "$n" -le ${#found[@]} ] || die "No such number."
    GAME=${found[$((n - 1))]}
  fi
fi
echo "Game folder: $GAME"
B=$(bin_dir "$GAME"); BN=${B#"$GAME"/}
pgrep -f '[K]ingdomCome\.exe' >/dev/null && die "The game is running. Close it first."
[ -f "$SELF/install/KCDHDR.asi" ] && [ -f "$SELF/install/KCDHDR.ini" ] && [ -f "$SELF/install/version.dll" ] || die "The install folder is missing from $SELF."
[ "$(sha "$SELF/install/KCDHDR.asi")" = "$ASI_SHA" ] || die "install/KCDHDR.asi is damaged. Download the mod again."
[ "$(sha "$SELF/install/version.dll")" = "$UAL_SHA" ] || die "install/version.dll is damaged. Download the mod again."

# 1. The two files next to KingdomCome.exe
cp -f "$SELF/install/KCDHDR.asi" "$B/KCDHDR.asi" || die "Could not copy KCDHDR.asi to $B."
echo "Plugin: $BN/KCDHDR.asi copied."
if [ -e "$B/KCDHDR.ini" ]; then
  echo "Settings: $BN/KCDHDR.ini is already there. Kept."
else
  cp -f "$SELF/install/KCDHDR.ini" "$B/KCDHDR.ini" || die "Could not copy KCDHDR.ini to $B."
  echo "Settings: $BN/KCDHDR.ini copied."
fi
if [ -e "$B/version.dll" ] && [ "$(sha "$B/version.dll")" != "$UAL_SHA" ]; then
  echo "Loader: $BN/version.dll is already there and is a different file. Left alone."
  echo "        If it is an ASI loader, the mod loads through it. Check $BN/KCDHDR.log after a start."
else
  cp -f "$SELF/install/version.dll" "$B/version.dll" || die "Could not copy version.dll to $B."
  cp -f "$SELF/install/Ultimate-ASI-Loader-LICENSE.txt" "$B/Ultimate-ASI-Loader-LICENSE.txt" 2>/dev/null
  echo "Loader: $BN/version.dll copied (Ultimate ASI Loader)."
fi

# 2. Proton: let it load version.dll from the game folder (Wine prefers its own copy otherwise)
PFX=0; PFXSEEN=0
while IFS= read -r r; do
  [ -n "$r" ] || continue
  PFXSEEN=1
  pfx=$(dirname "$r")
  for i in 1 2 3 4 5 6 7 8 9 10; do prefix_busy "$pfx" || break; read -r -t 1 _ < /dev/null; done
  prefix_busy "$pfx" && die "Proton is still running for this game. Wait a few seconds and run this again."
  if LC_ALL=C grep -qxF "$LINE" "$r"; then
    echo "Proton prefix: override already set."; PFX=1; continue
  fi
  if LC_ALL=C awk '/^\[Software\\\\Wine\\\\DllOverrides\]/ {f=1; next} f && /^$/ {f=0} f && /^"\*?version"=/ {found=1} END {exit !found}' "$r"; then
    echo "Proton prefix: a different setting for version.dll is already there. Left alone: $r"; continue
  fi
  LC_ALL=C grep -q '^\[Software\\\\Wine\\\\DllOverrides\]' "$r" || { echo "Proton prefix: no DLL override list in $r. Left alone."; continue; }
  cp -p "$r" "$r.kcdhdr-backup" || die "Could not back up $r."
  LC_ALL=C awk -v line="$LINE" '
    /^\[Software\\\\Wine\\\\DllOverrides\]/ {f=1}
    f && /^$/ {print line; f=0}
    {print}
    END {if (f) print line}' "$r.kcdhdr-backup" > "$r.kcdhdr-tmp" && mv -f "$r.kcdhdr-tmp" "$r" ||
    die "Could not edit $r (backup: $r.kcdhdr-backup)."
  echo "Proton prefix: override added (backup: user.reg.kcdhdr-backup)."; PFX=1
done < <(steam_libs | while IFS= read -r lib; do
           r=$lib/steamapps/compatdata/379430/pfx/user.reg; [ -f "$r" ] && echo "$(cd "$(dirname "$r")" && pwd -P)/user.reg"
         done | awk '!seen[$0]++')
[ $PFXSEEN = 1 ] || echo "Proton prefix: none found for this game yet (it appears after the first start)."

# 3. Steam launch option (Steam must be closed)
LO=0; LOSKIP=
mapfile -t cfgs < <(user_configs)
if [ ${#cfgs[@]} -eq 0 ]; then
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
if [ $LO = 0 ]; then
  SUG=
  [ ${#cfgs[@]} -gt 0 ] && command -v python3 >/dev/null && SUG=$(lo_py suggest "${cfgs[0]}" 2>/dev/null)
  [ -n "$SUG" ] || SUG='WINEDLLOVERRIDES="version=n,b" %command%'
  echo
  if [ $PFX = 1 ]; then
    echo "Steam launch option: not added. The mod still loads through the Proton prefix setting."
    echo "To add the launch option as well (it survives a reset of the prefix), close Steam and run this"
    echo "again, or add it yourself:"
  else
    echo "IMPORTANT: the mod will not load yet. Close Steam and run this again, or add the launch option yourself:"
  fi
  echo "  Steam: right-click Kingdom Come: Deliverance > Properties > General > Launch Options, and set it to:"
  echo "    $SUG"
  echo "  Heroic/Lutris: add the environment variable WINEDLLOVERRIDES with the value version=n,b"
fi

cp -f "$SELF/Uninstall-Linux-SteamDeck.sh" "$GAME/KCDHDR-Uninstall.sh" &&
  echo "Uninstaller copied to the game folder: KCDHDR-Uninstall.sh"

if [ -e "$B/KCDDLSS.asi" ] && ! LC_ALL=C grep -qaF KCDDLSS_OwnsSwapChain "$B/KCDDLSS.asi"; then
  echo "NOTE: the DLSS mod in $BN is older than 1.2.0. KCD HDR stays off next to it: update the DLSS mod to 1.2.0 or newer."
fi
echo
echo "Done. Start the game. $BN/KCDHDR.log then says \"output: HDR10\". Settings in the game: F10, or both controller sticks pressed."
echo "If that file does not appear, the loader did not start: see README.txt."
