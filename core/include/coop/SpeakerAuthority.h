#pragma once
#include "Protocol.h"
#include <algorithm>

namespace coop {
// An id is shared across computers. The local allocation is never transmitted.
// Zero script means an explicit interaction (e.g. a visit), not a line.
struct DialogueClaim {
    uint64_t id{}, instance{}, script{};
    bool Matches(const NpcState& actor) const {
        return id && actor.id==id && instance==actor.localInstance &&
            actor.Alive() && !(actor.flags & NpcFlag_Pacified) &&
            (!script || (actor.action.task==NpcTask::Dialogue && actor.action.object==script));
    }
};

struct SpeakerRequest {
    uint32_t generation{}, observedMs{};
    double until{};
    // Only compare times from the host's own clock. A pose resample or a
    // sharp turn may change segment without replacing the underlying actor.
    bool Matches(uint32_t ownerGeneration, uint32_t firstMs, uint32_t lastMs) const {
        return generation==ownerGeneration &&
            static_cast<int32_t>(observedMs-firstMs)>=0 && static_cast<int32_t>(lastMs-observedMs)>=0;
    }
};

struct SpeakerRoute {
    uint64_t instance{};
    double until{};
    uint32_t admittedRevision{};
    // Keep an admitted participant through short gaps between a conversational
    // cue and the actor's authored route. Sight, combat and physical contact
    // still go through the ordinary host decision. No lease from playback alone.
    void Observe(NpcTask task, double now) {
        if (task==NpcTask::Dialogue || task==NpcTask::Approach || task==NpcTask::Acting)
            until=std::max(until,now+1.25);
    }
};
}
