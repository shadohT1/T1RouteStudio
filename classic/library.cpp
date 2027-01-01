#include "library.h"
#include <windows.h>
#include <shlobj.h>
#include <sstream>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <limits>
#include <unordered_map>

namespace router {
std::string missionKey(std::string name) {
    name = name.substr(name.find_last_of("/\\")+1);
    if (auto n=name.find('#'); n!=name.npos) name.resize(n);
    std::string key;
    for (unsigned char c : name) if (c!=' ' && c!='-' && c!='_') key+=char(tolower(c));
    if (key.size()>=4 && key.compare(key.size()-4,4,".mis")==0) key.resize(key.size()-4);
    // Known stock/LT counterparts only. Never substring-match arbitrary missions.
    if (key=="dx" || key=="dxlt" || key=="dangerouscrossinglt") return "dangerouscrossing";
    if (key=="sh" || key=="shlt" || key=="stonehengelt") return "stonehenge";
    if (key=="hildebrandlt") return "hildebrand";
    return key;
}

std::string safeName(std::string name) {
    for (char& c : name) if (!isalnum((unsigned char)c) && c!='-' && c!='_' && c!=' ') c='_';
    if (name.size()>70) name.resize(70);
    while (!name.empty() && name.back()==' ') name.pop_back();
    return name;
}

fs::path libraryRoot() {
    static auto root=[]() -> fs::path {
        wchar_t path[MAX_PATH]{};
        // Optional override for isolated fixtures and portable installations.
        DWORD len=GetEnvironmentVariableW(L"T1ROUTER_MYROUTES",path,MAX_PATH);
        if (len && len<MAX_PATH && fs::path(path).is_absolute()) return path;
        if (SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_PERSONAL,nullptr,SHGFP_TYPE_CURRENT,path)))
            return fs::path(path)/"MyRoutes";
        return fs::absolute("recordings/MyRoutes");
    }();
    return root;
}
std::string configPath() {return fs::absolute("plugins/T1Router.ini").string();}

namespace {
struct Header {
    char magic[4];
    char map[96];
    int team;
    uint32_t count;
};
static_assert(sizeof(Header)==108);
enum : uint32_t { SpawnStart=1, Partial=2 };
size_t stride(const Header& h) {
    return h.magic[3]=='2' ? sizeof(MoveKey) : offsetof(MoveKey,observedMs);
}
bool header(std::istream& in, Header& h,uint32_t& flags) {
    if (!in.read(reinterpret_cast<char*>(&h),sizeof h) || memcmp(h.magic,"T1M",3) ||
        (h.magic[3]!='1' && h.magic[3]!='2') || !h.map[0] || h.map[95] ||
        h.team< -1 || h.team>1 || h.count<2 || h.count>200000) return false;
    flags=SpawnStart;
    if (h.magic[3]=='2' && (!in.read(reinterpret_cast<char*>(&flags),sizeof flags) ||
        (flags&~(SpawnStart|Partial)))) return false;
    auto pos=in.tellg();
    in.seekg(0,std::ios::end);
    if (!in || in.tellg()-pos!=std::streamoff(h.count*stride(h))) return false;
    return bool(in.seekg(pos));
}
bool moveKey(std::istream& in,const Header& h,MoveKey& m) {
    if (!in.read(reinterpret_cast<char*>(&m),stride(h))) return false;
    if (h.magic[3]=='1' || m.observedMs==UINT32_MAX) m.observedMs=m.ms;
    return m.ms<=m.observedMs && m.observedMs<=7200000 && std::isfinite(m.position.length()) &&
           std::isfinite(m.damage);
}
void point(Guide& g,Time ms,Point p) {
    bool gap=!g.poses.empty() && (p-g.poses.back().point).length() >
        std::max(30.f,(ms-g.poses.back().ms)*.3f);
    g.poses.push_back({ms,p,gap});
    g.duration=ms;
}
bool recorded(std::istream& in,Route& r,Guide* out,std::vector<MoveKey>* samples=nullptr) {
    Header h{};
    uint32_t flags;
    if (!header(in,h,flags)) return false;
    r.map=h.map; r.team=h.team; r.partial=(flags&Partial)!=0;
    r.spawnStart=(flags&SpawnStart) && !r.partial;
    if (!out) {
        MoveKey first{},last{};
        if (!moveKey(in,h,first) || first.ms!=0) return false;
        in.seekg(-std::streamoff(stride(h)),std::ios::end);
        if (!moveKey(in,h,last) || !last.ms || last.ms!=last.observedMs || first.observedMs>last.ms) return false;
        r.start=first.position; r.duration=last.ms;
        return true;
    }
    Guide& g=*out;
    g.grab=UINT32_MAX;
    MoveKey prev{};
    unsigned held=0;
    for (unsigned i=0;i<h.count;++i) {
        MoveKey m{};
        if (!moveKey(in,h,m) || (!i && m.ms!=0) ||
            (i && (m.ms<=prev.ms || (prev.observedMs!=prev.ms && m.observedMs!=prev.observedMs)))) return false;
        unsigned keys=(m.raw[16]?1:0)|(m.raw[18]?2:0)|(m.raw[17]?4:0)|(m.raw[19]?8:0);
        if (keys!=held) g.changes.push_back({m.ms,keys});
        held=keys;
        if (!i || m.observedMs!=prev.observedMs) {
            if (samples) samples->push_back(m);
            point(g,m.observedMs,m.position);
            if (i && m.damage>prev.damage && prev.ammo>0 && m.ammo==prev.ammo-1)
                g.boosts.push_back(m.observedMs);
        }
        prev=m;
    }
    if (prev.ms!=prev.observedMs || in.peek()!=EOF) return false;
    // A single batch can hold several moves but just one measured position.
    if (g.poses.size()==1) g.poses.insert(g.poses.begin(),{0,prev.position,0});
    r.duration=g.duration;
    return true;
}
int suggestedTeam(const std::string& name) {
    bool be=name.find("_BE_")!=name.npos,ds=name.find("_DS_")!=name.npos;
    return be==ds ? -1 : be ? 0 : 1;
}
// Early T1Router and T1Overlay used the same six-column text format.
// No timing or damage fields. The 250 ms interval is an estimate.
bool textRoute(std::istream& in,Route& r,Guide* out) {
    // Most .txt files are unrelated. Bound the identifying line before
    // scanning the rest of the file for a sample count.
    char first[64]{};
    if (!in.getline(first,sizeof first)) return false;
    std::string line=first;
    if (!line.empty() && line.back()=='\r') line.pop_back();
    if (line!="# Route recorded by T1Router" && line!="# Route recorded by T1Overlay") return false;
    r.spawnStart=false;
    r.team=-1;
    if (out) out->grab=UINT32_MAX;
    unsigned n=0;
    while (std::getline(in,line)) {
        if (line.size()>4096) return false;
        while (!line.empty() && isspace((unsigned char)line.back())) line.pop_back();
        if (line.empty()) continue;
        if (line.front()=='#') {
            if (n) return false;
            if (line.rfind("# MAPNAME:",0)==0) {
                std::string name=line.substr(10);
                if (name.empty() || (!r.map.empty() && name!=r.map)) return false;
                r.map=name;
            }
            if (line.rfind("# TEAM:",0)==0 || line.rfind("# FILENAME_SUGGESTION:",0)==0) {
                int side=line=="# TEAM:BE"?0:line=="# TEAM:DS"?1:suggestedTeam(line);
                if (side<0 || (r.team!=-1 && side!=r.team)) return false;
                r.team=side;
            }
            continue;
        }
        if (r.map.empty() || n>=200000) return false;
        if (!n || out) {
            Point p{},v{};
            char extra;
            std::istringstream data(line);
            if (!(data>>p.x>>p.y>>p.z>>v.x>>v.y>>v.z) || (data>>extra) ||
                !std::isfinite(p.length()) || !std::isfinite(v.length())) return false;
            if (!n) r.start=p;
            if (out) point(*out,n*250,p);
        }
        ++n;
    }
    if (n<2 || !in.eof()) return false;
    r.duration=(n-1)*250;
    return true;
}

// Read data only. Do not exec old .cs files. The original writer omitted the
// separator between vertical velocity (three decimals) and damage in some files.
bool legacy(std::istream& in,Route& r,Guide* out) {
    std::string line,var;
    unsigned count=0;
    float lastDamage=0,lastSpeed=0;
    int lastAmmo=0;
    while (std::getline(in,line)) {
        if (line.size()>4096) return false;
        if (line.rfind("// T1Router:manual",0)==0) r.spawnStart=false;
        if (line.rfind("// MAPNAME:",0)==0) {
            if (count) return false;
            r.map=line.substr(11);
            while (!r.map.empty() && isspace((unsigned char)r.map.back())) r.map.pop_back();
        }
        if (line.rfind("$RouteData::",0)!=0) continue;
        if (!count && line.find("_Count")!=line.npos) {
            auto n=line.find('=');
            if (n==line.npos || r.map.empty()) return false;
            char* end{};
            count=strtoul(line.c_str()+n+1,&end,10);
            while (isspace((unsigned char)*end)) ++end;
            if (*end!=';' || count<2 || count>200000) return false;
            var=line.substr(0,line.rfind("_Count"));
            r.team=suggestedTeam(var);
            r.duration=(count-1)*250;
            if (out) out->grab=UINT32_MAX;
            continue;
        }
        size_t i=out?out->poses.size():0;
        if (i>=count || line.rfind(var+"["+std::to_string(i)+"]",0)!=0) return false;
        auto q=line.find('"');
        auto end=line.rfind('"');
        if (q==line.npos || end==q) return false;
        std::istringstream data(line.substr(q+1,end-q-1));
        Point p{}; float x,y,damage; int ammo; std::string z;
        if (!(data>>p.x>>p.y>>p.z>>x>>y>>z) || !std::isfinite(p.length())) return false;
        auto decimal=z.find('.');
        if (decimal!=z.npos && z.find('.',decimal+1)!=z.npos && z.size()>decimal+4) {
            char* rest{};
            damage=strtof(z.c_str()+decimal+4,&rest);
            if (*rest) return false;
            z.resize(decimal+4);
        } else if (!(data>>damage)) return false;
        char* rest{};
        if (!std::isfinite(strtof(z.c_str(),&rest)) || *rest) return false;
        char extra;
        if (!(data>>ammo) || (data>>extra) || !std::isfinite(damage)) return false;
        if (!out) { r.start=p; return true; }
        Time t=Time(out->poses.size())*250;
        point(*out,t,p);
        float speed=hypotf(x,y);
        if (t && damage>lastDamage && lastAmmo>0 && ammo==lastAmmo-1 && speed>lastSpeed+1)
            out->boosts.push_back(t);
        lastDamage=damage; lastSpeed=speed; lastAmmo=ammo;
    }
    return out && count && out->poses.size()==count;
}
fs::path demoPath(unsigned id,const char* ext) {
    char s[96];
    sprintf_s(s,"recordings/T1Router/route%04u.%s",id,ext);
    return s;
}
std::string aliasKey(unsigned id) {return "route"+std::to_string(id);}

// Store personal settings under the relative filename, independent of row
// order. Escape bytes that could be interpreted as INI delimiters.
std::string personalKey(const fs::path& file) {
    std::string key;
    const char hex[]="0123456789ABCDEF";
    for (unsigned char c:file.lexically_relative(libraryRoot()).generic_u8string()) {
        if (isalnum(c) || c=='/' || c=='-' || c=='_' || c=='.') key+=char(c);
        else { key+='%'; key+=hex[c>>4]; key+=hex[c&15]; }
    }
    return key;
}
int preference(const char* section,const fs::path& path,int fallback) {
    return int(GetPrivateProfileIntA(section,personalKey(path).c_str(),fallback,configPath().c_str()));
}
bool storePreference(const char* section,const fs::path& path,int value) {
    return WritePrivateProfileStringA(section,personalKey(path).c_str(),value<0?nullptr:value?"1":"0",
                                      configPath().c_str())!=0;
}
bool readPersonal(std::istream& in,const Route& r,Route& meta,Guide* out) {
    if (r.format=="moves") return recorded(in,meta,out);
    if (r.format=="legacy") return legacy(in,meta,out);
    if (r.format!="text" || !textRoute(in,meta,out)) return false;
    if (meta.team==-1) {
        meta.assignable=true;
        int team=preference("TextTeam",r.file,-1);
        if (team==0 || team==1) meta.team=team;
    }
    return true;
}
bool writeAll(HANDLE file,const void* data,DWORD size) {
    DWORD n=0;
    return WriteFile(file,data,size,&n,nullptr) && n==size;
}
}

fs::path Capture::save() const {
    if (moves.size()<2 || moves.size()>200000 || map.empty() || map.size()>=96 || team< -1 || team>1) return {};
    auto folder=libraryRoot()/safeName(map);
    std::error_code ec;
    fs::create_directories(folder,ec);
    if (ec || (GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)) return {};
    std::string base=safeName(map)+(team==0?"_BE":team==1?"_DS":"")+"_Route";
    Header h{{'T','1','M','2'},{},team,uint32_t(moves.size())};
    uint32_t flags=partial?Partial:spawnStart?SpawnStart:0u;
    strncpy_s(h.map,map.c_str(),_TRUNCATE);
    for (int i=1;i<10000;i++) {
        char suffix[24]; sprintf_s(suffix,"%02d.t1route",i);
        auto file=folder/(base+suffix);
        HANDLE f=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if (f==INVALID_HANDLE_VALUE) {
            if (GetLastError()==ERROR_FILE_EXISTS) continue;
            return {};
        }
        bool ok=writeAll(f,&h,sizeof h) && writeAll(f,&flags,sizeof flags) &&
            writeAll(f,moves.data(),DWORD(moves.size()*sizeof(MoveKey)));
        CloseHandle(f);
        if (ok) return file;
        DeleteFileW(file.c_str()); // only the incomplete file just created by this call
        return {};
    }
    return {};
}

bool readRoute(const Route& r,Guide& g) {
    g={};
    std::ifstream in(r.file.empty()?demoPath(r.id,"guide"):r.file,std::ios::binary);
    Guide next;
    if (r.file.empty()) {
        if (!next.load(in) || (r.duration && next.duration!=r.duration)) return false;
        if (!r.manualReason.empty()) next.setupMs=UINT32_MAX;
    } else {
        Route meta{};
        if (!readPersonal(in,r,meta,&next) || meta.map!=r.map || meta.team!=r.team ||
            meta.duration!=r.duration || meta.partial!=r.partial) return false;
        next.indexPath();
    }
    // Demo caches lack damage and inventory. Mark only plausible trigger/acceleration pairs.
    if (r.file.empty()) for (auto c : next.changes) if ((c.buttons&8) && c.ms>=200 &&
            c.ms<next.finishTime() && next.finishTime()-c.ms>400) {
        Point before=next.position(c.ms)-next.position(c.ms-200);
        Point after=next.position(c.ms+400)-next.position(c.ms+200);
        if (hypotf(after.x,after.y)>hypotf(before.x,before.y)+1.5f &&
            (next.boosts.empty() || c.ms-next.boosts.back()>650)) next.boosts.push_back(c.ms);
    }
    g=std::move(next);
    return true;
}

bool onSide(const Route& row,const std::string& key,int team) {
    return (team==0 || team==1) && row.team==team && !key.empty() &&
        (row.key.empty()?missionKey(row.map)==key:row.key==key);
}

void cacheRouteTiming(Route& row) {
    if (row.headerChecked || row.start || !row.file.empty()) return;
    row.headerChecked=true; // Retry a missing guide only on library refresh.
    std::ifstream in(demoPath(row.id,"guide"),std::ios::binary);
    uint32_t h[5]; Pose first{};
    if (!Guide::readHeader(in,h) || (row.duration && h[1]!=row.duration) ||
        !in.read(reinterpret_cast<char*>(&first),sizeof first) || first.ms>h[1] ||
        !std::isfinite(first.point.length())) return;
    row.start=first.point;
    row.grabMs=h[2];
    uint32_t remaining=h[3]-1;
    if (!row.manualReason.empty()) return;
    auto readPose=[&](Pose& p) {
        if (!remaining) return false;
        --remaining;
        return in.read(reinterpret_cast<char*>(&p),sizeof p) && p.ms<=h[1];
    };
    Pose last=first;
    row.setupMs=measureSetup(row.grabMs,first,[&](Pose& p) {
        if (!readPose(p)) return false;
        last=p;
        return true;
    });
    // Only an explicit entry in the playlist can nominate a second spawn.
    // It must be a real sample during the first three seconds of movement.
    if (!row.joinMs || row.setupMs==UINT32_MAX || row.joinMs>=row.grabMs) return;
    Time departure=row.grabMs-row.setupMs;
    if (row.joinMs<=departure || row.joinMs-departure>3000) return;
    while (last.ms<row.joinMs) {
        Time previous=last.ms;
        if (!readPose(last) || last.ms<previous || last.discontinuity) return;
    }
    if (last.ms==row.joinMs && std::isfinite(last.point.length())) row.joinPoint=last.point;
}

std::vector<size_t> spawnOrder(std::vector<Route>& rows,const std::string& key,int team,Point position) {
    std::vector<size_t> order;
    float closest=std::numeric_limits<float>::max();
    Point anchor{};
    for (size_t i=0;i<rows.size();++i) {
        auto& row=rows[i];
        row.atCurrentSpawn=false;
        row.joining=false;
        if (!row.spawnStart || !row.manualReason.empty() || row.partial || !onSide(row,key,team)) continue;
        cacheRouteTiming(row);
        if (!row.start) continue;
        // DX has distinct starts 8.7 m apart. Allow for the difference in
        // stock/LT drop heights, then group observations of the closest start.
        Point delta=*row.start-position;
        if (!nearSpawn(delta)) {
            if (row.joinPoint && nearSpawn(*row.joinPoint-position)) {
                row.joining=true;
                order.push_back(i);
            }
            continue;
        }
        float d=delta.dot(delta);
        if (d<closest) { closest=d; anchor=*row.start; }
        order.push_back(i);
    }
    order.erase(std::remove_if(order.begin(),order.end(),[&](size_t i) {
        if (rows[i].joining) return false;
        Point offset=*rows[i].start-anchor;
        return offset.x*offset.x+offset.y*offset.y>1.f || std::abs(offset.z)>3.f;
    }),order.end());
    for (auto i:order) rows[i].atCurrentSpawn=true;
    std::sort(order.begin(),order.end(),[&](size_t i,size_t j) {
        const auto& a=rows[i];
        const auto& b=rows[j];
        // A join may already have speed. Compare full movement-to-grab
        // times, never the shorter remaining time at the passing point.
        if (a.setupMs!=b.setupMs) return a.setupMs<b.setupMs;
        Point da=*(a.joining?a.joinPoint:a.start)-position,db=*(b.joining?b.joinPoint:b.start)-position;
        if (da.dot(da)!=db.dot(db)) return da.dot(da)<db.dot(db);
        return a.id<b.id;
    });
    return order;
}

const Route* spawnRoute(const std::vector<Route>& rows,const std::vector<size_t>& order,Guide& guide,
                        unsigned current,int direction) {
    // Start with the fastest route when there is no active route here.
    auto active=std::find_if(order.begin(),order.end(),[&](size_t i){return rows[i].id==current;});
    const size_t count=order.size();
    const size_t origin=active==order.end()?0:size_t(active-order.begin());
    for (size_t step=active==order.end()?0:1;step<count;++step) {
        size_t index=(origin+(direction<0?count-step:step))%count;
        auto* row=&rows[order[index]];
        if (readRoute(*row,guide) && (guide.poses.front().point-*row->start).length()<.001f &&
            guide.grab==row->grabMs && guide.setupMs==row->setupMs &&
            (!row->joining || (guide.position(row->joinMs)-*row->joinPoint).length()<.001f) &&
            (guide.grab==UINT32_MAX || guide.grab<=guide.finishTime()))
            return row;
    }
    guide={};
    return nullptr;
}

void scanLibrary(std::vector<Route>& list,const std::vector<Route>* playlist,const std::vector<Route>* prior) {
    std::unordered_map<fs::path,unsigned> previous;
    for (auto& r:prior?*prior:list) if (!r.file.empty()) previous.emplace(r.file,r.id);
    static unsigned nextId=1000000;
    if (playlist) list=*playlist;
    auto config=configPath();
    for (auto& r : list) if (r.file.empty()) {
        char name[96]{};
        GetPrivateProfileStringA("Titles",aliasKey(r.id).c_str(),"",name,sizeof name,config.c_str());
        r.title=name;
    }
    list.erase(std::remove_if(list.begin(),list.end(),[](const Route& r) {
        if (!r.file.empty()) return true;
        auto path=demoPath(r.id,r.guideOnly()?"guide":"rec");
        std::error_code ec;
        return !fs::exists(path,ec) && !ec && fs::exists(path.parent_path()/"Trash"/path.filename(),ec);
    }),list.end());
    std::error_code ec;
    auto root=libraryRoot();
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(root,fs::directory_options::skip_permission_denied,ec),end;
         !ec && it!=end;it.increment(ec)) {
        auto path=it->path();
        if ((GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT) ||
            !_wcsicmp(path.filename().c_str(),L"Trash") || it.depth()>12) {
            it.disable_recursion_pending(); continue;
        }
        std::error_code fileError;
        auto ext=path.extension();
        if (it->is_regular_file(fileError) && (!_wcsicmp(ext.c_str(),L".cs") ||
            !_wcsicmp(ext.c_str(),L".txt") || !_wcsicmp(ext.c_str(),L".t1route")) &&
            it->file_size(fileError)<16000000)
            files.push_back(path);
    }
    std::sort(files.begin(),files.end());
    for (auto& path : files) {
        auto ext=path.extension();
        auto format=!_wcsicmp(ext.c_str(),L".txt")?"text":!_wcsicmp(ext.c_str(),L".cs")?"legacy":"moves";
        Route r{0,"",-1,path.stem().u8string(),"personal",0,format,path};
        std::ifstream in(path,std::ios::binary);
        if (!readPersonal(in,r,r,nullptr)) continue;
        r.spawnStart=!r.partial && (r.team==0 || r.team==1) && preference("PersonalSpawn",path,r.spawnStart)==1;
        auto old=previous.find(path);
        r.id=old==previous.end()?++nextId:old->second;
        list.push_back(std::move(r));
    }
}

bool setSpawnEligible(Route& r,bool eligible) {
    if (r.file.empty() || r.partial || (r.team!=0 && r.team!=1) ||
        !storePreference("PersonalSpawn",r.file,eligible)) return false;
    r.spawnStart=eligible;
    return true;
}
bool setTextTeam(Route& r,int team) {
    if (!r.assignable || r.format!="text" || r.file.empty() || team< -1 || team>1 ||
        !storePreference("TextTeam",r.file,team)) return false;
    r.team=team;
    if (team==-1) r.spawnStart=false;
    return true;
}

fs::path exportLegacy(const Route& r,const Guide& g) {
    if (r.file.empty() || r.format!="moves" || r.partial || (r.team!=0 && r.team!=1) ||
        r.map.find_first_of("\r\n")!=r.map.npos || g.poses.size()<2 || !g.finishTime()) return {};
    // Legacy .cs has fixed 250 ms spacing and no way to encode a restore.
    std::ifstream in(r.file,std::ios::binary);
    std::vector<MoveKey> observed;
    Guide source;
    Route meta{};
    if (!recorded(in,meta,&source,&observed) || meta.map!=r.map || meta.team!=r.team ||
        meta.partial || source.duration!=g.duration || source.poses.size()!=g.poses.size()) return {};
    for (size_t i=0;i<g.poses.size();++i) {
        const auto &a=source.poses[i],&b=g.poses[i];
        if (a.ms!=b.ms || (a.point-b.point).length()!=0 || a.discontinuity) return {};
    }
    auto name=safeName(r.map);
    for (char& c:name) if ((unsigned char)c>=128 || !isalnum((unsigned char)c)) c='_';
    auto var="$RouteData::"+name+(r.team==0?"_BE_":"_DS_")+"Export";
    Time count=(g.duration+249)/250+1;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<"// Route recorded by T1Router Plugin\n// MAPNAME:"<<r.map
       <<"\n// T1Router:manual\n// Positions resampled every 250 ms. Velocity estimated from positions.\n"
       <<var<<"_Count = "<<count<<";\n"<<std::fixed<<std::setprecision(3);
    size_t sample=0;
    for (Time i=0;i<count;++i) {
        Time t=std::min(g.duration,i*250),a=t>125?t-125:0,b=std::min(g.duration,t+125);
        Point pos=g.position(t),dv=g.position(b)-g.position(a);
        float rate=1000.f/(b-a);
        while (sample+1<observed.size() && observed[sample+1].observedMs<=t) ++sample;
        const auto& key=observed[sample];
        out<<var<<"["<<i<<"] = \""<<pos.x<<" "<<pos.y<<" "<<pos.z<<" "
           <<dv.x*rate<<" "<<dv.y*rate<<" "<<dv.z*rate<<" "<<key.damage<<" "<<key.ammo<<"\";\n";
    }
    if (!out) return {};
    auto bytes=out.str();
    auto dest=r.file.parent_path()/(r.file.stem().wstring()+L"_export.cs");
    HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f==INVALID_HANDLE_VALUE) return {};
    bool ok=writeAll(f,bytes.data(),DWORD(bytes.size()));
    CloseHandle(f);
    if (!ok) { DeleteFileW(dest.c_str()); return {}; }
    return dest;
}

bool renameRoute(Route& r,const std::string& name) {
    if (name.empty() || name!=safeName(name)) return false;
    if (r.file.empty()) {
        if (!WritePrivateProfileStringA("Titles",aliasKey(r.id).c_str(),name.c_str(),configPath().c_str())) return false;
        r.title=name;
    } else {
        auto dest=r.file.parent_path()/(fs::u8path(name).wstring()+r.file.extension().wstring());
        if (r.file==dest) return true;
        for (auto section:{"TextTeam","PersonalSpawn"}) {
            // A new file must not inherit old overrides from its destination.
            if (preference(section,dest,-1)!=-1) return false;
        }
        if (!MoveFileW(r.file.c_str(),dest.c_str())) return false;
        for (auto section:{"TextTeam","PersonalSpawn"}) {
            int val=preference(section,r.file,-1);
            if (val!=-1 && storePreference(section,dest,val)) storePreference(section,r.file,-1);
        }
        r.file=dest; r.credit=name;
    }
    return true;
}
bool trashRoute(const Route& r,std::string* error) {
    if (error) *error="Cannot move to Trash. Check for duplicate names and file permissions.";
    auto file=r.file.empty()?demoPath(r.id,r.guideOnly()?"guide":"rec"):r.file;
    auto root=r.file.empty()?file.parent_path():libraryRoot();
    auto rel=file.lexically_relative(root);
    if (rel.empty() || *rel.begin()==".." || rel.is_absolute()) return false;
    auto trash=root/"Trash";
    std::error_code ec;
    auto ensure=[](const fs::path& p) {
        std::error_code err;
        fs::create_directory(p,err);
        return !err && !(GetFileAttributesW(p.c_str())&FILE_ATTRIBUTE_REPARSE_POINT);
    };
    if (!ensure(trash)) return false;
    for (const auto& part:rel.parent_path()) {
        if (part==".." || part==".") return false;
        trash/=part;
        if (!ensure(trash)) return false;
    }
    if (!r.file.empty()) {
        if (!MoveFileW(file.c_str(),(trash/file.filename()).c_str())) return false;
        for (auto section:{"TextTeam","PersonalSpawn"})
            if (preference(section,file,-1)!=-1) storePreference(section,file,-1);
        return true;
    }
    // A same-numbered recording can belong to a different library.
    if (r.guideOnly()) return MoveFileW(file.c_str(),(trash/file.filename()).c_str())!=0;
    auto guide=demoPath(r.id,"guide");
    auto hasGuide=fs::exists(guide,ec);
    if (ec || fs::exists(trash/guide.filename(),ec) || ec ||
        !MoveFileW(file.c_str(),(trash/file.filename()).c_str())) return false;
    if (!hasGuide || MoveFileW(guide.c_str(),(trash/guide.filename()).c_str())) return true;
    if (!MoveFileW((trash/file.filename()).c_str(),file.c_str()) && error)
        *error="Partial Trash move. Recording is in Trash, guide remains in the library.";
    return false;
}

void Progress::update(const Guide& g,Point pos) {
    if (done || !std::isfinite(pos.length()) || g.poses.empty()) return;
    if (sampled && (pos-*sampled).dot(pos-*sampled)<1e-8f) return;
    sampled=pos;
    // Bound the forward search by displacement since the last accepted
    // advance. Camera rotation, frame count and backtracking add no budget.
    // A missed frame can cover a much larger distance than a walking step.
    auto& p=g.poses;
    Point current=g.position(ms),delta=pos-current,travel=pos-anchor;
    float best=delta.dot(delta);
    Time nearest=ms;
    float allowance=std::min(90.f,2.f+1.75f*(started?travel.length():std::sqrt(best)));
    float limit=g.distanceAt(ms)+allowance;
    size_t last=g.finishIndex();
    auto first=std::upper_bound(p.begin(),p.end(),ms,[](Time t,const Pose& b){return t<b.ms;});
    for (size_t i=std::max<size_t>(1,first-p.begin());i<=last && g.meters[i-1]<limit;++i) {
        const auto &a=p[i-1], &b=p[i];
        Point ab=b.point-a.point, ap=pos-a.point;
        float len2=ab.dot(ab);
        if (b.discontinuity || b.ms==a.ms) {
            Point gap=pos-b.point;
            float d=gap.dot(gap);
            if (started && d<best && d<64) {best=d; nearest=b.ms;}
            break;
        }
        if (len2<1e-8f) continue;
        float f=std::clamp(ap.dot(ab)/len2,0.f,1.f);
        Time t=a.ms+Time(std::round(f*(b.ms-a.ms)));
        if (t<=ms || g.meters[i-1]+f*(g.meters[i]-g.meters[i-1])>limit) continue;
        Point error=ap-Point{ab.x*f,ab.y*f,ab.z*f};
        if (started && travel.dot(delta-error)<0) continue;
        float d=error.dot(error);
        if (d<best) {best=d; nearest=t;}
    }
    if (best>(started?400.f:100.f)) return;
    if (!started || nearest!=ms) anchor=pos;
    started=true;
    ms=nearest;
    done=g.meters[last]-g.distanceAt(ms)<2 && (pos-p[last].point).length()<4;
}
}
