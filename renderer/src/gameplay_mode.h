#ifndef WAR2_GAMEPLAY_MODE_H
#define WAR2_GAMEPLAY_MODE_H
#include <windows.h>

/* Ordinary launches use the released renderer. Keep the explicit native
   sprite test selectable and honor an explicit gameplay mode override. */
static inline int gameplay_renderer_requested(int native_test){
    char value[2];
    DWORD length=GetEnvironmentVariableA("WAR2_GAMEPLAY_RENDERER",value,sizeof(value));
    return length==0?!native_test:length==1 && value[0]=='1';
}
#endif
