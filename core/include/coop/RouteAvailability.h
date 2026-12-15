#pragma once
#include "Protocol.h"
#include <algorithm>
#include <unordered_map>
#include <optional>

namespace coop {
// An unreliable waypoint can overtake its reliable grant. A held observation
// has no effect on ownership, AI, streaming or liveness until the grant wins.
class RouteInbox {
public:
    struct Sample { NpcState npc; uint32_t stamp; double received; bool late; };
    static constexpr double Lifetime=.22;
    static constexpr size_t Limit=kMaxOwnershipsPerMsg;
    void Clear() { pending.clear(); }
    void Offer(const NpcState& npc,uint32_t generation,uint32_t stamp,double now,bool late) {
        if (!npc.id || !npc.Alive() || (!npc.storyPrincipal && !npc.screenplayPerformer) ||
            !npc.generation || npc.generation!=generation+1u) return;
        if (const auto it=pending.find(npc.id);it!=pending.end()) {
            if (it->second.npc.generation==npc.generation &&
                static_cast<int32_t>(stamp-it->second.stamp)<=0) return;
        } else if (pending.size()>=Limit) {
            std::erase_if(pending,[now](const auto& pair){ return now-pair.second.received>Lifetime; });
            if (pending.size()>=Limit) return;
        }
        pending.insert_or_assign(npc.id,Sample{npc,stamp,now,late});
    }
    std::optional<Sample> Take(const NpcOwnership& change,double now) {
        auto slot=pending.extract(change.id);
        if (!slot || change.owner!=NpcOwner_Host || !change.continuing) return {};
        const auto& sample=slot.mapped();
        if (sample.npc.generation!=change.generation || now<sample.received ||
            now-sample.received>Lifetime) return {};
        return sample;
    }
private:
    std::unordered_map<uint64_t,Sample> pending;
};

// One record per observed story stream, keyed by logical NPC, never by
// address. The generation changes at every actual handoff. The times in
// sampleMs always belong to the same owner's movement clock on both PCs.
class RouteAvailability {
public:
    enum class Binding : uint8_t { Missing, Live, Blocked };
    struct Stream {
        uint32_t generation{}, sampleMs{};
        double last{}, nextReport{}, offerUntil{};
        Binding local=Binding::Missing;
        bool guestPresent{}, transferring{};
        Vec3 position{};
        uint8_t segment{};
        unsigned steps{};
        uint32_t lastStepMs{};
        // Only consecutive samples in one motion segment qualify. A
        // teleport, a refresh or a new binding cannot identify a walk.
        double Grace(double idle) const { return steps>=2 ? std::min(1.5,idle) : idle; }
        bool Compatible(const MsgRouteAvailability::Entry& e) const {
            if (generation!=e.generation) return false;
            // Last packets may be missing on the receiver. An observer
            // cannot have seen a sample newer than the owner's own last.
            const auto sent=e.guestPresent ? sampleMs : e.sampleMs;
            const auto received=e.guestPresent ? e.sampleMs : sampleMs;
            return sent-received<=2000u;
        }
    };
    static constexpr size_t Limit=4096;
    std::unordered_map<uint64_t,Stream> streams;

    bool Superseded(uint64_t id,uint32_t generation,uint32_t ms) const {
        if (streams.empty()) return false;
        const auto it=streams.find(id);
        return it!=streams.end() && it->second.generation==generation &&
            static_cast<int32_t>(ms-it->second.sampleMs)<=0;
    }
    void Sample(uint64_t id,uint32_t generation,uint32_t ms,double now,bool relevant,
                Vec3 position={},uint8_t segment=0) {
        if (!relevant) {
            if (!streams.empty()) streams.erase(id);
            return;
        }
        if (streams.size()>=Limit && !streams.contains(id)) return;
        auto [it,first]=streams.try_emplace(id);
        auto& current=it->second;
        Stream next{generation,ms,now};
        next.position=position;
        next.segment=segment;
        const auto dt=ms-current.sampleMs;
        if (!first && current.generation==generation && current.segment==segment && dt && dt<=400) {
            const float distance=Distance(position,current.position);
            // The sender repeats a final waypoint even when an actor
            // immediately unloads. Count distinct steps, never those echoes.
            const auto prior=ms-current.lastStepMs<=400u ? current.steps : 0u;
            if (distance>.00035f*dt && distance<.010f*dt) {
                next.steps=std::min(2u,prior+1);
                next.lastStepMs=ms;
            } else if (distance<=.00035f*dt) {
                next.steps=prior;
                next.lastStepMs=current.lastStepMs;
            }
        }
        current=next;
    }
    void Offer(const MsgRouteAvailability::Entry& e,double now) {
        const auto it=streams.find(e.id);
        if (it==streams.end() || !it->second.Compatible(e)) return;
        it->second.guestPresent=e.guestPresent;
        it->second.offerUntil=now+1.25;
    }
    static bool Agrees(const Stream& stream,bool host,bool guestOwns) {
        // An observer offers a live replacement. An owner may only
        // report absence. Dead, knocked-out and ambiguous slots do neither.
        const bool observer=host ? guestOwns : !guestOwns;
        const auto wanted=observer ? Binding::Live : Binding::Missing;
        return stream.local==wanted;
    }
};
}
