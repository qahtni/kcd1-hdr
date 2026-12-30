/* 16-bit twins of the game's 8-bit targets. Part of kcd_hdr.c. */
/* ---- context: the object gets a vtable of ours. Entries we do not take jump through the runtime's own table, which it rewrites all the time. ---- */
static ID3D11DeviceContextVtbl *OV; static ID3D11DeviceVtbl OD; static ID3D11DeviceContext *g_ctx; static ID3D11DeviceContext1 *g_ctx1; static ID3D11Device *g_dev;
static UINT g_frame; static ID3D11Resource *g_bbres; static int g_active, g_phase, g_stock;         /* HDR10 output on / between tone map and Present / A-B test: keep the stock tone map */
static ID3DDeviceContextState *g_state; static ID3D11VertexShader *g_vs; static ID3D11PixelShader *g_ps_out, *g_ps_copy, *g_ps_ui, *g_ps_back, *g_ps_hold; static ID3D11ShaderResourceView *g_t1; static ID3D11Buffer *g_cb;
static struct { UINT redir, srv, copies, inits, denied, held; } g_st;

typedef struct Shadow { const IUnknownVtbl *v; LONG ref; ID3D11Resource *volatile of; ID3D11Texture2D *tex; ID3D11RenderTargetView *rtv, *ortv; ID3D11ShaderResourceView *srv, *osrv; UINT w, h; int valid, hold; } Shadow;   /* ortv: the game's view of its texture, kept until the end of the frame */
#define NSH 48
static Shadow *g_sh[NSH]; static int g_nsh; static UINT g_tw, g_th, g_bw, g_bh;
DEFINE_GUID(GUID_SHADOW, 0x5c1f0f2b, 0x9a35, 0x4d1c, 0x8e, 0x21, 0x4b, 0x43, 0x44, 0x48, 0x44, 0x52);
static HRESULT STDMETHODCALLTYPE sh_qi(IUnknown *t, REFIID id, void **o) { if (IsEqualGUID(id, &IID_IUnknown)) { *o = t; IUnknown_AddRef(t); return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE sh_add(IUnknown *t) { return InterlockedIncrement(&((Shadow *)t)->ref); }
/* Last reference = the game's texture died, on whatever thread that happens: only marked here (its address may come back at once), freed by the render thread. */
#define DEAD ((ID3D11Resource *)(ULONG_PTR)-1)
static ULONG STDMETHODCALLTYPE sh_rel(IUnknown *t)
{
    Shadow *s = (Shadow *)t; LONG n = InterlockedDecrement(&s->ref);
    if (!n) InterlockedExchangePointer((void *volatile *)&s->of, DEAD);
    return n;
}
static void sh_sweep(void) { int i; for (i = g_nsh - 1; i >= 0; i--) { Shadow *s = g_sh[i]; if (s->of != DEAD) continue; g_sh[i] = g_sh[--g_nsh]; REL(s->ortv); REL(s->rtv); REL(s->srv); REL(s->osrv); REL(s->tex); free(s); } }
static const IUnknownVtbl SHV = { sh_qi, sh_add, sh_rel };
static Shadow *sh_find(ID3D11Resource *r) { int i; for (i = 0; i < g_nsh; i++) if (g_sh[i]->of == r) return g_sh[i]; return NULL; }
static int fits(UINT w, UINT h, UINT a, UINT b) { UINT k; for (k = 1; k <= 8; k *= 2) if (w == a / k && h == b / k) return 1; return 0; }
static Shadow *sh_get(ID3D11Resource *r)
{
    Shadow *s = sh_find(r); D3D11_RESOURCE_DIMENSION dim; D3D11_TEXTURE2D_DESC d; D3D11_SHADER_RESOURCE_VIEW_DESC v; HRESULT hr; static int failed; static UINT failed_at;
    if (s) return s;
    ID3D11Resource_GetType(r, &dim); if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D) return NULL;
    ID3D11Texture2D_GetDesc((ID3D11Texture2D *)r, &d);
    if (d.Format < DXGI_FORMAT_R8G8B8A8_TYPELESS || d.Format > DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || d.MipLevels != 1 || d.ArraySize != 1 || d.SampleDesc.Count != 1 || !(d.BindFlags & D3D11_BIND_SHADER_RESOURCE)) return NULL;
    if (!fits(d.Width, d.Height, g_tw, g_th) && !fits(d.Width, d.Height, g_bw, g_bh)) return NULL;
    if (g_nsh >= NSH) sh_sweep();
    if (g_nsh >= NSH || (failed && g_frame - failed_at < 120)) { g_st.denied++; return NULL; }     /* after a failure (no video memory) not at every bind again */
    s = calloc(1, sizeof *s); if (!s) return NULL; s->v = &SHV; s->ref = 1; s->of = r; s->w = d.Width; s->h = d.Height;
    memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
    hr = OD.CreateShaderResourceView(g_dev, r, &v, &s->osrv);
    d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; d.Usage = D3D11_USAGE_DEFAULT; d.CPUAccessFlags = 0; d.MiscFlags = 0;
    if (SUCCEEDED(hr)) hr = OD.CreateTexture2D(g_dev, &d, NULL, &s->tex);
    if (SUCCEEDED(hr)) hr = OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)s->tex, NULL, &s->rtv);
    if (SUCCEEDED(hr)) hr = OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)s->tex, NULL, &s->srv);
    REL(s->osrv);   /* made again when needed: a view keeps the game's texture alive */
    if (SUCCEEDED(hr) || failed < 5) LOG("16-bit twin %d: %ux%u for %p, hr %lx", g_nsh, d.Width, d.Height, (void *)r, hr);
    if (FAILED(hr)) { failed++; failed_at = g_frame; REL(s->rtv); REL(s->srv); REL(s->tex); free(s); return NULL; }
    failed = 0; g_sh[g_nsh++] = s; hr = ID3D11Resource_SetPrivateDataInterface(r, &GUID_SHADOW, (IUnknown *)s); IUnknown_Release((IUnknown *)s);
    return SUCCEEDED(hr) ? s : NULL;
}
