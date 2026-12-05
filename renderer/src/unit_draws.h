#ifndef WAR2_UNIT_DRAWS_H
#define WAR2_UNIT_DRAWS_H

enum { WORKER_EMPTY, WORKER_GOLD, WORKER_LUMBER, WORKER_TYPES };
enum { BODY_TYPES=512, BODY_FRAMES=256, UNIT_DRAW_LIMIT=2048 };
typedef struct { int body, frame, x, y, flipped, team; } UnitDraw;
/* Combat's map is at most 128 tiles per side. Only copy the camera rectangle. */
enum { MAP_SIDE_LIMIT=128 };
typedef struct {
    unsigned cols, rows, era;
    unsigned short ids[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char dim[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT], dark[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char edges[16][128];
    int visibility_valid;
} TerrainView;
typedef struct { int frame, team, hp, max_hp, tile_x, tile_y, width, height; char name[64]; } SelectedUnit;
typedef struct {
    struct { int frame,x,y; } commands[9];
    unsigned command_count,command_team;
    SelectedUnit selected[9];
    unsigned selected_count;
    unsigned gold, lumber, oil, food, capacity;
    int orc;
} GameplayHud;
typedef struct {
    unsigned side, camera_x, camera_y;
    unsigned short cells[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
} MinimapView;
typedef struct { int valid, count; MinimapView minimap; GameplayHud hud; UnitDraw draws[UNIT_DRAW_LIMIT]; TerrainView terrain; } UnitBatch;
int sprite_gameplay_active(void);
void sprite_units_snapshot(UnitBatch *dest);
int sprite_is_building(int body);
int sprite_is_stock_mobile(int body);
int sprite_stock_reference(int body,int frame,const unsigned char *pixels,int width,int height,int x,int y);
int sprite_body_frame(const char *name,int *frame);
#endif
