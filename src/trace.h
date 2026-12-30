/* Debug=1: what the game binds and draws. Part of kcd_hdr.c. */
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
