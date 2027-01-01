#pragma once
#include "guide.h"
#include <string>
#include <filesystem>
#include <optional>

namespace router {
struct Route {
    unsigned id;
    std::string map;
    int team;
    std::string credit, outcome;
    Time duration;
    std::string format;
    std::filesystem::path file{};
    std::string title{};
    std::string recorder{}, source{};
    bool spawnStart{true};
    std::optional<Point> start{};
    std::string key{}, searchText{};
    bool partial{};
    std::string displayFile{};
    bool assignable{};
    Time grabMs{UINT32_MAX},setupMs{UINT32_MAX}; // Demo clock and movement-to-grab interval.
    bool headerChecked{};
    bool atCurrentSpawn{};
    std::string manualReason{};
    Time joinMs{}; // Optional reviewed entry on the original guide clock.
    std::optional<Point> joinPoint{};
    bool joining{};
    bool guideOnly() const { return file.empty() && format=="guide"; }
    Time entryMs() const { return joining ? joinMs : 0; }
};
struct View {
    const Guide* guide{};
    Time elapsed{};
    bool connected{}, replay{}, recording{}, marking{};
    unsigned active{};
    Point position{}, velocity{};
    uintptr_t player{};
    unsigned moves{};
    Time recordedMs{};
    uint32_t life{};
    bool spawnReady{}, interrupted{}, timed{};
    const char* interruption{};
    const char* cue{};
    Point spawnPosition{};
};
View currentView();
bool installOverlay();
bool attachCapture();
void stopPractice();
bool panel(const char* selection, const char* mission, int team);
void addRow(Route row);
void setMission(const char* name,int team);
bool needsRows();
const Route* practiceRoute(unsigned id,bool replay);
void resetRows();
bool hasPractice();
void refreshLibrary();
void unload();
void pinLife(uint32_t life);
void cycleRoute(const View& v,int direction);
void notice(std::string text);
const char* status();
}
