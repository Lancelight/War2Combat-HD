#ifndef WAR2_D3D9_SCENE_H
#define WAR2_D3D9_SCENE_H
#include "render_d3d9.h"
BOOL d3d9_scene_init(D3D9RENDERER *renderer, int width, int height);
void d3d9_scene_close(void);
BOOL d3d9_scene_active(void);
void d3d9_scene_begin(int texture, int palette);
void d3d9_scene_end(void);
void d3d9_scene_surface(int pass);
void d3d9_scene_lobby(const BYTE *pixels, int width, int height);
#endif
