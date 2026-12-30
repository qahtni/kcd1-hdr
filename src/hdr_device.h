/* Start on the game's device: context table, shaders, constants. Part of kcd_hdr.c. */
static void patch(void *vt, size_t off, void *fn) { slot((void **)((BYTE *)vt + off), fn); }
static void *g_vt[KCD_CTX_N];
static int hook_context(void)
{
    ID3D11DeviceContextVtbl *o = kcd_ctx_table(g_ctx, g_vt); if (!o) return 0; OV = o;
#define TAKE(m, f) KCD_CTX_TAKE(g_vt, m, f)
    TAKE(PSSetShader, h_PSSetShader); TAKE(OMSetRenderTargets, h_OMSetRenderTargets); TAKE(OMSetRenderTargetsAndUnorderedAccessViews, h_OMSetRTUAV); TAKE(PSSetShaderResources, h_PSSetSRV);
    TAKE(CopyResource, h_CopyResource); TAKE(CopySubresourceRegion, h_CopySub); TAKE(ClearRenderTargetView, h_ClearRTV);
    TAKE(Draw, h_Draw); TAKE(DrawIndexed, h_DrawIndexed); TAKE(DrawInstanced, h_DrawInst); TAKE(DrawIndexedInstanced, h_DrawIdxInst);
    if (C.debug) TAKE(CSSetShaderResources, h_CSSetSRV);
    g_ctx->lpVtbl = (ID3D11DeviceContextVtbl *)g_vt;
    return 1;
}
static int rehook_context(void) { if (g_ctx->lpVtbl == (void *)g_vt) return 1; if (g_ctx->lpVtbl != OV) return hook_context(); g_ctx->lpVtbl = (ID3D11DeviceContextVtbl *)g_vt; return 1; }   /* same table again: other mods may have put their entries into it */
static void unhook_context(void) { if (g_ctx && g_ctx->lpVtbl == (void *)g_vt) g_ctx->lpVtbl = OV; }

#ifdef HAND_STATE     /* test build: the way of a device without state objects */
#define NO_STATE_TEST { REL(g_state); hr = E_NOTIMPL; }
#else
#define NO_STATE_TEST
#endif
static int device_start(ID3D11Device *dev)
{
    ID3D11Device1 *d1 = NULL; D3D11_BUFFER_DESC b; D3D_FEATURE_LEVEL fl = ID3D11Device_GetFeatureLevel(dev); HRESULT hr; const char *at = "D3D11.1"; static int ok;
    if (g_dev) return g_dev == dev && ok && rehook_context();
    g_dev = dev; OD = *dev->lpVtbl;
    hr = ID3D11Device_QueryInterface(dev, &IID_ID3D11Device1, (void **)&d1); if (FAILED(hr)) goto bad;
    ID3D11Device_GetImmediateContext(dev, &g_ctx); hr = ID3D11DeviceContext_QueryInterface(g_ctx, &IID_ID3D11DeviceContext1, (void **)&g_ctx1); if (FAILED(hr)) goto bad;
    at = "state object"; hr = ID3D11Device1_CreateDeviceContextState(d1, ID3D11Device_GetCreationFlags(dev) & D3D11_CREATE_DEVICE_SINGLETHREADED ? D3D11_1_CREATE_DEVICE_CONTEXT_STATE_SINGLETHREADED : 0, &fl, 1, D3D11_SDK_VERSION, &IID_ID3D11Device, NULL, &g_state); NO_STATE_TEST if (hr == E_NOTIMPL && C.force) { g_state = NULL; LOG("no state objects here (CrossOver's D3DMetal): own way, untested"); } else if (FAILED(hr)) goto bad;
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
    REL(d1); LOG("device %p, context %p hooked", (void *)dev, (void *)g_ctx); return ok = 1;
bad:
    LOG("%s failed, hr %lx: no HDR", at, hr); REL(d1); return 0;
}
