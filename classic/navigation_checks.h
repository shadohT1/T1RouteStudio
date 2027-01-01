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
        if (fs::exists(root/"route0090.guide")) {
            // The stock DX and LT mission markers include two distinct BE
            // starts only 8.7 m apart. The faster neighbor must stay separate.
            auto base=fs::current_path();
            fs::current_path(root.parent_path().parent_path());
            std::vector<Route> be;
            for (unsigned id:{13u,14u,24u,29u,33u,87u,88u,89u,90u,23u})
                be.push_back({id,"DangerousCrossingLT",0,"","",0,"1.1"});
            be[1].manualReason="Re-grab";
            be[3].manualReason=be[4].manualReason="Loose flag";
            be.back().manualReason="Practice clip";
            auto at=[&](Point p) {return spawnOrder(be,missionKey("DX"),0,p);};
            Guide selected;
            auto wally=at({359.078f,96.5661f,137.474f});
            CHECK(wally.size()==1 && be[wally[0]].id==13);
            CHECK(spawnRoute(be,wally,selected)==&be[0] && selected.grab==41600 && selected.duration==57276);
            CHECK(be[0].setupMs==25794);
            CHECK(selected.setupRemaining(0)==25794 && selected.setupRemaining(15806)==25794);
            CHECK(selected.setupRemaining(16806)==24794 && selected.setupRemaining(41600)==0);
            CHECK(readRoute(be[1],selected) && selected.grab==58299 && selected.setupMs==UINT32_MAX);
            CHECK(at({384.6f,169.74f,139.51f}).empty());
            CHECK(readRoute(be.back(),selected) && selected.grab==109667 && selected.setupMs==UINT32_MAX);
            auto single=at({349.875f,70.0815f,104.885f});
            CHECK(single.size()==1 && be[single[0]].id==90 && !spawnRoute(be,single,selected,90));
            CHECK(at({350.53f,65.5246f,104.837f}).empty());
            auto pair=at({357.291f,65.5292f,104.527f});
            CHECK(pair.size()==2 && be[pair[0]].id==89 && be[pair[1]].id==24);
            auto stand=at({424.733f,131.453f,147.416f});
            CHECK(stand.size()==1 && be[stand[0]].id==88);
            // Stonehenge #62 takes longer on the demo clock but moves to
            // the flag faster than #77 after settling and waiting at spawn.
            std::vector<Route> sh={{77,"SH",0,"","",0,"1.1"},{62,"SH",0,"","",0,"1.1"}};
            auto sorted=spawnOrder(sh,missionKey("StonehengeLT"),0,{239.51f,293.54f,131.424f});
            CHECK(sorted.size()==2 && sh[1].grabMs>sh[0].grabMs);
            CHECK(sh[1].setupMs==23921 && sh[0].setupMs==29300);
            CHECK(spawnRoute(sh,sorted,selected)==&sh[1] && selected.setupMs==23921);
            CHECK(spawnRoute(sh,sorted,selected,62)==&sh[0] && selected.setupMs==29300);
            fs::current_path(base);
        }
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
    // Only the initial wait is excluded. The player settles, jumps without
    // horizontal input, stops again, and eventually grabs the flag.
    Guide motion;
    motion.duration=7000; motion.grab=6000;
    motion.poses={{0,{0,0,2},0},{120,{0,0,1.6f},0},{2000,{.04f,0,1.6f},0},
                  {2100,{.04f,0,1.9f},0},{5000,{.04f,0,1.9f},0},{7000,{40,0,2},0}};
    motion.indexPath();
    CHECK(motion.setupMs==4000 && motion.setupRemaining(5000)==1000);
    motion.poses[3].discontinuity=1;
    motion.indexPath();
    CHECK(motion.setupMs==UINT32_MAX);
    motion.grab=1000;
    motion.indexPath();
    CHECK(motion.setupMs==UINT32_MAX);
    motion.grab=UINT32_MAX;
    motion.indexPath();
    CHECK(motion.setupMs==UINT32_MAX && motion.setupRemaining(50)==UINT32_MAX);
    motion.grab=6000;
    motion.poses={{0,{0,0,0},0},{366,{0,0,0},0},{4000,{.17f,-.21f,0},0},{5000,{12,0,0},0}};
    motion.indexPath();
    CHECK(motion.setupMs==2000);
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
    CHECK(spawnRoute(demo,spawnOrder(demo,missionKey("DX"),0,{}),g)==&demo[1]);
    CHECK(demo[0].start && demo[1].start);
    // The second guide has a later grab and a longer total run, but the
    // initial wait makes its movement-to-grab interval the shortest.
    demo=playlist;
    for (auto& row:demo) {
        bool slow=row.id==1;
        row.duration=slow?900:1000;
        uint32_t header[]={0x31473154,row.duration,slow?800u:900u,3,0};
        Pose poses[]={{0,{slow?.1f:.5f,0,0},0},{700,{slow?30.f:.5f,0,0},0},{row.duration,{50,0,0},0}};
        std::ofstream out(demos/(slow?"route0001.guide":"route0002.guide"),std::ios::binary);
        out.write(reinterpret_cast<char*>(header),sizeof header);
        out.write(reinterpret_cast<char*>(poses),sizeof poses);
        CHECK(out.good());
    }
    Guide picked;
    auto pick=[&](unsigned current=0,int dir=1) {
        return spawnRoute(demo,spawnOrder(demo,missionKey("DX"),0,{}),picked,current,dir);
    };
    CHECK(pick()==&demo[1] && picked.grab==900 && picked.setupMs==200);
    CHECK(demo[0].setupMs==800 && demo[1].setupMs==200);
    CHECK(pick(2)==&demo[0] && pick(1)==&demo[1] && pick(2,-1)==&demo[0]);
    demo[1].spawnStart=false;
    CHECK(!pick(1) && pick(2)==&demo[0]);
    demo[1].spawnStart=true;
    // A reviewed early sample allows one additional start. Neither the
    // nearer pass nor a late pass can grant an unmarked route a join.
    auto alternate=demo;
    alternate[0].headerChecked=false;
    alternate[0].start.reset();
    alternate[0].joinMs=700;
    auto atJoin=spawnOrder(alternate,missionKey("DX"),0,{30,0,0});
    CHECK(atJoin.size()==1 && alternate[0].entryMs()==700 && alternate[0].setupMs==800);
    CHECK(spawnRoute(alternate,atJoin,picked)==&alternate[0] && picked.grab==800);
    Progress joined{alternate[0].joinMs};
    joined.update(picked,{30,0,0});
    CHECK(joined.started && joined.ms==700 && picked.setupRemaining(joined.ms)==100);
    CHECK(spawnOrder(alternate,missionKey("DX"),0,{30,0,5}).empty());
    CHECK(spawnOrder(alternate,missionKey("DX"),0,{}).size()==2);
    CHECK(!alternate[0].entryMs() && alternate[0].setupMs==800);
    alternate[1].start=Point{30,0,0};
    auto both=spawnOrder(alternate,missionKey("DX"),0,{30,0,0});
    CHECK(both.size()==2 && both[0]==1 && alternate[0].joining);
    CHECK(spawnOrder(alternate,missionKey("DX"),1,{30,0,0}).empty());
    auto stale=demo;
    stale[0].headerChecked=false;
    stale[0].start.reset();
    stale[0].joinMs=699;
    CHECK(spawnOrder(stale,missionKey("DX"),0,{30,0,0}).empty());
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
