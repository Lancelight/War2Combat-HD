#ifndef WAR2_UNIT_DRAWS_H
#define WAR2_UNIT_DRAWS_H

enum { WORKER_EMPTY, WORKER_GOLD, WORKER_LUMBER, WORKER_TYPES };
enum { BODY_TYPES=512, BODY_FRAMES=256, UNIT_DRAW_LIMIT=2048 };
typedef struct { int body, frame, x, y, flipped, team; } UnitDraw;
typedef struct { int valid, count; UnitDraw draws[UNIT_DRAW_LIMIT]; } UnitBatch;
void sprite_units_snapshot(UnitBatch *dest);
int sprite_is_building(int body);
int sprite_building_reference(int body,int frame,const unsigned char *pixels,int width,int height,int x,int y);
int sprite_body_frame(const char *name,int *frame);
#endif
