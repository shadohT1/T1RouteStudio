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
    ui.rescan=false;
    auto guide=std::make_shared<Guide>();
    guide->duration=1000;guide->grab=500;
    guide->poses={{0,{0,0,0},0},{500,{2,3,0},0},{1000,{3,1,0},0}};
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
    setMission("Stonehenge",0);
    draw();
    REQUIRE(!ui.visible && !practiceRoute(2,false));
    e={};e.device=3;e.code=1;e.action=1;
    REQUIRE(input(nullptr,nullptr,&e) && !ui.open);
    e.action=2;
    REQUIRE(input(nullptr,nullptr,&e) && !held[0][1]);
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
    REQUIRE(fs::remove(file) && fs::remove(file.parent_path()) && fs::remove(root/"MyRoutes"));
    gui::DestroyContext(ui.context);
    ui.context=nullptr;
    fs::current_path(cwd);
    REQUIRE(fs::remove(root/"plugins"/"T1Router.ini"));
    REQUIRE(fs::remove(root/"plugins") && fs::remove(root));
#undef REQUIRE
}
}
