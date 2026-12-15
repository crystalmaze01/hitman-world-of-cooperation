#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace coop::field {
// A menu opened by this player owns the screen, even for stock pages which
// don't expose the co-op tab. Remote players' menus never affect this choice.
struct HudFrame {
    // Surface::Closed is used both in gameplay and during scene retirement.
    // Compare the entire visit, and invalidate even before a menu acquires pause.
    uint64_t visit=0, menuRequest=0;
    constexpr bool Visible(uint64_t currentVisit,uint64_t currentRequest,bool inMission,
                           bool localMenu,bool gameSurface,bool coopPanel,bool composing) const {
        return visit && visit==currentVisit && menuRequest==currentRequest &&
               inMission && !localMenu && gameSurface && !coopPanel && !composing;
    }
};

struct Point {
    float x{},y{};
    bool Valid() const { return std::isfinite(x) && std::isfinite(y); }
};

struct Trace {
    // All coordinates stay local to the renderer. Never persist or send a trail.
    struct Sample { Point at; float z; double time; };
    static constexpr int limit=40;
    static constexpr double life=6.;
    std::array<Sample,limit> samples{};
    int first=0,count=0;
    uint64_t visit=0;
    const Sample& At(int i) const { return samples[(first+i)%limit]; }
    void Reset() { first=count=0;visit=0; }
    void Update(uint64_t scope,Point p,float z,double now) {
        if (!scope || !p.Valid() || !std::isfinite(z) || !std::isfinite(now)) { Reset();return; }
        if (scope!=visit) Reset();
        visit=scope;
        if (count) {
            const auto& last=At(count-1);
            const auto dt=now-last.time;
            const float dx=p.x-last.at.x,dy=p.y-last.at.y;
            // Do not draw a line through a floor, warp, load or missing feed.
            if (dt<0 || dt>1. || std::abs(z-last.z)>2.5f || dx*dx+dy*dy>64.f) {
                count=first=0;
            } else if (dt<.16) return;
        }
        while (count && (now-At(0).time>life || count==limit)) { first=(first+1)%limit;--count; }
        samples[(first+count)%limit]={p,z,now};
        ++count;
    }
};

struct Projection {
    Point origin,forward,right;
    float halfWidth,halfHeight,range;
    bool Valid() const {
        return origin.Valid() && forward.Valid() && right.Valid() &&
               std::isfinite(range) && range>0 && halfWidth>0 && halfHeight>0;
    }
    Point Project(Point world) const {
        const float dx=world.x-origin.x,dy=world.y-origin.y;
        const float unit=halfHeight/range;
        return {(dx*right.x+dy*right.y)*unit,-(dx*forward.x+dy*forward.y)*unit};
    }
    Point Pin(Point p,float pad) const {
        const float scale=std::max({1.f,std::abs(p.x)/std::max(1.f,halfWidth-pad),
                                        std::abs(p.y)/std::max(1.f,halfHeight-pad)});
        return {p.x/scale,p.y/scale};
    }
};

struct Box {
    float x{},y{},w{},h{};
    float Right() const {return x+w;}
    float Bottom() const {return y+h;}
    bool Overlaps(Box b,float gap=0) const {
        return x<b.Right()+gap && Right()+gap>b.x && y<b.Bottom()+gap && Bottom()+gap>b.y;
    }
    Box Inside(Box area) const {
        return {std::clamp(x,area.x,std::max(area.x,area.Right()-w)),
                std::clamp(y,area.y,std::max(area.y,area.Bottom()-h)),std::min(w,area.w),std::min(h,area.h)};
    }
};

// One placement pass for player labels, pins and the corner stack. A lower
// priority label can collapse to its marker if no readable position remains.
struct Anchor {
    float x=-1,y=-1;
    bool Set() const { return x>=0 && x<=1 && y>=0 && y<=1; }
    Box Place(Box area,Box b) const {
        if (!Set()) return b;
        b.x=area.x+x*std::max(0.f,area.w-b.w);
        b.y=area.y+y*std::max(0.f,area.h-b.h);
        return b;
    }
    void Move(Box area,Box b) {
        x=std::clamp((b.x-area.x)/std::max(1.f,area.w-b.w),0.f,1.f);
        y=std::clamp((b.y-area.y)/std::max(1.f,area.h-b.h),0.f,1.f);
    }
};
enum PanelId : size_t { Team, Radar, LinkPanel, AidPrompt, Timer, Result, Chat, Count };
struct Layout {
    std::array<Anchor,Count> panel{};
    static constexpr const char* keys[Count]={"team","radar","team_link","aid","countdown","result","chat"};
};

struct Placements {
    Box safe;
    std::array<Box,24> used{};
    int count=0;
    void Reserve(Box b) { if (count<int(used.size())) used[count++]=b; }
    Box Take(Box wanted,float gap) {
        if (count==int(used.size())) return {};
        const auto initial=wanted.Inside(safe);
        auto free=[&](Box b) {
            for (int i=0;i<count;++i) if (b.Overlaps(used[i],gap)) return false;
            return true;
        };
        if (free(initial)) { Reserve(initial);return initial; }
        // Tall corner panels may cover many rows. Check only the boundaries
        // of overlapping columns and keep the nearest available baseline.
        Box best{};
        float distance=safe.h+1;
        for (int i=0;i<count;++i) {
            const auto occupied=used[i];
            if (initial.Right()+gap<=occupied.x || initial.x>=occupied.Right()+gap) continue;
            for (float y:{std::floor(occupied.y-gap-initial.h),std::ceil(occupied.Bottom()+gap)}) {
                auto b=initial;
                b.y=y;
                const auto shift=std::abs(y-initial.y);
                if (y<safe.y || b.Bottom()>safe.Bottom() || shift>=distance || !free(b)) continue;
                best=b;
                distance=shift;
            }
        }
        if (best.w) { Reserve(best);return best; }
        return {};
    }
};
}
