#ifndef BNET_HD_H
#define BNET_HD_H
#include <windows.h>
BOOL bnet_hd_cursor(POINT *screen);
HWND bnet_hd_window_at(POINT native);
BOOL bnet_hd_show_hand(void);
BOOL bnet_hd_active(void);
BOOL bnet_hd_draw_gl(int width, int height);
BOOL bnet_hd_begin(HWND game);
void bnet_hd_dialog(HWND dialog);
void bnet_hd_request_repaint(void);
void bnet_hd_end(void);
#endif
