// Synthetic Carbon events only. Never register shortcuts or talk to a display.
#include "../Mac/Keys.c"
#include <assert.h>
#include <stdio.h>
static int count,number;
static void selected(int pc){count++;number=pc;}
static OSStatus dispatchKey(UInt32 pc,UInt32 kind) {
    EventHotKeyID id={'G95D',pc};
    EventRef e=NULL;
    assert(!CreateEvent(NULL,kEventClassKeyboard,kind,GetCurrentEventTime(),kEventAttributeNone,&e));
    assert(!SetEventParameter(e,kEventParamDirectObject,typeEventHotKeyID,sizeof id,&id));
    OSStatus r=process(NULL,e,NULL);
    ReleaseEvent(e);
    return r;
}
int main(void) {
    sendCommand=selected;
    for(int i=1;i<=3;i++) {
        assert(!dispatchKey(i,kEventHotKeyPressed));
        assert(!dispatchKey(i,kEventHotKeyPressed));
        assert(!dispatchKey(i,kEventHotKeyReleased));
        assert(number==i && count==i);
    }
    assert(dispatchKey(4,kEventHotKeyPressed)==eventNotHandledErr && count==3);
    assert(!dispatchKey(1,kEventHotKeyPressed) && count==4);
    puts("Mac shortcut dispatch, key release and repeat suppression OK");
}
