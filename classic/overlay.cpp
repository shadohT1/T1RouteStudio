#include "library.h"
#include <windows.h>
#include <shellapi.h>
#include <gl/GL.h>
#include <detours.h>
#include <imgui.h>
#include <backends/imgui_impl_opengl2.h>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <memory>
#include <array>
#include <unordered_map>
#include "projection.h"

namespace router {
namespace {
constexpr ImU32 sea = IM_COL32(69,224,202,255), gold = IM_COL32(255,188,83,255);
constexpr ImU32 coral = IM_COL32(255,109,115,255), white = IM_COL32(243,249,255,255);
constexpr ImU32 slate = IM_COL32(144,168,191,255);
struct Style {
    ImU32 normal=sea,target=white,finish=coral,boost=IM_COL32(255,114,37,255),line=sea,carry=gold;
    float size=4.f,thickness=2.2f,scale=1.f;
    bool path=true, debug=false, details=false,eta=false,pulse=false;
    void sync(bool write) {
        auto file=configPath();
        auto field=[&](const char* key,unsigned& value) {
            if (write) WritePrivateProfileStringA("Path",key,std::to_string(value).c_str(),file.c_str());
            else value=GetPrivateProfileIntA("Path",key,value,file.c_str());
        };
        field("Normal",normal); field("Target",target); field("End",finish);
        field("DJ",boost); field("Line",line); field("Carry",carry);
        unsigned radius=unsigned(size*10+.5f),stroke=unsigned(thickness*10+.5f),enabled=path;
        field("MarkerTenths",radius); field("LineTenths",stroke); field("Enabled",enabled);
        unsigned extra=details,zoom=unsigned(scale*100+.5f),showEta=eta,animate=pulse;
        field("InterfaceScale",zoom); field("ShowETA",showEta); field("PulseTarget",animate);
        scale=std::clamp(zoom*.01f,.75f,1.75f);
        eta=showEta!=0; pulse=animate!=0;
        field("ExtraMarkers",extra);
        details=extra!=0;
        size=std::clamp(radius*.1f,1.f,20.f);
        thickness=std::clamp(stroke*.1f,.5f,10.f);
        path=enabled!=0;
    }
} style;
struct Following {
    std::shared_ptr<const Guide> g;
    Route route{};
    Progress progress;
    bool fromSpawn{};
    DWORD finishedAt{};
} follow;
struct MapStroke { bool carry; std::vector<ImVec2> points; };
enum class Operation { None, Follow, Rename, Trash, Export, Eligibility, AssignBE, AssignDS, Folder };
struct Browser {
    bool open{}, reveal{}, rescan{}, settings{}, changed{};
    bool automatic{}, configured{},detailOnly{},seenFocus{};
    uint32_t lastLife{},pinned{},rankedLife{};
    int team{-1}, result{}, side{};
    std::string mission, key, message;
    DWORD messageUntil{};
    char rename[80]{};
    unsigned selected{}, loaded{};
    std::vector<Route> playlist,rows;
    std::vector<size_t> filtered,spawnRows;
    bool dirty=true, followCurrent{}, playlistKnown{};
    std::shared_ptr<const Guide> preview;
    std::vector<size_t> timingRequests;
    Point lo{},hi{};
    ImVec2 previewSize{},previewOrigin{};
    std::vector<MapStroke> mapStrokes;
    unsigned editId{};
    Operation pending{};
    unsigned pendingId{};
    int selectedIndex=-1;
    bool demo{};
    char search[96]{};
    ImVec2 mouse{};
    ImGuiContext* context{};
    HGLRC gl{};
    LONGLONG last{};
    bool resetInput{},focused=true,pointerSet{};
    int vertices{}, lines{}, inView{}, visible{}, pathVertices{},targetX{},targetY{};
    unsigned trim{},dots{};
} ui;

// Cache entry points only for their owning context. Preserve compatibility
// state around the stock GL2 backend, which uses client memory pointers.
template<class T> T extension(const char* name) {
    PROC p=wglGetProcAddress(name);
    auto n=reinterpret_cast<uintptr_t>(p);
    return n>3 && n!=UINTPTR_MAX?reinterpret_cast<T>(p):nullptr;
}
struct GLApi {
    HGLRC owner{};
    using Select=void (APIENTRY*)(GLenum);
    using Bind=void (APIENTRY*)(GLenum,GLuint);
    Select active{},client{},program{};
    Bind buffer{};
    GLint units=1;
    void load(HGLRC gl) {
        if (owner==gl) return;
        owner=gl;
        active=extension<Select>("glActiveTextureARB");
        client=extension<Select>("glClientActiveTextureARB");
        program=extension<Select>("glUseProgram");
        buffer=extension<Bind>("glBindBuffer");
        if (!buffer) buffer=extension<Bind>("glBindBufferARB");
        units=1;
        if (active && client) glGetIntegerv(0x84e2,&units);
    }
} api;
struct State {
    GLint program{},arrayBuffer{},elementBuffer{};
    explicit State(HGLRC gl) {
        api.load(gl);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
        if (api.program) {
            glGetIntegerv(0x8b8d,&program);
            if (program) api.program(0);
        }
        if (api.buffer) {
            glGetIntegerv(0x8894,&arrayBuffer);
            glGetIntegerv(0x8895,&elementBuffer);
            if (arrayBuffer) api.buffer(0x8892,0);
            if (elementBuffer) api.buffer(0x8893,0);
        }
        if (api.active && api.client) {
            for (int i=api.units-1;i>0;--i) {
                api.active(0x84c0+i);
                glDisable(GL_TEXTURE_2D);
                api.client(0x84c0+i);
                glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            }
            api.active(0x84c0);
            api.client(0x84c0);
        }
        glMatrixMode(GL_TEXTURE);
        glPushMatrix();
        glLoadIdentity();
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_FOG);
        glDepthMask(GL_FALSE);
    }
    ~State() {
        glMatrixMode(GL_TEXTURE);
        glPopMatrix();
        glPopClientAttrib();
        glPopAttrib();
        if (arrayBuffer) api.buffer(0x8892,arrayBuffer);
        if (elementBuffer) api.buffer(0x8893,elementBuffer);
        if (program) api.program(program);
    }
};

Projection camera;
HGLRC cameraContext{};
using RenderPass = void (__thiscall*)(void*);
auto finishScene = reinterpret_cast<RenderPass>(0x523c20);
auto present = reinterpret_cast<RenderPass>(0x424dc0);
void __fastcall scene(void* self,void*) {
    finishScene(self);
    if (ui.open || !style.path || ((!follow.g || follow.progress.done) && !hasPractice())) return;
    HGLRC gl=wglGetCurrentContext();
    if (!gl) return;
    Projection c;
    glGetFloatv(GL_PROJECTION_MATRIX,c.proj);
    if (c.proj[11]!=-1.f) return;
    glGetIntegerv(GL_VIEWPORT,c.vp);
    if (c.vp[2]<=0 || c.vp[3]<=0) return;
    // Keep the first equal-sized scene. Later weapon passes may use a different FOV.
    if (camera.ready && gl==cameraContext && c.vp[2]*c.vp[3]<=camera.vp[2]*camera.vp[3]) return;
    glGetFloatv(GL_MODELVIEW_MATRIX,c.m);
    c.ready=true;
    camera=c;
    cameraContext=gl;
}

constexpr ImU32 ink=IM_COL32(6,13,21,215);
void hud(const View& v) {
    auto* draw=ImGui::GetBackgroundDrawList();
    auto size=ImGui::GetIO().DisplaySize;
    auto onScreen=[&](ImVec2 p){return p.x>=0 && p.y>=0 && p.x<size.x && p.y<size.y;};
    auto label=[&](ImVec2 p,ImU32 c,const char* text) {
        auto bounds=ImGui::CalcTextSize(text);
        draw->AddRectFilled({p.x-6,p.y-4},{p.x+bounds.x+6,p.y+bounds.y+4},ink,4);
        draw->AddText(p,c,text);
    };
    char text[256];
    float y=18;
    if (v.marking) {
        if (v.interrupted) sprintf_s(text,"REC stopped   %.96s   Save partial or cancel",v.interruption?v.interruption:"Interrupted");
        else sprintf_s(text,"REC   %.1fs   %u moves",v.recordedMs/1000.,v.moves);
        label({18,y},coral,text); y+=ImGui::GetFontSize()+12;
    }
    if (!ui.open && int32_t(ui.messageUntil-GetTickCount())>0 && !ui.message.empty()) {
        label({18,y},white,ui.message.c_str()); y+=ImGui::GetFontSize()+12;
    }
    if (!v.connected || (!v.active && !follow.g)) return;
    if (v.cue && *v.cue && !ui.open) {
        label({18,size.y-38},white,v.cue);
    }
    bool tracking=follow.route.id!=0;
    if (tracking && !v.player) return;
    auto& g=tracking?*follow.g:*v.guide;
    Time finish=g.finishTime();
    if (tracking && follow.progress.done && GetTickCount()-follow.finishedAt>=3000) return;
    Time t=tracking?follow.progress.ms:std::min(v.elapsed,finish);
    bool started=tracking?follow.progress.started:t>0;
    bool done=tracking?follow.progress.done:t>=finish;
    float traveled=g.distanceAt(t);
    // Progress drives the clock. All world geometry starts at the ball.
    Time aim=started?(tracking?g.timeAt(traveled+20.f):t+std::min(500u,finish-t)):t;
    ui.trim=aim;
    auto target=g.position(aim);
    ImVec2 screenTarget{};
    bool inView=camera.ready && camera.screen(target,screenTarget) && onScreen(screenTarget);
    if (tracking && !ui.open) {
        const char* hint="";
        if (!inView && camera.ready && v.player) {
            Point delta=target-v.position;
            float right=camera.m[0]*delta.x+camera.m[4]*delta.y+camera.m[8]*delta.z;
            float forward=-(camera.m[2]*delta.x+camera.m[6]*delta.y+camera.m[10]*delta.z);
            if (forward<0 && fabsf(right)<-forward*.5f) hint="   Behind";
            else if (fabsf(right)>fabsf(forward)*.4f) hint=right<0?"   Left":"   Right";
        }
        if (done) strcpy_s(text,"Route finished");
        else if (!started) sprintf_s(text,"Start   %.0f m%s",(target-v.position).length(),hint);
        else if (style.eta && v.velocity.length()>1)
            sprintf_s(text,"ETA at current speed   %.1f s%s",(g.meters.back()-traveled)/v.velocity.length(),hint);
        else if (t<g.grab && g.setupMs!=UINT32_MAX)
            sprintf_s(text,"%s   %.1f s to grab%s",follow.route.joining?"Join":"Setup",g.setupRemaining(t)/1000.,hint);
        else sprintf_s(text,"%s   %.1f s recorded%s",t<g.grab?"Route":"Carry",(finish-std::min(t,finish))/1000.,hint);
        label({18,y},done?gold:white,text);
    }
    if (!camera.ready || !style.path || done || ui.open) return;
    int first=draw->VtxBuffer.Size;
    // Draw connected strokes. Outlining every tiny packet separately put dark
    // crossbars at joins that moved as each segment changed apparent length.
    static std::vector<ImVec2> stroke;
    projectRoute(g,aim,camera,stroke,ui.lines,ui.inView,[&](const auto& points,bool carry){
        draw->AddPolyline(points.data(),int(points.size()),ink,0,style.thickness+1.6f);
        draw->AddPolyline(points.data(),int(points.size()),carry?style.carry:style.line,0,style.thickness);
    });
    auto dot=[&](ImVec2 p,ImU32 c,float radius) {
        draw->AddCircleFilled(p,radius+1.3f,ink,16);
        draw->AddCircleFilled(p,radius,c,16);
        ++ui.dots;
    };
    // Keep a single waypoint in view. No orbiting arrow or moving text.
    if (inView) {
        ui.targetX=int(screenTarget.x);ui.targetY=int(screenTarget.y);
        if (!started) dot(screenTarget,style.normal,style.size+1);
        else if (aim>=finish) dot(screenTarget,style.finish,style.size+1);
        else dot(screenTarget,style.target,style.size*(style.pulse?1.25f+.25f*sinf(float(ImGui::GetTime())*5):1.f));
    }
    auto marker=[&](Time ms,ImU32 c,float radius) {
        ImVec2 p;
        if (ms<=aim || ms>finish) return;
        Point world=g.position(ms);
        if (!camera.screen(world,p) || !onScreen(p)) return;
        Point delta=world-target;
        if (delta.dot(delta)<16.f) return;
        dot(p,c,radius);
    };
    if (g.grab!=UINT32_MAX) marker(g.grab,style.carry,style.size+1);
    marker(finish,style.finish,style.size+1);
    if (style.details) {
        for (auto m=std::upper_bound(g.markers40.begin(),g.markers40.end(),aim);m!=g.markers40.end();++m)
            marker(*m,style.normal,style.size*.75f);
        for (auto m=std::upper_bound(g.boosts.begin(),g.boosts.end(),aim);m!=g.boosts.end();++m)
            marker(*m,style.boost,style.size);
    }
    ui.pathVertices=draw->VtxBuffer.Size-first;
    if (style.debug) {
        sprintf_s(text,"%.36s   %.0f m passed   %d/%d segments   %u dots   %d vertices",
            ui.mission.c_str(),traveled,ui.inView,ui.lines,ui.dots,ui.pathVertices);
        label({18,size.y-64},sea,text);
    }
}
ImVec4 tint(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
const char* sideName(int team) { return team == 0 ? "BE" : team == 1 ? "DS" : "--"; }
std::string lower(std::string s) {
    for (char& c:s) c=char(tolower((unsigned char)c));
    return s;
}
void indexRow(Route& r) {
    r.key=missionKey(r.map);
    if (!r.file.empty()) r.displayFile=r.file.lexically_relative(libraryRoot()).u8string();
    r.searchText=lower(r.map+"\n"+r.title+"\n"+r.credit+"\n"+r.recorder+"\n"+r.source+
        "\n"+r.outcome+"\n"+std::to_string(r.id)+"\n"+r.displayFile);
}
void filterRows(bool connected) {
    static const char* results[]{"","capture","dropped","died","manual","personal"};
    ui.filtered.clear();
    ui.selectedIndex=-1;
    auto query=lower(ui.search);
    if (!query.empty() && query.front()=='#') query.erase(0,1);
    if (!connected || !ui.key.empty()) {
        auto includeRow=[&](size_t i) {
            const auto& r=ui.rows[i];
            if (!ui.key.empty() && r.key!=ui.key) return;
            if ((ui.team==0 || ui.team==1) ? r.team!=ui.team : ui.side && r.team!=ui.side-1) return;
            if (ui.result && results[ui.result]!=r.outcome) return;
            if (!query.empty() && r.searchText.find(query)==std::string::npos) return;
            if (r.id==ui.selected) ui.selectedIndex=int(ui.filtered.size());
            ui.filtered.push_back(i);
        };
        for (auto i:ui.spawnRows) includeRow(i);
        for (size_t i=0;i<ui.rows.size();++i)
            if (!ui.rows[i].atCurrentSpawn) includeRow(i);
    }
    ui.visible=int(ui.filtered.size());
    if (ui.visible && ui.selectedIndex<0) {
        // An invalid request must not highlight an unrelated preview as
        // though it were the active route.
        auto active=std::find_if(ui.filtered.begin(),ui.filtered.end(),[](size_t i) {
            return ui.rows[i].id==follow.route.id;
        });
        ui.selectedIndex=active==ui.filtered.end()?0:int(active-ui.filtered.begin());
        ui.selected=ui.rows[ui.filtered[ui.selectedIndex]].id;
        ui.reveal=true;
    } else if (!ui.visible) ui.selected=0;
    ui.dirty=false;
}
void preview(float height,Time entry) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float width = ImGui::GetContentRegionAvail().x;
    ImVec2 end{origin.x+width,origin.y+height};
    ImGui::Dummy({width,height});
    draw->AddRectFilled(origin,end,IM_COL32(12,22,33,255),5);
    for (float i=24; i<width; i+=24)
        draw->AddLine({origin.x+i,origin.y},{origin.x+i,end.y},IM_COL32(33,48,62,255));
    for (float i=24; i<height; i+=24)
        draw->AddLine({origin.x,origin.y+i},{end.x,origin.y+i},IM_COL32(33,48,62,255));
    draw->AddText({end.x-19,origin.y+5},slate,"N");
    if (!ui.preview || ui.loaded!=ui.selected) {
        draw->AddText({origin.x+12,origin.y+12},slate,"No guide for this clip");
        return;
    }
    const auto& g=*ui.preview;
    auto lo=ui.lo,hi=ui.hi;
    float scale = std::min((width-38)/std::max(1.f,hi.x-lo.x),(height-30)/std::max(1.f,hi.y-lo.y));
    auto map = [&](Point p) {
        return ImVec2(origin.x+width*.5f+(p.x-(hi.x+lo.x)*.5f)*scale,
                      origin.y+height*.5f-(p.y-(hi.y+lo.y)*.5f)*scale);
    };
    if (ui.previewSize.x!=width || ui.previewSize.y!=height ||
        ui.previewOrigin.x!=origin.x || ui.previewOrigin.y!=origin.y) {
        ui.previewSize={width,height}; ui.previewOrigin=origin;
        ui.mapStrokes.clear();
        g.segments(entry,[&](Point a,Point b,bool carry) {
            ImVec2 p=map(a),q=map(b);
            if (p.x==q.x && p.y==q.y) return;
            if (ui.mapStrokes.empty() || ui.mapStrokes.back().carry!=carry ||
                ui.mapStrokes.back().points.back().x!=p.x || ui.mapStrokes.back().points.back().y!=p.y)
                ui.mapStrokes.push_back({carry,{p}});
            ui.mapStrokes.back().points.push_back(q);
        });
        for (auto& s:ui.mapStrokes) simplifyStroke(s.points);
    }
    for (const auto& s:ui.mapStrokes)
        draw->AddPolyline(s.points.data(),int(s.points.size()),s.carry?style.carry:style.line,0,2.f);
    auto marker = [&](Point p,ImU32 c,float r) {
        draw->AddCircleFilled(map(p),r+1.5f,IM_COL32(9,18,30,255));
        draw->AddCircleFilled(map(p),r,c);
    };
    marker(g.position(entry),style.normal,5);
    marker(g.poses[g.finishIndex()].point,style.finish,4);
    if (g.grab<=g.finishTime()) marker(g.position(g.grab),style.carry,4);
    for (Time t:g.boosts) if (t>=entry && t<=g.finishTime()) marker(g.position(t),style.boost,3);
}

// Dispatch only fixed commands and numeric IDs, after the renderer has returned.
void action(const char* name,unsigned id=0) {
    char script[64];
    if (id) sprintf_s(script,"%s(%u);",name,id);
    else sprintf_s(script,"%s();",name);
    ui.open = false;
    using Execute = void (__cdecl*)(void*,int,...);
    reinterpret_cast<Execute>(0x403680)(*reinterpret_cast<void**>(0x6e284c),3,"schedule",script,"0");
}

void loadPreview(Route& r) {
    if (ui.loaded==r.id) return;
    ui.preview.reset();
    ui.previewSize={};
    ui.mapStrokes.clear();
    if (follow.g && follow.route.id==r.id && ui.followCurrent) ui.preview=follow.g;
    else {
        auto guide=std::make_shared<Guide>();
        if (readRoute(r,*guide)) ui.preview=std::move(guide);
    }
    if (ui.preview) {
        ui.lo=ui.hi=ui.preview->poses.front().point;
        if (r.file.empty() && !r.headerChecked && !r.joinMs) {
            r.start=ui.preview->poses.front().point;
            r.grabMs=ui.preview->grab;
            r.setupMs=ui.preview->setupMs;
            r.headerChecked=true;
        }
        const size_t last=ui.preview->finishIndex();
        for (size_t i=1;i<=last;++i) {
            Point p=ui.preview->poses[i].point;
            ui.lo.x=std::min(ui.lo.x,p.x); ui.lo.y=std::min(ui.lo.y,p.y);
            ui.hi.x=std::max(ui.hi.x,p.x); ui.hi.y=std::max(ui.hi.y,p.y);
        }
    }
    ui.loaded=r.id;
    if (r.guideOnly()) { ui.demo=false; return; }
    char path[96];
    sprintf_s(path,"recordings\\T1Router\\route%04u.rec",r.id);
    auto attr=GetFileAttributesA(path);
    ui.demo=r.file.empty() && attr!=INVALID_FILE_ATTRIBUTES && !(attr&FILE_ATTRIBUTE_DIRECTORY);
}
void request(Operation op,unsigned id=0) { ui.pending=op;ui.pendingId=id; }

// Filesystem operations run outside ImGui::NewFrame/Render. Resolve the
// requested row again instead of acting on a previously selected row.
void perform(const View& v) {
    Operation op=ui.pending;
    ui.pending=Operation::None;
    if (op==Operation::None) return;
    if (op==Operation::Folder) {
        fs::create_directories(libraryRoot());
        if (INT_PTR(ShellExecuteW(nullptr,L"open",libraryRoot().c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)
            notice("Windows could not open MyRoutes.");
        return;
    }
    auto it=std::find_if(ui.rows.begin(),ui.rows.end(),[](auto& r){return r.id==ui.pendingId;});
    if (it==ui.rows.end()) return;
    auto& r=*it;
    if (op==Operation::Follow) {
        loadPreview(r);
        if (!v.connected || v.replay || !onSide(r,ui.key,ui.team)) return;
        if (!ui.preview) { notice("Cannot load the selected route."); return; }
        stopPractice();
        follow={ui.preview,r,{r.entryMs()}};
        ui.followCurrent=true;
        pinLife(v.life);
        if (!style.path) { style.path=true; ui.changed=true; }
        ui.open=false;
        return;
    }
    if (v.replay || v.active==r.id) return;
    if (op==Operation::Rename) {
        if (!renameRoute(r,ui.rename)) {notice("Cannot rename. Check name and permissions.");return;}
    } else if (op==Operation::Trash) {
        std::string error;
        if (!trashRoute(r,&error)) {notice(error.empty()?"Move failed. Check Trash and permissions.":error);return;}
        if (follow.route.id==r.id) unload();
        ui.rescan=true;
        return;
    } else if (op==Operation::Export) {
        if (!ui.preview || ui.loaded!=r.id) return;
        auto file=exportLegacy(r,*ui.preview);
        notice(file.empty()?"Cannot export this route.":"Exported "+file.filename().u8string());
        if (!file.empty()) ui.rescan=true;
        return;
    } else if (op==Operation::Eligibility) {
        if (!setSpawnEligible(r,!r.spawnStart)) {notice("Cannot save spawn preference.");return;}
    } else if (!setTextTeam(r,op==Operation::AssignBE?0:1)) {notice("Cannot save side.");return;}
    indexRow(r);
    ui.rankedLife=0;
    if (follow.route.id==r.id) follow.route=r;
    ui.selected=r.id;
    ui.dirty=true;
}
void settings() {
    using namespace ImGui;
    if (BeginChild("Appearance",{-1,-GetFrameHeightWithSpacing()},ImGuiChildFlags_Borders)) {
        TextColored(tint(sea),"PATH APPEARANCE");
        auto colorEdit=[](const char* label,ImU32& color) {
            auto value=tint(color);
            if (ColorEdit4(label,&value.x,ImGuiColorEditFlags_AlphaBar|ImGuiColorEditFlags_NoInputs)) {
                color=ColorConvertFloat4ToU32(value); ui.changed=true;
            }
        };
        if (BeginTable("Colors",2)) {
            TableNextColumn(); colorEdit("Normal marker",style.normal);
            TableNextColumn(); colorEdit("Target marker",style.target);
            TableNextColumn(); colorEdit("End marker",style.finish);
            TableNextColumn(); colorEdit("Possible disc jump",style.boost);
            TableNextColumn(); colorEdit("Approach line",style.line);
            TableNextColumn(); colorEdit("Carry line",style.carry);
            EndTable();
        }
        ui.changed|=SliderFloat("Marker size",&style.size,1,20,"%.1f px");
        ui.changed|=SliderFloat("Line thickness",&style.thickness,.5f,10,"%.1f px");
        ui.changed|=Checkbox("Show world path",&style.path);
        SameLine(); Checkbox("Projection diagnostics",&style.debug);
        ui.changed|=Checkbox("Extra markers every 40 m and possible disc jumps",&style.details);
        ui.changed|=Checkbox("Pulse target marker",&style.pulse);
        ui.changed|=Checkbox("Estimate time at current speed",&style.eta);
        if (Button("Reset colors and sizes")) {
            Style defaults;
            defaults.path=style.path; defaults.details=style.details;
            defaults.debug=style.debug; defaults.scale=style.scale; defaults.eta=style.eta;
            defaults.pulse=style.pulse; style=defaults;ui.changed=true;
        }
        ui.changed|=SliderFloat("UI scale",&style.scale,.75f,1.75f,"%.2f");
        Separator();
        TextColored(tint(sea),"ROUTE FILES");
        TextWrapped("%s",libraryRoot().u8string().c_str());
        if (Button("Open MyRoutes")) request(Operation::Folder);
        SameLine();
        if (Button("Refresh routes")) { ui.rescan=true; ui.settings=false; }
        TextWrapped("View and change your Route menu and recording keys in Options > Binds.");
        TextWrapped("Orange dots indicate possible disc jumps. Demo clips use trigger and speed changes. Personal routes also record damage and ammo.");
    }
    EndChild();
}
void manage(Route& r) {
    using namespace ImGui;
    if (Button("Rename")) {
        ui.editId=r.id;
        strncpy_s(ui.rename,(r.file.empty()?r.title:r.credit).c_str(),_TRUNCATE);
        OpenPopup("Rename route");
    }
    SameLine();
    if (Button("Delete")) {ui.editId=r.id;OpenPopup("Delete route?");}
    if (BeginPopupModal("Rename route",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ui.editId!=r.id) {CloseCurrentPopup();EndPopup();return;}
        TextUnformatted(r.file.empty()?"Display name (keeps the numbered files intact)":"Filename without extension");
        InputText("##name",ui.rename,sizeof ui.rename);
        TextDisabled("Use letters, numbers, spaces, - or _");
        if (Button("Save")) {
            request(Operation::Rename,r.id);
            CloseCurrentPopup();
        }
        SameLine(); if (Button("Cancel")) CloseCurrentPopup();
        EndPopup();
    }
    if (BeginPopupModal("Delete route?",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        if (ui.editId!=r.id) {CloseCurrentPopup();EndPopup();return;}
        Text("Move %s to Trash?",r.file.empty()?("route #"+std::to_string(r.id)).c_str():r.displayFile.c_str());
        TextDisabled("You can restore it by moving the files back.");
        if (Button("Move to Trash")) {
            request(Operation::Trash,r.id);
            CloseCurrentPopup();
        }
        SameLine(); if (Button("Cancel")) CloseCurrentPopup();
        EndPopup();
    }
}
void detail(Route& r,const View& v) {
    using namespace ImGui;
    bool valid=ui.preview && ui.loaded==r.id;
    bool match=onSide(r,ui.key,ui.team);
    bool xt=r.format=="1.2", modern=r.format=="1.50";
    bool personal=!r.file.empty();
    TextColored(tint(sea),"%s   %s   /   Total %.1fs",r.map.c_str(),sideName(r.team),r.duration/1000.);
    if (personal || !r.title.empty()) TextWrapped("%s",personal?r.displayFile.c_str():r.title.c_str());
    if (!personal) {
        Text("Recorder   %s",r.recorder.empty()?"Unknown":r.recorder.c_str());
        Text("Catalog credit   %s",r.credit.c_str());
        if (!r.source.empty()) {
            TextDisabled("Original demo");
            TextWrapped("%s",r.source.c_str());
        }
    }
    float h=GetFrameHeightWithSpacing();
    int rows=3;
    if (personal && !v.replay && !r.partial) rows+=r.format=="moves"?2:1;
    preview(std::max(65.f,GetContentRegionAvail().y-h*rows-GetTextLineHeightWithSpacing()*2-10),r.entryMs());
    TextColored(tint(style.normal),r.joining?"Join":"Start");
    if (!r.manualReason.empty()) {
        SameLine(); TextDisabled("%s  /  Manual only",r.manualReason.c_str());
    } else if (valid && r.joining) {
        SameLine(); TextColored(tint(style.carry),"%.3fs to grab",(r.grabMs-r.joinMs)/1000.);
    } else if (valid && ui.preview->setupMs!=UINT32_MAX) {
        SameLine(); TextColored(tint(style.carry),"Setup %.3fs",ui.preview->setupMs/1000.);
    }
    SameLine(); TextColored(tint(style.finish),"End");
    if (valid && r.joining) {
        SameLine(); TextDisabled("Full setup %.3fs",ui.preview->setupMs/1000.);
    } else if (valid && ui.preview->setupMs!=UINT32_MAX && ui.preview->grab-ui.preview->setupMs>=1000) {
        SameLine(); TextDisabled("Wait excluded %.1fs",(ui.preview->grab-ui.preview->setupMs)/1000.);
    }
    if (personal) TextDisabled("%s   /   %u points%s",r.format=="legacy"?"MyRoutes .cs":r.format=="text"?"Legacy .txt":"Native moves",
        valid?unsigned(ui.preview->poses.size()):0,r.partial?"   Interrupted":"");
    else TextDisabled("#%03u   /   %s",r.id,r.guideOnly()?"Guide only":!ui.demo?"Clip missing":
        xt?"Watch in TribesXT":modern?"Watch in 1.50":v.connected?"Local demo":r.format.c_str());
    float half=(GetContentRegionAvail().x-GetStyle().ItemSpacing.x)*.5f;
    BeginDisabled(!valid || !v.connected || v.replay || !match);
    if (Button("Follow",{half,0})) request(Operation::Follow,r.id);
    EndDisabled(); SameLine();
    if (v.connected) {
        BeginDisabled(personal || !valid || (v.replay ? r.guideOnly() : !match || !v.player));
        if (Button(v.replay?"Show cues":"Timed practice",{-1,0})) action("T1RGuide",r.id);
        EndDisabled();
    } else {
        BeginDisabled(!ui.demo || xt || modern);
        if (Button("Watch",{-1,0})) action("T1RPlay",r.id);
        EndDisabled();
    }
    ui.changed|=Checkbox("World path",&style.path);
    if (!valid) TextWrapped("Guide missing or unreadable. Refresh after restoring it.");
    if (personal && !v.replay) {
        if (r.assignable && !v.connected) {
            if (Button("Assign BE")) request(Operation::AssignBE,r.id);
            SameLine(); if (Button("Assign DS")) request(Operation::AssignDS,r.id);
        }
        if (r.team<0) TextWrapped("Team unknown. Live guidance is unavailable.");
        else if (!r.partial) {
            bool eligible=r.spawnStart;
            if (Checkbox("Eligible at spawn",&eligible)) request(Operation::Eligibility,r.id);
        }
        if (valid && r.format=="moves" && !r.partial && Button("Export legacy .cs")) request(Operation::Export,r.id);
    }
    BeginDisabled(v.replay || v.active==r.id);
    manage(r);
    EndDisabled();
}
void refreshRows() {
    if (!ui.rescan) return;
    std::vector<Route> next;
    scanLibrary(next,&ui.playlist,&ui.rows);
    for (auto& row:next) indexRow(row);
    if (follow.g) {
        auto it=std::find_if(next.begin(),next.end(),[](auto& r){
            return follow.route.file.empty()?r.id==follow.route.id:r.file==follow.route.file;
        });
        if (it==next.end() || !onSide(*it,ui.key,ui.team)) unload();
        else follow.route=*it;
    }
    ui.rows.swap(next);
    ui.spawnRows.clear();
    ui.rankedLife=0;
    ui.loaded=0;
    ui.followCurrent=false; // A refreshed file may differ even when the ID did not change.
    ui.dirty=true;
    ui.rescan=false;
}

bool atSpawn(const View& v) {
    return v.connected && !v.replay && v.player && v.spawnReady && v.life &&
           !ui.key.empty() && (ui.team==0 || ui.team==1);
}

// The browser, both cycle keys and auto-load share one order per life.
void rankSpawn(const View& v) {
    if (!atSpawn(v)) {
        if (ui.spawnRows.empty() && !ui.rankedLife) return;
        for (auto i:ui.spawnRows) ui.rows[i].joining=ui.rows[i].atCurrentSpawn=false;
        ui.spawnRows.clear();
        ui.rankedLife=0;
    } else {
        if (ui.rankedLife==v.life) return;
        ui.spawnRows=spawnOrder(ui.rows,ui.key,ui.team,v.spawnPosition);
        ui.rankedLife=v.life;
    }
    ui.loaded=0; // The same guide can now begin at a different entry.
    ui.dirty=true;
}

// Direction zero is automatic. A key press replaces the current selection
// only when another usable route exists at this life's original spawn.
void selectSpawn(const View& v,int direction) {
    refreshRows();
    rankSpawn(v);
    auto guide=std::make_shared<Guide>();
    const unsigned current=direction?(follow.g?follow.route.id:v.active):0;
    const auto* r=spawnRoute(ui.rows,ui.spawnRows,*guide,current,direction);
    if (!r) {
        notice(current?"No other route at this spawn.":"No matching route at this spawn.");
        return;
    }
    if (direction) {
        stopPractice();
        pinLife(v.life);
        if (!style.path) { style.path=true; ui.changed=true; }
    }
    follow={std::move(guide),*r,{r->entryMs()},direction==0};
    ui.followCurrent=true;
    ui.loaded=0;
    ui.selected=r->id;
    ui.dirty=ui.reveal=true;
    char timing[48]{};
    if (r->setupMs!=UINT32_MAX) sprintf_s(timing,"   %sSetup %.3f s",r->joining?"Join / ":"",r->setupMs/1000.);
    notice((r->file.empty()?"Spawn route #"+std::to_string(r->id):"Spawn route "+r->credit)+timing);
}

void checkSpawn(const View& v) {
    if (ui.lastLife==v.life || !atSpawn(v) || (ui.automatic && needsRows())) return;
    ui.lastLife=v.life;
    if (ui.pinned==v.life || !ui.automatic || v.timed || (v.marking && !v.interrupted) || !style.path) return;
    unload();
    selectSpawn(v,0);
}

void spawnToggle() {
    using namespace ImGui;
    const float scale=GetIO().FontGlobalScale;
    PushStyleColor(ImGuiCol_Button,tint(ui.automatic?IM_COL32(16,112,95,255):IM_COL32(68,84,105,255)));
    PushStyleColor(ImGuiCol_ButtonHovered,tint(ui.automatic?IM_COL32(22,132,113,255):IM_COL32(84,104,129,255)));
    bool clicked=Button(ui.automatic?"AUTO-LOAD AT SPAWN   ON###spawn":"AUTO-LOAD AT SPAWN  OFF###spawn",
                        {190*scale,GetFrameHeight()+6});
    PopStyleColor(2);
    if (clicked) {
        ui.automatic=!ui.automatic;
        if (!WritePrivateProfileStringA("Routes","AutoSpawn",ui.automatic?"1":"0",configPath().c_str()))
            notice("Auto on spawn changed for this session only. Cannot save T1Router.ini.");
        if (!ui.automatic && follow.fromSpawn) unload();
        if (ui.automatic && !follow.g && ui.pinned!=ui.lastLife) {
            ui.lastLife=0;
        }
    }
    if (GetContentRegionAvail().x>510*scale) {
        SameLine(0,12);
        SetCursorPosY(GetCursorPosY()+(GetFrameHeight()+6-GetTextLineHeight())*.5f);
        TextDisabled("%s",ui.automatic?"Click to stop loading routes at spawn.":"Click to load a route at your spawn.");
    }
}

void statusBar(const View& v) {
    using namespace ImGui;
    if (v.timed || follow.g) {
        if (SmallButton("Unload")) {stopPractice();unload();pinLife(v.life);return;}
        SameLine();
        if (v.timed) TextColored(tint(sea),"Timed #%u",v.active);
        else TextColored(tint(sea),"%s %.28s",follow.progress.done?"Finished":"Following",
            follow.route.file.empty()?("#"+std::to_string(follow.route.id)).c_str():follow.route.credit.c_str());
        if (GetContentRegionAvail().x>200) SameLine();
    }
    if (!ui.message.empty() && int32_t(ui.messageUntil-GetTickCount())>0)
        TextWrapped("%s",ui.message.c_str());
}

const char* rowState(const Route& r,const View& v) {
    if (follow.g && r.id==follow.route.id) return follow.progress.done?"Finished":"Following";
    if (r.id==v.active) return "Timed";
    if (r.id==ui.selected) return "Preview";
    return r.atCurrentSpawn?"This spawn":"";
}
std::string rowTiming(const Route& r) {
    if (!r.manualReason.empty()) return r.manualReason;
    char time[48];
    Time setup=ui.loaded==r.id && ui.preview?ui.preview->setupMs:r.setupMs;
    if (setup!=UINT32_MAX) sprintf_s(time,"%sSetup %.3fs",r.joining?"Join / ":"",setup/1000.);
    else if (r.file.empty() && !r.headerChecked) return "Loading";
    else sprintf_s(time,"Total %.1fs",r.duration/1000.);
    return time;
}

void browser(const View& v) {
    using namespace ImGui;
    auto& io=GetIO();
    auto screen=io.DisplaySize;
    const float s=io.FontGlobalScale;
    SetNextWindowSize({std::min(880*s,screen.x-12),std::min(574*s,screen.y-12)});
    SetNextWindowPos({screen.x*.5f,screen.y*.5f},ImGuiCond_Always,{.5f,.5f});
    Begin("T1Router",&ui.open,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoMove);
    bool compact=GetWindowWidth()<610*s;
    TextColored(tint(sea),"T1 ROUTE STUDIO");
    if (!compact) {
        SameLine();
        TextDisabled("/  %.26s",ui.key.empty()?(v.connected?"Waiting for mission":"All maps"):ui.mission.c_str());
        SameLine(GetWindowWidth()-236*s);
    }
    if (SmallButton("Refresh")) ui.rescan=true;
    SameLine(); if (SmallButton(ui.settings?"Library":"Settings")) ui.settings=!ui.settings;
    SameLine(); if (SmallButton("Close  Esc")) ui.open=false;
    Separator();
    spawnToggle();
    if (ui.settings) {settings(); statusBar(v); End(); return;}
    float width=GetContentRegionAvail().x;
    SetNextItemWidth(width*.4f);
    ui.dirty|=InputTextWithHint("##search","Route, demo, recorder or credit",ui.search,sizeof ui.search);
    SameLine(); SetNextItemWidth(width*.20f);
    ui.dirty|=Combo("##result",&ui.result,"All results\0Capture\0Dropped\0Death\0Manual\0My routes\0");
    SameLine();
    if (ui.team==0 || ui.team==1) {
        TextColored(tint(sea),"%s only",sideName(ui.team));
    } else {
        SetNextItemWidth(width*.15f);
        ui.dirty|=Combo("##team",&ui.side,"All sides\0BE\0DS\0");
    }
    if (ui.dirty) { filterRows(v.connected); ui.reveal=true; }
    Route* chosen=ui.selectedIndex<0?nullptr:&ui.rows[ui.filtered[ui.selectedIndex]];
    if (compact && chosen && SmallButton(ui.detailOnly?"Back to list":"Selected route")) ui.detailOnly=!ui.detailOnly;
    float height=std::max(100.f,GetContentRegionAvail().y-GetFrameHeightWithSpacing()*(compact?3:2)-GetStyle().ItemSpacing.y*2);
    if (!compact || !ui.detailOnly || !chosen) {
        if (BeginChild("Library",{compact?-1:width*.49f,height},ImGuiChildFlags_Borders)) {
            if (ui.rankedLife && !ui.search[0] && !ui.result)
                TextDisabled("This spawn  %u   /   Team  %d",unsigned(ui.spawnRows.size()),ui.visible);
            else TextDisabled("%d routes   /   %s",ui.visible,v.connected&&!v.replay?"Click a row to follow":"Select to preview");
            if (!ui.visible) TextWrapped("No routes for this mission and filters.");
            ImGuiListClipper clip;
            clip.Begin(ui.visible);
            if (ui.reveal && ui.selectedIndex>=0) clip.IncludeItemByIndex(ui.selectedIndex);
            while (clip.Step()) for (int i=clip.DisplayStart;i<clip.DisplayEnd;++i) {
                auto& r=ui.rows[ui.filtered[i]];
                PushID(int(r.id));
                ImVec2 p=GetCursorScreenPos();
                bool selected=ui.selected==r.id;
                if (Selectable("##row",selected,0,{0,GetTextLineHeight()*2+8*s})) {
                    ui.selected=r.id; ui.selectedIndex=i;
                    chosen=&r;
                    if (v.connected && !v.replay) request(Operation::Follow,r.id);
                    else if (compact) ui.detailOnly=true;
                }
                if (selected && ui.reveal) {SetScrollHereY(.5f);ui.reveal=false;}
                if (IsItemVisible()) {
                    if (r.file.empty() && !r.headerChecked) ui.timingRequests.push_back(ui.filtered[i]);
                    auto* draw=GetWindowDrawList();
                    std::string title=r.title.empty()?(r.file.empty()?"#"+std::to_string(r.id)+"  "+r.map:r.credit):r.title;
                    title+="  "+std::string(sideName(r.team));
                    const char* state=rowState(r,v);
                    if (*state) title=std::string(state)+"  "+title;
                    draw->AddText({p.x+4,p.y+2},selected?sea:white,title.c_str());
                    std::string sub=rowTiming(r)+"  /  "+r.outcome;
                    if (r.file.empty() && !r.recorder.empty()) sub+="  /  POV "+r.recorder;
                    if (!r.file.empty()) sub+="  /  "+r.format;
                    draw->AddText({p.x+4,p.y+GetTextLineHeight()+5*s},selected?white:slate,sub.c_str());
                }
                PopID();
            }
        }
        EndChild();
        if (!compact) SameLine();
    }
    if (!compact || (ui.detailOnly && chosen)) {
        if (BeginChild("Route",{-1,height},ImGuiChildFlags_Borders) && chosen && ui.loaded==chosen->id)
            detail(*chosen,v);
        EndChild();
    }
    Separator();
    AlignTextToFramePadding();
    if (v.interrupted) TextColored(tint(coral),"Stopped   %u moves",v.moves);
    else if (v.marking) TextColored(tint(gold),"REC  %.1fs  %u moves",v.recordedMs/1000.,v.moves);
    else if (!v.player || v.replay) TextDisabled("Spawn to record a route");
    else TextDisabled(v.recording?"Moves + demo":"Native moves");
    if (!compact) SameLine();
    BeginDisabled(!v.player || v.replay || v.marking);
    if (Button("Begin")) action("T1Router::Begin");
    EndDisabled(); SameLine();
    BeginDisabled(!v.marking);
    if (Button(v.interrupted?"Save partial":"Save run")) action("T1RFinish");
    SameLine();
    if (Button("Cancel")) action("T1RCancel");
    EndDisabled();
    statusBar(v);
    End();
}
struct ContextScope {
    ImGuiContext* old = ImGui::GetCurrentContext();
    ~ContextScope() { ImGui::SetCurrentContext(old); }
};
static bool held[2][256]{};
void tickInput(ImGuiIO& io) {
    static const double frequency=[] {LARGE_INTEGER f;QueryPerformanceFrequency(&f);return double(f.QuadPart);}();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    io.DeltaTime=ui.last?std::clamp(float((now.QuadPart-ui.last)/frequency),.00001f,.1f):1.f/60;
    ui.last=now.QuadPart;
    if (!ui.open) return;
    HWND hwnd=WindowFromDC(wglGetCurrentDC());
    if (hwnd) {
        bool focused=GetActiveWindow()==hwnd;
        if (focused) ui.seenFocus=true;
        if (ui.seenFocus && focused!=ui.focused) {
            ui.focused=focused;
            ui.resetInput=true;
            if (!focused) std::memset(held,0,sizeof held);
        }
    }
    if (!ui.pointerSet) {
        ui.mouse={io.DisplaySize.x*.5f,io.DisplaySize.y*.5f};
        ui.pointerSet=true;
    }
    if (ui.resetInput || ui.mouse.x>=io.DisplaySize.x || ui.mouse.y>=io.DisplaySize.y) {
        io.ClearEventsQueue();
        io.ClearInputKeys();
        io.ClearInputMouse();
        io.AddFocusEvent(ui.focused);
        ui.mouse.x=std::clamp(ui.mouse.x,0.f,io.DisplaySize.x-1);
        ui.mouse.y=std::clamp(ui.mouse.y,0.f,io.DisplaySize.y-1);
        io.AddMousePosEvent(ui.mouse.x,ui.mouse.y);
        ui.resetInput=false;
    }
}
void initUI() {
    using namespace ImGui;
    ui.context = CreateContext();
    SetCurrentContext(ui.context);
    auto& io = GetIO();
    io.IniFilename = io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.MouseDrawCursor = true;
    auto& theme = GetStyle();
    theme.WindowRounding = 10;
    theme.ChildRounding = theme.FrameRounding = 5;
    theme.ItemSpacing = {8,6};
    theme.FramePadding = {7,5};
    theme.WindowPadding = {12,10};
    theme.Colors[ImGuiCol_WindowBg] = tint(IM_COL32(17,27,40,253));
    theme.Colors[ImGuiCol_ChildBg] = tint(IM_COL32(24,37,53,255));
    theme.Colors[ImGuiCol_TextDisabled] = tint(slate);
    theme.Colors[ImGuiCol_CheckMark] = tint(sea);
    theme.Colors[ImGuiCol_Button] = theme.Colors[ImGuiCol_Header] = tint(IM_COL32(23,86,96,255));
    theme.Colors[ImGuiCol_ButtonHovered] = theme.Colors[ImGuiCol_HeaderHovered] = tint(IM_COL32(30,112,119,255));
    theme.Colors[ImGuiCol_FrameBg] = tint(IM_COL32(38,56,74,255));
}

void prepareFont(HGLRC gl,ImGuiIO& io) {
    if (gl==ui.gl) return;
    // The GL2 backend holds one texture name. Switching Windows contexts
    // must neither delete a host texture nor upload a new atlas on every switch.
    static std::unordered_map<HGLRC,ImTextureID> fonts;
    auto& texture=fonts[gl];
    if (texture && glIsTexture(GLuint(texture))) io.Fonts->SetTexID(texture);
    else {
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        ImGui_ImplOpenGL2_CreateFontsTexture();
        texture=io.Fonts->TexID;
    }
    ui.gl=gl;
}

void layout(ImGuiIO& io,float width,float height) {
    io.DisplaySize = {width,height};
    io.MouseDrawCursor=ui.open;
    float base=std::clamp(std::min(width/1000.f,height/760.f),1.f,2.8f);
    io.FontGlobalScale=std::min(base*style.scale,std::max(1.f,width/425.f));
}

void menu() {
    using namespace ImGui;
    ui.lines=ui.inView=ui.pathVertices=ui.targetX=ui.targetY=0;
    ui.trim=ui.dots=0;
    if (ui.changed && (!ui.open || !ui.settings)) {
        style.sync(true); ui.changed=false;
    }
    const auto v=currentView();
    checkSpawn(v);
    if (follow.g && !follow.progress.done && v.connected && v.player && !v.replay) {
        follow.progress.update(*follow.g,v.position);
        if (follow.progress.done) follow.finishedAt=GetTickCount();
    }
    bool drawing=follow.g && (!follow.progress.done || GetTickCount()-follow.finishedAt<3000);
    if (!ui.open && !v.active && !drawing && !v.marking &&
        (ui.message.empty() || int32_t(ui.messageUntil-GetTickCount())<=0)) return;
    if (ui.open) {
        refreshRows();
        rankSpawn(v);
        if (ui.dirty) filterRows(v.connected);
        if (!ui.settings && ui.selectedIndex>=0) loadPreview(ui.rows[ui.filtered[ui.selectedIndex]]);
    }
    HGLRC gl = wglGetCurrentContext();
    if (!gl) return;
    GLint view[4];
    glGetIntegerv(GL_VIEWPORT,view);
    if (view[2]<320 || view[3]<240) return;
    if (camera.ready && cameraContext==gl) camera.prepare(float(view[3]));
    else camera.ready=false;
    State saved(gl);
    ContextScope scope;
    if (!ui.context) {
        initUI();
        ImGui_ImplOpenGL2_Init();
    }
    SetCurrentContext(ui.context);
    auto& io = GetIO();
    prepareFont(gl,io);
    layout(io,float(view[2]),float(view[3]));
    tickInput(io);
    ImGui_ImplOpenGL2_NewFrame();
    NewFrame();
    hud(v);
    if (ui.open) browser(v);
    ImGui::Render();
    auto* data = ImGui::GetDrawData();
    if (!data) { ui.open = false; return; }
    ImGui_ImplOpenGL2_RenderDrawData(data);
    ui.vertices = data->TotalVtxCount;
}
void __fastcall frame(void* self,void*) {
    try {
        ui.timingRequests.clear();
        menu();
        // Only newly visible rows need a prefix read. Keep file I/O outside
        // the ImGui frame and cache the result until the next refresh.
        for (auto i:ui.timingRequests) cacheRouteTiming(ui.rows[i]);
        if (ui.pending!=Operation::None) perform(currentView());
    } catch (...) {
        ui.open=false;
        ui.pending=Operation::None;
        ui.resetInput=true;
        try {notice("Router operation failed. Check your route files and permissions.");} catch (...) {}
    }
    camera.ready=false;
    present(self);
}

// Classic SimInputEvent fields. Only consume gameplay input while our panel is visible.
struct Input {
    char pad[0x24];
    float value;
    unsigned char device,object,code,action,ascii,mods;
};
using Dispatch = bool (__thiscall*)(void*,const Input*);
auto dispatch = reinterpret_cast<Dispatch>(0x52bd30);
struct Shortcut {
    unsigned char device{}, code{}, mods{};
} opening;
bool __fastcall input(void* self,void*,const Input* e) {
    bool mouse = e->device==2;
    bool button = (mouse && e->object==2) || e->device==3;
    if (button && e->action==2) {
        if (!held[mouse][e->code]) return dispatch(self,e);
        held[mouse][e->code] = false;
        if (!ui.open) return true;
    }
    if (!ui.open && button && e->action==1) {
        held[mouse][e->code]=false;
        // Bind commands run synchronously inside SimActionHandler. Remember the
        // actual key that opened the panel, including a player-defined rebind.
        bool result = dispatch(self,e);
        if (ui.open) opening = {e->device,e->code,e->mods};
        return result;
    }
    if (!ui.open || (!mouse && e->device!=3) || (!mouse && e->code==0x29))
        return dispatch(self,e);
    bool down=e->action==1;
    if (button && down) held[mouse][e->code]=true;
    if (!mouse && e->code==1 && down) {ui.open=false;return true;}
    // Own input as soon as the action map opens us, including the cold
    // library scan and long frames. Never leak a menu click into gameplay.
    bool toggle=button && down && opening.device==e->device && opening.code==e->code && opening.mods==e->mods;
    if (!ui.context || ui.resetInput || !ui.focused) {
        if (toggle) ui.open=false;
        return true;
    }
    ContextScope scope;
    ImGui::SetCurrentContext(ui.context);
    auto& io = ImGui::GetIO();
    if (toggle && (!io.WantTextInput || (e->mods&0x3c))) {
        ui.open = false;
        return true;
    }
    if (mouse) {
        if (button && e->code<5) io.AddMouseButtonEvent(e->code,down);
        else if ((e->object==11 || e->object==12) && std::isfinite(e->value)) {
            float& p = e->object==11 ? ui.mouse.x : ui.mouse.y;
            float edge = e->object==11 ? io.DisplaySize.x : io.DisplaySize.y;
            p = std::clamp(p+e->value,0.f,edge-1);
            io.AddMousePosEvent(ui.mouse.x,ui.mouse.y);
        } else if (e->object==13 && std::isfinite(e->value) && e->value!=0)
            io.AddMouseWheelEvent(0,std::abs(e->value)>=120?e->value/120.f:e->value);
    } else {
        io.AddKeyEvent(ImGuiMod_Shift,(e->mods&3)!=0);
        io.AddKeyEvent(ImGuiMod_Ctrl,(e->mods&12)!=0);
        if (down && e->ascii>=32 && e->ascii<127 && !(e->mods&12)) io.AddInputCharacter(e->ascii);
        static const struct { int code; ImGuiKey key; } keys[] = {
            {14,ImGuiKey_Backspace},{15,ImGuiKey_Tab},{28,ImGuiKey_Enter},{57,ImGuiKey_Space},
            {200,ImGuiKey_UpArrow},{203,ImGuiKey_LeftArrow},{205,ImGuiKey_RightArrow},
            {208,ImGuiKey_DownArrow},{211,ImGuiKey_Delete},{30,ImGuiKey_A}
        };
        for (auto k : keys) if (k.code==e->code) io.AddKeyEvent(k.key,down);
    }
    return true;
}
} // namespace

bool installOverlay() {
    if (DetourTransactionBegin()!=NO_ERROR) return false;
    if (DetourUpdateThread(GetCurrentThread())!=NO_ERROR ||
        !attachCapture() ||
        DetourAttach(&(PVOID&)finishScene,scene)!=NO_ERROR ||
        DetourAttach(&(PVOID&)present,frame)!=NO_ERROR ||
        DetourAttach(&(PVOID&)dispatch,input)!=NO_ERROR) {
        DetourTransactionAbort();
        return false;
    }
    return DetourTransactionCommit()==NO_ERROR;
}
void unload() { follow={}; }
void pinLife(uint32_t life) {ui.lastLife=ui.pinned=life;}
void cycleRoute(const View& v,int direction) {
    if (!ui.open && atSpawn(v) && !needsRows()) selectSpawn(v,direction);
}
bool needsRows() {return !ui.playlistKnown;}
const Route* practiceRoute(unsigned id,bool replay) {
    if (!id || id>ui.playlist.size()) return nullptr;
    auto& r=ui.playlist[id-1];
    return (replay ? !r.guideOnly() : onSide(r,ui.key,ui.team))?&r:nullptr;
}
void resetRows() {
    ui.playlist.clear();
    ui.playlistKnown=true;
    ui.rescan=ui.dirty=true;
    ui.editId=ui.loaded=0;
    if (follow.g && follow.route.file.empty()) unload();
}
void refreshLibrary() {ui.rescan=true;}
void notice(std::string text) {ui.message=std::move(text);ui.messageUntil=GetTickCount()+3500;}
void setMission(const char* name,int team) {
    if (!ui.configured) {
        style.sync(false);
        ui.automatic=GetPrivateProfileIntA("Routes","AutoSpawn",0,configPath().c_str())==1;
        ui.configured=true;
    }
    if (ui.mission!=name || ui.team!=team) {
        unload();
        ui.mission=name;
        ui.key=missionKey(name);
        ui.editId=ui.selected=ui.loaded=ui.side=ui.result=0;
        ui.search[0]=0; ui.reveal=true;
        ui.lastLife=ui.pinned=ui.rankedLife=0;
        ui.dirty=true;
    }
    ui.team=team;
}
bool panel(const char* selection,const char* mission,int team) {
    setMission(mission,team);
    ui.open = *selection ? strcmp(selection,"0")!=0 : !ui.open;
    if (!ui.open) return false;
    opening = {};
    ui.settings=ui.detailOnly=false;
    ui.resetInput=true;
    ui.last=0;
    ui.reveal=ui.dirty=true;
    if (ui.rows.empty()) ui.rescan=true;
    if (*selection) {
        ui.selected = strtoul(selection,nullptr,10);
        ui.search[0] = 0;
        ui.side = ui.result = 0;
    }
    return true;
}
void addRow(Route row) {
    if (row.id == ui.playlist.size()+1 && row.id<=999999) {
        ui.playlist.push_back(std::move(row));
        ui.playlistKnown=true;
        ui.rescan=true;
    }
}
const char* status() {
    static char result[384];
    auto v=currentView();
    sprintf_s(result,"open=%d rows=%u selected=%u poses=%u vertices=%d guide=%u lines=%d inView=%d map=%.32s team=%d shown=%d follow=%u path=%d moves=%u target=%d,%d trim=%u dots=%u auto=%d setupMs=%u joinMs=%u",
        int(ui.open),unsigned(ui.playlist.size()),ui.selected,unsigned(
            !ui.open && follow.g ? follow.g->poses.size() : !ui.open && v.guide ? v.guide->poses.size() :
            ui.preview && ui.loaded==ui.selected?ui.preview->poses.size():0),
        ui.vertices,v.active,ui.lines,ui.inView,ui.mission.c_str(),ui.team,ui.visible,follow.route.id,ui.pathVertices,v.moves,ui.targetX,ui.targetY,ui.trim,ui.dots,int(ui.automatic),
        follow.g?follow.g->setupMs:UINT32_MAX,follow.route.entryMs());
    return result;
}
} // namespace router

#ifdef ROUTER_UI_TESTS
#include "../tests/browser_checks.h"
#endif
