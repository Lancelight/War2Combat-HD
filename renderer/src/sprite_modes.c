/* Combat's unit and building draw calls both pass a raw GRP as argument three.
   Select the source here, before Combat applies clipping, owner color, or overlap. */
#include <windows.h>
#include "unit_draws.h"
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
static BYTE *storage;
static SpritePair pairs[512];
static unsigned pair_count;
static volatile LONG use_remastered;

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
    for(unsigned i=0;i<pair_count;i++){
        if(same_grp(grp,&pairs[i])){result=&pairs[i];break;}
    }
    if(in_unit_pass || in_building_pass){pass_pairs[slot].grp=grp;pass_pairs[slot].pair=result;}
    return result;
}
static SpritePair *worker_pairs[WORKER_TYPES];
static volatile LONG units_ready;
static BYTE *combat_base;
static int first_body_repaint=1;
BOOL graphics_menu_request_sprite_refresh(void);
static void (__cdecl *native_units)(void);
static UnitBatch writing, buildings, published;
static DWORD building_camera_x,building_camera_y;

static void __cdecl draw_buildings(void){
    buildings.count=0;
    buildings.valid=InterlockedCompareExchange(&use_remastered,0,0)!=0;
    building_camera_x=dword_at(combat_base+0xad5e8);
    building_camera_y=dword_at(combat_base+0xad5ec);
    memset(pass_pairs,0,sizeof(pass_pairs));
    in_building_pass=1;
    ((void (__cdecl *)(void))(combat_base+0x551e0))();
    in_building_pass=0;
}
static CRITICAL_SECTION batch_lock;
static int capture_terrain,capture_gameplay;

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
    const WORD *tiles=*(const WORD **)(combat_base+0xad5cc);
    unsigned side=word_at(combat_base+0xacbdc);
    unsigned x=word_at(combat_base+0xabefa),y=word_at(combat_base+0xabef8);
    unsigned cols=word_at(combat_base+0x96e7c),rows=word_at(combat_base+0x96e7e);
    view->cols=view->rows=0;
    view->visibility_valid=0;
    if(!tiles || !side || side>MAP_SIDE_LIMIT || x>=side || y>=side ||
       !cols || !rows || cols>side-x || rows>side-y)return;
    view->era=word_at(combat_base+0xacc10);
    view->cols=cols;
    view->rows=rows;
    for(unsigned row=0;row<rows;row++)
        memcpy(view->ids+row*cols,tiles+(y+row)*side+x,cols*sizeof(*tiles));
    const BYTE *dim=*(const BYTE **)(combat_base+0xad5b8);
    const BYTE *dark=*(const BYTE **)(combat_base+0xad5e0);
    const BYTE *vx=*(const BYTE **)(combat_base+0xad608);
    const BYTE *vr=*(const BYTE **)(combat_base+0xad5c4);
    if(!dim || !dark || !vx || !vr)return;
    if(dword_at(combat_base+0xad98c)&1){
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
static void snapshot_minimap(MinimapView *map,const TerrainView *view){
    map->side=0;
    if(!view->visibility_valid)return;
    unsigned side=word_at(combat_base+0xacbdc);
    const WORD *tiles=*(const WORD **)(combat_base+0xad5cc);
    const BYTE *dim=*(const BYTE **)(combat_base+0xad5b8);
    const BYTE *dark=*(const BYTE **)(combat_base+0xad5e0);
    int reveal=dword_at(combat_base+0xad98c)&1;
    map->camera_x=word_at(combat_base+0xabefa);
    map->camera_y=word_at(combat_base+0xabef8);
    for(unsigned i=0;i<side*side;i++){
        unsigned tile=tiles[i]&0x7ff;
        map->cells[i]=reveal || !dim[i]?tile:dark[i]?0:tile|0x8000;
    }
    map->side=side;
}

int sprite_gameplay_active(void){
    return InterlockedCompareExchange(&units_ready,0,0) && word_at(combat_base+0xae430)==3;
}

/* Combat populates the command panel after selection or target mode changes.
   Capture the same visible icon controls used by its command button painter. */
static void snapshot_command_panel(GameplayHud *hud,unsigned player){
    const BYTE *panel=*(const BYTE **)(combat_base+0xbdc70);
    if(!panel || !(dword_at(panel+0x18)&8))return;
    int ramp=combat_base[0xa48bc+player]-208;
    hud->command_team=ramp>=0 && ramp<=28 && ramp%4==0?ramp/4:0;
    const BYTE *button=*(const BYTE **)(panel+0x46);
    for(;button && hud->command_count<9;button=*(const BYTE *const *)button){
        if(!(dword_at(button+0x18)&8) || dword_at(button+0x2e)!=(DWORD)(combat_base+0x45280))continue;
        unsigned icon=word_at(button+0x24);
        if(icon>=256)continue;
        unsigned i=hud->command_count++;
        hud->commands[i].frame=icon;
        hud->commands[i].x=(short)word_at(panel+4)+(short)word_at(button+4)+4;
        /* The command panel has its own surface at the bottom of the sidebar. */
        hud->commands[i].y=336+(short)word_at(button+6)+4;
    }
}
static void snapshot_selection(GameplayHud *hud){
    for(int i=0;i<9;i++){
        const BYTE *u=*(const BYTE **)(combat_base+0xbb7fc+4*i);
        if(!u || u[39]>104)continue;
        unsigned id=u[39];
        SelectedUnit *s=&hud->selected[hud->selected_count++];
        s->frame=word_at(combat_base+0xa3d58+16*id);
        int color=u[45]<16?combat_base[0xa48bc+u[45]]-208:-1;
        s->team=color>=0 && color<=28 && color%4==0?color/4:0;
        if(*(const void **)(combat_base+0xbdcd4)){
            unsigned string_id=word_at(combat_base+0xa3d5c+16*id);
            const char *name=((const char *(__cdecl *)(unsigned))(combat_base+0x4a650))(string_id);
            if(name)snprintf(s->name,sizeof(s->name),"%s",name);
        }
        s->hp=word_at(u+34);
        s->max_hp=word_at(combat_base+0xcfd34+2*id);
        s->tile_x=word_at(u+24);s->tile_y=word_at(u+26);
        s->width=word_at(combat_base+0xcee1c+4*id);
        s->height=word_at(combat_base+0xcee1e + 4*id);
    }
}
void sprite_units_snapshot(UnitBatch *dest){
    dest->valid=dest->count=0;
    dest->terrain.cols=dest->terrain.rows=0;
    if(!InterlockedCompareExchange(&units_ready,0,0))return;
    EnterCriticalSection(&batch_lock);
    copy_view(&dest->terrain,&published.terrain);
    if(capture_gameplay){
        dest->minimap.side=published.minimap.side;
        dest->minimap.camera_x=published.minimap.camera_x;
        dest->minimap.camera_y=published.minimap.camera_y;
        memcpy(dest->minimap.cells,published.minimap.cells,published.minimap.side*published.minimap.side*sizeof(*dest->minimap.cells));
    }
    dest->hud=published.hud;
    dest->valid=published.valid;
    dest->count=published.count;
    memcpy(dest->draws,published.draws,dest->count*sizeof(UnitDraw));
    LeaveCriticalSection(&batch_lock);
}

static void __cdecl draw_units(void){
    writing.count=0;
    writing.valid=InterlockedCompareExchange(&use_remastered,0,0)!=0;
    memset(pass_pairs,0,sizeof(pass_pairs));
    if(writing.valid && buildings.valid &&
       building_camera_x==dword_at(combat_base+0xad5e8) && building_camera_y==dword_at(combat_base+0xad5ec)){
        memcpy(writing.draws,buildings.draws,buildings.count*sizeof(UnitDraw));
        writing.count=buildings.count;
    }
    in_unit_pass=1;
    native_units();
    in_unit_pass=0;
    EnterCriticalSection(&batch_lock);
    if(capture_terrain && writing.valid){
        snapshot_terrain(&published.terrain);
    }else published.terrain.cols=published.terrain.rows=0;
    if(capture_gameplay && writing.valid){
        snapshot_minimap(&published.minimap,&published.terrain);
        GameplayHud *hud=&published.hud;
        unsigned player=combat_base[0xacb18];
        memset(hud,0,sizeof(*hud));
        if(player<16){
            /* Combat keeps separate running totals for its animated counters. */
            hud->gold=dword_at(combat_base+0xbe124);
            hud->lumber=dword_at(combat_base+0xbe110);
            hud->oil=dword_at(combat_base+0xbe160);
            hud->food=(unsigned short)(word_at(combat_base+0xada7c+2*player)-word_at(combat_base+0xadefc+2*player));
            hud->capacity=min(200,word_at(combat_base+0xadc1c+2*player));
            hud->orc=combat_base[0xabb2c]!=0;
            snapshot_selection(hud);
            snapshot_command_panel(hud,player);
        }
    }

    published.valid=writing.valid;
    published.count=writing.count;
    memcpy(published.draws,writing.draws,writing.count*sizeof(UnitDraw));
    LeaveCriticalSection(&batch_lock);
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
    int color=combat_base[0x94590]-208;
    if(pair->neutral && (color<0 || color>28 || color%4))color=0;
    if(batch==&buildings && (color<0 || color>28 || color%4))return;
    if(batch->count>=UNIT_DRAW_LIMIT || color<0 || color>28 || color%4){
        batch->valid=0;
        return;
    }
    const BYTE *rect=pair->remastered+6+frame*8;
    int flipped=unit[10]>=5;
    int dx=rect[0]-word_at(pair->remastered+2)/2;
    int x=(short)word_at(unit)+(short)word_at(combat_base+0xbf154)
          -(int)dword_at(combat_base+0xad5e8)+word_at(combat_base+0x96e74);
    int y=(short)word_at(unit+2)+(short)word_at(combat_base+0xbf156)-(short)word_at(combat_base+0xbf17e)
          -(int)dword_at(combat_base+0xad5ec)+word_at(combat_base+0x96e76);
    batch->draws[batch->count++]=(UnitDraw){pair->body_id-1,frame,x+(flipped?-dx:dx),
        y-word_at(pair->remastered+4)/2+rect[1],flipped,color/4};
}

typedef void (__cdecl *SpriteRaster)(int,int,const void *,const void *);
static void __cdecl skip_sprite_pixels(int x,int y,const void *frame,const void *clip){
    (void)x;(void)y;(void)frame;(void)clip;
}

/* The game thread owns this direction table. Keep its visibility result,
   clipping flags and selection side effects while the GPU owns this body. */
static int draw_mapped_body(int a,void *unit,const SpritePair *pair,int frame){
    unsigned direction=((const BYTE *)unit)[10];
    if(!capture_gameplay || !sprite_gameplay_active() || combat_base[0xbf17d]!=1 || direction>=8)
        return combat_draw(a,unit,pair->remastered,frame);
    SpriteRaster volatile *entry=(SpriteRaster volatile *)(combat_base+0xa487c)+direction;
    SpriteRaster original=*entry;
    *entry=skip_sprite_pixels;
    int drawn=combat_draw(a,unit,pair->remastered,frame);
    *entry=original;
    return drawn;
}

static int __cdecl draw_sprite(int a,void *unit,const BYTE *grp,int frame){
    const BYTE *u=unit;
    SpritePair *pair=selected_pair(grp);
    if(in_building_pass && pair && pair->body_id && u && sprite_is_building(pair->body_id-1)){
        int drawn=draw_mapped_body(a,unit,pair,frame);
        if(drawn&255)record_body(&buildings,pair,u,(BYTE)frame);
        return drawn;
    }
    if(in_unit_pass && pair && pair->body_id && u && combat_base[0xbf17d]==1){
        if(u[39]==2 && (u[43]==2 || u[43]==105 || u[43]==106))
            pair=worker_pairs[worker_cargo(u[117])];
        int drawn=draw_mapped_body(a,unit,pair,frame);
        if(drawn&255){
            record_body(&writing,pair,u,(BYTE)frame);
            if(first_body_repaint && graphics_menu_request_sprite_refresh())first_body_repaint=0;
        }
        return drawn;
    }
    return combat_draw(a,unit,pair?pair->remastered:grp,frame);
}
static void __cdecl draw_preview(const BYTE *grp,int frame,void *surface,void *box){
    SpritePair *pair=selected_pair(grp);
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
    if(!*(void **)(game+0xad5cc))return;
    WORD x=word_at(game+0xabefa),y=word_at(game+0xabef8);
    *(WORD *)(game+0xad604)=0xffff;
    ((void (__cdecl *)(int,int))(game+0x11b00))(x,y);
}

void sprite_modes_install(void){
    if(combat_draw)return;
    /* These are the three verified Combat BNE world draw sites for mobile
       units, their other drawing branch, and buildings. The game thread
       installs them together. Leave other executable layouts alone. */
    static const unsigned sites[]={0x54b65,0x54bca,0x55599};
    BYTE *game=(BYTE *)GetModuleHandleA(NULL);
    IMAGE_DOS_HEADER *dos=(IMAGE_DOS_HEADER *)game;
    IMAGE_NT_HEADERS *nt=(IMAGE_NT_HEADERS *)(game+dos->e_lfanew);
    if(nt->OptionalHeader.SizeOfImage<0x55600)return;
    static const BYTE camera_signature[]={0x51,0x8b,0x4c,0x24,0x08,0x53,0x56,0x57};
    if(nt->OptionalHeader.SizeOfImage<0xad610 ||
       memcmp(game+0x11b00,camera_signature,sizeof(camera_signature)))return;
    BYTE *target=game+0x54310;
    for(unsigned i=0;i<3;i++){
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
    size_t span=sites[2]-sites[0]+5;
    if(!VirtualProtect(first,span,PAGE_EXECUTE_READWRITE,&protection)){
        free(storage);storage=NULL;pair_count=0;return;
    }
    combat_draw=(CombatDraw)target;
    for(unsigned i=0;i<3;i++){
        BYTE *call=game+sites[i];DWORD offset=(DWORD)((uintptr_t)draw_sprite-(uintptr_t)(call+5));
        memcpy(call+1,&offset,4);
    }
    FlushInstructionCache(GetCurrentProcess(),first,span);
    VirtualProtect(first,span,protection,&protection);
    BYTE *batch_call=game+0x21d26;
    if(nt->OptionalHeader.SizeOfImage>=0xbf180 && batch_call[0]==0xe8 && batch_call+5+(int32_t)dword_at(batch_call+1)==game+0x54a90 &&
       load_native_bodies() && VirtualProtect(batch_call,5,PAGE_EXECUTE_READWRITE,&protection)){
        InitializeCriticalSection(&batch_lock);
        combat_base=game;
        char option[2]={0};
        capture_terrain=GetEnvironmentVariableA("WAR2_NATIVE_SPRITE_TEST",option,sizeof(option))==1 && option[0]=='1';
        capture_gameplay=GetEnvironmentVariableA("WAR2_GAMEPLAY_RENDERER",option,sizeof(option))==1 && option[0]=='1';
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
