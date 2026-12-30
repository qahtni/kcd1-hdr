#ifndef KCD_CTXTABLE_H
#define KCD_CTXTABLE_H
/* A function table of our own for one D3D11 context, instead of changes in the runtime's table. The runtime rewrites its own table all the time, so every entry we
 * do not take jumps through the live one: mov rax, &entry; jmp [rax].
 * vt gets KCD_CTX_N entries. Returns the runtime's table (call the original functions through it), NULL = no memory, nothing changed.
 * Then replace entries with KCD_CTX_TAKE, and only after that point ctx->lpVtbl at vt. */
#include <stddef.h>
#define KCD_CTX_N 256
#define KCD_CTX_TAKE(vt, member, fn) ((vt)[offsetof(ID3D11DeviceContextVtbl, member) / 8] = (void *)(fn))
static ID3D11DeviceContextVtbl *kcd_ctx_table(ID3D11DeviceContext *ctx, void **vt)
{
    BYTE *t = VirtualAlloc(NULL, KCD_CTX_N * 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); DWORD old; int i; ID3D11DeviceContextVtbl *live = (ID3D11DeviceContextVtbl *)ctx->lpVtbl;
    if (!t) return NULL;
    for (i = 0; i < KCD_CTX_N; i++) { BYTE *p = t + i * 16; ULONG_PTR a = (ULONG_PTR)((void **)live + i); int k; p[0] = 0x48; p[1] = 0xb8; for (k = 0; k < 8; k++) p[2 + k] = (BYTE)(a >> (8 * k)); p[10] = 0xff; p[11] = 0x20; vt[i] = p; }
    VirtualProtect(t, KCD_CTX_N * 16, PAGE_EXECUTE_READ, &old); FlushInstructionCache(GetCurrentProcess(), t, KCD_CTX_N * 16);
    return live;
}
#endif
