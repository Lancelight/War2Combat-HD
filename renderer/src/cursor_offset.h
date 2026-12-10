#pragma once
#include <windows.h>

HCURSOR cursor_offset_apply(HCURSOR owned);
HANDLE WINAPI cursor_offset_load(HINSTANCE instance, LPCSTR name, UINT type, int cx, int cy, UINT flags);
