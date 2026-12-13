/* Exercise the same collector used by both rendering paths. */
#include <assert.h>
#include "../renderer/src/forest.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../renderer/src/unit_draws.h"
typedef float GLfloat;
typedef int GLint;
typedef uint32_t DWORD;
typedef struct {int page,x,y;} Placement;
typedef struct {int surface_ship,w,h,crop_x,crop_y,group; Placement placements[1];} Frame;
static struct {int era,look,count;unsigned generation;Frame frame[1];} scene;
static UnitBatch units;
static int unit_frame[DRAW_TYPES][BODY_FRAMES],blast_count,blast_xy[1][2];
static int page_slot(int group,int page){return group+page;}
static DWORD GetTickCount(void){return 100;}
#define max(a,b) ((a)>(b)?(a):(b))
#include "../renderer/src/terrain_art.h"
#include "../renderer/src/coastal_effects.h"

int main(void){
    /* Each Original must clear wakes and reflected ships. Only the
       displayed look determines the water shader on a custom map. */
    const int expected[LOOK_COUNT]={WATER_ORIGINAL,0,4,0,1,WATER_SUMMER,MAP_WINTER};
    for(scene.era=0;scene.era<MAP_BASES;scene.era++){
        for(scene.look=0;scene.look<LOOK_COUNT;scene.look++){
            assert(water_material()==expected[scene.look]);
            units.valid=units.count=scene.count=1;
            scene.frame[0]=(Frame){.surface_ship=1,.w=48,.h=56};
            units.draws[0]=(UnitDraw){.subject=(void *)(uintptr_t)7,.hp=55};
            collect_coastal_effects();
            assert(ship_count==(scene.look!=LOOK_ORIGINAL));
        }
    }
    scene.era=MAP_WINTER;
    scene.look=LOOK_WINTER;
    scene.count=1;
    scene.frame[0]=(Frame){.surface_ship=1,.w=48,.h=56};
    units.valid=units.count=1;
    units.draws[0]=(UnitDraw){.subject=(void *)(uintptr_t)7,.hp=55};
    collect_coastal_effects();
    assert(ship_count==1 && fleet[0].identity==7);
    scene.look=LOOK_ORIGINAL;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].identity);
    scene.look=LOOK_WINTER;
    units.draws[0].hp=0;
    collect_coastal_effects();
    units.count=0;
    scene.generation++;
    collect_coastal_effects();
    assert(ship_count==1 && fleet[0].sank);
    scene.look=LOOK_ORIGINAL;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].sank);
    scene.look=LOOK_WINTER;
    collect_coastal_effects();
    assert(!ship_count);
    scene.look=LOOK_ORIGINAL;
    scene.era=0;
    units.count=1;
    collect_coastal_effects();
    assert(!ship_count);
    scene.look=LOOK_SUMMER;
    collect_coastal_effects();
    assert(ship_count==1);
    units.count=0;
    scene.generation++;
    collect_coastal_effects();
    assert(ship_count==1 && fleet[0].sank);
    scene.look=LOOK_WINTER;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].identity);
    units.count=1;
    units.valid=0;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].identity);
}
