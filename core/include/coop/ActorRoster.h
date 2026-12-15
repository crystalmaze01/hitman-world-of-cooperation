#pragma once
#include <cstdint>
#include <unordered_map>

namespace coop {
// Local bookkeeping only. Actor and slot identities can be compared after
// retirement without touching the old allocation.
template<class Actor>
class ActorRoster {
    struct Entry {
        Actor* actor{};
        const void* slot{};
        uint64_t pass{}, instance{};
        bool enabled{}, unique{}, bagged{};
    };
    std::unordered_map<uint64_t,Entry> entries;
    uint64_t pass{}, serial{};
public:
    void Begin() { ++pass; }

    void Observe(uint64_t id, Actor* actor, const void* slot, bool enabled) {
        if (!id || !actor || !slot) return;
        auto& e=entries[id];
        if (e.pass==pass) {
            e.unique=false;
            return;
        }
        if (!e.unique || (enabled && !e.enabled) || e.actor!=actor || e.slot!=slot) {
            e.instance=++serial;
            e.bagged=false;
        }
        e.pass=pass;
        e.actor=actor;
        e.slot=slot;
        e.unique=true;
        e.enabled=enabled;
    }

    void Finish() { std::erase_if(entries,[&](const auto& pair){return pair.second.pass!=pass;}); }
    void Clear() { entries.clear(); }

    // A native body-bag event belongs to this incarnation only. A
    // pooled replacement must not inherit another actor's presentation.
    bool MarkBagged(uint64_t id,const Actor* actor,const void* slot,bool confirmedDead) {
        if (!confirmedDead || !slot || !Instance(id,actor,slot)) return false;
        auto& e=entries.at(id);
        if (e.bagged) return false;
        e.bagged=true;
        return true;
    }
    bool Bagged(uint64_t id,const Actor* actor) const {
        const auto it=entries.find(id);
        return it!=entries.end() && it->second.bagged && Instance(id,actor);
    }

    uint64_t Instance(uint64_t id, const Actor* actor, const void* slot=nullptr) const {
        const auto it=entries.find(id);
        if (it==entries.end()) return 0;
        const auto& e=it->second;
        return e.pass==pass && e.enabled && e.unique && actor==e.actor && (!slot || slot==e.slot) ? e.instance : 0;
    }
};
}
