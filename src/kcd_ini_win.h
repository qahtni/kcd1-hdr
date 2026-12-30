#ifndef KCD_INI_WIN_H
#define KCD_INI_WIN_H
/* Numbers from an ini file through Windows' own functions, path and section given by the caller. Needs the C runtime (wcstod).
 * Plugins without it: kcd_profile.h. */
#include <stdlib.h>
/* Saved as "UTF-8 with BOM" and the section in the first line: Windows does not know the section then and every setting is ignored (wine reads it). The three marks
 * become an empty line. Call it before the first read. */
static void kcd_ini_win_mark(const WCHAR *path)
{
    static const BYTE line[3] = { ' ', '\r', '\n' }; BYTE b[4]; DWORD n = 0; HANDLE h;
    h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return;
    if (ReadFile(h, b, 4, &n, NULL) && n == 4 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf && b[3] == '[' && !SetFilePointer(h, 0, NULL, FILE_BEGIN)) WriteFile(h, line, 3, &n, NULL);
    CloseHandle(h);
}
/* A number, with a decimal point or comma. Missing or not a number: d. */
static float kcd_ini_win_float(const WCHAR *path, const WCHAR *section, const WCHAR *key, float d)
{
    WCHAR b[64], *q, *e; double v; GetPrivateProfileStringW(section, key, L"", b, 64, path);
    for (q = b; *q; q++) if (*q == ',') *q = '.';
    v = wcstod(b, &e); return e == b || v != v ? d : (float)v;
}
#endif
