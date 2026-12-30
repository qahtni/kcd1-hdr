/* Debug=1: commands from KCDHDR.cmd. Part of kcd_hdr.c. */
/* ---- debug commands: a file KCDHDR.cmd next to the plugin ---- */
static void dump_ps(void)
{
    WCHAR p[MAX_PATH + 80], d[MAX_PATH + 40]; int i, n = 0; wpath(d, L"KCDHDR_dump"); CreateDirectoryW(d, NULL);
    for (i = 0; i < NPS; i++) if (g_ps[i].ps && g_ps[i].used) { FILE *f; swprintf(p, MAX_PATH + 80, L"%ls\\%016llx.dxbc", d, g_ps[i].h); f = _wfopen(p, L"wb"); if (f) { fwrite(g_ps[i].code, 1, g_ps[i].len, f); fclose(f); n++; } }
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
    f = _wfopen(p, L"rb"); if (!f) return; n = fread(b, 1, 255, f); b[n] = 0; fclose(f);
    if (!DeleteFileW(p)) { static int n; SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); if (!DeleteFileW(p)) { if (!n++) LOG("KCDHDR.cmd cannot be deleted, so it is not run"); return; } }
    for (t = strtok(b, ";\r\n"); t; t = strtok(NULL, ";\r\n")) {
        while (*t == ' ') t++;
        if (!strncmp(t, "trace", 5)) g_want = 1; else if (!strncmp(t, "auto2d", 6)) g_auto2d = 1 + atoi(t + 6); else if (!strncmp(t, "shot", 4)) g_shot = 1 + atoi(t + 4); else if (!strncmp(t, "ini", 3)) { cfg_load(); if (g_dev) out_mode(); }
        else if (sscanf(t, "stock %f", &v) == 1) g_stock = v != 0; else if (sscanf(t, "paper %f", &v) == 1) C.paper = v; else if (sscanf(t, "ui %f", &v) == 1) C.ui = clampf(v, 20, 150); else if (sscanf(t, "uislider %f", &v) == 1) g_uinew = clampf(v, 20, 150); else if (sscanf(t, "peak %f", &v) == 1) C.peak = v;
        else if (sscanf(t, "start %f", &v) == 1) C.start = v; else if (sscanf(t, "high %f", &v) == 1) C.high = v; else if (sscanf(t, "hcol %f", &v) == 1) C.hcol = v; else if (sscanf(t, "wide %f", &v) == 1) C.wide = v; else if (sscanf(t, "glow %f", &v) == 1) C.glow = v; else if (sscanf(t, "g22 %f", &v) == 1) C.g22 = (int)v; else if (sscanf(t, "mode %f", &v) == 1) C.mode = (int)v; else if (sscanf(t, "analysis %f", &v) == 1) C.analysis = v != 0; else if (sscanf(t, "menu %f", &v) == 1) { g_menu = v != 0; in_block(g_menu); } else if (sscanf(t, "force %f", &v) == 1) { C.force = (int)v; out_mode(); } else if (sscanf(t, "winhdr %f", &v) == 1) win_hdr_set((int)v); else if (sscanf(t, "pattern %f", &v) == 1) g_pattern = (int)v;
        else if (sscanf(t, "nosat %f", &v) == 1) g_nosat = v != 0; else if (sscanf(t, "nohold %f", &v) == 1) g_nohold = v != 0; else if (!strncmp(t, "nortv", 5)) g_nortv = 1; else if (!strncmp(t, "stat", 4)) { static DWORD t0; static UINT f0; DWORD now = GetTickCount(); LOG("%.1f fps over %.1f s", (g_frame - f0) * 1000.0 / (now - t0 + 1), (now - t0) / 1000.0); t0 = now; f0 = g_frame; if (g_qn) LOG("GPU, tone map to output: %.3f ms (%u frames), %s", g_qsum / g_qn, g_qn, g_stock || !g_hdr ? "original" : "HDR"); g_qsum = 0; g_qn = 0; LOG("frame %u: %d twins, since last: %u targets, %u inputs, %u copies redirected, %u taken over half way, %u denied", g_frame, g_nsh, g_st.redir, g_st.srv, g_st.copies, g_st.inits, g_st.denied); memset(&g_st, 0, sizeof g_st);
            if (g_an_ok) { UINT lo = ~g_an.lo_not, all = g_an.range[0] + g_an.range[1] + g_an.range[2]; float l; memcpy(&l, &lo, 4); LOG("analysis: max %.1f avg %.2f min %.4f middle %.2f nits, %u pixels: BT.709 %u, P3 %u, BT.2020 %u", g_an.hi, (g_an.sum4_high * 4294967296.0 + g_an.sum4) / 4 / (all ? all : 1), l, g_an.centre, all, g_an.range[0], g_an.range[1], g_an.range[2]); } }
        else { LOG("unknown command: %s", t); continue; }
        LOG("command: %s", t);
    }
}
