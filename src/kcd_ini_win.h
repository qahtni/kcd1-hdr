#ifndef KCD_INI_WIN_H
#define KCD_INI_WIN_H
/* Numbers from an ini file through Windows' own functions, path and section given by the caller. Needs the C runtime (wcstod).
 * Plugins without it: kcd_profile.h. */
#include <stdlib.h>
#include <wchar.h>
/* Call it before the first read. Two ways of saving that Windows' functions do not read, put right in the file:
 * "UTF-8 with BOM" and the section in the first line: Windows does not know the section then and every setting is ignored (wine reads it). The three marks become an
 * empty line. "UTF-16 BE" (Notepad): turned round to "UTF-16 LE", the same length. */
static void kcd_ini_win_mark(const WCHAR *path)
{
    static const BYTE line[3] = { ' ', '\r', '\n' }; BYTE b[4]; DWORD n = 0; HANDLE h;
    h = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL); if (h == INVALID_HANDLE_VALUE) return;
    if (ReadFile(h, b, 4, &n, NULL) && n == 4 && b[0] == 0xef && b[1] == 0xbb && b[2] == 0xbf && b[3] == '[' && !SetFilePointer(h, 0, NULL, FILE_BEGIN)) WriteFile(h, line, 3, &n, NULL);
    else if (n >= 2 && b[0] == 0xfe && b[1] == 0xff) {
        DWORD size = GetFileSize(h, NULL), i; BYTE *a = size <= 1u << 20 ? malloc(size) : NULL, t;
        if (a && !SetFilePointer(h, 0, NULL, FILE_BEGIN) && ReadFile(h, a, size, &n, NULL) && n == size) {
            for (i = 0; i + 1 < size; i += 2) { t = a[i]; a[i] = a[i + 1]; a[i + 1] = t; }
            if (!SetFilePointer(h, 0, NULL, FILE_BEGIN)) WriteFile(h, a, size, &n, NULL);
        }
        free(a);
    }
    CloseHandle(h);
}
/* Where a comment behind a value starts, with the blanks before it: a ";", or a "#" after a blank. No comment: the end of v. */
static __attribute__((unused)) WCHAR *kcd_ini_win_comment(WCHAR *v)
{
    WCHAR *q; for (q = v; *q && *q != ';' && !(*q == '#' && q > v && (q[-1] == ' ' || q[-1] == '\t')); q++) ;
    while (*q && q > v && (q[-1] == ' ' || q[-1] == '\t')) q--;
    return q;
}
/* Write "key=value" (value: at most 63 characters) and keep a comment the player put behind the old value. 0 = could not be written. */
static __attribute__((unused)) int kcd_ini_win_set(const WCHAR *path, const WCHAR *section, const WCHAR *key, const WCHAR *value)
{
    WCHAR old[1024], b[1024 + 64]; size_t n = wcslen(value); if (n > 63) return 0;
    GetPrivateProfileStringW(section, key, L"", old, 1024, path); wcscpy(b, value); wcscpy(b + n, kcd_ini_win_comment(old));
    return WritePrivateProfileStringW(section, key, b, path) != 0;
}
/* A number, with a decimal point or comma. Missing or not a number: d. */
static float kcd_ini_win_float(const WCHAR *path, const WCHAR *section, const WCHAR *key, float d)
{
    WCHAR b[64], *q, *e; double v; GetPrivateProfileStringW(section, key, L"", b, 64, path);
    for (q = b; *q; q++) if (*q == ',') *q = '.';
    v = wcstod(b, &e); return e == b || v != v ? d : (float)v;
}
#endif
