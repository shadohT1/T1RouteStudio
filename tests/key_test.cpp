// Isolated fixture only. Exercise the client's real input maps without Windows input.
#include <windows.h>
#include <cstring>
namespace {
struct KeyEvent {
    DWORD header[8], instance;
    float value;
    BYTE device, object, code, action, ascii, mods;
};
static_assert(sizeof(KeyEvent)==0x30);
using Callback = const char* (__cdecl*)(void*,int,int,const char**);
const char* __cdecl press(void*,int,int argc,const char** argv) {
    if (argc!=2) return "bad test";
    auto game = *reinterpret_cast<BYTE**>(0x7510d8);
    if (!game) return "no game";
    auto manager = *reinterpret_cast<void**>(game+0x10c);
    if (!manager) return "no input";
    auto send = [&](BYTE code,bool down,BYTE axis=0,float delta=0) {
        KeyEvent e{};
        e.header[1] = 0x416;
        e.header[5] = 0xffffffff;
        e.value = down ? 1.f : 0.f;
        e.device = 3;
        e.object = 10;
        e.code = code;
        e.action = down ? 1 : 2;
        if (axis) {
            e.device=2; e.object=axis;
            if (axis!=2) {e.action=3; e.value=delta;}
        }
        using Process = int (__thiscall*)(void*,KeyEvent*);
        reinterpret_cast<Process>(0x52ba60)(manager,&e);
    };
    if (!strcmp(argv[1],"click")) {
        send(0,true,2); send(0,false,2);
        return "click";
    }
    if (!strcmp(argv[1],"spawn") || !strcmp(argv[1],"row")) {
        // 800x600. The panel remembers the last relative pointer position.
        static float x=400,y=300;
        bool spawn=!strcmp(argv[1],"spawn");
        float nextX=spawn?106.f:210.f,nextY=spawn?62.f:168.f;
        send(0,true,11,nextX-x);
        send(0,true,12,nextY-y);
        x=nextX; y=nextY;
        send(0,true,2); send(0,false,2);
        return spawn?"spawn":"row";
    }
    if (!strcmp(argv[1],"forward")) {send(0x11,true);return "w";}
    if (!strcmp(argv[1],"release")) {send(0x11,false);return "w up";}
    BYTE cycle = !strcmp(argv[1],"next") ? 0x34 : !strcmp(argv[1],"previous") ? 0x33 :
                 !strcmp(argv[1],"customNext") ? 0x57 : !strcmp(argv[1],"customPrevious") ? 0x58 : 0;
    if (cycle) { send(cycle,true); send(cycle,false); return "cycle"; }
    bool start=!strcmp(argv[1],"start"),save=!strcmp(argv[1],"save");
    bool alt = start || save || strcmp(argv[1],"default")==0;
    if (alt) send(0x38,true);
    BYTE key = start ? 0x22 : save ? 0x23 : alt ? 0x13 : 0x42;
    send(key,true);
    send(key,false);
    if (alt) send(0x38,false);
    return "ok";
}
}
BOOL WINAPI DllMain(HINSTANCE,DWORD reason,LPVOID) {
    if (reason!=DLL_PROCESS_ATTACH) return TRUE;
    char desktop[128]{};
    DWORD bytes = 0;
    if (!GetUserObjectInformationA(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof desktop,&bytes)
        || strncmp(desktop,"T1RouterTest_",13)) return FALSE;
    void* console = *reinterpret_cast<void**>(0x6e284c);
    if (!console) return FALSE;
    using Add = void (__thiscall*)(void*,int,const char*,Callback,int);
    reinterpret_cast<Add>(0x403600)(console,1,"RouterTestPress",press,0);
    return TRUE;
}
