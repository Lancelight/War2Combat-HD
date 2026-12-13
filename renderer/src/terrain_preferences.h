#ifndef WAR2_TERRAIN_PREFERENCES_H
#define WAR2_TERRAIN_PREFERENCES_H
#include "forest.h"
#include <windows.h>
#include <stdio.h>

/* Only the input thread changes a preference. A failed catalog load on the
   renderer thread can retire that style without overwriting a saved ID. */
static volatile LONG terrain_choices[2][MAP_BASES],installed[LOOK_COUNT],terrain_observer;

void graphics_terrain_observer(int observing){
    InterlockedExchange(&terrain_observer,!!observing);
}

int graphics_terrain_observing(void){
    return InterlockedCompareExchange(&terrain_observer,0,0);
}

static int style_available(int look){
    return (unsigned)look<LOOK_COUNT && InterlockedCompareExchange(&installed[look],0,0);
}

static int terrain_choice(int era,int observer){
    if((unsigned)era>=MAP_BASES)return LOOK_ORIGINAL;
    int look=InterlockedCompareExchange(&terrain_choices[observer][era],0,0);
    /* Missing and unavailable observer choices follow the live player
       preference. Original (zero) is a real, independent choice. */
    if(observer && !style_available(look))
        look=InterlockedCompareExchange(&terrain_choices[0][era],0,0);
    return style_available(look)?look:LOOK_ORIGINAL;
}

int graphics_terrain_look(int era){
    return terrain_choice(era,graphics_terrain_observing());
}

void graphics_terrain_unavailable(int look){
    if(look>LOOK_ORIGINAL && look<LOOK_COUNT)InterlockedExchange(&installed[look],FALSE);
}

static int terrain_has_choices(void){
    for(int i=1;i<LOOK_COUNT;i++)if(style_available(i))return 1;
    return 0;
}

static int style_present(const TerrainStyle *style){
    const char *folder=folders[style->art+1];
    const char *files[]={style->catalog,style->sprites};
    char path[128];
    WIN32_FILE_ATTRIBUTE_DATA info;
    for(unsigned i=0;i<sizeof(files)/sizeof(*files);i++){
        snprintf(path,sizeof(path),"WorldHD/%s/%s",folder,files[i]);
        if(!GetFileAttributesExA(path,GetFileExInfoStandard,&info) || info.nFileSizeLow<=8)return 0;
    }
    /* Check additional atlas pages once at startup, never in a draw loop. */
    for(unsigned i=0;i<sizeof(style->pages)/sizeof(*style->pages);i++){
        int first=style->pages[i].first,last=style->pages[i].last;
        if(!last)continue;
        for(int page=first;page<=last;page++)for(int mask=0;mask<2;mask++){
            snprintf(path,sizeof(path),"WorldHD/%s/%d%s.dds",folder,page,mask?"m":"");
            if(!GetFileAttributesExA(path,GetFileExInfoStandard,&info) ||
               info.nFileSizeLow!=(mask?819328:1638528) || info.nFileSizeHigh)return 0;
        }
    }
    return 1;
}

static void terrain_path(char *path,size_t size,int era){
    snprintf(path,size,".\\Graphics\\%s.ini",terrain_names[era]);
}

static void terrain_init(void){
    InterlockedExchange(&installed[LOOK_ORIGINAL],TRUE);
    for(int i=1;i<LOOK_COUNT;i++)InterlockedExchange(&installed[i],style_present(&terrain_styles[i]));
    for(int era=0;era<MAP_BASES;era++){
        /* Keep Forest.ini compatible and honor the old Winter marker only
           when there is no newer choice. Other native maps start on Original. */
        char path[64];
        terrain_path(path,sizeof(path),era);
        int fallback=LOOK_ORIGINAL;
        if(era==MAP_FOREST)fallback=LOOK_SPRING;
        if(era==MAP_WINTER && GetFileAttributesA(".\\Graphics\\OriginalWinter.selected")==INVALID_FILE_ATTRIBUTES)
            fallback=LOOK_WINTER;
        unsigned id=GetPrivateProfileIntA(terrain_names[era],"Season",fallback,path);
        InterlockedExchange(&terrain_choices[0][era],id<LOOK_COUNT?id:LOOK_ORIGINAL);
        unsigned obs=GetPrivateProfileIntA(terrain_names[era],"ObserverSeason",LOOK_COUNT,path);
        InterlockedExchange(&terrain_choices[1][era],obs<LOOK_COUNT?obs:LOOK_COUNT);
    }
}

static void terrain_next(int era){
    if((unsigned)era>=MAP_BASES)return;
    unsigned char available[LOOK_COUNT];
    for(int i=0;i<LOOK_COUNT;i++)available[i]=style_available(i);
    int observer=graphics_terrain_observing();
    int current=terrain_choice(era,observer);
    int next=terrain_cycle(era,current,available);
    if(next==current)return;
    char value[16],path[64];
    terrain_path(path,sizeof(path),era);
    snprintf(value,sizeof(value),"%d",next);
    if(!WritePrivateProfileStringA(terrain_names[era],observer?"ObserverSeason":"Season",value,path))
        OutputDebugStringA("Unable to save the tileset preference for the next game.");
    InterlockedExchange(&terrain_choices[observer][era],next);
}
#endif
