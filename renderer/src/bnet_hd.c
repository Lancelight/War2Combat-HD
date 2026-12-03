#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <stdlib.h>
#include "dd.h"
#include "hook.h"
#include "bnet_hd.h"


/* Storm owns the real controls, focus and network state. Keep its window
 * sizes intact and compose the visible dialogs in desktop pixels. */
static HWND view;
static HHOOK input_filter;

BOOL lobby_visual_begin(HWND,int,int);
BOOL lobby_visual_present(const void *);
void lobby_visual_end(void);

static BOOL storm(HWND w)
{
    DWORD pid = 0; WCHAR name[32];
    if (!w) return FALSE;
    GetWindowThreadProcessId(w,&pid);
    return pid==GetCurrentProcessId() && IsWindowVisible(w) &&
        GetClassNameW(w,name,32) && !lstrcmpiW(name,L"SDlgDialog");
}

/* The game queries windows in logical screen coordinates, including when
 * Windows cannot hit test its cloaked dialogs directly. */
HWND bnet_hd_window_at(POINT native)
{
    if (!view) return NULL;
    real_ClientToScreen(g_ddraw->hwnd,&native);
    for (HWND w=GetTopWindow(NULL); w; w=GetWindow(w,GW_HWNDNEXT)) {
        RECT r;
        if (!storm(w) || !IsWindowEnabled(w) || !real_GetWindowRect(w,&r) || !PtInRect(&r,native)) continue;
        HWND target=w;
        for (;;) {
            POINT pt=native;real_ScreenToClient(target,&pt);
            HWND child=ChildWindowFromPointEx(target,pt,CWP_SKIPINVISIBLE|CWP_SKIPDISABLED|CWP_SKIPTRANSPARENT);
            if (!child || child == target) return target;
            target=child;
        }
    }
    return NULL;
}


/* Assemble the native redirected window DCs in stacking order before stretching
 * their RGB pixels. This includes Storm's child controls and owner drawn text. */
static HDC canvas;
static HBITMAP bitmap;
static HGDIOBJ old_bitmap;
static BYTE *pixels;
static BYTE previous[640 * 480 * 4];
static BOOL presented;
static BOOL use_game_output;
BOOL output_supports_lobby(void);
void output_lobby(const BYTE *, int, int);

BOOL bnet_hd_draw_gl(int width, int height)
{
    EnterCriticalSection(&g_ddraw->cs);
    BOOL ready = use_game_output && presented && output_supports_lobby();
    if (ready) output_lobby(previous, width, height);
    LeaveCriticalSection(&g_ddraw->cs);
    return ready;
}
static UINT_PTR timer;

/* The OS pointer is normally visible over the game. A hidden pointer has
 * no pixels in a redirected dialog DC, so supply it in the lobby frame. */
static void draw_hidden_pointer(void)
{
    CURSORINFO cursor = { .cbSize = sizeof(cursor) };
    HWND foreground = GetForegroundWindow();
    if (foreground != view && !storm(GetAncestor(foreground, GA_ROOT))) return;
    if (!real_GetCursorInfo(&cursor) || ((cursor.flags & CURSOR_SHOWING) && cursor.hCursor)) return;

    POINT position = cursor.ptScreenPos;
    if (!bnet_hd_cursor(&position) || position.x < 0 || position.x >= 640 ||
        position.y < 0 || position.y >= 480) return;
    DrawIconEx(canvas, position.x, position.y, LoadCursor(NULL, IDC_ARROW),
        16, 16, 0, NULL, DI_NORMAL);
}

static void CALLBACK present(HWND game, UINT message, UINT_PTR id, DWORD tick)
{
    if (!view || timer != id || IsIconic(view)) return;
    PatBlt(canvas, 0, 0, 640, 480, BLACKNESS);
    HWND bottom = GetWindow(GetTopWindow(NULL), GW_HWNDLAST);
    for (HWND dialog = bottom; dialog; dialog = GetWindow(dialog, GW_HWNDPREV)) {
        if (!storm(dialog)) continue;
        RECT rect;
        if (!real_GetWindowRect(dialog, &rect)) continue;
        real_MapWindowPoints(NULL, view, (POINT *)&rect, 2);
        HDC source = GetWindowDC(dialog);
        if (source) {
            BitBlt(canvas, rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
                source, 0, 0, SRCCOPY);
            ReleaseDC(dialog, source);
        }
    }
    draw_hidden_pointer();
    GdiFlush();
    if (use_game_output) {
        /* GDI reserves the fourth byte. Present an opaque game frame. */
        for (size_t i = 3; i < sizeof(previous); i += 4) pixels[i] = 255;
        if (!presented || memcmp(previous, pixels, sizeof(previous))) {
            EnterCriticalSection(&g_ddraw->cs);
            memcpy(previous, pixels, sizeof(previous));
            presented = TRUE;
            LeaveCriticalSection(&g_ddraw->cs);
            ReleaseSemaphore(g_ddraw->render.sem, 1, NULL);
        }
        return;
    }
    if ((!presented || memcmp(previous, pixels, sizeof(previous))) && lobby_visual_present(pixels)) {
        memcpy(previous, pixels, sizeof(previous));
        presented = TRUE;
    }
}

BOOL bnet_hd_active(void) { return view != NULL; }

BOOL bnet_hd_begin(HWND game)
{
    RECT viewport;
    if (!real_GetClientRect(game,&viewport) || viewport.right<1280 || viewport.bottom<720) return FALSE;
    use_game_output = output_supports_lobby();
    if (!use_game_output && !lobby_visual_begin(game,viewport.right,viewport.bottom)) return FALSE;
    canvas = CreateCompatibleDC(NULL);
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 640;
    info.bmiHeader.biHeight = -480;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    bitmap = CreateDIBSection(canvas, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    if (!canvas || !bitmap) { bnet_hd_end(); return FALSE; }
    old_bitmap = SelectObject(canvas, bitmap);
    view = game;
    timer = SetTimer(NULL, 0, 33, present);
    if (!timer) { bnet_hd_end(); return FALSE; }
    return TRUE;
}
/* Dispatch mouse input to Storm once, through its normal message loop.
 * In particular, list boxes and scrollbars must keep their own capture. */
static LRESULT CALLBACK route_source_input(int code, WPARAM removed, LPARAM arg)
{
    MSG *m=(MSG *)arg;
    if (code == HC_ACTION && removed == PM_REMOVE && view && m->hwnd != view &&
        m->message == WM_SYSKEYDOWN && m->wParam == VK_RETURN && (m->lParam & (1L << 29)) &&
        storm(GetAncestor(m->hwnd, GA_ROOT))) {
        PostMessageW(view, WM_SYSKEYDOWN, m->wParam, m->lParam);
        m->message = WM_NULL;
    }
    if (code==HC_ACTION && removed==PM_REMOVE && view && m->hwnd &&
        m->message>=WM_MOUSEFIRST && m->message<=WM_MOUSELAST &&
        (m->hwnd==view || storm(GetAncestor(m->hwnd,GA_ROOT)))) {
        BOOL wheel=m->message==WM_MOUSEWHEEL || m->message==WM_MOUSEHWHEEL;
        POINT p={GET_X_LPARAM(m->lParam),GET_Y_LPARAM(m->lParam)};
        if (!wheel) real_ClientToScreen(m->hwnd,&p);
        if (!bnet_hd_cursor(&p)) return CallNextHookEx(input_filter, code, removed, arg);
        HWND target = GetCapture();
        if (!target || !storm(GetAncestor(target, GA_ROOT)))
            target = bnet_hd_window_at(p);
        if (target) {
            real_MapWindowPoints(view, target, &p, 1);
            m->hwnd=target;
            POINT screen=p;
            real_ClientToScreen(target,&screen);
            m->pt=screen;
            if (wheel) p=screen;
            m->lParam=MAKELPARAM(p.x,p.y);
        }
    }
    return CallNextHookEx(input_filter,code,removed,arg);
}

BOOL bnet_hd_cursor(POINT *screen)
{
    RECT client;
    if (!view || !screen || !real_GetClientRect(view, &client) ||
        client.right <= 0 || client.bottom <= 0 || !real_ScreenToClient(view, screen)) return FALSE;
    screen->x = screen->x < 0 ? -1 : screen->x * 640 / client.right;
    screen->y = screen->y < 0 ? -1 : screen->y * 480 / client.bottom;
    return TRUE;
}


void bnet_hd_dialog(HWND dialog)
{
    if (!view) return;

    real_SetWindowLongA(dialog,GWL_EXSTYLE,GetWindowLongW(dialog,GWL_EXSTYLE)|WS_EX_LAYERED);
    SetLayeredWindowAttributes(dialog,0,255,LWA_ALPHA);
    BOOL cloak = TRUE;
    DwmSetWindowAttribute(dialog, DWMWA_CLOAK, &cloak, sizeof(cloak));
    if (!input_filter) input_filter=SetWindowsHookExW(WH_GETMESSAGE,route_source_input,NULL,GetCurrentThreadId());
}
void bnet_hd_end(void)
{
    if (timer) KillTimer(NULL, timer);
    timer = 0;
    view = NULL;
    if (old_bitmap) SelectObject(canvas, old_bitmap);
    if (bitmap) DeleteObject(bitmap);
    if (canvas) DeleteDC(canvas);
    bitmap = NULL;
    canvas = NULL;
    pixels = NULL;
    old_bitmap = NULL;
    if (use_game_output) {
        EnterCriticalSection(&g_ddraw->cs);
        use_game_output = FALSE;
        presented = FALSE;
        LeaveCriticalSection(&g_ddraw->cs);
    } else presented = FALSE;
    if (input_filter) { UnhookWindowsHookEx(input_filter);input_filter=NULL; }
    lobby_visual_end();
}
