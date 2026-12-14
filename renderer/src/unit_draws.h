#ifndef WAR2_UNIT_DRAWS_H
#define WAR2_UNIT_DRAWS_H

enum { WORKER_EMPTY, WORKER_GOLD, WORKER_LUMBER, WORKER_TYPES };
enum { BODY_TYPES=512, EFFECT_TYPES=29, BODY_FRAMES=256, UNIT_DRAW_LIMIT=2048 };
enum { AIR_SHADOW=BODY_TYPES+EFFECT_TYPES, SPELL_CHARM, DRAW_TYPES };
typedef struct { int body, frame, x, y, flipped, team, center_x, center_y; const void *subject;
    unsigned char target_color;
    unsigned short target_width,target_height,hp;
} UnitDraw;
/* Combat's map is at most 128 tiles per side. Only copy the camera rectangle. */
enum { MAP_SIDE_LIMIT=128 };
typedef struct {
    unsigned cols, rows, era;
    unsigned short ids[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char dim[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT], dark[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char edges[16][128];
    int visibility_valid;
} TerrainView;
/* A terrain tile disappears only when both masks cover every pixel. */
static inline int terrain_black(unsigned dim,unsigned dark){
    return dim==16 && dark==16;
}
typedef struct { int frame, team, hp, mana, max_hp, draw_index, box_width, box_height; char name[64]; } SelectedUnit;
typedef struct {
    char title[160];
    int title_x,title_y,title_right;
    struct { unsigned amount; int x,y,right; } cost[3];
} CommandStatus;
typedef struct {
    struct { int frame,x,y,active; } commands[9];
    unsigned command_count,command_team;
    SelectedUnit selected[9];
    unsigned selected_count;
    struct { int x,y,cols,rows; unsigned char cells[16]; } placement;
    int resource_x[4];
    unsigned gold, lumber, oil, food, capacity;
    int orc,multiplayer,dragging,drag_x,drag_y,drag_w,drag_h,chat_y,chat_spacing;
    CommandStatus command_status;
    char messages[14][192];
    struct { char prompt[96],text[256]; int active,x,y,width; } input;
} GameplayHud;
typedef struct {
    unsigned side, camera_x, camera_y;
    unsigned short cells[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    /* Partially exposed terrain omitted from the minimap. Keep its IDs
       separate so markers, wildlife and the minimap retain their visibility
       rules, including when a forest straddles the camera boundary. */
    unsigned short fringe[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    unsigned char markers[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
} MinimapView;
static inline void snapshot_map_cell(MinimapView *map,unsigned i,unsigned tile,
                                     unsigned dim,unsigned dark,int reveal){
    map->cells[i]=reveal || !dim?tile:dark?0:tile|0x8000;
    map->fringe[i]=!map->cells[i] && dim<=16 && dark<=16 && !terrain_black(dim,dark)?tile:0;
}
typedef struct { unsigned match_generation; int valid, count, camera_x, camera_y; MinimapView minimap; GameplayHud hud; UnitDraw draws[UNIT_DRAW_LIMIT]; TerrainView terrain; } UnitBatch;
enum { GAME_DIALOG_CONTROLS=96 };
typedef struct { int x,y,w,h,type,flags,mana_bar,progress,activity_icon; struct { int frame,team,hp,max_hp; } passenger; char text[160]; } DialogControl;
typedef struct { int x,y,w,h,count; DialogControl controls[GAME_DIALOG_CONTROLS]; } GameDialog;
void sprite_publish_dialog(const unsigned char *screen,int pitch,int width,int height);
void sprite_snapshot_status(GameDialog *status);
int sprite_effect_frame(const char *record,unsigned effect,int *frame);
enum { RESOURCE_ICON_SIZE=14 };
int sprite_gameplay_active(void);
int sprite_match_modal(void);
void sprite_units_snapshot(UnitBatch *dest);
int sprite_is_building(int body);
int sprite_is_stock_mobile(int body);
int sprite_stock_reference(int body,int frame,const unsigned char *pixels,int width,int height,int x,int y);
int sprite_terrain_alias(const char *name,int body,int frame,int art,int native,int *crop_x,int *crop_y,int *last);
int sprite_body_frame(const char *name,int *frame);
#endif
