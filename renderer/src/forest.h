#ifndef WAR2_TERRAIN_LOOKS_H
#define WAR2_TERRAIN_LOOKS_H
#include <stddef.h>

/* ERA and ERAX numbers are the game's map settings. The archive names of
   Wasteland and Swamp are swamp and xswamp respectively. */
enum TerrainBase { MAP_FOREST, MAP_WINTER, MAP_WASTELAND, MAP_SWAMP, MAP_BASES };
static const char *const terrain_names[MAP_BASES]={"Forest","Winter","Wasteland","Swamp"};

static const char *const folders[MAP_BASES+1]={"common","forest","winter","swamp","xswamp"};

/* One list for every map. IDs are persistent, never menu positions. Category
   is the preferred map type. Artwork can use a different tile vocabulary.
   Keep the existing numeric IDs when adding or regrouping looks. */
enum TerrainLook { LOOK_ORIGINAL=0, LOOK_SPRING=1, LOOK_SUMMER=2, LOOK_AUTUMN=3, LOOK_WINTER=4, LOOK_SUMMER_SHORT=5, LOOK_WINTER_SHORT=6, LOOK_COUNT };
/* Use the tallest painted tree in logical pixels, excluding transparent
   padding. Catalogs without measurements may declare native height.
   Unknown custom artwork keeps the placement aid. */
enum { TREE_HEIGHT_UNKNOWN=0, TREE_HEIGHT_ORIGINAL=32 };
typedef struct {
    const char *name;
    int category,art;
    const char *catalog,*sprites;
    struct {int first,last;} pages[2];
    unsigned tree_height;
} TerrainStyle;
static const TerrainStyle terrain_styles[LOOK_COUNT]={
    [LOOK_ORIGINAL]={"Original", -1,-1,"records.bin","sprite-modes.bin",{{0,0}},TREE_HEIGHT_ORIGINAL},
    [LOOK_SPRING]={"Spring",MAP_FOREST,MAP_FOREST,"spring/records.bin","sprite-modes.bin",{{50,59}},46},
    [LOOK_SUMMER]={"Summer",MAP_FOREST,MAP_FOREST,"summer/records.bin","summer/sprite-modes.bin",{{61,71},{82,99}},46},
    [LOOK_AUTUMN]={"Autumn",MAP_FOREST,MAP_FOREST,"autumn/records.bin","sprite-modes.bin",{{72,81}},46},
    [LOOK_WINTER]={"Winter",MAP_WINTER,MAP_WINTER,"records.bin","sprite-modes.bin",{{63,126}},TREE_HEIGHT_UNKNOWN},
    [LOOK_SUMMER_SHORT]={"Summer Short",MAP_FOREST,MAP_FOREST,"summer/short.bin","summer/sprite-modes.bin",{{61,71},{82,103}},TREE_HEIGHT_ORIGINAL},
    [LOOK_WINTER_SHORT]={"Winter Short",MAP_WINTER,MAP_WINTER,"short.bin","sprite-modes.bin",{{63,133}},TREE_HEIGHT_ORIGINAL}
};

static inline int uses_native_height(unsigned height){
    return height!=TREE_HEIGHT_UNKNOWN && height<=TREE_HEIGHT_ORIGINAL;
}

static inline int terrain_art_base(int era,int look){
    return look==LOOK_ORIGINAL?era:terrain_styles[look].art;
}

/* A stable partition leaves the native Original first, then the matching
   category, then all other installed choices in master list order. */
static inline int terrain_cycle(int era,int current,const unsigned char available[LOOK_COUNT]){
    int order[LOOK_COUNT]={LOOK_ORIGINAL},count=1;
    for(int priority=1;priority>=0;priority--)
        for(int i=1;i<LOOK_COUNT;i++)
            if(available[i] && (terrain_styles[i].category==era)==priority)
                order[count++]=i;
    for(int i=0;i<count;i++)if(order[i]==current)return order[(i+1)%count];
    return LOOK_ORIGINAL;
}

void graphics_terrain_observer(int observing);
int graphics_terrain_observing(void);
int graphics_terrain_look(int era);
void graphics_terrain_unavailable(int look);
#endif
