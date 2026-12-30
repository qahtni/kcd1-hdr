/* The plugin's folder, log and function tables, on top of kcd1-shared. Part of kcd_hdr.c. */
static WCHAR g_dir[MAX_PATH];
static CRITICAL_SECTION g_cs;

static void wpath(WCHAR *o, const WCHAR *leaf) { lstrcpyW(o, g_dir); lstrcatW(o, L"\\"); lstrcatW(o, leaf); }
void LOG(const char *f, ...)
{
    WCHAR p[MAX_PATH + 40]; va_list a;
    EnterCriticalSection(&g_cs); wpath(p, L"KCDHDR.log"); va_start(a, f); kcd_textlog(p, f, a); va_end(a); LeaveCriticalSection(&g_cs);
}
/* one entry of a function table */
int slot(void **p, void *f) { if (kcd_table_write(p, f)) return 1; LOG("a function table could not be written, error %lu", GetLastError()); return 0; }

#define REL(p) do { if (p) { IUnknown_Release((IUnknown *)(p)); (p) = NULL; } } while (0)
