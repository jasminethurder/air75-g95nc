#define COBJMACROS
#define INITGUID
#define UNICODE
#include <windows.h>
#include <stdbool.h>
#include <roapi.h>
#include <winstring.h>
#include <asyncinfo.h>
#include <windows.devices.enumeration.h>
#include "../Air.h"
typedef __x_ABI_CWindows_CDevices_CEnumeration_CIDeviceInformationStatics2 Factory;
typedef __FIAsyncOperation_1_Windows__CDevices__CEnumeration__CDeviceInformationCollection Op;
typedef __FIVectorView_1_Windows__CDevices__CEnumeration__CDeviceInformation List;
typedef __x_ABI_CWindows_CDevices_CEnumeration_CIDeviceInformation Device;
#define DROP(p) do { if(p) (p)->lpVtbl->Release(p); } while(0)
static HRESULT make_string(const WCHAR *text,HSTRING *s) {
    return WindowsCreateString(text,(UINT32)wcslen(text),s);
}
int g95_local(void) { return 3; }
static const WCHAR *bleFilter=L"System.Devices.Aep.ProtocolId:=\"{bb7bb05e-5972-42b5-94fc-76eaa7084d49}\" AND System.Devices.Aep.IsConnected:=System.StructuredQueryType.Boolean#True";
static int channel_for(Device *dev) {
    if(!dev)return 0;
    HSTRING name=NULL;
    int channel=0;
    if(SUCCEEDED(dev->lpVtbl->get_Name(dev,&name)) && name) {
        const WCHAR *s=WindowsGetStringRawBuffer(name,NULL);
        for(;s && *s;s++) if(!_wcsnicmp(s,L"Air75 V3",8)){
            s+=8;
            channel=(s[0]==L'-' && s[1]>=L'1' && s[1]<=L'3' && !s[2]) ? (int)(s[1]-L'0') : 4;
            break;
        }
    }
    WindowsDeleteString(name);
    return channel;
}
int air_keyboard(void) {
    // AEP.IsConnected distinguishes a live Bluetooth LE connection from a paired device.
    const WCHAR *filter=bleFilter;
    HSTRING cls=NULL,aqs=NULL;
    Factory *factory=NULL; Op *op=NULL; IAsyncInfo *info=NULL; List *list=NULL;
    int result=-1;
    if(FAILED(make_string(L"Windows.Devices.Enumeration.DeviceInformation",&cls)) ||
       FAILED(make_string(filter,&aqs))) goto done;
    if(FAILED(RoGetActivationFactory(cls,&IID___x_ABI_CWindows_CDevices_CEnumeration_CIDeviceInformationStatics2,(void**)&factory))) goto done;
    if(FAILED(factory->lpVtbl->FindAllAsyncWithKindAqsFilterAndAdditionalProperties(factory,
        aqs,NULL,DeviceInformationKind_AssociationEndpoint,&op)) || !op) goto done;
    if(FAILED(op->lpVtbl->QueryInterface(op,&IID_IAsyncInfo,(void**)&info))) goto done;
    AsyncStatus state=Started;
    for(int i=0;i<300;i++){
        if(FAILED(info->lpVtbl->get_Status(info,&state))) goto done;
        if(state!=Started) break;
        Sleep(10);
    }
    if(state!=Completed){ info->lpVtbl->Cancel(info); goto done; }
    if(FAILED(op->lpVtbl->GetResults(op,&list)) || !list) goto done;
    UINT32 size=0;
    if(FAILED(list->lpVtbl->get_Size(list,&size))) goto done;
    result=0;
    for(UINT32 i=0;i<size;i++){
        Device *dev=NULL;
        if(FAILED(list->lpVtbl->GetAt(list,i,&dev)) || !dev){result=-1;break;}
        result=channel_for(dev);
        DROP(dev);
        if(result) break;
    }
done:
    DROP(list); DROP(info); DROP(op); DROP(factory);
    WindowsDeleteString(aqs);WindowsDeleteString(cls);
    return result;
}

// Only AEP arrival/removal wakes the query worker. The UDP worker is independent
// of the device enumeration time. These process-lifetime callbacks are stateless.
typedef __x_ABI_CWindows_CDevices_CEnumeration_CIDeviceWatcher Watch;
typedef __x_ABI_CWindows_CDevices_CEnumeration_CIDeviceInformationUpdate Change;
static HANDLE wakeQuery;
static void (*notifyArrival)(int);
static void arrivalNotify(Watch *w,Device *dev){
    enum __x_ABI_CWindows_CDevices_CEnumeration_CDeviceWatcherStatus status;
    if(w && notifyArrival && SUCCEEDED(w->lpVtbl->get_Status(w,&status)) &&
       status==DeviceWatcherStatus_EnumerationCompleted) {
        int channel=channel_for(dev);
        if(channel)notifyArrival(channel);
    }
}
static void removalNotify(Watch *w,Change *data){(void)w;(void)data;}
static const IID agile={0x94ea2b94,0xe9cc,0x49e0,{0xc0,0xff,0xee,0x64,0xca,0x8f,0x5b,0x90}};
#define EVENT_IMPL(N,T,A) \
static HRESULT WINAPI N##Query(T *p,REFIID id,void **result) { \
    if(!result)return E_POINTER; *result=NULL; \
    if(!IsEqualIID(id,&IID_IUnknown) && !IsEqualIID(id,&agile) && !IsEqualIID(id,&IID_##T))return E_NOINTERFACE; \
    *result=p; return S_OK; } \
static ULONG WINAPI N##Ref(T *p){ (void)p;return 2; } \
static HRESULT WINAPI N##Fire(T *p,Watch *w,A *data){(void)p;N##Notify(w,data);SetEvent(wakeQuery);return S_OK;} \
static T##Vtbl N##Table={N##Query,N##Ref,N##Ref,N##Fire}; static T N={&N##Table}
EVENT_IMPL(arrival,__FITypedEventHandler_2_Windows__CDevices__CEnumeration__CDeviceWatcher_Windows__CDevices__CEnumeration__CDeviceInformation,Device);
EVENT_IMPL(removal,__FITypedEventHandler_2_Windows__CDevices__CEnumeration__CDeviceWatcher_Windows__CDevices__CEnumeration__CDeviceInformationUpdate,Change);

static Watch *watcher;
int watch_start(HANDLE event,void (*cb)(int)) {
    notifyArrival=cb;
    wakeQuery=event;
    HSTRING cls=NULL,filter=NULL;
    Factory *factory=NULL;
    EventRegistrationToken first,second;
    bool ok=SUCCEEDED(make_string(L"Windows.Devices.Enumeration.DeviceInformation",&cls)) &&
        SUCCEEDED(make_string(bleFilter,&filter)) &&
        SUCCEEDED(RoGetActivationFactory(cls,&IID___x_ABI_CWindows_CDevices_CEnumeration_CIDeviceInformationStatics2,(void**)&factory)) &&
        SUCCEEDED(factory->lpVtbl->CreateWatcherWithKindAqsFilterAndAdditionalProperties(factory,
            filter,NULL,DeviceInformationKind_AssociationEndpoint,&watcher)) &&
        SUCCEEDED(watcher->lpVtbl->add_Added(watcher,&arrival,&first)) &&
        SUCCEEDED(watcher->lpVtbl->add_Removed(watcher,&removal,&second)) &&
        SUCCEEDED(watcher->lpVtbl->Start(watcher));
    WindowsDeleteString(filter);WindowsDeleteString(cls);DROP(factory);
    if(!ok){DROP(watcher);watcher=NULL;}
    return ok;
}
