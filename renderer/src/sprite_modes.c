/* Combat's unit and building draw calls both pass a raw GRP as argument three.
   Select the source here, before Combat applies clipping, owner color, or overlap. */
#include <windows.h>
#include "unit_draws.h"
#include "forest.h"
#include "gameplay_mode.h"
#include "native_panel.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const BYTE *classic,*remastered;
    DWORD classic_size;
    unsigned body_id;
    int neutral,stock_mobile;
} SpritePair;
typedef int (__cdecl *CombatDraw)(int,void *,const BYTE *,int);
static CombatDraw combat_draw;
typedef void (__cdecl *CombatPreview)(const BYTE *,int,void *,void *);
static CombatPreview combat_preview;
static SpritePair *preview_pair;
static BYTE *storage;
static SpritePair pairs[512];
static unsigned pair_count;
static volatile LONG use_remastered;
static volatile LONG d3d_test_active;
static SpritePair *footman_pair;
enum { FootmanFrames=60, FootmanSide=72, BlankRowBytes=FootmanSide*2+1 };
static BYTE transparent_footman[6+8*FootmanFrames+BlankRowBytes*FootmanFrames];

void sprite_d3d_test_mode(BOOL active){
    InterlockedExchange(&d3d_test_active,active);
}

/* Let Combat run its normal visibility and clipping code with transparent rows.
   The original dimensions and frame origins preserve its draw result. */
static WORD word_at(const BYTE *p);
static BOOL prepare_transparent_footman(SpritePair *pair){
    const BYTE *src=pair->remastered;
    if(word_at(src)!=FootmanFrames)return FALSE;
    unsigned header=6+8*FootmanFrames;
    memcpy(transparent_footman,src,header);
    for(unsigned i=0;i<FootmanFrames;i++){
        BYTE *entry=transparent_footman+6+8*i;
        unsigned w=entry[2],h=entry[3];
        if(!w || !h || w>FootmanSide || h>FootmanSide)return FALSE;
        DWORD offset=header+i*BlankRowBytes;
        memcpy(entry+4,&offset,4);
        BYTE *rows=transparent_footman+offset;
        WORD skip=h*2;
        for(unsigned y=0;y<h;y++)memcpy(rows+2*y,&skip,2);
        rows[skip]=128+w;
    }
    return TRUE;
}

static WORD word_at(const BYTE *p){WORD v;memcpy(&v,p,2);return v;}
static DWORD dword_at(const BYTE *p){DWORD v;memcpy(&v,p,4);return v;}

/* Match the complete frame table and the compressed data up to the last
   frame. For one-frame sprites compare the final scanline as well. */
static int same_grp(const BYTE *grp,const SpritePair *pair){
    const BYTE *stock=pair->classic;
    unsigned count=word_at(stock);
    if(memcmp(grp,stock,6) || memcmp(grp+6,stock+6,8*count))return 0;
    unsigned last=6+8*(count-1),base=dword_at(stock+last+4);
    unsigned height=stock[last+3],width=stock[last+2];
    if(!height || !width)return 0;
    if(memcmp(grp+6+8*count,stock+6+8*count,base+2*height-(6+8*count)))return 0;
    unsigned row=base+word_at(stock+base+2*(height-1)),x=0;
    if(row>pair->classic_size || memcmp(grp+base,stock+base,row-base))return 0;
    while(x<width && row<pair->classic_size){
        unsigned tag=stock[row];
        if(!tag || grp[row++]!=tag)return 0;
        if(tag&128)x+=tag&127;
        else{
            unsigned bytes=tag&64?1:tag;
            if(bytes>pair->classic_size-row || memcmp(grp+row,stock+row,bytes))return 0;
            row+=bytes;x+=tag&64?tag&63:tag;
        }
    }
    return x==width;
}
/* Combat owns these GRPs for the duration of a unit draw pass. A fresh
   pass may reuse a previous resource address after a map transition. */
static struct {const BYTE *grp; SpritePair *pair;} pass_pairs[128];
static int in_unit_pass, in_building_pass;
static SpritePair *selected_pair(const BYTE *grp){
    if(!grp || !InterlockedCompareExchange(&use_remastered,0,0))return NULL;
    unsigned slot=((uintptr_t)grp>>4)%128;
    if((in_unit_pass || in_building_pass) && pass_pairs[slot].grp==grp)return pass_pairs[slot].pair;
    SpritePair *result=NULL;
    if(d3d_test_active){
        if(footman_pair && same_grp(grp,footman_pair))result=footman_pair;
    }else for(unsigned i=0;i<pair_count;i++){
        if(same_grp(grp,&pairs[i])){result=&pairs[i];break;}
    }
    if(in_unit_pass || in_building_pass){pass_pairs[slot].grp=grp;pass_pairs[slot].pair=result;}
    return result;
}
static SpritePair *worker_pairs[WORKER_TYPES];
static volatile LONG units_ready;
static BYTE *combat_base;
/* The GOG executable in the 4.6 installer moves the match state globals
   by 80 bytes. Its code and initialized lookup tables keep their RVAs. */
static BYTE *combat_state;
static int first_body_repaint=1;
BOOL graphics_menu_request_sprite_refresh(void);
static void (__cdecl *native_units)(void);
static UnitBatch writing, buildings, published;
static DWORD building_camera_x,building_camera_y;

static void __cdecl draw_buildings(void){
    buildings.count=0;
    buildings.valid=InterlockedCompareExchange(&use_remastered,0,0)!=0;
    building_camera_x=dword_at(combat_state+0xad5e8);
    building_camera_y=dword_at(combat_state+0xad5ec);
    memset(pass_pairs,0,sizeof(pass_pairs));
    in_building_pass=1;
    ((void (__cdecl *)(void))(combat_base+0x551e0))();
    in_building_pass=0;
}
static CRITICAL_SECTION batch_lock;
static int capture_terrain,capture_gameplay;
static const BYTE *widescreen_chat_offset;

static void copy_view(TerrainView *dest,const TerrainView *source){
    dest->era=source->era;
    dest->cols=source->cols;
    dest->rows=source->rows;
    unsigned count=source->cols*source->rows;
    memcpy(dest->ids,source->ids,count*sizeof(*source->ids));
    dest->visibility_valid=source->visibility_valid && count;
    if(dest->visibility_valid){
        memcpy(dest->dim,source->dim,count);
        memcpy(dest->dark,source->dark,count);
        memcpy(dest->edges,source->edges,sizeof(dest->edges));
    }
}

/* Read the same tile words and camera rectangle used by Combat's terrain
   pass, on the game thread. The low eleven bits select the VX4 megatile. */
static void snapshot_terrain(TerrainView *view){
    const WORD *tiles=*(const WORD **)(combat_state+0xad5cc);
    unsigned side=word_at(combat_state+0xacbdc);
    unsigned x=word_at(combat_state+0xabefa),y=word_at(combat_state+0xabef8);
    unsigned cols=word_at(combat_base+0x96e7c),rows=word_at(combat_base+0x96e7e);
    view->cols=view->rows=0;
    view->visibility_valid=0;
    if(!tiles || !side || side>MAP_SIDE_LIMIT || x>=side || y>=side ||
       !cols || !rows || cols>side-x || rows>side-y)return;
    view->era=word_at(combat_state+0xacc10);
    view->cols=cols;
    view->rows=rows;
    for(unsigned row=0;row<rows;row++)
        memcpy(view->ids+row*cols,tiles+(y+row)*side+x,cols*sizeof(*tiles));
    const BYTE *dim=*(const BYTE **)(combat_state+0xad5b8);
    const BYTE *dark=*(const BYTE **)(combat_state+0xad5e0);
    const BYTE *vx=*(const BYTE **)(combat_state+0xad608);
    const BYTE *vr=*(const BYTE **)(combat_state+0xad5c4);
    if(!dim || !dark || !vx || !vr)return;
    if(dword_at(combat_state+0xad98c)&1){
        memset(view->dim,0,cols*rows);
        memset(view->dark,0,cols*rows);
    }else for(unsigned row=0;row<rows;row++){
        unsigned offset=(y+row)*side+x;
        memcpy(view->dim+row*cols,dim+offset,cols);
        memcpy(view->dark+row*cols,dark+offset,cols);
    }
    for(unsigned i=0;i<cols*rows;i++)
        if(view->dim[i]>16 || view->dark[i]>16)return;
    /* The sixteen reserved VX4 records identify the native 32 by 32 edge
       masks. The stock tilesets use the same orientation for each mask. */
    static BYTE previous_masks[16*1024];
    static int masks_ready;
    for(unsigned mask=0;mask<16;mask++)
        if(word_at(vx+mask*32)!=mask*4)return;
    if(!masks_ready || memcmp(vr,previous_masks,sizeof(previous_masks))){
        for(unsigned mask=0;mask<16;mask++){
            for(unsigned i=0;i<128;i++){
                BYTE bits=0;
                for(unsigned j=0;j<8;j++)
                    if(vr[mask*1024+8*i+j])bits|=(1u<<j);
                view->edges[mask][i]=bits;
            }
        }
        memcpy(previous_masks,vr,sizeof(previous_masks));
        masks_ready=1;
    }
    view->visibility_valid=1;
}

/* Read the visibility grids for this player. A partially shrouded square is
   black at minimap resolution. The viewport retains the detailed edge mask. */
/* The native minimap uses a separate list of remembered objects and filters
   live objects for the local player before painting their map footprints. */
typedef struct { BYTE width,height,color; } KnownBuilding;
static KnownBuilding known_buildings[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
static volatile LONG reset_known_buildings;
static unsigned black_minimap_color=228;

static void paint_minimap_marker(MinimapView *map,unsigned x,unsigned y,unsigned w,unsigned h,unsigned color){
    unsigned side=map->side,left=x*128/side,top=y*128/side;
    unsigned right=min(128,left+max(2,w*128/side));
    unsigned bottom=min(128,top+max(2,h*128/side));
    for(unsigned row=top;row<bottom;row++)
        memset(map->markers+row*128+left,color,right-left);
}

/* A remembered footprint expires when any of its squares returns to sight. */
static int site_under_fog(const MinimapView *map,unsigned x,unsigned y,unsigned w,unsigned h){
    int explored=0;
    for(unsigned j=y;j<min(map->side,y+h);j++)for(unsigned i=x;i<min(map->side,x+w);i++){
        unsigned cell=map->cells[j*map->side+i];
        if(cell && !(cell&0x8000))return 0;
        explored|=cell;
    }
    return explored!=0;
}

static void mark_minimap(MinimapView *map,const BYTE *u,unsigned player,int remember){
    unsigned type=u[39],owner=u[45],side=map->side;
    int x=(short)word_at(u+24),y=(short)word_at(u+26);
    if(type>104 || owner>=16 || x<0 || y<0 || x>=(int)side || y>=(int)side)return;
    unsigned owner_color=combat_base[0xa48cc+owner];
    /* Honor MMblack for other Black players when Combat supplies the default index. */
    if(owner_color==228 && combat_base[0xa48bc+owner]==228 && owner!=player)
        owner_color=black_minimap_color;
    unsigned color=owner_color;
    if(type==93)color=combat_state[0xd6532];
    else if(type==57)color=247;
    else if(u[31]&128)color=3;
    else if(owner==player && !combat_state[0xae0a9])color=250;
    unsigned w=word_at(combat_state+0xcee1c+4*type),h=word_at(combat_state+0xcee1e +4*type);
    if(remember && !site_under_fog(map,x,y,w,h) && map->cells[y*side+x]){
        known_buildings[y*side+x]=(KnownBuilding){w,h,owner_color};
        if(type==93)known_buildings[y*side+x].color=combat_state[0xd6532];
    }
    paint_minimap_marker(map,x,y,w,h,color);
}

static void snapshot_minimap_markers(MinimapView *map,int reveal){
    unsigned player=combat_state[0xacb18];
    memset(map->markers,0,sizeof(map->markers));
    static const WORD *previous_tiles;
    static unsigned previous_player,previous_side;
    const WORD *tiles=*(const WORD **)(combat_state+0xad5cc);
    if(InterlockedExchange(&reset_known_buildings,0) || tiles!=previous_tiles ||
       map->side!=previous_side || player!=previous_player || reveal){
        memset(known_buildings,0,sizeof(known_buildings));
        previous_tiles=tiles;previous_side=map->side;previous_player=player;
    }
    if(player>=16)return;
    for(unsigned i=0;i<map->side*map->side;i++){
        KnownBuilding *site=&known_buildings[i];
        if(!site->width)continue;
        unsigned x=i%map->side,y=i/map->side;
        if(site_under_fog(map,x,y,site->width,site->height))
            paint_minimap_marker(map,x,y,site->width,site->height,site->color);
        else site->width=0;
    }
    for(unsigned i=0;i<25;i++){
        const BYTE *u=combat_state+0xbe278+152*i;
        if(word_at(u+4))mark_minimap(map,u,player,0);
    }
    int (__cdecl *hidden)(unsigned,const BYTE *)=(void *)(combat_base+0x54060);
    for(int slot=15;slot>=0;slot--){
        const BYTE *u=*(const BYTE **)(combat_state+0xbe214+4*slot);
        for(;u;u=*(const BYTE *const *)(u+104)){
            if((u[30]&15) || u[39]>104)continue;
            if(combat_state[0xcf524+4*u[39]]&32){
                if(!reveal && u[134]==255)continue;
            }else if(u[40]&combat_state[0xb497d])continue;
            if(!hidden(player,u))mark_minimap(map,u,player,!reveal && slot!=(int)player && (combat_state[0xcf524+4*u[39]]&32));
        }
    }
}

static void snapshot_minimap(MinimapView *map,const TerrainView *view){
    map->side=0;
    if(!view->visibility_valid)return;
    unsigned side=word_at(combat_state+0xacbdc);
    const WORD *tiles=*(const WORD **)(combat_state+0xad5cc);
    const BYTE *dim=*(const BYTE **)(combat_state+0xad5b8);
    const BYTE *dark=*(const BYTE **)(combat_state+0xad5e0);
    int reveal=dword_at(combat_state+0xad98c)&1;
    map->camera_x=word_at(combat_state+0xabefa);
    map->camera_y=word_at(combat_state+0xabef8);
    for(unsigned i=0;i<side*side;i++){
        unsigned tile=tiles[i]&0x7ff;
        snapshot_map_cell(map,i,tile,dim[i],dark[i],reveal);
    }
    map->side=side;
    snapshot_minimap_markers(map,reveal);
}

static volatile LONG menu_visible;

BOOL sprite_in_match(void){
    return combat_state && word_at(combat_state+0xae430)==3;
}

int sprite_match_modal(void){
    return combat_base && word_at(combat_state+0xae430)==3 && InterlockedCompareExchange(&menu_visible,0,0);
}

static int capture_hd_match(void){
    return InterlockedCompareExchange(&units_ready,0,0) && word_at(combat_state+0xae430)==3 &&
           InterlockedCompareExchange(&use_remastered,0,0);
}

int sprite_gameplay_active(void){
    return capture_hd_match() && !InterlockedCompareExchange(&menu_visible,0,0);
}

/* Combat can use palette entries 12 through 15 for yellow in multiplayer. */
static int team_from_ramp(int ramp){
    if(ramp==12)return 7;
    int offset=ramp-208;
    return offset>=0 && offset<=28 && offset%4==0?offset/4:-1;
}

/* Combat populates the command panel after selection or target mode changes.
   Capture the same visible icon controls used by its command button painter. */
static void snapshot_command_panel(GameplayHud *hud,unsigned player){
    const BYTE *panel=*(const BYTE **)(combat_state+0xbdc70);
    if(!panel || !(dword_at(panel+0x18)&8))return;
    int team=team_from_ramp(combat_base[0xa48bc+player]);
    hud->command_team=team>=0?team:0;
    const BYTE *button=*(const BYTE **)(panel+0x46);
    for(;button && hud->command_count<9;button=*(const BYTE *const *)button){
        if(!(dword_at(button+0x18)&8) || dword_at(button+0x2e)!=(DWORD)(combat_base+0x45280))continue;
        unsigned icon=word_at(button+0x24);
        if(icon>=256)continue;
        unsigned i=hud->command_count++;
        hud->commands[i].frame=icon;
        /* Use the same order mask as the native command button painter. */
        const BYTE *action=*(const BYTE *const *)(button+0x26);
        hud->commands[i].active=action && (word_at(action+0x10) &
            word_at(combat_base+0x962f0+2*combat_base[0xa4494]));
        hud->commands[i].x=(short)word_at(panel+4)+(short)word_at(button+4)+4;
        /* The command panel has its own surface at the bottom of the sidebar. */
        hud->commands[i].y=336+(short)word_at(button+6)+4;
    }
}
static void snapshot_resource_bar(GameplayHud *hud){
    const BYTE *panel=*(const BYTE *const *)(combat_state+0xbe15c);
    if(!panel)return;
    for(const BYTE *w=*(const BYTE *const *)(panel+70);w;w=*(const BYTE *const *)w){
        unsigned id=word_at(w+32);
        if(id<1 || id>4 || !(dword_at(w+24)&8))continue;
        hud->resource_x[id-1]=176+(short)word_at(w+4);
        if(id==4){
            /* Use the same used/capacity pair as the classic resource bar.
               In observer games Combat can display another player's supply. */
            DWORD supply=dword_at(w+38);
            hud->food=(supply>>16)&0x7fff;
            hud->capacity=supply&0xffff;
        }
    }
}

static CommandStatus published_command_status;

static void snapshot_command_status(CommandStatus *tip){
    const BYTE *panel=*(const BYTE **)(combat_state+0xbe11c);
    if(combat_state[0xbe10c] || !panel || !(dword_at(panel+24)&8))return;
    for(const BYTE *w=*(const BYTE *const *)(panel+70);w;w=*(const BYTE *const *)w){
        if(!(dword_at(w+24)&8))continue;
        unsigned id=word_at(w+32);
        if(id>=1 && id<=3){
            tip->cost[id-1].amount=word_at(w+38);
            tip->cost[id-1].x=(short)word_at(w+4);
            tip->cost[id-1].y=(short)word_at(w+6);
            tip->cost[id-1].right=(short)word_at(w+8)+1;
        }
        if(id==5){
            tip->title_x=(short)word_at(w+4);
            tip->title_y=(short)word_at(w+6);
            tip->title_right=(short)word_at(w+8)+1;
            const char *title=*(const char *const *)(w+20);
            if(title)snprintf(tip->title,sizeof(tip->title),"%s",title);
        }
    }
}

/* The status bar owns both the localized prompt and the scrolling edit control. */
static void snapshot_input(GameplayHud *hud){
    const BYTE *panel=*(const BYTE **)(combat_state+0xbe11c);
    if(!combat_state[0xbe10c] || !panel || !(dword_at(panel+24)&8))return;
    for(const BYTE *w=*(const BYTE *const *)(panel+70);w;w=*(const BYTE *const *)w){
        if(!(dword_at(w+24)&8))continue;
        const char *text=*(const char *const *)(w+20);
        if(!text)continue;
        unsigned id=word_at(w+32);
        /* Combat shows one prompt from controls 7 through 12. For a private
           message, control 12 already contains the formatted player name. */
        if(id>=7 && id<=12 && word_at(w+34)==11){
            snprintf(hud->input.prompt,sizeof(hud->input.prompt),"%s",text);
        }else if(id==6 && word_at(w+34)==8){
            hud->input.active=1;
            hud->input.x=(short)word_at(w+4)+w[56];
            hud->input.y=(short)word_at(w+6)+w[57];
            hud->input.width=(short)word_at(w+8)-hud->input.x+1;
            snprintf(hud->input.text,sizeof(hud->input.text),"%s",text+w[55]);
        }
    }
}

static GameDialog published_status,writing_status;
/* The primary surface can unlock in match mode before Combat constructs the
   new viewport or replaces the previous game's panel pointers. */
static int match_started, viewport_ready;

static int readable_widget(const BYTE *p,size_t bytes){
    MEMORY_BASIC_INFORMATION info;
    if(!p || !VirtualQuery(p,&info,sizeof(info)) || info.State!=MEM_COMMIT ||
       (info.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return 0;
    return bytes<=info.RegionSize-((uintptr_t)p-(uintptr_t)info.BaseAddress);
}

static void leave_match(void){
    if(!match_started)return;
    match_started=viewport_ready=0;
    graphics_terrain_observer(0);
    writing.valid=buildings.valid=0;
    writing.count=buildings.count=0;
    preview_pair=NULL;
    InterlockedExchange(&menu_visible,0);
    InterlockedExchange(&reset_known_buildings,1);
    EnterCriticalSection(&batch_lock);
    published.match_generation++;
    published.valid=published.count=0;
    published.terrain.cols=published.terrain.rows=0;
    published.minimap.side=0;
    memset(&published.hud,0,sizeof(published.hud));
    memset(&published_command_status,0,sizeof(published_command_status));
    published_status.count=published_status.w=0;
    LeaveCriticalSection(&batch_lock);
}

static int hud_unit_team(const BYTE *u){
    int team=u[45]<16?team_from_ramp(combat_base[0xa48bc+u[45]]):-1;
    return team>=0?team:0;
}

static void snapshot_widgets(GameDialog *out,const BYTE *panel){
    out->count=out->w=0;
    if(readable_widget(panel,70+sizeof(void *)) && word_at(panel+34)==0 && (dword_at(panel+24)&8)){
        out->x=(short)word_at(panel+4);out->y=(short)word_at(panel+6);
        out->w=(short)word_at(panel+8)-out->x+1;out->h=(short)word_at(panel+10)-out->y+1;
        const BYTE *w=*(const BYTE *const *)(panel+70);
        for(unsigned visited=0;w && visited<GAME_DIALOG_CONTROLS;visited++,w=*(const BYTE *const *)w){
            if(!readable_widget(w,46+sizeof(void *)))break;
            DWORD flags=dword_at(w+24);
            if(!(flags&8))continue;
            DialogControl *c=&out->controls[out->count++];
            c->x=(short)word_at(w+4);c->y=(short)word_at(w+6);
            c->w=(short)word_at(w+8)-c->x+1;c->h=(short)word_at(w+10)-c->y+1;
            const void *paint=*(const void *const *)(w+46);
            c->mana_bar=paint==combat_base+0x45570;
            /* The native progress painter takes a 0..256 fill from the widget. */
            c->progress=paint==combat_base+0x45690?min(256,word_at(w+36)+5):-1;
            c->activity_icon=paint==combat_base+0x45280?word_at(w+36):-1;
            c->passenger.frame=-1;
            /* Use the same visible slot and unit as Combat's passenger unload handler. */
            if(paint==combat_base+0x45370 && combat_state[0xbdc90]==1){
                const BYTE *selected=*(const BYTE *const *)(combat_state+0xbdc78);
                const BYTE *unit=*(const BYTE *const *)(w+38);
                if(selected!=unit && readable_widget(selected,40) && readable_widget(unit,46) && unit[39]<=104 && selected[39]<=104 &&
                   (dword_at(combat_state+0xcf524+4*selected[39])&0x400)){
                    c->passenger.frame=word_at(w+36);
                    c->passenger.team=hud_unit_team(unit);
                    c->passenger.hp=word_at(unit+34);
                    c->passenger.max_hp=word_at(combat_state+0xcfd34+2*unit[39]);
                }
            }
            c->type=word_at(w+34);c->flags=flags;c->text[0]=0;
            const char *label=*(const char *const *)(w+20);
            if(label && (uintptr_t)label>65535 && c->type!=0){
                MEMORY_BASIC_INFORMATION info;
                if(VirtualQuery(label,&info,sizeof(info)) && info.State==MEM_COMMIT &&
                   !(info.Protect&(PAGE_NOACCESS|PAGE_GUARD))){
                    size_t len=(uintptr_t)info.BaseAddress+info.RegionSize-(uintptr_t)label;
                    len=min(len,sizeof(c->text)-1);
                    size_t n=0;
                    for(;n<len && label[n];n++)c->text[n]=label[n];
                    c->text[n]=0;
                }
            }
        }
    }
}

static void copy_widgets(GameDialog *dest,const GameDialog *src){
    memcpy(dest,src,offsetof(GameDialog,controls)+src->count*sizeof(DialogControl));
}

void sprite_publish_dialog(const unsigned char *screen,int pitch,int width,int height){
    if(!capture_gameplay || !InterlockedCompareExchange(&units_ready,0,0))return;
    if(word_at(combat_state+0xae430)!=3){leave_match();return;}
    match_started=1;
    if(!viewport_ready)return;
    const BYTE *menu=*(const BYTE *const *)(combat_state+0xb401c);
    /* Native modal dialogs own their text layout, slider feedback and input. */
    int w,h;
    int modal=(readable_widget(menu,28) && (dword_at(menu+24)&8)) ||
        native_panel_id(screen,pitch,width,height,&w,&h,NULL)>=0;
    InterlockedExchange(&menu_visible,modal);
    /* Multiplayer menus overlay a live HD match. Publish fresh sidebar and
       status controls on each surface unlock, just as during normal play. */
    if(!capture_hd_match() || (modal && !combat_state[0xb497e]))return;
    CommandStatus tip={0};
    snapshot_command_status(&tip);
    snapshot_widgets(&writing_status,*(const BYTE **)(combat_state+0xbdc80));
    EnterCriticalSection(&batch_lock);
    published_command_status=tip;
    copy_widgets(&published_status,&writing_status);
    LeaveCriticalSection(&batch_lock);
}

void sprite_snapshot_status(GameDialog *status){
    status->count=status->w=0;
    if(!capture_gameplay || !capture_hd_match())return;
    EnterCriticalSection(&batch_lock);
    copy_widgets(status,&published_status);
    LeaveCriticalSection(&batch_lock);
}

static void snapshot_selection(GameplayHud *hud){
    for(int i=0;i<9;i++){
        const BYTE *u=*(const BYTE **)(combat_state+0xbb7fc+4*i);
        if(!u || u[39]>104)continue;
        unsigned id=u[39];
        SelectedUnit *s=&hud->selected[hud->selected_count++];
        s->frame=word_at(combat_base+0xa3d58+16*id);
        s->team=hud_unit_team(u);
        if(*(const void **)(combat_state+0xbdcd4)){
            unsigned string_id=word_at(combat_base+0xa3d5c+16*id);
            const char *name=((const char *(__cdecl *)(unsigned))(combat_base+0x4a650))(string_id);
            if(name)snprintf(s->name,sizeof(s->name),"%s",name);
        }
        s->hp=word_at(u+34);s->mana=u[38];
        s->max_hp=word_at(combat_state+0xcfd34+2*id);
        /* Combat stores the distance between the two inclusive outline edges. */
        const BYTE *box=combat_state+0xcf36c+4*id;
        s->box_width=word_at(box)+1;
        s->box_height=word_at(box+2)+1;
        s->draw_index=-1;
        for(int j=writing.count-1;j>=0;j--)if(writing.draws[j].subject==u){
            s->draw_index=j;break;
        }

    }
}
void sprite_units_snapshot(UnitBatch *dest){
    dest->valid=dest->count=0;
    dest->terrain.cols=dest->terrain.rows=0;
    if(!InterlockedCompareExchange(&units_ready,0,0))return;
    if(word_at(combat_state+0xae430)!=3)InterlockedExchange(&reset_known_buildings,1);
    EnterCriticalSection(&batch_lock);
    dest->match_generation=published.match_generation;
    copy_view(&dest->terrain,&published.terrain);
    if(capture_gameplay){
        memcpy(dest->minimap.markers,published.minimap.markers,sizeof(dest->minimap.markers));
        dest->minimap.side=published.minimap.side;
        dest->minimap.camera_x=published.minimap.camera_x;
        dest->minimap.camera_y=published.minimap.camera_y;
        memcpy(dest->minimap.cells,published.minimap.cells,published.minimap.side*published.minimap.side*sizeof(*dest->minimap.cells));
        memcpy(dest->minimap.fringe,published.minimap.fringe,published.minimap.side*published.minimap.side*sizeof(*dest->minimap.fringe));
    }
    dest->hud=published.hud;
    dest->hud.command_status=published_command_status;
    dest->valid=published.valid;
    dest->count=published.count;
    dest->camera_x=published.camera_x;dest->camera_y=published.camera_y;
    memcpy(dest->draws,published.draws,dest->count*sizeof(UnitDraw));
    LeaveCriticalSection(&batch_lock);
}

/* The build tool publishes the snapped origin and a four by four tile mask.
   Its GRP is resolved once when the player chooses the building. */
static void snapshot_placement(GameplayHud *hud){
    if(!combat_state[0xb5058] || !combat_state[0xd4934])return;
    int kind=combat_state[0xb5060];
    const BYTE *size=combat_state+0xcee1c+4*kind;
    int cols=word_at(size),rows=word_at(size+2);
    if(cols<1 || cols>4 || rows<1 || rows>4)return;
    int x=(short)word_at(combat_state+0xd4936),y=(short)word_at(combat_state+0xd4938);
    hud->placement.x=x;hud->placement.y=y;
    hud->placement.cols=cols;hud->placement.rows=rows;
    memcpy(hud->placement.cells,combat_state+0xb5064,16);
    if(!preview_pair || !preview_pair->body_id || writing.count==UNIT_DRAW_LIMIT)return;
    const BYTE *grp=preview_pair->remastered,*frame=grp+6;
    const BYTE *center=combat_state+0xae534+4*kind;
    x+=(short)word_at(center)-word_at(grp+2)/2+frame[0];
    y+=(short)word_at(center+2)-word_at(grp+4)/2+frame[1];
    writing.draws[writing.count++]=(UnitDraw){.body=preview_pair->body_id-1,.x=x,.y=y,.team=hud->command_team};
}

static void publish_units(void){
    /* War2Mod records the accepted observer role as player type 9,
       including automatic observers and successful midgame /obs me.
       Never infer it from chat text, selected units or shared vision. */
    unsigned local=combat_state[0xacb18];
    graphics_terrain_observer(local<8 && combat_state[0xd3973+38*local]==9);
    EnterCriticalSection(&batch_lock);
    published.camera_x=dword_at(combat_state+0xad5e8);
    published.camera_y=dword_at(combat_state+0xad5ec);
    if(capture_terrain && writing.valid){
        snapshot_terrain(&published.terrain);
    }else published.terrain.cols=published.terrain.rows=0;
    if(capture_gameplay && writing.valid){
        snapshot_minimap(&published.minimap,&published.terrain);
        GameplayHud *hud=&published.hud;
        unsigned player=combat_state[0xacb18];
        memset(hud,0,sizeof(*hud));
        if(player<16){
            /* Combat keeps separate running totals for its animated counters. */
            hud->gold=dword_at(combat_state+0xbe124);
            hud->lumber=dword_at(combat_state+0xbe110);
            hud->oil=dword_at(combat_state+0xbe160);
            hud->orc=combat_state[0xabb2c]!=0;
            hud->multiplayer=combat_state[0xb497e]!=0;
            hud->dragging=combat_state[0xc0aca] && word_at(combat_state+0xd5138);
            hud->drag_x=(short)word_at(combat_state+0xc0aa8);hud->drag_y=(short)word_at(combat_state+0xc0aaa);
            hud->drag_w=word_at(combat_state+0xc0ab0);hud->drag_h=word_at(combat_state+0xc0ab2);
            hud->chat_spacing=(int)dword_at(combat_state+0xb3f84);
            hud->chat_y=194;
            if(widescreen_chat_offset)hud->chat_y+=(int)dword_at(widescreen_chat_offset);
            for(unsigned i=0;i<14;i++){
                const char *msg=*(const char **)(combat_state+0xb3f88+4*i);
                if(msg)snprintf(hud->messages[i],sizeof(hud->messages[i]),"%.*s",(int)sizeof(hud->messages[i])-1,msg);
            }
            snapshot_resource_bar(hud);
            snapshot_input(hud);
            /* Combat assigns the target palette index at +0x50 and starts
               a 31-tick countdown at +0x51 for orders on units or buildings.
               Its outline painter shows phases with bit 3 set. Sample cached
               buildings again each tick so flashes can expire while stationary. */
            for(int i=0;i<writing.count;i++){
                UnitDraw *draw=&writing.draws[i];
                const BYTE *u=draw->subject;
                if(!u || draw->body>=BODY_TYPES || !(u[0x51]&8) || (u[30]&15))continue;
                unsigned visible=player>=8 && dword_at(combat_state+0xae21c)
                    ?u[41]:(u[41]&(1u<<player));
                if(!visible || u[39]>104)continue;
                const BYTE *box=combat_state+0xcf36c+4*u[39];
                draw->target_color=u[0x50];
                draw->target_width=word_at(box)+1;
                draw->target_height=word_at(box+2)+1;
            }
            snapshot_selection(hud);
            snapshot_command_panel(hud,player);
            snapshot_placement(hud);
        }
    }

    published.valid=writing.valid;
    published.count=writing.count;
    memcpy(published.draws,writing.draws,writing.count*sizeof(UnitDraw));
    LeaveCriticalSection(&batch_lock);
}

static void __cdecl draw_units(void){
    writing.count=0;
    writing.valid=InterlockedCompareExchange(&use_remastered,0,0)!=0;
    memset(pass_pairs,0,sizeof(pass_pairs));
    if(writing.valid && buildings.valid &&
       building_camera_x==dword_at(combat_state+0xad5e8) && building_camera_y==dword_at(combat_state+0xad5ec)){
        memcpy(writing.draws,buildings.draws,buildings.count*sizeof(UnitDraw));
        writing.count=buildings.count;
    }
    in_unit_pass=1;
    native_units();
    in_unit_pass=0;
    if(!capture_gameplay)publish_units();
}

/* Combat paints the cursor effect after terrain, units and fog. Include it
   in the same published batch without painting it a second time. */
static void __cdecl draw_viewport_effect(void){
    in_unit_pass=1;
    ((void (__cdecl *)(void))(combat_base+0x54270))();
    in_unit_pass=0;
    if(word_at(combat_state+0xae430)==3){
        publish_units();
        match_started=1;
        viewport_ready=published.valid && published.terrain.cols && published.terrain.rows;
    }else leave_match();
}

static int worker_cargo(BYTE flags){
    enum { LOADED=0x20, LUMBER=0x40, GOLD=0x80 };
    if(!(flags&LOADED))return WORKER_EMPTY;
    if(flags&GOLD)return WORKER_GOLD;
    if(flags&LUMBER)return WORKER_LUMBER;
    return WORKER_EMPTY;
}

/* Coordinates are the edge of the GRP's tight frame, before viewport clipping.
   A mirrored frame is measured from its right edge. */
static void record_body(UnitBatch *batch,const SpritePair *pair,const BYTE *unit,unsigned frame){
    if(!batch->valid || frame>=word_at(pair->remastered))return;
    int team=team_from_ramp(combat_base[0x94590]);
    /* Polymorph creates a neutral critter with no player color ramp. */
    int critter=pair->body_id<=BODY_TYPES && unit[39]==57;
    if((pair->neutral || critter) && team<0)team=0;
    if(batch==&buildings && team<0)return;
    if(batch->count>=UNIT_DRAW_LIMIT || team<0){
        batch->valid=0;
        return;
    }
    const BYTE *rect=pair->remastered+6+frame*8;
    int flipped=unit[10]>=5;
    int dx=rect[0]-word_at(pair->remastered+2)/2;
    int x=(short)word_at(unit)+(short)word_at(combat_state+0xbf154)
          -(int)dword_at(combat_state+0xad5e8)+word_at(combat_base+0x96e74);
    int center_y=(short)word_at(unit+2)+(short)word_at(combat_state+0xbf156)
          -(int)dword_at(combat_state+0xad5ec)+word_at(combat_base+0x96e76);
    batch->draws[batch->count++]=(UnitDraw){pair->body_id-1,frame,x+(flipped?-dx:dx),
        center_y-(short)word_at(combat_state+0xbf17e)-word_at(pair->remastered+4)/2+rect[1],flipped,team,x,center_y,unit};
    if(pair->body_id<=BODY_TYPES)batch->draws[batch->count-1].hp=word_at(unit+34);
}

int sprite_effect_frame(const char *record,unsigned effect,int *frame){
    if(!combat_base || effect>=EFFECT_TYPES)return 0;
    const char *path=*(const char **)(combat_base+0x9b924+4*effect);
    while(*path && *record){
        char ch=*path++;
        if(ch>='A' && ch<='Z')ch+='a'-'A';
        if(ch==92)ch='/';
        if(ch!=*record++)return 0;
    }
    if(*path || *record++!=':')return 0;
    char *end;
    long id=strtol(record,&end,10);
    if(end==record || *end || id<0 || id>=BODY_FRAMES)return 0;
    *frame=(int)id;return 1;
}

static int __cdecl draw_effect(int a,void *sprite,const BYTE *grp,int frame){
    if(!capture_gameplay || (!in_unit_pass && !in_building_pass) || !capture_hd_match())
        return combat_draw(a,sprite,grp,frame);
    unsigned effect=((const BYTE *)sprite)[52];
    if(effect>=EFFECT_TYPES)return combat_draw(a,sprite,grp,frame);
    SpritePair pair={.remastered=grp,.body_id=BODY_TYPES+effect+1,.neutral=1};
    int visible=combat_draw(a,sprite,grp,frame);
    if(visible&255)record_body(in_unit_pass?&writing:&buildings,&pair,sprite,(BYTE)frame);
    return visible;
}

/* Combat submits the shadow separately, with its own GRP, elevation and clipping. */
static int __cdecl draw_air_shadow(int a,void *unit,const BYTE *grp,int frame){
    if(!capture_gameplay || !in_unit_pass || !writing.valid || !capture_hd_match())
        return combat_draw(a,unit,grp,frame);
    SpritePair shadow={.remastered=grp,.body_id=AIR_SHADOW+1,.neutral=1};
    int visible=combat_draw(a,unit,grp,frame);
    if(visible&255){
        int index=writing.count;
        record_body(&writing,&shadow,unit,(BYTE)frame);
        if(writing.count>index)writing.draws[index].subject=NULL;
    }
    return visible;
}

/* Use Combat's charm anchor, slot offset, and complete icon visibility rule. */
static void record_charms(UnitBatch *batch,const BYTE *unit){
    if(!capture_gameplay || (unit[30]&15) || !capture_hd_match())return;
    int speed=(short)word_at(unit+74);
    int active[]={word_at(unit+72),speed>0,speed<0,word_at(unit+68),word_at(unit+70)};
    if(!(active[0] || speed || active[3] || active[4]))return;
    int kind=unit[39],left=word_at(combat_base+0x96e74),top=word_at(combat_base+0x96e76);
    const BYTE *center=combat_state+0xae534+4*kind,*box=combat_state+0xcf36c+4*kind;
    int x=(short)word_at(unit)+(short)word_at(center)-(short)word_at(box)/2-1+
        left-(int)dword_at(combat_state+0xad5e8);
    int y=(short)word_at(unit+2)+(short)word_at(center+2)-(short)word_at(box+2)/2-1+
        top-(int)dword_at(combat_state+0xad5ec);
    if(y<top || y+20>=top+word_at(combat_base+0x96e7a))return;
    for(int frame=0;frame<5;frame++){
        if(!active[frame])continue;
        int sx=x+(int)dword_at(combat_base+0xa48e0+4*frame);
        if(sx<left || sx+20>=left+word_at(combat_base+0x96e78))continue;
        if(batch->count==UNIT_DRAW_LIMIT){batch->valid=0;return;}
        batch->draws[batch->count++]=(UnitDraw){.body=SPELL_CHARM,.frame=frame,.x=sx,.y=y};
    }
}

static int __cdecl draw_sprite(int a,void *unit,const BYTE *grp,int frame){
    const BYTE *u=unit;
    SpritePair *pair=selected_pair(grp);
    if(in_building_pass && pair && pair->body_id && u && sprite_is_building(pair->body_id-1)){
        int drawn=combat_draw(a,unit,pair->remastered,frame);
        if(drawn&255)record_body(&buildings,pair,u,(BYTE)frame);
        return drawn;
    }
    if(in_unit_pass && pair && pair->body_id && u && combat_state[0xbf17d]==1){
        if(u[39]==2 && (u[43]==2 || u[43]==105 || u[43]==106))
            pair=worker_pairs[worker_cargo(u[117])];
        BOOL replace=d3d_test_active && pair==footman_pair && writing.valid &&
                     writing.count<UNIT_DRAW_LIMIT && (unsigned)(BYTE)frame<FootmanFrames &&
                     team_from_ramp(combat_base[0x94590])>=0;
        int drawn=combat_draw(a,unit,replace?transparent_footman:pair->remastered,frame);
        if(drawn&255){
            record_body(&writing,pair,u,(BYTE)frame);
            record_charms(&writing,u);
            if(first_body_repaint && graphics_menu_request_sprite_refresh())first_body_repaint=0;
        }
        return drawn;
    }
    return combat_draw(a,unit,pair?pair->remastered:grp,frame);
}
static void __cdecl draw_preview(const BYTE *grp,int frame,void *surface,void *box){
    SpritePair *pair=selected_pair(grp);
    preview_pair=pair;
    combat_preview(pair?pair->remastered:grp,frame,surface,box);
}

static DWORD sprite_crc(const BYTE *p,DWORD size){
    DWORD crc=~0u;
    while(size--){
        crc^=*p++;
        for(int i=0;i<8;i++)crc=(crc>>1)^(0xedb88320u & -(crc&1));
    }
    return ~crc;
}
typedef struct {char path[64];SpritePair *pair;int building;} SpriteBody;
static SpriteBody bodies[BODY_TYPES];
static unsigned body_count;

int sprite_is_building(int body){return bodies[body].building;}
int sprite_is_stock_mobile(int body){return bodies[body].pair->stock_mobile;}

/* Several seasonal names share one native GRP. Select a placement reference
   only when the actual command ink fits that atlas crop, once at map load. */
int sprite_stock_reference(int body,int frame,const BYTE *pixels,int width,int height,int x,int y){
    const BYTE *grp=bodies[body].pair->remastered;
    if(frame>=word_at(grp))return 0;
    const BYTE *rect=grp+6+frame*8;
    if(x+rect[2]>width || y+rect[3]>height)return 0;
    const BYTE *rows=grp+dword_at(rect+4);
    for(int row=0;row<rect[3];row++){
        const BYTE *run=rows+word_at(rows+2*row),*ref=pixels+(y+row)*width+x;
        for(int at=0;at<rect[2];){
            BYTE tag=*run++;
            int count=(tag&128)?tag&127:tag&63;
            if(!count || at+count>rect[2])return 0;
            if(tag&128){
                for(int i=0;i<count;i++)if(ref[at+i])return 0;
            }else if(tag&64){
                BYTE value=*run++;
                for(int i=0;i<count;i++)if(ref[at+i]!=value)return 0;
            }else{
                if(memcmp(ref+at,run,count))return 0;
                run+=count;
            }
            at+=count;
        }
    }
    return 1;
}

int sprite_body_frame(const char *name,int *frame){
    const char *sep=strrchr(name,':');
    if(!sep)return -1;
    char *end;
    unsigned long number=strtoul(sep+1,&end,10);
    if(end==sep+1 || *end || number>=BODY_FRAMES)return -1;
    size_t length=(size_t)(sep-name);
    for(unsigned i=0;i<body_count;i++){
        if(bodies[i].pair && strlen(bodies[i].path)==length && !memcmp(bodies[i].path,name,length)){
            *frame=(int)number;
            return bodies[i].pair->body_id-1;
        }
    }
    return -1;
}

#include "terrain_sprites.h"

/* Draw coordinates use the original map's GRP bounds. Compensate at
   catalog load so the same command, selection box and hit area still fit. */
int sprite_terrain_alias(const char *name,int body,int frame,int art,int native,int *crop_x,int *crop_y,int *last){
    char path[256];
    const char *alias=terrain_sprite_path(name,art,native,path,sizeof(path));
    if(alias==name)return -1;
    int pose,id=sprite_body_frame(alias,&pose);
    if(id<0 || pose!=frame || id==body)return -1;
    const BYTE *a=bodies[id].pair->remastered,*b=bodies[body].pair->remastered;
    if(frame>=word_at(a) || frame>=word_at(b))return -1;
    *crop_x+=a[6+frame*8]-word_at(a+2)/2-b[6+frame*8]+word_at(b+2)/2;
    *crop_y+=a[7+frame*8]-word_at(a+4)/2-b[7+frame*8]+word_at(b+4)/2;
    /* The Winter shipyard and Swamp oil patch have one extra pose with
       the same rectangle. Hold the last art pose for that native command. */
    *last=frame;
    if(frame+1==word_at(b)){
        while(*last+1<word_at(a) && *last+1<BODY_FRAMES &&
              !memcmp(a+6+frame*8,a+6+(*last+1)*8,4))(*last)++;
    }
    return id;
}

static int load_native_bodies(void){
    FILE *f=fopen("WorldHD/native-bodies.bin","rb");
    if(!f)return 0;
    BYTE head[10];
    int ok=fread(head,1,10,f)==10 && (!memcmp(head,"W2BODY02",8) || !memcmp(head,"W2BODY01",8));
    unsigned count=ok?word_at(head+8):0;
    DWORD crc[512];
    if(!count || count>BODY_TYPES)ok=0;
    for(unsigned i=0;ok && i<pair_count;i++)crc[i]=sprite_crc(pairs[i].classic,pairs[i].classic_size);
    for(unsigned i=0;ok && i<count;i++){
        ok=fread(head,1,6,f)==6;
        if(!ok)break;
        unsigned type=head[4],length=head[5];
        SpriteBody *body=&bodies[i];
        ok=type<=4 && length && length<sizeof(body->path) && fread(body->path,1,length,f)==length;
        if(!ok)break;
        for(unsigned j=0;j<pair_count;j++)if(crc[j]==dword_at(head)){
            body->pair=&pairs[j];break;
        }
        body->building=type==4;
        if(type && !body->building){
            if(!body->pair || worker_pairs[type-1])ok=0;
            else worker_pairs[type-1]=body->pair;
        }
    }
    ok=ok && fgetc(f)==EOF;
    fclose(f);
    for(unsigned i=0;i<WORKER_TYPES;i++)if(!worker_pairs[i])ok=0;
    if(ok){
        body_count=count;
        for(unsigned i=0;i<count;i++){
            SpritePair *pair=bodies[i].pair;
            if(!pair)continue;
            if(!strcmp(bodies[i].path,"art/unit/human/grunt.grp") && prepare_transparent_footman(pair))
                footman_pair=pair;
            pair->body_id=i+1;
            const char *leaf=strrchr(bodies[i].path,'/');
            if(!leaf)continue;
            leaf++;
            if(!strcmp(leaf,"death.grp"))pair->stock_mobile=1;
            if(leaf[0] && leaf[1]=='_')leaf+=2;
            if(!strcmp(leaf,"mine.grp") || !strcmp(leaf,"patch.grp") || pair->stock_mobile)
                pair->neutral=1;
        }
    }
    return ok;
}

static int load_pairs(void){
    FILE *f=fopen("WorldHD/sprite-modes.grpbin","rb");
    if(!f)return 0;
    fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
    if(size<12 || size>64*1024*1024){fclose(f);return 0;}
    storage=malloc(size);
    int ok=storage && fread(storage,1,size,f)==(size_t)size;
    fclose(f);
    if(!ok || memcmp(storage,"W2MOD001",8))goto invalid;
    unsigned count=dword_at(storage+8);
    if(!count || count>512)goto invalid;
    size_t pos=12;
    for(unsigned i=0;i<count;i++){
        if(size-pos<8)goto invalid;
        unsigned a=dword_at(storage+pos),b=dword_at(storage+pos+4);pos+=8;
        if(a<14 || b<14 || a>size-pos || b>size-pos-a)goto invalid;
        const BYTE *stock=storage+pos,*hd=stock+a;
        unsigned n=word_at(stock),header=6+n*8;
        if(!n || header>a || header>b || memcmp(stock,hd,6))goto invalid;
        unsigned last=header-8,base=dword_at(stock+last+4);
        if(base<header || base>a || stock[last+3]*2u>a-base)goto invalid;
        pairs[i]=(SpritePair){stock,hd,a};pos+=a+b;
    }
    if(pos!=(size_t)size)goto invalid;
    pair_count=count;return 1;
invalid:
    free(storage);storage=NULL;return 0;
}

void sprite_modes_select(BOOL remastered){
    InterlockedExchange(&use_remastered,remastered);
}

/* The viewport caches stationary sprites until the camera tile changes.
   Repaint the current camera tile through the same Combat viewport routine. */
void sprite_modes_refresh(void){
    if(!combat_draw)return;
    BYTE *game=(BYTE *)GetModuleHandleA(NULL);
    if(!*(void **)(combat_state+0xad5cc))return;
    WORD x=word_at(combat_state+0xabefa),y=word_at(combat_state+0xabef8);
    *(WORD *)(combat_state+0xad604)=0xffff;
    ((void (__cdecl *)(int,int))(game+0x11b00))(x,y);
}

/* Allies and Messages register this same paint callback for each player row. */
static void __cdecl draw_player_swatch(const BYTE *widget){
    unsigned player=word_at(widget+0x24);
    if(!InterlockedCompareExchange(&use_remastered,0,0) || player>=16 ||
       combat_base[0xa48bc+player]!=228){
        ((void (__cdecl *)(const BYTE *))(combat_base+0x1e880))(widget);
        return;
    }
    int x=(short)word_at(widget+4),y=(short)word_at(widget+6);
    int w=(short)word_at(widget+8)-x+1,h=(short)word_at(widget+10)-y+1;
    combat_state[0xd528c]=239; /* Opaque black in Combat's interface palette. */
    ((void (__cdecl *)(int,int,int,int))(combat_base+0x889c0))(x,y,w,h);
    ((void (__cdecl *)(const BYTE *,int))(combat_base+0x5d90))(widget,246);
}

static void install_player_swatch(void){
    BYTE *registration=combat_base+0x1e7fa;
    DWORD protection;
    if(memcmp(registration,"\xc7\x46\x2e",3) ||
       dword_at(registration+3)!=(DWORD)(uintptr_t)(combat_base+0x1e880) ||
       !VirtualProtect(registration+3,4,PAGE_EXECUTE_READWRITE,&protection))return;
    DWORD painter=(DWORD)(uintptr_t)draw_player_swatch;
    memcpy(registration+3,&painter,4);
    FlushInstructionCache(GetCurrentProcess(),registration,7);
    VirtualProtect(registration+3,4,protection,&protection);
}

void sprite_modes_install(void){
    if(combat_draw)return;
    /* These are the three verified Combat BNE world draw sites for mobile
       units, their other drawing branch, and buildings. The game thread
       installs them together. Leave other executable layouts alone. */
    static const unsigned sites[]={0x542fb,0x54b65,0x54bca,0x54db4,0x55599};
    BYTE *game=(BYTE *)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)game;
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(game+dos->e_lfanew);
    /* The English 4.6 installer ships two BNE variants and a GOG variant.
       They share the stock viewport layout. Only the 5.0 widescreen image
       has an additional vertical offset for the chat overlay. */
    DWORD stamp=nt->FileHeader.TimeDateStamp,size=nt->OptionalHeader.SizeOfImage;
    if(stamp==0x674e3885 && size==0x157000)
        widescreen_chat_offset=game+0x1504f4;
    else if(size!=0xdb000 || (stamp!=0x3b01973f && stamp!=0x3b098e14))
        return;
    combat_state=game+(stamp==0x3b098e14 ? 80 : 0);
    static const BYTE camera_signature[]={0x51,0x8b,0x4c,0x24,0x08,0x53,0x56,0x57};
    if(nt->OptionalHeader.SizeOfImage<0xad610 ||
       memcmp(game+0x11b00,camera_signature,sizeof(camera_signature)))return;
    BYTE *target=game+0x54310;
    for(unsigned i=0;i<sizeof(sites)/sizeof(*sites);i++){
        BYTE *call=game+sites[i];
        if(call[0]!=0xe8 || call+5+(int32_t)dword_at(call+1)!=target)return;
    }
    static const unsigned building_calls[]={0x20c03,0x20ce0,0x20f0c,0x31fac};
    for(unsigned i=0;i<4;i++){
        BYTE *call=game+building_calls[i];
        if(call[0]!=0xe8 || call+5+(int32_t)dword_at(call+1)!=game+0x551e0)return;
    }
    if(!load_pairs())return;
    DWORD protection;
    /* All three call instructions lie on two adjacent text pages. */
    BYTE *first=game+sites[0];
    size_t span=sites[4]-sites[0]+5;
    if(!VirtualProtect(first,span,PAGE_EXECUTE_READWRITE,&protection)){
        free(storage);storage=NULL;pair_count=0;return;
    }
    combat_draw=(CombatDraw)target;
    for(unsigned i=0;i<sizeof(sites)/sizeof(*sites);i++){
        BYTE *call=game+sites[i];CombatDraw handler=i==1?draw_air_shadow:(i==0 || i==3)?draw_effect:draw_sprite;
        DWORD offset=(DWORD)((uintptr_t)handler-(uintptr_t)(call+5));
        memcpy(call+1,&offset,4);
    }
    FlushInstructionCache(GetCurrentProcess(),first,span);
    VirtualProtect(first,span,protection,&protection);
    BYTE *batch_call=game+0x21d26;
    if(nt->OptionalHeader.SizeOfImage>=0xbf180 && batch_call[0]==0xe8 && batch_call+5+(int32_t)dword_at(batch_call+1)==game+0x54a90 &&
       load_native_bodies() && VirtualProtect(batch_call,5,PAGE_EXECUTE_READWRITE,&protection)){
        InitializeCriticalSection(&batch_lock);
        combat_base=game;
        install_player_swatch();
        unsigned marker=GetPrivateProfileIntA("MMblack","PaletteIndex",228,".\\plugin\\MMblack.ini");
        if(marker>0 && marker<256)black_minimap_color=marker;
        char option[2]={0};
        capture_terrain=GetEnvironmentVariableA("WAR2_NATIVE_SPRITE_TEST",option,sizeof(option))==1 && option[0]=='1';
        capture_gameplay=!d3d_test_active && gameplay_renderer_requested(capture_terrain);
        if(capture_gameplay){
            BYTE *effect_call=game+0x21f52;
            DWORD prior;
            if(effect_call[0]==0xe8 && effect_call+5+(int32_t)dword_at(effect_call+1)==game+0x54270 &&
               VirtualProtect(effect_call,5,PAGE_EXECUTE_READWRITE,&prior)){
                DWORD rel=(DWORD)((uintptr_t)draw_viewport_effect-(uintptr_t)(effect_call+5));
                memcpy(effect_call+1,&rel,4);
                FlushInstructionCache(GetCurrentProcess(),effect_call,5);
                VirtualProtect(effect_call,5,prior,&prior);
            }else capture_gameplay=0;
        }
        capture_terrain|=capture_gameplay;
        for(unsigned i=0;i<4;i++){
            BYTE *call=game+building_calls[i];
            DWORD prior;
            if(VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&prior)){
                DWORD rel=(DWORD)((uintptr_t)draw_buildings-(uintptr_t)(call+5));
                memcpy(call+1,&rel,4);
                FlushInstructionCache(GetCurrentProcess(),call,5);
                VirtualProtect(call,5,prior,&prior);
            }
        }
        native_units=(void (__cdecl *)(void))(game+0x54a90);
        DWORD offset=(DWORD)((uintptr_t)draw_units-(uintptr_t)(batch_call+5));
        memcpy(batch_call+1,&offset,4);
        FlushInstructionCache(GetCurrentProcess(),batch_call,5);
        VirtualProtect(batch_call,5,protection,&protection);
        InterlockedExchange(&units_ready,1);
    }
    BYTE *preview=game+0x3ae54;
    BYTE *preview_target=game+0x53770;
    if(preview[0]==0xe8 && preview+5+(int32_t)dword_at(preview+1)==preview_target &&
       VirtualProtect(preview,5,PAGE_EXECUTE_READWRITE,&protection)){
        combat_preview=(CombatPreview)preview_target;
        DWORD offset=(DWORD)((uintptr_t)draw_preview-(uintptr_t)(preview+5));
        memcpy(preview+1,&offset,4);
        FlushInstructionCache(GetCurrentProcess(),preview,5);
        VirtualProtect(preview,5,protection,&protection);
    }
}
