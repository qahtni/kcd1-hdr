#ifndef KCD_TABLE_WRITE_H
#define KCD_TABLE_WRITE_H
/* Write one entry of a function table (COM object, import table). The KCD mods write to the same tables from threads of their own. A page that is writable already
 * stays as it is, and it is never locked again: that could hit another mod between its unlock and its write. WriteProcessMemory fails instead of crashing if one of
 * them locks it now; then it is tried again. Written once and not looked at again: what stands there a moment later may be another mod's hook that calls ours.
 * 1 = written. 0 = not, GetLastError() says why. kernel32 only. */
static int kcd_table_write(void **p, void *f)
{
    MEMORY_BASIC_INFORMATION m; DWORD o; int i;
    for (i = 0; i < 50; i++) { SIZE_T n = 0;
        if (VirtualQuery(p, &m, sizeof m) && !(m.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            VirtualProtect(p, 8, m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ) ? PAGE_EXECUTE_READWRITE : PAGE_READWRITE, &o);
        if (WriteProcessMemory(GetCurrentProcess(), p, &f, 8, &n) && n == 8) return 1;
        Sleep(i > 10); }
    return 0;
}
#endif
