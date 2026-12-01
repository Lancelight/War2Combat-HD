/* Optional display pass for the Warcraft II Combat footman test. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "opengl_utils.h"
#include "lodepng.h"

#define SIDE 72
#define VARIANTS 120
#define KEYS 3
typedef struct { unsigned char key[4], x, y; } Anchor;
typedef struct { Anchor anchors[KEYS]; unsigned char pixels[SIDE][SIDE]; } Frame;
static Frame frames[VARIANTS];
static int heads[65536], next_key[VARIANTS*KEYS];
static uint32_t *mapping;
static int width, height;
static GLuint textures[4];
static unsigned char hud[464][176];
static int hud_ready;
static int reported;
static int toggle_down;
static int enabled = 1;
static GLint enabled_loc;

static void note(const char *s)
{
    FILE *f=fopen("FootmanHD/display.log","a");
    if(f){fprintf(f,"%s\n",s);fclose(f);}
}

static void setup_texture(GLuint id,int unit,int filter)
{
    glActiveTexture(GL_TEXTURE0+unit);
    glBindTexture(GL_TEXTURE_2D,id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}

void footman_close(void)
{
    if(textures[0]) glDeleteTextures(4,textures);
    memset(textures,0,sizeof(textures));
    hud_ready=0;
    free(mapping);
    mapping=NULL;
}

void footman_init(GLuint program,int w,int h)
{
    if(!program || glGetUniformLocation(program,"FootmanMap")<0) return;
    FILE *f=fopen("FootmanHD/frames.bin","rb");
    if(!f) return;
    int ok=fread(frames,sizeof(frames),1,f)==1;
    fclose(f);
    if(!ok || w<1 || h<1) return;
    width=w;height=h;
    mapping=calloc((size_t)w*h,sizeof(*mapping));
    if(!mapping) return;
    memset(heads,-1,sizeof(heads));
    for(int i=0;i<VARIANTS*KEYS;i++){
        Anchor *a=&frames[i/KEYS].anchors[i%KEYS];
        int hash=a->key[0]*256+a->key[1];
        next_key[i]=heads[hash]; heads[hash]=i;
    }
    glGenTextures(4,textures);
    glUseProgram(program);
    setup_texture(textures[0],2,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,mapping);
    glUniform1i(glGetUniformLocation(program,"FootmanMap"),2);
    const char *files[]={"FootmanHD/sprites.png","FootmanHD/masks.png"};
    const char *names[]={"FootmanArt","FootmanTeam"};
    for(int i=0;i<2;i++){
        unsigned char *data=NULL;
        unsigned aw=0,ah=0;
        unsigned err=lodepng_decode_file(&data,&aw,&ah,files[i],i?LCT_GREY:LCT_RGBA,8);
        if(err || aw!=4864 || ah!=4864){
            free(data);footman_close();glActiveTexture(GL_TEXTURE0);
            note("Could not load HD atlas");return;
        }
        setup_texture(textures[i+1],3+i,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,i?GL_R8:GL_RGBA8,aw,ah,0,i?GL_RED:GL_RGBA,GL_UNSIGNED_BYTE,data);
        free(data);
        glUniform1i(glGetUniformLocation(program,names[i]),3+i);
    }
    FILE *ref=fopen("FootmanHD/sidebar.idx","rb");
    if(ref){
        unsigned char *data=NULL;
        unsigned sw=0,sh=0;
        if(fread(hud,sizeof(hud),1,ref)==1 &&
           !lodepng_decode32_file(&data,&sw,&sh,"FootmanHD/sidebar.png") && sw==855 && sh==2160){
            setup_texture(textures[3],5,GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,sw,sh,0,GL_RGBA,GL_UNSIGNED_BYTE,data);
            glUniform1i(glGetUniformLocation(program,"HumanSidebar"),5);
            hud_ready=1;
        }
        free(data);fclose(ref);
    }
    enabled_loc=glGetUniformLocation(program,"FootmanEnabled");
    glUniform1i(enabled_loc,1);
    glActiveTexture(GL_TEXTURE0);
    reported=0;
    note("HD atlas and OpenGL display pass initialized");
}

static int record_unit(const unsigned char *screen,int pitch,int left,int top,int variant)
{
    const Frame *fr=&frames[variant];
    int x0=max(0,176-left),x1=min(SIDE,width-15-left);
    int y0=max(0,16-top),y1=min(SIDE,height-16-top);
    int total=0,agree=0,votes[8]={0};
    for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){
        int expected=fr->pixels[y][x];
        if(!expected)continue;
        int seen=screen[(y+top)*pitch+x+left];
        if(expected>=208 && expected<=211){
            int delta=seen-expected;
            if(delta>=0 && delta<32 && !(delta&3))votes[delta/4]++;
        }else {total++;agree+=(seen==expected);}
    }
    if(agree<12 || agree*3<total*2)return 0;
    int team=0;
    for(int i=1;i<8;i++) if(votes[i]>votes[team])team=i;
    for(int y=y0;y<y1;y++) for(int x=x0;x<x1;x++){
        int expected=fr->pixels[y][x];
        if(!expected) continue;
        if(expected>=208 && expected<=211)expected+=team*4;
        if(screen[(top+y)*pitch+left+x]!=expected)continue;
        mapping[(top+y)*width+left+x]=(variant+1)|(x<<8)|(y<<16)|((uint32_t)team<<24);
    }
    return 1;
}

void footman_update_scene(const unsigned char *screen,int pitch,int scan_footmen)
{
    if(!mapping || !screen || pitch<width)return;
    memset(mapping,0,(size_t)width*height*sizeof(*mapping));
    /* Preserve minimap, button glyphs, portraits and text. Paint only unchanged
       background neighborhoods in the original human control layout. */
    if(hud_ready && width>=640 && height>=480){
        int matches=0;
        for(int y=28;y<150;y+=4)matches+=screen[y*pitch+8]==hud[y][8];
        if(matches>=26){
            for(int y=24;y<463;y++)for(int x=1;x<175;x++){
                if(y<155 && x>=22 && x<=153) continue;
                int same=1;
                for(int dy=-1;dy<=1 && same;dy++)
                    same=memcmp(screen+(y+dy)*pitch+x-1,&hud[y+dy][x-1],3)==0;
                if(same || (y>=218 && y<325 && screen[y*pitch+x]==hud[y][x]))mapping[y*width+x]=255;
            }
        }
    }
    int count=0;
    for(int y=16;scan_footmen && y<height-16;y++){
        const unsigned char *row=screen+y*pitch;
        for(int x=176;x<width-18;x++){
            int key=heads[row[x]*256+row[x+1]];
            if(key<0 || mapping[y*width+x])continue;
            for(;key>=0;key=next_key[key]){
                const Anchor *a=&frames[key/KEYS].anchors[key%KEYS];
                if(memcmp(row+x,a->key,4)==0 && record_unit(screen,pitch,x-a->x,y-a->y,key/KEYS)){
                    count++;break;
                }
            }
        }
    }
    if(count && !reported){note("Matched footman in live framebuffer");reported=1;}
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D,textures[0]);
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,mapping);
    glActiveTexture(GL_TEXTURE0);
}

void footman_update(const unsigned char *screen,int pitch){footman_update_scene(screen,pitch,1);}

void footman_present(HWND hwnd)
{
    if(!mapping)return;
    int down=GetForegroundWindow()==hwnd && (GetAsyncKeyState(VK_F8)&0x8000);
    if(down && !toggle_down)enabled=!enabled;
    toggle_down=down;
    glUniform1i(enabled_loc,enabled);
}
