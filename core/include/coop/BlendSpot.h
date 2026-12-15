#pragma once
#include "Math.h"
#include <cstdint>

namespace coop::blend {
// P29 already has one optional scene-accessory key per avatar sample.
// An empty-handed reservation and an attached mesh both identify the seat.
// Nothing here is an entity pointer or an inventory item.
inline uint64_t Token(uint64_t spot,uint64_t prop=0) {
    auto h=(spot ^ 0x426C656E64537074ull)*0x9E3779B97F4A7C15ull;
    return ((h ^ (h>>32) ^ prop)*0x100000001B3ull) | 1;
}
struct Lease {
    uint64_t spot=0;
    double received=-1;
    void Accept(uint64_t key,double now) { spot=key; received=now; }
    uint64_t Active(double now,bool shared) const {
        return shared && now>=received && now-received<.85 ? spot : 0;
    }
    bool ShouldLeave(uint64_t ours,bool host,double now) const {
        return !host && ours && ours==Active(now,true);
    }
};
inline bool Near(Vec3 p,Vec3 anchor) { return Distance(p,anchor)<2.5f; }
inline bool Display(double now,double sample,bool visible,bool local) {
    return visible && !local && now>=sample && now-sample<.36;
}
}
