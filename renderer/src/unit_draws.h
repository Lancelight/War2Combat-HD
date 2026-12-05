#ifndef WAR2_UNIT_DRAWS_H
#define WAR2_UNIT_DRAWS_H

enum { WORKER_EMPTY, WORKER_GOLD, WORKER_LUMBER, WORKER_TYPES };
enum { BODY_TYPES=512, BODY_FRAMES=256, UNIT_DRAW_LIMIT=2048 };
typedef struct { int body, frame, x, y, flipped, team; } UnitDraw;
/* Combat's map is at most 128 tiles per side. Only copy the camera rectangle. */
enum { MAP_SIDE_LIMIT=128 };
typedef struct {
    unsigned cols, rows;
    unsigned short ids[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char dim[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT], dark[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char edges[16][128];
    int visibility_valid;
} TerrainView;
typedef struct { int valid, count; UnitDraw draws[UNIT_DRAW_LIMIT]; TerrainView terrain; } UnitBatch;
void sprite_units_snapshot(UnitBatch *dest);
int sprite_is_building(int body);
int sprite_is_stock_mobile(int body);
int sprite_stock_reference(int body,int frame,const unsigned char *pixels,int width,int height,int x,int y);
int sprite_body_frame(const char *name,int *frame);
#endif
