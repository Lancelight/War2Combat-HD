/* Rasterize the HD scene independently of the comparison window dimensions. */
#include <windows.h>
#include <stdio.h>
#include "opengl_utils.h"

static GLuint target, color;
static GLint wide, high;
static PFNGLBLITFRAMEBUFFERPROC blit;

static LONG lobby_output_available;
static PFNGLGETINTEGERVPROC get_integer;

BOOL output_supports_lobby(void)
{
    return InterlockedCompareExchange(&lobby_output_available, 0, 0) != 0;
}

/* The next scene pass overwrites this shared offscreen target. */
void output_lobby(const BYTE *pixels, int width, int height)
{
    GLint binding;
    get_integer(GL_TEXTURE_BINDING_2D, &binding);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 640, 480, GL_BGRA, GL_UNSIGNED_BYTE, pixels);
    glBindTexture(GL_TEXTURE_2D, binding);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    blit(0, 480, 640, 0, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void output_close(void)
{
    InterlockedExchange(&lobby_output_available, FALSE);
    if(target) glDeleteFramebuffers(1,&target);
    if(color) glDeleteTextures(1,&color);
    target=color=0;
}

void output_init(void)
{
    get_integer = (PFNGLGETINTEGERVPROC)GetProcAddress(g_oglu_hmodule, "glGetIntegerv");
    blit=(PFNGLBLITFRAMEBUFFERPROC)xwglGetProcAddress("glBlitFramebuffer");
    if(!blit || !glGenFramebuffers) return;
    high=GetPrivateProfileIntA("Comparison","OutputHeight",1080,".\\ddraw.ini");
    high=high==2160?2160:1080;
    wide=high==2160?3840:1920;
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1,&color);
    glBindTexture(GL_TEXTURE_2D,color);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,wide,high,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glGenFramebuffers(1,&target);
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,color,0);
    if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) output_close();
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    InterlockedExchange(&lobby_output_available, target != 0 && get_integer != NULL);
}

void output_begin(void)
{
    if(!target) return;
    glBindFramebuffer(GL_FRAMEBUFFER,target);
    glViewport(0,0,wide,high);
}

void output_end(int x,int y,int w,int h)
{
    if(!target)return;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    blit(0,0,wide,high,x,y,x+w,y+h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glViewport(x,y,w,h);
    static int previous=0;
    if(previous!=high){
        FILE *f=fopen("FootmanHD/output.log","a");
        if(f){fprintf(f,"Presented %d x %d into %d x %d\n",wide,high,w,h);fclose(f);}
        previous=high;
    }
}
