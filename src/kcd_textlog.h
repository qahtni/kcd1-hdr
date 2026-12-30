#ifndef KCD_TEXTLOG_H
#define KCD_TEXTLOG_H
/* One line with the time at the end of a log file, for plugins with the C runtime. Opened and closed for every line, so that nothing is lost in a crash.
 * The caller holds its lock. Plugins without the C runtime: kcd_log.h and kcd_log_file.h. */
#include <stdio.h>
#include <stdarg.h>
static void kcd_textlog(const WCHAR *path, const char *f, va_list a)
{
    SYSTEMTIME t; FILE *o = _wfopen(path, L"ab"); if (!o) return;
    GetLocalTime(&t); fprintf(o, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds); vfprintf(o, f, a); fputs("\r\n", o); fclose(o);
}
#endif
