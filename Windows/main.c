#define UNICODE
#define _UNICODE
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <physicalmonitorenumerationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <wchar.h>
#include "../inputs.h"

static const wchar_t className[]=L"Local.G95NC.InputSelector.1";
static const wchar_t title[]=L"切换输入源 · G95NC";
static const wchar_t *labels[]={L"",L"电脑 1\tHDMI 2",L"电脑 2\tDisplayPort",L"电脑 3\tHDMI 3"};
enum { TRAY=WM_APP+1, SHOW_MENU=WM_APP+2, AUTO_SELECT=WM_APP+3, REFRESH=10, QUIT=11, FOLLOW=12, UPDATE_APP=13, DIRECT_KEYS=14, VERIFY_MANUAL=15 };
#include "Worker.h"
#include "Update.h"
static NOTIFYICONDATAW tray;
static UINT taskbarReady;
static BOOL menuBusy=FALSE;

static BOOL directEnabled;
static BOOL keyConflict;
static WCHAR timing[100];
static const WCHAR prefs[]=L"Software\\Air75-G95NC";
static DWORD ticket;
static int pendingCheck;
static void set_keys(HWND window,BOOL on,BOOL persist) {
    for(int i=1;i<=3;i++) UnregisterHotKey(window,i);
    keyConflict=FALSE;directEnabled=on;
    for(int i=1;on && i<=3;i++){
        if(!RegisterHotKey(window,i,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,'0'+i)){
            for(int j=1;j<i;j++)UnregisterHotKey(window,j);
            keyConflict=TRUE;directEnabled=FALSE;break;
        }
    }
    if(persist){
        DWORD off=!on;
        RegSetKeyValueW(HKEY_CURRENT_USER,prefs,L"DisableKeys",REG_DWORD,&off,sizeof off);
    }
}
typedef struct { HMONITOR monitor; int found; BOOL ambiguous; BOOL split; } Search;
static int device_type(const WCHAR *path) {
    // EDD_GET_DEVICE_INTERFACE_NAME and legacy PNP ID formats.
    if(!path) return 0;
    const WCHAR *name=wcschr(path,L'#');
    if(!name) name=wcschr(path,L'\\');
    if(!name || !name[1]) return 0;
    ++name;
    if(_wcsnicmp(name,L"SAM",3)!=0 || wcslen(name)<7) return 0;
    if(name[7]!=0 && name[7]!=L'#' && name[7]!=L'\\') return 0;
    WCHAR model[5]={0};
    wmemcpy(model,name+3,4);
    unsigned long id=wcstoul(model,NULL,16);
    if(g95nc(0x4c2d,(uint16_t)id)) return 1;
    if(id==0x741e || id==0x747d || id==0x747a || id==0x73d3) return 2;
    return 0;
}
static BOOL CALLBACK inspect(HMONITOR m,HDC dc,LPRECT rect,LPARAM data) {
    (void)dc; (void)rect;
    Search *s=(Search*)data;
    MONITORINFOEXW mi={0}; mi.cbSize=sizeof mi;
    if(!GetMonitorInfoW(m,(MONITORINFO*)&mi)) return TRUE;
    DWORD attached=0, matches=0;
    for(DWORD n=0;n<128;n++) {
        DISPLAY_DEVICEW dev={0}; dev.cb=sizeof dev;
        if(!EnumDisplayDevicesW(mi.szDevice,n,&dev,EDD_GET_DEVICE_INTERFACE_NAME)) break;
        if(!(dev.StateFlags&DISPLAY_DEVICE_ACTIVE)) continue;
        attached++;
        int kind=device_type(dev.DeviceID);
        if(kind==1) matches++;
        if(kind==2) s->split=TRUE;
    }
    if(matches) {
        if(attached!=1 || matches!=1) s->ambiguous=TRUE;
        s->found++; s->monitor=m;
    }
    return TRUE;
}
static HANDLE find_display(const WCHAR **error) {
    Search search={0};
    if(!EnumDisplayMonitors(NULL,NULL,inspect,(LPARAM)&search) || !search.found) {
        *error=search.split ? L"请先关闭分屏或画中画" : L"未找到 G95NC，请检查连接后刷新";
        return NULL;
    }
    DWORD count=0;
    if(search.ambiguous || search.found!=1 ||
       !GetNumberOfPhysicalMonitorsFromHMONITOR(search.monitor,&count) || count!=1) {
        *error=L"无法唯一确定显示器，请检查连接或镜像设置";
        return NULL;
    }
    PHYSICAL_MONITOR display;
    if(!GetPhysicalMonitorsFromHMONITOR(search.monitor,1,&display)) {
        *error=L"无法打开显示器，请刷新重试";
        return NULL;
    }
    return display.hPhysicalMonitor;
}
static int read_source(HANDLE monitor) {
    MC_VCP_CODE_TYPE type; DWORD value=0,max=0;
    for(int attempt=0;attempt<2;attempt++) {
        if(attempt) Sleep(120);
        if(GetVCPFeatureAndVCPFeatureReply(monitor,0x60,&type,&value,&max))
            return (int)value;
    }
    return -1;
}
static void notice(HWND window,const WCHAR *s) {
    MessageBoxW(window,s,title,MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND);
}
static void select_pc(HWND window,int pc,BOOL automatic,BOOL direct) {
    ULONGLONG started=GetTickCount64();
    KillTimer(window,VERIFY_MANUAL);
    ticket++;
    int target=source_for(pc);
    if(target<0) return;
    const WCHAR *error=NULL;
    HANDLE h=find_display(&error);
    if(!h){ if(!automatic) notice(window,error);return; }
    int shown=automatic ? pc_for(read_source(h)) : 0;
    if(shown==pc || (automatic && pc!=3 && shown!=3)){ DestroyPhysicalMonitor(h); return; }
    if(automatic)Sleep(10);
    BOOL accepted=SetVCPFeature(h,0x60,(DWORD)target);
    DestroyPhysicalMonitor(h);
    if(accepted) {
        const WCHAR *method=automatic?(pc==3?L"蓝牙接入":L"局域网"):(direct?L"快捷键":L"菜单");
        swprintf(timing,100,L"上次发出指令 · %ls → 电脑 %d · %llu ms",method,pc,GetTickCount64()-started);
    }
    if(automatic) return;
    if(!accepted){
        notice(window,L"未能确认指令已发送。若画面没有变化，请检查 DDC/CI 和连接线。");
        return;
    }
    if(!direct) {pendingCheck=pc;SetTimer(window,VERIFY_MANUAL,950,NULL);}
}
static void verify_later(HWND window){
    KillTimer(window,VERIFY_MANUAL);
    DWORD expected=ticket;
    const WCHAR *error=NULL;
    HANDLE h=find_display(&error);
    if(!h)return;
    int after=read_source(h);
    DestroyPhysicalMonitor(h);
    if(expected==ticket && after>=0 && pc_for(after)!=pendingCheck)
        notice(window,L"已发送指令，但未确认切换。请检查目标电脑的信号和显示器固件。");
}
static void popup(HWND window) {
    if(menuBusy) return;
    menuBusy=TRUE;
    const WCHAR *error=NULL;
    HANDLE h=find_display(&error);
    int source=h ? read_source(h) : -1;
    if(h) DestroyPhysicalMonitor(h);
    int current=pc_for(source);
    HMENU menu=CreatePopupMenu();
    AppendMenuW(menu,MF_STRING|MF_GRAYED,0,L"切换输入源   ·   Odyssey G95NC");
    if(error || source<0)
        AppendMenuW(menu,MF_STRING|MF_GRAYED,0,error ? error : L"无法读取当前输入，仍可尝试切换");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    for(int i=1;i<=3;i++) {
        UINT flags=MF_STRING;
        if(!h) flags|=MF_GRAYED;
        if(current==i) flags|=MF_CHECKED|MF_GRAYED;
        AppendMenuW(menu,flags,(UINT_PTR)i,labels[i]);
    }
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    add_follow(menu);
    AppendMenuW(menu,MF_STRING|(directEnabled?MF_CHECKED:0),DIRECT_KEYS,
        keyConflict?L"快捷键冲突，点击重试":L"只切画面\tCtrl + Alt + 1 / 2 / 3");
    if(timing[0])AppendMenuW(menu,MF_STRING|MF_GRAYED,0,timing);
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING,REFRESH,L"刷新");
    BOOL working=InterlockedCompareExchange(&updating,0,0)!=0;
    AppendMenuW(menu,MF_STRING|(working?MF_GRAYED:0),UPDATE_APP,working ? L"正在检查更新…" : L"一键更新\t1.3.0");
    AppendMenuW(menu,MF_STRING|(working?MF_GRAYED:0),QUIT,L"退出");
    POINT pos;
    GetCursorPos(&pos);
    SetForegroundWindow(window);
    UINT action=TrackPopupMenuEx(menu,TPM_RIGHTBUTTON|TPM_RETURNCMD|TPM_NONOTIFY,
                                pos.x,pos.y,window,NULL);
    DestroyMenu(menu);
    PostMessageW(window,WM_NULL,0,0);
    if(action==QUIT) DestroyWindow(window);
    else if(action==UPDATE_APP) start_update(window);
    else if(action==REFRESH) PostMessageW(window,SHOW_MENU,0,0);
    else if(action==DIRECT_KEYS) {
        set_keys(window,!directEnabled,TRUE);
        PostMessageW(window,SHOW_MENU,0,0);
    }
    else if(action==FOLLOW) {
        InterlockedExchange(&follow,!InterlockedCompareExchange(&follow,1,1));
        SetEvent(keyboardChanged);SetEvent(queryNow);
        PostMessageW(window,SHOW_MENU,0,0);
    }
    else if(h && action>=1 && action<=3) select_pc(window,(int)action,FALSE,FALSE);
    menuBusy=FALSE;
}
static LRESULT CALLBACK handle(HWND window,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==taskbarReady && taskbarReady) {
        Shell_NotifyIconW(NIM_ADD,&tray);return 0;
    }
    switch(msg){
        case WM_HOTKEY:
            if(directEnabled && wp>=1 && wp<=3 && HIWORD(lp)=='0'+wp &&
               (LOWORD(lp)&~MOD_NOREPEAT)==(MOD_CONTROL|MOD_ALT)){
                if(menuBusy) EndMenu();
                select_pc(window,(int)wp,FALSE,TRUE);
            }
            return 0;
        case WM_TIMER:
            if(wp==VERIFY_MANUAL)verify_later(window);
            return 0;
        case AUTO_SELECT:
            if(wp>=1 && wp<=3 && InterlockedCompareExchange(&follow,1,1)) {
                AcquireSRWLockShared(&resultLock);
                int channel=lastAir.keyboard;
                ReleaseSRWLockShared(&resultLock);
                if(((int)wp==3 && channel>0) || (int)wp!=3) {
                    if(menuBusy) EndMenu();
                    select_pc(window,(int)wp,TRUE,FALSE);
                }
            }
            return 0;
        case TRAY:
            if(lp==WM_LBUTTONUP || lp==WM_RBUTTONUP || lp==NIN_KEYSELECT) popup(window);
            return 0;
        case SHOW_MENU: popup(window);return 0;
        case WM_DESTROY:
            set_keys(window,FALSE,FALSE);
            Shell_NotifyIconW(NIM_DELETE,&tray);
            PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(window,msg,wp,lp);
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE previous,LPSTR args,int show) {
    (void)previous; (void)args; (void)show;
    wait_prior(args);
    HWND prior=FindWindowW(className,NULL);
    if(prior) {
        DWORD pid=0;GetWindowThreadProcessId(prior,&pid);
        if(pid) AllowSetForegroundWindow(pid);
        PostMessageW(prior,SHOW_MENU,0,0); return 0;
    }
    WNDCLASSW cls={0};cls.hInstance=instance;cls.lpszClassName=className;
    cls.lpfnWndProc=handle;cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));
    if(!RegisterClassW(&cls)) return 1;
    taskbarReady=RegisterWindowMessageW(L"TaskbarCreated");
    HWND window=CreateWindowExW(WS_EX_TOOLWINDOW,className,title,WS_POPUP,0,0,0,0,
                                NULL,NULL,instance,NULL);
    if(!window) return 2;
    tray.cbSize=sizeof tray;tray.hWnd=window;tray.uID=1;
    tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;tray.uCallbackMessage=TRAY;
    tray.hIcon=cls.hIcon ? cls.hIcon : LoadIconW(NULL,IDI_APPLICATION);
    lstrcpynW(tray.szTip,title,128);
    if(!Shell_NotifyIconW(NIM_ADD,&tray)) {
        notice(window,L"无法创建通知区域图标，请重试。");
        DestroyWindow(window);return 3;
    }
    mainWindow=window;
    DWORD off=0,size=sizeof off;
    RegGetValueW(HKEY_CURRENT_USER,prefs,L"DisableKeys",RRF_RT_REG_DWORD,NULL,&off,&size);
    set_keys(window,!off,FALSE);
    load_pair();
    keyboardChanged=CreateEventW(NULL,FALSE,FALSE,NULL);
    queryNow=CreateEventW(NULL,FALSE,FALSE,NULL);
    HANDLE worker=CreateThread(NULL,0,keyboard_worker,NULL,0,NULL);
    if(worker) CloseHandle(worker);
    PostMessageW(window,SHOW_MENU,0,0);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
