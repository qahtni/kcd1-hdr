#!/bin/bash
# Build KCDHDR.asi (x64, mingw-w64). ImGui objects are kept in out/obj.
set -eu; export LC_ALL=C; cd "$(dirname "$0")"; mkdir -p out/obj; X=x86_64-w64-mingw32; W="-fno-strict-aliasing -Wall -Wextra -Wno-cast-function-type -Wno-unused-parameter -Wno-misleading-indentation -Wno-unused-value -Wno-missing-field-initializers"
I="-Ithird_party/imgui -DIMGUI_DISABLE_DEMO_WINDOWS -DIMGUI_DISABLE_DEBUG_TOOLS -DIMGUI_DISABLE_OBSOLETE_FUNCTIONS -DIMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS -DIMGUI_DISABLE_DEFAULT_SHELL_FUNCTIONS"; CXX="$X-g++ -O2 -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffunction-sections -fdata-sections"
export X W I CXX
printf '%s\n' imgui imgui_draw imgui_tables imgui_widgets | xargs -P4 -I{} sh -c '[ out/obj/{}.o -nt third_party/imgui/{}.cpp ] && [ out/obj/{}.o -nt build.sh ] || $CXX $I -w -c third_party/imgui/{}.cpp -o out/obj/{}.o'
$CXX $I -w -c src/imgui_dx11.cpp -o out/obj/dx11.o; $CXX $I $W -c src/menu.cpp -o out/obj/menu.o
$X-gcc -O2 $W -c src/kcd_hdr.c -o out/obj/kcd_hdr.o; $X-gcc -O2 $W -c src/input.c -o out/obj/input.o
$X-g++ -shared -s -static -static-libgcc -static-libstdc++ -Wl,--gc-sections -Wl,--no-insert-timestamp -o out/KCDHDR.asi out/obj/*.o -ldxguid -luuid -luser32 -lgdi32
ls -l out/KCDHDR.asi; $X-objdump -p out/KCDHDR.asi | grep 'DLL Name' | tr -s '\n\t ' ' '; echo
