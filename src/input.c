/* While the menu is open the game gets no input: DirectInput, XInput, window messages and cursor calls of WHGame.dll go through here. */
#define COBJMACROS
#define CINTERFACE
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <xinput.h>
#include <string.h>
#include <stdlib.h>
#include "menu.h"
#include "kcd_import.h"

static volatile LONG g_block, g_dx, g_dy, g_dz, g_wheel, g_wheelmsg; static int g_open; static volatile LONG g_buttons; static volatile SHORT g_lx, g_ly;
static volatile LONG g_ch[32], g_chw, g_chr; static RECT g_clip; static int g_hasclip; static POINT g_frozen; static int g_key;

static HRESULT (WINAPI *o_di8)(HINSTANCE, DWORD, REFIID, LPVOID *, LPUNKNOWN);
static HRESULT (STDMETHODCALLTYPE *o_cd)(void *, REFGUID, void **, LPUNKNOWN);
static DWORD (WINAPI *o_xi)(DWORD, XINPUT_STATE *);
static SHORT (WINAPI *o_gaks)(int), (WINAPI *o_gks)(int);
static BOOL (WINAPI *o_scp)(int, int), (WINAPI *o_gcp)(POINT *), (WINAPI *o_clip)(const RECT *);
static LRESULT (WINAPI *o_dma)(const MSG *), (WINAPI *o_dmw)(const MSG *);

typedef HRESULT (STDMETHODCALLTYPE *PFN_STATE)(void *, DWORD, void *); typedef HRESULT (STDMETHODCALLTYPE *PFN_DATA)(void *, DWORD, DIDEVICEOBJECTDATA *, DWORD *, DWORD);
static struct { void **vt; PFN_STATE st; PFN_DATA da; } g_dv[4]; static int g_ndv; static void *g_mouse[4]; static int g_nmouse;
/* The game gets nothing only while our window is really drawn: in_poll runs every frame. If the output goes away with the window open (a failed change of the resolution, the DLSS mod
 * going on without us), nobody would ever close it. When frames come again, in_poll blocks again. */
static volatile LONG g_polled;
static int blocked(void)
{
    const DWORD p = (DWORD)g_polled, t = GetTickCount(); DWORD id = 0; HWND f;      /* in this order: a frame in between must not make the difference negative */
    if (g_block && t - p > 3000) { g_block = 0; if (g_hasclip && (f = GetForegroundWindow()) != NULL && GetWindowThreadProcessId(f, &id) && id == GetCurrentProcessId()) ClipCursor(&g_clip); }
    return g_block != 0;
}
static int dv(void *d) { int i; for (i = 0; i < g_ndv - 1; i++) if (g_dv[i].vt == *(void ***)d) break; return i; }

static HRESULT STDMETHODCALLTYPE h_state(void *d, DWORD cb, void *p)
{
    HRESULT hr = g_dv[dv(d)].st(d, cb, p);
    if (blocked() && SUCCEEDED(hr) && p) {
        if (cb == sizeof(DIMOUSESTATE) || cb == sizeof(DIMOUSESTATE2)) { DIMOUSESTATE *m = p; InterlockedExchangeAdd(&g_dx, m->lX); InterlockedExchangeAdd(&g_dy, m->lY); InterlockedExchangeAdd(&g_dz, m->lZ); memset(p, 0, cb); }
        else if (cb == 256) memset(p, 0, cb); }
    return hr;
}
static HRESULT STDMETHODCALLTYPE h_data(void *d, DWORD cb, DIDEVICEOBJECTDATA *o, DWORD *n, DWORD fl)
{
    HRESULT hr = g_dv[dv(d)].da(d, cb, o, n, fl); DWORD i, k = 0; int j, mouse = 0;
    if (!blocked() || FAILED(hr) || !o || !n) return hr;
    for (j = 0; j < g_nmouse; j++) mouse |= g_mouse[j] == d;
    for (i = 0; i < *n; i++) { DIDEVICEOBJECTDATA *e = (void *)((BYTE *)o + i * cb);
        if (mouse && e->dwOfs < 12) { if (!(fl & DIGDD_PEEK)) InterlockedExchangeAdd(e->dwOfs == 0 ? &g_dx : e->dwOfs == 4 ? &g_dy : &g_dz, (LONG)e->dwData); continue; }
        if (e->dwData & 0x80) continue;                  /* presses stay here, releases go on: no key hangs when the menu closes */
        if (k != i) memcpy((BYTE *)o + k * cb, e, cb);
        k++; }
    *n = k; return hr;
}
static HRESULT STDMETHODCALLTYPE h_cd(void *t, REFGUID g, void **o, LPUNKNOWN u)
{
    HRESULT hr = o_cd(t, g, o, u);
    if (SUCCEEDED(hr) && o && *o) { void **vt = *(void ***)*o; int i; static const GUID sm = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0, 0 } };
        if (!memcmp(g, &sm, 16) && g_nmouse < 4) g_mouse[g_nmouse++] = *o;
        for (i = 0; i < g_ndv && g_dv[i].vt != vt; i++) {}
        if (i == g_ndv && i < 4) { g_dv[i].vt = vt; g_dv[i].st = (PFN_STATE)vt[9]; g_dv[i].da = (PFN_DATA)vt[10]; g_ndv++; slot(vt + 9, (void *)h_state); slot(vt + 10, (void *)h_data); } }
    return hr;
}
static HRESULT WINAPI h_di8(HINSTANCE h, DWORD v, REFIID id, LPVOID *o, LPUNKNOWN u)
{ HRESULT hr = o_di8(h, v, id, o, u); if (SUCCEEDED(hr) && o && *o && !o_cd) { void **vt = *(void ***)*o; o_cd = (void *)vt[3]; slot(vt + 3, (void *)h_cd); } return hr; }
static DWORD WINAPI h_xi(DWORD i, XINPUT_STATE *s)
{
    DWORD r = o_xi(i, s);
    if (i < 4) { static WORD st[4]; static SHORT lx[4], ly[4]; int k, on = !r && s;   /* every pad by itself: the game asks all four */
        st[i] = on ? s->Gamepad.wButtons : 0; lx[i] = on ? s->Gamepad.sThumbLX : 0; ly[i] = on ? s->Gamepad.sThumbLY : 0;
        { WORD b = 0; SHORT x = 0, y = 0; for (k = 0; k < 4; k++) { b |= st[k]; if (abs(lx[k]) > abs(x)) x = lx[k]; if (abs(ly[k]) > abs(y)) y = ly[k]; } g_buttons = b; g_lx = x; g_ly = y; } }
    if (!r && s) {
        if (blocked()) memset(&s->Gamepad, 0, sizeof s->Gamepad); }
    return r;
}
static SHORT WINAPI h_gaks(int k) { return blocked() ? 0 : o_gaks(k); }
static SHORT WINAPI h_gks(int k) { return blocked() ? 0 : o_gks(k); }
static BOOL WINAPI h_scp(int x, int y) { return blocked() ? TRUE : o_scp(x, y); }
static BOOL WINAPI h_gcp(POINT *p) { if (blocked()) { *p = g_frozen; return TRUE; } return o_gcp(p); }
static BOOL WINAPI h_clip(const RECT *r) { if (r) g_clip = *r; g_hasclip = r != NULL; return blocked() ? TRUE : o_clip(r); }
/* Button releases: the game gets those of buttons it saw go down before the window opened (a slider or a map it drags would hang on the mouse), not those of clicks in our window. */
static int button_up(const MSG *m)
{
    static UINT down; UINT b, t = m->message; int up = t == WM_LBUTTONUP || t == WM_RBUTTONUP || t == WM_MBUTTONUP || t == WM_XBUTTONUP;
    switch (t) { case WM_LBUTTONUP: case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: b = 1; break; case WM_RBUTTONUP: case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK: b = 2; break;
        case WM_MBUTTONUP: case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK: b = 4; break; case WM_XBUTTONUP: case WM_XBUTTONDOWN: case WM_XBUTTONDBLCLK: b = 8u << (HIWORD(m->wParam) & 3); break; default: return 0; }
    if (!up) { if (!blocked()) down |= b; return 0; }
    up = (down & b) != 0; down &= ~b; return up;
}
static int swallow(const MSG *m)
{
    if (button_up(m)) return 0;
    if ((m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN || m->message == WM_KEYUP || m->message == WM_SYSKEYUP) && (int)m->wParam == g_key) return 1;
    if (!blocked()) return 0;
    if (m->message == WM_CHAR) { g_ch[g_chw & 31] = (LONG)m->wParam; InterlockedIncrement(&g_chw); return 1; }
    if (m->message == WM_MOUSEWHEEL) { InterlockedExchangeAdd(&g_wheel, GET_WHEEL_DELTA_WPARAM(m->wParam)); g_wheelmsg = 1; return 1; }
    if (m->message == WM_KEYDOWN || (m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST)) return 1;
    return 0;
}
static LRESULT WINAPI h_dma(const MSG *m) { if (m && swallow(m)) return 0; if (m && blocked() && m->message == WM_INPUT) return DefWindowProcA(m->hwnd, m->message, m->wParam, m->lParam); return o_dma(m); }
static LRESULT WINAPI h_dmw(const MSG *m) { if (m && swallow(m)) return 0; if (m && blocked() && m->message == WM_INPUT) return DefWindowProcW(m->hwnd, m->message, m->wParam, m->lParam); return o_dmw(m); }

static void iat(BYTE *b, const char *dll, const char *name, void *fn, void **keep)
{
    void **t = kcd_import(b, dll, name); if (!t) { LOG("input: %s not imported from %s", name, dll); return; }
    *keep = *t; slot(t, fn);
}
void in_hook(BYTE *b)
{
    iat(b, "dinput8.dll", "DirectInput8Create", (void *)h_di8, (void **)&o_di8); iat(b, "xinput9_1_0.dll", "XInputGetState", (void *)h_xi, (void **)&o_xi);
    iat(b, "user32.dll", "GetAsyncKeyState", (void *)h_gaks, (void **)&o_gaks); iat(b, "user32.dll", "GetKeyState", (void *)h_gks, (void **)&o_gks);
    iat(b, "user32.dll", "SetCursorPos", (void *)h_scp, (void **)&o_scp); iat(b, "user32.dll", "GetCursorPos", (void *)h_gcp, (void **)&o_gcp); iat(b, "user32.dll", "ClipCursor", (void *)h_clip, (void **)&o_clip);
    iat(b, "user32.dll", "DispatchMessageA", (void *)h_dma, (void **)&o_dma); iat(b, "user32.dll", "DispatchMessageW", (void *)h_dmw, (void **)&o_dmw);
}
int in_alt(void) { return (GetAsyncKeyState(VK_MENU) & 0x8000) != 0; }      /* Alt+F9 and Alt+F10 are NVIDIA's keys for recording */
int in_poll(HWND w, int key, int pad)
{
    static int was, pwas; int dn, pd, hit = 0, i, fg, front; HWND f = GetForegroundWindow(); DWORD id = 0; fg = f == w; if (f) GetWindowThreadProcessId(f, &id); front = !f || id == GetCurrentProcessId(); g_key = key;
    g_polled = (LONG)GetTickCount(); if (g_open && !g_block) { g_block = 1; ClipCursor(NULL); }
    dn = fg && key && (GetAsyncKeyState(key) & 0x8000); if (dn && !was && !in_alt()) hit = 1; was = dn;
    pd = front && pad && (g_buttons & (XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB)) == (XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB); if (pd && !pwas) hit = 1; pwas = pd;
    if (!g_open && g_block) {       /* closed: the game gets its input back once everything is let go, else it sees the Esc that closed the menu */
        for (i = 1; i < 255; i++) if (GetAsyncKeyState(i) & 0x8000) break;
        if ((i == 255 && !g_buttons) || !fg) { g_block = 0; if (g_hasclip && fg) ClipCursor(&g_clip); } }
    return hit;
}
void in_block(int on) { g_open = on; if (on) { MenuIn m; GetCursorPos(&g_frozen); if (!g_hasclip && GetClipCursor(&g_clip)) { RECT v; v.left = GetSystemMetrics(SM_XVIRTUALSCREEN); v.top = GetSystemMetrics(SM_YVIRTUALSCREEN); v.right = v.left + GetSystemMetrics(SM_CXVIRTUALSCREEN); v.bottom = v.top + GetSystemMetrics(SM_CYVIRTUALSCREEN); g_hasclip = !EqualRect(&v, &g_clip); } g_block = 1; ClipCursor(NULL); in_take(&m); g_chr = g_chw; } }
void in_take(MenuIn *m)
{
    LONG z = InterlockedExchange(&g_dz, 0), w = InterlockedExchange(&g_wheel, 0);
    m->dx = (float)InterlockedExchange(&g_dx, 0); m->dy = (float)InterlockedExchange(&g_dy, 0); m->wheel = (float)(g_wheelmsg ? w : z) / 120.f; m->blocked = g_block; m->pad = (UINT)g_buttons; m->lx = g_lx; m->ly = g_ly;
}
int in_char(void) { LONG r = g_chr; if (r == g_chw) return 0; g_chr = r + 1; return (int)g_ch[r & 31]; }
