#pragma once
#include "Math.h"
#include <algorithm>
#include <cmath>
namespace coop {
// Do not let native critical-health effects or another damage sample take
// over a living, scene-owned rescue. Never resurrect a committed death.
struct RescueShield {
    static bool CanHold(float hp,float maximum,float measured,bool dead) {
        return !dead && hp>0 && maximum>0 && std::isfinite(maximum) &&
               std::abs(measured-hp)<.01f;
    }
    static float Display(float hp,float down,bool owned) {
        return owned && hp>0 && down>0 ? std::min(hp,down) : hp;
    }
    static bool HidePointer(bool hidden,bool ui,bool typing,bool focused) {
        return hidden && focused && !ui && !typing;
    }
};

struct ObserverMenu {
    bool active=false, visible=false, previousKey=false;
    bool Update(bool watching,bool toggle,bool escape) {
        if (!watching) visible=false;
        else if (escape) visible=true;
        else if (active && toggle && !previousKey) visible=!visible;
        active=watching;
        previousKey=toggle;
        return active && !visible;
    }
};

// The engine advertises HP reads but no pre-death callback. Keep a reversible
// buffer for a single damage sample. Never change the native maximum or
// attempt to animate a player after the engine already committed death.
struct RescueBuffer {
    float raw=0, extra=0, limit=0;
    bool blocked=false;
    float Poll(float hp,float max,bool enable) {
        if (!(hp>0) || !(max>0) || !std::isfinite(hp) || !std::isfinite(max)) {
            extra=0; return hp;
        }
        const float eps=max*.00001f;
        if (extra>0) {
            if (std::fabs(limit-max)>eps) {
                extra=0; return std::min(hp,max);
            }
            if (raw>max && std::fabs(hp-max)<eps) {
                // A build clamping excess HP must not turn this into a hit.
                extra=0; blocked=true; return hp;
            }
            if (enable && std::fabs(raw-hp)<eps) return hp;
            const float effective=hp-extra;
            extra=0;
            return std::clamp(effective,max*.01f,max);
        }
        if (!enable || blocked || hp<=max*.20f || hp>max+eps) return hp;
        // Leave headroom for native regeneration when already injured.
        extra=hp>=max-eps ? 1.5f*max : (max-hp)*.8f;
        if (extra<eps) { extra=0; return hp; }
        limit=max; raw=hp+extra;
        return raw;
    }
    float Visible(float current) const {
        return extra>0 && current>0 ? std::max(limit*.01f,current-extra) : current;
    }
};

inline float EaseRescue(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*(3.f-2.f*x);
}
}
