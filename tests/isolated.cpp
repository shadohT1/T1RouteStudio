// Tribes can ignore SW_HIDE. Never run the smoke test on the input desktop.
#include <windows.h>
#include <cstdio>
int main() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    wchar_t name[96];
    swprintf_s(name,L"T1RouterTest_%lu_%llu", GetCurrentProcessId(), GetTickCount64());
    HDESK desktop = CreateDesktopW(name,nullptr,nullptr,0,
        DESKTOP_CREATEWINDOW | DESKTOP_READOBJECTS | DESKTOP_WRITEOBJECTS, nullptr);
    if (!desktop) {
        std::printf("Cannot create noninteractive desktop (%lu)\n",GetLastError());
        return 2;
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.lpDesktop = name;
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION child{};
    wchar_t cmd[] = L"Tribes.exe +exec smoke.cs";
    wchar_t routes[MAX_PATH]{};
    auto size=GetFullPathNameW(L"MyRoutes",MAX_PATH,routes,nullptr);
    if (!size || size>=MAX_PATH || !SetEnvironmentVariableW(L"T1ROUTER_MYROUTES",routes)) return 2;
    if (!CreateProcessW(L".\\Tribes.exe",cmd,nullptr,nullptr,FALSE,CREATE_NO_WINDOW,
                        nullptr,nullptr,&startup,&child)) {
        std::printf("Isolated launch failed (%lu)\n",GetLastError());
        CloseDesktop(desktop);
        return 3;
    }
    CloseHandle(child.hThread);
    DWORD code = 1;
    if (WaitForSingleObject(child.hProcess,70000) != WAIT_OBJECT_0) {
        std::puts("Isolated Tribes timed out");
        TerminateProcess(child.hProcess, 4);
        WaitForSingleObject(child.hProcess, 3000);
    }
    GetExitCodeProcess(child.hProcess, &code);
    std::printf("Isolated Tribes exit 0x%08lx\n",code);
    CloseHandle(child.hProcess);
    CloseDesktop(desktop);
    return code == 0 ? 0 : 1;
}
