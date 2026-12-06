#pragma once
#include <stdint.h>
#include <string.h>

static inline uint32_t panel_corner(const unsigned char *p){uint32_t v;memcpy(&v,p,4);return v;}
/* Combat paints opaque modal panels over the battlefield. The corner runs
   are taken from both factions' five indexed dialog background bitmaps. */
static int native_panel_id(const unsigned char *screen,int pitch,int width,int height,int *out_w,int *out_h,int *out_y){
    static const struct {int art_id,w,h,y_offset;uint32_t corner[4];} panels[]={
        {0,256,288,0,{0x65646364u,0x64646464u,0x60606060u,0x62616161u}},
        {1,256,288,0,{0x88878786u,0x84848384u,0x82828281u,0x81818181u}},
        {2,288,256,0,{0x65656666u,0x63636363u,0x60606060u,0x60606060u}},
        {3,288,256,0,{0x88878786u,0x89858282u,0x82828282u,0x80808080u}},
        {4,288,128,0,{0x66666767u,0x64646464u,0x61606060u,0x60616161u}},
        {5,288,128,0,{0x8ceeeeeeu,0x8c8bababu,0x80808081u,0x82828282u}},
        {6,352,352,0,{0x6a6a6a6bu,0x6b6b6c6bu,0x60606060u,0x61616262u}},
        {7,352,352,0,{0x8ceeeeeeu,0xeeeeeeeeu,0x80808081u,0x82828282u}},
        {8,384,256,0,{0x61616263u,0x64656564u,0x60626261u,0x60606060u}},
        {9,384,256,0,{0x89888887u,0x86858686u,0x82828281u,0x82828282u}},
        /* Select Message Recipients paints the upper left of the 352 square
           panel into a smaller rectangle above the battlefield center. */
        {6,320,288,-20,{0x6a6a6a6bu,0x6b6c6b6cu,0x62626264u,0x65656565u}},
        {7,320,288,-20,{0x8ceeeeeeu,0x8b8b8b8bu,0x85858584u,0x84848484u}},
    };
    if(!screen || pitch<width)return -1;
    for(unsigned i=0;i<sizeof(panels)/sizeof(*panels);i++){
        int w=panels[i].w,h=panels[i].h;
        int x=(width+160-w)/2,y=(height-h)/2+panels[i].y_offset;
        if(x<176 || y<0 || x+w>width || y+h>height)continue;
        const unsigned char *p=screen+y*pitch+x;
        const uint32_t *key=panels[i].corner;
        int hits=(panel_corner(p+pitch+4)==key[0])+(panel_corner(p+2*pitch+w-8)==key[1])+
            (panel_corner(p+(h-3)*pitch+4)==key[2])+(panel_corner(p+(h-2)*pitch+w-8)==key[3]);
        if(hits>=3){
            *out_w=w;*out_h=h;
            if(out_y)*out_y=y;
            return panels[i].art_id;
        }
    }
    return -1;
}
