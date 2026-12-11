#include "d3d_footman.h"
#include "render_d3d9.h"
#include "unit_draws.h"
#include <d3dcompiler.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Use the same atlas placements and team masks as world_draw_direct. */
enum { Frames=60, PageSize=1280, TexelsPerPixel=5, MaxPages=16 };
typedef struct { unsigned w,h,crop_x,crop_y,page,x,y; } Pose;
typedef struct { unsigned id; IDirect3DTexture9 *art,*mask; } Page;
static Pose poses[Frames];
static Page pages[MaxPages];
static unsigned page_count;
static IDirect3DPixelShader9 *shader;
static IDirect3DStateBlock9 *saved;
static UnitBatch batch;
static BOOL reported;
static int body_id;

static const char shader_source[] =
    "sampler art:register(s0); sampler mask:register(s1); float4 team:register(c0);"
    "float4 main(float2 uv:TEXCOORD0):COLOR{float4 a=tex2D(art,uv);float m=tex2D(mask,uv).r;"
    "float3 c=team.w>0?lerp(.045,.18,saturate(m*4/3.-1/6.)):(.33+.78*m)*team.rgb;"
    "a.rgb=lerp(a.rgb,c,smoothstep(.025,.18,m));return a;}";

static BOOL load_dds(IDirect3DDevice9 *device,unsigned id,BOOL mask,IDirect3DTexture9 **out){
    char path[80];
    snprintf(path,sizeof(path),"WorldHD/common/%u%s.dds",id,mask?"m":"");
    FILE *f=fopen(path,"rb");
    if(!f)return FALSE;
    BYTE header[128];
    BOOL ok=fread(header,1,128,f)==128 && !memcmp(header,"DDS ",4) &&
            !memcmp(header+84,mask?"DXT1":"DXT5",4);
    if(ok)ok=SUCCEEDED(IDirect3DDevice9_CreateTexture(device,PageSize,PageSize,1,0,
                         mask?D3DFMT_DXT1:D3DFMT_DXT5,D3DPOOL_MANAGED,out,NULL));
    D3DLOCKED_RECT lock;
    if(ok && SUCCEEDED(IDirect3DTexture9_LockRect(*out,0,&lock,NULL,0))){
        unsigned stride=(PageSize/4)*(mask?8:16);
        for(int row=0;row<PageSize/4 && ok;row++)
            ok=fread((BYTE*)lock.pBits+row*lock.Pitch,1,stride,f)==stride;
        IDirect3DTexture9_UnlockRect(*out,0);
    }else ok=FALSE;
    fclose(f);
    return ok;
}

static BOOL load_poses(IDirect3DDevice9 *device){
    FILE *f=fopen("WorldHD/common/sprite-modes.bin","rb");
    if(!f)return FALSE;
    char name[201];
    BOOL ok=fread(name,1,8,f)==8 && !memcmp(name,"W2HDv002",8);
    unsigned found=0;
    while(ok && found<Frames){
        BYTE kind,anchors; WORD values[4],placement; BYTE xy[2];
        if(fread(&kind,1,1,f)!=1 || fread(&anchors,1,1,f)!=1 || fread(values,2,4,f)!=4)break;
        unsigned w=values[0],h=values[1],count=values[2],len=values[3];
        if(!count || !len || len>=sizeof(name) || !w || w>256 || !h || h>256 ||
           fread(name,1,len,f)!=len || fread(&placement,2,1,f)!=1 || fread(xy,1,2,f)!=2)break;
        name[len]=0;
        if(fseek(f,4*(count-1)+6*anchors,SEEK_CUR))break;
        unsigned frame; int end=0;
        if(kind==0 && sscanf(name,"art/unit/human/grunt.grp:%u%n",&frame,&end)==1 &&
           end==(int)len && frame<Frames && !poses[frame].w){
            unsigned xmin=w,ymin=h;
            for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
                int v=fgetc(f); if(v==EOF){ok=FALSE;break;}
                if(v){xmin=min(xmin,x);ymin=min(ymin,y);}
            }
            unsigned slot=0;
            while(slot<page_count && pages[slot].id!=placement)slot++;
            if(slot==page_count){
                if(slot==MaxPages)break;
                page_count++;pages[slot].id=placement;
                ok=load_dds(device,placement,FALSE,&pages[slot].art) &&
                   load_dds(device,placement,TRUE,&pages[slot].mask);
            }
            poses[frame]=(Pose){w,h,xmin,ymin,slot,xy[0],xy[1]};found++;
        }else if(fseek(f,w*h,SEEK_CUR))break;
        if(!kind && fseek(f,(w*h+7)/8,SEEK_CUR))break;
    }
    fclose(f);
    return ok && found==Frames;
}

void d3d_footman_close(void){
    sprite_d3d_test_mode(FALSE);
    if(saved)IDirect3DStateBlock9_Release(saved);
    if(shader)IDirect3DPixelShader9_Release(shader);
    for(unsigned i=0;i<page_count;i++){
        if(pages[i].art)IDirect3DTexture9_Release(pages[i].art);
        if(pages[i].mask)IDirect3DTexture9_Release(pages[i].mask);
    }
    memset(poses,0,sizeof(poses));memset(pages,0,sizeof(pages));
    page_count=0;saved=NULL;shader=NULL;reported=FALSE;body_id=-1;
}

BOOL d3d_footman_init(IDirect3DDevice9 *device){
    ID3DBlob *code=NULL;
    HRESULT hr=D3DCompile(shader_source,strlen(shader_source),NULL,NULL,NULL,"main","ps_2_0",0,0,&code,NULL);
    if(SUCCEEDED(hr)){
        hr=IDirect3DDevice9_CreatePixelShader(device,code->lpVtbl->GetBufferPointer(code),&shader);
        code->lpVtbl->Release(code);
    }
    if(FAILED(hr) || FAILED(IDirect3DDevice9_CreateStateBlock(device,D3DSBT_ALL,&saved)) ||
       !load_poses(device)){d3d_footman_close();return FALSE;}
    body_id=-1;
    sprite_d3d_test_mode(TRUE);
    return TRUE;
}

void d3d_footman_present(IDirect3DDevice9 *device,int width,int height){
    static const float colors[8][4]={{.93f,.13f,.1f},{.17f,.43f,1},{.17f,.84f,.68f},
        {.70f,.26f,.91f},{.99f,.55f,.12f},{0,0,0,1},{.91f,.91f,.91f},{.96f,.86f,.18f}};
    if(!sprite_gameplay_active())return;
    if(body_id<0){int frame;body_id=sprite_body_frame("art/unit/human/grunt.grp:0",&frame);}
    sprite_units_snapshot(&batch);
    if(!batch.valid || !batch.count || body_id<0)return;
    D3DVIEWPORT9 vp;
    if(FAILED(IDirect3DDevice9_GetViewport(device,&vp)) || FAILED(IDirect3DStateBlock9_Capture(saved)))return;
    float sx=(float)vp.Width/width,sy=(float)vp.Height/height;
    RECT clip={vp.X+(LONG)(176*sx),vp.Y+(LONG)(16*sy),vp.X+(LONG)((width-16)*sx),vp.Y+(LONG)((height-16)*sy)};
    IDirect3DDevice9_SetScissorRect(device,&clip);
    IDirect3DDevice9_SetRenderState(device,D3DRS_SCISSORTESTENABLE,TRUE);
    IDirect3DDevice9_SetRenderState(device,D3DRS_ALPHABLENDENABLE,TRUE);
    IDirect3DDevice9_SetRenderState(device,D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(device,D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    IDirect3DDevice9_SetRenderState(device,D3DRS_CULLMODE,D3DCULL_NONE);
    IDirect3DDevice9_SetPixelShader(device,shader);
    for(int sampler=0;sampler<2;sampler++){
        IDirect3DDevice9_SetSamplerState(device,sampler,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
        IDirect3DDevice9_SetSamplerState(device,sampler,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
    }
    for(int i=0;i<batch.count;i++){
        UnitDraw *draw=&batch.draws[i];
        if(draw->body!=body_id || (unsigned)draw->frame>=Frames || (unsigned)draw->team>=8)continue;
        Pose p=poses[draw->frame];
        float x=vp.X+sx*(draw->x-(int)(draw->flipped?p.w-p.crop_x:p.crop_x))-.5f;
        float y=vp.Y+sy*(draw->y-(int)p.crop_y)-.5f;
        float right=x+sx*p.w,bottom=y+sy*p.h;
        float factor=(float)TexelsPerPixel/PageSize;
        float u=p.x*factor,v=p.y*factor,u2=(p.x+p.w)*factor,v2=(p.y+p.h)*factor;
        if(draw->flipped){float swap=u;u=u2;u2=swap;}
        CUSTOMVERTEX quad[]={{x,y,0,1,u,v},{right,y,0,1,u2,v},{x,bottom,0,1,u,v2},{right,bottom,0,1,u2,v2}};
        IDirect3DDevice9_SetTexture(device,0,(IDirect3DBaseTexture9*)pages[p.page].art);
        IDirect3DDevice9_SetTexture(device,1,(IDirect3DBaseTexture9*)pages[p.page].mask);
        IDirect3DDevice9_SetPixelShaderConstantF(device,0,colors[draw->team],1);
        HRESULT hr=IDirect3DDevice9_DrawPrimitiveUP(device,D3DPT_TRIANGLESTRIP,2,quad,sizeof(*quad));
        if(SUCCEEDED(hr) && !reported){
            FILE *f=fopen("fallback-test.log","a");
            if(f){fprintf(f,"Presented native footman command: frame %d, team %d, at %d,%d.\n",draw->frame,draw->team,draw->x,draw->y);fclose(f);}
            reported=TRUE;
        }
    }
    IDirect3DStateBlock9_Apply(saved);
}
