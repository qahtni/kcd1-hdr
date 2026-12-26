/* KCDHDR: native HDR for Kingdom Come: Deliverance 1 (ASI plugin, D3D11). 
 *
 * The game renders in 16-bit HDR; its last HDR pass (HDRFinalScenePS) squeezes that into 0..1 and writes 8-bit targets from there on.
 *  - The tone map pixel shader is swapped for ours (shaders/tonemap.hlsl), found by its checksum.
 *  - From that pass to Present every 8-bit target the game binds is replaced by a 16-bit float twin of the same size ("shadow"): views and
 *    copies are redirected in the immediate context. The game's own textures and their use as G-buffer stay as they are.
 *  - The game gets a swap chain object of ours: its back buffer is an ordinary texture; Present converts scene + UI to HDR10 (present.hlsl).
 * No address of the game's code is used. */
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
#define VER "BETA 1"
static WCHAR g_dir[MAX_PATH];
static CRITICAL_SECTION g_cs;

static void wpath(WCHAR *o, const WCHAR *leaf) { lstrcpyW(o, g_dir); lstrcatW(o, L"\\"); lstrcatW(o, leaf); }
void LOG(const char *f, ...)
{
    WCHAR p[MAX_PATH + 40]; FILE *o; va_list a; SYSTEMTIME t;
    EnterCriticalSection(&g_cs);
    wpath(p, L"KCDHDR.log"); o = _wfopen(p, L"ab");
    if (o) { GetLocalTime(&t); fprintf(o, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds); va_start(a, f); vfprintf(o, f, a); va_end(a); fputs("\r\n", o); fclose(o); }
    LeaveCriticalSection(&g_cs);
}

/* ---- pixel shaders the game created ---- */
typedef struct { void *ps; UINT64 h; BYTE *code; UINT len; int used, tone; } PsRec;
#define NPS 16384
static PsRec g_ps[NPS]; static volatile LONG g_nps;
static UINT ph(void *p) { return (UINT)(((ULONG_PTR)p >> 4) * 2654435761u) & (NPS - 1); }
static PsRec *ps_find(void *p) { UINT i = ph(p), n; for (n = 0; n < NPS && g_ps[i].ps; n++, i = (i + 1) & (NPS - 1)) if (g_ps[i].ps == p) return &g_ps[i]; return NULL; }
/* the game's shaders we have HDR versions of, by the first 8 bytes of their DXBC checksum (game 1.9.8 shader cache; tools/fxcb_extract.py) */
#define SH(n) sh_##n, sizeof sh_##n
static struct { UINT64 h; const void *code; SIZE_T len; int tone; ID3D11PixelShader *ps; } REPL[] = {
    { 0xc094afe5fb2118eaull, SH(tone), 1, NULL }, { 0x8c3183bcb6eab479ull, SH(tone_luma), 1, NULL }, { 0xe6e72f4654b32845ull, SH(tone_nochart), 1, NULL }, { 0x2e44e5df57f286afull, SH(tone_legacy), 1, NULL },
    { 0x69333b54ffa2c0aeull, SH(taa1), 0, NULL }, { 0x1db8dafeffdec760ull, SH(taa2), 0, NULL }, { 0x4561b6e3e84aed47ull, SH(sharpen), 0, NULL }, { 0xa2c76b125fa2422cull, SH(lens), 0, NULL }, { 0x2e1d7bc4b00869e0ull, SH(stretch), 0, NULL } };
#define NREPL ((int)(sizeof REPL / sizeof REPL[0]))
/* the game's menu and HUD pixel shaders (Scaleform.cfx, all 11) */
static const UINT64 UIPS[] = { 0xdc0885f5b2bcc7fcull, 0x3682373caba3a3ceull, 0x84e767404338a855ull, 0x3fe2cd6b61a48178ull, 0xc14408881e5d7b74ull, 0xe5dc46146d5fbcccull, 0xc4160c10cac279c0ull, 0xeb66d24435f68468ull, 0x7a8fb8a4795d995bull, 0xaad319c44ef60049ull, 0xe69315e18b8d54f6ull };
#define IS_UI (-2)
static struct { void *ps; int k; ID3D11PixelShader *sat; } g_tone[48]; static volatile int g_ntone;   /* the game's objects of these; k = index in REPL, -1 = a tone map we do not know */
static int has(const BYTE *b, SIZE_T n, const char *s) { SIZE_T l = strlen(s), i; for (i = 0; i + l <= n; i++) if (b[i] == (BYTE)*s && !memcmp(b + i, s, l)) return 1; return 0; }
static ID3D11PixelShader *ui_sat(const void *code, SIZE_T len);
static void ps_add(void *p, const void *code, SIZE_T len)
{
    UINT i = ph(p), n; EnterCriticalSection(&g_cs);
    for (n = 0; n < NPS && g_ps[i].ps && g_ps[i].ps != p; n++) i = (i + 1) & (NPS - 1);
    if (n < NPS - 1) { free(g_ps[i].code); g_ps[i].code = malloc(len); memcpy(g_ps[i].code, code, len); g_ps[i].len = (UINT)len; g_ps[i].h = *(const UINT64 *)((const BYTE *)code + 4); g_ps[i].used = 0; g_ps[i].tone = has(code, len, "HDRFilmCurve"); { int k; UINT64 h = _byteswap_uint64(g_ps[i].h); for (k = NREPL - 1; k >= 0 && REPL[k].h != h; k--) {} if (k < 0) { UINT u; for (u = 0; u < sizeof UIPS / 8; u++) if (UIPS[u] == h) k = IS_UI; } if ((k != -1 || g_ps[i].tone) && g_ntone < 48) { g_tone[g_ntone].ps = p; g_tone[g_ntone].k = k; if (k == IS_UI) { static int sat, bad; if ((g_tone[g_ntone].sat = ui_sat(code, len)) != NULL) sat++; else bad++; if (sat + bad == 1 || sat + bad == 11 || !g_tone[g_ntone].sat) LOG("menu shaders with a limit: %d, without: %d", sat, bad); } g_ntone++; if (k != IS_UI) LOG("%s %016llx, %u bytes: %s", g_ps[i].tone ? "tone map" : "post shader", h, (UINT)len, k >= 0 ? "HDR version ready" : "NO HDR version"); } } g_ps[i].ps = p; g_nps++; }
    LeaveCriticalSection(&g_cs);
}


/* ---- settings (KCDHDR.ini, [HDR]) ---- */
Cfg C;
static float inif(const WCHAR *k, float d) { WCHAR p[MAX_PATH + 40], b[64]; wpath(p, L"KCDHDR.ini"); GetPrivateProfileStringW(L"HDR", k, L"", b, 64, p); return b[0] ? (float)_wtof(b) : d; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static const struct { const char *n; int vk; } KEYS[] = { { "None", 0 }, { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT }, { "Pause", VK_PAUSE }, { "ScrollLock", VK_SCROLL } };
const char *key_name(int vk) { static char b[8]; UINT i; if (vk >= VK_F1 && vk <= VK_F24) { sprintf(b, "F%d", vk - VK_F1 + 1); return b; } for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) if (KEYS[i].vk == vk) return KEYS[i].n; sprintf(b, "0x%02X", vk & 255); return b; }
static int key_read(const WCHAR *name, const WCHAR *def, int vk)
{
    WCHAR p[MAX_PATH + 40], w[32]; char b[32]; UINT i; wpath(p, L"KCDHDR.ini"); GetPrivateProfileStringW(L"HDR", name, def, w, 32, p); for (i = 0; w[i] && i < 31; i++) b[i] = (char)w[i];
    b[i] = 0; if ((b[0] == 'F' || b[0] == 'f') && atoi(b + 1) >= 1 && atoi(b + 1) <= 24) return VK_F1 + atoi(b + 1) - 1;
    for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) if (!_stricmp(b, KEYS[i].n)) return KEYS[i].vk;
    if (b[0] == '0' && (b[1] | 32) == 'x') { long v = strtol(b, NULL, 16); if (v > 0 && v < 255) return (int)v; }
    LOG("%ls = %s is not a key this mod knows, %ls taken", name, b, def); return vk;
}
static void cfg_load(void)
{
    C.on = (int)inif(L"Enabled", 1); C.force = (int)inif(L"Force", 0); C.debug = (int)inif(L"Debug", 0); C.key = key_read(L"MenuKey", L"F10", VK_F10); C.cmp = key_read(L"CompareKey", L"F9", VK_F9); C.pad = (int)inif(L"MenuPad", 1); C.hint = (int)inif(L"Hint", 1);
    C.paper = clampf(inif(L"PaperWhite", 205), 60, 1000); C.ui = inif(L"UIBrightness", 100); C.ui = C.ui <= 0 ? 100 : clampf(C.ui, 20, 150); C.peak = clampf(inif(L"PeakBrightness", 0), 0, 10000);
    C.start = clampf(inif(L"HighlightStart", 0.3f), 0.05f, 0.95f); C.high = clampf(inif(L"Highlights", 1), 0, 1.5f); C.g22 = (int)inif(L"Gamma22", 1);
    C.hcol = clampf(inif(L"HighlightColor", 0.7f), 0, 1); C.wide = clampf(inif(L"WideColor", 1), 0, 1); C.glow = clampf(inif(L"Glow", 0.75f), 0, 2);
}
void cfg_defaults(void) { C.paper = 205; C.ui = 100; C.peak = 0; C.start = 0.3f; C.high = 1; C.hcol = 0.7f; C.wide = 1; C.glow = 0.75f; C.g22 = 1; C.mode = 0; }
void cfg_save(void)
{
    WCHAR p[MAX_PATH + 40], b[32]; int ok = 1; wpath(p, L"KCDHDR.ini");
#define SAVE(k, f, v) swprintf(b, 32, f, v); ok &= WritePrivateProfileStringW(L"HDR", k, b, p) != 0
    SAVE(L"PaperWhite", L"%.0f", C.paper); SAVE(L"UIBrightness", L"%.0f", C.ui); SAVE(L"PeakBrightness", L"%.0f", C.peak); SAVE(L"HighlightStart", L"%.2f", C.start); SAVE(L"Highlights", L"%.2f", C.high); SAVE(L"HighlightColor", L"%.2f", C.hcol); SAVE(L"WideColor", L"%.2f", C.wide); SAVE(L"Glow", L"%.2f", C.glow); SAVE(L"Gamma22", L"%d", C.g22); SAVE(L"Hint", L"%d", C.hint == 1);
    LOG("settings %s: paper white %.0f, UI %.0f %%, peak %.0f, highlights from %.2f x %.2f, colour %.2f, wide %.2f, glow %.2f, gamma 2.2 %d", ok ? "saved" : "NOT SAVED (no right to write KCDHDR.ini)", C.paper, C.ui, C.peak, C.start, C.high, C.hcol, C.wide, C.glow, C.g22);
}

/* ---- context: the object gets a vtable of ours. Entries we do not take jump through the runtime's own table, which it rewrites all the time. ---- */
static ID3D11DeviceContextVtbl *OV; static ID3D11DeviceVtbl OD; static ID3D11DeviceContext *g_ctx; static ID3D11DeviceContext1 *g_ctx1; static ID3D11Device *g_dev;
static UINT g_frame; static ID3D11Resource *g_bbres; static int g_active, g_phase, g_stock;         /* HDR10 output on / between tone map and Present / A-B test: keep the stock tone map */
static ID3DDeviceContextState *g_state; static ID3D11VertexShader *g_vs; static ID3D11PixelShader *g_ps_out, *g_ps_copy, *g_ps_ui, *g_ps_back, *g_ps_hold; static ID3D11ShaderResourceView *g_t1; static ID3D11Buffer *g_cb;
static struct { UINT redir, srv, copies, inits, denied, held; } g_st;

typedef struct Shadow { const IUnknownVtbl *v; LONG ref; ID3D11Resource *of; ID3D11Texture2D *tex; ID3D11RenderTargetView *rtv, *ortv; ID3D11ShaderResourceView *srv, *osrv; UINT w, h; int valid, hold; } Shadow;   /* ortv: the game's view of its texture, kept until the end of the frame */
#define NSH 48
static Shadow *g_sh[NSH]; static int g_nsh; static UINT g_tw, g_th, g_bw, g_bh;
DEFINE_GUID(GUID_SHADOW, 0x5c1f0f2b, 0x9a35, 0x4d1c, 0x8e, 0x21, 0x4b, 0x43, 0x44, 0x48, 0x44, 0x52);
#define REL(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)
static HRESULT STDMETHODCALLTYPE sh_qi(IUnknown *t, REFIID id, void **o) { if (IsEqualGUID(id, &IID_IUnknown)) { *o = t; IUnknown_AddRef(t); return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE sh_add(IUnknown *t) { return InterlockedIncrement(&((Shadow *)t)->ref); }
static ULONG STDMETHODCALLTYPE sh_rel(IUnknown *t)      /* last reference = the game's texture died */
{
    Shadow *s = (Shadow *)t; LONG n = InterlockedDecrement(&s->ref); int i;
    if (!n) { for (i = 0; i < g_nsh; i++) if (g_sh[i] == s) { g_sh[i] = g_sh[--g_nsh]; break; } REL(s->rtv); REL(s->srv); REL(s->osrv); REL(s->tex); free(s); }
    return n;
}
static const IUnknownVtbl SHV = { sh_qi, sh_add, sh_rel };
static Shadow *sh_find(ID3D11Resource *r) { int i; for (i = 0; i < g_nsh; i++) if (g_sh[i]->of == r) return g_sh[i]; return NULL; }
static int fits(UINT w, UINT h, UINT a, UINT b) { UINT k; for (k = 1; k <= 8; k *= 2) if (w == a / k && h == b / k) return 1; return 0; }
static Shadow *sh_get(ID3D11Resource *r)
{
    Shadow *s = sh_find(r); D3D11_RESOURCE_DIMENSION dim; D3D11_TEXTURE2D_DESC d; D3D11_SHADER_RESOURCE_VIEW_DESC v; HRESULT hr;
    if (s) return s;
    ID3D11Resource_GetType(r, &dim); if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D) return NULL;
    ID3D11Texture2D_GetDesc((ID3D11Texture2D *)r, &d);
    if (d.Format < DXGI_FORMAT_R8G8B8A8_TYPELESS || d.Format > DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || d.MipLevels != 1 || d.ArraySize != 1 || d.SampleDesc.Count != 1 || !(d.BindFlags & D3D11_BIND_SHADER_RESOURCE)) return NULL;
    if (!fits(d.Width, d.Height, g_tw, g_th) && !fits(d.Width, d.Height, g_bw, g_bh)) return NULL;
    if (g_nsh >= NSH) { g_st.denied++; return NULL; }
    s = calloc(1, sizeof *s); s->v = &SHV; s->ref = 1; s->of = r; s->w = d.Width; s->h = d.Height;
    memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
    hr = OD.CreateShaderResourceView(g_dev, r, &v, &s->osrv);
    d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; d.Usage = D3D11_USAGE_DEFAULT; d.CPUAccessFlags = 0; d.MiscFlags = 0;
    if (SUCCEEDED(hr)) hr = OD.CreateTexture2D(g_dev, &d, NULL, &s->tex);
    if (SUCCEEDED(hr)) hr = OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)s->tex, NULL, &s->rtv);
    if (SUCCEEDED(hr)) hr = OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)s->tex, NULL, &s->srv);
    REL(s->osrv);   /* made again when needed: a view keeps the game's texture alive */
    LOG("16-bit twin %d: %ux%u for %p, hr %lx", g_nsh, d.Width, d.Height, (void *)r, hr);
    if (FAILED(hr)) { REL(s->rtv); REL(s->srv); REL(s->tex); free(s); return NULL; }
    g_sh[g_nsh++] = s; ID3D11Resource_SetPrivateDataInterface(r, &GUID_SHADOW, (IUnknown *)s); IUnknown_Release((IUnknown *)s);
    return s;
}

/* ---- own full-screen passes, with a device state of our own ---- */
typedef struct { float paper, peak, scale, g22, start, high, mode, seed, sdr, pattern, scene, hcol, wide, glow, unused[2]; } CB;   /* 64 bytes, as in common.hlsli */
static int g_wine, g_guess; static UINT g_np;   /* Wine/Proton; the display tells no peak; presents since the last new output */
static float g_peak = 1000; static int g_hdr, g_menu, g_pattern, g_uips, g_scaled, g_seen3d;   /* output is HDR10 now / menu open / test picture */
static void cb_update(void)
{
    D3D11_MAPPED_SUBRESOURCE m; CB *b;
    if (FAILED(OV->Map(g_ctx, (ID3D11Resource *)g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    b = m.pData; b->scene = C.paper; b->scale = 100 / C.ui; b->paper = g_scaled ? C.paper * C.ui / 100 : C.paper; b->peak = C.peak > 0 ? C.peak : g_peak; if (b->peak < C.paper * 1.2f) b->peak = C.paper * 1.2f; b->g22 = (float)C.g22; b->start = C.start; b->high = C.high; b->hcol = C.hcol; b->wide = g_stock ? 0 : C.wide; b->glow = C.glow; b->mode = (float)C.mode; b->seed = (float)(g_frame & 63); b->sdr = (float)!g_hdr; b->pattern = (float)(g_menu ? g_pattern : 0);
    OV->Unmap(g_ctx, (ID3D11Resource *)g_cb, 0);
}
/* our own drawing state around a pass. No state objects (CrossOver's D3DMetal has none): keep by hand what our passes and ImGui touch. */
#define NSRV 32
typedef struct { ID3DDeviceContextState *st; ID3D11RenderTargetView *rt[8]; ID3D11DepthStencilView *ds; ID3D11ShaderResourceView *sr[NSRV]; ID3D11Buffer *cb; D3D11_VIEWPORT vp[16]; D3D11_RECT sc[16]; UINT nvp, nsc, sm, sref; ID3D11RasterizerState *rs; ID3D11BlendState *bl; float bf[4]; ID3D11DepthStencilState *dss; ID3D11InputLayout *il; D3D11_PRIMITIVE_TOPOLOGY top; ID3D11VertexShader *vs; ID3D11HullShader *hs; ID3D11DomainShader *dom; ID3D11GeometryShader *gs; ID3D11PixelShader *ps; ID3D11Predicate *pr; BOOL prv; } Own;
static void own_begin(Own *o)
{
    ID3D11ShaderResourceView *no[NSRV]; float one[4] = { 1, 1, 1, 1 }; memset(o, 0, sizeof *o);
    if (g_state) { ID3D11DeviceContext1_SwapDeviceContextState(g_ctx1, g_state, &o->st); return; }
    OV->OMGetRenderTargets(g_ctx, 8, o->rt, &o->ds); OV->PSGetShaderResources(g_ctx, 0, NSRV, o->sr); OV->PSGetConstantBuffers(g_ctx, 13, 1, &o->cb);
    o->nvp = o->nsc = 16; OV->RSGetViewports(g_ctx, &o->nvp, o->vp); OV->RSGetScissorRects(g_ctx, &o->nsc, o->sc); OV->RSGetState(g_ctx, &o->rs);
    OV->OMGetBlendState(g_ctx, &o->bl, o->bf, &o->sm); OV->OMGetDepthStencilState(g_ctx, &o->dss, &o->sref); OV->IAGetInputLayout(g_ctx, &o->il); OV->IAGetPrimitiveTopology(g_ctx, &o->top);
    OV->VSGetShader(g_ctx, &o->vs, NULL, NULL); OV->HSGetShader(g_ctx, &o->hs, NULL, NULL); OV->DSGetShader(g_ctx, &o->dom, NULL, NULL); OV->GSGetShader(g_ctx, &o->gs, NULL, NULL); OV->PSGetShader(g_ctx, &o->ps, NULL, NULL);
    OV->GetPredication(g_ctx, &o->pr, &o->prv);
    memset(no, 0, sizeof no); OV->PSSetShaderResources(g_ctx, 0, NSRV, no); OV->RSSetState(g_ctx, NULL); OV->OMSetBlendState(g_ctx, NULL, one, 0xffffffff); OV->OMSetDepthStencilState(g_ctx, NULL, 0); OV->IASetInputLayout(g_ctx, NULL);
    OV->HSSetShader(g_ctx, NULL, NULL, 0); OV->DSSetShader(g_ctx, NULL, NULL, 0); OV->GSSetShader(g_ctx, NULL, NULL, 0); if (o->pr) OV->SetPredication(g_ctx, NULL, 0);
}
static void own_end(Own *o)
{
    ID3D11ShaderResourceView *no = NULL; int i;
    if (g_state) { ID3D11DeviceContext1_SwapDeviceContextState(g_ctx1, o->st, NULL); REL(o->st); return; }
    OV->PSSetShaderResources(g_ctx, 0, 1, &no); OV->OMSetRenderTargets(g_ctx, 8, o->rt, o->ds); OV->PSSetShaderResources(g_ctx, 0, NSRV, o->sr); OV->PSSetConstantBuffers(g_ctx, 13, 1, &o->cb);
    if (o->nvp) OV->RSSetViewports(g_ctx, o->nvp, o->vp); if (o->nsc) OV->RSSetScissorRects(g_ctx, o->nsc, o->sc); OV->RSSetState(g_ctx, o->rs);
    OV->OMSetBlendState(g_ctx, o->bl, o->bf, o->sm); OV->OMSetDepthStencilState(g_ctx, o->dss, o->sref); OV->IASetInputLayout(g_ctx, o->il); OV->IASetPrimitiveTopology(g_ctx, o->top);
    OV->VSSetShader(g_ctx, o->vs, NULL, 0); OV->HSSetShader(g_ctx, o->hs, NULL, 0); OV->DSSetShader(g_ctx, o->dom, NULL, 0); OV->GSSetShader(g_ctx, o->gs, NULL, 0); OV->PSSetShader(g_ctx, o->ps, NULL, 0);
    if (o->pr) OV->SetPredication(g_ctx, o->pr, o->prv);
    for (i = 0; i < 8; i++) REL(o->rt[i]); for (i = 0; i < NSRV; i++) REL(o->sr[i]);
    REL(o->ds); REL(o->cb); REL(o->rs); REL(o->bl); REL(o->dss); REL(o->il); REL(o->vs); REL(o->hs); REL(o->dom); REL(o->gs); REL(o->ps); REL(o->pr);
}
static void pass(ID3D11RenderTargetView *rtv, ID3D11ShaderResourceView *srv, ID3D11PixelShader *ps, UINT w, UINT h)
{
    Own own; D3D11_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 }; ID3D11ShaderResourceView *no[2] = { NULL, NULL }, *in[2] = { srv, g_t1 }; ID3D11RenderTargetView *nr = NULL;
    own_begin(&own);
    OV->OMSetRenderTargets(g_ctx, 1, &rtv, NULL); OV->RSSetViewports(g_ctx, 1, &vp); OV->IASetPrimitiveTopology(g_ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    OV->VSSetShader(g_ctx, g_vs, NULL, 0); OV->PSSetShader(g_ctx, ps, NULL, 0); OV->PSSetShaderResources(g_ctx, 0, 2, in); OV->PSSetConstantBuffers(g_ctx, 13, 1, &g_cb);
    OV->Draw(g_ctx, 3, 0);
    OV->PSSetShaderResources(g_ctx, 0, 2, no); OV->OMSetRenderTargets(g_ctx, 1, &nr, NULL);
    own_end(&own);
}
static void sh_init(Shadow *s)   /* the twin takes over the 8-bit content */
{
    D3D11_SHADER_RESOURCE_VIEW_DESC v; ID3D11ShaderResourceView *o = NULL; memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
    if (SUCCEEDED(OD.CreateShaderResourceView(g_dev, s->of, &v, &o))) { pass(s->rtv, o, g_ps_copy, s->w, s->h); REL(o); }
    g_st.inits++;
}

/* ---- trace (Debug = 1, command "trace") ---- */
static FILE *g_tr; static int g_nosat, g_nohold, g_want; static UINT g_ndraw; static void *g_curps;
static void T(const char *f, ...) { va_list a; if (!g_tr) return; va_start(a, f); vfprintf(g_tr, f, a); va_end(a); fputc('\n', g_tr); }
static const char *fmtn(UINT f) { static char b[4][16]; static int i; switch (f) { case 10: return "RGBA16F"; case 24: return "R10G10B10A2"; case 26: return "R11G11B10F"; case 27: return "RGBA8_TL"; case 28: return "RGBA8"; case 29: return "RGBA8_SRGB"; case 87: return "BGRA8"; } i = (i + 1) & 3; sprintf(b[i], "fmt%u", f); return b[i]; }
static void resname(ID3D11Resource *r, char *o, UINT vf)
{
    D3D11_RESOURCE_DIMENSION d; D3D11_TEXTURE2D_DESC t; ID3D11Resource_GetType(r, &d);
    if (d != D3D11_RESOURCE_DIMENSION_TEXTURE2D) { sprintf(o, "%p(dim%d)", (void *)r, d); return; }
    ID3D11Texture2D_GetDesc((ID3D11Texture2D *)r, &t);
    sprintf(o, "%p(%ux%u m%u a%u %s/%s%s)", (void *)r, t.Width, t.Height, t.MipLevels, t.ArraySize, fmtn(t.Format), fmtn(vf), t.BindFlags & D3D11_BIND_RENDER_TARGET ? " RT" : "");
}
static void flush_draws(void) { if (g_ndraw) { T("  draws %u", g_ndraw); g_ndraw = 0; } }


static void trt(const char *w, UINT n, ID3D11RenderTargetView *const *v, ID3D11DepthStencilView *ds)
{
    UINT i; char b[200]; flush_draws(); T("%s n=%u ds=%d", w, n, ds != NULL);
    for (i = 0; i < n && v; i++) if (v[i]) { D3D11_RENDER_TARGET_VIEW_DESC d; ID3D11Resource *r; ID3D11RenderTargetView_GetDesc(v[i], &d); ID3D11RenderTargetView_GetResource(v[i], &r); resname(r, b, d.Format); T("  rt%u %s", i, b); ID3D11Resource_Release(r); }
}
static void tsrv(const char *w, UINT s, UINT n, ID3D11ShaderResourceView *const *v)
{
    UINT i; char b[200];
    for (i = 0; i < n; i++) if (v[i]) { D3D11_SHADER_RESOURCE_VIEW_DESC d; ID3D11Resource *r; ID3D11ShaderResourceView_GetDesc(v[i], &d); ID3D11ShaderResourceView_GetResource(v[i], &r);
        if (d.ViewDimension == D3D11_SRV_DIMENSION_TEXTURE2D) { D3D11_TEXTURE2D_DESC t; ID3D11Texture2D_GetDesc((ID3D11Texture2D *)r, &t); if (t.BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_UNORDERED_ACCESS)) { resname(r, b, d.Format); flush_draws(); T("%s t%u %s", w, s + i, b); } }
        ID3D11Resource_Release(r); }
}

/* ---- hooks ---- */
static UINT rt_redirect(UINT n, ID3D11RenderTargetView *const *v, ID3D11RenderTargetView **o, int skip0)
{
    UINT i, k = 0; ID3D11Resource *r; Shadow *s;
    for (i = 0; i < n; i++) {
        o[i] = v[i]; if (!v[i]) continue;
        ID3D11RenderTargetView_GetResource(v[i], &r); ID3D11Resource_Release(r);
        if (g_phase) { s = sh_get(r); if (s) { if (!s->valid) { s->valid = 1; if (!(skip0 && i == 0)) sh_init(s); } o[i] = s->rtv; k++; if (s->ortv != v[i]) { ID3D11RenderTargetView_AddRef(v[i]); REL(s->ortv); s->ortv = v[i]; } } }
        else if ((s = sh_find(r))) s->valid = 0;
    }
    g_st.redir += k; return k;
}
/* End of the frame: a twin that is still bound as target gives way to the game's own view. The game does not set its target again when nothing changed
 * (loading screens draw on into the last frame's target). Asked from the device: the DLSS mod reads the bound target and sets it again by itself. */
static void own_rt_back(void)
{
    ID3D11RenderTargetView *v[8], *old[NSH]; ID3D11DepthStencilView *ds = NULL; ID3D11Resource *r; int i, j, n = 0, k = 0;
    OV->OMGetRenderTargets(g_ctx, 8, v, &ds);
    for (i = 0; i < 8; i++) if (v[i]) { ID3D11RenderTargetView_GetResource(v[i], &r); ID3D11Resource_Release(r);
        for (j = 0; j < g_nsh; j++) if ((ID3D11Resource *)g_sh[j]->tex == r && g_sh[j]->ortv) { ID3D11RenderTargetView_AddRef(g_sh[j]->ortv); ID3D11RenderTargetView_Release(v[i]); v[i] = g_sh[j]->ortv; n++; break; } }
    if (n) OV->OMSetRenderTargets(g_ctx, 8, v, ds);
    for (i = 0; i < 8; i++) REL(v[i]); REL(ds);
    for (j = 0; j < g_nsh; j++) if (g_sh[j]->ortv) { old[k++] = g_sh[j]->ortv; g_sh[j]->ortv = NULL; }
    while (k) { k--; REL(old[k]); }   /* last: a view may be the last thing that keeps the game's texture, and with it the twin's entry */
}
static void STDMETHODCALLTYPE h_OMSetRenderTargets(ID3D11DeviceContext *c, UINT n, ID3D11RenderTargetView *const *v, ID3D11DepthStencilView *ds)
{
    ID3D11RenderTargetView *o[8];
    if (g_tr) trt("OMRT", n, v, ds);
    if (g_active && v && n && n <= 8 && (g_phase || g_nsh)) { rt_redirect(n, v, o, 0); OV->OMSetRenderTargets(c, n, o, ds); return; }
    OV->OMSetRenderTargets(c, n, v, ds);
}
static void STDMETHODCALLTYPE h_OMSetRTUAV(ID3D11DeviceContext *c, UINT n, ID3D11RenderTargetView *const *v, ID3D11DepthStencilView *ds, UINT s, UINT m, ID3D11UnorderedAccessView *const *u, const UINT *k)
{
    ID3D11RenderTargetView *o[8];
    if (g_tr) trt("OMRTUAV", n == D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL ? 0 : n, v, ds);
    if (g_active && v && n && n <= 8 && (g_phase || g_nsh)) { rt_redirect(n, v, o, 0); OV->OMSetRenderTargetsAndUnorderedAccessViews(c, n, o, ds, s, m, u, k); return; }
    OV->OMSetRenderTargetsAndUnorderedAccessViews(c, n, v, ds, s, m, u, k);
}
/* Debug=1: GPU time from the tone map to the end of our last pass, for stock and HDR alike (printed by "stat") */
static struct { ID3D11Query *dj, *a, *b; int st; } g_q[8]; static UINT g_qi; static double g_qsum; static UINT g_qn;
static void gpu_mark(int end)
{
    UINT i = g_qi & 7; D3D11_QUERY_DESC d = { D3D11_QUERY_TIMESTAMP, 0 }, j = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 }; if (!C.debug) return;
    if (!end) { D3D11_QUERY_DATA_TIMESTAMP_DISJOINT x; UINT64 a, b;
        if (g_q[i].st == 2) { if (OV->GetData(g_ctx, (ID3D11Asynchronous *)g_q[i].dj, &x, sizeof x, D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK || OV->GetData(g_ctx, (ID3D11Asynchronous *)g_q[i].a, &a, 8, 1) != S_OK || OV->GetData(g_ctx, (ID3D11Asynchronous *)g_q[i].b, &b, 8, 1) != S_OK) return; if (!x.Disjoint && b > a) { g_qsum += (double)(b - a) * 1000 / (double)x.Frequency; g_qn++; } g_q[i].st = 0; }
        if (g_q[i].st) return;
        if (!g_q[i].dj && (FAILED(ID3D11Device_CreateQuery(g_dev, &j, &g_q[i].dj)) || FAILED(ID3D11Device_CreateQuery(g_dev, &d, &g_q[i].a)) || FAILED(ID3D11Device_CreateQuery(g_dev, &d, &g_q[i].b)))) return;
        OV->Begin(g_ctx, (ID3D11Asynchronous *)g_q[i].dj); OV->End(g_ctx, (ID3D11Asynchronous *)g_q[i].a); g_q[i].st = 1; }
    else if (g_q[i].st == 1) { OV->End(g_ctx, (ID3D11Asynchronous *)g_q[i].b); OV->End(g_ctx, (ID3D11Asynchronous *)g_q[i].dj); g_q[i].st = 2; g_qi++; }
}
static void phase_start(ID3D11DeviceContext *c)
{
    ID3D11RenderTargetView *v[1] = { NULL }, *o[1]; ID3D11DepthStencilView *ds = NULL; ID3D11Resource *r; D3D11_TEXTURE2D_DESC d; D3D11_RESOURCE_DIMENSION dim;
    OV->OMGetRenderTargets(c, 1, v, &ds);
    if (v[0]) {
        ID3D11RenderTargetView_GetResource(v[0], &r); ID3D11Resource_GetType(r, &dim);
        if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) { ID3D11Texture2D_GetDesc((ID3D11Texture2D *)r, &d);
            if (d.Width != g_tw || d.Height != g_th) { LOG("tone map target %ux%u format %u, screen %ux%u", d.Width, d.Height, d.Format, g_bw, g_bh); g_tw = d.Width; g_th = d.Height; } }
        ID3D11Resource_Release(r);
        g_phase = 1;
        if (rt_redirect(1, v, o, 1)) { OV->OMSetRenderTargets(c, 1, o, ds); cb_update(); OV->PSSetConstantBuffers(c, 13, 1, &g_cb); }
        else { static int n; g_phase = 0; if (n++ < 5) LOG("tone map target not taken over: this frame stays SDR"); }
    }
    REL(v[0]); REL(ds);
}
static void STDMETHODCALLTYPE h_PSSetShader(ID3D11DeviceContext *c, ID3D11PixelShader *s, ID3D11ClassInstance *const *ci, UINT n)
{
    if (g_tr && s != g_curps) { PsRec *r = ps_find(s); flush_draws(); if (r) r->used = 1; T("PS %016llx", r ? _byteswap_uint64(r->h) : 0ull); }
    g_curps = s;
    g_uips = 0;
    if (g_active && s) { int i, k; for (i = 0; i < g_ntone; i++) if (g_tone[i].ps == s) {
        k = g_tone[i].k; if (k == IS_UI) { g_uips = 1; if (g_phase && g_tone[i].sat && !g_nosat) { OV->PSSetShader(c, g_tone[i].sat, NULL, 0); return; } break; }
        g_seen3d = 1; { Shadow *b = sh_find(g_bbres); if (b) b->hold = 0; } if (k < 0) { static int w; if (w++ < 3) LOG("unknown tone map in use: this frame stays SDR"); break; }
        if (REPL[k].tone && !g_phase) gpu_mark(0);
        if (REPL[k].tone && !g_phase && g_hdr && !g_stock) phase_start(c);
        if (g_phase) { OV->PSSetShader(c, REPL[k].ps, NULL, 0); return; }
        break; } }
    OV->PSSetShader(c, s, ci, n);
}
static void STDMETHODCALLTYPE h_PSSetSRV(ID3D11DeviceContext *c, UINT s, UINT n, ID3D11ShaderResourceView *const *v)
{
    if (g_tr) tsrv("PSSRV", s, n, v);
    if (g_active && g_nsh && v && n && n <= 128) {
        ID3D11ShaderResourceView *o[128]; UINT i, k = 0; int j, any = 0;
        for (j = 0; j < g_nsh; j++) any |= g_sh[j]->valid;
        if (any) { for (i = 0; i < n; i++) { ID3D11Resource *r; Shadow *h; o[i] = v[i]; if (!v[i]) continue; ID3D11ShaderResourceView_GetResource(v[i], &r); ID3D11Resource_Release(r); h = sh_find(r); if (h && h->valid) { o[i] = h->srv; k++; if (g_tr) T("   -> twin %ux%u", h->w, h->h); } }
            if (k) { g_st.srv += k; OV->PSSetShaderResources(c, s, n, o); return; } }
    }
    OV->PSSetShaderResources(c, s, n, v);
}
static void STDMETHODCALLTYPE h_CSSetSRV(ID3D11DeviceContext *c, UINT s, UINT n, ID3D11ShaderResourceView *const *v) { if (g_tr) tsrv("CSSRV", s, n, v); OV->CSSetShaderResources(c, s, n, v); }
/* the twins' part of a copy. 1 = the copy is done */
static int copy_twins(ID3D11Resource *d, ID3D11Resource *s, UINT x, UINT y, const D3D11_BOX *bx, int part)
{
    Shadow *a, *b; if (!g_active || !g_nsh) return 0;
    a = sh_find(s);
    if (a && a->valid) { b = sh_get(d); if (!b) { static int n; if (n++ < 5) { char t[200]; resname(d, t, 0); LOG("copy of an HDR picture into %s: not taken over", t); } return 0; }
        if (part && !b->valid) sh_init(b);
        b->valid = 1; g_st.copies++; if (part) OV->CopySubresourceRegion(g_ctx, (ID3D11Resource *)b->tex, 0, x, y, 0, (ID3D11Resource *)a->tex, 0, bx); else OV->CopyResource(g_ctx, (ID3D11Resource *)b->tex, (ID3D11Resource *)a->tex);
        return 1; }
    b = sh_find(d); if (b) b->valid = 0;
    return 0;
}
static void STDMETHODCALLTYPE h_CopyResource(ID3D11DeviceContext *c, ID3D11Resource *d, ID3D11Resource *s)
{
    if (g_tr) { char a[200], b[200]; resname(d, a, 0); resname(s, b, 0); flush_draws(); T("CopyResource %s <- %s", a, b); }
    if (!copy_twins(d, s, 0, 0, NULL, 0)) OV->CopyResource(c, d, s);
}
static void STDMETHODCALLTYPE h_CopySub(ID3D11DeviceContext *c, ID3D11Resource *d, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource *s, UINT ss, const D3D11_BOX *bx)
{
    if (g_tr) { char a[200], b[200]; resname(d, a, 0); resname(s, b, 0); flush_draws(); T("CopySub %s:%u +%u+%u <- %s:%u box=%d", a, ds, x, y, b, ss, bx != NULL); }
    if (ds || ss || z || !copy_twins(d, s, x, y, bx, bx || x || y)) OV->CopySubresourceRegion(c, d, ds, x, y, z, s, ss, bx);
}
static void STDMETHODCALLTYPE h_ClearRTV(ID3D11DeviceContext *c, ID3D11RenderTargetView *v, const FLOAT f[4])
{
    if (g_tr) { trt("ClearRTV", 1, &v, NULL); T("  = %g %g %g %g", f[0], f[1], f[2], f[3]); }
    if (g_active && v && (g_phase || g_nsh)) { ID3D11Resource *r; Shadow *s; ID3D11RenderTargetView_GetResource(v, &r); ID3D11Resource_Release(r);
        if (g_phase) { s = sh_get(r); if (s) { s->valid = 1; OV->ClearRenderTargetView(c, s->rtv, f); return; } } else if ((s = sh_find(r))) s->valid = s->hold = 0; }
    OV->ClearRenderTargetView(c, v, f);
}
static void tdraw(ID3D11DeviceContext *c, UINT n)
{
    if (!g_ndraw) { UINT k = 1; D3D11_VIEWPORT vp; ID3D11BlendState *b = NULL; float bf[4]; UINT m; D3D11_BLEND_DESC d; ID3D11DeviceContext_RSGetViewports(c, &k, &vp); ID3D11DeviceContext_OMGetBlendState(c, &b, bf, &m);
        memset(&d, 0, sizeof d); if (b) { ID3D11BlendState_GetDesc(b, &d); ID3D11BlendState_Release(b); }
        T("  draw n=%u vp=%.0fx%.0f+%.0f+%.0f blend=%d(%d,%d,%d) wm=%x", n, vp.Width, vp.Height, vp.TopLeftX, vp.TopLeftY, d.RenderTarget[0].BlendEnable, d.RenderTarget[0].SrcBlend, d.RenderTarget[0].DestBlend, d.RenderTarget[0].BlendOp, d.RenderTarget[0].RenderTargetWriteMask); }
    g_ndraw++;
}
/* Brightness of menus and HUD: just before the first of their draws the finished scene is scaled, so that 1.0 means "HUD white" from there on; Present
 * undoes it for both. Anti-aliasing, sharpening and grain before it see the usual values. */
static struct { ID3D11Texture2D *t; ID3D11ShaderResourceView *v; UINT w, h; } g_tmp;
static void ui_scale(ID3D11DeviceContext *c)
{
    ID3D11RenderTargetView *v = NULL; ID3D11Resource *r = NULL; Shadow *s = sh_find(g_bbres); D3D11_TEXTURE2D_DESC d;
    if (!s || !s->valid) return;
    OV->OMGetRenderTargets(c, 1, &v, NULL); if (!v) return;
    ID3D11RenderTargetView_GetResource(v, &r); REL(v); ID3D11Resource_Release(r); if (r != (ID3D11Resource *)s->tex) return;   /* a picture of its own the UI makes first */
    if (!g_tmp.t || g_tmp.w != s->w || g_tmp.h != s->h) { REL(g_tmp.v); REL(g_tmp.t); ID3D11Texture2D_GetDesc(s->tex, &d); g_tmp.w = s->w; g_tmp.h = s->h; if (FAILED(OD.CreateTexture2D(g_dev, &d, NULL, &g_tmp.t)) || FAILED(OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)g_tmp.t, NULL, &g_tmp.v))) { REL(g_tmp.t); LOG("no memory for the menu brightness"); g_scaled = 0; C.ui = 100; return; } LOG("menus and HUD at %.0f %% of the picture", C.ui); }
    OV->CopyResource(c, (ID3D11Resource *)g_tmp.t, (ID3D11Resource *)s->tex); cb_update(); pass(s->rtv, g_tmp.v, g_ps_ui, s->w, s->h); g_scaled = 1;
}
#define UI_CHECK if (g_uips && g_phase && !g_scaled && C.ui != 100) ui_scale(c)
static void tbound(ID3D11DeviceContext *c)   /* trace: what is really bound, when it changed */
{
    static ID3D11Resource *last; static FILE *in; ID3D11RenderTargetView *v[8]; ID3D11DepthStencilView *ds = NULL; ID3D11Resource *r = NULL; char b[200]; int i; Shadow *h = NULL;
    OV->OMGetRenderTargets(c, 8, v, &ds); if (v[0]) { ID3D11RenderTargetView_GetResource(v[0], &r); ID3D11Resource_Release(r); }
    if (r != last || in != g_tr) { if (r) { resname(r, b, 0); for (i = 0; i < g_nsh; i++) if ((ID3D11Resource *)g_sh[i]->tex == r) h = g_sh[i]; } else strcpy(b, "nothing"); T("  bound: %s%s%s ds=%d", b, r == g_bbres ? " = screen" : "", h ? h->of == g_bbres ? " = TWIN of the screen" : " = twin" : "", ds != NULL); }
    last = r; in = g_tr; for (i = 0; i < 8; i++) REL(v[i]); REL(ds);
}
static void STDMETHODCALLTYPE h_Draw(ID3D11DeviceContext *c, UINT n, UINT s) { if (g_tr) { tbound(c); tdraw(c, n); } UI_CHECK; OV->Draw(c, n, s); }
static void STDMETHODCALLTYPE h_DrawIndexed(ID3D11DeviceContext *c, UINT n, UINT s, INT b) { if (g_tr) { tbound(c); tdraw(c, n); } UI_CHECK; OV->DrawIndexed(c, n, s, b); }
static void STDMETHODCALLTYPE h_DrawInst(ID3D11DeviceContext *c, UINT n, UINT k, UINT s, UINT i) { UI_CHECK; OV->DrawInstanced(c, n, k, s, i); }
static void STDMETHODCALLTYPE h_DrawIdxInst(ID3D11DeviceContext *c, UINT n, UINT k, UINT s, INT b, UINT i) { UI_CHECK; OV->DrawIndexedInstanced(c, n, k, s, b, i); }
static ID3D11PixelShader *ui_sat(const void *code, SIZE_T len)   /* a menu shader with the limit of an 8-bit target, NULL = not possible */
{
    ID3D11PixelShader *o = NULL; BYTE *b = malloc(len); if (!b) return NULL; memcpy(b, code, len);
    if (uisat_patch(b, (UINT)len) && FAILED(OD.CreatePixelShader(g_dev, b, len, NULL, &o))) o = NULL;
    free(b); return o;
}
static HRESULT STDMETHODCALLTYPE h_CreatePS(ID3D11Device *d, const void *code, SIZE_T len, ID3D11ClassLinkage *l, ID3D11PixelShader **o)
{ HRESULT hr = OD.CreatePixelShader(d, code, len, l, o); if (SUCCEEDED(hr) && o && *o && d == g_dev) ps_add(*o, code, len); return hr; }

static void patch(void *vt, size_t off, void *fn) { DWORD old; void **p = (void **)((BYTE *)vt + off); if (VirtualProtect(p, 8, PAGE_READWRITE, &old)) { *p = fn; VirtualProtect(p, 8, old, &old); } }
#define NVT 256
static void *g_vt[NVT];
static int hook_context(void)
{
    BYTE *t = VirtualAlloc(NULL, NVT * 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); DWORD old; int i;
    if (!t) return 0;
    OV = g_ctx->lpVtbl;
    for (i = 0; i < NVT; i++) { BYTE *p = t + i * 16; void *a = (void **)OV + i; p[0] = 0x48; p[1] = 0xb8; memcpy(p + 2, &a, 8); p[10] = 0xff; p[11] = 0x20; g_vt[i] = p; }   /* mov rax, &slot; jmp [rax] */
    VirtualProtect(t, NVT * 16, PAGE_EXECUTE_READ, &old);
#define TAKE(m, f) g_vt[offsetof(ID3D11DeviceContextVtbl, m) / 8] = (void *)f
    TAKE(PSSetShader, h_PSSetShader); TAKE(OMSetRenderTargets, h_OMSetRenderTargets); TAKE(OMSetRenderTargetsAndUnorderedAccessViews, h_OMSetRTUAV); TAKE(PSSetShaderResources, h_PSSetSRV);
    TAKE(CopyResource, h_CopyResource); TAKE(CopySubresourceRegion, h_CopySub); TAKE(ClearRenderTargetView, h_ClearRTV);
    TAKE(Draw, h_Draw); TAKE(DrawIndexed, h_DrawIndexed); TAKE(DrawInstanced, h_DrawInst); TAKE(DrawIndexedInstanced, h_DrawIdxInst);
    if (C.debug) TAKE(CSSetShaderResources, h_CSSetSRV);
    g_ctx->lpVtbl = (ID3D11DeviceContextVtbl *)g_vt;
    return 1;
}
static void unhook_context(void) { if (g_ctx && g_ctx->lpVtbl == (void *)g_vt) g_ctx->lpVtbl = OV; }

static int device_start(ID3D11Device *dev)
{
    ID3D11Device1 *d1 = NULL; D3D11_BUFFER_DESC b; D3D_FEATURE_LEVEL fl = ID3D11Device_GetFeatureLevel(dev); HRESULT hr; const char *at = "D3D11.1";
    if (g_dev) return g_dev == dev;
    g_dev = dev; OD = *dev->lpVtbl;
    hr = ID3D11Device_QueryInterface(dev, &IID_ID3D11Device1, (void **)&d1); if (FAILED(hr)) goto bad;
    ID3D11Device_GetImmediateContext(dev, &g_ctx); hr = ID3D11DeviceContext_QueryInterface(g_ctx, &IID_ID3D11DeviceContext1, (void **)&g_ctx1); if (FAILED(hr)) goto bad;
    at = "state object"; hr = ID3D11Device1_CreateDeviceContextState(d1, ID3D11Device_GetCreationFlags(dev) & D3D11_CREATE_DEVICE_SINGLETHREADED ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0, &fl, 1, D3D11_SDK_VERSION, &IID_ID3D11Device, NULL, &g_state); if (hr == E_NOTIMPL && C.force) { g_state = NULL; LOG("no state objects here (CrossOver's D3DMetal): own way, untested"); } else if (FAILED(hr)) goto bad;
    at = "shaders"; hr = OD.CreateVertexShader(dev, sh_fsvs, sizeof sh_fsvs, NULL, &g_vs); if (FAILED(hr)) goto bad;
    hr = OD.CreatePixelShader(dev, sh_present, sizeof sh_present, NULL, &g_ps_out); if (FAILED(hr)) goto bad;
    hr = OD.CreatePixelShader(dev, sh_copy, sizeof sh_copy, NULL, &g_ps_copy); if (FAILED(hr)) goto bad;
    hr = OD.CreatePixelShader(dev, sh_uiscale, sizeof sh_uiscale, NULL, &g_ps_ui); if (FAILED(hr)) goto bad;
    hr = OD.CreatePixelShader(dev, sh_back, sizeof sh_back, NULL, &g_ps_back); if (FAILED(hr)) goto bad;
    hr = OD.CreatePixelShader(dev, sh_hold, sizeof sh_hold, NULL, &g_ps_hold); if (FAILED(hr)) goto bad;
    { int k; for (k = 0; k < NREPL; k++) { hr = OD.CreatePixelShader(dev, REPL[k].code, REPL[k].len, NULL, &REPL[k].ps); if (FAILED(hr)) goto bad; } }
    at = "constants"; memset(&b, 0, sizeof b); b.ByteWidth = sizeof(CB); b.Usage = D3D11_USAGE_DYNAMIC; b.BindFlags = D3D11_BIND_CONSTANT_BUFFER; b.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; hr = OD.CreateBuffer(dev, &b, NULL, &g_cb); if (FAILED(hr)) goto bad;
    at = "context"; hr = E_FAIL; if (!hook_context()) goto bad;
    patch(dev->lpVtbl, offsetof(ID3D11DeviceVtbl, CreatePixelShader), (void *)h_CreatePS);
    REL(d1); LOG("device %p, context %p hooked", (void *)dev, (void *)g_ctx); return 1;
bad:
    LOG("%s failed, hr %lx: no HDR", at, hr); REL(d1); return 0;
}

/* ---- debug commands: a file KCDHDR.cmd next to the plugin ---- */
static void dump_ps(void)
{
    WCHAR p[MAX_PATH + 80], d[MAX_PATH + 40]; int i, n = 0; wpath(d, L"KCDHDR_dump"); CreateDirectoryW(d, NULL);
    for (i = 0; i < NPS; i++) if (g_ps[i].ps && g_ps[i].used) { FILE *f; swprintf(p, MAX_PATH + 80, L"%ls\\%016llx.dxbc", d, _byteswap_uint64(g_ps[i].h)); f = _wfopen(p, L"wb"); if (f) { fwrite(g_ps[i].code, 1, g_ps[i].len, f); fclose(f); n++; } }
    LOG("trace: %d pixel shaders written, %ld known", n, g_nps);
}

static void dump_tex(ID3D11Texture2D *t, const WCHAR *leaf)     /* raw picture with a 16-byte head: width, height, format, row bytes */
{
    D3D11_TEXTURE2D_DESC d; ID3D11Texture2D *s = NULL; D3D11_MAPPED_SUBRESOURCE m; WCHAR p[MAX_PATH + 40]; FILE *f; UINT y, bpp, hd[4];
    ID3D11Texture2D_GetDesc(t, &d); bpp = d.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8 : 4; d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(OD.CreateTexture2D(g_dev, &d, NULL, &s))) return;
    OV->CopyResource(g_ctx, (ID3D11Resource *)s, (ID3D11Resource *)t);
    if (SUCCEEDED(OV->Map(g_ctx, (ID3D11Resource *)s, 0, D3D11_MAP_READ, 0, &m))) { wpath(p, leaf); f = _wfopen(p, L"wb"); if (f) { hd[0] = d.Width; hd[1] = d.Height; hd[2] = d.Format; hd[3] = d.Width * bpp; fwrite(hd, 4, 4, f); for (y = 0; y < d.Height; y++) fwrite((BYTE *)m.pData + y * m.RowPitch, 1, hd[3], f); fclose(f); } OV->Unmap(g_ctx, (ID3D11Resource *)s, 0); }
    REL(s);
}
static int g_shot, g_auto2d; static int out_mode(void);   /* auto2d N: trace and shot at the Nth frame in a row without 3D (loading screens) */
static void cmd_poll(void)
{
    WCHAR p[MAX_PATH + 40]; char b[256], *t; FILE *f; size_t n; float v; wpath(p, L"KCDHDR.cmd");
    if (GetFileAttributesW(p) == INVALID_FILE_ATTRIBUTES) return;
    f = _wfopen(p, L"rb"); if (!f) return; n = fread(b, 1, 255, f); b[n] = 0; fclose(f); DeleteFileW(p);
    for (t = strtok(b, ";\r\n"); t; t = strtok(NULL, ";\r\n")) {
        while (*t == ' ') t++;
        if (!strncmp(t, "trace", 5)) g_want = 1; else if (!strncmp(t, "auto2d", 6)) g_auto2d = 1 + atoi(t + 6); else if (!strncmp(t, "shot", 4)) g_shot = 1 + atoi(t + 4); else if (!strncmp(t, "ini", 3)) { cfg_load(); if (g_dev) out_mode(); }
        else if (sscanf(t, "stock %f", &v) == 1) g_stock = v != 0; else if (sscanf(t, "paper %f", &v) == 1) C.paper = v; else if (sscanf(t, "ui %f", &v) == 1) C.ui = clampf(v, 20, 150); else if (sscanf(t, "peak %f", &v) == 1) C.peak = v;
        else if (sscanf(t, "start %f", &v) == 1) C.start = v; else if (sscanf(t, "high %f", &v) == 1) C.high = v; else if (sscanf(t, "hcol %f", &v) == 1) C.hcol = v; else if (sscanf(t, "wide %f", &v) == 1) C.wide = v; else if (sscanf(t, "glow %f", &v) == 1) C.glow = v; else if (sscanf(t, "g22 %f", &v) == 1) C.g22 = (int)v; else if (sscanf(t, "mode %f", &v) == 1) C.mode = (int)v; else if (sscanf(t, "menu %f", &v) == 1) { g_menu = v != 0; in_block(g_menu); } else if (sscanf(t, "force %f", &v) == 1) { C.force = (int)v; out_mode(); } else if (sscanf(t, "winhdr %f", &v) == 1) win_hdr_set((int)v); else if (sscanf(t, "pattern %f", &v) == 1) g_pattern = (int)v;
        else if (sscanf(t, "nosat %f", &v) == 1) g_nosat = v != 0; else if (sscanf(t, "nohold %f", &v) == 1) g_nohold = v != 0; else if (!strncmp(t, "stat", 4)) { static DWORD t0; static UINT f0; DWORD now = GetTickCount(); LOG("%.1f fps over %.1f s", (g_frame - f0) * 1000.0 / (now - t0 + 1), (now - t0) / 1000.0); t0 = now; f0 = g_frame; if (g_qn) LOG("GPU, tone map to output: %.3f ms (%u frames), %s", g_qsum / g_qn, g_qn, g_stock || !g_hdr ? "original" : "HDR"); g_qsum = 0; g_qn = 0; LOG("frame %u: %d twins, since last: %u targets, %u inputs, %u copies redirected, %u taken over half way, %u denied", g_frame, g_nsh, g_st.redir, g_st.srv, g_st.copies, g_st.inits, g_st.denied); memset(&g_st, 0, sizeof g_st); }
        else { LOG("unknown command: %s", t); continue; }
        LOG("command: %s", t);
    }
}

/* ---- the swap chain object the game holds ---- */
static struct { IDXGISwapChain com; LONG ref; IDXGISwapChain4 *sc; ID3D11Texture2D *bb; ID3D11ShaderResourceView *bbsrv; ID3D11RenderTargetView *rtv[1], *bbrtv; DXGI_SWAP_CHAIN_DESC d; HWND wnd; int fs, tear, host; volatile LONG cover; UINT n; } S;
static int bufs(void)
{
    D3D11_TEXTURE2D_DESC d; ID3D11Texture2D *b = NULL; HRESULT hr; memset(&d, 0, sizeof d);
    d.Width = g_bw; d.Height = g_bh; d.MipLevels = d.ArraySize = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    hr = OD.CreateTexture2D(g_dev, &d, NULL, &S.bb); if (SUCCEEDED(hr)) hr = OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)S.bb, NULL, &S.bbsrv);
    g_bbres = (ID3D11Resource *)S.bb;
    if (SUCCEEDED(hr)) hr = IDXGISwapChain4_GetBuffer(S.sc, 0, &IID_ID3D11Texture2D, (void **)&b);
    if (SUCCEEDED(hr)) hr = OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)b, NULL, &S.rtv[0]);
    REL(b); if (FAILED(hr)) LOG("screen buffers failed, hr %lx", hr);
    return SUCCEEDED(hr);
}
static void bufs_free(void) { g_bbres = NULL; REL(S.rtv[0]); REL(S.bbrtv); REL(S.bbsrv); REL(S.bb); }
/* "fullscreen" = a borderless window over the monitor (HDR needs no exclusive mode); on its own thread, the window's thread may wait for us */
static DWORD WINAPI cover_thread(LPVOID a)
{
    MONITORINFO mi; LONG_PTR st; RECT r; HWND w = a; mi.cbSize = sizeof mi;
    if (IsWindow(w) && !IsIconic(w) && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)) { st = GetWindowLongPtrW(w, GWL_STYLE);
        if (st & (WS_CAPTION | WS_THICKFRAME)) SetWindowLongPtrW(w, GWL_STYLE, (st & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) | WS_POPUP);
        if (GetWindowRect(w, &r) && (!EqualRect(&r, &mi.rcMonitor) || (st & WS_CAPTION))) SetWindowPos(w, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOOWNERZORDER); }
    InterlockedExchange(&S.cover, 0); return 0;
}
static void cover(void) { HANDLE t; if (InterlockedExchange(&S.cover, 1)) return; t = CreateThread(NULL, 0, cover_thread, S.wnd, 0, NULL); if (t) CloseHandle(t); else S.cover = 0; }

static HRESULT STDMETHODCALLTYPE s_QI(IDXGISwapChain *t, REFIID id, void **o)
{ if (IsEqualGUID(id, &IID_IUnknown) || IsEqualGUID(id, &IID_IDXGIObject) || IsEqualGUID(id, &IID_IDXGIDeviceSubObject) || IsEqualGUID(id, &IID_IDXGISwapChain)) { *o = t; InterlockedIncrement(&S.ref); return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE s_AddRef(IDXGISwapChain *t) { return InterlockedIncrement(&S.ref); }
static ULONG STDMETHODCALLTYPE s_Release(IDXGISwapChain *t) { LONG n = InterlockedDecrement(&S.ref); if (!n) { LOG("swap chain released after %u frames", g_frame); g_active = g_phase = 0; unhook_context(); bufs_free(); REL(S.sc); } return n; }
static HRESULT STDMETHODCALLTYPE s_SPD(IDXGISwapChain *t, REFGUID g, UINT n, const void *d) { return IDXGISwapChain4_SetPrivateData(S.sc, g, n, d); }
static HRESULT STDMETHODCALLTYPE s_SPI(IDXGISwapChain *t, REFGUID g, const IUnknown *u) { return IDXGISwapChain4_SetPrivateDataInterface(S.sc, g, u); }
static HRESULT STDMETHODCALLTYPE s_GPD(IDXGISwapChain *t, REFGUID g, UINT *n, void *d) { return IDXGISwapChain4_GetPrivateData(S.sc, g, n, d); }
static HRESULT STDMETHODCALLTYPE s_Parent(IDXGISwapChain *t, REFIID id, void **o) { return IDXGISwapChain4_GetParent(S.sc, id, o); }
static HRESULT STDMETHODCALLTYPE s_GetDevice(IDXGISwapChain *t, REFIID id, void **o) { return ID3D11Device_QueryInterface(g_dev, id, o); }
/* ---- is Windows' HDR on for the window's monitor? Asked again when DXGI says something changed, so it can be switched while the game runs. ---- */
static IDXGIFactory1 *g_fac; static HMONITOR g_mon;
static int display_hdr(HWND w)
{
    HRESULT (WINAPI *mk)(REFIID, void **) = (void *)GetProcAddress(GetModuleHandleW(L"dxgi.dll"), "CreateDXGIFactory1"); IDXGIAdapter *a; IDXGIOutput *o; IDXGIOutput6 *o6; DXGI_OUTPUT_DESC1 d; UINT i, j; int on = 0;
    REL(g_fac); if (!mk || FAILED(mk(&IID_IDXGIFactory1, (void **)&g_fac))) { g_fac = NULL; return 0; }
    g_mon = MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST);
    for (i = 0; IDXGIFactory1_EnumAdapters(g_fac, i, &a) == S_OK; i++) { for (j = 0; IDXGIAdapter_EnumOutputs(a, j, &o) == S_OK; j++) {
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void **)&o6))) { if (SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) && d.Monitor == g_mon) { on = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; g_peak = d.MaxLuminance >= 250 ? d.MaxLuminance : 1000;
                g_guess = g_wine && d.MaxLuminance > 1498 && d.MaxLuminance < 1500 && d.MaxFullFrameLuminance > 798 && d.MaxFullFrameLuminance < 800; if (g_guess) g_peak = 1000;   /* DXVK's placeholder for a display that tells nothing */
                LOG("display %ls: %ldx%ld, %u bits, HDR %s, black %.4f, peak %.0f, full screen %.0f nits", d.DeviceName, d.DesktopCoordinates.right - d.DesktopCoordinates.left, d.DesktopCoordinates.bottom - d.DesktopCoordinates.top, d.BitsPerColor, on ? "on" : "off", d.MinLuminance, d.MaxLuminance, d.MaxFullFrameLuminance); } IDXGIOutput6_Release(o6); }
            IDXGIOutput_Release(o); } IDXGIAdapter_Release(a); }
    return on;
}
static int out_mode(void)   /* HDR10 or plain SDR on the same 10-bit swap chain */
{
    UINT sup = 0; int on = display_hdr(S.wnd); HRESULT hr;
    if (on && S.sc && (FAILED(IDXGISwapChain4_CheckColorSpaceSupport(S.sc, DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020, &sup)) || !(sup & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT))) { LOG("the display is called HDR, but takes no HDR10 (support %x)", sup); on = 0; }
    on = on || C.force; hr = !S.sc ? S_OK : IDXGISwapChain4_SetColorSpace1(S.sc, on ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    if (FAILED(hr) && on && !C.force) { LOG("HDR10 refused, hr %lx", hr); on = 0; }
    if (on != g_hdr || !g_frame) LOG("output: %s", on ? "HDR10" : "SDR, the game's own picture");
    g_hdr = on; return on;
}
/* DXVK puts its "global HDR state" (set by the NVIDIA/AMD helper libraries) over our request at a Present: ask again after the first ones and now and then */
static void out_again(void)
{
    static float last; float pk = C.peak > 0 ? C.peak : g_peak; if (!S.sc) return; g_np++;
    if (g_np <= 3 || (g_wine && g_np % 60 == 0)) IDXGISwapChain4_SetColorSpace1(S.sc, g_hdr ? DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709);
    if (g_wine && g_hdr && (g_np <= 3 || (pk != last && g_np % 30 == 0))) { DXGI_HDR_METADATA_HDR10 m = { { 34000, 16000 }, { 13250, 34500 }, { 7500, 3000 }, { 15635, 16450 }, 0, 1, 0, 0 };   /* P3 D65; Windows does not need this */
        m.MaxMasteringLuminance = (UINT)pk; m.MaxContentLightLevel = (UINT16)pk; m.MaxFrameAverageLightLevel = (UINT16)(C.paper < pk ? C.paper : pk); last = pk; IDXGISwapChain4_SetHDRMetaData(S.sc, DXGI_HDR_METADATA_TYPE_HDR10, sizeof m, &m); }
}
static DWORD WINAPI hdr_thread(LPVOID a)
{
    DISPLAYCONFIG_PATH_INFO *p = NULL; DISPLAYCONFIG_MODE_INFO *m = NULL; UINT np = 0, nm = 0, i; MONITORINFOEXW mi; LONG r = -1; mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(g_mon, (MONITORINFO *)&mi) && !GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) { p = calloc(np, sizeof *p); m = calloc(nm, sizeof *m);
        if (p && m && !QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, p, &nm, m, NULL)) for (i = 0; i < np; i++) { DISPLAYCONFIG_SOURCE_DEVICE_NAME n; DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE c; memset(&n, 0, sizeof n); memset(&c, 0, sizeof c);
            n.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; n.header.size = sizeof n; n.header.adapterId = p[i].sourceInfo.adapterId; n.header.id = p[i].sourceInfo.id; if (DisplayConfigGetDeviceInfo(&n.header) || lstrcmpW(n.viewGdiDeviceName, mi.szDevice)) continue;
            c.header.type = DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE; c.header.size = sizeof c; c.header.adapterId = p[i].targetInfo.adapterId; c.header.id = p[i].targetInfo.id; c.enableAdvancedColor = a != NULL; r = DisplayConfigSetDeviceInfo(&c.header); break; } }
    free(p); free(m); LOG("Windows HDR switched %s: result %ld", a ? "on" : "off", r); return 0;
}
int win_hdr_set(int on) { HANDLE t = CreateThread(NULL, 0, hdr_thread, (LPVOID)(ULONG_PTR)on, 0, NULL); if (t) CloseHandle(t); return t != NULL; }

static void menu(int hdr, Shadow *s)
{
    static int up, shown, was, say; MenuInfo mi; int d; Own own; ID3D11RenderTargetView *rt;
    if (in_poll(S.wnd, C.key, C.pad)) { g_menu = !g_menu; if (g_menu) in_block(1); else { in_block(0); cfg_save(); } if (!shown) LOG("menu opened"); shown = 1; C.hint = 2; }
    d = g_hdr && C.cmp && GetForegroundWindow() == S.wnd && (GetAsyncKeyState(C.cmp) & 0x8000); if (d && !was) { g_stock = !g_stock; say = 120; LOG("compare key: %s", g_stock ? "original picture" : "HDR"); } was = d; if (say) say--;
    if (!g_menu && !say && (C.hint != 1 || !(hdr || (!g_hdr && g_seen3d)))) return;
    memset(&mi, 0, sizeof mi); mi.hdr_out = g_hdr; mi.scene = hdr; mi.stock = g_stock; mi.pattern = g_pattern; mi.say = say; mi.disp_peak = g_peak; mi.guess = g_guess; mi.w = g_bw; mi.h = g_bh;
    if (!S.bbrtv && FAILED(OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)S.bb, NULL, &S.bbrtv))) return;
    rt = hdr ? s->rtv : S.bbrtv;
    own_begin(&own); g_ctx->lpVtbl = OV;       /* ImGui's backend talks to the plain context */
    if (!up) { up = menu_init(g_dev, g_ctx, S.wnd) ? 1 : -1; LOG("menu %s, key %s", up > 0 ? "ready" : "FAILED", key_name(C.key)); }
    if (up > 0) menu_frame(rt, &mi, g_menu);
    g_ctx->lpVtbl = (ID3D11DeviceContextVtbl *)g_vt; own_end(&own);
    g_stock = mi.stock; g_pattern = mi.pattern;
    if (menu_wants_close() && g_menu) { g_menu = 0; in_block(0); cfg_save(); }
}
/* the finished picture (scene + UI) into the output: own swap chain or a host's */
static void frame_out(ID3D11RenderTargetView *out)
{
    Shadow *s = sh_find((ID3D11Resource *)S.bb); int hdr = s && s->valid; static int first;
    if (g_tr) { flush_draws(); T("Present hdr=%d", hdr); fclose(g_tr); g_tr = NULL; dump_ps(); }
    static UINT64 at; static int hscaled; int hold;
    g_phase = 0;
    if (!S.bbrtv) OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)S.bb, NULL, &S.bbrtv);
    /* The game's own 8-bit screen gets the picture too: frames without 3D (saving, waiting) go on from what is there. */
    if (hdr && S.bbrtv && !g_nohold) { cb_update(); pass(S.bbrtv, s->srv, g_ps_back, g_bw, g_bh); s->hold = 1; hscaled = g_scaled; at = GetTickCount64(); }
    hold = !hdr && s && s->hold && !g_stock && GetTickCount64() - at < 10000;
    if (hold) { static int n; if (!n++) LOG("a frame without 3D: the last picture stays"); g_scaled = hscaled; g_st.held++; }
    menu(hdr, s); cb_update(); g_t1 = hold ? s->srv : NULL; pass(out, hdr ? s->srv : S.bbsrv, hold ? g_ps_hold : g_ps_out, g_bw, g_bh); g_t1 = NULL; gpu_mark(1);
    if ((hdr || (!g_hdr && g_seen3d)) && !first) { first = 1; LOG("first %s frame: %u", hdr ? "HDR" : "3D (SDR)", g_frame); }
    if (g_shot && !--g_shot) { ID3D11Resource *b = NULL; dump_tex(hdr ? s->tex : S.bb, L"KCDHDR_shot_scene.raw"); ID3D11RenderTargetView_GetResource(out, &b); dump_tex((ID3D11Texture2D *)b, L"KCDHDR_shot_out.raw"); REL(b); LOG("shot: frame %u, hdr %d, stock %d", g_frame, hdr, g_stock); }
    { static int n2; n2 = hdr || g_stock ? 0 : n2 + 1; if (g_auto2d && n2 == g_auto2d) { g_want = 1; g_shot = 2; g_auto2d = 0; LOG("%d frames without 3D", n2); } }
    if (s) s->valid = 0;
    own_rt_back(); g_scaled = 0;
}
static void frame_end(void)
{
    g_frame++; if (C.debug && g_frame % 30 == 0) cmd_poll();
    if (g_frame % 60 == 0 && (!g_fac || !IDXGIFactory1_IsCurrent(g_fac) || MonitorFromWindow(S.wnd, MONITOR_DEFAULTTONEAREST) != g_mon)) out_mode();
    if (g_want) { WCHAR p[MAX_PATH + 40]; g_want = 0; if (C.debug) { wpath(p, L"KCDHDR_trace.txt"); g_tr = _wfopen(p, L"wb"); g_curps = NULL; g_ndraw = 0; } }
}
static HRESULT STDMETHODCALLTYPE s_Present(IDXGISwapChain *t, UINT sync, UINT fl)
{
    HRESULT hr;
    if (fl & DXGI_PRESENT_TEST) return IDXGISwapChain4_Present(S.sc, sync, fl);
    frame_out(S.rtv[0]);
    hr = IDXGISwapChain4_Present(S.sc, sync, (fl & ~(UINT)DXGI_PRESENT_ALLOW_TEARING) | (!sync && S.tear ? DXGI_PRESENT_ALLOW_TEARING : 0)); out_again();
    if (FAILED(hr)) { static int n; if (n++ < 5) LOG("Present: hr %lx, reason %lx", hr, ID3D11Device_GetDeviceRemovedReason(g_dev)); }
    if (S.fs && g_frame % 64 == 0) cover();
    frame_end(); return hr;
}
static HRESULT STDMETHODCALLTYPE s_GetBuffer(IDXGISwapChain *t, UINT i, REFIID id, void **o) { *o = NULL; return i || !S.bb ? DXGI_ERROR_INVALID_CALL : ID3D11Texture2D_QueryInterface(S.bb, id, o); }
static HRESULT STDMETHODCALLTYPE s_SetFS(IDXGISwapChain *t, BOOL fs, IDXGIOutput *o) { if (fs != S.fs) LOG("the game asks for %s", fs ? "fullscreen" : "a window"); S.fs = fs; S.d.Windowed = !fs; if (fs) cover(); return S_OK; }
static HRESULT STDMETHODCALLTYPE s_GetFS(IDXGISwapChain *t, BOOL *fs, IDXGIOutput **o) { if (fs) *fs = S.fs; if (o) { *o = NULL; if (S.fs) IDXGISwapChain4_GetContainingOutput(S.sc, o); } return S_OK; }
static HRESULT STDMETHODCALLTYPE s_GetDesc(IDXGISwapChain *t, DXGI_SWAP_CHAIN_DESC *d) { *d = S.d; return S_OK; }
static HRESULT STDMETHODCALLTYPE s_Resize(IDXGISwapChain *t, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl)
{ g_np = 0;
    HRESULT hr; DXGI_SWAP_CHAIN_DESC1 d;
    LOG("ResizeBuffers %ux%u format %u", w, h, f); if (S.fs) cover();
    if (w && w == g_bw && h == g_bh && S.bb) return S_OK;
    bufs_free(); OV->Flush(g_ctx);
    hr = IDXGISwapChain4_ResizeBuffers(S.sc, 0, w, h, DXGI_FORMAT_UNKNOWN, S.tear ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
    if (FAILED(hr)) LOG("  failed, hr %lx", hr);
    if (SUCCEEDED(IDXGISwapChain4_GetDesc1(S.sc, &d))) { g_bw = d.Width; g_bh = d.Height; }
    S.d.BufferDesc.Width = g_bw; S.d.BufferDesc.Height = g_bh; if (n) S.d.BufferCount = n; if (f) S.d.BufferDesc.Format = f; S.d.Flags = fl;
    return bufs() ? hr : E_FAIL;
}
static HRESULT STDMETHODCALLTYPE s_ResizeTarget(IDXGISwapChain *t, const DXGI_MODE_DESC *m) { if (S.fs) { cover(); return S_OK; } return IDXGISwapChain4_ResizeTarget(S.sc, m); }
static HRESULT STDMETHODCALLTYPE s_GetOutput(IDXGISwapChain *t, IDXGIOutput **o) { return IDXGISwapChain4_GetContainingOutput(S.sc, o); }
static HRESULT STDMETHODCALLTYPE s_Stats(IDXGISwapChain *t, DXGI_FRAME_STATISTICS *f) { return IDXGISwapChain4_GetFrameStatistics(S.sc, f); }
static HRESULT STDMETHODCALLTYPE s_Count(IDXGISwapChain *t, UINT *n) { return IDXGISwapChain4_GetLastPresentCount(S.sc, n); }
static IDXGISwapChainVtbl SV = { s_QI, s_AddRef, s_Release, s_SPD, s_SPI, s_GPD, s_Parent, s_GetDevice, s_Present, s_GetBuffer, s_SetFS, s_GetFS, s_GetDesc, s_Resize, s_ResizeTarget, s_GetOutput, s_Stats, s_Count };

typedef HRESULT (STDMETHODCALLTYPE *PFN_CSC)(IDXGIFactory *, IUnknown *, DXGI_SWAP_CHAIN_DESC *, IDXGISwapChain **);
static PFN_CSC o_csc; static HRESULT (WINAPI *o_cdf1)(REFIID, void **); static FARPROC (WINAPI *o_gpa)(HMODULE, LPCSTR);
static HRESULT make_chain(IDXGIFactory *f, IUnknown *dev, DXGI_SWAP_CHAIN_DESC *d, IDXGISwapChain **out)
{
    IDXGIFactory2 *f2 = NULL; IDXGIFactory5 *f5 = NULL; IDXGISwapChain1 *s1 = NULL; DXGI_SWAP_CHAIN_DESC1 n; HRESULT hr; BOOL te = FALSE; UINT sup = 0; const char *at = "factory";
    hr = IDXGIFactory_QueryInterface(f, &IID_IDXGIFactory2, (void **)&f2); if (FAILED(hr)) goto bad;
    if (SUCCEEDED(IDXGIFactory_QueryInterface(f, &IID_IDXGIFactory5, (void **)&f5))) { if (FAILED(IDXGIFactory5_CheckFeatureSupport(f5, DXGI_FEATURE_PRESENT_ALLOW_TEARING, &te, sizeof te))) te = FALSE; REL(f5); }
    memset(&n, 0, sizeof n); n.Width = d->BufferDesc.Width; n.Height = d->BufferDesc.Height; n.Format = DXGI_FORMAT_R10G10B10A2_UNORM; n.SampleDesc.Count = 1; n.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; n.BufferCount = 3; n.Scaling = DXGI_SCALING_STRETCH; n.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; n.Flags = te ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    at = "swap chain"; hr = IDXGIFactory2_CreateSwapChainForHwnd(f2, dev, d->OutputWindow, &n, NULL, NULL, &s1); if (FAILED(hr)) goto bad;
    at = "swap chain version"; hr = IDXGISwapChain1_QueryInterface(s1, &IID_IDXGISwapChain4, (void **)&S.sc); if (FAILED(hr)) goto bad;
    at = "HDR10 colour space"; hr = IDXGISwapChain4_CheckColorSpaceSupport(S.sc, DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709, &sup); LOG("swap chain: colour spaces SDR %x hr %lx", sup, hr);
    at = "device"; hr = E_FAIL; if (!device_start((ID3D11Device *)dev)) goto bad;
    IDXGISwapChain4_GetDesc1(S.sc, &n); g_bw = n.Width; g_bh = n.Height;
    at = "buffers"; if (!bufs()) goto bad;
    S.com.lpVtbl = &SV; S.ref = 1; S.d = *d; S.d.BufferDesc.Width = g_bw; S.d.BufferDesc.Height = g_bh; S.wnd = d->OutputWindow; S.fs = !d->Windowed; S.tear = te; out_mode(); if (S.fs) cover();
    REL(s1); REL(f2); g_active = 1; *out = &S.com; LOG("output in place: %ux%u, tearing %d", g_bw, g_bh, te); return S_OK;
bad:
    LOG("%s (hr %lx): the game runs in SDR as without the plugin", at, hr); unhook_context(); bufs_free(); REL(S.sc); REL(s1); REL(f2); if (g_ctx) { OV ? OV->Flush(g_ctx) : g_ctx->lpVtbl->Flush(g_ctx); } return FAILED(hr) ? hr : E_FAIL;
}
/* ---- interface for a host that owns the swap chain (kcdhdr_api.h) ---- */
__declspec(dllexport) int KCDHDR_Attach(ID3D11Device *dev, HWND wnd, ID3D11Texture2D *bb)
{
    D3D11_TEXTURE2D_DESC d; int first = !S.host; if (!C.on || S.sc || !dev) return 0;
    g_active = g_phase = 0; bufs_free(); if (!bb) return 1;
    if (!device_start(dev)) { unhook_context(); return 0; }
    ID3D11Texture2D_GetDesc(bb, &d); g_bw = d.Width; g_bh = d.Height; S.bb = bb; g_bbres = (ID3D11Resource *)bb; ID3D11Texture2D_AddRef(bb); S.wnd = wnd; S.host = 1;
    if (FAILED(OD.CreateShaderResourceView(dev, (ID3D11Resource *)bb, NULL, &S.bbsrv))) { bufs_free(); unhook_context(); LOG("host: the back buffer cannot be read"); return 0; }
    if (first) out_mode();
    g_active = 1; LOG("host owns the swap chain: %ux%u format %u", d.Width, d.Height, d.Format); return 1;
}
__declspec(dllexport) int KCDHDR_State(KcdHdrState *o)
{ if (!g_active || !o || o->size < sizeof *o) return 0; o->version = KCDHDR_API_VERSION; o->hdr = (UINT)g_hdr; o->paper_white = C.paper; o->peak = C.peak > 0 ? C.peak : g_peak; return 1; }
__declspec(dllexport) int KCDHDR_Convert(ID3D11Texture2D *src, ID3D11RenderTargetView *dst, UINT flags)
{
    Shadow *s; D3D11_TEXTURE2D_DESC d; ID3D11ShaderResourceView *v = NULL; if (!g_active || !S.host || !src || !dst) return 0;
    if (flags & KCDHDR_FINAL) { if (src != S.bb) return 0; frame_out(dst); return 1; }
    ID3D11Texture2D_GetDesc(src, &d); s = sh_find((ID3D11Resource *)src);
    if (s && s->valid) { v = s->srv; ID3D11ShaderResourceView_AddRef(v); } else if (FAILED(OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)src, NULL, &v))) return 0;
    { int pt = g_pattern; g_pattern = 0; cb_update(); g_pattern = pt; } pass(dst, v, g_ps_out, d.Width, d.Height); REL(v); return 1;
}
__declspec(dllexport) void KCDHDR_FrameEnd(void) { if (g_active && S.host) frame_end(); }

static HRESULT STDMETHODCALLTYPE h_csc(IDXGIFactory *f, IUnknown *dev, DXGI_SWAP_CHAIN_DESC *d, IDXGISwapChain **out)
{
    ID3D11Device *d11 = NULL; HRESULT hr;
    LOG("the game's swap chain: %ux%u format %u buffers %u windowed %d flags %x", d->BufferDesc.Width, d->BufferDesc.Height, d->BufferDesc.Format, d->BufferCount, d->Windowed, d->Flags);
    { HMODULE m = GetModuleHandleW(L"KCDDLSS.asi"); int (*own)(void) = m ? (void *)GetProcAddress(m, "KCDDLSS_OwnsSwapChain") : NULL;
      if (m && !own) { LOG("KCDDLSS.asi is older than 1.2.0 and hangs together with this mod: no HDR. Update the DLSS mod or remove one of the two."); return o_csc(f, dev, d, out); }
      if (own && own()) { LOG("KCDDLSS owns the swap chain (frame generation)"); return o_csc(f, dev, d, out); } }
    if (C.on && !S.sc && !S.host && SUCCEEDED(IUnknown_QueryInterface(dev, &IID_ID3D11Device, (void **)&d11))) { hr = make_chain(f, (IUnknown *)d11, d, out); ID3D11Device_Release(d11); if (SUCCEEDED(hr)) return hr; }
    return o_csc(f, dev, d, out);
}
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
    IMAGE_NT_HEADERS64 *nt = (void *)(b + ((IMAGE_DOS_HEADER *)b)->e_lfanew); IMAGE_IMPORT_DESCRIPTOR *im = (void *)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    if (o_gpa) return;
    in_hook(b);
    for (; im->Name; im++) { IMAGE_THUNK_DATA64 *o, *t; if (_stricmp((char *)b + im->Name, "kernel32.dll")) continue; o = (void *)(b + im->OriginalFirstThunk); t = (void *)(b + im->FirstThunk);
        for (; o->u1.AddressOfData; o++, t++) if (!(o->u1.Ordinal & IMAGE_ORDINAL_FLAG64) && !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(b + o->u1.AddressOfData))->Name, "GetProcAddress")) { DWORD p; o_gpa = (void *)t->u1.Function; VirtualProtect(&t->u1.Function, 8, PAGE_READWRITE, &p); t->u1.Function = (ULONG_PTR)h_gpa; VirtualProtect(&t->u1.Function, 8, p, &p); LOG("WHGame.dll import hooked"); return; } }
    LOG("GetProcAddress import not found: nothing changed");
}
typedef struct { ULONG Flags; const UNICODE_STRING *Full, *Base; PVOID DllBase; ULONG Size; } LDRN;
static VOID CALLBACK on_dll(ULONG r, const LDRN *d, PVOID c) { (void)c; if (r == 1 && d->Base->Length == 20 && !_wcsnicmp(d->Base->Buffer, L"WHGame.dll", 10)) hook_game(d->DllBase); }
BOOL WINAPI DllMain(HINSTANCE self, DWORD why, LPVOID rs)
{
    (void)rs;
    if (why == DLL_PROCESS_ATTACH) { HMODULE pin, w; PVOID ck; LONG (NTAPI *reg)(ULONG, void *, PVOID, PVOID *); WCHAR p[MAX_PATH + 40], q[MAX_PATH + 40]; int i;
        DisableThreadLibraryCalls(self); InitializeCriticalSection(&g_cs); GetModuleHandleExW(5, (LPCWSTR)(void *)on_dll, &pin);
        GetModuleFileNameW(self, g_dir, MAX_PATH); for (i = lstrlenW(g_dir); i > 0 && g_dir[i] != '\\'; i--) {} g_dir[i] = 0;
        wpath(p, L"KCDHDR.log"); wpath(q, L"KCDHDR.prev.log"); MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING); LOG("KCDHDR " VER); cfg_load();
        /* Proton: DXVK offers HDR only with DXVK_HDR=1; it reads that when the game makes its DXGI factory, later than this */
        g_wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != NULL;
        if (C.on && g_wine) { WCHAR v[8]; if (!GetEnvironmentVariableW(L"DXVK_HDR", v, 8) && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { SetEnvironmentVariableW(L"DXVK_HDR", L"1"); LOG("Wine/Proton: DXVK_HDR=1 set for this game"); } else LOG("Wine/Proton: DXVK_HDR is already set"); }
        LOG("paper white %.0f, UI %.0f %%, peak %.0f (0 = display), highlights from %.2f x %.2f, gamma 2.2 %d", C.paper, C.ui, C.peak, C.start, C.high, C.g22);
        reg = (void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification"); if (reg) reg(0, (void *)on_dll, NULL, &ck);
        w = GetModuleHandleW(L"WHGame.dll"); if (w) hook_game((BYTE *)w); }
    return TRUE;
}
