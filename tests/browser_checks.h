#pragma once
#include <stdexcept>

// Exercise the real widgets in router_check. No hooks, OS input or GL device.
namespace router {
bool attachCapture() { return false; }
bool hasPractice() { return false; }
void stopPractice() {}
View currentView() {return {};}
void browserChecks() {
#define REQUIRE(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
    namespace gui=ImGui;
    auto cwd=fs::current_path();
    auto root=cwd/("browser-check-"+std::to_string(GetCurrentProcessId()));
    REQUIRE(fs::create_directory(root));
    REQUIRE(fs::create_directory(root/"plugins"));
    fs::current_path(root);
    REQUIRE(SetEnvironmentVariableW(L"T1ROUTER_MYROUTES",(root/"MyRoutes").c_str()));
    REQUIRE(!ui.automatic && panel("1","DangerousCrossing",1));
    REQUIRE(!ui.automatic);
    Input e{};
    auto send=[&](unsigned char object,float value,unsigned char action=3) {
        e.device=2; e.object=object; e.value=value; e.action=action;
        REQUIRE(input(nullptr,nullptr,&e));
    };
    // A click arriving before the very first paint must stay inside the menu.
    send(2,1,1); send(2,0,2);
    REQUIRE(ui.open && !held[1][0]);
    for (unsigned i=1;i<=5000;++i) {
        Route r{i,"DX",int(i%2),"tester","capture",1000,"1.1"};
        indexRow(r);
        addRow(r);
        ui.rows.push_back(std::move(r));
    }
    REQUIRE(practiceRoute(1,false) && !practiceRoute(2,false) && !practiceRoute(0,false));
    REQUIRE(practiceRoute(2,true) && !practiceRoute(5001,true));
    // A shared guide can be used for live practice even without a demo.
    auto originalFormat=ui.playlist.front().format;
    ui.playlist.front().format="guide";
    REQUIRE(practiceRoute(1,false) && !practiceRoute(1,true));
    ui.playlist.front().format=originalFormat;
    ui.rescan=false;
    auto guide=std::make_shared<Guide>();
    guide->duration=57276;guide->grab=41600;
    guide->poses={{0,{0,0,0},0},{15806,{0,0,0},0},{41600,{2,3,0},0},{57276,{3,1,0},0}};
    guide->indexPath();
    follow={guide,ui.rows[0],{},true};
    ui.followCurrent=true;
    loadPreview(ui.rows[0]);
    REQUIRE(ui.preview==guide);
    View v{};
    v.connected=true;v.player=1;v.life=2;v.spawnReady=true;
    checkSpawn(v);
    initUI();
    auto& io=gui::GetIO();
    REQUIRE(io.Fonts->Build());
    auto draw=[&](float w=800,float h=600) {
        layout(io,w,h);
        tickInput(io);
        gui::NewFrame();
        browser(v);
        gui::Render();
        auto n=gui::GetDrawData()->TotalVtxCount;
        REQUIRE(n>0 && n<60000);
    };
    draw(); draw();
    REQUIRE(ui.visible==2500 && ui.selected==1 && !ui.dirty && ui.mouse.x==400);
    REQUIRE(std::string(rowState(ui.rows[0],v))=="Following" && rowTiming(ui.rows[0])=="Setup 25.794s");
    REQUIRE(ui.rows[0].setupMs==25794 && ui.rows[0].grabMs==41600 && ui.rows[0].headerChecked);
    auto click=[&](float dx,float dy) {
        send(11,dx);send(12,dy);draw();
        send(2,1,1);draw();send(2,0,2);draw();
    };
    click(-294,-238);
    REQUIRE(ui.automatic);
    notice("Spawn route #1");
    click(104,106);
    REQUIRE(ui.pending==Operation::Follow && ui.pendingId==1);
    perform(v);
    REQUIRE(!ui.open && follow.g==guide && !follow.fromSpawn && ui.pinned==2);
    REQUIRE(panel("","DangerousCrossing",1));
    draw();
    REQUIRE(ui.mouse.x==210 && ui.mouse.y==168);
    click(-104,-106);
    REQUIRE(!ui.automatic && follow.g==guide);
    click(0,0);
    REQUIRE(ui.automatic && ui.pinned==2);
    checkSpawn(v);
    REQUIRE(follow.g==guide);
    strcpy_s(ui.search,"no match");
    ui.dirty=true;
    draw();
    REQUIRE(!ui.visible && !ui.selected && ui.selectedIndex==-1);
    ui.search[0]=0; ui.dirty=true;
    draw(320,240);draw(640,480);draw(3840,2160);
    REQUIRE(ui.visible==2500);
    setMission("DX",0);
    draw();
    REQUIRE(ui.selected==2 && !follow.g && !ui.pinned && !practiceRoute(1,false));
    REQUIRE(std::string(rowState(ui.rows[1],v))=="Preview");
    // A new spawn puts its own short setup first, ahead of a lower ID,
    // a shorter total run, and a faster grab from another spawn.
    for (auto& row:ui.rows) row.spawnStart=false;
    for (auto i:{1,3,5}) ui.rows[i].spawnStart=true;
    ui.rows[1].start=Point{8.7f,0,0}; ui.rows[1].setupMs=100;
    ui.rows[3].start=Point{}; ui.rows[3].setupMs=800;
    ui.rows[5].start=Point{.2f,0,0}; ui.rows[5].setupMs=200; ui.rows[5].duration=5000;
    ui.selected=0;
    rankSpawn(v);
    draw();
    REQUIRE(ui.visible==2500 && ui.selected==6 && ui.filtered[1]==3 && ui.filtered[2]==1);
    REQUIRE(rowTiming(ui.rows[5])=="Setup 0.200s" && std::string(rowState(ui.rows[3],v))=="This spawn");
    Route join=ui.rows[5];
    join.joining=true; join.grabMs=19383; join.joinMs=2387; join.setupMs=19084;
    REQUIRE(rowTiming(join)=="Join / Setup 19.084s");
    join.joining=false; join.manualReason="Practice clip";
    REQUIRE(rowTiming(join)=="Practice clip");
    ++v.life;
    v.spawnPosition={8.7f,0,0};
    rankSpawn(v);
    draw();
    REQUIRE(ui.spawnRows.size()==1 && ui.filtered[0]==1 && !ui.rows[5].atCurrentSpawn);
    v.spawnPosition={};
    setMission("Stonehenge",0);
    rankSpawn(v);
    draw();
    REQUIRE(!ui.visible && !practiceRoute(2,false));
    e={};e.device=3;e.code=1;e.action=1;
    REQUIRE(input(nullptr,nullptr,&e) && !ui.open);
    e.action=2;
    REQUIRE(input(nullptr,nullptr,&e) && !held[0][1]);
    // Same camera for follow and timed practice. Both the grab and the
    // first boost are between the player and the ball and must disappear.
    camera={};
    camera.vp[2]=800; camera.vp[3]=600;
    camera.m[0]=camera.m[5]=camera.m[10]=camera.m[15]=1;
    camera.proj[0]=camera.proj[5]=1;
    camera.proj[10]=camera.proj[11]=-1; camera.proj[14]=-2;
    camera.prepare(600);
    camera.ready=true;
    auto path=std::make_shared<Guide>();
    path->duration=800; path->grab=200; path->boosts={200,600};
    for (Time i=0;i<=8;++i) path->poses.push_back({100*i,{10.f*i,0,-100.35f},0});
    path->indexPath();
    style.details=true;
    auto paint=[&] {
        ui.lines=ui.inView=ui.dots=0;
        layout(io,800,600);
        gui::NewFrame();
        hud(v);
        gui::Render();
    };
    follow={path,ui.rows[0],{}};
    follow.progress.started=true;
    follow.progress.ms=100;
    paint();
    REQUIRE(ui.trim==300 && std::abs(ui.targetX-520)<=1 && ui.lines==5 && ui.inView==5 && ui.dots==4);
    // Compare the old player cutoff with the actual HUD cutoff. The tail
    // occupied 80 pixels in this view. Both strokes must end at x=720.
    auto strokeStart=[&](Time from) {
        int lines=0,visible=0;
        std::vector<ImVec2> stroke;
        float first=-1,last=-1;
        projectRoute(*path,from,camera,stroke,lines,visible,[&](const auto& points,bool) {
            if (first<0) first=points.front().x;
            last=points.back().x;
        });
        REQUIRE(std::abs(last-720)<.01f);
        return first;
    };
    REQUIRE(std::abs(strokeStart(follow.progress.ms)-440)<.01f);
    REQUIRE(std::abs(strokeStart(ui.trim)-520)<.01f);
    follow.progress.ms=700;
    paint();
    REQUIRE(ui.trim==800 && ui.lines==0 && ui.dots==1);
    unload();
    v.guide=path.get(); v.active=1; v.elapsed=100;
    paint();
    REQUIRE(ui.trim==600 && ui.lines==2 && ui.dots==2);
    v.guide=nullptr; v.active=v.elapsed=0;
    style.details=false;
    resetRows();
    REQUIRE(!needsRows() && !practiceRoute(1,false));
    setMission("DX",1);
    Capture run{1,1,1,"DX",0,{}};
    run.moves={{0,{},Point{},0,1,0},{32,{},Point{5,0,0},0,1,32}};
    auto file=run.save();
    REQUIRE(!file.empty());
    ++v.life;
    checkSpawn(v);
    REQUIRE(follow.g && follow.fromSpawn && follow.route.file==file);
    auto only=follow.g;
    cycleRoute(v,1);
    REQUIRE(follow.g==only);
    unload();
    ui.automatic=false;
    v.position={200,0,0};
    cycleRoute(v,-1);
    REQUIRE(follow.g && !follow.fromSpawn && follow.route.file==file && ui.pinned==v.life);
    REQUIRE(fs::remove(file) && fs::remove(file.parent_path()) && fs::remove(root/"MyRoutes"));
    gui::DestroyContext(ui.context);
    ui.context=nullptr;
    fs::current_path(cwd);
    REQUIRE(fs::remove(root/"plugins"/"T1Router.ini"));
    REQUIRE(fs::remove(root/"plugins") && fs::remove(root));
#undef REQUIRE
}
}
