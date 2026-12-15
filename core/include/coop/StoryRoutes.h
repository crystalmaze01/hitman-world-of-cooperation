#pragma once
#include "StoryProgress.h"
#include "DeviceProjection.h"
#include <cstdint>
#include <span>

namespace coop::story {
template<class Read> uint64_t CurrentMember(std::span<const uint64_t> members,Read read) {
    uint64_t selected=0;
    for (auto id:members) {
        const auto value=read(id);
        if (value==State::Unknown || (value==State::Set && selected)) return 0;
        if (value==State::Set) selected=id;
    }
    return selected;
}

// Only a witnessed activator output can propose the transition indexed in
// the local stock graph. A different live host branch wins between polls.
inline bool CanChangeBranch(uint64_t previous,uint64_t current,uint64_t target) {
    return current && (!previous || current==previous || current==target);
}
struct SwitchEdge {
    uint64_t source=0, prior=0, target=0;
    bool audio=false;
    bool operator==(const SwitchEdge&) const = default;
    bool Matches(uint64_t helper,uint64_t member,uint32_t base,uint64_t previous) const {
        return base && helper==source && member==target && previous==prior;
    }
    bool FinishedPlayback(uint64_t wanted,uint64_t current,bool heard) const {
        return audio && heard && wanted==target && current==prior;
    }
};

// One completed drama can move two actors. Both visits must still match:
// an intervening route or a second trip through the same gate invalidates it.
struct CoupledRoute {
    uint64_t source,main,prior,target,root,idle,parent,child,ready,step;
    bool operator==(const CoupledRoute&) const = default;
    bool Entry(uint64_t previous,uint64_t current,uint64_t destination,uint32_t revision) const {
        return revision && previous==idle && destination==parent && (current==idle || current==parent);
    }
    bool Completion(uint64_t previous,uint64_t current,uint64_t gate,uint64_t stage,
                    uint32_t parentVersion,uint32_t childVersion,uint32_t witness) const {
        return previous==prior && (current==prior || current==target) &&
            gate==parent && (stage==ready || stage==step) && parentVersion &&
            childVersion>parentVersion && witness==childVersion;
    }
};
// A confirmed native write and the journal publication are different
// moments. Keep both visit identifiers stable until both actors agree.
// No entity addresses live across calls. Native callbacks can invalidate
// the whole view, in which case the caller abandons this attempt.
struct CoupledProgress {
    CoupledRoute route{};
    uint32_t parentVisit=0;
    uint64_t generation=0;
    bool sentMain=false,sentChild=false,seenMain=false,seenChild=false;
    bool Owns(uint64_t id) const { return id==route.main || id==route.child; }
    bool Holds(uint64_t id,uint64_t member) const {
        return (id==route.main && member==route.target) || (id==route.child && member==route.step);
    }
    template<class Read,class Write>
    ProjectionResult Advance(Read read,Write write) {
        using R=ProjectionResult;
        // A setter may synchronously advance the other controller. Reread
        // all three after each callback instead of reusing observations.
        for (unsigned pass=0;pass<3;++pass) {
            const auto gate=read(route.root), a=read(route.main), b=read(route.child);
            if (!gate || !a || !b) return R::AwaitingDependency;
            if (gate!=route.parent || (a!=route.prior && a!=route.target) ||
                (b!=route.ready && b!=route.step)) return R::Conflict;
            if ((seenMain && a!=route.target) || (seenChild && b!=route.step)) return R::Conflict;
            seenMain=a==route.target;
            seenChild=b==route.step;
            if (seenMain && seenChild) return R::Confirmed;
            bool& issued=seenMain?sentChild:sentMain;
            if (issued) return R::AwaitingFeedback;
            issued=true;
            if (!write(seenMain?route.step:route.target)) return R::Conflict;
        }
        return R::AwaitingFeedback;
    }
};

struct CoupledReceipt {
    double entryUntil=0.,doneUntil=0.;
    uint32_t entryVersion=0,mainVersion=0,childVersion=0;
    bool entrySent=false,doneSent=false;
    void Enter(double now,uint32_t base) {
        if (!base || base==entryVersion) return;
        entryUntil=now+2.; entryVersion=base; entrySent=false;
    }
    void Finish(double now,uint32_t first,uint32_t second) {
        if (!first || !second || (first==mainVersion && second==childVersion)) return;
        doneUntil=now+2.; mainVersion=first; childVersion=second; doneSent=false;
    }
    bool TakeEntry(double now,uint32_t base,bool reached) {
        if (!reached || entrySent || !base || base!=entryVersion || now>=entryUntil) return false;
        entrySent=true;
        return true;
    }
    bool TakeDone(double now,uint32_t first,uint32_t second,bool reachedBoth) {
        if (!reachedBoth || doneSent || !first || !second || now>=doneUntil ||
            first!=mainVersion || second!=childVersion) return false;
        doneSent=true;
        return true;
    }
};

// One slot per live controller. Called under the scene mutex. A delayed
// forwarded pin must not acquire a newer baseline while queued.
struct SwitchReceipt {
    uint64_t member=0;
    uint32_t revision=0;
    SwitchEdge edge;
    uint64_t until=0;
    bool sent=false;

    void Arm(uint64_t branch,uint32_t version) {
        if (revision!=version || member!=branch) *this={branch,version};
    }
    void Observe(const SwitchEdge& signal,uint64_t now) {
        if (revision && signal.prior==member && now>=until) {
            edge=signal;
            until=now+2000;
            sent=false;
        }
    }
    bool Waiting(uint32_t version,uint64_t now) const {
        return version==revision && now<until;
    }
    bool Consume(uint32_t version,uint64_t live,uint64_t now) {
        if (sent || !Waiting(version,now) || !live || live!=edge.target) return false;
        sent=true;
        return true;
    }
};

// Each native distance predicate has its own receipt, even if its performer
// and path are shared. Parent revisions distinguish visits to the same act.
struct ApproachReceipt {
    uint32_t revision=0, visit=0;
    State sample=State::Unknown;

    bool Accept(uint32_t currentVisit,uint32_t version,State value) {
        if (!currentVisit || version<=currentVisit || version<revision || value==State::Unknown) return false;
        if (version==revision) return visit==currentVisit && value==sample;
        revision=version;
        visit=currentVisit;
        sample=value;
        return true;
    }
    State ForVisit(uint32_t currentVisit) const {
        return currentVisit && currentVisit==visit ? sample : State::Unknown;
    }
};

// Versions are journal revisions. A phase is only meaningful on the visit
// which selected its parent branch; native completion belongs to that visit too.
struct PhaseReceipt {
    uint64_t phase=0;
    uint32_t visit=0, revision=0;
    bool confirmed=false;
    unsigned attempts=0;
    double next=0.;
    bool Accept(uint32_t parent,uint32_t version,uint64_t entry) {
        if (!parent || !entry || version<=parent || version<revision) return false;
        if (version==revision) return visit==parent && phase==entry;
        *this={entry,parent,version};
        return true;
    }
    bool Due(double now) {
        if (confirmed || attempts>=3 || now<next) return false;
        ++attempts;
        next=now+attempts;
        return true;
    }
};

// A stock dialogue button emits one signal from its native subaction and
// another from the wrapper that actually accepted it. Engine forwarding can
// deliver those last two callbacks in either order on the same game frame.
struct DialoguePress {
    uint64_t began=0;
    bool executed=false, accepted=false;
    void Begin(uint64_t at,bool inRange) {
        began=inRange ? at : 0; executed=false; accepted=false;
    }
    bool Finish(uint64_t at,bool nativeExecution) {
        if (!began || at<began || at-began>10000) { *this={}; return false; }
        if (nativeExecution) executed=true;
        else accepted=true;
        if (!executed || !accepted) return false;
        *this={};
        return true;
    }
};

// A rejected native SetTrue may legitimately select the fallback branch.
// Only a unique, readable current member acknowledges the desired route.
struct BranchDelivery {
    uint64_t wanted=0;
    uint32_t revision=0;
    unsigned attempts=0;
    bool matched=false;
    double next=0., stableSince=0.;
    void Select(uint64_t target,uint32_t version,double now) {
        if (target==wanted && version==revision) return;
        wanted=target; revision=version; attempts=0; matched=false; next=now;
    }
    bool Due(uint64_t current,double now) {
        if (!wanted || !current) return false;
        if (current==wanted) {
            if (!matched) stableSince=now;
            matched=true;
            if (now-stableSince>=2.) attempts=0;
            return false;
        }
        // Coalesce a short transition before restoring an observed divergence.
        if (matched) { matched=false; next=now+.35; }
        if (now<next || attempts>=3) return false;
        ++attempts;
        next=now+attempts*1.;
        return true;
    }
};
}
