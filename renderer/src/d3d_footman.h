#ifndef D3D_FOOTMAN_H
#define D3D_FOOTMAN_H
#include <d3d9.h>
BOOL d3d_footman_init(IDirect3DDevice9 *device);
void d3d_footman_present(IDirect3DDevice9 *device,int width,int height);
void d3d_footman_close(void);
void sprite_d3d_test_mode(BOOL active);
#endif
