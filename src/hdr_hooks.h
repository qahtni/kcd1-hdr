/* The context functions that lead the game into the twins and swap its shaders. Part of kcd_hdr.c. */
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
    KcdOmState om; ID3D11RenderTargetView **v = om.rtv, *old[NSH]; ID3D11Resource *r; int i, j, n = 0, k = 0;
    kcd_om_save(OV, g_ctx, &om);
    for (i = 0; i < 8; i++) if (v[i]) { ID3D11RenderTargetView_GetResource(v[i], &r); ID3D11Resource_Release(r);
        for (j = 0; j < g_nsh; j++) if ((ID3D11Resource *)g_sh[j]->tex == r && g_sh[j]->ortv) { ID3D11RenderTargetView_AddRef(g_sh[j]->ortv); ID3D11RenderTargetView_Release(v[i]); v[i] = g_sh[j]->ortv; n++; break; } }
    if (n) kcd_om_restore(OV, g_ctx, &om);
    kcd_om_release(&om);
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
    if (g_tr && s != g_curps) { PsRec *r = ps_find(s); flush_draws(); if (r) r->used = 1; T("PS %016llx", r ? r->h : 0ull); }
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
/* the twin's picture into the game's own 8-bit texture, for whatever reads that one */
static int sh_back8(Shadow *a)
{
    D3D11_RENDER_TARGET_VIEW_DESC v; ID3D11RenderTargetView *o = NULL; memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    if (FAILED(OD.CreateRenderTargetView(g_dev, a->of, &v, &o))) return 0;
    cb_update(); pass(o, a->srv, a->of == g_bbres && g_scaled ? g_ps_back : g_ps_copy, a->w, a->h); REL(o); return 1;
}
/* the twins' part of a copy. 1 = the copy is done */
static int copy_twins(ID3D11Resource *d, ID3D11Resource *s, UINT x, UINT y, const D3D11_BOX *bx, int part)
{
    Shadow *a, *b; if (!g_active || !g_nsh) return 0;
    a = sh_find(s);
    if (a && a->valid && !g_phase && d == g_bbres) { static int n; int ok = sh_back8(a); if (n++ < 5) LOG("an HDR picture of an earlier frame goes to the screen as 8 bit: %d", ok); b = sh_find(d); if (b) b->valid = 0; return 0; }     /* a frame without 3D: the game draws on in 8 bit */
    if (a && a->valid) { b = sh_get(d);
        /* e.g. the water ripples: worked out in a corner of a screen-sized target, then copied into their own 256x256 texture with mips. The game's copy reads its 8-bit texture. */
        if (!b) { static int n; int ok = sh_back8(a); if (n++ < 5) { char t[200]; resname(d, t, 0); LOG("copy of a %ux%u HDR picture into %s: as 8 bit, %s", a->w, a->h, t, ok ? "done" : "FAILED"); } return 0; }
        if (a->w != b->w || a->h != b->h) part = 1;
        if (part && !b->valid) sh_init(b);
        b->valid = 1; g_st.copies++; if (part) OV->CopySubresourceRegion(g_ctx, (ID3D11Resource *)b->tex, 0, x, y, 0, (ID3D11Resource *)a->tex, 0, bx); else OV->CopyResource(g_ctx, (ID3D11Resource *)b->tex, (ID3D11Resource *)a->tex);
        return 1; }
    b = sh_find(d); if (b && b->valid) { static int n; if (part && n++ < 5) LOG("part of a %ux%u HDR picture overwritten with an ordinary one: the rest of it goes back to SDR", b->w, b->h); b->valid = 0; }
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
    if (!g_tmp.t || g_tmp.w != s->w || g_tmp.h != s->h) { static UINT failed; if (failed && g_frame - failed < 120) return; failed = 0; REL(g_tmp.v); REL(g_tmp.t); ID3D11Texture2D_GetDesc(s->tex, &d); g_tmp.w = s->w; g_tmp.h = s->h; if (FAILED(OD.CreateTexture2D(g_dev, &d, NULL, &g_tmp.t)) || FAILED(OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)g_tmp.t, NULL, &g_tmp.v))) { REL(g_tmp.t); failed = g_frame ? g_frame : 1; LOG("no memory for the menu brightness"); return; } LOG("menus and HUD at %.0f %% of the picture", C.ui); }
    OV->CopyResource(c, (ID3D11Resource *)g_tmp.t, (ID3D11Resource *)s->tex); cb_update(); pass(s->rtv, g_tmp.v, g_ps_ui, s->w, s->h); g_uiv = C.ui; g_scaled = 1;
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
