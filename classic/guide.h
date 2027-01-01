#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <vector>

namespace router {
using Time = uint32_t;
struct Point {
    float x, y, z;
    Point operator-(Point b) const { return {x-b.x, y-b.y, z-b.z}; }
    float dot(Point b) const { return x*b.x + y*b.y + z*b.z; }
    float length() const { return std::sqrt(dot(*this)); }
};
struct Pose { Time ms; Point point; uint32_t discontinuity; };
struct Change { Time ms; uint32_t buttons; };
static_assert(sizeof(Pose)==20 && sizeof(Change)==8);

// Use the same departure estimate for the prefix read and full playback.
// The last sample before clear motion normally starts the moving segment.
// Small position corrections and settling onto the ground occur even in
// recordings with a long wait. Later stops remain part of the setup.
template<class Next>
Time measureSetup(Time grab,const Pose& first,Next next) {
    if (grab==UINT32_MAX || grab<=first.ms) return UINT32_MAX;
    constexpr float drift=.15f;
    Time previous=first.ms;
    float low=first.point.z;
    Pose p{};
    while (next(p)) {
        if (p.discontinuity || p.ms<previous || !std::isfinite(p.point.dot(p.point))) break;
        Point delta=p.point-first.point;
        if (delta.x*delta.x+delta.y*delta.y>drift*drift ||
            p.point.z-low>drift || delta.z < -1.f) {
            if (p.ms==previous) break;
            // Idle demos can omit unchanged positions for seconds, then
            // resume only centimetres away. Do not charge that silent gap.
            if (p.ms-previous>500 && delta.dot(delta)<.5f*.5f)
                return p.ms<grab ? grab-p.ms : UINT32_MAX;
            return grab-previous;
        }
        if (p.ms>=grab) break;
        low=std::min(low,p.point.z);
        previous=p.ms;
    }
    return UINT32_MAX; // No observed approach. Never rank this as zero seconds.
}

struct Guide {
    Time duration{}, grab{};
    Time setupMs{UINT32_MAX};
    std::vector<Pose> poses;
    std::vector<Change> changes;
    std::vector<Time> boosts;
    std::vector<float> meters;
    std::vector<Time> markers40;
    size_t lastPlayable{};

    // Preserve the recording timeline. A restore on the very last key has
    // no playable section after it (DX #31, SH #46 and Hildebrand #51).
    size_t finishIndex() const { return lastPlayable; }
    Time finishTime() const {
        return !poses.empty() && poses.back().discontinuity ? poses[finishIndex()].ms : duration;
    }
    Time setupRemaining(Time t) const {
        return setupMs==UINT32_MAX?UINT32_MAX:t>=grab?0:std::min(setupMs,grab-t);
    }

    // Anchor distances to the recording, independent of the current camera.
    void indexPath() {
        size_t cursor=1;
        setupMs=poses.empty()?UINT32_MAX:measureSetup(grab,poses.front(),[&](Pose& p) {
            if (cursor==poses.size()) return false;
            p=poses[cursor++];
            return true;
        });
        meters.assign(poses.size(),0);
        lastPlayable=0;
        for (size_t i=1;i<poses.size();++i) {
            const auto &a=poses[i-1], &b=poses[i];
            meters[i]=meters[i-1]+(b.discontinuity || b.ms==a.ms ? 0.f : (b.point-a.point).length());
            if (!b.discontinuity) lastPlayable=i;
        }
        markers40.clear();
        for (size_t i=1;!meters.empty() && i<=1000000 && i*40.f<meters.back();++i)
            markers40.push_back(timeAt(i*40.f));
    }
    float distanceAt(Time t) const {
        size_t i=std::upper_bound(poses.begin(),poses.end(),t,
            [](Time ms,const Pose& p){return ms<p.ms;})-poses.begin();
        if (!i) return 0;
        if (i==poses.size()) return meters.back();
        return meters[i-1]+(meters[i]-meters[i-1])*float(t-poses[i-1].ms)/(poses[i].ms-poses[i-1].ms);
    }
    Time timeAt(float d) const {
        if (d<=0) return 0;
        if (d>=meters.back()) return finishTime();
        auto i=std::lower_bound(meters.begin(),meters.end(),d)-meters.begin();
        float f=(d-meters[i-1])/(meters[i]-meters[i-1]);
        return poses[i-1].ms+Time(std::round(f*(poses[i].ms-poses[i-1].ms)));
    }

    static bool readHeader(std::istream& in,uint32_t (&header)[5]) {
        if (!in.read(reinterpret_cast<char*>(header), sizeof header) ||
            header[0] != 0x31473154 || !header[1] ||
            (header[2] != UINT32_MAX && header[2] > header[1]) ||
            header[3] < 2 || header[3] > 1000000 || header[4] > 1000000) return false;
        // Reject short files before allocating from their declared counts.
        auto pos=in.tellg();
        in.seekg(0,std::ios::end);
        if (!in || in.tellg()-pos!=std::streamoff(header[3]*sizeof(Pose)+header[4]*sizeof(Change))) return false;
        return bool(in.seekg(pos));
    }
    bool load(std::istream& in) {
        uint32_t header[5];
        if (!readHeader(in,header)) return false;
        Guide g;
        g.duration = header[1];
        g.grab = header[2];
        g.poses.resize(header[3]);
        g.changes.resize(header[4]);
        if (!in.read(reinterpret_cast<char*>(g.poses.data()), header[3]*sizeof(Pose)) ||
            (header[4] && !in.read(reinterpret_cast<char*>(g.changes.data()), header[4]*sizeof(Change))) ||
            in.peek() != EOF) return false;
        Time last = 0;
        for (const auto& p : g.poses) {
            if (p.ms < last || p.ms > g.duration || p.discontinuity > 1 ||
                !std::isfinite(p.point.length())) return false;
            last = p.ms;
        }
        last = 0;
        for (const auto& c : g.changes) {
            if (c.ms < last || c.ms > g.duration || c.buttons > 15) return false;
            last = c.ms;
        }
        g.indexPath();
        *this = std::move(g);
        return true;
    }

    Point position(Time ms) const {
        auto next = std::upper_bound(poses.begin(), poses.end(), ms,
            [](Time t, const Pose& p){ return t < p.ms; });
        if (next == poses.begin()) return next->point;
        const auto& a = next[-1];
        if (next == poses.end() || next->discontinuity) return a.point;
        float f = float(ms-a.ms)/float(next->ms-a.ms);
        Point diff = next->point - a.point;
        return {a.point.x + f*diff.x, a.point.y + f*diff.y, a.point.z + f*diff.z};
    }

    // Both views skip restores and split at the exact grab, even between packets.
    template<class Draw> void segments(Time from, Draw draw,Time until=UINT32_MAX) const {
        if (until<=from) return;
        auto first=std::upper_bound(poses.begin(),poses.end(),from,
            [](Time t,const Pose& p){return t<p.ms;});
        size_t endIndex=meters.size()==poses.size()?lastPlayable+1:poses.size();
        for (size_t i=std::max<size_t>(1,first-poses.begin()); i<endIndex; ++i) {
            const auto& a = poses[i-1];
            const auto& b = poses[i];
            if (a.ms>=until) break;
            if (b.discontinuity || b.ms <= from || b.ms <= a.ms) continue;
            Time begin = std::max(from,a.ms);
            Time end = std::min(until,b.ms);
            Point p = begin == a.ms ? a.point : position(begin);
            if (begin < grab && grab < end) {
                Point flag = position(grab);
                draw(p,flag,false);
                p = flag;
            }
            draw(p,end==b.ms?b.point:position(end),end>grab);
        }
    }

    // Include brief taps between two HUD refreshes, even a down/up at the same time.
    uint32_t buttons(Time since, Time now) const {
        auto p = std::lower_bound(changes.begin(),changes.end(),since,
            [](const Change& c, Time t){ return c.ms < t; });
        uint32_t mask = p == changes.begin() ? 0 : p[-1].buttons;
        for (; p != changes.end() && p->ms <= now; ++p) mask |= p->buttons;
        return mask;
    }
};
}
