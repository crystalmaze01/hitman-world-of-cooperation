#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace coop {
// One already-running local stock animation and one authoritative result.
// None of the keys below are network object pointers. The adapter serializes
// observations and commits with the scene-index lock.
class ActionConflict {
    uint64_t start=0, selectedAt=0, selected=0, accepted=0, finished=0;
    uint32_t thread=0, revision=0;
    uint64_t ticket=0;
    friend class ActionConflicts;
    bool running=false, completed=false, consumed=false;
public:
    static constexpr uint64_t window=8000;
    bool Live(uint64_t now) const { return (running || completed) && now>=start && now-start<window; }
    void Reset() { *this={}; }
    void Start(uint64_t now) {
        if (running && Live(now)) return; // a repeated signal cannot renew the reservation
        const auto first=(!completed && selected && now>=selectedAt && now-selectedAt<=400) ? selected : 0;
        const auto before=first ? ticket : 0;
        Reset();
        ticket=before;
        start=now; running=true;
        selected=first;
        selectedAt=now;
    }
    void Select(uint64_t item,uint64_t now,uint64_t attempt=0) {
        if (!item) return;
        if (completed || !Live(now)) Reset();
        selected=item; selectedAt=now; ticket=attempt;
    }
    enum class Receipt { None, Contested, Late };
    Receipt Accept(uint64_t item,uint32_t serial,uint64_t now) {
        if (!serial || serial<=revision || !Live(now)) return Receipt::None;
        revision=serial;
        if (!running) {
            // A cancellation can still revoke an outstanding decision.
            // A positive receipt after Completed cannot create a new veto.
            accepted=0;
            return item && selected && item!=selected ? Receipt::Late : Receipt::None;
        }
        accepted=item;
        return Lost(selected,now) ? Receipt::Contested : Receipt::None;
    }
    void Complete(uint32_t lane,uint64_t now) {
        if (!running || !Live(now)) return;
        running=false; completed=true;
        finished=now; thread=lane;
    }
    // A missing selection, an unconfirmed action or the very same shared
    // item must retain its native inventory behavior.
    bool Lost(uint64_t item,uint64_t now) const {
        return Live(now) && item && item==selected && accepted && selected!=accepted;
    }
    bool Defer(uint32_t serial,uint64_t item,uint64_t now) const {
        return running && Live(now) && serial==revision && item && item==accepted && selected!=accepted;
    }
    bool SkipDebit(uint32_t lane,uint64_t now) {
        // Only the synchronous, zero-payload input wired from Completed.
        // Never carry a veto over to a future action on this device.
        if (consumed || !completed || !lane || lane!=thread || now<finished ||
            now-finished>50 || !Lost(selected,now)) return false;
        consumed=true;
        return true;
    }
};

// All hook lookups use opaque identities built by the current scene walk.
// Bind just the exact normal action and its consumer, never the alternative
// interaction or an arbitrary helper with a similar name.
class ActionConflicts {
    struct Entry {
        const void* action=nullptr;
        const void* helper=nullptr;
        const void* child=nullptr;
        ActionConflict state;
    };
    // A hook can run off the game thread. Carry no engine object, pointer
    // or mutable inventory state over this boundary. Overflow fails open.
    struct Retained { uint64_t device,item,ticket,at; };
    std::array<Retained,32> retained{};
    std::size_t count=0;
    uint64_t sequence=0;
    std::unordered_map<uint64_t,Entry> entries;
    std::unordered_map<const void*,uint64_t> consumers;
    static void Register(std::unordered_map<const void*,uint64_t>& map,const void* slot,uint64_t key) {
        if (!slot) return;
        auto [it,ok]=map.emplace(slot,key);
        if (!ok && it->second!=key) it->second=0;
    }
public:
    void Clear() { entries.clear(); consumers.clear(); count=0; }
    void Release() { count=0; for (auto& [key,entry]:entries) entry.state.Reset(); }
    auto Count() const { return entries.size(); }
    void Bind(uint64_t key,const void* action,const void* helper,const void* child) {
        if (!key || !action || !helper || action==helper || action==child) return;
        auto& entry=entries[key];
        entry.action=action;
        entry.helper=helper;
        entry.child=child;
        Register(consumers,helper,key);
        Register(consumers,child,key);
    }
    ActionConflict* Find(uint64_t key,const void* action=nullptr) {
        auto it=entries.find(key);
        if (it==entries.end() || (action && action!=it->second.action)) return nullptr;
        return &it->second.state;
    }
    // Move the lookup tables off the retired index. Keep the sequence
    // counter on the adapter so no later selection can recycle a ticket.
    ActionConflicts Detach() {
        ActionConflicts prior;
        prior.entries.swap(entries);
        prior.consumers.swap(consumers);
        count=0; // the adapter drains retained results before detaching
        return prior;
    }
    bool SameBinding(const ActionConflicts& prior,uint64_t key) const {
        const auto src=prior.entries.find(key);
        const auto dst=entries.find(key);
        if (src==prior.entries.end() || dst==entries.end())
            return src==prior.entries.end() && dst==entries.end();
        const auto& a=src->second;
        auto& b=dst->second;
        if (a.action!=b.action || a.helper!=b.helper || a.child!=b.child) return false;
        const auto unambiguous=[key](const auto& map,const void* slot) {
            const auto it=map.find(slot);
            return it!=map.end() && it->second==key;
        };
        for (auto slot:{b.helper,b.child})
            if (slot && (!unambiguous(prior.consumers,slot) || !unambiguous(consumers,slot))) return false;
        return true;
    }
    bool Resume(const ActionConflicts& prior,uint64_t key,uint64_t now) {
        if (!entries.contains(key) || !SameBinding(prior,key)) return false;
        const auto& old=prior.entries.at(key).state;
        auto& b=entries.at(key);
        if (old.completed || old.consumed || b.state.running || b.state.completed || b.state.selected) return false;
        if (old.running) {
            if (!old.Live(now)) return false;
        } else if (!old.selected || now<old.selectedAt || now-old.selectedAt>400) return false;
        // Never reconstruct a completed callback's short-lived debit veto.
        b.state=old;
        return true;
    }
    uint64_t Observe(uint64_t key,const void* source,uint64_t item,uint64_t now) {
        auto* current=Find(key);
        // ItemUsed can be forwarded through other nodes of the same device.
        // Such echoes can share the identity, never authorize a new veto.
        if (current && item && item==current->selected && current->ticket &&
            now>=current->selectedAt && (current->Live(now) || now-current->selectedAt<=400) &&
            (!current->completed || !Find(key,source))) return current->ticket;
        if (!++sequence) ++sequence;
        if (item && source && Find(key,source)) current->Select(item,now,sequence);
        return sequence;
    }
    template<class F>
    void DrainRetained(F apply) {
        for (std::size_t i=0;i<count;++i) {
            const auto& r=retained[i];
            apply(r.device,r.item,r.ticket,r.at);
        }
        count=0;
    }
    void Interrupt(uint64_t key,const void* action,uint64_t now) {
        auto* current=Find(key,action);
        if (!current) return;
        // Interrupted is proof of a cancelled selection only before Completed.
        // Never reinterpret a late interrupt as an inventory refund.
        if (current->running && current->Live(now) && current->ticket && count<retained.size())
            retained[count++]={key,current->selected,current->ticket,now};
        current->Reset();
    }
    bool Skip(const void* helper,uint32_t lane,uint64_t now) {
        const auto it=consumers.find(helper);
        if (it==consumers.end() || !it->second) return false;
        auto* current=Find(it->second);
        if (!current || count==retained.size() || !current->SkipDebit(lane,now)) return false;
        if (current->ticket) retained[count++]={it->second,current->selected,current->ticket,now};
        return true;
    }
};
}
