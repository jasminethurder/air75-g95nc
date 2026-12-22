#include <Carbon/Carbon.h>
#include "Display.h"
// Register only Ctrl+Option+1/2/3. No event tap or capture of typed text.
static EventHotKeyRef keys[3];
static EventHandlerRef handler;
static void (*sendCommand)(int);
static bool held[3];
static OSStatus process(EventHandlerCallRef next, EventRef event, void *context) {
    (void)next;(void)context;
    EventHotKeyID id;
    if(GetEventParameter(event,kEventParamDirectObject,typeEventHotKeyID,NULL,sizeof(id),NULL,&id) ||
       id.signature!='G95D' || id.id<1 || id.id>3)return eventNotHandledErr;
    bool down=GetEventKind(event)==kEventHotKeyPressed;
    bool fire=down && !held[id.id-1];
    held[id.id-1]=down;
    if(fire && sendCommand)sendCommand((int)id.id);
    return noErr;
}
int direct_keys(int enabled,void (*callback)(int)) {
    for(int i=0;i<3;i++){
        if(keys[i])UnregisterEventHotKey(keys[i]);
        keys[i]=NULL;held[i]=false;
    }
    sendCommand=NULL;
    if(!enabled)return 1;
    if(!handler){
        EventTypeSpec events[]={{kEventClassKeyboard,kEventHotKeyPressed},
                                {kEventClassKeyboard,kEventHotKeyReleased}};
        if(InstallApplicationEventHandler(process,2,events,NULL,&handler))return 0;
    }
    UInt32 codes[]={kVK_ANSI_1,kVK_ANSI_2,kVK_ANSI_3};
    for(UInt32 i=0;i<3;i++){
        if(RegisterEventHotKey(codes[i],controlKey|optionKey,(EventHotKeyID){'G95D',i+1},
            GetApplicationEventTarget(),kEventHotKeyExclusive,&keys[i])){
            direct_keys(0,NULL);
            return 0;
        }
    }
    sendCommand=callback;
    return 1;
}
