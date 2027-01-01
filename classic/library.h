#pragma once
#include "overlay.h"
#include <array>
#include <cstddef>

namespace router {
namespace fs = std::filesystem;
std::string missionKey(std::string name);
std::string safeName(std::string name);
fs::path libraryRoot();
bool readRoute(const Route& row,Guide& g);
void cacheRouteTiming(Route& row);
bool onSide(const Route& row,const std::string& key,int team);
// Stock and LT can place the same drop point at different heights.
inline bool nearSpawn(Point delta) {
    return delta.x*delta.x+delta.y*delta.y<=9.f && std::abs(delta.z)<=3.f;
}
std::vector<size_t> spawnOrder(std::vector<Route>& rows,const std::string& key,int team,Point position);
const Route* spawnRoute(const std::vector<Route>& rows,const std::vector<size_t>& order,Guide& guide,
                        unsigned current=0,int direction=1);
void scanLibrary(std::vector<Route>& list,const std::vector<Route>* playlist=nullptr,
                 const std::vector<Route>* prior=nullptr);
bool setSpawnEligible(Route& r,bool eligible);
bool setTextTeam(Route& r,int team);
fs::path exportLegacy(const Route& r,const Guide& g);
bool renameRoute(Route& r, const std::string& name);
bool trashRoute(const Route& r,std::string* error=nullptr);
std::string configPath();

// The engine writes exactly these 32 bytes per move to a 1.40 demo. The position
// is an extra navigation key, never fed back into simulation.
struct MoveKey {
    Time ms;
    std::array<unsigned char,32> raw;
    Point position;
    float damage;
    int ammo;
    // T1M2 keeps each raw move and stamps the one navigation observation
    // shared by all the moves gathered in a single collection callback.
    Time observedMs{UINT32_MAX};
};
static_assert(offsetof(MoveKey,observedMs)==56 && sizeof(MoveKey)==60);
struct Capture {
    uintptr_t stream{},player{};
    int team{-1};
    std::string map;
    Time start{};
    std::vector<MoveKey> moves;
    bool spawnStart{true},partial{};
    fs::path save() const;
};

struct Progress {
    Time ms{};
    bool started{},done{};
    std::optional<Point> sampled;
    Point anchor{};
    void update(const Guide& g,Point pos);
};
}
