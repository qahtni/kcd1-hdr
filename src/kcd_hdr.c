/* KCDHDR: native HDR for Kingdom Come: Deliverance 1 (ASI plugin, D3D11). 
 *
 * The game renders in 16-bit HDR; its last HDR pass (HDRFinalScenePS) squeezes that into 0..1 and writes 8-bit targets from there on.
 *  - The tone map pixel shader is swapped for ours (shaders/tonemap.hlsl), found by its checksum.
 *  - From that pass to Present every 8-bit target the game binds is replaced by a 16-bit float twin of the same size ("shadow"): views and
 *    copies are redirected in the immediate context. The game's own textures and their use as G-buffer stay as they are.
 *  - The game gets a swap chain object of ours: its back buffer is an ordinary texture; Present converts scene + UI to HDR10 (present.hlsl).
 * No address of the game's code is used.
 *
 * One program in parts. Common work: the kcd_*.h files (kcd1-shared), plugin_base.h, settings.h, trace.h, commands.h, input.c and the loading at the end of this
 * file. What this mod adds to the game: the hdr_*.h files, menu.cpp and shaders/. The parts are included in the order they build on each other. */
#define COBJMACROS
#define INITGUID
#include <windows.h>
#include <winternl.h>
#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stddef.h>

#include "shaders.h"
#include "uisat.h"
#include "menu.h"
#include "kcdhdr_api.h"
/* common, from kcd1-shared */
#include "kcd_om.h"
#include "kcd_ctx.h"
#include "kcd_plugin.h"
#include "kcd_ctxtable.h"
#include "kcd_table_write.h"
#include "kcd_import.h"
#include "kcd_dllnote.h"
#include "kcd_ini_win.h"
#include "kcd_textlog.h"
#define VER "BETA 2"

#include "plugin_base.h"
#include "hdr_shaders.h"
#include "settings.h"
#include "hdr_twins.h"
#include "hdr_pass.h"
#include "trace.h"
#include "hdr_hooks.h"
#include "hdr_device.h"
#include "commands.h"
#include "hdr_output.h"

/* ---- loading: the way into the game ---- */
static HRESULT WINAPI h_cdf1(REFIID id, void **out)   /* the factory's CreateSwapChain entry is taken in place: Wine's dxgi insists on its own table */
{
    HRESULT hr = o_cdf1(id, out);
    if (SUCCEEDED(hr) && out && *out && !o_csc) { IDXGIFactoryVtbl *v = *(IDXGIFactoryVtbl **)*out; o_csc = (PFN_CSC)v->CreateSwapChain; patch(v, offsetof(IDXGIFactoryVtbl, CreateSwapChain), (void *)h_csc); }
    return hr;
}
static FARPROC WINAPI h_gpa(HMODULE h, LPCSTR n)
{
    FARPROC r = o_gpa(h, n);
    if (r && ((ULONG_PTR)n >> 16) && !strcmp(n, "CreateDXGIFactory1")) { LOG("game asked for CreateDXGIFactory1"); o_cdf1 = (void *)r; return (FARPROC)(void *)h_cdf1; }
    return r;
}
static void hook_game(BYTE *b)
{
    void **t; if (o_gpa) return;
    in_hook(b); t = kcd_import(b, "kernel32.dll", "GetProcAddress");
    if (!t) { LOG("GetProcAddress import not found: nothing changed"); return; }
    o_gpa = (void *)*t; if (slot(t, (void *)h_gpa)) LOG("WHGame.dll import hooked");
}
static VOID CALLBACK on_dll(ULONG r, const DLL_NOTE *d, PVOID c) { (void)c; if (r == 1 && is_whgame(d->BaseDllName)) hook_game(d->DllBase); }
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID rs)
{
    (void)rs;
    if (why == DLL_PROCESS_ATTACH) { HMODULE w; WCHAR p[MAX_PATH + 40], q[MAX_PATH + 40]; int i;
        DisableThreadLibraryCalls(self); InitializeCriticalSection(&g_cs); plugin_pin((void *)on_dll);
        GetModuleFileNameW(self, g_dir, MAX_PATH); for (i = lstrlenW(g_dir); i > 0 && g_dir[i] != '\\'; i--) {} g_dir[i] = 0;
        /* a second copy of this file (in plugins, "KCDHDR - Copy.asi") does nothing: two of them would take each other's hooks for the game's functions */
        if (!plugin_first(L"KCDHDR")) { LOG("another copy of KCDHDR.asi is already loaded, this one does nothing. Delete one of them."); return TRUE; }
        wpath(p, L"KCDHDR.log"); wpath(q, L"KCDHDR.prev.log"); MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING); LOG("KCDHDR " VER); cfg_load();
        if (!C.on) { LOG("switched off (Enabled=0 in KCDHDR.ini): nothing is hooked"); return TRUE; }
        /* Proton: DXVK offers HDR only with DXVK_HDR=1; it reads that when the game makes its DXGI factory, later than this */
        g_wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
        if (g_wine) { WCHAR v[8]; if (!GetEnvironmentVariableW(L"DXVK_HDR", v, 8) && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { SetEnvironmentVariableW(L"DXVK_HDR", L"1"); LOG("Wine/Proton: DXVK_HDR=1 set for this game"); } else LOG("Wine/Proton: DXVK_HDR is already set"); }
        LOG("paper white %.0f, UI %.0f %%, peak %.0f (0 = display), highlights from %.2f x %.2f, gamma 2.2 %d", C.paper, C.ui, C.peak, C.start, C.high, C.g22);
        dll_notify(on_dll);
        w = GetModuleHandleW(L"WHGame.dll"); if (w) hook_game((BYTE *)w); }
    return TRUE;
}
