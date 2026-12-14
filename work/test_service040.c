#include "FreeRDP/server/shadow/Win/surface_service_desktop.h"
#include <assert.h>
#include <stdio.h>
static DWORD WINAPI tls_probe(LPVOID ignored){
 assert(whd_bound_desktop==NULL);
 whd_bound_desktop=(HDESK)(ULONG_PTR)2;
 return 0;
}
int main(void){
 whd_bound_desktop=(HDESK)(ULONG_PTR)1;
 HANDLE worker=CreateThread(NULL,0,tls_probe,NULL,0,NULL);assert(worker);
 assert(WaitForSingleObject(worker,5000)==WAIT_OBJECT_0);CloseHandle(worker);
 assert(whd_bound_desktop==(HDESK)(ULONG_PTR)1);whd_bound_desktop=NULL;
 puts("PASS capture and input desktop handles are thread-local");
 assert(whd_service_desktop_policy(FALSE,L"",L"Default",L"Default"));
 assert(!whd_service_desktop_policy(FALSE,L"",L"Winlogon",L"Winlogon"));
 assert(!whd_service_desktop_policy(FALSE,L"Winlogon",L"Winlogon",L"Winlogon"));
 assert(!whd_service_desktop_policy(TRUE,L"Other",L"Other",L"Other"));
 assert(!whd_service_desktop_policy(TRUE,L"Winlogon",L"Default",L"Winlogon"));
 assert(!whd_service_desktop_policy(TRUE,L"Default",L"Winlogon",L"Default"));
 assert(!whd_service_desktop_policy(TRUE,L"Winlogon",L"Winlogon",L"Default"));
 assert(whd_service_desktop_policy(TRUE,L"Winlogon",L"Winlogon",L"Winlogon"));
 assert(whd_service_desktop_policy(TRUE,L"default",L"Default",L"Default"));
 assert(whd_service_desktop_policy(TRUE,L"follow-input",L"Default",L"Default"));
 assert(whd_service_desktop_policy(TRUE,L"follow-input",L"Winlogon",L"Winlogon"));
 assert(!whd_service_desktop_policy(TRUE,L"follow-input",L"Winlogon",L"Default"));
 assert(!whd_service_desktop_policy(TRUE,L"follow-input",L"Other",L"Other"));
 assert(!whd_service_desktop_policy(FALSE,L"follow-input",L"Winlogon",L"Winlogon"));
 if(!whd_process_is_system()) {SetEnvironmentVariableW(L"WINHOME_DESK_SERVICE_DESKTOP",L"Winlogon");assert(!whd_input_desktop_available());SetEnvironmentVariableW(L"WINHOME_DESK_SERVICE_DESKTOP",NULL);}
 puts("PASS normal/secure desktop policy, transition rejection, SYSTEM requirement and environment spoof rejection");
 return 0;
}
