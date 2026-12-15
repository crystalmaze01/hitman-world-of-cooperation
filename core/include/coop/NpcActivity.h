#pragma once
#include "Protocol.h"
#include <algorithm>

namespace coop {
// An engine notification can refer to an earlier task after an interruption.
// A timeout can retire only the task it belongs to. Never infer a selection
// from the nearest point, distance is only used to retire a stale cover.
struct SpeakingRole {
    uint64_t key=0;
    double until=0.;
    bool participant=false;

    // Observing a line may extend its playback. Only evidence of a player
    // role may claim the actor, including an upgrade from an ambient line.
    bool Observe(uint64_t script, double now, double duration, bool playerRole) {
        const bool current=now<until;
        const bool same=current && key==script;
        if (current && participant && !playerRole && !same) return false;
        const bool claim=playerRole && !(same && participant);
        participant=playerRole || (same && participant);
        key=script;
        until=same ? std::max(until,now+duration) : now+duration;
        return claim;
    }
};

struct NpcActivity {
    NpcAction action;
    Vec3 at {};
    double until = 0;
    static bool Script(NpcTask task) { return task == NpcTask::Approach || task == NpcTask::Acting; }
    bool Apply(NpcTask task, uint64_t object, bool finished, Vec3 pos, double now) {
        if (!object || task == NpcTask::None || task >= NpcTask::Count) return false;
        const bool same = object == action.object && (task == action.task || (Script(task) && Script(action.task)));
        if (finished) {
            if (!same) return false;
            *this = {};
            return true;
        }
        if (same && task == NpcTask::Approach && action.task == NpcTask::Acting) return false;
        if (action.task == NpcTask::Cover && task != NpcTask::Cover && !Expired(pos,now)) return false;
        action = {task,object};
        at = pos;
        until = now + (task == NpcTask::Cover ? 30.0 : task == NpcTask::Investigate ? 45.0 : 120.0);
        return true;
    }
    bool Expired(Vec3 pos, double now) const {
        return now >= until || (action.task == NpcTask::Cover && Distance(at,pos) > 2.0f);
    }
};
}

