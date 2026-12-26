/* shared by the plugin (C) and its menu (C++) */
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { float paper, peak, ui, start, high, hcol, wide, glow; int on, force, g22, mode, debug, key, cmp, pad, hint; } Cfg;
extern Cfg C;
typedef struct { int hdr_out, win_hdr, scene, stock, pattern, guess, say; float disp_peak; UINT w, h; char display[64]; } MenuInfo;    /* what the menu shows; stock and pattern (0, 1 peak, 2 white, 3 shadows) are set by it; say = the compare key was just used */
typedef struct { float dx, dy, wheel; int blocked; UINT pad; SHORT lx, ly; } MenuIn;

/* menu.cpp, render thread only */
int  menu_init(void *dev, void *ctx, HWND w);
void menu_frame(void *rtv, MenuInfo *mi, int open);      /* draws the window (or the start-up hint, the compare label) into rtv */
int  menu_wants_close(void);
/* kcd_hdr.c */
void cfg_save(void); void cfg_defaults(void); int win_hdr_set(int on);
/* input.c */
void in_hook(BYTE *whgame); int in_poll(HWND w, int key, int pad);   /* 1 = the menu key was pressed */
void in_block(int on); void in_take(MenuIn *m); int in_char(void);
void LOG(const char *f, ...);
#ifdef __cplusplus
}
#endif
