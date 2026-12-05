#pragma once
#include <stdint.h>
#include <string.h>

static inline uint32_t panel_corner(const unsigned char *p){uint32_t v;memcpy(&v,p,4);return v;}
/* Combat paints opaque modal panels over the battlefield. The corner runs
   are taken from both factions' five indexed dialog background bitmaps. */
static int native_panel_id(const unsigned char *screen,int pitch,int width,int height,int *out_w,int *out_h){
    static const struct {int w,h;uint32_t corner[4];} panels[]={
        {256,288,{0x65646364u,0x64646464u,0x60606060u,0x62616161u}},
        {256,288,{0x88878786u,0x84848384u,0x82828281u,0x81818181u}},
        {288,256,{0x65656666u,0x63636363u,0x60606060u,0x60606060u}},
        {288,256,{0x88878786u,0x89858282u,0x82828282u,0x80808080u}},
        {288,128,{0x66666767u,0x64646464u,0x61606060u,0x60616161u}},
        {288,128,{0x8ceeeeeeu,0x8c8bababu,0x80808081u,0x82828282u}},
        {352,352,{0x6a6a6a6bu,0x6b6b6c6bu,0x60606060u,0x61616262u}},
        {352,352,{0x8ceeeeeeu,0xeeeeeeeeu,0x80808081u,0x82828282u}},
        {384,256,{0x61616263u,0x64656564u,0x60626261u,0x60606060u}},
        {384,256,{0x89888887u,0x86858686u,0x82828281u,0x82828282u}},
    };
    if(!screen || pitch<width)return -1;
    for(unsigned i=0;i<sizeof(panels)/sizeof(*panels);i++){
        int w=panels[i].w,h=panels[i].h;
        int x=(width+160-w)/2,y=(height-h)/2;
        if(x<176 || y<0 || x+w>width || y+h>height)continue;
        const unsigned char *p=screen+y*pitch+x;
        const uint32_t *key=panels[i].corner;
        int hits=(panel_corner(p+pitch+4)==key[0])+(panel_corner(p+2*pitch+w-8)==key[1])+
            (panel_corner(p+(h-3)*pitch+4)==key[2])+(panel_corner(p+(h-2)*pitch+w-8)==key[3]);
        if(hits>=3){
            *out_w=w;*out_h=h;
            return (int)i;
        }
    }
    return -1;
}
