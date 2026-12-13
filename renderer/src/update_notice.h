#ifndef WAR2_UPDATE_NOTICE_H
#define WAR2_UPDATE_NOTICE_H
#include <windows.h>
#define REMASTER_VERSION "2.0.1"
#define REMASTER_PRERELEASE 1
void update_notice_start(HWND owner);
BOOL update_notice_message(HWND owner, UINT message, WPARAM parameter);
#endif
