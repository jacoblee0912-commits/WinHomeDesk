/* Optional service desktop policy. Apache-2.0. */
#ifndef WHD_SERVICE_DESKTOP_H
#define WHD_SERVICE_DESKTOP_H
#include <windows.h>
#include <stdlib.h>
#include <wchar.h>

static BOOL whd_service_desktop_policy(BOOL system, const WCHAR* requested,
                                      const WCHAR* input, const WCHAR* thread) {
    if (!input || !thread) return FALSE;
    if (!requested || !requested[0])
        return _wcsicmp(input, L"Default") == 0 && _wcsicmp(thread, L"Default") == 0;
    if(_wcsicmp(requested,L"follow-input")==0)
        return system && (_wcsicmp(input,L"Default")==0 || _wcsicmp(input,L"Winlogon")==0)
            && _wcsicmp(input,thread)==0;
    return system && (_wcsicmp(requested,L"Default")==0 || _wcsicmp(requested,L"Winlogon")==0)
        && _wcsicmp(input,requested)==0 && _wcsicmp(thread,requested)==0;
}
static BOOL whd_process_is_system(void) {
    HANDLE token=NULL; BYTE buffer[256]; DWORD needed=0; BOOL result=FALSE;
    if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return FALSE;
    if(GetTokenInformation(token,TokenUser,buffer,sizeof(buffer),&needed))
        result=IsWellKnownSid(((TOKEN_USER*)buffer)->User.Sid,WinLocalSystemSid);
    CloseHandle(token);return result;
}
static BOOL whd_input_desktop_available(void) {
    HDESK input=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    WCHAR inputName[128]={0},threadName[128]={0},requested[128]={0};DWORD needed=0;
    if(!input)return FALSE;
    BOOL ok=GetUserObjectInformationW(input,UOI_NAME,inputName,sizeof(inputName),&needed);
    CloseDesktop(input);
    if(!ok||!GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,
                                      threadName,sizeof(threadName),&needed))return FALSE;
    DWORD length=GetEnvironmentVariableW(L"WINHOME_DESK_SERVICE_DESKTOP",requested,128);
    if(length>=128)return FALSE;
    return whd_service_desktop_policy(length?whd_process_is_system():FALSE,
                                     requested,inputName,threadName);
}
static BOOL whd_service_follow_input(void) {
    WCHAR mode[32]={0};return GetEnvironmentVariableW(L"WINHOME_DESK_SERVICE_DESKTOP",mode,32)<32
        && _wcsicmp(mode,L"follow-input")==0 && whd_process_is_system();
}
/* Thread-owned desktop handle. Close the previous handle only AFTER detaching.
 * Call only after releasing this thread's windows/hooks/capture resources.
 * No SwitchDesktop call: this never changes what the local user sees. */
#if defined(_MSC_VER)
static __declspec(thread) HDESK whd_bound_desktop;
#else
static __thread HDESK whd_bound_desktop;
#endif
static BOOL whd_attach_input_desktop(void) {
    if(!whd_service_follow_input())return whd_input_desktop_available();
    HDESK input=OpenInputDesktop(0,FALSE,MAXIMUM_ALLOWED);if(!input)return FALSE;
    WCHAR name[128]={0},current[128]={0};DWORD needed=0;
    BOOL ok=GetUserObjectInformationW(input,UOI_NAME,name,sizeof(name),&needed)
        && GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,current,sizeof(current),&needed);
    if(!ok||(_wcsicmp(name,L"Default")&&_wcsicmp(name,L"Winlogon"))){CloseDesktop(input);return FALSE;}
    if(_wcsicmp(name,current)==0){CloseDesktop(input);return TRUE;}
    if(!SetThreadDesktop(input)){CloseDesktop(input);return FALSE;}
    HDESK previous=whd_bound_desktop;whd_bound_desktop=input;if(previous)CloseDesktop(previous);
    return TRUE;
}
#endif
