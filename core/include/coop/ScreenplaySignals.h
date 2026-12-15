#pragma once
#include "StoryRoutes.h"
#include <algorithm>
#include <array>
#include <span>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace coop::story {
// Both the journal poll and authority proof must see exactly one live act.
// A terminal relay has no native action to query.
template<class Entries,class Read>
uint64_t UniqueLiveAct(const Entries& entries,Read read) {
    uint64_t active=0;
    for (const auto& entry:entries) {
        if (entry.terminal) break;
        const auto live=read(entry);
        if (!live || (*live && active)) return 0;
        if (*live) active=entry.key;
    }
    return active;
}

enum class ScreenplaySignal { Member, Start, Terminal, Cue };
struct ScreenplayEdge {
    ScreenplaySignal kind;
    uint64_t group, entry;
    bool operator==(const ScreenplayEdge&) const = default;
};

// Workers only identify placed native emitters. The SDK adapter serializes
// access and retires the whole index before engine objects can be reused.
class ScreenplaySignals {
public:
    void Bind(void* source, ScreenplayEdge edge) {
        if (!source) return;
        auto [it, added]=sources.try_emplace(source, Slot{edge});
        if (!added && it->second.edge!=edge) it->second.ambiguous=true;
    }
    void Reset(bool host, bool enabled) {
        publish=host && enabled;
        listening=enabled;
        // Size the worker queue on the game thread after indexing the scene.
        // Keep enough room for every bound native emitter to fire in one batch.
        limit=std::clamp<size_t>(sources.size(),256,4096);
        if (publish) events.reserve(limit);
        events.clear();
        overflow=false;
        for (auto& [object,slot]:sources) slot.expected=slot.accepted=0;
    }
    void Expect(void* source,uint32_t revision) {
        auto slot=sources.find(source);
        if (!listening || !revision || slot==sources.end() || slot->second.ambiguous) return;
        if (slot->second.expected!=revision) {
            slot->second.expected=revision;
            slot->second.accepted=0;
        }
    }
    void Forget(void* source) {
        const auto it=sources.find(source);
        if (it!=sources.end()) it->second.expected=it->second.accepted=0;
    }
    bool Accepted(void* source,uint32_t revision) const {
        auto slot=sources.find(source);
        return listening && revision && slot!=sources.end() && slot->second.accepted==revision;
    }
    void Observe(void* source,ScreenplaySignal kind) {
        if (!listening) return;
        auto it=sources.find(source);
        if (it==sources.end() || it->second.ambiguous) return;
        // Both native markers receive SetTrue. Their prebound identities
        // distinguish a durable terminal from a transient effect.
        if (kind==ScreenplaySignal::Terminal && it->second.edge.kind==ScreenplaySignal::Cue)
            kind=ScreenplaySignal::Cue;
        if (it->second.edge.kind!=kind) return;
        auto& slot=it->second;
        if (kind==ScreenplaySignal::Start && slot.expected) {
            slot.accepted=slot.expected;
            // A receiver can confirm a short action that has already ended.
            slot.expected=0;
            return;
        }
        if (!publish || overflow) return;
        if (kind!=ScreenplaySignal::Cue && !events.empty() && events.back().edge==slot.edge) return;
        if (events.size()>=limit) {
            overflow=true;
            events.clear();
            return;
        }
        events.push_back({source,slot.edge});
    }
    // Called once after binding a replacement index and before publishing
    // its generation. Retain the order across independent live branches.
    // The old pointers are compared as tokens and never dereferenced.
    template<class Retained>
    size_t Resume(const ScreenplaySignals& old,Retained retained) {
        if (!listening || !old.listening || publish!=old.publish || !events.empty() || overflow) return 0;
        const auto match=[&](void* origin,const ScreenplayEdge& edge) {
            const auto prior=old.sources.find(origin);
            const auto now=sources.find(origin);
            return prior!=old.sources.end() && now!=sources.end() &&
                !prior->second.ambiguous && !now->second.ambiguous &&
                prior->second.edge==edge && now->second.edge==edge && retained(edge);
        };
        if (publish) {
            if (old.overflow) { overflow=true; return 0; }
            for (const auto& pending:old.events) {
                if (!match(pending.source,pending.edge)) continue;
                if (events.size()>=limit) {
                    overflow=true;
                    events.clear();
                    return 0;
                }
                events.push_back(pending);
            }
            return events.size();
        }
        size_t count=0;
        for (const auto& [source,slot]:old.sources) {
            if (!(slot.expected || slot.accepted) || !match(source,slot.edge)) continue;
            auto& current=sources.at(source);
            current.expected=slot.expected;
            current.accepted=slot.accepted;
            ++count;
        }
        return count;
    }
    bool Drain(std::vector<ScreenplayEdge>& output) {
        output.clear();
        output.reserve(events.size());
        for (const auto& event:events) output.push_back(event.edge);
        events.clear();
        const bool intact=!overflow;
        overflow=false;
        return intact;
    }
private:
    struct Slot { ScreenplayEdge edge; bool ambiguous=false; uint32_t expected=0,accepted=0; };
    std::unordered_map<void*,Slot> sources;
    struct Pending { void* source; ScreenplayEdge edge; };
    std::vector<Pending> events;
    size_t limit=256;
    bool publish=false,listening=false,overflow=false;
};

// Controllers are discovered in arbitrary order. A retained child needs
// its entire path to the root, even if its own native object never moved.
class RetainedRoutes {
    std::unordered_map<uint64_t,uint64_t> parents;
public:
    void Link(uint64_t controller,uint64_t parent) {
        if (controller) parents[controller]=parent;
    }
    bool Contains(uint64_t controller) const {
        for (size_t hops=0;controller && hops<parents.size();++hops) {
            const auto it=parents.find(controller);
            if (it==parents.end()) return false;
            controller=it->second;
            if (!controller) return true;
        }
        return false;
    }
};

// Replay the native signals in dispatch order against the previously committed
// visit tree. Local stamps only exist until the session assigns wire revisions.
class ScreenplayVisits {
public:
    void Seed(uint64_t controller,uint64_t parent,uint64_t parentMember,uint64_t member,uint32_t revision) {
        routes[controller]={parent,parentMember,member,revision};
    }
    uint64_t Visit(uint64_t controller,uint64_t member) const {
        uint64_t visit=0, younger=std::numeric_limits<uint64_t>::max();
        while (controller) {
            const auto it=routes.find(controller);
            if (it==routes.end()) return 0;
            const auto& route=it->second;
            if (!route.stamp || route.stamp>=younger || member!=route.member) return 0;
            if (!visit) visit=route.stamp;
            younger=route.stamp;
            member=route.parentMember;
            controller=route.parent;
        }
        return visit;
    }
    bool Enter(uint64_t controller,uint64_t member) {
        const auto it=routes.find(controller);
        if (!member || it==routes.end()) return false;
        auto& route=it->second;
        if ((route.parent && !Visit(route.parent,route.parentMember)) || Visit(controller,member)) return false;
        route.member=member;
        route.stamp=++clock;
        return true;
    }
private:
    struct Route { uint64_t parent,parentMember,member,stamp; };
    std::unordered_map<uint64_t,Route> routes;
    uint64_t clock=std::numeric_limits<uint32_t>::max();
};
struct ScreenplayPlacement {
    uint64_t controller,branch,terminal,destination;
    uint32_t armedVisit,receiptVisit;
    uint64_t receiptPhase;
};

// Rebuild causality before the session assigns wire revisions. Completion is
// the only input that additionally needs the observed native consequence.
template<class Completed,class Publish>
void ReplayScreenplaySignals(std::span<const ScreenplayEdge> batch,ScreenplayVisits& visits,
    const std::unordered_map<uint64_t,ScreenplayPlacement>& placements,Completed complete,Publish publish) {
    struct Seen { uint64_t visit,phase; };
    std::unordered_map<uint64_t,Seen> seen;
    std::unordered_map<uint64_t,size_t> lastAction;
    for (size_t i=0;i<batch.size();++i)
        if (batch[i].kind==ScreenplaySignal::Start || batch[i].kind==ScreenplaySignal::Terminal) lastAction[batch[i].group]=i;

    const auto emit=[&](ScreenplayEdge edge,const ScreenplayPlacement& g,uint64_t visit) {
        auto& last=seen.try_emplace(edge.group,Seen{g.receiptVisit,g.receiptPhase}).first->second;
        if (last.visit==visit && last.phase==edge.entry) return;
        last={visit,edge.entry};
        publish(edge);
    };
    const auto armed=[&](uint64_t group,const ScreenplayPlacement& g,uint64_t visit) {
        const auto prior=seen.find(group);
        return visit && (visit==g.armedVisit || (prior!=seen.end() && prior->second.visit==visit));
    };
    for (size_t i=0;i<batch.size();++i) {
        const auto edge=batch[i];
        if (edge.kind==ScreenplaySignal::Member) {
            // The authored terminal can fire its destination state before its
            // relay writes the completion flag. Both observations are required.
            for (const auto& [key,g]:placements) {
                if (g.controller!=edge.group || g.destination!=edge.entry) continue;
                const auto visit=visits.Visit(g.controller,g.branch);
                const auto end=lastAction.find(key);
                if (!armed(key,g,visit) || end==lastAction.end() || end->second<=i ||
                    batch[end->second].kind!=ScreenplaySignal::Terminal) continue;
                const auto intervenes=[&](const auto& next) {
                    return (next.group==key && next.kind!=ScreenplaySignal::Cue) || (next.kind==ScreenplaySignal::Member && next.group==edge.group);
                };
                if (std::none_of(batch.begin()+i+1,batch.begin()+end->second,intervenes) && complete(key))
                    emit(batch[end->second],g,visit);
            }
            if (visits.Enter(edge.group,edge.entry)) publish(edge);
            continue;
        }
        const auto it=placements.find(edge.group);
        if (it==placements.end()) continue;
        const auto& g=it->second;
        const auto visit=visits.Visit(g.controller,g.branch);
        if (edge.kind==ScreenplaySignal::Cue) {
            const auto previous=seen.find(edge.group);
            // The same native callback can finish a screenplay before it
            // dispatches its sibling line. This grace ends with the batch.
            const bool justFinished=!visit && previous!=seen.end() && previous->second.phase==g.terminal;
            if (armed(edge.group,g,visit) || justFinished) publish(edge);
            continue;
        }
        if (!visit) continue;
        if (edge.kind==ScreenplaySignal::Terminal &&
            (i!=lastAction.at(edge.group) || !armed(edge.group,g,visit) || !complete(edge.group))) continue;
        emit(edge,g,visit);
    }
    // A very fast action can already have finished when only its accepted
    // start is available. Verify the durable native result in the same visit.
    for (size_t i=0;i<batch.size();++i) {
        const auto key=batch[i].group;
        const auto it=seen.find(key);
        if (it==seen.end() || lastAction.at(key)!=i) continue;
        const auto last=it->second;
        const auto& g=placements.at(key);
        if (last.visit==visits.Visit(g.controller,g.branch) && last.phase!=g.terminal && complete(key))
            emit({ScreenplaySignal::Terminal,key,g.terminal},g,last.visit);
    }
}

// Live consequences wait only for their own native action. A newer decision
// or a new visit cannot retroactively start dialogue from an earlier scene.
class ScreenplayEffects {
public:
    void Receive(uint32_t visit,uint32_t anchor,uint64_t key,double now) {
        if (!visit || anchor<=visit || !key) return;
        std::erase_if(waiting,[&](const auto& e){return e.visit!=visit || e.expires<=now;});
        if (waiting.size()==32) waiting.erase(waiting.begin());
        waiting.push_back({visit,anchor,key,now+1.});
    }
    uint64_t Take(const PhaseReceipt& current,double now) {
        std::erase_if(waiting,[&](const auto& e){
            return e.expires<=now || e.visit!=current.visit || e.anchor<current.revision;
        });
        if (waiting.empty() || !current.confirmed || waiting.front().anchor!=current.revision) return 0;
        const auto key=waiting.front().key;
        waiting.erase(waiting.begin());
        return key;
    }
    void Clear() { waiting.clear(); }
private:
    struct Effect { uint32_t visit,anchor; uint64_t key; double expires; };
    std::vector<Effect> waiting;
};

// A bound client may receive several host decisions while its first native
// action is starting. Preserve those live decisions until that start is
// acknowledged. Once catch-up falls behind, recover the newest world state.
class PhasePlayback {
public:
    bool Receive(PhaseReceipt& current,uint32_t visit,uint32_t version,uint64_t phase,double now) {
        const auto& latest=count ? pending[(begin+count-1)%capacity].receipt : current;
        if (!visit || !phase || version<=visit || version<latest.revision) return false;
        if (version==latest.revision) return latest.visit==visit && latest.phase==phase;
        if (current.visit!=visit || (!count && current.confirmed) || count==capacity) {
            Clear();
            return current.Accept(visit,version,phase);
        }
        pending[(begin+count)%capacity]={PhaseReceipt{phase,visit,version},now};
        ++count;
        return true;
    }
    bool Advance(PhaseReceipt& current,double now,bool unrecoverable) {
        if (!count) return false;
        if (!current.confirmed) {
            if (!unrecoverable && now-pending[begin].at<.75) return false;
            current=pending[(begin+count-1)%capacity].receipt;
            Clear();
            return true;
        }
        current=pending[begin].receipt;
        begin=(begin+1)%capacity;
        --count;
        return true;
    }
    void Release(PhaseReceipt& current) {
        if (count) current=pending[(begin+count-1)%capacity].receipt;
        current.confirmed=false;
        current.attempts=0;
        current.next=0.;
        Clear();
    }
    void Clear() { begin=count=0; }
private:
    struct Pending { PhaseReceipt receipt; double at; };
    static constexpr size_t capacity=16;
    std::array<Pending,capacity> pending{};
    size_t begin=0,count=0;
};

}
