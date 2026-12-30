/* The screen: swap chain, HDR10 output, menu, interface for the DLSS mod. Part of kcd_hdr.c. */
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
/* After a failed resize there may be no way to the screen's buffer: ask for it again. 0 = still none, then nothing is presented (an old picture would come up). */
static int screen_again(void)
{
    static int n; ID3D11Texture2D *b = NULL; HRESULT hr; if (g_nortv) { g_nortv = 0; REL(S.rtv[0]); } if (S.rtv[0]) return 1; if (!S.bb) return 0;
    hr = IDXGISwapChain4_GetBuffer(S.sc, 0, &IID_ID3D11Texture2D, (void **)&b); if (SUCCEEDED(hr)) hr = OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)b, NULL, &S.rtv[0]); REL(b);
    if (n++ < 5) LOG("the screen's buffer was missing, taken again: hr %lx", hr); return SUCCEEDED(hr);
}
static struct { ID3D11Texture2D *t; ID3D11RenderTargetView *r; ID3D11ShaderResourceView *v; } g_win;      /* frames without 3D: the screen with our windows on it */
static void win_free(void) { REL(g_win.v); REL(g_win.r); REL(g_win.t); }
static void bufs_free(void) { win_free(); g_bbres = NULL; REL(S.rtv[0]); REL(S.bbrtv); REL(S.bbsrv); REL(S.bb); }
/* "fullscreen" = a borderless window over the monitor (HDR needs no exclusive mode); on its own thread, the window's thread may wait for us */
static DWORD WINAPI cover_thread(LPVOID a)
{
    MONITORINFO mi; LONG_PTR st; RECT r; HWND w = a; mi.cbSize = sizeof mi;
    if (S.fs && IsWindow(w) && !IsIconic(w) && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi)) { st = GetWindowLongPtrW(w, GWL_STYLE);
        if (st & (WS_CAPTION | WS_THICKFRAME)) SetWindowLongPtrW(w, GWL_STYLE, (st & ~(LONG_PTR)(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX)) | WS_POPUP);
        if (S.fs && GetWindowRect(w, &r) && (!EqualRect(&r, &mi.rcMonitor) || (st & WS_CAPTION))) SetWindowPos(w, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_NOOWNERZORDER); }
    InterlockedExchange(&S.cover, 0); return 0;
}
static void cover(void) { HANDLE t; if (InterlockedExchange(&S.cover, 1)) return; t = CreateThread(NULL, 0, cover_thread, S.wnd, 0, NULL); if (t) CloseHandle(t); else S.cover = 0; }

static HRESULT STDMETHODCALLTYPE s_QI(IDXGISwapChain *t, REFIID id, void **o)
{ if (IsEqualGUID(id, &IID_IUnknown) || IsEqualGUID(id, &IID_IDXGIObject) || IsEqualGUID(id, &IID_IDXGIDeviceSubObject) || IsEqualGUID(id, &IID_IDXGISwapChain)) { *o = t; InterlockedIncrement(&S.ref); return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE s_AddRef(IDXGISwapChain *t) { return InterlockedIncrement(&S.ref); }
static ULONG STDMETHODCALLTYPE s_Release(IDXGISwapChain *t) { LONG n = InterlockedDecrement(&S.ref); if (!n) { LOG("swap chain released after %u frames", g_frame); g_active = g_phase = 0; unhook_context(); bufs_free(); REL(S.sc); if (g_ctx && OV) OV->Flush(g_ctx); } return n; }      /* without the Flush D3D11 keeps the window for a while, and a new chain for it fails */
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
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void **)&o6))) { if (SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) && d.Monitor == g_mon) { on = d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020; g_peak = d.MaxLuminance;
                g_guess = d.MaxLuminance < 100 || (g_wine && d.MaxLuminance > 1498 && d.MaxLuminance < 1500 && d.MaxFullFrameLuminance > 798 && d.MaxFullFrameLuminance < 800); if (g_guess) g_peak = 1000;   /* DXVK's placeholder for a display that tells nothing */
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
    static float last; float pk = peak_used(); if (!S.sc) return; g_np++;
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

static ID3D11ShaderResourceView *g_src2d;      /* what a frame without 3D shows: the screen, or the copy with our windows */
static void menu(int hdr, Shadow *s)
{
    static int up, shown, was, say; static Cfg now; static UINT64 at; MenuInfo mi; int d, an, hint; Own own; ID3D11RenderTargetView *rt; ID3D11DeviceContextVtbl *vt;
    if (in_poll(S.wnd, C.key, C.pad)) { g_menu = !g_menu; if (g_menu) in_block(1); else { in_block(0); cfg_save(); } if (!shown) LOG("menu opened"); shown = 1; C.hint = 2; }
    if (g_uinew > 0) { C.ui = g_uinew; g_uinew = 0; g_shot = 1; }
    if (g_menu && memcmp(&C, &now, sizeof C)) { now = C; at = GetTickCount64(); } if (g_menu && GetTickCount64() - at > 1500 && memcmp(&C, &g_saved, sizeof C)) cfg_save();      /* also while it is open: the game may be quit with the window on the screen */
    d = g_hdr && C.cmp && GetForegroundWindow() == S.wnd && (GetAsyncKeyState(C.cmp) & 0x8000); if (d && !was && !in_alt()) { g_stock = !g_stock; say = 120; LOG("compare key: %s", g_stock ? "original picture" : "HDR"); } was = d; if (say) say--;
    an = C.analysis && g_hdr && g_an_ok && !(g_menu && g_pattern); hint = !g_menu && !say && C.hint == 1 && (hdr || (!g_hdr && g_seen3d)); if (!g_menu && !say && !an && !hint) return;
    memset(&mi, 0, sizeof mi); mi.hdr_out = g_hdr; mi.scene = hdr; mi.stock = g_stock; mi.pattern = g_pattern; mi.say = say; mi.disp_peak = g_peak; mi.guess = g_guess; mi.w = g_bw; mi.h = g_bh; mi.hint = hint; mi.an = an ? &g_an : NULL; mi.peak = peak_used(); mi.wine = g_wine;
    if (!S.bbrtv && FAILED(OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)S.bb, NULL, &S.bbrtv))) return;
    rt = hdr ? s->rtv : S.bbrtv;
    if (!hdr) {     /* the game draws on in this screen (saving): our windows go on a copy, else they would stay in it */
        if (!g_win.t) { D3D11_TEXTURE2D_DESC t; ID3D11Texture2D_GetDesc(S.bb, &t); t.MipLevels = t.ArraySize = 1; t.Usage = D3D11_USAGE_DEFAULT; t.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE; t.CPUAccessFlags = t.MiscFlags = 0;
            if (FAILED(OD.CreateTexture2D(g_dev, &t, NULL, &g_win.t)) || FAILED(OD.CreateRenderTargetView(g_dev, (ID3D11Resource *)g_win.t, NULL, &g_win.r)) || FAILED(OD.CreateShaderResourceView(g_dev, (ID3D11Resource *)g_win.t, NULL, &g_win.v))) win_free(); }
        if (g_win.t) { OV->CopyResource(g_ctx, (ID3D11Resource *)g_win.t, (ID3D11Resource *)S.bb); rt = g_win.r; g_src2d = g_win.v; } }
    own_begin(&own); vt = g_ctx->lpVtbl; g_ctx->lpVtbl = OV;       /* ImGui's backend talks to the plain context */
    if (!up) { up = menu_init(g_dev, g_ctx, S.wnd) ? 1 : -1; LOG("menu %s, key %s", up > 0 ? "ready" : "FAILED", key_name(C.key)); }
    if (up > 0) menu_frame(rt, &mi, g_menu); else if (g_menu) { g_menu = 0; in_block(0); }      /* no window: the game keeps its input */
    g_ctx->lpVtbl = vt; own_end(&own);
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
    if (C.analysis && g_hdr) { g_holding = hold; cb_update(); analyse(hdr ? s->srv : S.bbsrv, hold ? s->srv : NULL); g_holding = 0; } else g_an_ok = 0;
    g_src2d = S.bbsrv; menu(hdr, s); cb_update(); g_t1 = hold ? s->srv : NULL; pass(out, hdr ? s->srv : g_src2d, hold ? g_ps_hold : g_ps_out, g_bw, g_bh); g_t1 = NULL; gpu_mark(1);
    if ((hdr || (!g_hdr && g_seen3d)) && !first) { first = 1; LOG("first %s frame: %u", hdr ? "HDR" : "3D (SDR)", g_frame); }
    if (g_shot && !--g_shot) { ID3D11Resource *b = NULL; dump_tex(hdr ? s->tex : S.bb, L"KCDHDR_shot_scene.raw"); ID3D11RenderTargetView_GetResource(out, &b); dump_tex((ID3D11Texture2D *)b, L"KCDHDR_shot_out.raw"); REL(b); LOG("shot: frame %u, hdr %d, stock %d", g_frame, hdr, g_stock); }
    { static int n2; n2 = hdr || g_stock ? 0 : n2 + 1; if (g_auto2d && n2 == g_auto2d) { g_want = 1; g_shot = 2; g_auto2d = 0; LOG("%d frames without 3D", n2); } }
    if (s) s->valid = 0;
    own_rt_back(); sh_sweep(); g_scaled = 0;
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
    if (!screen_again()) { Shadow *s = sh_find(g_bbres); g_phase = g_scaled = 0; if (s) s->valid = 0; own_rt_back(); sh_sweep(); hr = ID3D11Device_GetDeviceRemovedReason(g_dev); frame_end(); return hr; }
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
    { IDXGIFactory *pf = NULL; if (SUCCEEDED(IDXGISwapChain1_GetParent(s1, &IID_IDXGIFactory, (void **)&pf))) { IDXGIFactory_MakeWindowAssociation(pf, S.wnd, DXGI_MWA_NO_WINDOW_CHANGES | DXGI_MWA_NO_ALT_ENTER); REL(pf); } }     /* DXGI's own Alt+Enter would switch to exclusive fullscreen behind our back */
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
{ if (!g_active || !o || o->size < sizeof *o) return 0; o->version = KCDHDR_API_VERSION; o->hdr = (UINT)g_hdr; o->paper_white = C.paper; o->peak = peak_used(); return 1; }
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
    { UINT w = d->BufferDesc.Width, h = d->BufferDesc.Height; RECT r; if ((!w || !h) && GetClientRect(d->OutputWindow, &r)) { w = r.right; h = r.bottom; }
      if (w < 320 || h < 200) { LOG("a swap chain of %ux%u is not the game's, left alone", w, h); return o_csc(f, dev, d, out); } }     /* overlays make small ones to find their entry points */
    LOG("the game's swap chain: %ux%u format %u buffers %u windowed %d flags %x", d->BufferDesc.Width, d->BufferDesc.Height, d->BufferDesc.Format, d->BufferCount, d->Windowed, d->Flags);
    { HMODULE m = GetModuleHandleW(L"KCDDLSS.asi"); int (*own)(void) = m ? (void *)GetProcAddress(m, "KCDDLSS_OwnsSwapChain") : NULL;
      if (m && !own) { LOG("KCDDLSS.asi is older than 1.2.0 and hangs together with this mod: no HDR. Update the DLSS mod or remove one of the two."); return o_csc(f, dev, d, out); }
      if (own && own()) { LOG("KCDDLSS owns the swap chain (frame generation)"); return o_csc(f, dev, d, out); } }
    if (S.host && !S.bb) { LOG("the host has let go: a swap chain of our own"); S.host = 0; }
    if (C.on && !S.sc && !S.host && SUCCEEDED(IUnknown_QueryInterface(dev, &IID_ID3D11Device, (void **)&d11))) { hr = make_chain(f, (IUnknown *)d11, d, out); ID3D11Device_Release(d11); if (SUCCEEDED(hr)) return hr; }
    return o_csc(f, dev, d, out);
}
