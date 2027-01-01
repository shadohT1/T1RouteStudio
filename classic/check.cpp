#include "guide.h"
#include "markers.h"
#include "library.h"
#include <filesystem>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace router;
namespace fs = std::filesystem;

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)

#include "navigation_checks.h"
#include "lifecycle_checks.h"
#include "projection.h"
namespace router { void browserChecks(); }

void projectionChecks() {
    static_assert(sizeof(ImDrawIdx)==4);
    Projection cam;
    cam.vp[2]=800; cam.vp[3]=600;
    cam.m[0]=cam.m[5]=cam.m[10]=cam.m[15]=1;
    cam.proj[0]=cam.proj[5]=1;
    cam.proj[10]=cam.proj[11]=-1; cam.proj[14]=-2;
    cam.prepare(600);
    ImVec2 p,q;
    CHECK(cam.line({0,0,-3,-1},{1,0,1,3},p,q));
    CHECK(std::abs(p.x-600)<.01f && p.y==300 && q.x>530 && q.x<535);
    CHECK(cam.line({-5,0,0,2},{5,0,0,2},p,q));
    CHECK(std::abs(p.x)<.01f && std::abs(q.x-800)<.01f);
    CHECK(!cam.line({0,0,-3,-1},{1,0,-2,0},p,q));
    CHECK(!cam.line({3,0,0,2},{4,1,0,2},p,q));
    CHECK(cam.screen({0,0,-2.35f},p) && p.x==400 && p.y==300);
    std::vector<ImVec2> stroke{{0,0},{1,0},{0,0}};
    simplifyStroke(stroke);
    CHECK(stroke.size()==3);

    // Exercise the actual ImGui draw lists offline without an OpenGL context.
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=io.LogFilename=nullptr;
    io.DisplaySize={800,600};
    CHECK(io.Fonts->Build());
    for (int n:{10000,20000,100000}) {
        Guide g;
        g.grab=Time(n/2);g.duration=n-1;
        for (int i=0;i<n;++i) g.poses.push_back({Time(i),{float(i%300)/200.f,float(i%2),-2.35f},0});
        g.indexPath();
        ImGui::NewFrame();
        auto draw=ImGui::GetBackgroundDrawList();
        int lines=0,visible=0,parts=0;
        projectRoute(g,0,cam,stroke,lines,visible,[&](const auto& pts,bool carry) {
            CHECK(carry==(parts++>0));
            draw->AddPolyline(pts.data(),int(pts.size()),0xffffffff,0,3.8f);
            draw->AddPolyline(pts.data(),int(pts.size()),0xffffffff,0,2.2f);
        });
        CHECK(parts==2 && lines==n-1 && visible==lines);
        ImGui::Render();
        CHECK(draw->VtxBuffer.Size>65536);
        auto high=*std::max_element(draw->IdxBuffer.begin(),draw->IdxBuffer.end());
        CHECK(high+1==unsigned(draw->VtxBuffer.Size));
    }
    ImGui::DestroyContext();
}

int main(int argc, char** argv) try {
    CHECK(argc >= 2);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    CHECK(!LoadLibraryA(argv[1]) && GetLastError() == ERROR_DLL_INIT_FAILED);
    if (argc==3 && std::string(argv[2])=="--browser") {
        browserChecks();
        std::cout<<"Browser input, selection, filtering, spawn overrides and list clipping passed\n";
        return 0;
    }
    if (argc==3 && std::string(argv[2])=="--regressions") {
        navigationChecks();
        lifecycleChecks();
        projectionChecks();
        std::cout<<"Navigation, library, lifecycle, move batches, clipping and 32-bit draws passed\n";
        return 0;
    }
    Guide guide;
    guide.poses = {{0,{0,0,0},0}, {100,{10,0,0},0}, {200,{500,0,0},1}};
    guide.changes = {{25,1},{33,3},{33,1},{48,0}};
    CHECK(guide.position(50).x == 5 && guide.position(199).x == 10 && guide.position(200).x == 500);
    guide.grab = 50;
    int segments = 0;
    guide.segments(20,[&](Point a, Point b, bool carrying) {
        CHECK(carrying ? a.x == 5 && b.x == 10 : a.x == 2 && b.x == 5);
        ++segments;
    });
    CHECK(segments == 2);
    guide.duration=200;
    guide.indexPath();
    CHECK(guide.distanceAt(200)==10 && guide.timeAt(3)==30);
    int clipped=0;
    guide.segments(55,[&](Point a,Point b,bool carry){
        CHECK(carry && a.x==5.5f && b.x==8); ++clipped;
    },80);
    CHECK(clipped==1);
    CHECK(missionKey("missions/DangerousCrossing.mis")==missionKey("DX"));
    CHECK(missionKey("DangerousCrossingLT")==missionKey("Dangerous Crossing"));
    CHECK(missionKey("DX")!=missionKey("StonehengeLT") && missionKey("DX2")!=missionKey("DX"));
    if (argc==3 && std::string(argv[2])=="--library") {
        auto scratch=fs::absolute("build/library-check-"+std::to_string(GetCurrentProcessId()));
        CHECK(fs::create_directory(scratch));
        CHECK(SetEnvironmentVariableW(L"T1ROUTER_MYROUTES",scratch.c_str()));
        Capture c{1,1,0,"DangerousCrossing",0,{}};
        for (unsigned i=0;i<40;++i) {
            MoveKey m{i*32,{},Point{float(i),0,0},0,15};
            if (i==10) m.raw[16]=1;
            c.moves.push_back(m);
        }
        auto saved=c.save();
        CHECK(!saved.empty() && saved.parent_path().parent_path()==scratch);
        std::vector<Route> rows;
        scanLibrary(rows);
        CHECK(rows.size()==1 && readRoute(rows.front(),guide));
        CHECK(guide.poses.size()==40 && guide.buttons(290,335)==1);
        Guide picked;
        auto key=missionKey("DX");
        CHECK(spawnOrder(rows,key,1,{0,0,0}).empty());
        CHECK(spawnOrder(rows,missionKey("Stonehenge"),0,{0,0,0}).empty());
        CHECK(spawnOrder(rows,key,0,{8.7f,0,0}).empty());
        CHECK(spawnOrder(rows,key,0,{0,0,5}).empty());
        CHECK(spawnRoute(rows,spawnOrder(rows,key,0,{0,0,2.5f}),picked)==&rows.front());
        rows.front().spawnStart=false;
        CHECK(spawnOrder(rows,key,0,{0,0,0}).empty());
        Progress nav;
        nav.update(guide,{13.25f,0,0});
        CHECK(nav.ms==424 && nav.started && !nav.done);
        for (int i=0;i<120;++i) nav.update(guide,{13.25f,0,0});
        nav.update(guide,{2,0,0});
        CHECK(nav.ms==424);
        nav.update(guide,{32,0,0});
        CHECK(nav.ms==1024 && !nav.done);
        nav.update(guide,{39,0,0});
        nav.update(guide,{39,0,0});
        CHECK(nav.done);
        CHECK(!renameRoute(rows.front(),"../bad") && renameRoute(rows.front(),"Saved route"));
        auto renamed=rows.front().file;
        CHECK(fs::exists(renamed) && !fs::exists(saved));
        CHECK(trashRoute(rows.front()));
        scanLibrary(rows);
        CHECK(rows.empty());
        auto trashed=scratch/"Trash"/"DangerousCrossing"/renamed.filename();
        CHECK(fs::exists(trashed) && fs::remove(trashed));
        fs::remove(trashed.parent_path());fs::remove(scratch/"Trash");
        fs::remove(saved.parent_path());
        auto root=fs::current_path();
        auto sampleFile=fs::absolute("routes/Recordings/T1Router/route0010.guide");
        fs::current_path(scratch);
        fs::path folder="recordings/T1Router";
        fs::create_directories(folder);
        auto bundle=folder/"route0010.guide", other=folder/"route0010.rec";
        fs::copy_file(sampleFile,bundle);
        std::vector<Route> playlist={{10,"DangerousCrossingLT",1,"","",0,"guide"}};
        scanLibrary(rows,&playlist);
        CHECK(rows.size()==1 && readRoute(rows.front(),guide));
        std::ofstream(other)<<"unrelated";
        CHECK(trashRoute(rows.front()) && fs::exists(other) && !fs::exists(bundle));
        scanLibrary(rows,&playlist);
        CHECK(rows.empty());
        fs::rename(folder/"Trash"/bundle.filename(),bundle);
        fs::remove(other);
        scanLibrary(rows,&playlist);
        CHECK(rows.size()==1 && trashRoute(rows.front()));
        fs::remove(folder/"Trash"/bundle.filename());fs::remove(folder/"Trash");
        fs::remove(folder);fs::remove(folder.parent_path());
        fs::current_path(root);
        fs::remove(scratch);
        std::ifstream dx(sampleFile,std::ios::binary);
        if (dx) {
            CHECK(guide.load(dx));
            Progress route;
            for (const auto& sample:guide.poses) {
                route.update(guide,sample.point);
                if (sample.ms==12031) {
                    CHECK(route.ms==sample.ms);
                    auto start=guide.timeAt(guide.distanceAt(route.ms)+20.f);
                    CHECK(start==12439);
                    Point end{};
                    int count=0;
                    guide.segments(start,[&](Point a,Point b,bool) {
                        if (!count++) CHECK((a-guide.position(start)).length()<.01f);
                        end=b;
                    });
                    CHECK(count && (end-guide.poses.back().point).length()<.001f);
                    std::cout<<"DX progress "<<route.ms<<" ms, ball "<<start<<" ms through finish, segments "<<count<<"\n";
                }
            }
            CHECK(route.done);
        }
        std::cout<<"Recording, continuous progress, stationary, reverse, finish, rename and Trash passed\n";
        return 0;
    }
    if (argc==3 && std::string(argv[2])=="--personal") {
        std::vector<Route> list;
        scanLibrary(list);
        size_t dx=0;
        for (const auto& r : list) {
            Guide personal;
            CHECK(readRoute(r,personal));
            CHECK(personal.duration==r.duration && personal.duration>0);
            if (missionKey(r.map)==missionKey("DX")) ++dx;
            std::cout << r.credit << " " << personal.poses.size() << " moves, " << personal.boosts.size() << " boosts\n";
        }
        std::cout << "Read " << list.size() << " personal routes, " << dx << " DX\n";
        return 0;
    }
    CHECK(guide.buttons(0,24)==0 && guide.buttons(0,80)==3 && guide.buttons(80,160)==0);
    std::istringstream truncated("T1G1");
    CHECK(!guide.load(truncated));
    fs::create_directories("recordings");
    std::string path = "recordings/test" + std::to_string(GetCurrentProcessId()) + ".rec";
    Recording r{1,100,200,path};
    {
        Markers m;
        CHECK(std::string(m.begin({})).find("Enable") == 0);
        CHECK(std::string(m.begin({1,100,200,"recordings/../other.rec"})).find("Enable") == 0);
        m.begin(r);
        m.cancel();
        CHECK(std::string(m.finish(r)).find("No route") == 0);
        m.begin(r);
        CHECK(std::string(m.finish({1,101,300,path})).find("Recording changed") == 0);
        m.begin(r);
        m.begin({1,100,220,path});
        m.finish({1,100,300,path});
        m.begin({1,100,400,path});
        m.finish({1,100,600,path});
    }
    {
        Markers m;
        m.begin(r);
        CHECK(std::string(m.finish({1,100,300,path})).find("Cannot create") == 0);
    }
    std::ifstream in(path+".t1marks");
    std::ostringstream text;
    text << in.rdbuf();
    CHECK(text.str()=="200\t300\n400\t600\n");
    in.close();
    fs::remove(path+".t1marks");
    if (argc == 3 || argc == 4) {
        int count=0,timed=0,adjusted=0;
        for (const auto& f : fs::directory_iterator(argv[2])) {
            if (f.path().extension() != ".guide") continue;
            std::ifstream data(f.path(),std::ios::binary);
            CHECK(guide.load(data));
            if (guide.setupMs!=UINT32_MAX) {
                CHECK(guide.grab!=UINT32_MAX && guide.setupMs>0 && guide.setupMs<=guide.grab);
                CHECK(guide.setupRemaining(0)==guide.setupMs && guide.setupRemaining(guide.grab)==0);
                ++timed;
                if (guide.setupMs<guide.grab) ++adjusted;
            }
            Progress progress;
            for (auto& p : guide.poses) {
                CHECK((guide.position(p.ms)-p.point).length() < 0.001f);
                auto before=progress.ms;
                progress.update(guide,p.point);
                CHECK(progress.ms>=before);
            }
            if (!progress.done) std::cerr<<"Stopped on "<<f.path()<<" at "<<progress.ms<<" of "<<guide.duration<<"\n";
            CHECK(progress.done);
            ++count;
        }
        std::cout << "Followed " << count << " guides to completion, " << timed
                  << " with setup times, " << adjusted << " with initial waits excluded\n";
        CHECK(count > 0);
        if (argc==4) {
            CHECK(count==std::stoi(argv[3]));
            for (int id=1;id<=count;++id) {
                char name[32];
                sprintf_s(name,"route%04d.guide",id);
                CHECK(fs::is_regular_file(fs::path(argv[2])/name));
            }
        }
    }
    std::cout << "Marker, guide and incompatible host tests passed\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
