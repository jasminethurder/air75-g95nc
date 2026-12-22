#pragma once
#include "../Air.h"
#include <roapi.h>
#include <shlobj.h>
static SRWLOCK resultLock=SRWLOCK_INIT;
static AirResult lastAir={-1,0,3,0};
static LONG follow=1;
static HWND mainWindow;
static HANDLE keyboardChanged,queryNow;
static LONG sampleValue=-1;
int watch_start(HANDLE event,void (*arrival)(int));
// Deliver a known Air75 arrival without waiting for FindAllAsync to finish.
static LONG sequence;
static void fast_keyboard(int channel) {
    if(channel<=0 || !InterlockedCompareExchange(&follow,1,1))return;
    InterlockedIncrement(&sequence);
    InterlockedExchange(&sampleValue,channel);
    SetEvent(keyboardChanged);
}

static BOOL read_pair(const WCHAR *path) {
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    unsigned char key[33];DWORD count=0;
    BOOL ok=ReadFile(file,key,sizeof key,&count,NULL) && count==32 && air_pair(key,32);
    SecureZeroMemory(key,sizeof key);CloseHandle(file);
    return ok;
}
static BOOL load_pair(void){
    WCHAR dir[MAX_PATH+48]={0},file[MAX_PATH+48]={0};
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_LOCAL_APPDATA,NULL,0,dir)))return FALSE;
    wcscat(dir,L"\\Air75-G95NC");
    CreateDirectoryW(dir,NULL);
    wcscat(dir,L"\\Air75.key");
    if(GetFileAttributesW(dir)!=INVALID_FILE_ATTRIBUTES)return read_pair(dir);
    DWORD size=GetModuleFileNameW(NULL,file,MAX_PATH);
    WCHAR *name=wcsrchr(file,L'\\');
    if(!size || size>=MAX_PATH || !name)return FALSE;
    wcscpy(name+1,L"Air75.key");
    if(GetFileAttributesW(file)==INVALID_FILE_ATTRIBUTES || !CopyFileW(file,dir,TRUE))return FALSE;
    if(read_pair(dir))return TRUE;
    DeleteFileW(dir);return FALSE;
}
static DWORD WINAPI query_worker(LPVOID unused) {
    (void)unused;
    if(FAILED(RoInitialize(RO_INIT_MULTITHREADED)))return 1;
    BOOL watched=watch_start(queryNow,fast_keyboard);
    for(;;){
        if(InterlockedCompareExchange(&follow,1,1)) {
            LONG before=InterlockedCompareExchange(&sequence,0,0);
            int value=air_keyboard();
            if(before!=InterlockedCompareExchange(&sequence,0,0))continue;
            InterlockedExchange(&sampleValue,value);
            SetEvent(keyboardChanged);
        }
        DWORD ms=InterlockedCompareExchange(&follow,1,1)?
            (sampleValue<0 ? 1100 : watched ? 20000 : 1100):INFINITE;
        if(WaitForSingleObject(queryNow,ms)==WAIT_OBJECT_0) Sleep(20);
    }
}
static DWORD WINAPI keyboard_worker(LPVOID unused) {
    (void)unused;
    WSADATA net;
    if(WSAStartup(MAKEWORD(2,2),&net))return 1;
    HANDLE events[]={keyboardChanged,WSACreateEvent()};
    if(!events[1])return 1;
    HANDLE query=CreateThread(NULL,0,query_worker,NULL,0,NULL);
    if(query)CloseHandle(query);
    SOCKET sock=INVALID_SOCKET;
    int sample=-2;
    for(;;) {
        if(!InterlockedCompareExchange(&follow,1,1)){
            air_reset();sock=INVALID_SOCKET;
            WaitForSingleObject(keyboardChanged,INFINITE);
            sample=-2;
            continue;
        }
        AirResult r=air_poll(3,sample);
        if(sock!=(SOCKET)air_socket()) {
            sock=(SOCKET)air_socket();
            if(sock!=INVALID_SOCKET && WSAEventSelect(sock,events[1],FD_READ)) {
                air_reset();sock=INVALID_SOCKET;
            }
        }
        AcquireSRWLockExclusive(&resultLock);
        lastAir=r;
        ReleaseSRWLockExclusive(&resultLock);
        if(r.target)PostMessageW(mainWindow,AUTO_SELECT,(WPARAM)r.target,0);
        DWORD wake=WaitForMultipleObjects(sock==INVALID_SOCKET?1:2,events,FALSE,(DWORD)air_delay());
        sample=-2;
        if(wake==WAIT_OBJECT_0)sample=InterlockedCompareExchange(&sampleValue,0,0);
        else if(wake==WAIT_OBJECT_0+1){
            WSANETWORKEVENTS received;
            WSAEnumNetworkEvents(sock,events[1],&received);
        }else if(wake==WAIT_FAILED)Sleep(500);
    }
}

static void add_follow(HMENU menu) {
    AcquireSRWLockShared(&resultLock);
    AirResult r=lastAir;
    ReleaseSRWLockShared(&resultLock);
    BOOL enabled=InterlockedCompareExchange(&follow,1,1);
    AppendMenuW(menu,MF_STRING|(enabled?MF_CHECKED:0),FOLLOW,L"跟随 Air75 V3 蓝牙切换");
    if(enabled) {
        const WCHAR *status=r.network<0 ? L"缺少 Air75.key，仅限手动切换" : r.keyboard<0 ? L"正在检测蓝牙，若持续无响应请检查连接" :
            r.keyboard==0 ? L"电脑 3   ·   等待键盘连接" : L"电脑 3   ·   Air75 V3 已连接";
        AppendMenuW(menu,MF_STRING|MF_GRAYED,0,status);
        if(!r.network && r.keyboard>=0) AppendMenuW(menu,MF_STRING|MF_GRAYED,0,L"局域网联动不可用");
    }
}
