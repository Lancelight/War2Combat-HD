/* Match the indexed Combat text before drawing the corresponding Remaster glyph. */
typedef struct { Byte w,h,u,v,x,y,top,advance,pixels[256]; } HudGlyph;
static HudGlyph hud_glyphs[192];
static int hud_glyph_count;
static int read_glyphs(const char *path,HudGlyph *glyphs,int capacity){
    FILE *f=fopen(path,"rb");
    if(!f)return 0;
    char magic[8];
    int count=0;
    if(fread(magic,8,1,f)==1 && !memcmp(magic,"W2FN0002",8))count=read_u16(f);
    int ok=count>0 && count<=capacity;
    for(int i=0;ok && i<count;i++){
        HudGlyph *g=&glyphs[i];
        ok=fread(g,8,1,f)==1 && g->w && g->h && g->w<=16 && g->h<=16 &&
           g->advance>0 && g->advance<=16 && g->top<16 && g->x<g->w && g->y<g->h && fread(g->pixels,g->w,g->h,f)==g->h;
    }
    fclose(f);
    return ok?count:0;
}
static int read_hud_glyphs(void){return read_glyphs("WorldHD/hud-font.bin",hud_glyphs,192);}
typedef struct {const HudGlyph *glyph;int x,y,baseline,gold;} HudLetter;
static int compare_letters(const void *a,const void *b){
    const HudLetter *l=a,*r=b;
    return l->baseline!=r->baseline?l->baseline-r->baseline:l->x-r->x;
}
static void map_glyph_line(const Byte *screen,int pitch,int left,int right,int top,int bottom,int backdrop,uint32_t *layer,int stride,const HudGlyph *glyphs,int glyph_count,int dialog){
    static const Byte palette[2][6]={{0,246,246,0,104,239},{0,200,199,0,192,239}};
    /* Resolve whole letters before punctuation that also occurs inside them. */
    typedef struct { unsigned short x,y; Byte gold; } FacePixel;
    FacePixel faces[4096];
    unsigned count=0;
    HudLetter letters[512];int used=0;
    for(int y=top;y<bottom;y++)for(int x=left;x<right;x++){
        Byte seen=screen[y*pitch+x];
        if(seen!=246 && seen!=199 && seen!=200)continue;
        if(count>=sizeof(faces)/sizeof(*faces))return;
        faces[count++]=(FacePixel){x,y,seen!=246};
    }
    for(int i=0;i<glyph_count;i++){
        const HudGlyph *g=&glyphs[i];
        int code=(g->v/16*16+g->u/16)%96+32;
        if((backdrop==2 || backdrop==3) && (code<'0' || code>'9') && code!='/')continue;
        for(unsigned n=0;n<count;n++){
            int x=faces[n].x,y=faces[n].y,gold=faces[n].gold;
            if(((layer[y*stride+x]>>16)&255)==254)continue;
            int xx=x-g->x,yy=y-g->y;
            if(g->v>=96 && (dialog || !(xx<60 && yy>=216 && yy<229)))continue;
            if(xx<left || xx+g->w>right || yy<top || yy+g->h>bottom)continue;
            int ok=1;
            for(int j=0;j<g->h && ok;j++)for(int k=0;k<g->w;k++){
                Byte p=g->pixels[j*g->w+k];
                if(p && (p>=6 || screen[(yy+j)*pitch+xx+k]!=(dialog && p==3?(gold?197:108):palette[gold][p]) ||
                   ((layer[(yy+j)*stride+xx+k]>>16)&255)==254)){ok=0;break;}
            }
            if(!ok || used==512)continue;
            letters[used++]=(HudLetter){g,xx,yy,yy-g->top,gold};
            for(int j=0;j<g->h;j++)for(int k=0;k<g->w;k++){
                uint32_t *dest=&layer[(yy+j)*stride+xx+k];
                if(((*dest>>16)&255)==254)continue;
                /* The first atlas cell is empty and clears the old glyph. */
                *dest=(254u<<16)|((uint32_t)(backdrop*2+gold)<<24);
            }
        }
    }

    qsort(letters,used,sizeof(*letters),compare_letters);
    for(int start=0;start<used;){
        int end=start+1,width=letters[start].glyph->advance;
        while(end<used){
            const HudLetter *last=&letters[end-1],*next=&letters[end];
            int gap=next->x-last->x-last->glyph->w;
            if(next->baseline!=last->baseline || gap>5 || gap< -2)break;
            width+=next->glyph->advance+(gap>=2?3:0);end++;
        }
        int old_right=letters[end-1].x+letters[end-1].glyph->w;
        int pen=backdrop==2?letters[start].x:(letters[start].x+old_right-width)/2;
        pen=max(left,min(pen,right-width));
        for(int i=start;i<end;i++){
            HudLetter item=letters[i];
            const HudGlyph *g=item.glyph;
            if(i>start && item.x-letters[i-1].x-letters[i-1].glyph->w>=2)pen+=3;
            for(int j=0;j<16;j++){
                int y=item.baseline+j;
                if(y<top || y>=bottom)continue;
                for(int k=0;k<g->advance;k++){
                    int x=pen+k;
                    if(x<left || x>=right)continue;
                    layer[y*stride+x]=(g->u+k)|((g->v+j)<<8)|(254u<<16)|
                        ((uint32_t)(backdrop*2+item.gold)<<24);
                }
            }
            pen+=g->advance;
        }
        start=end;
    }
}

static void map_hud_line(const Byte *screen,int pitch,int left,int right,int top,int bottom,int backdrop){
    map_glyph_line(screen,pitch,left,right,top,bottom,backdrop,scene.units,scene.w,hud_glyphs,hud_glyph_count,0);
}

/* The English construction and training bars share a centered "% Complete"
   bitmap. Check its face pixels before replacing it so other labels pass through. */
static void map_progress_label(const Byte *screen,int pitch,int gold){
    uint32_t hash=2166136261u;
    for(int y=313;y<327;y++)for(int x=12;x<165;x++){
        Byte index=screen[y*pitch+x];
        hash=(hash^(unsigned)(index==246 || index==199 || index==200))*16777619u;
    }
    if(hash!=0xc9fe0b5eu)return;
    const char label[]="% Complete";
    const HudGlyph *letters[sizeof(label)]={0};
    int width=0;
    for(unsigned i=0;label[i];i++){
        if(label[i]==' '){width+=3;continue;}
        int slot=label[i]-32;
        for(int n=0;n<hud_glyph_count;n++)
            if(hud_glyphs[n].v/16*16+hud_glyphs[n].u/16==slot){
                letters[i]=&hud_glyphs[n];break;
            }
        if(!letters[i])return;
        width+=letters[i]->advance;
    }
    for(int x=12;x<165;x++){
        int filled=0;
        for(int y=313;y<327;y++)filled|=screen[y*pitch+x]==149;
        for(int y=313;y<327;y++){
            int idx=y*scene.w+x;
            scene.land[idx]=filled?149:(y<320?98:101);
            scene.units[idx]=(249u<<16)|scene.land[idx];
        }
    }
    int pen=(12+165-width)/2;
    for(unsigned i=0;label[i];i++){
        const HudGlyph *g=letters[i];
        if(!g){pen+=3;continue;}
        for(int y=313;y<327;y++)for(int x=0;x<g->advance;x++)
            scene.units[y*scene.w+pen+x]=(g->u+x)|((g->v+y-313)<<8)|(254u<<16)|((uint32_t)(10+gold)<<24);
        pen+=g->advance;
    }
}
