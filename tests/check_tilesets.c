/* Pure ordering checks on any platform. The optional Windows portion uses
   the real profile API in a fresh scratch directory with copied WorldHD
   assets. The directory must have no Graphics folder or game executable. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../renderer/src/forest.h"
#include "../renderer/src/terrain_sprites.h"
#ifdef _WIN32
#include "../renderer/src/terrain_preferences.h"
#endif

static void check_cycle(void){
    const int forest[]={LOOK_ORIGINAL,LOOK_SPRING,LOOK_SUMMER,LOOK_AUTUMN,LOOK_SUMMER_SHORT,LOOK_WINTER,LOOK_WINTER_SHORT};
    const int other[]={LOOK_ORIGINAL,LOOK_SPRING,LOOK_SUMMER,LOOK_AUTUMN,LOOK_WINTER,LOOK_SUMMER_SHORT,LOOK_WINTER_SHORT};
    const int winter[]={LOOK_ORIGINAL,LOOK_WINTER,LOOK_WINTER_SHORT,LOOK_SPRING,LOOK_SUMMER,LOOK_AUTUMN,LOOK_SUMMER_SHORT};
    for(int era=0;era<MAP_BASES;era++)for(int bits=0;bits<(1<<(LOOK_COUNT-1));bits++){
        const int *expected=era==MAP_WINTER?winter:era==MAP_FOREST?forest:other;
        unsigned char installed[LOOK_COUNT]={1};
        for(int i=1;i<LOOK_COUNT;i++)installed[i]=(bits>>(i-1))&1;
        int id=LOOK_ORIGINAL;
        for(int n=1;n<LOOK_COUNT;n++){
            if(!installed[expected[n]])continue;
            id=terrain_cycle(era,id,installed);
            assert(id==expected[n]);
        }
        assert(terrain_cycle(era,id,installed)==LOOK_ORIGINAL);
    }
    puts("W cycles through every installed subset once, with matching categories first");
}

static void check_aliases(void){
    char path[96],reverse[96];
    const char *examples[]={"art/unit/human/tower.grp:0","art/unit/orc/ogrecamp.grp:1",
        "art/unit/human/invent.grp:1","art/unit/other/patch.grp:0","art/unit/other/gate.grp:0",
        "art/unit/monster/sheep.grp:7","art/unit/orc/sub.grp:12","art/unit/other/fwalunit.grp:1"};
    for(unsigned n=0;n<sizeof(examples)/sizeof(*examples);n++)for(int era=0;era<MAP_BASES;era++){
        const char *name=terrain_sprite_path(examples[n],MAP_FOREST,era,path,sizeof(path));
        const char *back=terrain_sprite_path(name,era,MAP_FOREST,reverse,sizeof(reverse));
        assert(!strcmp(back,examples[n]));
    }
    assert(!strcmp(terrain_sprite_path("art/unit/orc/s_farm.grp:1",1,2,path,sizeof(path)),"art/unit/orc/l_farm.grp:1"));
    assert(!strcmp(terrain_sprite_path("art/unit/human/peon.grp:42",0,1,path,sizeof(path)),"art/unit/human/peon.grp:42"));
    assert(!strcmp(terrain_sprite_path("art/unit/other/s_blddth.grp:2",1,3,path,sizeof(path)),"art/unit/other/x_blddth.grp:2"));
    puts("Native archive aliases preserve faction, frame and shared worker names");
}

#ifdef _WIN32
#define CHECK(x) do{if(!(x)){fprintf(stderr,"Check failed on line %d (%s)\n",__LINE__,#x);return 1;}}while(0)
static int check_preferences(const char *scratch){
    CHECK(SetCurrentDirectoryA(scratch));
    CHECK(GetFileAttributesA("Warcraft II BNE.exe")==INVALID_FILE_ATTRIBUTES);
    CHECK(CreateDirectoryA("Graphics",NULL));
    terrain_init();
    CHECK(terrain_has_choices());
    for(int i=1;i<LOOK_COUNT;i++)CHECK(style_available(i));
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SPRING);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_WINTER);
    CHECK(graphics_terrain_look(MAP_WASTELAND)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(MAP_SWAMP)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(-1)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(MAP_BASES)==LOOK_ORIGINAL);
    CHECK(WritePrivateProfileStringA("Forest","Season","2",".\\Graphics\\Forest.ini"));
    FILE *legacy=fopen("Graphics/OriginalWinter.selected","wb");
    CHECK(legacy);fclose(legacy);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    terrain_next(MAP_WINTER);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_WINTER);
    terrain_next(MAP_WINTER);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_WINTER_SHORT);
    terrain_next(MAP_WINTER);terrain_next(MAP_WINTER);terrain_next(MAP_WINTER);
    terrain_next(MAP_WASTELAND);
    for(int i=0;i<4;i++)terrain_next(MAP_SWAMP);
    const int saved[]={LOOK_SUMMER,LOOK_AUTUMN,LOOK_SPRING,LOOK_WINTER};
    terrain_init();
    for(int era=0;era<MAP_BASES;era++){
        CHECK(graphics_terrain_look(era)==saved[era]);
        printf("%s maps restored %s\n",terrain_names[era],terrain_styles[saved[era]].name);
    }
    terrain_next(MAP_WINTER);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_SUMMER_SHORT);
    terrain_next(MAP_WINTER);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    graphics_terrain_unavailable(LOOK_SUMMER);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_ORIGINAL);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    CHECK(MoveFileA("WorldHD/forest/93m.dds","93m.missing"));
    terrain_init();
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_ORIGINAL);
    terrain_next(MAP_WASTELAND);
    CHECK(graphics_terrain_look(MAP_WASTELAND)==LOOK_AUTUMN);
    CHECK(MoveFileA("93m.missing","WorldHD/forest/93m.dds"));
    CHECK(WritePrivateProfileStringA("Swamp","Season","999",".\\Graphics\\Swamp.ini"));
    terrain_init();
    CHECK(graphics_terrain_look(MAP_SWAMP)==LOOK_ORIGINAL);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    graphics_terrain_observer(1);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_ORIGINAL);
    terrain_next(MAP_FOREST);
    terrain_next(MAP_WINTER);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_AUTUMN);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_WINTER);
    graphics_terrain_observer(0);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    CHECK(graphics_terrain_look(MAP_WINTER)==LOOK_ORIGINAL);
    terrain_next(MAP_SWAMP);
    graphics_terrain_observer(1);
    CHECK(graphics_terrain_look(MAP_SWAMP)==LOOK_SPRING);
    for(int i=0;i<4;i++)terrain_next(MAP_FOREST);
    terrain_init();
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_ORIGINAL);
    graphics_terrain_observer(0);
    CHECK(graphics_terrain_look(MAP_FOREST)==LOOK_SUMMER);
    puts("Saved IDs, observer inheritance and explicit Original, missing pages and recovery passed");
    return 0;
}
#endif

int main(int argc,char **argv){
    assert(!uses_native_height(TREE_HEIGHT_UNKNOWN));
    assert(uses_native_height(31) && uses_native_height(32) && !uses_native_height(33));
    assert(uses_native_height(terrain_styles[LOOK_ORIGINAL].tree_height));
    assert(uses_native_height(terrain_styles[LOOK_SUMMER_SHORT].tree_height));
    assert(!uses_native_height(terrain_styles[LOOK_SUMMER].tree_height));
    check_cycle();
    check_aliases();
#ifdef _WIN32
    if(argc==3 && !strcmp(argv[1],"--scratch"))return check_preferences(argv[2]);
#endif
    return 0;
}
