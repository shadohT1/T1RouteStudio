#pragma once
#include "guide.h"
#include <imgui.h>

namespace router {
// Clip in homogeneous coordinates. Deliberately omit the far plane so the
// entire untravelled path can still be seen through fog and terrain.
struct Projection {
    struct Clip { float x,y,z,w; };
    float m[16]{}, proj[16]{}, vpMatrix[16]{};
    int vp[4]{};
    float height{};
    bool ready{};

    void prepare(float displayHeight) {
        height=displayHeight;
        for (int j=0;j<16;j+=4)
            for (int i=0;i<4;++i)
                vpMatrix[j+i]=proj[i]*m[j]+proj[i+4]*m[j+1]+proj[i+8]*m[j+2]+proj[i+12]*m[j+3];
    }
    Clip project(Point p) const {
        p.z+=.35f;
        auto axis=[&](int i) {
            return vpMatrix[i]*p.x+vpMatrix[4+i]*p.y+vpMatrix[8+i]*p.z+vpMatrix[12+i];
        };
        return {axis(0),axis(1),axis(2),axis(3)};
    }
    bool pixel(Clip a,ImVec2& out) const {
        if (a.w<=0 || !std::isfinite(a.w)) return false;
        out={vp[0]+(.5f+.5f*a.x/a.w)*vp[2],height-vp[1]-(.5f+.5f*a.y/a.w)*vp[3]};
        return std::isfinite(out.x) && std::isfinite(out.y);
    }
    bool screen(Point p,ImVec2& out) const {
        Clip a=project(p);
        return a.z>=-a.w && a.w>=.12f && pixel(a,out);
    }
    bool line(Clip a,Clip b,ImVec2& p,ImVec2& q) const {
        float start=0,end=1;
        auto plane=[&](float f,float g) {
            if (f>=0 && g>=0) return true;
            if (f<0 && g<0) return false;
            if (f<0) start=std::max(start,f/(f-g));
            else end=std::min(end,f/(f-g));
            return start<=end;
        };
        if (!plane(a.w-.12f,b.w-.12f) || !plane(a.z+a.w,b.z+b.w) ||
            !plane(a.w+a.x,b.w+b.x) || !plane(a.w-a.x,b.w-b.x) ||
            !plane(a.w+a.y,b.w+b.y) || !plane(a.w-a.y,b.w-b.y)) return false;
        auto at=[&](float t) {
            if (t==0) return a;
            if (t==1) return b;
            return Clip{a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,a.w+(b.w-a.w)*t};
        };
        return pixel(at(start),p) && pixel(at(end),q);
    }
};

// Drop at most one intermediate sample between retained samples. Never
// smooth across a reversal, a break, a color change or a stroke endpoint.
inline void simplifyStroke(std::vector<ImVec2>& s) {
    if (s.size()<3) return;
    size_t write=1;
    for (size_t i=1;i+1<s.size();++i) {
        ImVec2 a=s[write-1],b=s[i],c=s[i+1];
        float x=c.x-a.x,y=c.y-a.y,dx=b.x-a.x,dy=b.y-a.y;
        float len=x*x+y*y, dot=x*dx+y*dy,cross=x*dy-y*dx;
        if (dot>0 && dot<len && cross*cross<.04f*len) {
            s[write++]=c;
            if (++i==s.size()-1) { s.resize(write); return; }
        } else s[write++]=b;
    }
    s[write++]=s.back();
    s.resize(write);
}

template<class Draw>
void projectRoute(const Guide& g,Time t,const Projection& camera,std::vector<ImVec2>& stroke,
                  int& lines,int& inView,Draw draw) {
    Projection::Clip last{};
    Point previous{};
    bool haveLast=false,carry=false;
    stroke.clear();
    auto flush=[&] {
        if (stroke.size()>1) {
            simplifyStroke(stroke);
            draw(stroke,carry);
        }
        stroke.clear();
    };
    g.segments(t,[&](Point a,Point b,bool carrying) {
        ++lines;
        bool connected=haveLast && previous.x==a.x && previous.y==a.y && previous.z==a.z;
        auto begin=connected?last:camera.project(a);
        previous=b; last=camera.project(b); haveLast=true;
        ImVec2 p,q;
        if (!camera.line(begin,last,p,q)) {flush();return;}
        if (!stroke.empty() && (!connected || carry!=carrying ||
            stroke.back().x!=p.x || stroke.back().y!=p.y)) flush();
        if (p.x==q.x && p.y==q.y) return;
        carry=carrying;
        ++inView;
        if (stroke.empty()) stroke.push_back(p);
        stroke.push_back(q);
    });
    flush();
}
}
