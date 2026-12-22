#pragma once
#include <winhttp.h>
#include <bcrypt.h>
#include "VerifyKey.h"

#define VERSION L"1.4.1"
enum { CURRENT_BUILD = 10401 };
static LONG updating=0;
static BOOL sha(BYTE *bytes,DWORD size,BYTE out[32]){
    BCRYPT_ALG_HANDLE alg=NULL;
    BCRYPT_HASH_HANDLE ctx=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,NULL,0))return FALSE;
    BOOL ok=!BCryptCreateHash(alg,&ctx,NULL,0,NULL,0,0) &&
        !BCryptHashData(ctx,bytes,size,0) && !BCryptFinishHash(ctx,out,32,0);
    if(ctx) BCryptDestroyHash(ctx);
    BCryptCloseAlgorithmProvider(alg,0);
    return ok;
}
static DWORD manifest_version(BYTE *doc,DWORD size){
    if(size!=136 || memcmp(doc,"A75U",4))return 0;
    BYTE hash[32];
    if(!sha(doc,72,hash))return 0;
    BCRYPT_ALG_HANDLE alg=NULL;
    BCRYPT_KEY_HANDLE key=NULL;
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_ECDSA_P256_ALGORITHM,NULL,0))return 0;
    struct {BCRYPT_ECCKEY_BLOB header;BYTE xy[64];} blob={{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32},{0}};
    memcpy(blob.xy,points,sizeof points);
    BOOL ok=!BCryptImportKeyPair(alg,NULL,BCRYPT_ECCPUBLIC_BLOB,&key,(BYTE*)&blob,sizeof blob,0) &&
            !BCryptVerifySignature(key,NULL,hash,32,doc+72,64,0);
    if(key)BCryptDestroyKey(key);
    BCryptCloseAlgorithmProvider(alg,0);
    return ok ? ((DWORD)doc[4]<<24 | (DWORD)doc[5]<<16 | (DWORD)doc[6]<<8 | doc[7]) : 0;
}
static BOOL fetch_asset(const WCHAR *name,BYTE *buf,DWORD limit,DWORD *size){
    BOOL ok=FALSE;
    WCHAR path[192]=L"/jasminethurder/air75-g95nc/releases/latest/download/";
    wcscat(path,name);
    HINTERNET http=WinHttpOpen(L"Air75-G95NC/1.4",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,NULL,NULL,0);
    HINTERNET host=NULL,req=NULL;
    if(!http)return FALSE;
    WinHttpSetTimeouts(http,8000,10000,12000,20000);
    host=WinHttpConnect(http,L"github.com",INTERNET_DEFAULT_HTTPS_PORT,0);
    if(!host)goto done;
    req=WinHttpOpenRequest(host,L"GET",path,NULL,NULL,NULL,WINHTTP_FLAG_SECURE|WINHTTP_FLAG_REFRESH);
    if(!req || !WinHttpSendRequest(req,NULL,0,NULL,0,0,0) || !WinHttpReceiveResponse(req,NULL))goto done;
    DWORD status=0,len=sizeof(status);
    if(!WinHttpQueryHeaders(req,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&len,NULL)
       || status!=200) goto done;
    *size=0;
    while(*size<limit) {
        DWORD n=0;
        if(!WinHttpReadData(req,buf+*size,limit-*size,&n))goto done;
        if(!n){ok=*size>0;break;}
        *size+=n;
    }
done:
    if(req)WinHttpCloseHandle(req);
    if(host)WinHttpCloseHandle(host);
    WinHttpCloseHandle(http);
    return ok;
}
// Windows allows a running image to be renamed. Stage on the same volume and
// restore the original immediately if installation or launching fails.
static BOOL replace_exe(BYTE *bytes,DWORD len) {
    WCHAR self[MAX_PATH+64]={0},tmp[MAX_PATH+64],old[MAX_PATH+64],cmd[MAX_PATH+96];
    DWORD n=GetModuleFileNameW(NULL,self,MAX_PATH);
    if(!n || n>=MAX_PATH-36)return FALSE;
    DWORD pid=GetCurrentProcessId();
    swprintf(tmp,MAX_PATH+64,L"%ls.%lu.new",self,pid);
    swprintf(old,MAX_PATH+64,L"%ls.%lu.prev",self,pid);
    HANDLE file=CreateFileW(tmp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    DWORD count=0;
    BOOL ok=WriteFile(file,bytes,len,&count,NULL) && count==len && FlushFileBuffers(file);
    CloseHandle(file);
    if(!ok || !MoveFileW(self,old)){DeleteFileW(tmp);return FALSE;}
    if(!MoveFileW(tmp,self)){MoveFileW(old,self);DeleteFileW(tmp);return FALSE;}
    STARTUPINFOW si={0};si.cb=sizeof si;
    PROCESS_INFORMATION pi={0};
    swprintf(cmd,MAX_PATH+96,L"\"%ls\" --updated %lu",self,pid);
    if(!CreateProcessW(self,cmd,NULL,NULL,FALSE,0,NULL,NULL,&si,&pi)){
        if(MoveFileW(self,tmp)){MoveFileW(old,self);DeleteFileW(tmp);}
        return FALSE;
    }
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
    return TRUE;
}
static DWORD WINAPI update_worker(LPVOID arg) {
    HWND window=(HWND)arg;
    BYTE doc[137],hash[32];
    DWORD len=0;
    const WCHAR *message=L"无法访问 GitHub，当前版本保留。";
    if(fetch_asset(L"release.bin",doc,sizeof doc,&len)){
        DWORD build=manifest_version(doc,len);
        if(!build)message=L"更新签名校验失败，已保留当前版本。";
        else if(build<=CURRENT_BUILD)message=L"已是最新版本。";
        else {
            const DWORD limit=16*1024*1024;
            BYTE *data=malloc(limit);
            if(data && fetch_asset(L"G95NC.exe",data,limit,&len)){
                if(!sha(data,len,hash) || memcmp(hash,doc+40,32))message=L"更新文件校验失败，已保留当前版本。";
                else if(replace_exe(data,len)){
                    free(data);PostMessageW(window,WM_CLOSE,0,0);return 0;
                } else message=L"未能安装新版。请检查程序所在目录的写入权限。";
            }
            free(data);
        }
    }
    MessageBoxW(window,message,L"切换输入源 " VERSION,MB_OK|MB_ICONINFORMATION|MB_SETFOREGROUND);
    InterlockedExchange(&updating,0);return 0;
}
static void start_update(HWND window) {
    if(InterlockedCompareExchange(&updating,1,0))return;
    HANDLE thread=CreateThread(NULL,0,update_worker,window,0,NULL);
    if(thread)CloseHandle(thread);
    else InterlockedExchange(&updating,0);
}
static void wait_prior(const char *args) {
    if(!args || strncmp(args,"--updated ",10))return;
    DWORD old=strtoul(args+10,NULL,10);
    if(!old || old==GetCurrentProcessId())return;
    HANDLE h=OpenProcess(SYNCHRONIZE,FALSE,old);
    if(h){WaitForSingleObject(h,6000);CloseHandle(h);}
}
