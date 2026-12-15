#pragma once
#include "Math.h"
#include <cstdint>

namespace coop {
// Evidence is local to one live actor/animator binding. Coordinates in
// network packets are never sufficient to authorize a distant correction.
struct NpcPlacement {
    uint64_t instance=0;
    Vec3 native{},desired{};
    double at=-1.,quietUntil=-1.;
    unsigned disagreements=0;

    // Sample the game root before issuing the next placement. Compare it
    // against the previous target, not a waypoint just received this tick.
    bool Observe(uint64_t current,double now,Vec3 observed,Vec3 target) {
        if (!current || !std::isfinite(now) || !(Length(observed)<1.e5f) || !(Length(target)<1.e5f)) {
            *this={};
            return false;
        }
        if (instance==current && now==at) return false;
        const double dt=now-at;
        const float allowed=1.5f+float(dt)*12.f;
        const bool continuous=instance==current && dt>0 && dt<=.25 && Distance(desired,target)<allowed;
        const bool same=continuous && Distance(native,observed)<allowed;
        // A successful placement can move the native root a long way in
        // one tick. Keep the quiet period across that one specific jump.
        if (!same && !(continuous && Distance(observed,desired)<1.5f)) quietUntil=-1.;
        const float error=Distance(observed,desired);
        if (same && error>1.5f && error<96.f) {
            disagreements=std::min(disagreements+1,3u);
        } else disagreements=0;
        const bool acquired=disagreements>=2 && now>=quietUntil;
        if (disagreements>=2) quietUntil=now+.65;
        instance=current; at=now; native=observed; desired=target;
        return acquired;
    }
    bool SuppressMotion(double now) const { return instance && now>=at && now<quietUntil; }
    bool Confirmed(double now) const {
        return disagreements>=2 && now>=at && now-at<.16 && Distance(native,desired)<96.f;
    }
};
}
