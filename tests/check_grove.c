/* Offline renderer contract checks. No game process or graphics device required.
   If given the installed Iceland tree transition table, check all nine
   neighboring positions of every standing tree against that table. */
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../renderer/src/unit_draws.h"

typedef uint32_t DWORD;
typedef struct {unsigned short page; unsigned char x,y;} Placement;
typedef struct {int group,poses; const char *name; Placement *placements; int w,h,crop_x,crop_y,foreground,surface_ship,submerged;} Frame;
static UnitBatch units;
static struct { int era,look,tile_count,grayscale,tile[500]; unsigned generation; Frame frame[500]; } scene;
static int unit_frame[DRAW_TYPES][BODY_FRAMES];
static struct { int pass,rect,atlas,motion; } direct_scene;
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
static int grass_draws,wing_draws;
static float motion_mode,grass_sway;
static void glUniform4f(int loc,float a,float b,float c,float d){
    if(loc==direct_scene.motion){
        motion_mode=c;
        if(c==-1){grass_draws++;grass_sway=a;}
        if(c==-2)wing_draws++;
    }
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
#include "../renderer/src/forest.h"
#include "../renderer/src/terrain_art.h"
#include "../renderer/src/winter_grove.h"
#include "../renderer/src/winter_field.h"
#include "../renderer/src/placement_guide.h"

#include "../renderer/src/summer_wildlife.h"

static void prepare_wildlife(void){
    memset(&units,0,sizeof(units));
    memset(&fauna,0,sizeof(fauna));
    scene.era=0;
    scene.look=LOOK_SUMMER;
    scene.tile_count=363;
    scene.tile[86]=scene.tile[109]=86;
    scene.frame[86].poses=GROVE_POSES;
    MinimapView *m=&units.minimap;
    TerrainView *v=&units.terrain;
    m->side=v->cols=v->rows=10;
    v->visibility_valid=1;
    for(int i=0;i<100;i++)m->cells[i]=222+16;
    m->cells[32]=m->cells[57]=86+16;
}
static void check_wildlife(void){
    prepare_wildlife();
    MinimapView *m=&units.minimap;
    TerrainView *v=&units.terrain;
    Animal *a=&fauna.list[0];
    fauna.count=1;
    a->from=wild_point(2,3,1);
    a->depart=9000;
    grove.clock=0;
    Snowfield f={.effects_page=1};
    draws=0;
    scene.look=LOOK_ORIGINAL;
    wild_draw(&f,v,1);
    assert(!draws);
    scene.look=LOOK_SUMMER;
    v->visibility_valid=0;
    wild_draw(&f,v,1);
    assert(!draws);
    v->visibility_valid=1;
    v->dim[22]=16;
    wild_draw(&f,v,1);
    assert(!draws);
    v->dim[22]=0;
    wild_draw(&f,v,1);
    assert(draws==1 && !a->arrive);
    grove.breeze_page=2;
    double px=0,py=0;
    int cx,cy;
    unsigned seed=grove_anchor(2,3,&cx,&cy);
    for(int step=0;step<3;step++){
        grove.clock=200+step*700;
        grove.map[3][2]=(FirImpact){.active=step==2,.struck=grove.clock-65};
        px=py=0;
        wild_perch(v,a->from,1,&px,&py);
        double wave=grove_phase(2,3,seed,step==2,65)-2.5;
        assert(fabs(px+2.85*wave*28*28/(39*39))<.0001);
        assert(fabs(py+.22*wave*28*28/(39*39))<.0001);
        assert(fabs(px)>.001);
    }
    v->dim[32]=16;
    px=py=0;
    wild_perch(v,a->from,1,&px,&py);
    assert(px==0 && py==0);
    v->dim[32]=0;
    wild_perch(v,(WildPoint){a->from.x,a->from.y,1},1,&px,&py);
    assert(px==0 && py==0);
    puts("Perch follows the shader through wind and recoil. Fog and roofs are stationary.");
    m->cells[32]=222+16;
    assert(wild_update(a,1) && a->arrive>1 && a->to.x/32==7);
    assert(wild_update(a,a->arrive) && !a->arrive);
    m->cells[57]|=0x8000;
    assert(!wild_update(a,5000));
    m->cells[57]=222+16;
    units.count=1;
    units.draws[0]=(UnitDraw){.body=1,.center_x=176+48,.y=16+70};
    unit_frame[1][0]=1;
    scene.frame[1]=(Frame){.w=64,.h=64,.name="art/unit/orc/farm.grp:0"};
    assert(wild_update(a,5001) && a->to.roof);
    assert(wild_update(a,a->arrive) && a->from.roof);
    assert(wild_update(a,a->depart+1) && !a->arrive);
    unsigned birds=0;
    for(unsigned i=0;i<100000;i++)birds+=wild_species(86,wild_mix(i))==JAY;
    assert(birds>900 && birds<1100);
    assert(wild_species(222,151)==RABBIT && wild_species(222,283)==FOX);
    assert(wild_species(192,67)==FROG && wild_species(86,1)==-1);
    printf("Summer visibility, perch loss, roof and habitat checks passed (%u birds per 100000 rolls)\n",birds);
}

static void check_animal_motion(void){
    prepare_wildlife();
    static Placement pages[]={{5},{61},{62},{63},{64},{65},{66},{67},{68},{69},
                              {71},{94},{95},{96},{97}};
    Snowfield f={0};
    scene.tile[333]=333;
    scene.frame[333]=(Frame){2,15,"forest_333",pages};
    scene.look=LOOK_ORIGINAL;
    assert(!field_prepare(&f) && !f.wildlife);
    scene.look=LOOK_SUMMER;
    assert(field_prepare(&f) && f.wildlife==&scene.frame[333]);
    assert(f.effects_page==68 && f.bank_page==70);
    for(int kind=0;kind<4;kind++){
        double previous=0;
        for(int j=0;j<=1000;j++){
            double d=wild_distance(kind,j/1000.);
            assert(d>=previous-1e-10 && d<=1+1e-10);
            previous=d;
        }
        assert(fabs(previous-1.)<1e-10);
        for(int direction=0;direction<8;direction++){
            int south=direction>0 && direction<4;
            int profile=direction==0 || direction==4;
            int diagonal=direction&1;
            int vertical=direction==2 || direction==6;
            Animal a={.heading=direction,.species=kind,.depart=3200};
            WildPose idle=wild_cell(&f,&a,1500,0.,0);
            assert(idle.page==1+(profile?67:vertical?96:97));
            assert(idle.count==(diagonal?16:32));
            assert(idle.flip==(direction>=3 && direction<=5));
            assert(idle.row==(profile?8+kind*2:diagonal?8+kind*2+south:(south?8:0)+kind*2));
            if(diagonal && kind!=JAY)continue;
            a.arrive=4900;
            for(int j=0;j<250;j++){
                double u=j/250.;
                WildPose run=wild_cell(&f,&a,3200+1700*u,u,1);
                assert(run.page==1+(profile?71:vertical?(south?95:94):97));
                assert(run.sample>=0 && run.sample<64 && run.count==64);
                assert(run.row==(diagonal?4*south:4*kind));
                assert(run.anchor>=47 && run.anchor<=75);
            }
        }
    }
    for(int dir=0;dir<8;dir++){
        double angle=dir*3.14159265359/4;
        assert(wild_bearing(lround(32*cos(angle)),lround(32*sin(angle)))==dir);
    }
    Animal turn={.heading=4,.turn=4,.depart=1000,.arrive=1980,.species=RABBIT};
    for(int j=0;j<=3;j++){
        double t=1000-j*WILD_TURN_MS;
        assert(wild_facing(&turn,t)==4-j);
        assert(wild_pose(&turn,t,0)==0);
    }
    assert(fabs(wild_distance(RABBIT,.5)-.5)<1e-10);
    assert(wild_distance(RABBIT,.045)==0 && wild_distance(FROG,.115)==0);
    assert(wild_anchor(RABBIT,0,.265)>69 && wild_anchor(RABBIT,0,.5)==60);
    assert(wild_anchor(RABBIT,0,.765)>71 && wild_anchor(RABBIT,0,1)==60);
    assert(wild_anchor(FROG,0,.5)>74 && wild_anchor(FROG,0,.9)==53);
    /* Crossing a fog boundary suppresses the animal in midair too. */
    memset(&fauna,0,sizeof(fauna));
    fauna.match=units.match_generation;
    fauna.count=1;fauna.scan=5000;
    Animal *a=&fauna.list[0];
    *a=(Animal){.from=wild_point(3,3,0),.to=wild_point(4,3,0),.species=RABBIT,.depart=100,.arrive=1080};
    grove.clock=590;
    TerrainView *v=&units.terrain;
    memset(v->dim,0,sizeof(v->dim));
    memset(v->dark,0,sizeof(v->dark));
    v->dim[34]=16;
    draws=0;
    wild_draw(&f,v,0);
    assert(!draws);
    v->dim[34]=0;
    wild_draw(&f,v,0);
    assert(draws==1);
    missing=1;
    wild_draw(&f,v,0);
    assert(draws==1);
    missing=0;
    scene.look=LOOK_ORIGINAL;
    wild_draw(&f,v,0);
    assert(draws==1);
    puts("Wildlife bearings, turns, atlas bounds, two bounds, flight, fog and Original checks passed");
}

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
    scene.era=MAP_WINTER;scene.look=LOOK_WINTER;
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
    /* A change in vision alone must never switch poses or stop the wind.
       Compare at the same instant, with a hidden strike on the fogged tree. */
    for(int fog=1;fog<=16;fog++){
        grove.clock+=57;
        fir_phase=-1;
        draws=0;
        grove_draw(v);
        assert(draws==1 && fir_phase>0);
        float wind=fir_phase;
        int cell=fir_cell;
        v->dim[1]=fog;
        grove.map[3][6].active=1;
        grove.map[3][6].struck=grove.clock-65;
        fir_phase=-1;
        draws=0;
        grove_draw(v);
        assert(!grove.map[3][6].active && draws==1 && fir_phase==wind && fir_cell==cell);
        v->dim[1]=0;
        fir_phase=-1;
        draws=0;
        grove_draw(v);
        assert(draws==1 && fir_phase==wind && fir_cell==cell);
    }
    v->dim[0]=v->dark[0]=v->dim[1]=v->dark[1]=16;
    draws=0;
    grove_draw(v);
    assert(draws==0);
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
    scene.era=MAP_WINTER;scene.look=LOOK_WINTER;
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

static void check_forest(const char *path){
    uint16_t table[412];
    FILE *f=fopen(path,"rb");
    assert(f && fread(table,sizeof(table),1,f)==1 && fgetc(f)==EOF);
    fclose(f);
    assert(table[0]==10 && table[1]==41);
    scene.era=0;
    Snowfield field={.bank_page=1};
    for(int look=LOOK_ORIGINAL;look<LOOK_COUNT;look++){
        scene.look=look;
        for(unsigned i=0;i<356;i++){
            int id=art_tile(0xe000|(i+16));
            assert(id>=0 && id<(art_base()==MAP_WINTER?363:356));
            if(art_base()==MAP_FOREST)assert(id==(int)i);
            if(!look)continue;
            if(i>=284 && i<=317)assert(!field_bank(&field,id) && !field_ground(id));
            if(i>=254 && i<=283)assert(field_bank(&field,id));
            if(i<86 || i>125 || i==110)continue;
            for(int j=0;j<9;j++){
                int stump=table[2+(i-85)*10+j+1]==0x1019;
                assert(stump==(j%3==1 && grove_removed_with_target(id,j/3-1)));
            }
        }
    }
    assert(art_tile(372)==-1 && art_tile(15)==-1);
    scene.look=LOOK_ORIGINAL;
    for(int era=1;era<MAP_BASES;era++){
        scene.era=era;
        assert(art_tile(300)==284 && !leafy_forest() && original_terrain());
    }
    puts("Forest map, shore, open water and all 351 harvest transitions passed in all four seasons");
}

static void check_summer_motion(void){
    memset(&units,0,sizeof(units));
    scene.era=0;
    scene.look=LOOK_SUMMER;
    direct_scene.motion=8;
    TerrainView *v=&units.terrain;
    v->cols=v->rows=v->visibility_valid=1;
    Snowfield f={.effects_page=2};
    /* Map cell zero has both blades and a butterfly. Start at negative
       phase to exercise the loop boundary on the first gust. */
    const int hz=144;
    double previous=0;
    unsigned seen=0;
    for(int i=0;i<=12*hz;i++){
        grove.clock=1000.*i/hz;
        float weight;
        unsigned pose=summer_pose(summer_phase(0,0,.42),&weight);
        assert(pose<8 && weight>=0 && weight<1);
        seen|=1u<<pose;
        double sample=pose+(double)weight;
        double step=sample-previous;
        if(step<0)step+=8;
        if(i)assert(fabs(step-1.16*8/(6.283185307179586*hz))<1e-6);
        previous=sample;
        grass_draws=wing_draws=0;
        field_debris(&f,v,0,222);
        assert(grass_draws==1 && wing_draws==1 && motion_mode==0);
        assert(fabs(grass_sway-sin(summer_phase(0,0,.29)))<1e-6);
    }
    assert(seen==255);
    float held=grass_sway;
    field_debris(&f,v,0,222);
    assert(grass_sway==held);
    v->dim[0]=16;
    grass_draws=wing_draws=draws=0;
    field_debris(&f,v,0,222);
    assert(draws==1 && !grass_draws && !wing_draws && motion_mode==0);
    puts("Summer pose interpolation, grass, wings and fog checks passed");
}

/* Forest, Iceland, Wasteland and Swamp use different variants of the
   edge tiles. Exercise every native slot in each selectable view. */
static void check_native_maps(const char *paths[]){
    int checks=0;
    for(scene.era=0;scene.era<MAP_BASES;scene.era++){
        uint16_t table[412];
        FILE *f=fopen(paths[scene.era],"rb");
        assert(f);
        size_t n=fread(table,sizeof(*table),412,f);
        assert(fgetc(f)==EOF && table[0]==10 && n==2+table[1]*10);
        fclose(f);
        for(scene.look=0;scene.look<LOOK_COUNT;scene.look++){
            for(unsigned i=0;i<terrain_counts[scene.era];i++){
                int id=art_tile(0xf800|(i+16));
                assert(id>=0 && id<terrain_counts[art_base()]);
                if(art_base()==scene.era)assert(id==(int)i);
                if(!scene.look)continue;
                int standing=i>=86 && i<85+table[1] && i!=110;
                assert(standing==(id>=86 && id<=(leafy_forest()?125:120) && id!=110));
                if(!standing)continue;
                for(int j=0;j<9;j++){
                    int stump=table[2+(i-85)*10+j+1]==0x1019;
                    assert(stump==(j%3==1 && grove_removed_with_target(id,j/3-1)));
                    checks++;
                }
            }
            assert(art_tile(15)==-1 && art_tile(16+terrain_counts[scene.era])==-1);
        }
    }
    printf("%d native harvest transitions verified across all custom views\n",checks);
}

static void check_understory(int look){
    prepare_wildlife();
    scene.look=look;
    scene.era=terrain_styles[look].art;
    int summer=summer_art();
    static Placement pages[15]={{0},{1},{2},{3},{4},{5},{6},{7},{8},{9}};
    scene.tile[333]=333;
    scene.frame[333]=(Frame){2,summer?15:10,summer?"forest_333":"iceland_333",pages};
    Snowfield f={0};
    TerrainView *v=&units.terrain;
    v->cols=v->rows=2;
    v->ids[3]=109+16;
    direct_scene.rect=1;
    direct_scene.atlas=2;
    direct_scene.motion=8;
    pages[8]=(Placement){8,128,192};
    assert(field_prepare(&f) && f.understory==&pages[8]);
    for(int fog=0;fog<=16;fog++){
        v->dim[3]=fog;
        draws=0;
        field_understory(&f,v);
        assert(draws==3 && first_x==208 && first_y==48);
    }
    v->dark[3]=16;
    draws=0;
    field_understory(&f,v);
    assert(!draws);
    v->dim[3]=v->dark[3]=0;
    v->ids[3]=86+16;
    draws=0;
    field_understory(&f,v);
    assert(draws==1); /* Only the shadow survives at an exposed corner. */
    scene.tile[87]=86;
    v->ids[3]=87+16;
    draws=0;
    field_understory(&f,v);
    assert(draws==2); /* A straight edge gets one sapling and its shadow. */
    v->ids[3]=110+16;
    draws=0;
    field_understory(&f,v);
    assert(draws==1);
    scene.look=summer?LOOK_SUMMER:LOOK_WINTER;
    assert(field_prepare(&f) && !f.understory);
    scene.look=look;
    pages[8]=(Placement){8,0,0};
    assert(field_prepare(&f) && !f.understory);
    v->ids[3]=86+16;
    draws=0;
    field_understory(&f,v);
    assert(draws==2);
}

static void check_short_joins(int look){
    prepare_wildlife();
    scene.look=look;
    scene.era=terrain_styles[look].art;
    MinimapView *m=&units.minimap;
    TerrainView *v=&units.terrain;
    direct_scene.rect=1;
    direct_scene.atlas=2;
    direct_scene.motion=8;
    grove.fir_slot=1;
    grove.breeze_page=3;
    grove.clock=1234;
    /* Place one adjacent tree east, then south, of the tree at (2,3). */
    for(int south=0;south<=1;south++){
        int neighbor=south?42:33,row=south?4:3;
        m->cells[neighbor]=86+16;
        draws=0;
        grove_join_row(v,row);
        assert(draws==1);
        float x=first_x,y=first_y,wind=fir_phase;
        int cell=fir_cell;
        m->cells[neighbor]|=0x8000;
        draws=0;
        grove_join_row(v,row);
        assert(draws==1 && first_x==x && first_y==y && fir_phase==wind && fir_cell==cell);

        for(unsigned dim=0;dim<=16;dim++)for(unsigned dark=0;dark<=16;dark++){
            snapshot_map_cell(m,neighbor,86+16,dim,dark,0);
            unsigned tile=86+16;
            assert(m->cells[neighbor]==(!dim?tile:dark?0:tile|0x8000));
            draws=0;
            grove_join_row(v,row);
            if(dim==16 && dark==16)assert(!draws);
            else assert(draws==1 && first_x==x && first_y==y && fir_phase==wind && fir_cell==cell);
        }
        snapshot_map_cell(m,neighbor,86+16,16,0,0);
        /* Each half must still draw when the other half scrolls off screen. */
        v->cols=v->rows=1;
        for(int side=0;side<=1;side++){
            m->camera_x=2+side*(1-south);
            m->camera_y=3+side*south;
            draws=0;
            grove_join_row(v,0);
            grove_join_row(v,1);
            assert(draws==1 && first_x==x-32*m->camera_x && first_y==y-32*m->camera_y);
            assert(fir_phase==wind && fir_cell==cell);
        }
        m->camera_x=m->camera_y=0;
        v->cols=v->rows=10;
        const unsigned short gaps[]={0,110+16,222+16};
        for(unsigned i=0;i<sizeof(gaps)/sizeof(gaps[0]);i++){
            m->cells[neighbor]=gaps[i];
            draws=0;
            grove_join_row(v,row);
            assert(!draws);
        }
    }
    /* Four edges and a shared center. An unknown corner leaves two edges. */
    m->cells[33]=m->cells[42]=m->cells[43]=86+16;
    draws=0;
    grove_join_row(v,3);
    grove_join_row(v,4);
    assert(draws==5);
    snapshot_map_cell(m,32,86+16,6,6,0);
    draws=0;
    grove_join_row(v,3);
    grove_join_row(v,4);
    assert(draws==5);
    snapshot_map_cell(m,32,86+16,16,16,0);
    draws=0;
    grove_join_row(v,3);
    grove_join_row(v,4);
    assert(draws==2);
    scene.look=look==LOOK_SUMMER_SHORT?LOOK_SUMMER:LOOK_WINTER;
    draws=0;
    grove_join_row(v,4);
    scene.look=LOOK_ORIGINAL;
    grove_join_row(v,4);
    assert(!draws);
}

static void check_short_contours(int look){
    prepare_wildlife();
    scene.look=look;
    MinimapView *m=&units.minimap;
    const int corners[]={88,91,86,94};
    for(int era=0;era<MAP_BASES;era++){
        scene.era=era;
        for(int n=0;n<4;n++){
            units.match_generation++;
            int x,y,tx,ty,id=corners[n];
            scene.tile[id]=86;
            snapshot_map_cell(m,32,id+16,5,5,0);
            unsigned seed=grove_anchor(2,3,&x,&y);
            assert(grove_pair(seed));
            assert(x==80+((n&1)?-6:6));
            assert(y==96+((n&2)?grove_heights[4+((seed>>8)&3)]-2:30));
            snapshot_map_cell(m,32,id+16,0,0,0);
            assert(grove_anchor(2,3,&tx,&ty)==seed && tx==x && ty==y);
            /* A neighbor was felled. The surviving tree has a new tile ID. */
            snapshot_map_cell(m,32,109+16,0,0,0);
            assert(grove_anchor(2,3,&tx,&ty)==seed && tx==x && ty==y);
        }
    }
}

static void check_short_canopy(int look){
    prepare_wildlife();
    units.match_generation=look;
    MinimapView *m=&units.minimap;
    m->side=MAP_SIDE_LIMIT;
    for(int i=0;i<MAP_SIDE_LIMIT*MAP_SIDE_LIMIT;i++)m->cells[i]=109+16;
    scene.look=look;
    scene.era=terrain_styles[look].art;
    int pairs=0,overlap=0,layouts[8]={0};
    for(int y=0;y<MAP_SIDE_LIMIT;y++)for(int x=0;x<MAP_SIDE_LIMIT;x++){
        int cx,cy,tx,ty;
        unsigned seed=grove_anchor(x,y,&cx,&cy);
        int pair=grove_pair(seed),shape=((seed>>8)&3)+4*pair;
        int heights[]={32,29,30,27,23,24,23,25};
        layouts[shape]++;
        pairs+=pair;
        assert(cx/32==x && cy+2<=32*(y+1) && cy+2-heights[shape]>=32*y);
        WildPoint p=wild_point(x,y,1);
        assert(p.x/32==x && (p.y+perch_height())/32==y);
        if(x>0 && x<MAP_SIDE_LIMIT-1 && abs(cx-32*x-16)>3){
            int j=y*MAP_SIDE_LIMIT+x+(cx>32*x+16?1:-1);
            snapshot_map_cell(m,j,109+16,6,6,0);
            assert(grove_anchor(x,y,&tx,&ty)==seed && tx==cx && ty==cy);
            snapshot_map_cell(m,j,109+16,16,0,0);
            assert(grove_anchor(x,y,&tx,&ty)==seed && tx==cx && ty==cy);
            m->cells[j]=109+16;
            assert(grove_anchor(x,y,&tx,&ty)==seed && tx==cx && ty==cy);
            /* Unknown terrain and clearings still constrain the outer edge. */
            const unsigned short edge[]={222+16,0x8000|(222+16)};
            for(unsigned i=0;i<sizeof(edge)/sizeof(edge[0]);i++){
                m->cells[j]=edge[i];
                assert(grove_anchor(x,y,&tx,&ty)==seed && abs(tx-32*x-16)<=3 && ty==cy);
            }
            m->cells[j]=109+16;
            overlap++;
        }
    }
    for(int i=0;i<8;i++)assert(layouts[i]>0);
    assert(pairs>3500 && pairs<4500 && overlap>5000);
    /* A crown can be partly drawn while its neighbor is still black.
       Reveal the neighbor, lose sight, then return to the same tree. */
    units.match_generation++;
    for(int y=0;y<MAP_SIDE_LIMIT;y++)for(int x=1;x<MAP_SIDE_LIMIT-1;x++){
        int j=y*MAP_SIDE_LIMIT+x,cx,cy,tx,ty;
        m->cells[j-1]=m->cells[j+1]=0;
        unsigned seed=grove_anchor(x,y,&cx,&cy);
        assert(abs(cx-32*x-16)<=3);
        const unsigned short reveal[]={109+16,0x8000|(109+16),109+16};
        for(unsigned i=0;i<sizeof(reveal)/sizeof(reveal[0]);i++){
            m->cells[j-1]=m->cells[j+1]=reveal[i];
            assert(grove_anchor(x,y,&tx,&ty)==seed && tx==cx && ty==cy);
        }
    }
    /* A fresh match with a fully known forest gets its wide spacing back. */
    units.match_generation++;
    for(int y=0;y<MAP_SIDE_LIMIT;y++)for(int x=1;x<MAP_SIDE_LIMIT-1;x++){
        int cx,cy;
        grove_anchor(x,y,&cx,&cy);
        if(abs(cx-32*x-16)>3)overlap--;
    }
    assert(overlap==0);
    printf("%s uses eight layouts including %d pairs across 16384 tiles. Boundaries, perches and fog stability passed.\n",terrain_styles[look].name,pairs);
}

static void check_placement_guide(void){
    scene.tile_count=363;scene.frame[86].poses=GROVE_POSES;
    TerrainView v={.rows=10,.cols=10,.visibility_valid=1};
    GameplayHud hud={0};
    PlacementGuide g;
    for(unsigned i=0;i<100;i++)v.ids[i]=16+232;
    hud.placement.x=176+3*32;hud.placement.y=16+3*32;
    for(scene.era=0;scene.era<MAP_BASES;scene.era++){
        for(scene.look=LOOK_SPRING;scene.look<LOOK_COUNT;scene.look++){
            for(int w=1;w<=4;w++)for(int h=1;h<=4;h++){
                hud.placement.cols=w;
                hud.placement.rows=h;
                assert(!placement_guide(&g,&v,&hud));
                int i=30+3+w+1;
                v.ids[i]=16+86;
                if(scene.look==LOOK_SUMMER_SHORT || scene.look==LOOK_WINTER_SHORT){
                    assert(!placement_guide(&g,&v,&hud));
                    v.ids[i]=16+232;
                    continue;
                }
                assert(placement_guide(&g,&v,&hud));
                assert(g.cells[2][w+2].visible && !g.cells[2][w+2].tree);
                assert(g.cells[2][w+3].edges==15 && g.cells[2][w+3].tree);
                v.ids[i-1]=16+86;
                assert(placement_guide(&g,&v,&hud));
                assert(g.cells[2][w+3].edges==(15^GUIDE_LEFT));
                assert(g.cells[2][w+2].edges==(15^GUIDE_RIGHT));
                v.dim[i-1]=1;
                assert(placement_guide(&g,&v,&hud));
                assert(!g.cells[2][w+2].visible && g.cells[2][w+3].edges==(15^GUIDE_LEFT));
                v.dark[i]=16;
                assert(!placement_guide(&g,&v,&hud));
                v.dim[i-1]=v.dark[i]=0;
                v.ids[i]=v.ids[i-1]=16+110;
                assert(!placement_guide(&g,&v,&hud));
                v.ids[i]=v.ids[i-1]=16+232;
            }
        }
    }
    scene.era=MAP_WINTER;scene.look=LOOK_SUMMER;
    v.ids[0]=16+86;
    hud.placement.x=176-32;hud.placement.y=16-32;
    assert(placement_guide(&g,&v,&hud));
    assert(!g.cells[2][2].visible && g.cells[3][3].edges==(GUIDE_BOTTOM|GUIDE_RIGHT));
    hud.placement.x+=1;assert(!placement_guide(&g,&v,&hud));
    hud.placement.x-=1;
    v.visibility_valid=0;assert(!placement_guide(&g,&v,&hud));
    v.visibility_valid=1;
    scene.look=LOOK_ORIGINAL;
    for(int era=0;era<MAP_BASES;era++){
        scene.era=era;
        assert(!placement_guide(&g,&v,&hud));
    }
    scene.era=MAP_WINTER;
    scene.look=LOOK_WINTER;
    hud.placement.cols=0;assert(!placement_guide(&g,&v,&hud));
    hud.placement.cols=5;assert(!placement_guide(&g,&v,&hud));
    puts("Placement data checks passed for all 16 footprint dimensions, map edges, gaps, fog and inactive cursors");
}

static void check_flag_clock(void){
    assert(summer_flag("art/unit/human/tower.grp:0"));
    assert(summer_flag("art/unit/orc/thall.grp:0"));
    assert(summer_flag("art/unit/orc/black.grp:0"));
    assert(!summer_flag("art/unit/human/black.grp:0"));
    assert(!summer_flag("art/unit/human/farm.grp:0"));
    assert(!summer_flag("art/unit/orc/ship1.grp:0"));
    assert(!summer_flag("art/unit/orc/thall.grp:1"));
    for(int hz=30;hz<=144;hz+=6){
        double previous=0;
        for(int i=0;i<5*hz;i++){
            grove.clock=i*1000./hz;
            assert(summer_building_phase(1,2,0)==summer_phase(1,2,.42));
            float weight;
            double sample=summer_pose(summer_building_phase(1,2,1),&weight);
            sample+=weight;
            double step=sample-previous;
            if(step<0)step+=8;
            if(i)assert(fabs(step-1000./(124*hz))<1e-6);
            previous=sample;
        }
    }
    puts("Cloth follows the Winter interval with smooth wrap. Field and crane speed unchanged");
}

int main(int argc,char **argv){
    if(argc>=2)check_transitions(argv[1]);
    if(argc>=3)check_forest(argv[2]);
    if(argc==5){
        const char *tables[]={argv[2],argv[1],argv[3],argv[4]};
        check_native_maps(tables);
    }
    static Placement p[GROVE_POSES];
    scene.era=MAP_WINTER;scene.look=LOOK_WINTER;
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
    scene.era=MAP_FOREST;scene.look=LOOK_ORIGINAL;
    grove_reset();
    assert(!grove_prepare(v));
    scene.era=MAP_WINTER;scene.look=LOOK_WINTER;
    scene.frame[86].poses=1;
    grove_reset();
    assert(!grove_prepare(v));
    puts("Winter impact checks passed");
    check_placement_guide();
    check_flag_clock();
    check_field();
    check_building_order();
    check_worker_order();
    check_summer_motion();
    check_wildlife();
    check_animal_motion();
    for(int look=1;look<LOOK_COUNT;look++)
        if(uses_native_height(terrain_styles[look].tree_height)){
            check_short_contours(look);
            check_short_canopy(look);
            check_understory(look);
            check_short_joins(look);
        }
}
