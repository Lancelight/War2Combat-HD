#include "forest_tiles.h"

/* Display art can come from a different family than Combat's native map.
   Keep the native era for inputs, saved preferences and the Classic view. */
static int original_terrain(void){return scene.look==LOOK_ORIGINAL;}
static int art_base(void){return terrain_art_base(scene.era,scene.look);}
static int leafy_forest(void){return !original_terrain() && art_base()==MAP_FOREST;}

/* The Short catalogs share the terrain and supply their own crowns and shadows. */
static int native_tree_height(void){return uses_native_height(terrain_styles[scene.look].tree_height);}
static int summer_art(void){return scene.look==LOOK_SUMMER || scene.look==LOOK_SUMMER_SHORT;}

enum { WATER_ORIGINAL=-1, WATER_SUMMER=4 };
static int water_material(void){
    if(original_terrain())return WATER_ORIGINAL;
    return summer_art()?WATER_SUMMER:art_base();
}

/* The camera, minimap, wildlife and construction guides all call this
   decoder. Translation never changes the tile word stored by Combat. */
static int art_tile(unsigned cell){
    unsigned id=(cell&2047)-16;
    if((unsigned)scene.era>=MAP_BASES || id>=terrain_counts[scene.era])return -1;
    int target=art_base();
    if(target==scene.era)return (int)id;
    if(target==MAP_FOREST)return to_forest[scene.era][id];
    if(target==MAP_WINTER)return to_winter[scene.era][id];
    return -1;
}

/* Only the Summer buildings with cloth rigs use the faster clock.
   Resolve these once during indexing, outside the per frame draw loop. */
static int summer_flag(const char *name){
    static const char *const flags[]={
        "human/castle.grp:0","human/tower.grp:0","human/towera.grp:0","human/towerc.grp:0",
        "orc/black.grp:0","orc/barr.grp:0","orc/thall.grp:0","orc/tower.grp:0","orc/towera.grp:0","orc/towerc.grp:0"
    };
    if(strncmp(name,"art/unit/",9))return 0;
    for(unsigned i=0;i<sizeof(flags)/sizeof(*flags);i++)
        if(!strcmp(name+9,flags[i]))return 1;
    return 0;
}
