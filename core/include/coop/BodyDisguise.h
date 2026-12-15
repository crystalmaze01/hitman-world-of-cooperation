#pragma once

#include <cstdint>
#include <string>

namespace coop {
// Rig identities are comparison tokens only. A changed or busy rig must
// settle again before a queued clothing change is allowed to rebuild it.
struct OutfitWindow {
    double next=0.;
    void Changed(double now) { next=now+.65; }
    bool Ready(double now) const { return now>=next; }
};
struct BodyRig {
    const void* animator=nullptr;
    const void* body=nullptr;
    double stableAfter=0.;
    bool Ready(double now,double downAt,const void* current,const void* model,bool busy) {
        if (busy || !current || !model) { *this={}; return false; }
        if (animator!=current || body!=model) {
            animator=current; body=model; stableAfter=now+.30;
            return false;
        }
        return now>=stableAfter && now>=downAt+1.;
    }
};
// Per NPC and per scene. Taking the disguise is irreversible, even if a stale
// outfit change arrives, or an animation temporarily restores the clothed mesh.
struct BodyDisguise {
    bool peerStripped = false;
    bool locallyStripped = false;
    double nextStripSend = 0.0;
    double nextStripApply = 0.0;
    unsigned stripAttempts = 0;

    bool Taken() const { return peerStripped || locallyStripped; }
    void ObserveNude() {
        if (!peerStripped)
            locallyStripped = true;
    }
    bool ShouldSend(double p_Now) const { return locallyStripped && p_Now >= nextStripSend; }
    bool CanApply(double p_Now) const { return Taken() && stripAttempts < 4 && p_Now >= nextStripApply; }
    void Requested(double p_Now) { nextStripApply = p_Now + ++stripAttempts; }

    static std::string StripEvent(uint64_t p_Id) {
        // Keep the five-field BodyOutfit format. Nude uses the receiving actor's own kit.
        return std::to_string(p_Id) + " 00000000-0000-0000-0000-000000000000 0 0 1";
    }
};
}
