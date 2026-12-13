#include "world.h"
#include "forest.h"
#include "terrain_sprites.h"
#include "d3d9_scene.h"
#include "lodepng.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unit_draws.h"
#include "gameplay_mode.h"
#define SLOT_COUNT 64
#define PAGE_SIZE 1280
#define ATLAS_SIZE (PAGE_SIZE*8)
#define DXT5 0x83F3
#define DXT1 0x83F0
#define BASE_PROBES 12
#define TILE_PROBES (3*BASE_PROBES)
#define MAX_RECORDS 5000
#define MAX_ANCHORS 62
#define MAX_LINKS (MAX_RECORDS*MAX_ANCHORS*2)
#define OWNER_FIRST 208
#define PAGE_MISSING (-1)
typedef unsigned char Byte;
typedef struct {uint16_t page; Byte x,y;} Placement;
typedef struct {Byte key[4],x,y;} Anchor;
typedef struct {
    Byte kind,anchor_count,group,submerged,surface_ship,foreground,roof_overlay,whirlwind,charm,anchors_indexed,click_marker,cloth;
    unsigned w,h,poses;
    Placement *placements;
    Anchor anchor[MAX_ANCHORS];
    Byte *pixels, *coverage, *alternate_mine;
    char *name;
    int converted, crop_x, crop_y, building_fringe;
} Frame;
typedef struct {uint32_t key; int next,frame; Byte x,y,flipped;} Link;
typedef struct {int group,page;unsigned last_used;} Slot;
static struct {
    int w,h,era,common_count,count,link_count,tile_count,ready,reported;
    unsigned generation;
    uint32_t *land,*units,*charms,*display_charms;
    int *tile_ids;
    Frame frame[MAX_RECORDS];
    Byte *fog,*shroud;
    int fog_heads[65536],fog_count;
    Link fog_links[MAX_LINKS],links[MAX_LINKS];
    int owner_heads[256], heads[65536], foreground_heads[65536], tile[500], tile_heads[TILE_PROBES][1024], tile_next[TILE_PROBES][500];
    Slot cache[SLOT_COUNT];
    GLuint textures[10];
    Byte resource_strip[2][16][448];
    int strip_ready;
    Byte orc_panel[464][176];
    int orc_ready,sparse_count;
    Link sparse[256];
    int sparse_head[256];
    unsigned char palettes[4][768];
    GLint time_uniform,water_tileset_uniform,gray_uniform,dialog_uniform;
    Byte *dialog_screen;
    int look;
    int dialog_id,dialog_x,dialog_y,dialog_w,dialog_h,dialog_cached,animated_poses;
    DWORD pose_tick;
    int grayscale;
} scene;
/* Two RGBA8 texels per submitted draw live below the visible ownership map.
   Keep the sampler count unchanged for devices with 16 fragment samplers. */
typedef struct { int16_t x,y; Byte atlas_x,atlas_y,page,width_minus_one; } GpuUnit;
static int unit_table_rows;
static UnitBatch units;
static int commands_indexed;
static struct {
    int enabled, active, catalog_ready, terrain_changed;
    unsigned match_generation;
    MinimapView previous_map;
    unsigned previous_cols,previous_rows,terrain_cols,terrain_rows;
    unsigned char terrain_edges[16][128];
    PFNGLBLENDFUNCPROC blend;
    PFNGLDISABLEPROC disable;
    uint32_t tile[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
    uint32_t map_pixels[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT],tile_colors[500];
    int portrait[256];
    GLint map_uniform,view_uniform,guide_uniform;
} gameplay;
static struct {
    int enabled, active, command;
    GLint pass, rect, atlas, motion;
    Byte *previous_screen;
    UnitBatch previous;
    int previous_era;
    Byte residual[MAP_SIDE_LIMIT*MAP_SIDE_LIMIT];
} direct_scene;
static int unit_frame[DRAW_TYPES][BODY_FRAMES];
void world_snapshot_units(void){sprite_units_snapshot(&units);}
int world_has_unit_commands(void){return units.valid && scene.ready;}

static const Byte probes[BASE_PROBES][2]={{2,3},{14,9},{22,24},{3,17},{24,3},{10,26},{19,16},{13,2},{5,28},{11,13},{23,12},{7,21}};
static PFNGLCOMPRESSEDTEXIMAGE2DPROC allocate_blocks;
static PFNGLCOMPRESSEDTEXSUBIMAGE2DPROC upload_blocks;

static uint32_t key_at(const Byte *p){uint32_t v;memcpy(&v,p,4);return v;}
/* Spaced probes can see between the black pixels at either fog checker parity. */
static uint32_t terrain_key(const Byte *tile,int pitch,int probe){
    int n=probe%BASE_PROBES;
    const Byte *p=tile+probes[n][1]*pitch+probes[n][0];
    if(probe<BASE_PROBES)return key_at(p);
    if(probe>=2*BASE_PROBES)p++;
    return p[0]|((uint32_t)p[2]<<8)|((uint32_t)p[4]<<16)|((uint32_t)p[6]<<24);
}
static unsigned hash(uint32_t k){return (k*2654435761U ^ (k>>11))>>16;}
static int read_u16(FILE *f){uint16_t v;return fread(&v,sizeof(v),1,f)==1?v:-1;}
#include "hud_font.h"
static void log_event(const char *msg){
    FILE *f=fopen("WorldHD/runtime.log","a");
    if(f){fprintf(f,"%s\n",msg);fclose(f);}
}
static void free_records(int first){
    for(int i=first;i<scene.count;i++){
        Frame *r=&scene.frame[i];
        free(r->name);free(r->placements);free(r->pixels);free(r->coverage);
        memset(r,0,sizeof(*r));
    }
    scene.count=first;
}
static int load_records(int group,const char *file){
    char path[96],magic[8];int start=scene.count;
    snprintf(path,sizeof(path),"WorldHD/%s/%s",folders[group],file);
    FILE *f=fopen(path,"rb");
    if(!f)return 0;
    if(fread(magic,8,1,f)!=1)goto invalid;
    int stock=!memcmp(magic,"W2HDv002",8);
    if(!stock && memcmp(magic,"W2HDv001",8))goto invalid;
    for(;;){
        int kind=fgetc(f);
        if(kind==EOF)break;
        if(scene.count>=MAX_RECORDS || kind>2)goto invalid;
        Frame *r=&scene.frame[scene.count++];
        r->converted=strstr(file,"sprite-modes.bin")!=NULL;
        r->kind=kind;r->group=group;r->anchor_count=fgetc(f);
        r->w=read_u16(f);r->h=read_u16(f);r->poses=read_u16(f);
        int length=read_u16(f);
        if(r->anchor_count>6 || r->w==0 || r->w>256 || r->h==0 || r->h>256 ||
           !r->poses || r->poses>64 || length<1 || length>200)goto invalid;
        r->name=calloc(length+1,1);r->placements=malloc(r->poses*sizeof(Placement));
        r->pixels=malloc(r->w*r->h);
        if(!r->name || !r->placements || !r->pixels || fread(r->name,1,length,f)!=(unsigned)length ||
           fread(r->placements,sizeof(Placement),r->poses,f)!=r->poses ||
           fread(r->anchor,sizeof(Anchor),r->anchor_count,f)!=r->anchor_count ||
           fread(r->pixels,r->w,r->h,f)!=r->h)goto invalid;
        if(stock && !kind){
            size_t bytes=(r->w*r->h+7)/8;
            r->coverage=malloc(bytes);
            if(!r->coverage || fread(r->coverage,1,bytes,f)!=bytes)goto invalid;
        }
    }
    if(ferror(f) || scene.count==start)goto invalid;
    fclose(f);return 1;
invalid:
    fclose(f);free_records(start);log_event("Invalid HD frame catalog");return 0;
}
/* Every family has immutable atlas pages. Switch catalogs without
   invalidating the texture cache or changing the native ERA. */
#include "terrain_art.h"
static int catalog_changed(int era){
    return era!=scene.era || scene.look!=graphics_terrain_look(era);
}
static int load_group(int group){
    if(group){
        int era=group-1;
        scene.look=graphics_terrain_look(era);
        if(scene.look!=LOOK_ORIGINAL){
            const TerrainStyle *style=&terrain_styles[scene.look];
            int start=scene.count,source=style->art+1;
            if(load_records(source,style->catalog) && load_records(source,style->sprites))return 1;
            free_records(start);
            graphics_terrain_unavailable(scene.look);
            scene.look=LOOK_ORIGINAL;
        }
        /* The original Winter files were preserved in a subfolder when
           snow animation was introduced. Older packages only have the root. */
        if(era==MAP_WINTER && load_records(group,"original/records.bin")){
            load_records(group,"original/sprite-modes.bin");
            return 1;
        }
    }
    if(!load_records(group,"records.bin"))return 0;
    load_records(group,"sprite-modes.bin");
    return 1;
}
/* A central explosion can leave only the outer edge of a building visible. */
static int owner_run(const Byte *p,int packed);
static void add_edge_anchors(Frame *r){
    if(r->anchors_indexed || r->kind || r->w<12 || r->h<12)return;
    r->anchors_indexed=1;
    for(int band=0;band<6;band++)for(int side=0;side<4;side++){
        int vertical=side>=2;
        int depth=vertical?r->h:r->w-3;
        int length=vertical?r->w-3:r->h;
        int found=0;
        for(int step=0;step<depth && !found;step++){
            int cross=(side&1)?depth-1-step:step;
            for(int along=band*length/6;along<(band+1)*length/6;along++){
                int x=vertical?along:cross,y=vertical?cross:along;
                const Byte *run=r->pixels+y*r->w+x;
                if(run[0]==run[1] && run[1]==run[2] && run[2]==run[3])continue;
                int clean=1;
                for(int j=0;j<4;j++)if(!run[j] || (run[j]>=208 && run[j]<=211))clean=0;
                if(!clean)continue;
                found=1;
                int duplicate=0;
                for(int j=0;j<r->anchor_count;j++)if(r->anchor[j].x==x && r->anchor[j].y==y)duplicate=1;
                if(!duplicate && r->anchor_count<30){
                    Anchor *a=&r->anchor[r->anchor_count++];
                    memcpy(a->key,run,4);a->x=x;a->y=y;
                }
                break;
            }
        }
    }
    /* A crossing silhouette can cover every edge key while leaving the
       middle of the body visible. Index a distinct run in each quadrant
       subdivision, including the center of common mobile sprites. */
    for(int row=0;row<4;row++)for(int col=0;col<4;col++){
        int best=-1,score=0;
        for(int y=row*r->h/4;y<(row+1)*r->h/4;y++)
            for(int x=col*(r->w-3)/4;x<(col+1)*(r->w-3)/4;x++){
                const Byte *v=r->pixels+y*r->w+x;
                int valid=1;
                for(int j=0;j<4;j++)if(!v[j] || (v[j]>=208 && v[j]<=211))valid=0;
                if(!valid)continue;
                int diversity=(v[0]!=v[1])+(v[1]!=v[2])+(v[2]!=v[3]);
                if(diversity>score){score=diversity;best=y*r->w+x;}
            }
        if(best<0 || r->anchor_count>=MAX_ANCHORS)continue;
        int x=best%r->w,y=best/r->w,existing=0;
        for(int j=0;j<r->anchor_count;j++)if(r->anchor[j].x==x && r->anchor[j].y==y)existing=1;
        if(!existing){
            Anchor *a=&r->anchor[r->anchor_count++];
            memcpy(a->key,r->pixels+best,4);a->x=x;a->y=y;
        }
    }
    for(int row=0;row<4;row++)for(int col=0;col<4;col++){
        int found=0;
        for(int y=row*r->h/4;y<(row+1)*r->h/4 && !found;y++)
            for(int x=col*(r->w-3)/4;x<(col+1)*(r->w-3)/4;x++){
                const Byte *v=r->pixels+y*r->w+x;
                if(v[0]==v[1] && v[1]==v[2] && v[2]==v[3])continue;
                if(owner_run(v,0)<0)continue;
                if(r->anchor_count<MAX_ANCHORS){
                    Anchor *a=&r->anchor[r->anchor_count++];
                    memcpy(a->key,v,4);a->x=x;a->y=y;
                }
                found=1;break;
            }
    }
}
/* Four consecutive player shades keep their low two bits for every player. */
static int owner_run(const Byte *p,int packed){
    int base=packed?(p[0]&252):208;
    if(base<208 || base>236)return -1;
    int key=0;
    for(int i=0;i<4;i++){
        if(p[i]<base || p[i]>base+3)return -1;
        key=(key<<2)+(p[i]-base);
    }
    return key;
}
static int owner_index(Byte v){return v>=OWNER_FIRST && v<OWNER_FIRST+4;}
/* Stationary roofs reuse the same translucent edge at every presentation.
   Fold the one pixel ink halo into the atlas coverage once when indexing. */
static void cache_building_fringe(Frame *r){
    if(r->building_fringe || !r->coverage)return;
    for(int y=0;y<(int)r->h;y++)for(int x=0;x<(int)r->w;x++){
        if(!r->pixels[y*r->w+x])continue;
        for(int yy=max(0,y-1);yy<=min((int)r->h-1,y+1);yy++){
            for(int xx=max(0,x-1);xx<=min((int)r->w-1,x+1);xx++){
                unsigned offset=yy*r->w+xx;
                r->coverage[offset/8]|=1u<<(offset%8);
            }
        }
    }
    r->building_fringe=1;
}
static int is_resource_frame(const char *name){
    static const char folder[]="art/unit/other/";
    if(strncmp(name,folder,sizeof(folder)-1))return 0;
    const char *stem=name+sizeof(folder)-1;
    if(stem[0] && stem[1]=='_')stem+=2;
    return !strncmp(stem,"mine.grp:",9) || !strncmp(stem,"patch.grp:",10);
}
static void index_records(void){
    commands_indexed=units.valid;
    memset(unit_frame,-1,sizeof(unit_frame));
    memset(scene.owner_heads,-1,sizeof(scene.owner_heads));
    memset(scene.heads,-1,sizeof(scene.heads));memset(scene.tile_heads,-1,sizeof(scene.tile_heads));
    memset(scene.foreground_heads,-1,sizeof(scene.foreground_heads));
    memset(scene.fog_heads,-1,sizeof(scene.fog_heads));
    scene.fog_count=0;
    scene.link_count=scene.tile_count=scene.sparse_count=0;
    memset(scene.sparse_head,-1,sizeof(scene.sparse_head));
    for(int i=0;i<scene.count;i++){
        Frame *r=&scene.frame[i];
        int fog_only=0;
        r->cloth=!r->kind && r->group==MAP_FOREST+1 && r->poses==8 && summer_flag(r->name);
        r->submerged=r->kind==0 && (!r->coverage || !strstr(r->name,"/orc/")) && (strstr(r->name,"/sub.grp:") ||
            strstr(r->name,"/l_sub.grp:") || strstr(r->name,"/x_sub.grp:"));
        r->surface_ship=!r->kind && (strstr(r->name,"/battlshp.grp:") || strstr(r->name,"/destroy.grp:") ||
            strstr(r->name,"/transp.grp:") || strstr(r->name,"/tanker.grp:") || strstr(r->name,"/tankero.grp:"));
        /* Isolated aircraft shadows contain only black dither. Fog and building
           edges use the same pattern. Preserve Combat's own shadow pixels. */
        if(r->kind==0 && strstr(r->name,"/shadow.grp:"))continue;
        r->charm=r->kind==0 && strstr(r->name,"/charms.grp:");
        r->click_marker=!r->kind && strstr(r->name,"/blackx.grp:");
        /* Spell and projectile pixels can hide a roof just like ongoing damage fire.
           Draw the effect over the reconstructed building in the final pass. */
        r->whirlwind=!r->kind && strstr(r->name,"/phoon.grp:");
        r->roof_overlay=!r->kind && (strstr(r->name,"/ltfire.grp:") || strstr(r->name,"/hvfire.grp:") ||
            strstr(r->name,"/fire.grp:") || strstr(r->name,"/fireball.grp:") || strstr(r->name,"/boom.grp:") ||
            strstr(r->name,"/hammer.grp:") || strstr(r->name,"/lightng.grp:") ||
            r->whirlwind || strstr(r->name,"/rot.grp:") ||
            strstr(r->name,"/blizzard.grp:") || strstr(r->name,"/sparkle.grp:"));
        r->foreground=r->kind==0 && (r->click_marker || r->charm || strstr(r->name,"/griffon.grp:") ||
            strstr(r->name,"/dragon.grp:") || strstr(r->name,"/demon.grp:") || strstr(r->name,"/zep.grp:") ||
            strstr(r->name,"/orn.grp:") || strstr(r->name,"/eyeofkil.grp:") || r->roof_overlay || strstr(r->name,"/bldgdth.grp:") ||
            strstr(r->name,"_blddth.grp:"));
        if(commands_indexed && !r->kind){
            int frame;
            int body=sprite_body_frame(r->name,&frame);
            if(body>=0){
                int stock=sprite_is_building(body) || sprite_is_stock_mobile(body);
                if(r->converted || (stock && unit_frame[body][frame]<0)){
                    /* The native GRP header encloses converted ink. The atlas
                       crop also includes translucent edges and water wakes. */
                    r->crop_x=r->w;r->crop_y=r->h;
                    for(unsigned y=0;y<r->h;y++)for(unsigned x=0;x<r->w;x++)
                        if(r->pixels[y*r->w+x]){
                            if((int)x<r->crop_x)r->crop_x=x;
                            if((int)y<r->crop_y)r->crop_y=y;
                        }
                    if(!stock || sprite_stock_reference(body,frame,r->pixels,r->w,r->h,r->crop_x,r->crop_y)){
                        unit_frame[body][frame]=i;
                        if(scene.era!=art_base() && r->group==art_base()+1){
                            int last;
                            int native=sprite_terrain_alias(r->name,body,frame,art_base(),scene.era,&r->crop_x,&r->crop_y,&last);
                            if(native>=0)for(int n=frame;n<=last;n++)unit_frame[native][n]=i;
                        }
                    }
                }
                /* Older packages and uncovered corpse poses keep their normal
                   atlas match. A mapped pose is submitted by the mobile pass. */
                if(!sprite_is_building(body) && (!sprite_is_stock_mobile(body) || unit_frame[body][frame]>=0))continue;
                if(sprite_is_building(body)){
                    cache_building_fringe(r);
                    /* Neutral resources can be visible without a building draw command,
                       including their last seen appearance under fog. */
                    if(!is_resource_frame(r->name)){
                        if(!direct_scene.enabled)continue;
                        fog_only=1;
                    }
                }
            }
        }
        /* Mine frames share the rock face. Only the cart and entrance identify occupancy. */
        if (i+1<scene.count && strstr(r->name,"mine.grp:0")){
            Frame *next=&scene.frame[i+1];
            size_t prefix=strlen(r->name)-1;
            if(r->kind==0 && next->kind==0 && !strncmp(r->name,next->name,prefix) &&
               !strcmp(next->name+prefix,"1") && r->w==next->w && r->h==next->h){
                r->alternate_mine=next->pixels;
                next->alternate_mine=r->pixels;
            }
        }
        if(r->kind==1){
            if(scene.tile_count>=500 || r->w!=32 || r->h!=32)continue;
            int n=scene.tile_count++;scene.tile[n]=i;
            for(int p=0;p<TILE_PROBES;p++){
                unsigned b=hash(terrain_key(r->pixels,32,p))&1023;
                scene.tile_next[p][n]=scene.tile_heads[p][b];scene.tile_heads[p][b]=n;
            }
            continue;
        }
        /* Start positions are map editor markers. Combat consumes them when
           spawning players, so their GRP has no battlefield draw. */
        if(direct_scene.enabled && strstr(r->name,"/startloc.grp:"))continue;
        if(!fog_only && !r->anchor_count && !r->kind){
            unsigned freq[256]={0};int solid=0;
            for(unsigned j=0;j<r->w*r->h;j++){
                Byte v=r->pixels[j];
                if(v && (v<208 || v>211)){freq[v]++;solid++;}
            }
            if(solid>=4){
                unsigned chosen=0,least=~0u;
                for(unsigned j=0;j<r->w*r->h;j++){
                    Byte v=r->pixels[j];
                    if(freq[v] && freq[v]<least){chosen=j;least=freq[v];}
                }
                Byte value=r->pixels[chosen];
                for(int flip=0;flip<2 && scene.sparse_count<256;flip++){
                    int id=scene.sparse_count++;
                    Link *l=&scene.sparse[id];l->frame=i;l->y=chosen/r->w;
                    l->x=flip?r->w-1-chosen%r->w:chosen%r->w;l->flipped=flip;
                    l->next=scene.sparse_head[value];scene.sparse_head[value]=id;
                }
            }
        }
        add_edge_anchors(r);
        for(int k=0;k<r->anchor_count;k++)for(int flip=0;flip<=(r->kind==0 && !r->charm);flip++){
            Anchor *a=&r->anchor[k];Byte pattern[4];
            for(int j=0;j<4;j++)pattern[j]=a->key[flip?3-j:j];
            if(!r->kind && !r->charm && a->x+6<r->w){
                Byte spaced[4];
                const Byte *row=r->pixels+a->y*r->w+a->x;
                int usable=1;
                for(int j=0;j<4;j++){
                    spaced[j]=row[2*(flip?3-j:j)];
                    if(!spaced[j] || spaced[j]==239 || owner_index(spaced[j]))usable=0;
                }
                if(usable && (spaced[0]!=spaced[1] || spaced[2]!=spaced[3])){
                    int id=scene.fog_count++;
                    Link *fog=&scene.fog_links[id];
                    fog->key=key_at(spaced);fog->frame=i;fog->y=a->y;fog->flipped=flip;
                    fog->x=flip?r->w-7-a->x:a->x;
                    unsigned bucket=hash(fog->key);
                    fog->next=scene.fog_heads[bucket];scene.fog_heads[bucket]=id;
                }
            }
            if(fog_only)continue;
            int n=scene.link_count++;Link *l=&scene.links[n];
            l->key=key_at(pattern);l->frame=i;l->x=flip?r->w-4-a->x:a->x;
            l->y=a->y;l->flipped=flip;
            int owner=owner_run(pattern,0);
            if(owner>=0 && !r->kind){
                l->next=scene.owner_heads[owner];scene.owner_heads[owner]=n;continue;
            }
            int *heads=r->foreground?scene.foreground_heads:scene.heads;
            unsigned b=hash(l->key);l->next=heads[b];heads[b]=n;
        }
    }
}
static void texture_params(int slot,int filter){
    glActiveTexture(GL_TEXTURE0+6+slot);
    glBindTexture(GL_TEXTURE_2D,scene.textures[slot]);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
#include "dialog_skin.h"
#include "gpu_match.h"
/* The external monitor signals this process only during a capture. */
static struct {
    FILE *log;
    DWORD poll;
    LARGE_INTEGER hz, start, last;
    LONGLONG worst, update_ticks;
    unsigned frames, updates;
} perf;

static void sample_frame(void){
    DWORD now=GetTickCount();
    if(now-perf.poll>=1000){
        perf.poll=now;
        char name[64];
        snprintf(name,sizeof(name),"Local\\War2FrameCapture_%lu",GetCurrentProcessId());
        HANDLE signal=OpenEventA(SYNCHRONIZE,FALSE,name);
        if(signal){
            CloseHandle(signal);
            if(!perf.log && QueryPerformanceFrequency(&perf.hz)){
                perf.log=fopen("WorldHD/frame-timing.csv","a");
                if(perf.log){
                    if(fseek(perf.log,0,SEEK_END)==0 && ftell(perf.log)==0)fprintf(perf.log,"local_time,render_fps,mean_frame_ms,worst_frame_ms,hd_updates,mean_hd_update_ms\n");
                    QueryPerformanceCounter(&perf.start);
                    perf.last=perf.start;perf.frames=perf.updates=0;perf.worst=perf.update_ticks=0;
                    return;
                }
            }
        }else if(perf.log){fclose(perf.log);perf.log=NULL;}
    }
    if(!perf.log)return;
    LARGE_INTEGER t;QueryPerformanceCounter(&t);
    LONGLONG interval=t.QuadPart-perf.last.QuadPart;
    if(interval>perf.worst)perf.worst=interval;
    perf.last=t;perf.frames++;
    double ms=1000.0/perf.hz.QuadPart;
    double elapsed=(t.QuadPart-perf.start.QuadPart)*ms;
    if(elapsed>=1000.0){
        SYSTEMTIME st;GetLocalTime(&st);
        fprintf(perf.log,"%04u-%02u-%02u %02u:%02u:%02u.%03u,%.2f,%.2f,%.2f,%u,%.2f\n",
            st.wYear,st.wMonth,st.wDay,st.wHour,st.wMinute,st.wSecond,st.wMilliseconds,
            1000.0*perf.frames/elapsed,elapsed/perf.frames,perf.worst*ms,perf.updates,
            perf.updates?perf.update_ticks*ms/perf.updates:0.0);
        fflush(perf.log);
        perf.start=t;perf.frames=perf.updates=0;perf.worst=perf.update_ticks=0;
    }
}
static int blast_xy[32][2],blast_count;
static int page_slot(int group,int page);
#include "coastal_effects.h"
static void upload_ship_effects(void){
        if(box_loc>=0){
            glUniform1i(ship_count_loc,ship_count);
            glUniform4fv(box_loc,ship_count,&ship_boxes[0][0]);
            glUniform4fv(atlas_loc,ship_count,&ship_atlas[0][0]);
            glUniform1fv(phase_loc,ship_count,ship_phase);
        }
}
void world_close(void){
    memset(&gameplay,0,sizeof(gameplay));
    free(direct_scene.previous_screen);
    memset(&direct_scene,0,sizeof(direct_scene));
    memset(fleet,0,sizeof(fleet));ship_count=0;
    units.valid=commands_indexed=0;
    gpu_match_close();
    if(perf.log)fclose(perf.log);
    memset(&perf,0,sizeof(perf));
    if(scene.textures[0])glDeleteTextures(10,scene.textures);
    free_records(0);free(scene.dialog_screen);free(scene.fog);free(scene.shroud);free(scene.tile_ids);free(scene.land);free(scene.units);free(scene.charms);free(scene.display_charms);memset(&scene,0,sizeof(scene));
}
void world_init(GLuint program,int width,int height){
    if(!program || glGetUniformLocation(program,"WorldArt")<0)return;
    allocate_blocks=(PFNGLCOMPRESSEDTEXIMAGE2DPROC)xwglGetProcAddress("glCompressedTexImage2D");
    upload_blocks=(PFNGLCOMPRESSEDTEXSUBIMAGE2DPROC)xwglGetProcAddress("glCompressedTexSubImage2D");
    if(!allocate_blocks || !upload_blocks)return;
    FILE *pal=fopen("WorldHD/palettes.bin","rb");
    if(!pal)return;
    int ok=fread(scene.palettes,sizeof(scene.palettes),1,pal)==1;fclose(pal);
    if(!ok || !load_group(0))return;
    scene.w=width;scene.h=height;scene.era=-1;scene.common_count=scene.count;
    box_loc=glGetUniformLocation(program,"ShipBox[0]");
    atlas_loc=glGetUniformLocation(program,"ShipAtlas[0]");
    phase_loc=glGetUniformLocation(program,"ShipPhase[0]");
    ship_count_loc=glGetUniformLocation(program,"ShipCount");
    GLint unit_map_size=glGetUniformLocation(program,"UnitMapSize");
    unit_table_rows=unit_map_size<0?0:(UNIT_DRAW_LIMIT*2+width-1)/width;
    scene.shroud=calloc((size_t)width*height,1);
    scene.fog=calloc((size_t)width*height,1);
    scene.land=calloc((size_t)width*height,4);scene.units=calloc((size_t)width*(height+unit_table_rows),4);
    scene.tile_ids=calloc((size_t)(width/32+1)*(height/32+1),sizeof(int));
    scene.charms=calloc((size_t)width*height,4);
    scene.display_charms=calloc((size_t)width*height,4);
    if(!scene.shroud || !scene.fog || !scene.tile_ids || !scene.land || !scene.units || !scene.charms || !scene.display_charms){world_close();return;}
    for(int i=0;i<SLOT_COUNT;i++)scene.cache[i].group=PAGE_MISSING;
    glGenTextures(10,scene.textures);glUseProgram(program);
    direct_scene.pass=glGetUniformLocation(program,"DirectPass");
    direct_scene.command=glGetUniformLocation(program,"DirectCommand");
    direct_scene.rect=glGetUniformLocation(program,"DirectRect");
    direct_scene.atlas=glGetUniformLocation(program,"DirectAtlas");
    direct_scene.motion=glGetUniformLocation(program,"DirectMotion");
    char option[2]={0};
    direct_scene.enabled=direct_scene.command>=0 && direct_scene.pass>=0 && direct_scene.rect>=0 && direct_scene.atlas>=0 &&
        GetEnvironmentVariableA("WAR2_NATIVE_SPRITE_TEST",option,sizeof(option))==1 && option[0]=='1';
    gameplay.map_uniform=glGetUniformLocation(program,"GameplayMinimap");
    gameplay.view_uniform=glGetUniformLocation(program,"GameplayView");
    gameplay.guide_uniform=glGetUniformLocation(program,"BuildGuide");
    gameplay.blend=(PFNGLBLENDFUNCPROC)(g_oglu_hmodule && !d3d9_scene_active() ? GetProcAddress(g_oglu_hmodule,"glBlendFunc") : xwglGetProcAddress("glBlendFunc"));
    gameplay.disable=(PFNGLDISABLEPROC)(g_oglu_hmodule && !d3d9_scene_active() ? GetProcAddress(g_oglu_hmodule,"glDisable") : xwglGetProcAddress("glDisable"));
    gameplay.enabled=gameplay.blend && gameplay.disable && gameplay.map_uniform>=0 && direct_scene.command>=0 && direct_scene.atlas>=0 && direct_scene.rect>=0 && direct_scene.pass>=0 &&
        gameplay_renderer_requested(direct_scene.enabled);
    GLfloat map_size[]={(float)width,(float)(height+unit_table_rows)};
    glUniform2fv(unit_map_size,1,map_size);
    const char *names[]={"WorldLand","WorldUnits","WorldArt","WorldMasks"};
    for(int i=0;i<4;i++){
        texture_params(i,i<2?GL_NEAREST:GL_LINEAR);
        glUniform1i(glGetUniformLocation(program,names[i]),6+i);
        if(i<2)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height+(i?unit_table_rows:0),0,GL_RGBA,GL_UNSIGNED_BYTE,i?scene.units:scene.land);
        else allocate_blocks(GL_TEXTURE_2D,0,i==2?DXT5:DXT1,ATLAS_SIZE,ATLAS_SIZE,0,
                             i==2?ATLAS_SIZE*ATLAS_SIZE:ATLAS_SIZE*ATLAS_SIZE/2,NULL);
    }
    texture_params(6,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,scene.charms);
    glUniform1i(glGetUniformLocation(program,"WorldCharms"),12);
    FILE *panel=fopen("WorldHD/orc-sidebar.idx","rb");
    if(panel){
        Byte *data=NULL;unsigned w=0,h=0;
        if(fread(scene.orc_panel,sizeof(scene.orc_panel),1,panel)==1 &&
           !lodepng_decode32_file(&data,&w,&h,"WorldHD/orc-sidebar.png") && w==855 && h==2160){
            texture_params(4,GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
            glUniform1i(glGetUniformLocation(program,"OrcSidebar"),10);
            scene.orc_ready=1;
        }
        free(data);fclose(panel);
    }
    FILE *strip=fopen("WorldHD/hud-top.idx","rb");
    if(strip){
        scene.strip_ready=fread(scene.resource_strip,sizeof(scene.resource_strip),1,strip)==1;
        fclose(strip);
    }
    hud_glyph_count=read_hud_glyphs();
    if(hud_glyph_count){
        Byte *data=NULL;unsigned w=0,h=0;
        if(lodepng_decode_file(&data,&w,&h,"WorldHD/hud-font.png",LCT_RGBA,8) || w!=1536 || h!=1536)
            hud_glyph_count=0;
        else{
            texture_params(5,GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
            glUniform1i(glGetUniformLocation(program,"HudFont"),11);
        }
        free(data);
    }
    Byte *water=NULL;
    unsigned water_w=0,water_h=0;
    if(!lodepng_decode32_file(&water,&water_w,&water_h,"WorldHD/waterMasks.png")){
        texture_params(7,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,water_w,water_h,0,GL_RGBA,GL_UNSIGNED_BYTE,water);
        glUniform1i(glGetUniformLocation(program,"WakePattern"),13);
    }
    free(water);
    init_dialog_skin(program);
    scene.dialog_uniform=glGetUniformLocation(program,"NativeDialog");
    scene.gray_uniform=glGetUniformLocation(program,"PausedGrayscale");
    scene.water_tileset_uniform=glGetUniformLocation(program,"WaterTileset");
    scene.time_uniform=glGetUniformLocation(program,"WorldTime");
    scene.ready=glGetError()==GL_NO_ERROR;
    glUniform1i(glGetUniformLocation(program,"WorldReady"),scene.ready);
    glActiveTexture(GL_TEXTURE0);
    if(scene.ready)gpu_match_init();
    log_event(scene.ready?"World textures ready":"World texture allocation failed");
}
static int detect_era(const int *palette){
    int best=-1,low=1000000;
    int grayscale=1;
    for(int i=32;i<200;i++){
        unsigned rgb=palette[i];
        if((rgb&255)!=((rgb>>8)&255) || (rgb&255)!=((rgb>>16)&255)){grayscale=0;break;}
    }
    for(int e=0;e<4;e++){
        int error=0;
        for(int i=32;i<200;i++){
            const Byte *p=scene.palettes[e]+3*i;
            int gray=(30*p[0]+59*p[1]+11*p[2])*4/100;
            for(int c=0;c<3;c++)error+=abs(((palette[i]>>(8*c))&255)-(grayscale?gray:4*p[c]));
        }
        if(error<low){best=e;low=error;}
    }
    /* Only a recognized paused terrain palette should desaturate HD art.
       Movies and menus obtain their colors directly from the native palette. */
    scene.grayscale=grayscale && low<7000;
    return low<7000?best:-1;
}
static int upload_page(int group,int page,int slot){
    char path[112];
    for(int i=0;i<2;i++){
        snprintf(path,sizeof(path),"WorldHD/%s/%d%s.dds",folders[group],page,i?"m":"");
        FILE *f=fopen(path,"rb");if(!f)return 0;
        int bytes=PAGE_SIZE*PAGE_SIZE/(i?2:1);
        Byte *data=malloc(bytes);
        int ok=data && fseek(f,128,SEEK_SET)==0 && fread(data,1,bytes,f)==(size_t)bytes;
        fclose(f);
        if(ok){
            glActiveTexture(GL_TEXTURE0+8+i);glBindTexture(GL_TEXTURE_2D,scene.textures[2+i]);
            upload_blocks(GL_TEXTURE_2D,0,(slot%8)*PAGE_SIZE,(slot/8)*PAGE_SIZE,PAGE_SIZE,PAGE_SIZE,
                          i?DXT1:DXT5,bytes,data);
        }
        free(data);if(!ok)return 0;
    }
    return 1;
}
static int page_slot(int group,int page){
    int victim=-1;
    for(int i=0;i<SLOT_COUNT;i++){
        Slot *s=&scene.cache[i];
        if(s->group==group && s->page==page){s->last_used=scene.generation;return i;}
        if(s->last_used!=scene.generation && (victim<0 || s->group<0 || s->last_used<scene.cache[victim].last_used))victim=i;
    }
    if(victim<0 || !upload_page(group,page,victim))return -1;
    scene.cache[victim]=(Slot){group,page,scene.generation};return victim;
}
static uint32_t location(Placement p,int slot,int x,int y,int flags){
    return (p.x+x)|((unsigned)(p.y+y)<<8)|((unsigned)(slot+1)<<16)|((uint32_t)flags<<24);
}
static int identify_tile(const Byte *screen,int pitch,int x,int y){
    Byte votes[500]={0};int best=-1,high=0,tied=0;
    for(int p=0;p<TILE_PROBES;p++){
        uint32_t key=terrain_key(screen+y*pitch+x,pitch,p);
        if(!key)continue;
        for(int n=scene.tile_heads[p][hash(key)&1023];n>=0;n=scene.tile_next[p][n]){
            if(terrain_key(scene.frame[scene.tile[n]].pixels,32,p)!=key)continue;
            if(++votes[n]>high){high=votes[n];best=n;tied=0;}
            else if(votes[n]==high)tied=1;
        }
    }
    if(best<0)return -1;
    /* Similar terrain variants can share every probe left uncovered by a unit. */
    if(tied){
        int most=-1,ambiguous=0;
        for(int n=0;n<scene.tile_count;n++){
            if(votes[n]!=high)continue;
            const Byte *pixels=scene.frame[scene.tile[n]].pixels;
            int agreed=0;
            for(int yy=0;yy<32;yy++){
                const Byte *row=screen+(y+yy)*pitch+x;
                for(int xx=0;xx<32;xx++){
                    agreed+=row[xx]!=0 && row[xx]==pixels[32*yy+xx];
                }
            }
            if(agreed>most){most=agreed;best=n;ambiguous=0;}
            else if(agreed==most)ambiguous=1;
        }
        /* With identical visible runs there is no evidence for either decoration. */
        if(ambiguous && high<TILE_PROBES)return -1;
    }
    if(high<3){
        Frame *r=&scene.frame[scene.tile[best]];
        int agreed=0;
        for(int yy=0;yy<32;yy+=2)for(int xx=0;xx<32;xx+=2)
            agreed+=screen[(y+yy)*pitch+x+xx]==r->pixels[32*yy+xx];
        if(agreed<36)return -1;
    }
    return best;
}
static int tile_at(const Byte *screen,int pitch,int x,int y,int known){
    const Byte *first=screen+y*pitch+x;
    int tint=first[1];
    if(tint==10 || tint==150){
        int checker=1;
        for(int yy=0;yy<32 && checker;yy++)
            for(int xx=1-(yy&1);xx<32;xx+=2)
                if(first[yy*pitch+xx]!=tint){checker=0;break;}
        if(checker)for(int yy=0;yy<32;yy++)for(int xx=1-(yy&1);xx<32;xx+=2)
            scene.units[(y+yy)*scene.w+x+xx]=(249u<<16)|tint;
    }
    int best=known>=0?known:identify_tile(screen,pitch,x,y);
    if(best<0)return 0;
    Frame *r=&scene.frame[scene.tile[best]];
    Placement pos=r->placements[0];int slot=page_slot(r->group,pos.page);
    if(slot<0)return 0;
    int residual=0;
    for(int yy=0;yy<32;yy++)for(int xx=0;xx<32;xx++){
        int seen=screen[(y+yy)*pitch+x+xx],hidden=!seen || seen!=r->pixels[32*yy+xx];
        residual|=seen && hidden;
        scene.land[(y+yy)*scene.w+x+xx]=location(pos,slot,xx,yy,hidden?128:0);
    }
    if(direct_scene.active)direct_scene.residual[((y-16)/32)*units.terrain.cols+(x-176)/32]=residual;
    return best+1;
}

/* Under opaque stock art the ground is unknowable. Use visible pixels to pick
   a nearby observed tile. Its unverified pixels are only a sprite backdrop. */
static int map_ground(const Byte *screen,int pitch){
    int cols=(scene.w-192)/32,rows=(scene.h-32)/32;
    int mapped=0;
    if(direct_scene.active)memset(direct_scene.residual,1,(size_t)cols*rows);
    for(int ty=0;ty<rows;ty++)for(int tx=0;tx<cols;tx++){
        int known=-1;
        if(direct_scene.active){
            /* The first sixteen VX4 records are fog masks and have no landscape art. */
            int index=art_tile(units.terrain.ids[ty*cols+tx]);
            if(index>=0 && index<scene.tile_count)known=index;
        }
        int id=tile_at(screen,pitch,176+32*tx,16+32*ty,known);
        scene.tile_ids[ty*cols+tx]=id;
        mapped+=id!=0;
    }
    for(int ty=0;ty<rows;ty++)for(int tx=0;tx<cols;tx++){
        if(scene.tile_ids[ty*cols+tx])continue;
        int x=176+32*tx,y=16+32*ty,best=0,high=-1;
        int score[500]={0};
        for(int j=max(0,ty-4);j<=min(rows-1,ty+4);j++)
            for(int i=max(0,tx-4);i<=min(cols-1,tx+4);i++){
                int id=scene.tile_ids[j*cols+i];
                if(!id)continue;
                if(!score[id-1]){
                    const Byte *native=scene.frame[scene.tile[id-1]].pixels;
                    int agreed=0;
                    for(int yy=0;yy<32;yy+=3)for(int xx=yy%5;xx<32;xx+=3){
                        Byte seen=screen[(y+yy)*pitch+x+xx];
                        agreed+=seen && seen==native[32*yy+xx];
                    }
                    score[id-1]=(1+agreed)*64;
                }
                int rank=score[id-1]-(j-ty)*(j-ty)-(i-tx)*(i-tx);
                if(rank>high){high=rank;best=id;}
            }
        if(!best)continue;
        Frame *r=&scene.frame[scene.tile[best-1]];
        Placement pos=r->placements[0];
        int slot=page_slot(r->group,pos.page);
        if(slot<0)continue;
        for(int yy=0;yy<32;yy++)for(int xx=0;xx<32;xx++){
            Byte seen=screen[(y+yy)*pitch+x+xx];
            int visible=seen && seen==r->pixels[yy*32+xx];
            scene.land[(y+yy)*scene.w+x+xx]=location(pos,slot,xx,yy,visible?64:192);
        }
    }
    return mapped;
}
static int edge_covers(const TerrainView *view,unsigned mask,unsigned pixel){
    return mask==16 || (mask && (view->edges[mask][pixel/8]&(1u<<(pixel%8))));
}

static void map_native_fog(const TerrainView *view){
    for(unsigned row=0;row<view->rows;row++)for(unsigned col=0;col<view->cols;col++){
        unsigned tile=row*view->cols+col;
        unsigned dim=view->dim[tile],dark=view->dark[tile];
        int offset=(16+32*row)*scene.w+176+32*col;
        for(unsigned y=0;y<32;y++,offset+=scene.w){
            if(!dim || (dark==16 && dim==16)){
                memset(scene.fog+offset,0,32);
                memset(scene.shroud+offset,dim && dark==16,32);
                continue;
            }
            for(unsigned x=0;x<32;x++){
                unsigned pixel=y*32+x;
                int hidden=edge_covers(view,dark,pixel);
                scene.shroud[offset+x]=hidden;
                scene.fog[offset+x]=!hidden && edge_covers(view,dim,pixel)?2-((x^y)&1):0;
            }
        }
    }
}

static void map_fog(const Byte *screen,int pitch){
    memset(scene.fog,0,(size_t)scene.w*scene.h);
    /* Combat stipples the visible terrain at the fog boundary with black ink.
       Both texels of each pair inherit the shaded visible sample. Require
       alternating rows so solid shroud and isolated outlines retain their shape. */
    for(int y=16;y+1<scene.h-16;y+=2)for(int x=176;x+1<scene.w-16;x+=2){
        const Byte *a=screen+y*pitch+x,*b=a+pitch;
        int even=(a[0]==0 || a[0]==239) && (b[1]==0 || b[1]==239);
        int odd=(a[1]==0 || a[1]==239) && (b[0]==0 || b[0]==239);
        if(even==odd)continue;
        Byte top=a[even],bottom=b[odd];
        int idx=y*scene.w+x;
        /* Confirm the same stipple parity in an adjacent block. This also
           recognizes fog on a tile with too little visible art to identify. */
        int continued=0;
        for(int dx=-2;dx<=2;dx+=4){
            if(x+dx<176 || x+dx+1>=scene.w-16)continue;
            Byte u=a[dx+odd],v=b[dx+even];
            continued|=(u==0 || u==239) && (v==0 || v==239);
        }
        if(!continued)continue;
        if(top==250 || bottom==250)continue;
        for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
            scene.fog[idx+dy*scene.w+dx]=((dx^dy)==!even)?2:1;
    }
}
/* On a partly explored mine, black shroud hides the sprite samples entirely.
   Ignore enclosed black pixels for recognition only. Drawing still requires
   the original visible pixel or a confirmed stipple sample. */
static int mine_shroud(const Byte *p,int pitch){
    return (*p==0 || *p==239) &&
        (p[-1]==0 || p[-1]==239) && (p[1]==0 || p[1]==239) &&
        (p[-pitch]==0 || p[-pitch]==239) && (p[pitch]==0 || p[pitch]==239);
}
static int mine_state_visible(const Frame *r,const Byte *screen,int pitch,int left,int top,
                              int x0,int x1,int y0,int y1,int flipped){
    int votes=0,obscured=0;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        int offset=y*r->w+(flipped?r->w-1-x:x);
        Byte current=r->pixels[offset],other=r->alternate_mine[offset];
        if(current==other)continue;
        Byte seen=screen[(top+y)*pitch+left+x];
        if(scene.fog[(top+y)*scene.w+left+x]==2 || mine_shroud(screen+(top+y)*pitch+left+x,pitch)){
            obscured=1;continue;
        }
        votes+=(current && seen==current)-(other && seen==other);
    }
    if(votes==0 && strstr(r->name,"mine.grp:0")){
        if(obscured)return 1;
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++)
            if(scene.fog[(top+y)*scene.w+left+x])return 1;
    }
    return votes>0;
}
static int match_on_cpu(const Link *link,const Byte *screen,int pitch,int left,int top,int behind){
    Frame *r=&scene.frame[link->frame];
    uint32_t covered=behind?0xa0000000u:0x80000000u;
    int portrait=r->kind==2;
    int x0=max(0,(portrait?0:176)-left),x1=min((int)r->w,(portrait?176:scene.w-16)-left);
    int y0=max(0,(portrait?160:16)-top),y1=min((int)r->h,(portrait?scene.h:scene.h-16)-top);
    int total=0,match=0,votes[8]={0};
    /* A few well distributed samples reject common patterns before the full scan. */
    int tested=0,failed=0;
    for(int y=y0;y<y1;y+=max(1,(y1-y0)/6))for(int x=x0;x<x1;x+=max(1,(x1-x0)/6)){
        Byte want=r->pixels[y*r->w+(link->flipped?r->w-1-x:x)];
        int idx=(top+y)*scene.w+left+x;
        if((scene.units[idx]&covered) || (scene.display_charms[idx]&0x20000000u) || scene.charms[idx])continue;
        if(!portrait && scene.fog[(top+y)*scene.w+left+x]==2)continue;
        if(r->alternate_mine && mine_shroud(screen+(top+y)*pitch+left+x,pitch))continue;
        if(want && !owner_index(want)){tested++;failed+=want!=screen[(top+y)*pitch+left+x];}
    }
    if(tested>=6 && failed*2>tested)return -1;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        Byte want=r->pixels[y*r->w+(link->flipped?r->w-1-x:x)];
        int idx=(top+y)*scene.w+left+x;
        if(!want || (scene.units[idx]&covered) || (scene.display_charms[idx]&0x20000000u) || scene.charms[idx])continue;
        int seen=screen[(top+y)*pitch+left+x];
        if(!portrait && scene.fog[(top+y)*scene.w+left+x]==2)continue;
        if(r->alternate_mine && mine_shroud(screen+(top+y)*pitch+left+x,pitch))continue;
        if(owner_index(want)){
            int delta=seen-want;if(delta>=0 && delta<32 && !(delta&3))votes[delta/4]++;
        }else{total++;match+=seen==want;}
    }
    if(behind && (match<12 || match*5<total*4))return -1;
    if(match<4 || match*3<total*2)return -1;
    if(r->alternate_mine && match<32)return -1;
    if(r->alternate_mine && !mine_state_visible(r,screen,pitch,left,top,x0,x1,y0,y1,link->flipped))return -1;
    int team=0;for(int i=1;i<8;i++)if(votes[i]>votes[team])team=i;
    return team;
}
static int paint_frame(const Link *link,const Byte *screen,int pitch,int left,int top,int behind,int team,int direct){
    Frame *r=&scene.frame[link->frame];
    uint32_t covered=behind?0xa0000000u:0x80000000u;
    int portrait=r->kind==2;
    int x0=max(0,(portrait?0:176)-left),x1=min((int)r->w,(portrait?176:scene.w-16)-left);
    int y0=max(0,(portrait?160:16)-top),y1=min((int)r->h,(portrait?scene.h:scene.h-16)-top);
    if(x0>=x1 || y0>=y1)return 0;
    if(r->click_marker){
        /* Combat already composited the original GRP over the visible map.
           Protect its ink and native black background from terrain substitution. */
        for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
            Byte ink=r->pixels[y*r->w+(link->flipped?r->w-1-x:x)];
            Byte seen=screen[(top+y)*pitch+left+x];
            if((ink && ink==seen) || (!ink && (seen==0 || seen==239))){
                int idx=(top+y)*scene.w+left+x;
                scene.land[idx]=0;
                scene.units[idx]=0x80f70000u|seen;
                match_cover(left+x,top+y);
            }
        }
        return 1;
    }
    if(r->poses>1)scene.animated_poses=1;
    Placement p=r->placements[scene.pose_tick%r->poses];
    int slot=page_slot(r->group,p.page);if(slot<0)return 0;
    if(box_loc>=0 && blast_count<32 && (strstr(r->name,"/boom.grp:") || strstr(r->name,"/bldgdth.grp:"))){
        blast_xy[blast_count][0]=left+r->w/2;
        blast_xy[blast_count++][1]=top+r->h/2;
    }
    uint32_t owner=0;
    int base_flags=team+(link->flipped?8:0)+(r->whirlwind?16:0)+((r->roof_overlay || r->surface_ship)?64:0);
    if(direct && unit_table_rows){
        int command=direct-1;
        GpuUnit *table=(GpuUnit *)(scene.units+(size_t)scene.w*scene.h);
        table[command]=(GpuUnit){left,top,p.x,p.y,slot+1,r->w-1};
        owner=command|(246u<<16);
    }
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        int sx=link->flipped?r->w-1-x:x;
        Byte want=r->pixels[y*r->w+sx];
        if(!want && r->building_fringe){
            unsigned offset=y*r->w+sx;
            if(!(r->coverage[offset/8]&(1u<<(offset%8))))continue;
        }
        int idx=(top+y)*scene.w+left+x;
        /* Native flames hide roof samples. Keep the validated roof in the base
           layer and composite the fire above it with the atlas alpha. */
        int under_fire=(scene.display_charms[idx]&0x20000000u)!=0;
        if((scene.units[idx]&covered) || (r->roof_overlay && (under_fire || scene.charms[idx])))continue;
        if(direct && scene.fog[idx]==2){
            /* Validate the visible half of this native fog pair before
               shading both halves of the same submitted sprite. */
            int neighbor=((left+x)^1)-left;
            if(neighbor<x0 || neighbor>=x1)continue;
            int nx=link->flipped?(int)r->w-1-neighbor:neighbor;
            Byte ink=r->pixels[y*r->w+nx];
            if(!ink || screen[(top+y)*pitch+left+neighbor]!=ink+4*team*owner_index(ink))continue;
        }
        if(want){
            int expected=want+(owner_index(want)?4*team:0);
            if(!under_fire && !scene.charms[idx] && (portrait || scene.fog[idx]!=2) && screen[(top+y)*pitch+left+x]!=expected)continue;
        }else{
            if(portrait || scene.units[idx])continue;
            if(!under_fire && (!scene.land[idx] || scene.land[idx]>>31) &&
               !(r->roof_overlay && screen[(top+y)*pitch+left+x] && scene.fog[idx]!=2) &&
               !(r->whirlwind && scene.fog[idx]==2 && scene.land[idx]))continue;
            /* Only extend into the antialias fringe, leaving open ground to other objects. */
            int offset=y*r->w+sx;
            int fringe=r->coverage && (r->coverage[offset/8]&(1<<(offset%8)));
            for(int dy=-1;dy<=1 && !fringe;dy++)for(int dx=-1;dx<=1;dx++){
                int nx=sx+dx,ny=y+dy;
                if(nx>=0 && ny>=0 && nx<(int)r->w && ny<(int)r->h && r->pixels[ny*r->w+nx]){fringe=1;break;}
            }
            if(!fringe && !r->submerged)continue;
        }
        uint32_t *layer=r->roof_overlay?scene.display_charms:(r->charm?scene.charms:scene.units);
        unsigned flags=base_flags+((direct || r->foreground) && want?128:0)+(want && !portrait?32:0);
        layer[idx]=owner?(owner|(flags<<24)):location(p,slot,sx,y,flags);
        /* Combat has already positioned this effect, including stacked spells. */
        if(r->charm)scene.display_charms[idx]=layer[idx];
        if(r->charm || (r->roof_overlay?(layer[idx]&0x20000000u):(layer[idx]&0x80000000u)))
            match_cover(left+x,top+y);
    }
    return 1;
}
static int draw_frame(const Link *link,const Byte *screen,int pitch,int left,int top,int behind){
    Frame *r=&scene.frame[link->frame];
    int portrait=r->kind==2;
    int x0=max(0,(portrait?0:176)-left),x1=min((int)r->w,(portrait?176:scene.w-16)-left);
    int y0=max(0,(portrait?160:16)-top),y1=min((int)r->h,(portrait?scene.h:scene.h-16)-top);
    int team=-1;
    int job=matcher.collecting && !behind && !r->alternate_mine?match_index(link,left,top):-1;
    if(matcher.available && job>=0 && job<matcher.dispatched && x0<x1 && y0<y1 &&
       !match_region(left+x0,top+y0,left+x1,top+y1))team=matcher.results[job];
    else team=match_on_cpu(link,screen,pitch,left,top,behind);
    return team>=0 && paint_frame(link,screen,pitch,left,top,behind,team,0);
}

static int draw_unit_commands(const Byte *screen,int pitch){
    int drawn=0;
    /* Consume native draws front to back so the top sprite claims overlapping ink. */
    for(int i=units.count-1;i>=0;i--){
        const UnitDraw *d=&units.draws[i];
        int id=unit_frame[d->body][d->frame];
        if(id<0)continue;
        Frame *r=&scene.frame[id];
        int left=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x);
        Link placement={.frame=id,.flipped=d->flipped};
        drawn+=paint_frame(&placement,screen,pitch,left,d->y-r->crop_y,0,d->team,i+1);
    }
    return drawn;
}
/* A visible anchor needs source ink. The last six columns can begin a
   spaced anchor that crosses into the next tile. */
static int terrain_anchor_skip(int x,int y){
    if(!direct_scene.active || x<176)return 0;
    unsigned col=(unsigned)(x-176)/32,row=(unsigned)(y-16)/32;
    if(col>=units.terrain.cols || row>=units.terrain.rows)return 0;
    if(direct_scene.residual[row*units.terrain.cols+col])return 0;
    int offset=(x-176)%32;
    return offset<26?26-offset:0;
}
/* The shader ignores the high flag bit. It marks verified foreground pixels
   so an obscured unit is compared only against the part Combat actually drew. */
static void draw_foreground(const Byte *screen,int pitch){
    for(int y=16;y<scene.h-16;y++)for(int x=176;x<scene.w-19;x++){
        int skip=terrain_anchor_skip(x,y);
        if(skip){x+=skip-1;continue;}
        int idx=y*scene.w+x;
        if(!screen[y*pitch+x] || scene.units[idx] || scene.charms[idx] || (scene.display_charms[idx]&0x20000000u))continue;
        uint32_t key=key_at(screen+y*pitch+x);
        for(int n=scene.foreground_heads[hash(key)];n>=0;n=scene.links[n].next){
            Link *l=&scene.links[n];
            if(l->key==key && draw_frame(l,screen,pitch,x-l->x,y-l->y,0))break;
        }
    }
}
/* A unit in front can hide most of another unit, including its first
   anchor. Peel confirmed opaque footprints off the comparison until no
   additional sprite can be identified from the pixels still visible. */
static void resolve_overlaps(const Byte *screen,int pitch){
    int found;
    do{
        found=0;
        for(int y=16;y<scene.h-16;y++)for(int x=176;x<scene.w-19;x++){
            int skip=terrain_anchor_skip(x,y);
            if(skip){x+=skip-1;continue;}
            int idx=y*scene.w+x;
            if(scene.units[idx] || scene.charms[idx] || (scene.display_charms[idx]&0x20000000u) || !screen[y*pitch+x])continue;
            if(scene.land[idx] && !(scene.land[idx]>>31))continue;
            const Byte *run=screen+y*pitch+x;
            int owner=owner_run(run,1);
            if(owner>=0){
                for(int n=scene.owner_heads[owner];n>=0;n=scene.links[n].next){
                    Link *l=&scene.links[n];
                    if(draw_frame(l,screen,pitch,x-l->x,y-l->y,1) && scene.units[idx]){
                        found++;break;
                    }
                }
                if(scene.units[idx])continue;
            }
            uint32_t key=key_at(run);
            for(int n=scene.heads[hash(key)];n>=0;n=scene.links[n].next){
                Link *l=&scene.links[n];
                Frame *r=&scene.frame[l->frame];
                if(l->key!=key || r->kind || r->charm)continue;
                if(draw_frame(l,screen,pitch,x-l->x,y-l->y,1) && scene.units[idx]){
                    found++;
                    break;
                }
            }
        }
    }while(found);
}
/* A click marker or placement tint can add colored pixels to an otherwise
   black tile. Such pixels do not establish visibility of the map underneath. */
static void preserve_shroud(const Byte *screen,int pitch){
    for(int top=16;top+32<=scene.h-16;top+=32)for(int left=176;left+32<=scene.w-16;left+=32){
        int black=0,overlay=0;
        for(int dy=0;dy<32;dy++){
            const Byte *row=screen+(top+dy)*pitch+left;
            for(int dx=0;dx<32;dx++){
                Byte v=row[dx];
                black+=v==0 || v==239;
                overlay+=v==10 || v==150 || v==250;
            }
        }
        if(black<512)continue;
        int unknown=black+overlay>=1024-32;
        for(int dy=0;dy<32;dy++)for(int dx=0;dx<32;dx++){
            int idx=(top+dy)*scene.w+left+dx;
            Byte v=screen[(top+dy)*pitch+left+dx];
            if(!unknown && (v || scene.fog[idx]))continue;
            scene.land[idx]=0;
            scene.display_charms[idx]=0;
            scene.units[idx]=(249u<<16)|v;
        }
    }
}
#include "native_panel.h"
static void find_dialog(const Byte *screen,int pitch){
    int w=0,h=0;
    int id=native_panel_id(screen,pitch,scene.w,scene.h,&w,&h,&scene.dialog_y);
    scene.dialog_w=w;scene.dialog_h=h;
    if(id>=0){
        scene.dialog_id=id;scene.dialog_x=(scene.w+160-w)/2;
    }
}
/* Keep the HD terrain and sprite textures live while Combat owns the dialog. */
int world_update_multiplayer_dialog(const Byte *screen,int pitch){
    if(!gameplay.enabled || !scene.ready || !units.valid || !units.hud.multiplayer ||
       !units.terrain.cols || !units.terrain.rows || !sprite_match_modal())return 0;
    find_dialog(screen,pitch);
    if(!scene.dialog_w)return 0;
    direct_scene.active=0;
    update_dialog_skin(screen,pitch);
    return 1;
}
/* Combat can present an identical battlefield several times between simulation
   ticks. A changed command, tile, HUD pixel or animated pose invalidates reuse. */
static int reuse_direct_scene(const Byte *screen,int pitch,int era,DWORD tick){
    if(!direct_scene.active){
        direct_scene.previous.valid=0;
        return 0;
    }
    if(!direct_scene.previous_screen){
        direct_scene.previous_screen=malloc((size_t)scene.w*scene.h);
        if(!direct_scene.previous_screen)return 0;
    }
    UnitBatch *previous=&direct_scene.previous;
    size_t command_bytes=units.count*sizeof(UnitDraw);
    size_t tile_bytes=units.terrain.cols*units.terrain.rows*sizeof(*units.terrain.ids);
    int same=previous->valid && direct_scene.previous_era==era &&
        (!scene.animated_poses || tick==scene.pose_tick) &&
        previous->count==units.count && !memcmp(previous->draws,units.draws,command_bytes) &&
        !memcmp(previous->terrain.ids,units.terrain.ids,tile_bytes) &&
        previous->terrain.visibility_valid==units.terrain.visibility_valid &&
        (!units.terrain.visibility_valid ||
         (!memcmp(previous->terrain.dim,units.terrain.dim,tile_bytes/2) &&
          !memcmp(previous->terrain.dark,units.terrain.dark,tile_bytes/2) &&
          !memcmp(previous->terrain.edges,units.terrain.edges,sizeof(units.terrain.edges))));
    for(int y=0;y<scene.h;y++){
        Byte *old=direct_scene.previous_screen+(size_t)y*scene.w;
        const Byte *row=screen+(size_t)y*pitch;
        if(!previous->valid || memcmp(old,row,scene.w)){
            memcpy(old,row,scene.w);
            same=0;
        }
    }
    if(!same){
        previous->valid=1;
        previous->count=units.count;
        memcpy(previous->draws,units.draws,command_bytes);
        memcpy(previous->terrain.ids,units.terrain.ids,tile_bytes);
        previous->terrain.visibility_valid=units.terrain.visibility_valid;
        if(units.terrain.visibility_valid){
            memcpy(previous->terrain.dim,units.terrain.dim,tile_bytes/2);
            memcpy(previous->terrain.dark,units.terrain.dark,tile_bytes/2);
            memcpy(previous->terrain.edges,units.terrain.edges,sizeof(units.terrain.edges));
        }
        direct_scene.previous_era=era;
    }
    return same;
}
void world_update(const Byte *screen,int pitch,const int *palette){
    if(!scene.ready || !palette || pitch<scene.w)return;
    LARGE_INTEGER begin;
    if(perf.log)QueryPerformanceCounter(&begin);
    int era=detect_era(palette);
    if(era>=0 && catalog_changed(era)){
        /* Only a look change within this map invalidates a paused image. */
        gameplay.terrain_changed=era==scene.era;
        gameplay.catalog_ready=0;
        direct_scene.previous.valid=0;
        matcher.era=-1;
        scene.dialog_cached=0;
        free_records(scene.common_count);
        if(!load_group(era+1)){scene.era=-1;return;}
        scene.era=era;index_records();scene.reported=0;log_event(folders[era+1]);
    }
    if(era>=0 && commands_indexed!=units.valid){
        index_records();
        matcher.era=-1;
        scene.dialog_cached=0;
    }
    int previous_w=scene.dialog_w,previous_h=scene.dialog_h;
    if(era>=0 && scene.dialog_uniform>=0)find_dialog(screen,pitch);
    else scene.dialog_w=scene.dialog_h=0;
    direct_scene.active=direct_scene.enabled && era>=0 && units.valid && !scene.dialog_w &&
        units.terrain.cols==(unsigned)(scene.w-192)/32 && units.terrain.rows==(unsigned)(scene.h-32)/32;
    update_dialog_skin(screen,pitch);
    DWORD tick=GetTickCount()/140;
    if(reuse_direct_scene(screen,pitch,era,tick))goto timing;
    if(scene.dialog_w){
        if(!scene.dialog_screen)scene.dialog_screen=malloc((size_t)scene.w*scene.h);
        if(scene.dialog_screen){
            /* The native texture supplies every dialog pixel on every present.
               Reuse HD layers only while the visible background and pose agree. */
            int same=scene.dialog_cached && previous_w==scene.dialog_w && previous_h==scene.dialog_h &&
                (!scene.animated_poses || tick==scene.pose_tick);
            for(int y=0;y<scene.h;y++){
                Byte *row=scene.dialog_screen+y*scene.w;
                const Byte *src=screen+y*pitch;
                if(y>=scene.dialog_y && y<scene.dialog_y+scene.dialog_h){
                    int right=scene.dialog_x+scene.dialog_w;
                    if(same && !memcmp(row,src,scene.dialog_x) &&
                       !memcmp(row+right,src+right,scene.w-right))continue;
                    memcpy(row,src,scene.dialog_x);
                    memset(row+scene.dialog_x,0,scene.dialog_w);
                    memcpy(row+right,src+right,scene.w-right);
                }else{
                    if(same && !memcmp(row,src,scene.w))continue;
                    memcpy(row,src,scene.w);
                }
                same=0;
            }
            if(same)goto timing;
            screen=scene.dialog_screen;pitch=scene.w;
        }else scene.dialog_w=scene.dialog_h=0;
    }
    scene.dialog_cached=scene.dialog_w!=0;
    scene.pose_tick=tick;scene.animated_poses=0;
    blast_count=0;
    scene.generation++;
    size_t bytes=(size_t)scene.w*scene.h*4;
    memset(scene.display_charms,0,bytes);
    memset(scene.charms,0,bytes);memset(scene.land,0,bytes);memset(scene.units,0,bytes);
    int tiles=0,sprites=0,portraits=0;
    if(era>=0){
        if(direct_scene.active && units.terrain.visibility_valid)map_native_fog(&units.terrain);
        else map_fog(screen,pitch);
        tiles=map_ground(screen,pitch);
        if(match_begin())match_dispatch(screen,pitch);
        draw_foreground(screen,pitch);
        if(commands_indexed)sprites+=draw_unit_commands(screen,pitch);
        for(int y=16;y<scene.h-16;y++){
            const Byte *row=screen+y*pitch;
            for(int x=y>=160?0:176;x<scene.w-19;x++){
                int skip=terrain_anchor_skip(x,y);
                if(skip){x+=skip-1;continue;}
                if(!row[x])continue;
                if(scene.units[y*scene.w+x] || (scene.display_charms[y*scene.w+x]&0x20000000u))continue;
                if(x>=176 && (!scene.land[y*scene.w+x] || scene.land[y*scene.w+x]>>31)){
                    for(int a=scene.sparse_head[row[x]];a>=0;a=scene.sparse[a].next){
                        Link *l=&scene.sparse[a];
                        if(draw_frame(l,screen,pitch,x-l->x,y-l->y,0)){sprites++;break;}
                    }
                }
                int idx=y*scene.w+x;
                if(scene.fog[idx]==1 && x+6<scene.w-16 && scene.fog[idx+6]==1 &&
                   (!scene.land[idx] || scene.land[idx]>>31)){
                    Byte spaced[]={row[x],row[x+2],row[x+4],row[x+6]};
                    uint32_t fog_key=key_at(spaced);
                    for(int n=scene.fog_heads[hash(fog_key)];n>=0;n=scene.fog_links[n].next){
                        Link *l=&scene.fog_links[n];
                        if(l->key==fog_key && draw_frame(l,screen,pitch,x-l->x,y-l->y,0)){
                            sprites++;break;
                        }
                    }
                    if(scene.units[idx])continue;
                }
                uint32_t key=key_at(row+x);
                for(int n=scene.heads[hash(key)];n>=0;n=scene.links[n].next){
                    Link *l=&scene.links[n];Frame *r=&scene.frame[l->frame];
                    if(l->key!=key || ((x<176)!=(r->kind==2)))continue;
                    if(draw_frame(l,screen,pitch,x-l->x,y-l->y,0)){
                        if(r->kind==2)portraits++;else sprites++;break;
                    }
                }
            }
        }
        resolve_overlaps(screen,pitch);
    }
    int orc=0;
    if(scene.orc_ready && era>=0 && scene.h>=480 && scene.w>=640){
        int matched=0;
        for(int y=28;y<150;y+=4)matched+=screen[y*pitch+8]==scene.orc_panel[y][8];
        orc=matched>=26;
        if(orc)for(int y=24;y<463;y++)for(int x=1;x<175;x++){
            if((x>=22 && x<=153 && y<155) || scene.units[y*scene.w+x])continue;
            int same=1;
            for(int dy=-1;dy<=1 && same;dy++)
                same=memcmp(screen+(y+dy)*pitch+x-1,&scene.orc_panel[y+dy][x-1],3)==0;
            if(same || (y>=218 && y<325 && screen[y*pitch+x]==scene.orc_panel[y][x]))scene.units[y*scene.w+x]=255u<<16;
        }
    }
    if(tiles && hud_glyph_count && scene.h>=480){
        /* HUD regions have different backdrops: stone/wood, resource bar and mana fill. */
        map_hud_line(screen,pitch,58,170,169,218,orc);
        map_hud_line(screen,pitch,4,170,218,308,orc);
        map_hud_line(screen,pitch,4,103,305,323,orc);
        map_hud_line(screen,pitch,108,167,308,320,3);
        /* Combat adds a different background inside a selected unit's stat panel.
           Reconstruct its interior as one surface, including spaces between letters. */
        unsigned text_pixels=0;
        for(int y=232;y<246;y++)for(int x=42;x<143;x++)
            text_pixels+=((scene.units[y*scene.w+x]>>16)&255)==254;
        if(text_pixels>35){
            int mana=screen[307*pitch+110]==246 && screen[308*pitch+110]==0 &&
                     screen[320*pitch+110]==246;
            int row_left[326],row_right[326];
            for(int y=169;y<326;y++){
                row_left[y]=168;row_right[y]=6;
                for(int j=max(169,y-1);j<=min(325,y+1);j++)for(int x=7;x<168;x++){
                    if(((scene.units[j*scene.w+x]>>16)&255)!=254)continue;
                    row_left[y]=min(row_left[y],max(7,x-2));
                    row_right[y]=max(row_right[y],min(167,x+2));
                }
            }
            for(int y=169;y<326;y++)for(int x=row_left[y];x<=row_right[y];x++){
                if((y<217 && x<59) || (y>=217 && y<231 && x>=58))continue;
                uint32_t *pixel=&scene.units[y*scene.w+x];
                if(mana && x>=103 && y>=306){
                    if(((*pixel>>16)&255)==254 && y>=309 && y<=318){
                        int filled=0;
                        for(int j=309;j<=318;j++)filled|=screen[j*pitch+x]==186;
                        *pixel=(*pixel&0xffffffu)|((uint32_t)((filled?3:4)*2+(*pixel>>24)%2)<<24);
                    }
                    continue;
                }
                if(((*pixel>>16)&255)!=254)*pixel=(253u<<16)|((uint32_t)orc<<24);
            }
        }
        map_hud_line(screen,pitch,225,scene.w-16,0,15,2);
        for(int y=0;y<15;y++)for(int x=225;x<scene.w-16;x++){
            if(((scene.units[y*scene.w+x]>>16)&255)!=254)continue;
            Byte index=screen[y*pitch+x];
            if(scene.strip_ready && (index==246 || index==239 || index==104 ||
               index==199 || index==200 || index==192)){
                int column=x-176;
                if(column>=320)column=x>=scene.w-176?x-(scene.w-464):288+(column%32);
                index=scene.resource_strip[orc][y][column];
            }
            scene.land[y*scene.w+x]=index;
        }
    }
    if(tiles && scene.h>=480){
        /* Dynamic bars share palette entries with the surrounding stone. Preserve
           the actual control surface before the sidebar skin can replace it. */
        int progress=screen[310*pitch+24]==239 && screen[329*pitch+24]==239 &&
                     screen[310*pitch+140]==239 && screen[329*pitch+140]==239;
        int mana=screen[307*pitch+110]==246 && screen[308*pitch+110]==0 &&
                 screen[320*pitch+110]==246;
        if(progress || mana){
            int left=progress?9:104,right=progress?167:168;
            int top=progress?310:307,bottom=progress?330:321;
            for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
                uint32_t *dest=&scene.units[y*scene.w+x];
                if(!progress && y>=309 && y<=318 && ((*dest>>16)&255)==254)continue;
                *dest=(249u<<16)|screen[y*pitch+x];
            }
        }
        if(progress && hud_glyph_count)map_progress_label(screen,pitch,orc);
        for(int y=17;y<scene.h-17;y++)for(int x=177;x<scene.w-17;x++){
            int idx=y*scene.w+x;
            if(scene.units[idx] || scene.display_charms[idx])continue;
            const Byte *p=screen+y*pitch+x;
            if(!*p || ((!scene.land[idx] || scene.land[idx]>>31) && !p[-1] && !p[1] && !p[-pitch] && !p[pitch]))
                scene.units[idx]=(249u<<16)|*p;
        }
    }
    if(tiles)for(int y=16;y+1<scene.h-16;y+=2)for(int x=176;x+1<scene.w-16;x+=2){
        int idx=y*scene.w+x;
        if(!scene.fog[idx])continue;
        int even=scene.fog[idx]==2;
        Byte top=screen[y*pitch+x+even],bottom=screen[(y+1)*pitch+x+!even];
        uint32_t upper=scene.land[idx+even],lower=scene.land[idx+scene.w+!even];
        int ground=upper && lower && !(upper>>30) && !(lower>>30);
        for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++){
            int j=idx+dy*scene.w+dx;
            unsigned layer=(scene.units[j]>>16)&255;
            if(layer && layer<247){
                scene.land[j]|=0x10000000u;
            }else if(!layer || layer==249){
                /* The framebuffer samples contain the classic funnel. Use the mapped
                   terrain under its HD layer, then shade the complete composite. */
                int whirlwind=(scene.display_charms[j]&0x10000000u)!=0;
                if((ground || whirlwind) && scene.land[j]){
                    scene.land[j]=(scene.land[j]&0x00ffffffu)|0x10000000u;
                    scene.units[j]=0;
                }else scene.units[j]=(248u<<16)|top|((uint32_t)bottom<<8);
            }
        }
    }
    if(direct_scene.active && units.terrain.visibility_valid){
        for(int y=16;y<scene.h-16;y++)for(int x=176;x<scene.w-16;x++){
            int idx=y*scene.w+x;
            if(!scene.shroud[idx])continue;
            scene.land[idx]=scene.display_charms[idx]=0;
            scene.units[idx]=(249u<<16)|screen[y*pitch+x];
        }
    }else if(era>=0){
        preserve_shroud(screen,pitch);
    }
    collect_coastal_effects();
    if(tiles && sprites && (!scene.reported || (portraits && scene.reported==1))){
        char info[128];snprintf(info,sizeof(info),"%s: %d terrain tiles, %d sprites, %d portraits (%s)",folders[era+1],tiles,sprites,portraits,direct_scene.active?(units.terrain.visibility_valid?"Combat tiles and visibility":"Combat tile IDs"):"framebuffer lookup");
        log_event(info);scene.reported=portraits?2:1;
    }
    for(int i=0;i<2;i++){
        glActiveTexture(GL_TEXTURE0+6+i);glBindTexture(GL_TEXTURE_2D,scene.textures[i]);
        int rows=scene.h;
        if(i && commands_indexed && unit_table_rows)rows+=(2*units.count+scene.w-1)/scene.w;
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,scene.w,rows,GL_RGBA,GL_UNSIGNED_BYTE,i?scene.units:scene.land);
    }
    glActiveTexture(GL_TEXTURE0+12);glBindTexture(GL_TEXTURE_2D,scene.textures[6]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,scene.w,scene.h,GL_RGBA,GL_UNSIGNED_BYTE,scene.display_charms);
    glActiveTexture(GL_TEXTURE0);
timing:
    if(perf.log){
        LARGE_INTEGER end;QueryPerformanceCounter(&end);
        perf.update_ticks+=end.QuadPart-begin.QuadPart;perf.updates++;
    }
}
void world_present(void){
    sample_frame();
    if(scene.ready){
        if(direct_scene.pass>=0)glUniform1i(direct_scene.pass,direct_scene.active);
        if(dialog_skin.ready)glUniform1i(dialog_skin.uniform,1+(scene.dialog_id&1));
        glUniform4f(scene.dialog_uniform,scene.dialog_x,scene.dialog_y,scene.dialog_w,scene.dialog_h);
        glUniform1i(scene.water_tileset_uniform,water_material());
        glUniform1f(scene.time_uniform,(GetTickCount()%60000)/1000.0f);
        upload_ship_effects();
        glUniform1i(scene.gray_uniform,scene.grayscale);
    }
}


/* All recognized Combat match panels are opaque within their bounds. */
int world_overlay_dialog(void){
    if(!scene.ready || !gameplay.enabled || !scene.dialog_w || !scene.dialog_h)return 0;
    glUniform1i(direct_scene.pass,16);
    return 1;
}

/* The scale VAO supplies a unit quad. Draw in Combat submission order. */
void world_draw_direct(int remastered){
    if(!remastered || !direct_scene.active)return;
    glUniform1i(direct_scene.pass,2);
    for(int i=0;i<units.count;i++){
        const UnitDraw *d=&units.draws[i];
        int id=unit_frame[d->body][d->frame];
        if(id<0)continue;
        Frame *r=&scene.frame[id];
        Placement p=r->placements[scene.pose_tick%r->poses];
        int slot=page_slot(r->group,p.page);
        if(slot<0)continue;
        int x=d->x-(d->flipped?(int)r->w-r->crop_x:r->crop_x);
        glUniform1i(direct_scene.command,i);
        glUniform4f(direct_scene.rect,x,d->y-r->crop_y,r->w,r->h);
        glUniform4f(direct_scene.atlas,p.x,p.y,slot+1,d->team+(d->flipped?8:0));
        glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_SHORT,0);
    }
    glUniform1i(direct_scene.pass,0);
    glActiveTexture(GL_TEXTURE0);
}

#include "gameplay.h"
