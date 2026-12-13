#ifndef WAR2_TERRAIN_SPRITES_H
#define WAR2_TERRAIN_SPRITES_H
#include <string.h>
#include <stdio.h>
#include "forest.h"

/* One column per native archive, never one table per selectable look.
   Shared GRPs (including workers) keep their original body and pose.
   The directory and frame suffix are preserved on both factions. */
static const char *terrain_sprite_path(const char *name,int art,int native,char *path,size_t size){
#define BUILDING(s) {s,"s_" s,s,"x_" s}
#define LANDMARK(s) {s,"s_" s,"l_" s,"x_" s}
    static const char *const leaf_names[][MAP_BASES]={
        BUILDING("aviary"),BUILDING("barr"),BUILDING("black"),BUILDING("castle"),
        BUILDING("church"),BUILDING("dtower"),BUILDING("found2"),BUILDING("keep"),
        BUILDING("ref1"),BUILDING("ref2"),BUILDING("roost"),BUILDING("ship1"),
        BUILDING("ship2"),BUILDING("stable"),BUILDING("temple"),BUILDING("thall"),
        BUILDING("tower"),BUILDING("towera"),BUILDING("towerc"),BUILDING("wtower"),
        LANDMARK("farm"),LANDMARK("lmill"),LANDMARK("oplat1"),LANDMARK("oplat2"),
        LANDMARK("dwall"),LANDMARK("gate"),LANDMARK("mine"),
        {"invent","s_inv","invent","x_inv"},{"blakrock","s_blakrk","blakrock","x_blakrk"},
        {"ogrecamp","s_ogre","ogrecamp","x_ogre"},{"sub","sub","l_sub","x_sub"},
        {"build_1","s_build1","build_1","build_1"},{"fbldwall","ibldwall","sbldwall","sbldwall"},
        {"fwalunit","iwalunit","swalunit","swalunit"},{"patch","patch","l_patch","x_patch"},
        {"vcircle","vcircle","vcircle","x_vcir"},{"sheep","seal","boar","hellhog"},
        {"bldgdth","s_blddth","l_blddth","x_blddth"},{"rock","s_rock","rock","x_rock"}
    };
#undef LANDMARK
#undef BUILDING
    if(art==native || (unsigned)art>=MAP_BASES || (unsigned)native>=MAP_BASES)return name;
    const char *leaf=strrchr(name,'/');
    if(!leaf)return name;
    leaf++;
    const char *dot=strstr(leaf,".grp:");
    if(!dot)return name;
    for(unsigned i=0;i<sizeof(leaf_names)/sizeof(*leaf_names);i++){
        const char *src=leaf_names[i][art],*dst=leaf_names[i][native];
        if(strlen(src)!=(size_t)(dot-leaf) || memcmp(src,leaf,dot-leaf))continue;
        if(!strcmp(src,dst))return name;
        int n=snprintf(path,size,"%.*s%s%s",(int)(leaf-name),name,dst,dot);
        return n>0 && (size_t)n<size?path:name;
    }
    return name;
}
#endif
