/* Offline renderer contract checks. No game process or graphics device required.
   If given the installed Iceland tree transition table, check all nine
   neighboring positions of every standing tree against that table. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../renderer/src/unit_draws.h"

typedef uint32_t DWORD;
typedef struct {unsigned short page; unsigned char x,y;} Placement;
typedef struct {int group,poses; const char *name; Placement *placements; int w,h,crop_x,crop_y,foreground,surface_ship,submerged;} Frame;
static UnitBatch units;
static struct { int era,tile_count,grayscale,tile[500]; unsigned generation; Frame frame[500]; } scene;
static int unit_frame[DRAW_TYPES][BODY_FRAMES];
static struct { int pass,rect,atlas; } direct_scene;
static double now;
static int missing,draws;
typedef struct {int64_t QuadPart;} LARGE_INTEGER;
static void QueryPerformanceFrequency(LARGE_INTEGER *p){p->QuadPart=10000000;}
static void QueryPerformanceCounter(LARGE_INTEGER *p){p->QuadPart=(int64_t)(now*10000+.5);}
static int page_slot(int group,int page){return missing?-1:page;}
static unsigned hash(unsigned key){return (key*2654435761U ^ (key>>11))>>16;}
static void log_event(const char *message){assert(missing);}
#define GL_TRIANGLES 0
#define GL_UNSIGNED_SHORT 0
static float first_x,first_y,fir_phase;
static int fir_cell;
static void glUniform4f(int loc,float a,float b,float c,float d){
    if(loc==direct_scene.atlas && d<0){
        fir_phase=-1.f-d;
        fir_cell=(int)a/48+5*((int)b/64);
    }
    if(loc==direct_scene.rect && !draws){first_x=a;first_y=b;}
}
#define glUniform1i(a,b) ((void)(a),(void)(b))
#define glDrawElements(a,b,c,d) (++draws)
static int body_order[UNIT_DRAW_LIMIT];
int sprite_is_building(int body){return body==1;}
static void gameplay_draw_body(const UnitDraw *d,int winter){
    assert(winter);
    body_order[d-units.draws]=++draws;
}
#include "../renderer/src/winter_grove.h"
#include "../renderer/src/winter_field.h"

static void check_field(void){
    memset(&units,0,sizeof(units));
    scene.frame[86].poses=GROVE_POSES;
    Snowfield f={0};
    static Placement pages[]={{5},{54},{55},{56},{57},{58},{59},{60},{61},{62}};
    scene.tile_count=363;
    scene.tile[333]=333;
    scene.frame[333]=(Frame){2,1,"iceland_333",pages};
    assert(!field_prepare(&f));
    scene.frame[333].poses=7;
    assert(field_prepare(&f));
    TerrainView *v=&units.terrain;
    v->cols=20;v->rows=14;v->visibility_valid=1;
    assert(field_cell(&f,v,0)==(55<<8));
    assert(field_cell(&f,v,8)==(56<<8));
    assert(field_cell(&f,v,8*20)==(57<<8));
    assert(field_cell(&f,v,8*20+8)==(58<<8));
    assert(field_cell(&f,v,16)==field_cell(&f,v,0));
    unsigned world=field_cell(&f,v,9*20+10);
    units.minimap.camera_x=5;units.minimap.camera_y=3;
    assert(field_cell(&f,v,6*20+5)==world);
    assert(field_ground(86) && field_ground(110) && field_ground(215) && field_ground(350));
    assert(!field_ground(243) && !field_ground(299) && !field_ground(121));
    assert(field_detail(110)==0 && field_detail(272)==54 && field_detail(333)==-1);
    v->ids[0]=16+110;v->ids[1]=16+109;v->ids[2]=16+243;
    draws=0;
    field_understory(&f,v);
    assert(draws==3);
    v->dim[1]=v->dark[1]=16;
    draws=0;
    field_understory(&f,v);
    assert(draws==2);
    units.count=0;
    scene.era=1;
    grove_reset();
    direct_scene.atlas=1;
    draws=0;
    field_weather(&f,v);
    assert(draws>0 && draws<100);
    float x=first_x,y=first_y;
    scene.grayscale=1;
    now+=300;
    assert(grove_prepare(v));
    draws=0;
    field_weather(&f,v);
    assert(first_x==x && first_y==y);
    scene.grayscale=0;
    now+=40;
    assert(grove_prepare(v));
    draws=0;
    field_weather(&f,v);
    assert(first_x<x && first_y>y);
    scene.frame[333].poses=9;
    assert(field_prepare(&f) && f.effects_page==61 && grove.breeze_page==62);
    assert(!field_bank(&f,243));
    scene.frame[333].poses=10;
    assert(field_prepare(&f) && f.bank_page==63 && grove.breeze_page==62);
    for(int bank=242;bank<=275;bank++)
        assert(field_bank(&f,bank)==(bank>=243 && bank<=274));
    v->ids[2]=16+274;
    Frame surf={2,8,"iceland_183",pages};
    for(unsigned phase=0;phase<16;phase++){
        grove.clock=135*phase;
        assert(field_pose(183,&surf)==phase%8 && field_pose(314,&surf)==phase%8);
        assert(field_pose(274,&surf)==0 && field_pose(86,&scene.frame[86])==1);
    }
    surf.poses=1;
    assert(!field_pose(183,&surf));
    v->dim[1]=v->dark[1]=0;
    draws=0;
    field_understory(&f,v);
    assert(draws==4);
    draws=0;
    grove_draw(v);
    assert(draws==1);
    /* Check the actual phase sent to the shader across both cell boundaries. */
    int cells=0;
    for(int frame=0;frame<12*60;frame++){
        grove.clock=frame*1000./60;
        fir_phase=-1;
        draws=0;
        grove_draw(v);
        assert(draws==1 && fir_phase>0 && fir_phase<3);
        assert(fir_cell%4==(int)fir_phase);
        cells|=1<<(fir_cell%4);
    }
    assert(cells==7);
    for(int fog=1;fog<=16;fog++){
        v->dim[1]=fog;
        grove.map[3][6].active=1;
        grove.map[3][6].struck=grove.clock;
        fir_phase=-1;
        draws=0;
        grove_draw(v);
        assert(!grove.map[3][6].active && draws==1 && fir_phase==-1);
    }
    v->dim[1]=0;
    v->dim[0]=v->dark[0]=v->dim[1]=v->dark[1]=16;
    draws=0;
    field_understory(&f,v);
    assert(draws==1);
    field_weather(&f,v);
    assert(draws>1);
    /* One frame at 3000 FPS is shorter than a millisecond. */
    double before=grove.clock;
    now+=1./3;
    assert(grove_prepare(v));
    assert(fabs(grove.clock-before-1./3)<.0001);
    for(int rate=200;rate<=3000;rate+=2800){
        double previous=grove_wind(7,13,84,0);
        for(int k=1;k<=rate*12;k++){
            double next=grove_wind(7,13,84,(double)k/rate);
            assert(next>0 && next<3 && fabs(next-previous)<2.33/rate);
            previous=next;
        }
        assert(previous==grove_wind(7,13,84,12));
    }
    scene.frame[333].poses=7;
    assert(field_prepare(&f) && !f.effects_page && !grove.breeze_page && !f.bank_page);
    missing=1;
    assert(!field_prepare(&f));
    missing=0;
    assert(!field_prepare(&f));
    puts("Snowfield, scrolling, wind, pause and fallback checks passed");
}

static void check_transitions(const char *path){
    uint16_t table[362];
    FILE *f=fopen(path,"rb");
    assert(f && fread(table,sizeof(table),1,f)==1 && fgetc(f)==EOF);
    fclose(f);
    assert(table[0]==10 && table[1]==36);
    int checked=0;
    for(int id=86;id<=120;id++){
        if(id==110)continue;
        for(int i=0;i<9;i++){
            int stump=table[2+(id-85)*10+i+1]==0x1019;
            assert(stump==(i%3==1 && grove_removed_with_target(id,i/3-1)));
            checked++;
        }
    }
    printf("%d winter transitions match the game table\n",checked);
}

static void render(void){
    scene.generation++;
    draws=0;
    assert(grove_prepare(&units.terrain));
    grove_draw(&units.terrain);
}

static void check_building_order(void){
    memset(&units,0,sizeof(units));
    scene.era=1;
    scene.frame[86].poses=GROVE_POSES;
    grove_reset();
    TerrainView *v=&units.terrain;
    v->cols=6;v->rows=4;v->visibility_valid=1;
    unit_frame[1][0]=2;
    scene.frame[2]=(Frame){.w=64,.h=64,.crop_x=3,.crop_y=2};
    /* Two adjacent farms and a mobile unit. Each farm covers two firs.
       The northern fir is drawn before both farms. */
    units.count=3;
    units.draws[0]=(UnitDraw){.body=1,.subject=&units,.x=211,.y=50};
    units.draws[1]=(UnitDraw){.body=1,.subject=&units,.x=333,.y=50,.flipped=1};
    units.draws[2]=(UnitDraw){.body=0,.subject=&units,.x=211,.y=50};
    v->ids[1]=16+86;
    for(int i=19;i<=22;i++)v->ids[i]=16+86;
    render();
    assert(draws==7 && body_order[0]==2 && body_order[1]==3 && !grove_order.next[2]);
    for(int i=0;i<units.count;i++)if(!grove_order.next[i])gameplay_draw_body(&units.draws[i],1);
    assert(draws==8 && body_order[2]==8);
    /* Stumps, trees behind the farm, and fully dark tiles do not qualify. */
    v->ids[19]=16+110;
    v->dim[20]=v->dark[20]=16;
    render();
    assert(!grove_order.next[0] && grove_order.next[1] && draws==4);
    /* A placement preview has no subject. A clipped farm can still overlap. */
    units.draws[1].subject=NULL;
    units.draws[0].x=147;
    v->ids[18]=16+86;
    render();
    assert(grove_order.next[0] && !grove_order.next[1] && draws==5);
    units.draws[0].x=115;
    render();
    assert(!grove_order.next[0] && draws==4);
    puts("Winter building and fir ordering checks passed");
}

static void check_worker_order(void){
    memset(&units,0,sizeof(units));
    grove_reset();
    TerrainView *v=&units.terrain;
    v->cols=5;v->rows=4;v->visibility_valid=1;
    v->ids[2]=v->ids[12]=16+86;
    units.count=1;
    UnitDraw *d=&units.draws[0];
    *d=(UnitDraw){.body=0,.subject=&units,.frame=44,.center_x=256,.center_y=64,.x=244,.y=50};
    unit_frame[0][44]=3;
    Frame *r=&scene.frame[3];
    *r=(Frame){.w=24,.h=26,.name="art/unit/orc/peon.grp:44"};
    render();
    assert(body_order[0]==2 && grove_order.next[0] && grove.map[2][2].active && draws==4);
    d->flipped=1;d->x=268;r->h=43;
    render();
    assert(grove_order.next[0] && body_order[0]==2);
    r->foreground=1;render();assert(!grove_order.next[0]);
    r->foreground=0;r->surface_ship=1;render();assert(!grove_order.next[0]);
    r->surface_ship=0;r->submerged=1;render();assert(!grove_order.next[0]);
    r->submerged=0;d->center_y=128;d->y=116;render();assert(!grove_order.next[0]);
    d->center_y=64;d->y=50;d->x=184;render();assert(!grove_order.next[0]);
    d->x=268;v->dim[12]=v->dark[12]=16;render();assert(!grove_order.next[0]);
    puts("Ground units, strike response, depth, fog and aircraft checks passed");
}

int main(int argc,char **argv){
    if(argc==2)check_transitions(argv[1]);
    static Placement p[GROVE_POSES];
    scene.era=1;
    scene.tile_count=121;
    for(int i=86;i<=120;i++){
        scene.tile[i]=i;
        scene.frame[i]=(Frame){2,i==110?1:GROVE_POSES,"iceland_86",p};
    }
    scene.frame[1].name="art/unit/orc/peon.grp:42";
    unit_frame[0][42]=1;
    units.count=1;
    units.draws[0]=(UnitDraw){.subject=&units,.frame=42,.flipped=1,.center_x=256,.center_y=64};
    TerrainView *v=&units.terrain;
    v->cols=v->rows=3;
    v->visibility_valid=1;
    /* Orc 1 western grove after the top tile is cleared. */
    v->ids[1]=16+91;
    v->ids[4]=16+117;
    v->ids[3]=16+109;
    grove_reset();
    render();
    assert(draws==5 && grove.map[0][1].active && grove.map[1][1].active && !grove.map[1][0].active);
    now=120;
    render();
    assert(grove.map[0][1].struck==0 && grove.map[1][1].struck==0);
    units.draws[0].frame=37;
    render();
    units.draws[0].frame=42;
    render();
    assert(grove.map[0][1].struck==120 && grove.map[1][1].struck==120);
    v->ids[1]=v->ids[4]=16+110;
    render();
    assert(draws==1 && !grove.map[0][1].active && !grove.map[1][1].active);
    v->ids[1]=16+109;
    v->ids[4]=16+119;
    v->ids[7]=16+94;
    render();
    assert(draws==6 && grove.map[2][1].active && !grove.map[0][1].active);
    v->ids[7]=16+109;
    grove_reset();
    render();
    assert(draws==5 && !grove.map[2][1].active);
    units.count=0;
    units.minimap.camera_x=1;
    render();
    assert(draws==5 && grove.map[1][1].active);
    now+=POWDER_MS;
    render();
    assert(draws==4);
    units.minimap.camera_x=0;
    units.count=1;
    v->ids[1]=16+91;
    v->dim[1]=16;
    render();
    /* A hidden crown also suppresses the second tree under that crown. */
    assert(draws==4 && !grove.map[0][1].active && !grove.map[1][1].active);
    v->dim[1]=0;
    scene.frame[1].name="art/unit/human/peon.grp:42";
    units.draws[0].team=1;
    render();
    assert(grove.map[0][1].active && grove.map[1][1].active);
    v->dim[5]=16;
    grove_reset();
    render();
    assert(!grove.map[0][1].active && !grove.map[1][1].active);
    v->dim[5]=0;
    v->rows=1;
    units.draws[0].center_y=32;
    render();
    assert(draws==2);
    missing=1;
    assert(!grove_prepare(v));
    missing=0;
    scene.era=0;
    grove_reset();
    assert(!grove_prepare(v));
    scene.era=1;
    scene.frame[86].poses=1;
    grove_reset();
    assert(!grove_prepare(v));
    puts("Winter impact checks passed");
    check_field();
    check_building_order();
    check_worker_order();
}
