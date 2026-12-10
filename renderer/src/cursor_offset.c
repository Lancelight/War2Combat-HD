#include "cursor_offset.h"
#include <ctype.h>
#include <stdlib.h>

static POINT read_offset(void)
{
    char value[128];
    DWORD count = GetPrivateProfileStringA("Cursor", "Offset", "", value, sizeof(value), ".\\plugin\\HardwareCursor.ini");
    POINT zero = {0, 0};
    if (!count || count == sizeof(value) - 1) return zero;

    char *p = value;
    int n[4];
    for (int i = 0; i < 4; ++i) {
        while (isspace((unsigned char)*p)) ++p;
        if (!isdigit((unsigned char)*p)) return zero;
        long v = strtol(p, &p, 10);
        if (v > 1024) return zero;
        n[i] = (int)v;
        while (isspace((unsigned char)*p)) ++p;
        if (*p != (i == 3 ? '\0' : ',')) return zero;
        ++p;
    }
    POINT offset = {n[3] - n[2], n[1] - n[0]};
    return offset;
}

/* Pad only when the translated hotspot would fall outside the bitmap. */
static HBITMAP pad_bitmap(HBITMAP src, BITMAP size, int w, int h, int x, int y, BOOL mask)
{
    HBITMAP dst = CreateBitmap(w, h, 1, mask ? 1 : 32, NULL);
    HDC from = CreateCompatibleDC(NULL), to = CreateCompatibleDC(NULL);
    HGDIOBJ old_src = from ? SelectObject(from, src) : NULL;
    HGDIOBJ old_dst = to && dst ? SelectObject(to, dst) : NULL;
    BOOL ok = old_src && old_dst && PatBlt(to, 0, 0, w, h, mask ? WHITENESS : BLACKNESS) &&
        BitBlt(to, x, y, size.bmWidth, size.bmHeight, from, 0, 0, SRCCOPY);
    if (old_src) SelectObject(from, old_src);
    if (old_dst) SelectObject(to, old_dst);
    if (from) DeleteDC(from);
    if (to) DeleteDC(to);
    if (!ok && dst) { DeleteObject(dst); dst = NULL; }
    return dst;
}

HCURSOR cursor_offset_apply(HCURSOR owned)
{
    POINT delta = read_offset();
    ICONINFO info;
    if ((!delta.x && !delta.y) || !owned || !GetIconInfo(owned, &info)) return owned;

    HCURSOR replacement = NULL;
    BITMAP size;
    if (info.hbmColor && GetObject(info.hbmColor, sizeof(size), &size)) {
        int hx = (int)info.xHotspot - delta.x, hy = (int)info.yHotspot - delta.y;
        int left = max(-hx, 0), top = max(-hy, 0);
        int w = left + max(size.bmWidth, hx + 1), h = top + max(size.bmHeight, hy + 1);
        info.xHotspot = hx + left;
        info.yHotspot = hy + top;
        if (w == size.bmWidth && h == size.bmHeight) {
            replacement = CreateIconIndirect(&info);
        } else {
            ICONINFO padded = info;
            padded.hbmColor = pad_bitmap(info.hbmColor, size, w, h, left, top, FALSE);
            padded.hbmMask = pad_bitmap(info.hbmMask, size, w, h, left, top, TRUE);
            if (padded.hbmColor && padded.hbmMask) replacement = CreateIconIndirect(&padded);
            if (padded.hbmColor) DeleteObject(padded.hbmColor);
            if (padded.hbmMask) DeleteObject(padded.hbmMask);
        }
    }
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    if (!replacement) return owned;
    DestroyCursor(owned);
    return replacement;
}

HANDLE WINAPI cursor_offset_load(HINSTANCE instance, LPCSTR name, UINT type, int cx, int cy, UINT flags)
{
    BOOL file_cursor = type == IMAGE_CURSOR && (flags & LR_LOADFROMFILE) && !(flags & LR_SHARED);
    if (file_cursor && !cx && !cy) {
        char size[32];
        GetPrivateProfileStringA("Cursor", "Size", "0", size, sizeof(size), ".\\plugin\\HardwareCursor.ini");
        /* Combat measures this temporary handle, then reloads the original HD
           image at the final size. A 32 px hand belongs to the 480 line game. */
        if (atof(size) == 0.0)
            return LoadImageA(instance, name, type, 32, 32, flags);
    }
    HANDLE loaded = LoadImageA(instance, name, type, cx, cy, flags);
    /* Combat first probes the native size, then loads the scaled cursor. */
    if ((cx > 0 || cy > 0) && file_cursor)
        return cursor_offset_apply(loaded);
    return loaded;
}
