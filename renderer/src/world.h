#ifndef WAR2_HD_WORLD_H
#define WAR2_HD_WORLD_H
#include <windows.h>
#include "opengl_utils.h"

void world_init(GLuint program,int width,int height);
void world_snapshot_units(void);
int world_has_unit_commands(void);
void world_close(void);
void world_update(const unsigned char *screen,int pitch,const int *palette);
int world_update_multiplayer_dialog(const unsigned char *screen,int pitch);
int world_overlay_dialog(void);
void world_draw_direct(int remastered);
int world_select_gameplay(const int *palette);
void world_draw_gameplay(void);
int world_continuous_winter(void);
void world_present(void);
void world_winter_button(int menu);
RECT graphics_winter_rect(int width,int height);
BOOL graphics_original_winter(void);
BOOL graphics_winter_panel(BOOL available);
#endif
