#include "../Air.h"
#include <IOKit/IOKitLib.h>
#include <ctype.h>
#include <string.h>

static bool property(io_registry_entry_t obj,CFStringRef name,char *text,int size) {
    CFTypeRef value=IORegistryEntryCreateCFProperty(obj,name,NULL,0);
    if(!value) return false;
    bool ok=CFGetTypeID(value)==CFStringGetTypeID() &&
        CFStringGetCString(value,text,size,kCFStringEncodingUTF8);
    CFRelease(value);
    return ok;
}
int air_keyboard(void) {
    io_iterator_t it=0;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IOHIDEventService"),&it)) return -1;
    io_object_t item;
    int status=0;
    while((item=IOIteratorNext(it))) {
        char name[160],transport[100];
        if(property(item,CFSTR("Product"),name,sizeof(name)) &&
            property(item,CFSTR("Transport"),transport,sizeof(transport)) &&
            !strncasecmp(transport,"Bluetooth",9)) {
            char *p=strcasestr(name,"Air75 V3");
            if(p) {
                p+=8;
                int channel=(*p=='-' && p[1]>='1' && p[1]<='3' && !p[2]) ? p[1]-'0' : 4;
                if(status && status!=channel) status=-1;
                else status=channel;
            }
        }
        IOObjectRelease(item);
    }
    if(!IOIteratorIsValid(it)) status=-1;
    IOObjectRelease(it);
    return status;
}

// One pair of matching notifications, armed once for the lifetime of the app.
// No input monitoring permission or access to individual keyboard events.
#include <dispatch/dispatch.h>
static IONotificationPortRef notePort;
static io_iterator_t arrivals,removals;
static void (*changed)(void);
static void drain(void *initial,io_iterator_t list) {
    io_object_t item; bool seen=false;
    while((item=IOIteratorNext(list))) { seen=true; IOObjectRelease(item); }
    if(!initial && seen && changed)changed();
}
int air_subscribe(void (*callback)(void)) {
    if(notePort)return 1;
    notePort=IONotificationPortCreate(kIOMainPortDefault);
    if(!notePort)return 0;
    IONotificationPortSetDispatchQueue(notePort,dispatch_get_main_queue());
    changed=callback;
    if(IOServiceAddMatchingNotification(notePort,kIOFirstMatchNotification,
        IOServiceMatching("IOHIDEventService"),drain,NULL,&arrivals))goto fail;
    drain(&arrivals,arrivals);
    if(IOServiceAddMatchingNotification(notePort,kIOTerminatedNotification,
        IOServiceMatching("IOHIDEventService"),drain,NULL,&removals))goto fail;
    drain(&removals,removals);
    return 1;
fail:
    if(arrivals)IOObjectRelease(arrivals);
    IONotificationPortDestroy(notePort);notePort=NULL;return 0;
}
