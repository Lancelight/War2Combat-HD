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

void sprite_units_snapshot(UnitBatch *dest){
    dest->valid=dest->count=0;
    if(!InterlockedCompareExchange(&units_ready,0,0))return;
    EnterCriticalSection(&batch_lock);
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

static int __cdecl draw_sprite(int a,void *unit,const BYTE *grp,int frame){
    const BYTE *u=unit;
    SpritePair *pair=selected_pair(grp);
    if(in_building_pass && pair && pair->body_id && u && sprite_is_building(pair->body_id-1)){
        int drawn=combat_draw(a,unit,pair->remastered,frame);
        if(drawn&255)record_body(&buildings,pair,u,(BYTE)frame);
        return drawn;
    }
    if(in_unit_pass && pair && pair->body_id && u && combat_base[0xbf17d]==1){
        if(u[39]==2 && (u[43]==2 || u[43]==105 || u[43]==106))
            pair=worker_pairs[worker_cargo(u[117])];
        int drawn=combat_draw(a,unit,pair->remastered,frame);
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

/* Several seasonal names share one native GRP. Select a placement reference
   only when the actual command ink fits that atlas crop, once at map load. */
int sprite_building_reference(int body,int frame,const BYTE *pixels,int width,int height,int x,int y){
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
        for(unsigned i=0;i<count;i++)if(bodies[i].pair)bodies[i].pair->body_id=i+1;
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
