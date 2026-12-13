#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <stdlib.h>
#include "dd.h"
#include "hook.h"
#include "bnet_hd.h"
#include "war2_hand.h"
#include "cursor_offset.h"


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
#include "d3d9_scene.h"
BOOL output_supports_lobby(void);
void output_lobby(const BYTE *, int, int);

BOOL bnet_hd_draw_gl(int width, int height)
{
    EnterCriticalSection(&g_ddraw->cs);
    BOOL ready = use_game_output && presented && (d3d9_scene_active() || output_supports_lobby());
    if (ready && d3d9_scene_active()) d3d9_scene_lobby(previous, width, height);
    else if (ready) {
        /* OpenGL and Mesa D3D12 present into the current window drawable. */
        RECT client;
        ready = real_GetClientRect(g_ddraw->hwnd, &client) && client.right > 0 && client.bottom > 0;
        if (ready) output_lobby(previous, client.right, client.bottom);
    }
    LeaveCriticalSection(&g_ddraw->cs);
    return ready;
}
static UINT_PTR timer;
static HWND last_front_dialog;
static LONG repaint_pending;

void bnet_hd_request_repaint(void)
{
    InterlockedExchange(&repaint_pending, TRUE);
}

static HCURSOR hand;
static HCURSOR saved_cursor;
static unsigned visibility_increments;

BOOL bnet_hd_show_hand(void)
{
    if (!view || !hand) return FALSE;
    if (GetCursor() != hand) real_SetCursor(hand);
    CURSORINFO info = { .cbSize = sizeof(info) };
    if (real_GetCursorInfo(&info) && !(info.flags & CURSOR_SHOWING) && !(info.flags & CURSOR_SUPPRESSED)) {
        int count;
        do {
            count = real_ShowCursor(TRUE);
            ++visibility_increments;
        } while (count < 0);
    }
    return TRUE;
}

static void CALLBACK present(HWND game, UINT message, UINT_PTR id, DWORD tick)
{
    if (!view || timer != id || IsIconic(view)) return;
    /* Cloaked Storm windows do not reliably receive an exposure repaint when
     * a modal is hidden or destroyed. Repaint their source DCs before capture. */
    HWND front = GetTopWindow(NULL);
    while (front && !storm(front)) front = GetWindow(front, GW_HWNDNEXT);
    BOOL repaint = InterlockedExchange(&repaint_pending, FALSE);
    if (front != last_front_dialog || repaint) {
        last_front_dialog = front;
        for (HWND w = front; w; w = GetWindow(w, GW_HWNDNEXT)) {
            if (storm(w))
                RedrawWindow(w, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
        }
        /* Let Storm dispatch WM_PAINT through its own message loop. */
        return;
    }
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
    /* A dialog may reset its cursor when it takes focus without a mouse move. */
    HWND foreground = GetForegroundWindow();
    POINT point;
    if ((foreground == view || storm(GetAncestor(foreground, GA_ROOT))) &&
        real_GetCursorPos(&point)) {
        HWND under = real_WindowFromPoint(point);
        if (under == view || storm(GetAncestor(under, GA_ROOT))) {
            RECT client;
            if (real_GetClientRect(view, &client) && real_ScreenToClient(view, &point) &&
                PtInRect(&client, point))
                bnet_hd_show_hand();
        }
    }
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
    if (!real_GetClientRect(game,&viewport) || viewport.right <= 0 || viewport.bottom <= 0) return FALSE;
    use_game_output = d3d9_scene_active() || output_supports_lobby();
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
    saved_cursor = GetCursor();
    hand = (HCURSOR)CreateIconFromResourceEx((PBYTE)war2_hand_resource,
        sizeof(war2_hand_resource), FALSE, 0x00030000, GetSystemMetrics(SM_CXCURSOR),
        GetSystemMetrics(SM_CYCURSOR), LR_DEFAULTCOLOR);
    hand = cursor_offset_apply(hand);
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
        bnet_hd_show_hand();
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
    last_front_dialog = NULL;
    InterlockedExchange(&repaint_pending, FALSE);
    view = NULL;
    if (hand) {
        if (GetCursor() == hand) real_SetCursor(saved_cursor);
        while (visibility_increments) {
            real_ShowCursor(FALSE);
            --visibility_increments;
        }
        DestroyCursor(hand);
        hand = NULL;
    }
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
