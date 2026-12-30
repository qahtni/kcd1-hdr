/* Which of the game's pixel shaders get an HDR version. Part of kcd_hdr.c. */
/* ---- pixel shaders the game created ---- */
typedef struct { void *ps; UINT64 h; BYTE *code; UINT len; int used; } PsRec;   /* h: first 8 bytes of the checksum, as written in hex */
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
#define NTONE 256
static struct { void *volatile ps; UINT64 h; int k; ID3D11PixelShader *sat; } g_tone[NTONE]; static volatile int g_ntone;   /* the game's objects of these; k = index in REPL, -1 = a tone map we do not know; ps NULL = free entry */
static int has(const BYTE *b, SIZE_T n, const char *s) { SIZE_T l = strlen(s), i; for (i = 0; i + l <= n; i++) if (b[i] == (BYTE)*s && !memcmp(b + i, s, l)) return 1; return 0; }
static ID3D11PixelShader *ui_sat(const void *code, SIZE_T len);
static void ps_add(void *p, const void *code, SIZE_T len)
{
    UINT64 h; int k, j, tone; UINT i, n; memcpy(&h, (const BYTE *)code + 4, 8); h = _byteswap_uint64(h); tone = has(code, len, "HDRFilmCurve");
    for (k = NREPL - 1; k >= 0 && REPL[k].h != h; k--) {}
    if (k < 0) for (i = 0; i < sizeof UIPS / 8; i++) if (UIPS[i] == h) k = IS_UI;
    EnterCriticalSection(&g_cs);
    if (C.debug) {      /* the trace names shaders and writes their code; nothing else needs the list */
        for (i = ph(p), n = 0; n < NPS && g_ps[i].ps && g_ps[i].ps != p; n++) i = (i + 1) & (NPS - 1);
        if (n < NPS - 1) { free(g_ps[i].code); g_ps[i].code = malloc(len); g_ps[i].len = g_ps[i].code ? (UINT)len : 0; if (g_ps[i].code) memcpy(g_ps[i].code, code, len); g_ps[i].h = h; g_ps[i].used = 0; if (!g_ps[i].ps) g_nps++; g_ps[i].ps = p; } }
    /* the game freed the shader that was at this address: its entry goes (the render thread reads without the lock, so ps is cleared first and set last) */
    for (j = 0; j < g_ntone; j++) if (g_tone[j].ps == p) { if (g_tone[j].h == h) goto out; g_tone[j].ps = NULL; MemoryBarrier(); REL(g_tone[j].sat); }
    if (k != -1 || tone) {
        for (j = 0; j < g_ntone && g_tone[j].ps; j++) {}
        if (j == NTONE) { static int w; if (!w++) LOG("too many tone maps and menu shaders, new ones are left out"); goto out; }
        g_tone[j].h = h; g_tone[j].k = k; g_tone[j].sat = k == IS_UI ? ui_sat(code, len) : NULL; MemoryBarrier(); g_tone[j].ps = p; if (j == g_ntone) g_ntone++;
        if (k == IS_UI) { static int sat, bad; if (g_tone[j].sat) sat++; else bad++; if (sat + bad == 1 || sat + bad == 11 || !g_tone[j].sat) LOG("menu shaders with a limit: %d, without: %d", sat, bad); }
        else LOG("%s %016llx, %u bytes: %s", tone ? "tone map" : "post shader", h, (UINT)len, k >= 0 ? "HDR version ready" : "NO HDR version"); }
out: LeaveCriticalSection(&g_cs);
}
