#include <windows.h>
#include "dd.h"
#include "ddsurface.h"
#include "update_notice.h"

#define CLASSIC_PREFERENCE ".\\Graphics\\Classic.selected"

#define WINTER_PREFERENCE ".\\Graphics\\OriginalWinter.selected"
static volatile LONG original_winter, winter_button;
static BOOL winter_installed, winter_panel;
static BOOL classic;
static BOOL live_switch;
static UINT initialize_message, install_sprites_message, refresh_sprites_message;
static BOOL repaint_on_close;
void sprite_modes_refresh(void);
void sprite_modes_install(void);
void sprite_modes_select(BOOL remastered);
static BOOL initializing;

/* Combat owns both radio controls, including their focus, click and accelerator
   handling. Read the same indexed tick that its Preferences panel draws. */
static int selection(void){
    IDirectDrawSurfaceImpl *surface=g_ddraw->primary;
    int x=272+(g_ddraw->width-640)/2,y=(g_ddraw->height-288)/2;
    if(!surface || !surface->surface || surface->bpp!=8 || x<0 || y<0 ||
       x+256>(int)surface->width || y+288>(int)surface->height)return -1;
    const BYTE *panel=(const BYTE *)surface->surface+y*surface->l_pitch+x;
    int pitch=surface->l_pitch;
    static const BYTE title[][3]={
        {81,14,239},{134,14,246},{95,16,239},{108,16,246},{141,16,246},{158,16,239},
        {92,20,239},{115,20,246},{144,20,239},{80,22,246},{138,22,239},{157,22,246}
    };
    int match=0;
    for(unsigned i=0;i<sizeof(title)/sizeof(*title);i++){
        BYTE value=panel[title[i][1]*pitch+title[i][0]];
        match+=value==title[i][2] || (title[i][2]==246 && (value==199 || value==200));
    }
    if(match<10)return -1;
    /* The stock online panel has the same title. Confirm the Classic label
       before interpreting its background as a selected radio. */
    static const BYTE label[][2]={{54,220},{54,222},{58,222},{54,224},{72,224},{80,224},{54,227},{68,227}};
    int ink=0;
    for(unsigned i=0;i<sizeof(label)/sizeof(*label);i++)
        ink+=panel[label[i][1]*pitch+label[i][0]]==239;
    if(ink<6)return -1;
    /* Empty radio centers show the neutral stone ramp on either faction panel. */
    int checked=0, neutral=0;
    for(int i=0;i<2;i++){
        int cx=i?129:28, colored=0;
        for(int yy=222;yy<=225;yy++)for(int xx=cx-1;xx<=cx+1;xx++){
            BYTE v=panel[yy*pitch+xx];
            colored+=v<96 || v>111;
        }
        if(colored>=9)checked|=1<<i;
        if(colored<=2)neutral|=1<<i;
    }
    if(neutral==3)return 0;
    return (checked|neutral)==3 && (checked==1 || checked==2)?checked:-1;
}

void graphics_menu_init(void){
    live_switch=GetFileAttributesA("WorldHD/live-switch")!=INVALID_FILE_ATTRIBUTES;
    classic=GetFileAttributesA(CLASSIC_PREFERENCE)!=INVALID_FILE_ATTRIBUTES;
    winter_installed=live_switch &&
        GetFileAttributesA("WorldHD/winter/original/records.bin")!=INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesA("WorldHD/winter/original/sprite-modes.bin")!=INVALID_FILE_ATTRIBUTES;
    InterlockedExchange(&original_winter,winter_installed && GetFileAttributesA(WINTER_PREFERENCE)!=INVALID_FILE_ATTRIBUTES);
    InterlockedExchange(&winter_button,FALSE);
    winter_panel=FALSE;
    initialize_message=RegisterWindowMessageA("War2CombatTest.InitializeGraphicsRadio");
    initializing=FALSE;
    sprite_modes_select(!classic);
    install_sprites_message=RegisterWindowMessageA("War2CombatTest.InstallSpriteModes");
    refresh_sprites_message=RegisterWindowMessageA("War2CombatTest.RefreshSpriteMode");
    if(live_switch)update_notice_start(g_ddraw->hwnd);
    if(live_switch && install_sprites_message)
        PostMessageA(g_ddraw->hwnd,install_sprites_message,0,0);
}

BOOL graphics_menu_request_sprite_refresh(void){
    return refresh_sprites_message && PostMessageA(g_ddraw->hwnd,refresh_sprites_message,0,0);
}

BOOL graphics_menu_update(void){
    if(!live_switch)return TRUE;
    int selected=selection();
    winter_panel=winter_installed && selected==2;
    if(!winter_panel)InterlockedExchange(&winter_button,FALSE);
    if(selected<0){
        if(repaint_on_close)graphics_menu_request_sprite_refresh();
        repaint_on_close=FALSE;initializing=FALSE;return !classic;
    }
    if(!selected){
        if(!initializing && initialize_message)
            initializing=PostMessageA(g_ddraw->hwnd,initialize_message,0,0);
        return !classic;
    }
    initializing=FALSE;
    BOOL chosen=selected==1;
    if(chosen!=classic){
        classic=chosen;
        sprite_modes_select(!classic);
        repaint_on_close=TRUE;
        if(classic){
            HANDLE f=CreateFileA(CLASSIC_PREFERENCE,GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
            if(f!=INVALID_HANDLE_VALUE)CloseHandle(f);
        }else DeleteFileA(CLASSIC_PREFERENCE);
    }
    return !classic;
}

/* The preference is independent of the Classic radio and defaults to the
   new artwork. Only the game thread writes the marker after a menu click. */
BOOL graphics_original_winter(void){
    return InterlockedCompareExchange(&original_winter,0,0);
}

BOOL graphics_winter_panel(BOOL available){
    BOOL visible=available && winter_panel && !classic;
    InterlockedExchange(&winter_button,visible);
    return visible;
}

RECT graphics_winter_rect(int width,int height){
    int x=304+(width-640)/2,y=(height-288)/2+290;
    RECT box={x,y,x+192,y+24};
    return box;
}

static BOOL winter_input(UINT msg,WPARAM key,LPARAM coords){
    static BOOL pressed;
    if(pressed && msg==WM_LBUTTONUP){pressed=FALSE;return TRUE;}
    if(msg==WM_KILLFOCUS)pressed=FALSE;
    BOOL keyboard=msg==WM_KEYDOWN && key=='W';
    if(!keyboard && msg!=WM_LBUTTONDOWN && msg!=WM_LBUTTONDBLCLK)return FALSE;
    if(!InterlockedCompareExchange(&winter_button,0,0))return FALSE;
    if(!keyboard){
        RECT box=graphics_winter_rect(g_ddraw->width,g_ddraw->height);
        int x=LOWORD(coords),y=HIWORD(coords);
        if(x<box.left || x>=box.right || y<box.top || y>=box.bottom)return FALSE;
    }
    /* Recheck Combat's live radio so stale render frames cannot switch art. */
    if(selection()!=2)return FALSE;
    if(keyboard && (coords&(1L<<30)))return TRUE;
    if(!keyboard)pressed=TRUE;
    BOOL original=!graphics_original_winter();
    if(original){
        HANDLE file=CreateFileA(WINTER_PREFERENCE,GENERIC_WRITE,FILE_SHARE_READ,NULL,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    }else DeleteFileA(WINTER_PREFERENCE);
    InterlockedExchange(&original_winter,original);
    InterlockedExchange(&g_ddraw->render.surface_updated,TRUE);
    ReleaseSemaphore(g_ddraw->render.sem,1,NULL);
    return TRUE;
}

/* Initialize a newly opened menu on the game thread using its native shortcut.
   Recheck the panel so a closed menu never receives a gameplay command. */
BOOL graphics_menu_message(HWND owner,UINT msg,WPARAM keycode,LPARAM coords){
    if(winter_input(msg,keycode,coords))return TRUE;
    if(refresh_sprites_message && msg==refresh_sprites_message){sprite_modes_refresh();return TRUE;}
    if(install_sprites_message && msg==install_sprites_message){sprite_modes_install();return TRUE;}
    if(!initialize_message || msg!=initialize_message)return FALSE;
    if(selection()==0){
        WPARAM key=classic?'C':'R';
        LPARAM scan=(LPARAM)MapVirtualKeyA((UINT)key,MAPVK_VK_TO_VSC)<<16;
        PostMessageA(owner,WM_KEYDOWN,key,scan|1);
        PostMessageA(owner,WM_KEYUP,key,scan|0xc0000001);
    }
    return TRUE;
}
