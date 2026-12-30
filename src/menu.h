/* shared by the plugin (C) and its menu (C++) */
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { float paper, peak, ui, start, high, hcol, wide, glow; int on, force, g22, mode, debug, key, cmp, pad, hint, analysis; } Cfg;
extern Cfg C;
/* what shaders/present.hlsl "measure" writes for the analysis view: one 32-bit number each */
enum { WAVE_W = 480, WAVE_H = 160, CIE_W = 150, CIE_H = 170 };
typedef struct { float hi; UINT lo_not, sum4, sum4_high, range[3]; float centre; UINT wave[WAVE_H][WAVE_W], cie[CIE_H][CIE_W]; } Analysis;   /* lo_not: ~ of the darkest spot; sum4: sum of nits x 4; range: pixels in BT.709 / P3 / BT.2020; wave: rows on the PQ scale up to 4000 nits; cie: x, y in steps of 0.005 */
typedef struct { int hdr_out, wine, scene, stock, pattern, guess, say, hint; float disp_peak, peak; UINT w, h; char display[64]; const Analysis *an; } MenuInfo;    /* what the menu shows; stock and pattern (0, 1 peak, 2 white, 3 shadows) are set by it; say = the compare key was just used */
typedef struct { float dx, dy, wheel; int blocked; UINT pad; SHORT lx, ly; } MenuIn;

/* menu.cpp, render thread only */
int  menu_init(void *dev, void *ctx, HWND w);
void menu_frame(void *rtv, MenuInfo *mi, int open);      /* draws the window (or the start-up hint, the compare label) into rtv */
int  menu_wants_close(void);
/* kcd_hdr.c */
void cfg_save(void); void cfg_defaults(void); void hint_done(void); int win_hdr_set(int on);
int slot(void **p, void *f);
/* input.c */
void in_hook(BYTE *whgame); int in_alt(void); int in_poll(HWND w, int key, int pad);   /* 1 = the menu key was pressed */
void in_block(int on); void in_take(MenuIn *m); int in_char(void);
void LOG(const char *f, ...);
#ifdef __cplusplus
}
#endif
