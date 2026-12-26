/* The game's menus rely on their 8-bit target cutting off what a shader returns below 0 or above 1: a map label fades out past zero (alpha -0.28). In our
 * 16-bit twin that would take light away (black patches). So their shaders get a twin with the limit in the last instruction (movc o0 -> movc_sat o0). */
#pragma once
#include <math.h>
#include <string.h>
static void md5_block(unsigned s[4], const unsigned *x)
{
    static const unsigned char R[16] = { 7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21 }; static unsigned K[64]; unsigned a = s[0], b = s[1], c = s[2], d = s[3], f, t; int i, g, r;
    if (!K[63]) for (i = 0; i < 64; i++) K[i] = (unsigned)(long long)floor(fabs(sin(i + 1.0)) * 4294967296.0);
    for (i = 0; i < 64; i++) {
        if (i < 16) { f = (b & c) | (~b & d); g = i; } else if (i < 32) { f = (d & b) | (~d & c); g = (5 * i + 1) & 15; } else if (i < 48) { f = b ^ c ^ d; g = (3 * i + 5) & 15; } else { f = c ^ (b | ~d); g = (7 * i) & 15; }
        t = d; d = c; c = b; f += a + K[i] + x[g]; r = R[(i / 16) * 4 + (i & 3)]; b += f << r | f >> (32 - r); a = t; }
    s[0] += a; s[1] += b; s[2] += c; s[3] += d;
}
static void dxbc_sum(const unsigned char *b, unsigned len, unsigned s[4])    /* the checksum of a compiled shader: MD5 with its own ending */
{
    unsigned n = len - 20, l = n & 63, i, x[16]; const unsigned char *p = b + 20; s[0] = 0x67452301; s[1] = 0xefcdab89; s[2] = 0x98badcfe; s[3] = 0x10325476;
    for (i = 0; i + 64 <= n; i += 64) { memcpy(x, p + i, 64); md5_block(s, x); }
    p += i; memset(x, 0, 64);
    if (l >= 56) { memcpy(x, p, l); ((unsigned char *)x)[l] = 0x80; md5_block(s, x); memset(x, 0, 64); } else { memcpy(x + 1, p, l); ((unsigned char *)(x + 1))[l] = 0x80; }
    x[0] = n * 8; x[15] = (n * 2) | 1; md5_block(s, x);
}
static int uisat_patch(unsigned char *b, unsigned len)     /* 1 = done; anything unexpected = 0 and b is untouched */
{
    unsigned sum[4], *w = (unsigned *)b, i, n = len / 4, at = 0, hits = 0;
    if (len < 64 || len & 3) return 0;
    dxbc_sum(b, len, sum); if (memcmp(sum, b + 4, 16) || w[7] > 32 || 8 + w[7] > n) return 0;
    for (i = 0; i < w[7]; i++) {
        unsigned c = w[8 + i] / 4, e; if (c + 4 > n || (w[c] != 0x58454853 && w[c] != 0x52444853)) continue;     /* SHEX, SHDR */
        e = c + 2 + w[c + 1] / 4; if (e > n) return 0;
        for (c += 4; c + 1 < e;) { unsigned op = w[c] & 0x7ff, l = op == 53 ? w[c + 1] : (w[c] >> 24) & 127; if (!l) return 0; if (op == 55 && ((w[c + 1] >> 12) & 255) == 2) { at = c; hits++; } c += l; } }
    if (hits != 1) return 0;
    w[at] |= 0x2000; dxbc_sum(b, len, sum); memcpy(b + 4, sum, 16); return 1;
}
