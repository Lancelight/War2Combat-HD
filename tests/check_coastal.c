/* Exercise the same collector used by both rendering paths. */
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../renderer/src/unit_draws.h"
typedef float GLfloat;
typedef int GLint;
typedef uint32_t DWORD;
typedef struct {int page,x,y;} Placement;
typedef struct {int surface_ship,w,h,crop_x,crop_y,group; Placement placements[1];} Frame;
static struct {int era,original_winter,count;unsigned generation;Frame frame[1];} scene;
static UnitBatch units;
static int unit_frame[DRAW_TYPES][BODY_FRAMES],blast_count,blast_xy[1][2];
static int page_slot(int group,int page){return group+page;}
static DWORD GetTickCount(void){return 100;}
#define max(a,b) ((a)>(b)?(a):(b))
#include "../renderer/src/coastal_effects.h"

int main(void){
    scene.era=1;
    scene.count=1;
    scene.frame[0]=(Frame){.surface_ship=1,.w=48,.h=56};
    units.valid=units.count=1;
    units.draws[0]=(UnitDraw){.subject=(void *)(uintptr_t)7,.hp=55};
    collect_coastal_effects();
    assert(ship_count==1 && fleet[0].identity==7);
    scene.original_winter=1;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].identity);
    scene.original_winter=0;
    units.draws[0].hp=0;
    collect_coastal_effects();
    units.count=0;
    scene.generation++;
    collect_coastal_effects();
    assert(ship_count==1 && fleet[0].sank);
    scene.original_winter=1;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].sank);
    scene.original_winter=0;
    collect_coastal_effects();
    assert(!ship_count);
    scene.original_winter=1;
    scene.era=0;
    units.count=1;
    collect_coastal_effects();
    assert(ship_count==1);
    units.valid=0;
    collect_coastal_effects();
    assert(!ship_count && !fleet[0].identity);
}
