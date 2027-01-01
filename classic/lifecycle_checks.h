#pragma once
#include "lifecycle.h"
#include "markers.h"

inline void lifecycleChecks() {
    using namespace router;
    PlayerLife life;
    auto id=life.id;
    CHECK(!life.observe(0,{},0,0));
    CHECK(life.observe(1,{10,0,0},0,20) && !life.ready);
    CHECK(life.observe(1,{11,0,0},0,84) && life.ready && life.id==id);
    CHECK(life.atStart({11,0,0},{}) && !life.atStart({11,0,0},{3,0,0}));
    CHECK(!life.atStart({18.7f,0,0},{}) && !life.atStart({10,0,4},{}));
    // Lost camera control and returning from a vehicle are the same life.
    CHECK(!life.observe(0,{},0,90));
    CHECK(life.observe(1,{40,0,0},0,1200) && life.id==id && life.origin.x==10);
    CHECK(!life.observe(2,{70,0,0},0,1205));
    CHECK(life.observe(1,{40,0,0},0,1209) && life.id==id);
    life.died();
    CHECK(life.id!=id && !life.ready);
    id=life.id;
    CHECK(!life.observe(1,{41,0,0},1,1210)); // previous player still visible
    CHECK(life.observe(1,{250,0,0},0,1290) && life.id==id && !life.ready);
    CHECK(life.observe(1,{250,0,0},0,1354) && life.ready);
    life.died();
    CHECK(!life.observe(0,{},0,1400));
    CHECK(life.observe(1,{250,0,0},0,1500) && life.id!=id);
    id=life.id;
    CHECK(!life.observe(2,{0,0,0},0,1600) && life.id==id);
    CHECK(!life.observe(2,{150,0,0},0,1632)); // placeholder
    CHECK(life.observe(2,{150,0,0},0,1696) && life.ready && life.origin.x==150 && life.id!=id);
    id=life.id;
    life.reset(); // connection, map or team change
    CHECK(life.id!=id && !life.ready && !life.player);

    Capture c{1,1,0,"DX",0,{}};
    RawMove batch[3]{};
    batch[0][16]=1;
    batch[1][18]=1;
    batch[2][31]=17;
    CHECK(!appendMoves(c,97,batch,3,{9,0,0},0,12));
    CHECK(c.start==129 && c.moves.size()==3);
    for (unsigned i=0;i<3;++i) {
        CHECK(c.moves[i].raw==batch[i] && c.moves[i].ms==32*i);
        CHECK(c.moves[i].observedMs==64);
    }
    CHECK(!appendMoves(c,193,batch,1,{11,0,0},0,12));
    CHECK(c.moves.back().ms==96 && c.moves.back().observedMs==96);
    CHECK(appendMoves(c,193,batch,1,{},0,0)); // duplicate
    CHECK(appendMoves(c,257,batch,1,{},0,0)); // missing move
    CHECK(appendMoves(c,225,batch,31,{},0,0)); // invalid queue
    CHECK(appendMoves(c,225,nullptr,1,{},0,0));
    CHECK(c.moves.size()==4); // preserve recoverable prefix
    Markers m;
    Recording r{1,100,0,"recordings/session.rec"};
    m.begin(r);
    CHECK(m.active(r) && m.active({1,100,10,"recordings\\session.rec"}));
    m.endSession();
    CHECK(!m.pending());
}
