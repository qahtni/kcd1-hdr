#!/bin/bash
# Builds dist/KCDHDR-BETA-1.7z from out/KCDHDR.asi (./build.sh first), KCDHDR.ini and pkg/.
# Needs 7z and two files of Ultimate ASI Loader 10.0.2 (THIRD_PARTY.md) in pkg/install/: its dinput8.dll as version.dll, its LICENSE as Ultimate-ASI-Loader-LICENSE.txt
set -euo pipefail; cd "$(dirname "$0")"; V=BETA-1; D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; P=$D/KCDHDR; mkdir -p "$P" dist
[ "$(sha256sum pkg/install/version.dll | cut -c1-64)" = 57ec56390c92a18b82f58855e63c93985e254d1e29d5f75cbc28dc08f96c8a12 ] || { echo "pkg/install/version.dll is not Ultimate ASI Loader 10.0.2"; exit 1; }
cp -r pkg/. "$P/"; cp out/KCDHDR.asi "$P/install/"; cp third_party/imgui/LICENSE.txt "$P/install/Dear-ImGui-LICENSE.txt"
crlf() { sed 's/\r$//; s/$/\r/' "$1" > "$2"; }; crlf KCDHDR.ini "$P/install/KCDHDR.ini"; for f in README.txt Install-Windows.bat Uninstall-Windows.bat; do python3 -I kcd_render.py kcdhdr "pkg/$f" | sed 's/\r$//; s/$/\r/' > "$P/$f"; done
for f in Install-Linux-SteamDeck.sh Uninstall-Linux-SteamDeck.sh; do
  python3 -I kcd_render.py kcdhdr "pkg/$f" > "$P/$f"
  bash -n "$P/$f"
done
sed -i "s/@ASI_SHA@/$(sha256sum out/KCDHDR.asi | cut -c1-64)/" "$P/Install-Linux-SteamDeck.sh"; sed -i "s/@ASI_SIZE@/$(stat -c %s out/KCDHDR.asi)/" "$P/Install-Windows.bat"; if grep -l '@ASI_' "$P"/*.*; then echo "a size or checksum was not filled in"; exit 1; fi; chmod +x "$P"/*.sh
rm -f dist/KCDHDR-$V.7z; (cd "$D" && 7z a -mx=9 -bso0 "$OLDPWD/dist/KCDHDR-$V.7z" KCDHDR); 7z l dist/KCDHDR-$V.7z | tail -16 | cut -c27-; sha256sum dist/KCDHDR-$V.7z out/KCDHDR.asi | cut -c1-90
