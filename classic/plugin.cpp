#include "markers.h"
#include "lifecycle.h"
#include <detours.h>
#include <charconv>
#include <cstring>

namespace {
using namespace router;
using Callback = const char* (__cdecl*)(void*, int, int, const char**);
using AddCommand = void (__thiscall*)(void*, int, const char*, Callback, int);
using Print = void (__cdecl*)(void*, const char*, ...);
enum { Begin = 1, Finish, Cancel, Load, Step, Clear, Panel, Row, Status, World, Match, Life, ResetRows, StopTimed,
       NextRoute, PreviousRoute };

template<typename T> T at(uintptr_t addr) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(addr), sizeof value);
    return value;
}

// Check the engine layout and each entry point before installing classic callbacks.
bool supported() {
    uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if (base != 0x400000) return false;
    auto pe = base + at<DWORD>(base + 0x3c);
    return at<DWORD>(pe+8) == 0x4a969da6 && at<DWORD>(pe+80) == 0x35c000 &&
        at<DWORD>(0x403600) == 0x1024448b && at<DWORD>(0x4039b0) == 0x40103d83 &&
        at<DWORD>(0x519d00) == 0x00a164 && at<DWORD>(0x65cea4) == 0x4d1190 &&
        at<DWORD>(0x403680) == 0x0824548b && at<DWORD>(0x424dc0) == 0x0404ec81 &&
        at<DWORD>(0x523c20) == 0x5314ec83 && at<DWORD>(0x52bd30) == 0x80f18b56 &&
        at<DWORD>(0x484e30) == 0xa164ff6a;
}

struct Snapshot {
    uintptr_t stream{},player{};
    Time now{},epoch{};
    bool replay{},recording{},dead{};
    Point position{},velocity{},right{},ahead{};
    float damage{};
};

// Copy engine fields while the engine owns them. Keep SEH restricted to
// reading engine memory, separately from C++ objects and file operations.
bool snapshot(Snapshot& s,bool facing=false) {
    __try {
        s.now=at<Time>(0x6d4fac);
        s.stream=at<uintptr_t>(0x6d4fcc);
        if (!s.stream) return true;
        int mode=at<int>(s.stream+0x9f4);
        s.replay=mode==3;
        s.recording=mode==2 && !at<uint8_t>(0x6d66fc);
        if (s.replay || s.recording) s.epoch=at<Time>(s.stream+0x9b8);
        auto p=at<uintptr_t>(0x6d4fd8);
        if (!p || at<uintptr_t>(p)!=0x65cea4) return true;
        // Player::unpackUpdate keeps the local Player pointer during the death
        // camera. Its death flag is separate from the quantized damage level.
        if (!s.replay && at<uint8_t>(p+0x103d)) {
            s.dead=true;
            return true;
        }
        s.position=at<Point>(p+0xc8);
        s.velocity=at<Point>(p+0x1a8);
        s.damage=at<float>(p+0x748);
        if (facing) {
            s.right=at<Point>(p+0xa4);
            s.ahead=at<Point>(p+0xb0);
        }
        if (std::isfinite(s.position.dot(s.position)) && std::isfinite(s.damage)) s.player=p;
        return true;
    } __except (GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}
bool readName(uintptr_t stream,char (&name)[257]) {
    __try {
        if (!stream || stream!=at<uintptr_t>(0x6d4fcc)) return false;
        std::memcpy(name,reinterpret_cast<const void*>(stream+0x80),256);
        name[256]=0;
        return true;
    } __except (GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}
Recording current() {
    Snapshot s;
    char name[257];
    if (!snapshot(s) || !s.recording || !readName(s.stream,name)) return {};
    return {s.stream,s.epoch,at<Time>(0x74c938)-s.epoch,name};
}

struct Practice {
    Guide guide;
    uintptr_t stream{}, player{};
    Time start{}, previous{};
    unsigned index{};
    bool visible{};
    bool running{}, replay{};
    char cue[256]{};

    bool load(const char* id, const char* lead) {
        stream = 0;
        auto result = std::from_chars(id, id + strlen(id), index);
        if (result.ec != std::errc{} || *result.ptr || !index || index > 999999) return false;
        Snapshot s;
        if (!snapshot(s)) return false;
        stream=s.stream;
        player=s.player;
        running = false;
        previous = 0;
        replay=s.replay;
        if (!stream || (!replay && !player)) return false;
        if (replay) {
            if (!lead) return false;
            Time offset{};
            auto parsed = std::from_chars(lead, lead + strlen(lead), offset);
            if (parsed.ec != std::errc{} || *parsed.ptr) return false;
            char path[96],raw[257];
            sprintf_s(path, "recordings\\T1Router\\route%04u.rec", index);
            if (!readName(stream,raw)) return false;
            std::string name(raw);
            std::replace(name.begin(), name.end(), '/', '\\');
            if (_stricmp(name.c_str(),path)) return false;
            start = s.epoch+offset;
            running = true;
        }
        const auto* row=practiceRoute(index,replay);
        return row && readRoute(*row,guide);
    }

    bool valid(const Snapshot& s) const {
        return stream && stream==s.stream && replay==s.replay && (replay || player==s.player);
    }
    void stop() { stream=0; visible=false; guide={}; }
    const char* tick() {
        if (!stream) return "";
        Snapshot s;
        if (!snapshot(s,true) || !valid(s)) {
            stop();
            return "";
        }
        auto now = s.now;
        if (replay && int32_t(now-start) < 0) return "<jc>Starting route";
        Point pos = s.position;
        if (!running && (guide.position(0)-pos).length() <= 4.f) {
            running = true;
            start = now;
        }
        Time t = running ? now-start : 0;
        if (t >= guide.finishTime() || t < previous) {
            stop();
            notice("Route ended");
            return "<jc>Route ended";
        }
        uint32_t keys = running ? guide.buttons(previous || !replay ? previous : t,t) : 0;
        previous = t;
        visible = true;
        static char line[256];
        const char* phase = !running ? "Go to start" : guide.grab == UINT32_MAX ? "Run" :
                            t < guide.grab ? "Approach" : "Carry";
        char direction[128]{};
        if (!replay) {
            Point delta = guide.position(running ? std::min(guide.finishTime(),t+500) : 0)-pos;
            float side = delta.dot(s.right), ahead = delta.dot(s.ahead);
            sprintf_s(direction,"%s %.0f   %s %.0f   %s %.0f",
                ahead >= 0 ? "Ahead" : "Back", std::abs(ahead), side >= 0 ? "Right" : "Left",
                std::abs(side), delta.z >= 0 ? "Up" : "Down", std::abs(delta.z));
        }
        char controls[64];
        sprintf_s(controls,"%s%s%s%s",
            keys&1 ? "JET " : "", keys&2 ? "JUMP " : "", keys&4 ? "CROUCH " : "", keys&8 ? "TRIGGER" : "");
        sprintf_s(cue,"%s  %.1fs  %s   %s",phase,t/1000.,direction,controls);
        sprintf_s(line,"<jc><f1>%s  %.1fs  <f0>%s\n<f2>%s",phase,t/1000.,direction,controls);
        return line;
    }
};

Markers marks;
Practice practice;
Capture capture;
PlayerLife lives;
uintptr_t connection{};
const char* interruption="";
std::string mission;
int side=-1;
void interruptRun(const char* why) {
    if (!capture.stream || capture.partial) return;
    capture.partial=true;
    capture.spawnStart=false;
    interruption=why;
    marks.cancel();
}
void playerDied() {
    if (lives.player) lives.died();
    interruptRun("Player died");
    practice.stop();
    unload();
}
void session(uintptr_t stream,bool force=false) {
    if (!force && stream==connection) return;
    interruptRun("Connection changed");
    marks.endSession();
    practice.stop();
    lives.reset();
    unload();
    if (connection || force) {
        mission.clear();
        side=-1;
        setMission("",-1);
    }
    connection=stream;
}
void world(const char* name,int team) {
    auto stream=at<uintptr_t>(0x6d4fcc);
    session(stream);
    if (!stream) team=-1;
    std::string map=stream?name:"";
    if (stream && map.empty()) {
        auto raw=reinterpret_cast<const char*>(0x7534d8);
        map.assign(raw,strnlen(raw,64));
        map=map.substr(map.find_last_of("/\\")+1);
        if (auto n=map.find('#');n!=map.npos) map.resize(n);
    }
    if (mission!=map || side!=team) {
        if (mission!=map || !practice.replay) practice.stop();
        lives.reset();
        interruptRun(mission!=map?"Mission changed":"Team changed");
    }
    mission=map;
    side=team;
    setMission(mission.c_str(),team);
}

using Collect=void (__thiscall*)(uintptr_t,Time,Time);
auto collectInput=reinterpret_cast<Collect>(0x484e30);
bool copyBatch(uintptr_t self,int before,unsigned count,RawMove* dst) {
    __try {
        auto src=at<uintptr_t>(self+0x68);
        if (!src) return false;
        std::memcpy(dst,reinterpret_cast<const void*>(src+before*32),count*sizeof(RawMove));
        return true;
    } __except (GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}
void __fastcall collect(uintptr_t self,void*,Time from,Time to) {
    if (!capture.stream || capture.partial || at<uintptr_t>(self+0x54)!=capture.stream) {
        collectInput(self,from,to);
        return;
    }
    const int before=at<int>(self+0x58);
    collectInput(self,from,to);
    if (!capture.stream || capture.partial) return;
    Snapshot s;
    if (!snapshot(s) || s.stream!=capture.stream || s.replay) return interruptRun("Connection changed");
    if (s.dead) return playerDied();
    if (s.player!=capture.player) return interruptRun("Lost player control");
    int after=at<int>(self+0x58);
    if (before<0 || after>30 || after<before) return interruptRun("Invalid move queue");
    unsigned count=unsigned(after-before);
    if (after==30 && int32_t(to-firstMove(from))>=int32_t(count*32))
        return interruptRun("Move queue full");
    if (!count) return;
    RawMove batch[30];
    if (!copyBatch(self,before,count,batch)) return interruptRun("Move buffer unavailable");
    try {
        auto error=appendMoves(capture,from,batch,count,s.position,s.damage,at<int>(0x7239c4));
        if (error) return interruptRun(error);
        constexpr unsigned warnAt=maxRunMoves-1000;
        if (capture.moves.size()>=warnAt && capture.moves.size()-count<warnAt)
            notice("Recording limit in 32 seconds. Save this run.");
    } catch (...) { interruptRun("Could not store moves"); }
}

const char* beginRun() {
    auto v=currentView();
    if (capture.stream) return capture.partial ? "Save or cancel the interrupted run first." :
                                                "Already recording. Finish or cancel first.";
    if (!v.connected || v.replay) return "Spawn in a live game to record a route.";
    if (!v.player || mission.empty() || (side!=0 && side!=1)) return "Spawn on a team to record a route.";
    marks.cancel();
    capture={connection,v.player,side,mission,0,{},lives.atStart(v.position,v.velocity)};
    if (v.recording) {
        marks.begin(current());
        if (!marks.pending()) return "Route started. Native demo markers unavailable.";
    }
    return "Route started.";
}
const char* finishRun() {
    if (!capture.stream) return "No route started.";
    currentView(); // Recheck ownership even if no more moves were appended.
    if (capture.moves.size()<2) return capture.partial ? "Interrupted before two moves. Cancel this run." :
                                                        "Wait for two moves before saving.";
    bool partial=capture.partial;
    auto rec=marks.pending()?current():Recording{};
    auto file=capture.save();
    if (file.empty()) return "Save failed. Check MyRoutes or cancel.";
    refreshLibrary();
    capture={};
    const char* result=partial?"Saved interrupted partial run":"Saved run";
    if (marks.pending()) {
        bool active=marks.active(rec);
        marks.finish(rec);
        result=active && !marks.pending()?"Saved in MyRoutes and marked in the demo.":
                                          "Route saved. Demo sidecar could not be written.";
    }
    marks.cancel();
    static char saved[384];
    _snprintf_s(saved,sizeof saved,_TRUNCATE,"%s  %s",result,file.filename().u8string().c_str());
    return saved;
}
const char* __cdecl command(void* console, int id, int argc, const char** argv) {
    const char* message = "Invalid T1Router command.";
    try {
        if (id == Clear) { practice.stop(); unload(); pinLife(lives.id); return ""; }
        if (id == StopTimed) { practice.stop(); return ""; }
        if ((id==NextRoute || id==PreviousRoute) && argc==1) {
            cycleRoute(currentView(),id==NextRoute?1:-1);
            return "";
        }
        if (id == ResetRows) { practice.stop(); resetRows(); return ""; }
        if (id == Life && argc==2) {
            if (!strcmp(argv[1],"death")) playerDied();
            else if (!strcmp(argv[1],"leave")) session(0,true);
            else if (!strcmp(argv[1],"join")) session(at<uintptr_t>(0x6d4fcc),true);
            return "";
        }
        if (id == World && argc==3) {
            world(argv[1],atoi(argv[2]));
            return needsRows()?"True":"False";
        }
        if (id == Match && argc==3)
            return missionKey(argv[1])==missionKey(argv[2]) ? "True":"False";
        if (id == Status) return status();
        if (id == Panel && argc==4) {
            world(argv[2],atoi(argv[3]));
            return panel(argv[1],mission.c_str(),side) ? "True":"False";
        }
        if (id == Row && (argc == 8 || argc == 10 || argc == 11 || argc == 13)) {
            Route row{strtoul(argv[1],nullptr,10),argv[2],atoi(argv[3]),argv[4],argv[5],
                strtoul(argv[6],nullptr,10),argv[7],{}, {},
                argc>=10?argv[8]:"",argc>=10?argv[9]:"",argc<11 || atoi(argv[10])!=0};
            if (argc==13) {
                row.manualReason=argv[11];
                row.joinMs=strtoul(argv[12],nullptr,10);
            }
            addRow(std::move(row));
            return "";
        }
        if (id == Step) return practice.tick();
        if (id == Load) {
            Practice next;
            auto v=currentView();
            if ((v.player || v.replay) && (argc == 2 || argc == 3) &&
                next.load(argv[1],argc == 3 ? argv[2] : nullptr)) {
                unload();
                pinLife(lives.id);
                practice = std::move(next);
                return "True";
            }
            notice("Spawn first and check the route guide file.");
            reinterpret_cast<Print>(0x4039b0)(console, "%s", "Spawn first and check the route guide file.");
            return "False";
        }
        if (id == Begin) message = beginRun();
        if (id == Finish) message = finishRun();
        if (id == Cancel) { capture={}; marks.cancel(); message = "Route canceled."; }
    } catch (...) {
        if (id==Load || id==World || id==Panel || id==Match) return "False";
        message = "T1Router command failed.";
    }
    notice(message);
    reinterpret_cast<Print>(0x4039b0)(console, "%s", message);
    return message;
}
}

bool router::attachCapture() {
    return DetourAttach(&(PVOID&)collectInput,collect)==NO_ERROR;
}
void router::stopPractice() { practice.stop(); }
bool router::hasPractice() { return practice.stream && practice.visible; }
router::View router::currentView() {
    View v;
    Snapshot s;
    if (!snapshot(s)) {
        // A failed transient read is not evidence of a new session.
        s={};
        s.stream=connection;
        interruptRun("Player data unavailable");
    } else {
        session(s.stream);
        if (s.dead && lives.player) playerDied();
        if (marks.open() && !s.recording) {
            if (marks.pending()) notice("Native demo ended. Only the personal route is still recording.");
            marks.endSession();
        }
    }
    v.connected=s.stream!=0;
    v.replay=s.replay;
    v.recording=s.recording;
    if (v.connected && !v.replay && lives.observe(s.player,s.position,s.damage,s.now)) {
        v.player=s.player;
        v.position=s.position;
        v.velocity=s.velocity;
        v.spawnReady=lives.ready;
        v.spawnPosition=lives.origin;
    }
    v.life=lives.id;
    v.marking=capture.stream!=0;
    if (v.marking) {
        if (v.player!=capture.player) interruptRun("Lost player control");
        v.interrupted=capture.partial;
        v.interruption=capture.partial?interruption:"";
        v.moves=unsigned(capture.moves.size());
        v.recordedMs=v.moves?capture.moves.back().ms:0;
    }
    if (practice.valid(s)) {
        v.timed=true;
        if (practice.visible) {
            v.elapsed=practice.running?s.now-practice.start:0;
            if (v.elapsed<practice.guide.finishTime()) {
                v.guide=&practice.guide;
                v.active=practice.index;
                v.cue=practice.cue;
            } else {
                practice.stop();
                v.timed=false;
                notice("Route ended");
            }
        }
    }
    return v;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    if (!supported()) return FALSE;
    void* console = at<void*>(0x6e284c);
    if (!console || !router::installOverlay()) return FALSE;
    auto add = reinterpret_cast<AddCommand>(0x403600);
    add(console, Begin, "T1RBegin", command, 0);
    add(console, Finish, "T1RFinish", command, 0);
    add(console, Cancel, "T1RCancel", command, 0);
    add(console, Load, "T1RLoad", command, 0);
    add(console, Step, "T1RStep", command, 0);
    add(console, Clear, "T1RClear", command, 0);
    add(console, Panel, "T1RPanel", command, 0);
    add(console, Row, "T1RRow", command, 0);
    add(console, Status, "T1RStatus", command, 0);
    add(console, World, "T1RWorld", command, 0);
    add(console, Match, "T1RMatch", command, 0);
    add(console, Life, "T1RLife", command, 0);
    add(console, ResetRows, "T1RResetRows", command, 0);
    add(console, StopTimed, "T1RStopTimed", command, 0);
    add(console, NextRoute, "T1RNext", command, 0);
    add(console, PreviousRoute, "T1RPrevious", command, 0);
    return TRUE;
}
