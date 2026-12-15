#pragma once
#include <cstdint>
#include <map>
#include <unordered_map>
#include <utility>

namespace coop {
// An ItemUsed notification is not a quest outcome. It only protects the
// brief ownerless interval during a transfer. The host still grants physical
// custody and the recipient's native gate still supplies story progress.
using HandInGuid=std::pair<uint64_t,uint64_t>;
struct HandInItem {
    uint64_t id=0,instance=0;
    HandInGuid item{};
    bool held=false,loose=false;
    uint32_t grant=0;
    bool Same(const HandInItem& other) const {
        return id && instance && id==other.id && instance==other.instance && item==other.item;
    }
};

class HandInTransfers {
    struct Selection {
        void* slot;
        HandInItem identity;
        uint64_t started;
        uint64_t emptyAt=0;
        bool moving=false;
        bool assigned=false,debited=false,detached=false;
        uint8_t missing=0;
        bool Live(uint64_t now) const {
            return now>=started && now-started<8000 && (!moving || (now>=emptyAt && now-emptyAt<600));
        }
    };
    std::map<uint64_t,Selection> entries;
public:
    using Inventory=std::unordered_map<void*,HandInItem>;
    bool Select(uint64_t key,void* slot,const HandInItem& item,bool permitted,uint64_t now) {
        if (!key || !slot || !item.id || !item.instance || !item.held || !permitted || item.item==HandInGuid{})
            return false;
        // A forwarded selection must not extend either deadline or claim
        // another recipient's identity.
        for (auto& [owner,current]:entries) {
            if (current.Live(now) && current.identity.Same(item))
                return owner==key && slot==current.slot;
        }
        entries.insert_or_assign(key,Selection{slot,item,now});
        return true;
    }
    // SetItem identifies the physical slot bound to the stock consumer.
    // The animation gate can change before ConsumeFromInventory runs.
    void Assign(uint64_t key,void* slot,uint64_t now) {
        const auto it=entries.find(key);
        if (it==entries.end()) return;
        auto& e=it->second;
        if (!e.Live(now) || e.slot!=slot) { entries.erase(it); return; }
        e.assigned=true;
    }
    void Debit(uint64_t key,uint64_t now) {
        const auto it=entries.find(key);
        if (it==entries.end()) return;
        auto& e=it->second;
        if (e.assigned && e.identity.grant && e.Live(now)) e.debited=true;
    }
    std::pair<uint64_t,uint32_t> Result(uint64_t key,bool active,bool reset,uint64_t now) {
        const auto it=entries.find(key);
        if (it==entries.end()) return {};
        const auto& e=it->second;
        if (reset || !e.Live(now)) { entries.erase(it); return {}; }
        if (!active || !e.debited || !e.detached) return {};
        const auto item=e.identity;
        entries.erase(it);
        return {item.id,item.grant};
    }
    void Cancel(uint64_t key) { entries.erase(key); }
    template<class F>
    void VisitSlots(F visit) const {
        for (const auto& [key,entry]:entries) visit(key,entry.slot,entry.identity);
    }
    void CheckGrant(uint64_t id,uint32_t grant) {
        std::erase_if(entries,[&](const auto& pair) {
            const auto& item=pair.second.identity;
            return item.id==id && (!grant || grant!=item.grant);
        });
    }
    bool Moving(void* slot,const HandInItem& sample,uint64_t now) {
        if (!sample.loose || sample.held) return false;
        for (auto& [key,entry]:entries) {
            if (entry.slot!=slot || !entry.identity.Same(sample) || !entry.Live(now)) continue;
            if (!entry.moving) { entry.emptyAt=now; entry.moving=true; }
            return true;
        }
        return false;
    }
    template<class Bound>
    void Retain(uint64_t now,Bound bound) {
        std::erase_if(entries,[&](const auto& pair) {
            const auto& e=pair.second;
            return !e.Live(now) || !bound(pair.first,e.identity.item);
        });
    }
    template<class Bound>
    void Observe(const Inventory& current,uint64_t now,Bound bound) {
        for (auto it=entries.begin();it!=entries.end();) {
            auto& e=it->second;
            auto sample=current.find(e.slot);
            bool cancel=!e.Live(now) || !bound(it->first,e.identity.item);
            if (!cancel && sample==current.end()) {
                // A failed scan is never submitted here. Require two complete
                // absences after debit, with no replacement at another slot.
                cancel=!e.debited;
                for (const auto& [slot,item]:current)
                    if (item.id==e.identity.id) { cancel=true; break; }
                if (!cancel && e.missing<2 && ++e.missing==2) e.detached=true;
            } else if (!cancel) {
                const auto& item=sample->second;
                e.missing=0;
                if (!e.identity.Same(item)) cancel=true;
                else if (item.held) cancel=e.moving || e.detached;
                else if (!item.loose) {
                    cancel=!e.debited;
                    e.detached=e.debited;
                    e.moving=false;
                } else e.detached=false;
            }
            if (cancel) it=entries.erase(it);
            else ++it;
        }
    }
    template<class Visit>
    void VisitItems(Visit visit) const {
        for (const auto& [key,entry]:entries) visit(entry.identity.id);
    }
    void Revoke(uint64_t id) {
        std::erase_if(entries,[&](const auto& p){return p.second.identity.id==id;});
    }
    void Clear() { entries.clear(); }
    auto Count() const { return entries.size(); }
};

// Do not retry native setters indefinitely. After a timeout the first
// readable edge becomes a local baseline, never a new network proposal.
struct HandInFeedback {
    uint64_t stamp=0,until=0;
    bool awaiting=false,failed=false;
    enum class Step { Send, Wait, Confirmed, Timeout };
    Step Project(uint64_t revision,bool matched,uint64_t now) {
        if (matched) { *this={}; return Step::Confirmed; }
        if (stamp!=revision || (!awaiting && !failed)) {
            *this={revision,now+6000,true,false};
            return Step::Send;
        }
        if (!failed && now<until) return Step::Wait;
        awaiting=false;
        failed=true;
        return Step::Timeout;
    }
    bool Baseline(bool value,bool& active,uint64_t now) {
        if (!awaiting && !failed) return false;
        if (value==active && !failed) { *this={}; return true; }
        if (awaiting && now<until) return true;
        // The deadline is cleared after the first readable baseline. A
        // subsequent transition is new native input and can be published.
        if (failed && !until && active!=value) { *this={}; return false; }
        active=value;
        awaiting=false;
        failed=true;
        until=0;
        return true;
    }
};

// Apply exclusive custody only to stock give-item actions. A credential used
// as permission remains available to both players for its normal checks.
struct HandInCandidates {
    bool managed=false;
    bool usable=false;
    bool contested=false;

    void Placed(bool inInventory, bool awarded) {
        managed=true;
        if (inInventory) {
            if (awarded) usable=true;
            else contested=true;
        }
    }
    void Unplaced(bool permissionCopy) {
        if (permissionCopy) {
            managed=true;
            contested=true;
        } else usable=true;
    }
    bool Allow() const { return !managed || (usable && !contested); }
};
}
