#pragma once
#include "library.h"

// Called by router_check --regressions from the project root.
inline void navigationChecks() {
    using namespace router;
    auto root=fs::absolute("out/T1Router/recordings/T1Router");
    if (fs::exists(root/"route0010.guide")) {
        auto load=[&](int id) {
            char name[32];
            sprintf_s(name,"route%04d.guide",id);
            std::ifstream in(root/name,std::ios::binary);
            Guide g;
            CHECK(g.load(in));
            return g;
        };
        auto crossing=[&](int id,Time t,Point next) {
            Guide g=load(id);
            Progress nav;
            for (const auto& sample:g.poses) {
                if (sample.ms>t) break;
                nav.update(g,sample.point);
            }
            CHECK(nav.ms==t);
            nav.update(g,next);
            CHECK(g.distanceAt(nav.ms)-g.distanceAt(t)<1);
            auto before=nav.ms;
            for (int i=0;i<120;++i) nav.update(g,next);
            CHECK(nav.ms==before);
        };
        crossing(16,10373,{143.124f,-226.558f,156.27f});
        crossing(37,11389,{598.438f,499.292f,130.66f});
        auto dx=load(10);
        Progress nav;
        auto stop=dx.position(6047);
        nav.update(dx,stop);
        auto first=nav.ms;
        CHECK(first>0);
        nav.update(dx,stop);
        CHECK(nav.ms==first);
        for (int id:{31,46,51}) {
            auto g=load(id);
            CHECK(g.poses.back().discontinuity && g.finishIndex()+2==g.poses.size());
            CHECK(g.finishTime()<g.duration && g.timeAt(g.meters.back()+20)==g.finishTime());
            Progress p;
            for (size_t i=0;i<=g.finishIndex();++i) p.update(g,g.poses[i].point);
            CHECK(p.done);
            Point end{};
            g.segments(0,[&](Point,Point q,bool){end=q;});
            CHECK((end-g.poses[g.finishIndex()].point).length()<.001f);
            CHECK((end-g.poses.back().point).length()>100.f);
        }
    }
    Guide g;
    g.poses={{0,{0,0,0},0},{100,{10,0,0},0},{200,{500,0,0},1},{300,{510,0,0},0}};
    g.grab=UINT32_MAX;
    g.duration=300;
    g.indexPath();
    Progress internal;
    internal.update(g,{0,0,0});
    internal.update(g,{10,0,0});
    CHECK(!internal.done && g.finishTime()==300);
    internal.update(g,{500,0,0});
    CHECK(!internal.done && internal.ms==200);
    internal.update(g,{510,0,0});
    CHECK(internal.done);
    Guide straight;
    for (Time i=0;i<=200;++i) straight.poses.push_back({i*32,{float(i),0,0},0});
    straight.duration=6400;
    straight.indexPath();
    Progress recovery;
    recovery.update(straight,{0,0,0});
    recovery.update(straight,{60,0,0});
    CHECK(recovery.ms==1920);
    recovery.update(straight,{190,0,0});
    CHECK(recovery.ms==1920); // No global nearest search after a warp.

    // Independent fixtures for both the route root and per-route INI settings.
    auto cwd=fs::current_path();
    auto scratch=cwd/"build"/("navigation-check-"+std::to_string(GetCurrentProcessId()));
    CHECK(fs::create_directory(scratch));
    CHECK(fs::create_directory(scratch/"plugins"));
    auto mine=scratch/"MyRoutes";
    CHECK(SetEnvironmentVariableW(L"T1ROUTER_MYROUTES",mine.c_str()));
    CHECK(libraryRoot()==mine);
    fs::current_path(scratch);
    auto demos=fs::path("recordings/T1Router");
    CHECK(fs::create_directories(demos));
    std::vector<Route> playlist={{1,"DX",0,"A","capture",32,"1.1"},{2,"DX",0,"B","dropped",32,"1.1"}};
    for (auto& row:playlist) {
        auto file=demos/(row.id==1?"route0001.guide":"route0002.guide");
        std::ofstream out(file,std::ios::binary);
        uint32_t header[]={0x31473154,32,UINT32_MAX,2,0};
        Pose poses[]={{0,{0,0,0},0},{32,{1,0,0},row.id==1?2u:0u}};
        out.write(reinterpret_cast<char*>(header),sizeof header);
        out.write(reinterpret_cast<char*>(poses),sizeof poses);
        CHECK(out.good());
    }
    // The preferred guide has a valid first pose but corrupt second pose.
    // The cold search reads starts, then retries with the other candidate.
    auto demo=playlist;
    CHECK(spawnRoute(demo,missionKey("DX"),0,{0,0,0},g)==&demo[1]);
    CHECK(demo[0].start && demo[1].start);
    // The slower grab is closer and has the shorter total run. The other
    // guide wins on setup alone, even though it ends in a drop.
    demo=playlist;
    for (auto& row:demo) {
        bool slow=row.id==1;
        row.duration=slow?900:1000;
        uint32_t header[]={0x31473154,row.duration,slow?800u:200u,2,0};
        Pose poses[]={{0,{slow?.1f:8.f,0,0},0},{row.duration,{50,0,0},0}};
        std::ofstream out(demos/(slow?"route0001.guide":"route0002.guide"),std::ios::binary);
        out.write(reinterpret_cast<char*>(header),sizeof header);
        out.write(reinterpret_cast<char*>(poses),sizeof poses);
        CHECK(out.good());
    }
    Guide picked;
    auto pick=[&](unsigned current=0,int dir=1) {
        return spawnRoute(demo,missionKey("DX"),0,{},picked,current,dir);
    };
    CHECK(pick()==&demo[1] && picked.grab==200);
    CHECK(pick(2)==&demo[0] && pick(1)==&demo[1] && pick(2,-1)==&demo[0]);
    demo[1].spawnStart=false;
    CHECK(!pick(1) && pick(2)==&demo[0]);
    demo[1].spawnStart=true;
    Capture c{1,1,0,"DX",0,{}};
    for (Time t=0;t<=96;t+=32) {
        MoveKey m{t,{},Point{t<=64?0.f:2.f,0,0},0,15,t<=64?64u:96u};
        if (t==32) m.raw[16]=1;
        c.moves.push_back(m);
    }
    auto file=c.save();
    CHECK(!file.empty());
    std::vector<Route> rows;
    scanLibrary(rows);
    CHECK(rows.size()==1 && rows[0].start && readRoute(rows[0],g));
    CHECK(g.poses.size()==2 && g.poses[0].ms==64 && g.poses[1].ms==96 && g.buttons(30,50)==1);
    auto id=rows[0].id;
    // An eligible unmarked run remains selectable after both known grabs.
    demo.push_back(rows[0]);
    CHECK(pick()==&demo[1] && pick(1)==&demo[2] && pick(id)==&demo[1]);
    CHECK(pick(2,-1)==&demo[2] && pick(id,-1)==&demo[0]);
    CHECK(fs::remove(demos/"route0001.guide") && fs::remove(demos/"route0002.guide"));
    CHECK(fs::remove(demos) && fs::remove("recordings"));
    CHECK(setSpawnEligible(rows[0],false));
    auto exported=exportLegacy(rows[0],g);
    CHECK(!exported.empty() && exportLegacy(rows[0],g).empty());
    {
        std::ifstream source(exported);
        std::string script((std::istreambuf_iterator<char>(source)),std::istreambuf_iterator<char>());
        CHECK(script.find("$RouteData::DX_BE_Export_Count = 2;")!=std::string::npos);
        CHECK(script.find("$RouteData::DX_BE_Export[1] = \"2.000 ")!=std::string::npos);
    }
    auto v1=mine/"v1.t1route";
    {
        std::ofstream out(v1,std::ios::binary);
        char map[96]="DX";
        uint32_t fields[]={0,4};
        out.write("T1M1",4);
        out.write(map,sizeof map);
        out.write(reinterpret_cast<char*>(fields),sizeof fields);
        for (auto& m:c.moves) out.write(reinterpret_cast<char*>(&m),56);
        CHECK(out.good());
    }
    c.partial=true;
    auto partial=c.save();
    CHECK(!partial.empty());
    auto sub=mine/"A"/"Nested";
    CHECK(fs::create_directories(sub));
    auto known=sub/"route.txt";
    auto unknown=mine/"A"/"unknown BE.txt";
    const char* head="# Route recorded by T1Router\n# MAPNAME:DX\n";
    const char* points="1 2 3 4 5 6\n2 3 4 5 6 7\n";
    std::ofstream(known)<<head<<"# FILENAME_SUGGESTION:DX_DS_Route1.txt\n"<<points;
    std::ofstream(unknown)<<head<<points;
    auto damaged=mine/"damaged.t1route";
    fs::copy_file(file,damaged);
    fs::resize_file(damaged,120);
    std::vector<Route> next;
    scanLibrary(next,nullptr,&rows);
    CHECK(next.size()==6);
    for (auto& row:next) {
        CHECK(row.spawnStart==(row.file==v1) && readRoute(row,g));
        if (row.file==v1) CHECK(g.poses.size()==4 && g.buttons(30,50)==1);
        if (row.file==file) CHECK(row.id==id && !row.partial);
        if (row.file==partial) CHECK(row.partial && !setSpawnEligible(row,true));
        if (row.file==exported) CHECK(row.team==0 && g.poses.back().point.x==2);
        if (row.file==known) {
            CHECK(row.team==1 && !row.assignable && !setTextTeam(row,0) && g.duration==250);
            CHECK(trashRoute(row));
        }
        if (row.file==unknown) {
            CHECK(row.team==-1 && row.assignable && !onSide(row,missionKey("DX"),0));
            CHECK(setTextTeam(row,0) && readRoute(row,g));
            CHECK(setTextTeam(row,1) && readRoute(row,g));
        }
    }
    CHECK(fs::remove(mine/"Trash"/"A"/"Nested"/"route.txt"));
    CHECK(fs::remove(mine/"Trash"/"A"/"Nested") && fs::remove(mine/"Trash"/"A") && fs::remove(mine/"Trash"));
    CHECK(fs::remove(unknown) && fs::remove(sub) && fs::remove(mine/"A"));
    CHECK(fs::remove(file) && fs::remove(partial) && fs::remove(exported) && fs::remove(damaged) && fs::remove(v1));
    CHECK(fs::remove(mine/"DX") && fs::remove(mine));
    CHECK(fs::remove("plugins/T1Router.ini") && fs::remove("plugins"));
    fs::current_path(cwd);
    CHECK(fs::remove(scratch));
}
