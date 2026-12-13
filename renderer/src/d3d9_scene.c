/* Backend for the small drawing interface used by Combat's shared scene. */
#include <stdio.h>
#include <string.h>
#include "d3d9_scene.h"
#include "world.h"
#include "d3d9_atlas.h"
#include "d3d9_shader_code.h"
void footman_init(GLuint,int,int);
void footman_close(void);

enum { PassCount=18, TextureCount=32, SamplerCount=16, PassUniform=63 };
static const char *const constants[]={
    "InputSize","TextureSize","DirectRect","DirectAtlas","GameplayMinimap","GameplayView","NativeDialog","UnitMapSize",
    "DirectCommand","WorldReady","DialogFaction","WorldTime","WaterTileset","FootmanEnabled","ClassicGraphics","PausedGrayscale",
    "BuildGuide"
};
enum { ConstantCount=sizeof(constants)/sizeof(constants[0]) };
static const char *const samplers[]={"Texture","CombatPalette","FootmanMap","FootmanArt","FootmanTeam","HumanSidebar",
    "WorldLand","WorldUnits","WorldArt","WorldMasks","OrcSidebar","HudFont","WorldCharms","WakePattern","DialogArt","DialogMap"};
typedef struct {
    IDirect3DTexture9 *texture;
    DWORD filter, wrap_s, wrap_t;
    D3DFORMAT format;
} SceneTexture;
static struct {
    D3D9RENDERER *renderer;
    IDirect3DDevice9 *device;
    IDirect3DPixelShader9 *program[PassCount];
    IDirect3DStateBlock9 *saved;
    IDirect3DTexture9 *lobby;
    SceneTexture textures[TextureCount];
    unsigned next, unit, bound[SamplerCount];
    float values[ConstantCount][4];
    int pass;
    UINT size_limit;
    GLenum error;
    D3DVIEWPORT9 viewport;
    BOOL ready;
} state;
static void record_failure(const char *stage,HRESULT hr){
    FILE *f=fopen("renderer-backend.log","a");
    if(f){fprintf(f,"Direct3D 9 %s: 0x%08lx\n",stage,(unsigned long)hr);fclose(f);}
}
BOOL d3d9_scene_active(void){return state.ready;}
static void APIENTRY activate(GLenum unit){state.unit=unit-GL_TEXTURE0;}
static void APIENTRY bind(GLenum target,GLuint id){if(state.unit<SamplerCount)state.bound[state.unit]=id;}
static SceneTexture *current(void){return &state.textures[state.bound[state.unit]];}
static void APIENTRY generate(GLsizei count,GLuint *ids){
    for(int i=0;i<count;i++){
        ids[i]=++state.next;
        if(ids[i]>=TextureCount){ids[i]=0;state.error=GL_OUT_OF_MEMORY;}
    }
}
static void APIENTRY remove_textures(GLsizei count,const GLuint *ids){
    for(int i=0;i<count;i++){
        SceneTexture *t=&state.textures[ids[i]];
        if(t->texture){IDirect3DTexture9_Release(t->texture);t->texture=NULL;}
    }
}
static void APIENTRY parameter(GLenum target,GLenum key,GLint value){
    SceneTexture *t=current();
    if(key==GL_TEXTURE_MIN_FILTER)t->filter=value==GL_LINEAR?D3DTEXF_LINEAR:D3DTEXF_POINT;
    if(key==GL_TEXTURE_WRAP_S)t->wrap_s=value==GL_REPEAT?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP;
    if(key==GL_TEXTURE_WRAP_T)t->wrap_t=value==GL_REPEAT?D3DTADDRESS_WRAP:D3DTADDRESS_CLAMP;
}
static void allocate(int w,int h,D3DFORMAT format){
    SceneTexture *t=current();t->format=format;
    HRESULT hr=IDirect3DDevice9_CreateTexture(state.device,w,h,1,0,format,D3DPOOL_MANAGED,&t->texture,NULL);
    if(FAILED(hr)){char detail[96];snprintf(detail,sizeof(detail),"texture %d x %d format %u",w,h,(unsigned)format);record_failure(detail,hr);state.error=GL_OUT_OF_MEMORY;}
}
static void upload(int x,int y,int w,int h,const void *pixels,int stride,int rows){
    SceneTexture *t=current();if(!t->texture || !pixels)return;
    RECT rect={x,y,x+w,y+h};D3DLOCKED_RECT dst;
    if(FAILED(IDirect3DTexture9_LockRect(t->texture,0,&dst,&rect,0))){state.error=GL_INVALID_OPERATION;return;}
    for(int i=0;i<rows;i++)memcpy((BYTE*)dst.pBits+i*dst.Pitch,(const BYTE*)pixels+i*stride,stride);
    IDirect3DTexture9_UnlockRect(t->texture,0);
}
static void APIENTRY sub_image(GLenum target,GLint level,GLint x,GLint y,GLsizei w,GLsizei h,GLenum format,GLenum type,const void *data){
    if(current()->format==D3DFMT_L8){upload(x,y,w,h,data,w,h);return;}
    SceneTexture *t=current();
    if(!data || !t->texture)return;
    RECT area={x,y,x+w,y+h};D3DLOCKED_RECT lock;
    if(FAILED(IDirect3DTexture9_LockRect(t->texture,0,&lock,&area,0))){state.error=GL_INVALID_OPERATION;return;}
    for(int row=0;row<h;row++){
        DWORD *dest=(DWORD*)((BYTE*)lock.pBits+row*lock.Pitch);
        for(int col=0;col<w;col++){
            size_t offset=(size_t)row*w+col;
            if(format==GL_RED)dest[col]=0xff000000|((DWORD)((const BYTE*)data)[offset]<<16);
            else{
                DWORD rgba=((const DWORD*)data)[offset];
                dest[col]=(rgba&0xff00ff00)|((rgba&255)<<16)|((rgba>>16)&255);
            }
        }
    }
    IDirect3DTexture9_UnlockRect(t->texture,0);
}
static void APIENTRY image(GLenum target,GLint level,GLint internal,GLsizei w,GLsizei h,GLint border,GLenum format,GLenum type,const void *data){
    if((unsigned)w>state.size_limit || (unsigned)h>state.size_limit){
        /* Only static, normalized art can be downsampled. Data textures receive
           exact pixel updates later and must retain their logical dimensions. */
        if(!data || (state.unit!=3 && state.unit!=4 && state.unit!=5 && state.unit!=10)){
            state.error=GL_OUT_OF_MEMORY;return;
        }
        int sw=min((UINT)w,state.size_limit),sh=min((UINT)h,state.size_limit);
        int bytes=format==GL_RED?1:4;
        BYTE *scaled=malloc((size_t)sw*sh*bytes);
        if(!scaled){state.error=GL_OUT_OF_MEMORY;return;}
        for(int y=0;y<sh;y++)for(int x=0;x<sw;x++){
            int sy=(2*y+1)*h/(2*sh),sx=(2*x+1)*w/(2*sw);
            memcpy(scaled+bytes*((size_t)y*sw+x),(const BYTE*)data+bytes*((size_t)sy*w+sx),bytes);
        }
        image(target,level,internal,sw,sh,border,format,type,scaled);
        free(scaled);return;
    }
    allocate(w,h,format==GL_RED?D3DFMT_L8:D3DFMT_A8R8G8B8);
    if(data)sub_image(target,level,0,0,w,h,format,type,data);
}
static void APIENTRY blocks(GLenum target,GLint level,GLenum format,GLsizei w,GLsizei h,GLint border,GLsizei size,const void *data){
    if((unsigned)w>state.size_limit || (unsigned)h>state.size_limit){
        int side=min(state.size_limit,4096u);
        allocate(side,side,D3DFMT_A8R8G8B8);return;
    }
    allocate(w,h,format==0x83f3?D3DFMT_DXT5:D3DFMT_DXT1);
}
static void APIENTRY sub_blocks(GLenum t,GLint l,GLint x,GLint y,GLsizei w,GLsizei h,GLenum f,GLsizei size,const void *data){
    if(current()->format==D3DFMT_A8R8G8B8){
        if(!current()->texture)return;
        int side=min(state.size_limit,4096u)/8;
        RECT rect={x/w*side,y/h*side,(x/w+1)*side,(y/h+1)*side};
        D3DLOCKED_RECT dst;
        if(FAILED(IDirect3DTexture9_LockRect(current()->texture,0,&dst,&rect,0))){state.error=GL_INVALID_OPERATION;return;}
        scale_blocks(data,w,h,f==0x83f3,&dst,side,side);
        IDirect3DTexture9_UnlockRect(current()->texture,0);
    }else upload(x,y,w,h,data,size/(h/4),h/4);
}
static GLint APIENTRY location(GLuint program,const GLchar *name){
    if(!strcmp(name,"DirectPass"))return PassUniform;
    for(int i=0;i<ConstantCount;i++)if(!strcmp(name,constants[i]))return i;
    for(int i=0;i<SamplerCount;i++)if(!strcmp(name,samplers[i]))return 32+i;
    return -1;
}
static void constant(int index,float a,float b,float c,float d){
    if(index<0 || index>=ConstantCount)return;
    float *v=state.values[index];v[0]=a;v[1]=b;v[2]=c;v[3]=d;
    IDirect3DDevice9_SetPixelShaderConstantF(state.device,index,v,1);
}
static void APIENTRY uniform_i(GLint i,GLint v){if(i==PassUniform)state.pass=v;else constant(i,v,0,0,0);}
static void APIENTRY uniform_f(GLint i,GLfloat v){constant(i,v,0,0,0);}
static void APIENTRY uniform_2(GLint i,GLsizei n,const GLfloat *v){constant(i,v[0],v[1],0,0);}
static void APIENTRY uniform_4(GLint i,GLfloat a,GLfloat b,GLfloat c,GLfloat d){constant(i,a,b,c,d);}
static void APIENTRY use_program(GLuint p){}
static GLenum APIENTRY error(void){GLenum e=state.error;state.error=0;return e;}
static const GLubyte *APIENTRY version(GLenum key){return (const GLubyte*)"0";}
static void APIENTRY blend(GLenum src,GLenum dst){
    IDirect3DDevice9_SetRenderState(state.device,D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(state.device,D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
}
static void APIENTRY enable(GLenum cap){if(cap==GL_BLEND)IDirect3DDevice9_SetRenderState(state.device,D3DRS_ALPHABLENDENABLE,TRUE);}
static void APIENTRY disable(GLenum cap){if(cap==GL_BLEND)IDirect3DDevice9_SetRenderState(state.device,D3DRS_ALPHABLENDENABLE,FALSE);}
static void APIENTRY clear(GLbitfield mask){IDirect3DDevice9_Clear(state.device,0,NULL,D3DCLEAR_TARGET,0xff000000,1,0);}
static PROC WINAPI resolve(LPCSTR name){
    if(!strcmp(name,"glBlendFunc"))return (PROC)blend;
    if(!strcmp(name,"glDisable"))return (PROC)disable;
    if(!strcmp(name,"glCompressedTexImage2D"))return (PROC)blocks;
    if(!strcmp(name,"glCompressedTexSubImage2D"))return (PROC)sub_blocks;
    return NULL;
}
static void quad(float left,float top,float right,float bottom,float u,float v){
    CUSTOMVERTEX vertices[]={{left-.5f,top-.5f,0,1,0,0},{right-.5f,top-.5f,0,1,u,0},
        {left-.5f,bottom-.5f,0,1,0,v},{right-.5f,bottom-.5f,0,1,u,v}};
    IDirect3DDevice9_DrawPrimitiveUP(state.device,D3DPT_TRIANGLESTRIP,2,vertices,sizeof(vertices[0]));
}
static void APIENTRY draw(GLenum mode,GLsizei n,GLenum type,const void *indices){
    int p=state.pass;if(p<0 || p>=PassCount)return;
    const float *rect=state.values[2];D3DVIEWPORT9 vp=state.viewport;
    float w=state.values[0][0],h=state.values[0][1];
    IDirect3DDevice9_SetPixelShader(state.device,state.program[p]);
    if(p==0 || p==1 || p==3 || p==16){
        quad(vp.X,vp.Y,vp.X+vp.Width,vp.Y+vp.Height,w/state.values[1][0],h/state.values[1][1]);
    }else{
        float sx=vp.Width/w,sy=vp.Height/h;
        quad(vp.X+rect[0]*sx,vp.Y+rect[1]*sy,vp.X+(rect[0]+rect[2])*sx,vp.Y+(rect[1]+rect[3])*sy,rect[2],rect[3]);
    }
}
#define SCENE_OPERATIONS(X) X(glActiveTexture,activate) X(glBindTexture,bind) X(glGenTextures,generate) X(glDeleteTextures,remove_textures) X(glTexParameteri,parameter) X(glTexImage2D,image) X(glTexSubImage2D,sub_image) X(glGetUniformLocation,location) X(glUniform1i,uniform_i) X(glUniform1f,uniform_f) X(glUniform2fv,uniform_2) X(glUniform4f,uniform_4) X(glUseProgram,use_program) X(glGetError,error) X(glGetString,version) X(glEnable,enable) X(glClear,clear) X(glDrawElements,draw) X(xwglGetProcAddress,resolve)
#define DECLARE(fn,impl) static __typeof__(fn) previous_##fn;
SCENE_OPERATIONS(DECLARE)
BOOL d3d9_scene_init(D3D9RENDERER *renderer,int w,int h){
    state.renderer=renderer;state.device=renderer->device;
    D3DCAPS9 caps;
    if(FAILED(IDirect3DDevice9_GetDeviceCaps(state.device,&caps)))return FALSE;
    state.size_limit=min(caps.MaxTextureWidth,caps.MaxTextureHeight);
    if(state.size_limit<2048 || caps.PixelShaderVersion<D3DPS_VERSION(3,0))return FALSE;
    for(int i=0;i<PassCount;i++){
        HRESULT hr=IDirect3DDevice9_CreatePixelShader(state.device,scene_shaders[i],&state.program[i]);
        if(FAILED(hr)){record_failure("shader creation",hr);d3d9_scene_close();return FALSE;}
    }
    if(FAILED(IDirect3DDevice9_CreateStateBlock(state.device,D3DSBT_ALL,&state.saved))){d3d9_scene_close();return FALSE;}
#define INSTALL(fn,impl) previous_##fn=fn;fn=impl;
    SCENE_OPERATIONS(INSTALL)
    state.ready=TRUE;
    constant(0,w,h,0,0);constant(1,renderer->tex_width,renderer->tex_height,0,0);
    footman_init(1,w,h);world_init(1,w,h);
    if(!state.values[9][0] || !state.values[13][0]){d3d9_scene_close();return FALSE;}
    FILE *f=fopen("renderer-backend.log","a");if(f){fprintf(f,"Direct3D 9 native HD scene initialized (%d x %d).\n",w,h);fclose(f);}
    return TRUE;
}
void d3d9_scene_close(void){
    if(state.ready){
        world_close();footman_close();
#define RESTORE(fn,impl) fn=previous_##fn;
        SCENE_OPERATIONS(RESTORE)
    }
    for(int i=0;i<PassCount;i++)if(state.program[i])IDirect3DPixelShader9_Release(state.program[i]);
    if(state.saved)IDirect3DStateBlock9_Release(state.saved);
    if(state.lobby)IDirect3DTexture9_Release(state.lobby);
    memset(&state,0,sizeof(state));
}
void d3d9_scene_begin(int surface,int palette){
    IDirect3DStateBlock9_Capture(state.saved);
    IDirect3DDevice9_GetViewport(state.device,&state.viewport);
    IDirect3DDevice9_SetRenderState(state.device,D3DRS_CULLMODE,D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(state.device,D3DRS_ZENABLE,FALSE);
    IDirect3DDevice9_SetRenderState(state.device,D3DRS_ALPHABLENDENABLE,FALSE);
    IDirect3DDevice9_SetPixelShaderConstantF(state.device,0,&state.values[0][0],ConstantCount);
    for(int i=0;i<SamplerCount;i++){
        SceneTexture *t=&state.textures[state.bound[i]];
        IDirect3DTexture9 *texture=i==0?state.renderer->surface_tex[surface]:i==1?state.renderer->palette_tex[palette]:t->texture;
        IDirect3DDevice9_SetTexture(state.device,i,(IDirect3DBaseTexture9*)texture);
        DWORD filter=t->filter?t->filter:D3DTEXF_POINT;
        IDirect3DDevice9_SetSamplerState(state.device,i,D3DSAMP_MAGFILTER,filter);
        IDirect3DDevice9_SetSamplerState(state.device,i,D3DSAMP_MINFILTER,filter);
        IDirect3DDevice9_SetSamplerState(state.device,i,D3DSAMP_ADDRESSU,t->wrap_s?t->wrap_s:D3DTADDRESS_CLAMP);
        IDirect3DDevice9_SetSamplerState(state.device,i,D3DSAMP_ADDRESSV,t->wrap_t?t->wrap_t:D3DTADDRESS_CLAMP);
    }
}
void d3d9_scene_surface(int pass){uniform_i(PassUniform,pass);draw(0,0,0,NULL);}
void d3d9_scene_end(void){IDirect3DStateBlock9_Apply(state.saved);}
void d3d9_scene_lobby(const BYTE *pixels,int width,int height){
    if(!state.lobby && FAILED(IDirect3DDevice9_CreateTexture(state.device,640,480,1,0,D3DFMT_X8R8G8B8,D3DPOOL_MANAGED,&state.lobby,NULL)))return;
    D3DLOCKED_RECT lock;
    if(FAILED(IDirect3DTexture9_LockRect(state.lobby,0,&lock,NULL,0)))return;
    for(int y=0;y<480;y++)memcpy((BYTE*)lock.pBits+y*lock.Pitch,pixels+y*640*4,640*4);
    IDirect3DTexture9_UnlockRect(state.lobby,0);
    IDirect3DDevice9_SetTexture(state.device,0,(IDirect3DBaseTexture9*)state.lobby);
    IDirect3DDevice9_SetPixelShader(state.device,NULL);
    IDirect3DDevice9_SetTextureStageState(state.device,0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    IDirect3DDevice9_SetTextureStageState(state.device,0,D3DTSS_COLORARG1,D3DTA_TEXTURE);
    IDirect3DDevice9_SetTextureStageState(state.device,1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    D3DVIEWPORT9 vp={0,0,width,height,0,1};
    IDirect3DDevice9_SetViewport(state.device,&vp);
    quad(0,0,width,height,1,1);
}
