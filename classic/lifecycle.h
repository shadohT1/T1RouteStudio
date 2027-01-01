#pragma once
#include "library.h"

namespace router {
// Death is a separate event from losing the control object. A missing camera
// frame (or driving a vehicle) must not re-arm auto-load for the same player.
struct PlayerLife {
    uint32_t id{1};
    uintptr_t player{}, deadPlayer{};
    Point origin{}, last{};
    Time since{};
    float damage{};
    bool ready{}, absent{};
    uintptr_t candidate{};
    Time candidateSince{};
    Point candidateOrigin{};

    void reset() {
        uint32_t next=id+1;
        *this={};
        id=next ? next : 1;
    }
    void died() {
        if (deadPlayer) return;
        auto previous=*this;
        reset();
        if (!previous.absent) deadPlayer=previous.player;
        last=previous.last;
        damage=previous.damage;
    }
    bool observe(uintptr_t controlled,Point pos,float healthLoss,Time now) {
        if (!controlled) {
            absent=true;
            candidate=0;
            return false;
        }
        if (controlled==deadPlayer && !absent) {
            // A death RPC can precede loss of control. With address reuse,
            // accept a reset damage level or a healthy respawn far from the
            // last frame, never the still-controlled corpse itself.
            auto delta=pos-last;
            bool fresh=healthLoss<=0 && (damage>0 || delta.dot(delta)>100.f);
            damage=healthLoss;
            last=pos;
            if (!fresh) return false;
        }
        deadPlayer=0;
        if (player && player!=controlled) {
            // Without a death event, don't consume a life on a one-frame
            // switch to another camera that also has a player vtable.
            auto delta=pos-candidateOrigin;
            if (candidate!=controlled || delta.dot(delta)>100.f) {
                candidate=controlled;
                candidateOrigin=pos;
                candidateSince=now;
                return false;
            }
            if (now-candidateSince<64) return false;
            auto first=candidateOrigin;
            reset();
            player=controlled;
            origin=first;
            ready=true;
        }
        candidate=0;
        if (!player || (!ready && absent)) {
            player=controlled;
            since=now;
            origin=pos;
        }
        if (!ready) {
            auto delta=pos-last;
            if (now!=since && delta.dot(delta)>100.f) {
                // The first network sample may still contain a placeholder.
                origin=pos;
                since=now;
            }
            ready=now-since>=64;
        }
        last=pos;
        damage=healthLoss;
        absent=false;
        return true;
    }
    bool atStart(Point pos,Point velocity) const {
        auto d=pos-origin;
        return player && !absent && d.dot(d)<=100.f &&
               velocity.x*velocity.x+velocity.y*velocity.y<=4.f;
    }
};

using RawMove=std::array<unsigned char,32>;
constexpr unsigned maxRunMoves=200000;
constexpr Time maxRunMs=7200000;
inline Time firstMove(Time from) {return ((from-1)&~31u)+33u;}

// The engine appends zero or more moves per call, then exposes a single
// navigation snapshot. Keep the move clock and tag that observation once
// at the last move in this batch. Never invent per-move position samples.
inline const char* appendMoves(Capture& c,Time from,const RawMove* moves,unsigned count,
                               Point pos,float damage,int ammo) {
    if (!count) return nullptr;
    if (!moves || count>30) return "Invalid move queue";
    if (!std::isfinite(pos.dot(pos)) || !std::isfinite(damage)) return "Invalid player sample";
    Time stamp=firstMove(from);
    Time ms=c.moves.empty()?0:stamp-c.start;
    if (c.moves.size()+count>maxRunMoves || ms>maxRunMs-32*(count-1)) return "Recording limit";
    if (!c.moves.empty() && ms!=c.moves.back().ms+32) return "Move clock gap";
    if (c.moves.size()+count>c.moves.capacity()) {
        auto capacity=std::max<size_t>(1024,c.moves.size()*2);
        c.moves.reserve(std::min<size_t>(maxRunMoves,capacity));
    }
    if (c.moves.empty()) c.start=stamp;
    Time observed=ms+32*(count-1);
    for (unsigned i=0;i<count;++i,ms+=32)
        c.moves.push_back({ms,moves[i],pos,damage,ammo,observed});
    return c.moves.size()==maxRunMoves ? "Recording limit" : nullptr;
}
}
