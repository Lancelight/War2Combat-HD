#ifndef WAR2_UPDATE_NOTICE_H
#define WAR2_UPDATE_NOTICE_H
#include <windows.h>
#define REMASTER_VERSION "1.0.18"
void update_notice_start(HWND owner);
BOOL update_notice_message(HWND owner, UINT message, WPARAM parameter);
#endif
