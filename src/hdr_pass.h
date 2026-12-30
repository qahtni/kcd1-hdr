/* Our full-screen passes: constants, conversion, analysis view. Part of kcd_hdr.c. */
/* ---- own full-screen passes, with a device state of our own ---- */
typedef struct { float paper, peak, scale, g22, start, high, mode, seed, sdr, pattern, scene, hcol, wide, glow, hold, unused; } CB;   /* 64 bytes, as in common.hlsli */
static int g_wine, g_guess; static UINT g_np;   /* Wine/Proton; the display tells no peak; presents since the last new output */
static float g_peak = 1000; static int g_hdr, g_menu, g_pattern, g_uips, g_scaled, g_seen3d, g_holding;   /* output is HDR10 now / menu open / test picture */
static float g_uiv = 100, g_uinew;      /* the HUD brightness this frame's scene was scaled with (the slider may change it after that) / Debug: new value, set where the slider sets it */
static float peak_set(void) { return C.peak > 0 ? C.peak : g_peak; }
static float peak_used(void) { float p = peak_set(); return p < C.paper * 1.2f ? C.paper * 1.2f : p; }      /* there has to be some room above white */
static void cb_update(void)
{
    D3D11_MAPPED_SUBRESOURCE m; CB *b;
    if (FAILED(OV->Map(g_ctx, (ID3D11Resource *)g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    b = m.pData; b->scene = C.paper; b->scale = 100 / C.ui; b->paper = g_scaled ? C.paper * g_uiv / 100 : C.paper; b->peak = g_menu && g_pattern == 1 ? peak_set() : peak_used(); b->g22 = (float)C.g22; b->start = C.start; b->high = C.high; b->hcol = C.hcol; b->wide = g_stock ? 0 : C.wide; b->glow = C.glow; b->mode = (float)C.mode; b->seed = (float)(g_frame & 63); b->sdr = (float)!g_hdr; b->pattern = (float)(g_menu ? g_pattern : 0); b->hold = (float)g_holding; b->unused = 0;
    OV->Unmap(g_ctx, (ID3D11Resource *)g_cb, 0);
}
/* our own drawing state around a pass: a state object, or by hand where there is none (CrossOver's D3DMetal) */
typedef struct { ID3DDeviceContextState *st; KcdCtxState by_hand; } Own;
static void hand_begin(KcdCtxState *s)     /* the shared code calls through the context's table: the runtime's own meanwhile. Then what a state object starts with */
{
    ID3D11DeviceContextVtbl *vt = g_ctx->lpVtbl; ID3D11ShaderResourceView *no[KCD_NSRV]; float one[4] = { 1, 1, 1, 1 }; memset(no, 0, sizeof no);
    g_ctx->lpVtbl = OV; kcd_ctx_save(g_ctx, s); g_ctx->lpVtbl = vt;
    OV->PSSetShaderResources(g_ctx, 0, KCD_NSRV, no); OV->RSSetState(g_ctx, NULL); OV->OMSetBlendState(g_ctx, NULL, one, 0xffffffff); OV->OMSetDepthStencilState(g_ctx, NULL, 0); OV->IASetInputLayout(g_ctx, NULL);
    OV->HSSetShader(g_ctx, NULL, NULL, 0); OV->DSSetShader(g_ctx, NULL, NULL, 0); OV->GSSetShader(g_ctx, NULL, NULL, 0); OV->SetPredication(g_ctx, NULL, 0);
}
static void hand_end(KcdCtxState *s) { ID3D11DeviceContextVtbl *vt = g_ctx->lpVtbl; g_ctx->lpVtbl = OV; kcd_ctx_restore(g_ctx, s); g_ctx->lpVtbl = vt; }
static void own_begin(Own *o)
{
    o->st = NULL;
    if (g_state && C.debug) { static int said; ID3D11UnorderedAccessView *ua[8] = { 0 }; int i, n = 0; if (!said) OV->OMGetRenderTargetsAndUnorderedAccessViews(g_ctx, 0, NULL, NULL, 0, 8, ua); for (i = 0; i < 8; i++) if (ua[i]) { n++; REL(ua[i]); }
        if (n) { said = 1; LOG("our pass: the game has %d pixel shader UAVs bound here", n); } }
    if (g_state) ID3D11DeviceContext1_SwapDeviceContextState(g_ctx1, g_state, &o->st); else hand_begin(&o->by_hand);
}
static void own_end(Own *o) { if (g_state) { ID3D11DeviceContext1_SwapDeviceContextState(g_ctx1, o->st, NULL); REL(o->st); } else hand_end(&o->by_hand); }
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
/* ---- the analysis view: a compute shader measures the finished picture, the numbers come back two frames later; menu.cpp draws them ---- */
static Analysis g_an; static int g_an_ok;      /* 1: g_an holds numbers */
static void analyse(ID3D11ShaderResourceView *srv, ID3D11ShaderResourceView *held)
{
    static ID3D11ComputeShader *cs; static ID3D11Buffer *buf, *back[3]; static ID3D11UnorderedAccessView *uav; static UINT n; static int bad; const UINT zero[4] = { 0, 0, 0, 0 };
    Own own; ID3D11RenderTargetView *nr = NULL; ID3D11ShaderResourceView *in[2] = { srv, held }; ID3D11UnorderedAccessView *nu = NULL; D3D11_MAPPED_SUBRESOURCE m; int i;
    if (bad || !srv) return;
    if (!uav) {
        D3D11_BUFFER_DESC d = { sizeof(Analysis), D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS, 0 }; D3D11_UNORDERED_ACCESS_VIEW_DESC v; HRESULT hr; memset(&v, 0, sizeof v);
        v.Format = DXGI_FORMAT_R32_TYPELESS; v.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; v.Buffer.NumElements = sizeof(Analysis) / 4; v.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
        hr = OD.CreateComputeShader(g_dev, sh_measure, sizeof sh_measure, NULL, &cs); if (SUCCEEDED(hr)) hr = OD.CreateBuffer(g_dev, &d, NULL, &buf);
        d.Usage = D3D11_USAGE_STAGING; d.BindFlags = d.MiscFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; for (i = 0; i < 3 && SUCCEEDED(hr); i++) hr = OD.CreateBuffer(g_dev, &d, NULL, &back[i]);
        if (SUCCEEDED(hr)) hr = OD.CreateUnorderedAccessView(g_dev, (ID3D11Resource *)buf, &v, &uav);
        LOG("analysis view: %s, hr %lx", FAILED(hr) ? "FAILED" : "ready", hr); if (FAILED(hr)) { bad = 1; return; } }
    own_begin(&own);
    OV->OMSetRenderTargets(g_ctx, 1, &nr, NULL); OV->ClearUnorderedAccessViewUint(g_ctx, uav, zero);
    OV->CSSetShader(g_ctx, cs, NULL, 0); OV->CSSetShaderResources(g_ctx, 0, 2, in); OV->CSSetUnorderedAccessViews(g_ctx, 0, 1, &uav, NULL); OV->CSSetConstantBuffers(g_ctx, 13, 1, &g_cb);
    OV->Dispatch(g_ctx, (g_bw + 7) / 8, (g_bh + 7) / 8, 1);
    in[0] = in[1] = NULL; OV->CSSetShaderResources(g_ctx, 0, 2, in); OV->CSSetUnorderedAccessViews(g_ctx, 0, 1, &nu, NULL);
    own_end(&own);
    OV->CopyResource(g_ctx, (ID3D11Resource *)back[n % 3], (ID3D11Resource *)buf); n++;
    if (n >= 3 && SUCCEEDED(OV->Map(g_ctx, (ID3D11Resource *)back[n % 3], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m))) { memcpy(&g_an, m.pData, sizeof g_an); OV->Unmap(g_ctx, (ID3D11Resource *)back[n % 3], 0); g_an_ok = 1; }
}
static void sh_init(Shadow *s)   /* the twin takes over the 8-bit content */
{
    D3D11_SHADER_RESOURCE_VIEW_DESC v; ID3D11ShaderResourceView *o = NULL; memset(&v, 0, sizeof v); v.Format = DXGI_FORMAT_R8G8B8A8_UNORM; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
    if (SUCCEEDED(OD.CreateShaderResourceView(g_dev, s->of, &v, &o))) { pass(s->rtv, o, g_ps_copy, s->w, s->h); REL(o); }
    g_st.inits++;
}
