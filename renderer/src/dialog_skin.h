/* Dialog maps are independent of the battlefield cache. A changed native panel
   updates its labels and controls even when world_update skips the world scan. */
#define PANEL_W 384
#define PANEL_H 352
static struct {
    HudGlyph glyphs[96];
    int count,ready,last;
    GLint uniform;
    Byte original[10][PANEL_H*PANEL_W],previous[PANEL_H][PANEL_W];
    uint32_t map[2][PANEL_H][PANEL_W];
} dialog_skin;
static const int panel_sizes[][2]={{256,288},{288,256},{288,128},{352,352},{384,256}};

static void init_dialog_skin(GLuint program){
    memset(&dialog_skin,0,sizeof(dialog_skin));
    FILE *f=fopen("WorldHD/dialog-panels.idx","rb");
    if(!f)return;
    int ok=1;
    for(int i=0;i<10;i++){
        size_t n=panel_sizes[i/2][0]*panel_sizes[i/2][1];
        if(fread(dialog_skin.original[i],1,n,f)!=n){ok=0;break;}
    }
    fclose(f);
    if(!ok)return;
    Byte *pixels=NULL;unsigned w=0,h=0;
    if(lodepng_decode32_file(&pixels,&w,&h,"WorldHD/dialog-skin.png") || w!=2048 || h!=2048){free(pixels);return;}
    texture_params(8,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    free(pixels);
    glUniform1i(glGetUniformLocation(program,"DialogArt"),14);
    texture_params(9,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,PANEL_W,2*PANEL_H,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glUniform1i(glGetUniformLocation(program,"DialogMap"),15);
    dialog_skin.uniform=glGetUniformLocation(program,"DialogFaction");
    dialog_skin.count=read_glyphs("WorldHD/dialog-font.bin",dialog_skin.glyphs,96);
    dialog_skin.ready=1;
}

static void map_dialog_buttons(const Byte *src,int pitch,int w,int h){
    for(int y=1;y+18<h;y++){
        const Byte *row=src+y*pitch;
        for(int x=1;x<w-1;){
            if(row[x]!=239){x++;continue;}
            int left=x;
            while(x<w && row[x]==239)x++;
            int width=x-left;
            if(width<32 || width>253 || x>=w)continue;
            /* Messages and Allies use the short version of the beveled button. */
            int height=18;
            if(memcmp(row+left,row+17*pitch+left,width)){
                height=26;
                if(y+height>=h || memcmp(row+left,row+25*pitch+left,width))continue;
            }
            /* The opposite bevels trade the light and dark shades on mouse down. */
            int top=row[pitch+left+2],bottom=row[(height-2)*pitch+left+2];
            if(row[(height/2)*pitch+left]!=239 || row[(height/2)*pitch+x-1]!=239)continue;
            int state=top<bottom?4:(row[-pitch+left]==251?3:2);
            int orc=scene.dialog_id&1;
            for(int j=-1;j<=height;j++)for(int k=-1;k<=width;k++){
                int value=row[j*pitch+left+k];
                int glyph=dialog_skin.map[1][y+j][left+k]!=0;
                if(j>=3 && j<=height-4 && k>=3 && k<width-3 && !glyph && !((orc && ((value&~7)==160 || value==211)) || (!orc && (value&~7)==176)))continue;
                dialog_skin.map[0][y+j][left+k]=(k+1)|(((j+1)*27/(height+1))<<8)|((width+2)<<16)|((uint32_t)state<<24);
            }
        }
    }
}

/* These are the native Speed Settings track bounds in the 256 by 288 panel.
   Only replace a control after both borders and the movable thumb agree. */
static void map_speed_sliders(const Byte *src,int pitch,int w,int h){
    if(w!=256 || h!=288)return;
    for(int y=61;y<=197;y+=68){
        const Byte *row=src+y*pitch;
        int center=0,gold=0,matched=1;
        for(int x=47;x<=220;x++){
            if(row[x]!=239 || row[16*pitch+x]!=239){matched=0;break;}
            Byte v=row[pitch+x];
            if(v>=192 && v<=200){center+=x;gold++;}
        }
        if(!matched || gold!=5)continue;
        center/=gold;
        for(int j=0;j<17;j++)for(int x=29;x<=238;x++){
            int start=47,width=174,state=5;
            if(x<=45 || x>=222){
                int right=x>=222;
                start=right?222:29;width=17;
                state=7+right+(row[pitch+start+2]<row[15*pitch+start+2]?2:0);
            }else if(x==46 || x==221)continue;
            else if(abs(x-center)<=8){start=center-8;width=17;state=6;}
            dialog_skin.map[0][y+j][x]=(x-start)|(j<<8)|(width<<16)|((uint32_t)state<<24);
            dialog_skin.map[1][y+j][x]=0;
        }
    }
}

static void update_dialog_skin(const Byte *src,int pitch){
    if(!dialog_skin.ready || !scene.dialog_w)return;
    int id=scene.dialog_id,w=scene.dialog_w,h=scene.dialog_h;
    src+=scene.dialog_y*pitch+scene.dialog_x;
    int changed=dialog_skin.last!=id+1;
    for(int y=0;y<h;y++){
        if(!memcmp(dialog_skin.previous[y],src+y*pitch,w))continue;
        memcpy(dialog_skin.previous[y],src+y*pitch,w);
        changed=1;
    }
    if(!changed)return;
    dialog_skin.last=id+1;
    memset(dialog_skin.map,0,sizeof(dialog_skin.map));
    /* Match each band of text separately so large save lists stay within the
       matcher's face sample budget. Leave unmatched native ink visible. */
    for(int y=0;y<h;){
        while(y<h && !memchr(src+y*pitch,246,w) && !memchr(src+y*pitch,199,w) && !memchr(src+y*pitch,200,w))y++;
        int top=y;
        while(y<h && (memchr(src+y*pitch,246,w) || memchr(src+y*pitch,199,w) || memchr(src+y*pitch,200,w)))y++;
        if(y>top){
            map_glyph_line(src,pitch,0,w,max(0,top-3),min(h,y+4),0,
            &dialog_skin.map[1][0][0],PANEL_W,dialog_skin.glyphs,dialog_skin.count,1);
            map_glyph_line(src,pitch,0,w,max(0,top-3),min(h,y+4),6,
                &dialog_skin.map[1][0][0],PANEL_W,hud_glyphs,hud_glyph_count,1);
        }
    }
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        if(src[y*pitch+x]==dialog_skin.original[id][y*panel_sizes[id/2][0]+x] || dialog_skin.map[1][y][x])
            dialog_skin.map[0][y][x]=1u<<24;
    }
    map_dialog_buttons(src,pitch,w,h);
    map_speed_sliders(src,pitch,w,h);
    glActiveTexture(GL_TEXTURE0+15);glBindTexture(GL_TEXTURE_2D,scene.textures[9]);
    for(int i=0;i<2;i++)
        glTexSubImage2D(GL_TEXTURE_2D,0,0,i*PANEL_H,PANEL_W,h,GL_RGBA,GL_UNSIGNED_BYTE,dialog_skin.map[i]);
    glActiveTexture(GL_TEXTURE0);
}
