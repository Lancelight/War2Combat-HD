/* Decode a BC1 or BC3 page when the device cannot hold the full HD atlas.
   Each native 256 pixel page retains its original normalized coordinates. */
static DWORD color565(unsigned value){
    unsigned r=value>>11,g=(value>>5)&63,b=value&31;
    return ((r<<3|r>>2)<<16)|((g<<2|g>>4)<<8)|(b<<3|b>>2);
}
static DWORD average_rgb(DWORD first,DWORD second,unsigned weight,unsigned divisor){
    DWORD result=0;
    for(unsigned shift=0;shift<=16;shift+=8){
        unsigned a=(first>>shift)&255,b=(second>>shift)&255;
        result|=((weight*a+(divisor-weight)*b)/divisor)<<shift;
    }
    return result;
}
static DWORD block_pixel(const BYTE *block,int index,BOOL bc3){
    const BYTE *color=block+(bc3?8:0);
    unsigned a=color[0]+256*color[1],b=color[2]+256*color[3];
    DWORD c0=color565(a),c1=color565(b),rgb;
    unsigned selector=(color[4+index/4]>>(2*(index%4)))&3;
    unsigned alpha=255;
    if(selector==0)rgb=c0;
    else if(selector==1)rgb=c1;
    else if(bc3 || a>b)rgb=average_rgb(c0,c1,4-selector,3);
    else if(selector==2)rgb=average_rgb(c0,c1,1,2);
    else{rgb=0;alpha=0;}
    if(bc3){
        unsigned offset=3*index,byte=2+offset/8;
        unsigned code=((block[byte]|((unsigned)block[byte+1]<<8))>>(offset%8))&7;
        unsigned x=block[0],y=block[1];
        if(code<2)alpha=block[code];
        else if(x>y)alpha=((8-code)*x+(code-1)*y)/7;
        else if(code<6)alpha=((6-code)*x+(code-1)*y)/5;
        else alpha=code==6?0:255;
    }
    return rgb|(alpha<<24);
}
static void scale_blocks(const BYTE *source,int width,int height,BOOL bc3,D3DLOCKED_RECT *dest,int w,int h){
    int stride=(width+3)/4,bytes=bc3?16:8;
    for(int y=0;y<h;y++){
        DWORD *row=(DWORD*)((BYTE*)dest->pBits+y*dest->Pitch);
        int sy=(2*y+1)*height/(2*h);
        for(int x=0;x<w;x++){
            int sx=(2*x+1)*width/(2*w);
            const BYTE *block=source+bytes*((sy/4)*stride+sx/4);
            row[x]=block_pixel(block,(sy%4)*4+sx%4,bc3);
        }
    }
}
