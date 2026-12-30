#!/bin/bash
# HLSL -> src/shaders.h, src/shaders_ui.h with Microsoft's compiler under Wine. Only needed after a change in shaders/.
#   D3DCOMPILER = path of d3dcompiler_47.dll (64 bit), FXC = a small program that loads it: FXC DLL FILE ENTRY TARGET FLAGS, writes $FXC_OUT
set -eu; cd "$(dirname "$0")"; [ -f build_shaders.local ] && . ./build_shaders.local; export WINEDEBUG=-all
F=${FXC:?set FXC}; D=$(winepath -w "${D3DCOMPILER:?set D3DCOMPILER}"); mkdir -p out/sh; : > out/sh/shaders.h
one() { # file entry target name define
  { [ -n "${5:-}" ] && echo "#define $5 1"; sed -e '/#include "common.hlsli"/{r shaders/common.hlsli' -e 'd}' "shaders/$1"; } > "out/sh/$4.hlsl"
  (cd out/sh && rm -f "$4.dxbc" && FXC_OUT="$4.dxbc" wine "$F" "$D" "$4.hlsl" "$2" "$3" 8000 2>&1 | tr -d '\r' | grep -a -E 'error|warning' ) || true
  [ -s "out/sh/$4.dxbc" ] || { echo "FAILED $4"; exit 1; }
  { echo "static const unsigned char sh_$4[] = {"; xxd -i < "out/sh/$4.dxbc"; echo "};"; } >> out/sh/shaders.h; }
one present.hlsl vs vs_5_0 fsvs; one present.hlsl ps ps_5_0 present; one present.hlsl copyps ps_5_0 copy; one present.hlsl uips ps_5_0 uiscale; one present.hlsl backps ps_5_0 back; one present.hlsl holdps ps_5_0 hold; one present.hlsl measure cs_5_0 measure MEASURE
one tonemap.hlsl main ps_5_0 tone; one tonemap.hlsl main ps_5_0 tone_luma LUMA; one tonemap.hlsl main ps_5_0 tone_nochart NOCHART; one tonemap.hlsl main ps_5_0 tone_legacy LEGACYKEY
for x in TAA1 TAA2 SHARPEN LENS STRETCH; do one postaa.hlsl main ps_5_0 $(echo $x | tr A-Z a-z) $x; done
cp out/sh/shaders.h src/shaders.h; : > out/sh/shaders.h
one imgui.hlsl vs vs_4_0 uivs; one imgui.hlsl ps ps_4_0 uips; cp out/sh/shaders.h src/shaders_ui.h
