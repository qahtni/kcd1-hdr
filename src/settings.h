/* The values of KCDHDR.ini. Part of kcd_hdr.c. */
/* ---- settings (KCDHDR.ini, [HDR]) ---- */
Cfg C;
static float inif(const WCHAR *k, float d) { WCHAR p[MAX_PATH + 40]; wpath(p, L"KCDHDR.ini"); return kcd_ini_win_float(p, L"HDR", k, d); }      /* no number there: the usual value */
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static const struct { const char *n; int vk; } KEYS[] = { { "None", 0 }, { "Insert", VK_INSERT }, { "Delete", VK_DELETE }, { "Home", VK_HOME }, { "End", VK_END }, { "PageUp", VK_PRIOR }, { "PageDown", VK_NEXT }, { "Pause", VK_PAUSE }, { "ScrollLock", VK_SCROLL } };
const char *key_name(int vk) { static char b[8]; UINT i; if (vk >= VK_F1 && vk <= VK_F24) { sprintf(b, "F%d", vk - VK_F1 + 1); return b; } for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) if (KEYS[i].vk == vk) return KEYS[i].n; sprintf(b, "0x%02X", vk & 255); return b; }
static int key_read(const WCHAR *name, const WCHAR *def, int vk)
{
    WCHAR p[MAX_PATH + 40], w[256]; char b[32]; UINT i; wpath(p, L"KCDHDR.ini"); GetPrivateProfileStringW(L"HDR", name, def, w, 256, p); *kcd_ini_win_comment(w) = 0; for (i = 0; w[i] && i < 31; i++) b[i] = (char)w[i];
    b[i] = 0; if ((b[0] == 'F' || b[0] == 'f') && atoi(b + 1) >= 1 && atoi(b + 1) <= 24) return VK_F1 + atoi(b + 1) - 1;
    for (i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++) if (!_stricmp(b, KEYS[i].n)) return KEYS[i].vk;
    if (b[0] == '0' && (b[1] | 32) == 'x') { long v = strtol(b, NULL, 16); if (v > 0 && v < 255) return (int)v; }
    LOG("%ls = %s is not a key this mod knows, %ls taken", name, b, def); return vk;
}
static int g_nortv;      /* test command: lose the way to the screen's buffer */
static Cfg g_saved;      /* the settings as they are in the file */
static void cfg_load(void)
{
    { WCHAR p[MAX_PATH + 40]; wpath(p, L"KCDHDR.ini"); kcd_ini_win_mark(p); }
    C.on = (int)inif(L"Enabled", 1); C.force = (int)inif(L"Force", 0); C.debug = (int)inif(L"Debug", 0); C.key = key_read(L"MenuKey", L"F10", VK_F10); C.cmp = key_read(L"CompareKey", L"F9", VK_F9); C.pad = (int)inif(L"MenuPad", 1); C.hint = (int)inif(L"Hint", 1);
    C.paper = clampf(inif(L"PaperWhite", 205), 60, 1000); C.ui = inif(L"UIBrightness", 100); C.ui = C.ui <= 0 ? 100 : clampf(C.ui, 20, 150); C.peak = clampf(inif(L"PeakBrightness", 0), 0, 10000);
    C.start = clampf(inif(L"HighlightStart", 0.3f), 0.05f, 0.95f); C.high = clampf(inif(L"Highlights", 1), 0, 1.5f); C.g22 = (int)inif(L"Gamma22", 1);
    C.hcol = clampf(inif(L"HighlightColor", 0.7f), 0, 1); C.wide = clampf(inif(L"WideColor", 1), 0, 1); C.glow = clampf(inif(L"Glow", 0.75f), 0, 2); g_saved = C;
}
void cfg_defaults(void) { C.paper = 205; C.ui = 100; C.peak = 0; C.start = 0.3f; C.high = 1; C.hcol = 0.7f; C.wide = 1; C.glow = 0.75f; C.g22 = 1; C.mode = C.analysis = 0; }
void cfg_save(void)
{
    WCHAR p[MAX_PATH + 40], b[32]; int ok = 1; wpath(p, L"KCDHDR.ini");
#define SAVE(k, f, v) swprintf(b, 32, f, v); ok &= kcd_ini_win_set(p, L"HDR", k, b)
    SAVE(L"PaperWhite", L"%.0f", C.paper); SAVE(L"UIBrightness", L"%.0f", C.ui); SAVE(L"PeakBrightness", L"%.0f", C.peak); SAVE(L"HighlightStart", L"%.2f", C.start); SAVE(L"Highlights", L"%.2f", C.high); SAVE(L"HighlightColor", L"%.2f", C.hcol); SAVE(L"WideColor", L"%.2f", C.wide); SAVE(L"Glow", L"%.2f", C.glow); SAVE(L"Gamma22", L"%d", C.g22); SAVE(L"Hint", L"%d", C.hint == 1);
    g_saved = C; LOG("settings %s: paper white %.0f, UI %.0f %%, peak %.0f, highlights from %.2f x %.2f, colour %.2f, wide %.2f, glow %.2f, gamma 2.2 %d", ok ? "saved" : "NOT SAVED (no right to write KCDHDR.ini)", C.paper, C.ui, C.peak, C.start, C.high, C.hcol, C.wide, C.glow, C.g22);
}

void hint_done(void) { WCHAR p[MAX_PATH + 40]; C.hint = 2; wpath(p, L"KCDHDR.ini"); kcd_ini_win_set(p, L"HDR", L"Hint", L"0"); }      /* shown to the end once */
