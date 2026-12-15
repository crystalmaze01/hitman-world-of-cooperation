#pragma once
#include <cstdint>
#include <unordered_map>

namespace coop {
// Game thread only. A transient empty owner between selection and the stock
// inventory callback is not a drop. Claims are scoped to one device attempt.
// The clocks are the same monotonic milliseconds used by the action hook.
class ItemUseClaims {
    enum class Phase { Selecting, Published, Kept };
    struct Claim {
        uint64_t device, ticket, until;
        Phase phase=Phase::Selecting;
        bool tracked=false;
    };
    std::unordered_multimap<uint64_t,Claim> claims;
    auto Find(uint64_t item,uint64_t device) {
        auto [it,end]=claims.equal_range(item);
        for (;it!=end;++it) if (it->second.device==device) return it;
        return claims.end();
    }
public:
    enum class Recovery { None, Kept, RestoreTracking };
    void Reserve(uint64_t item,uint64_t device,uint64_t ticket,uint64_t until) {
        if (!item || !device) return;
        const auto it=Find(item,device);
        if (it==claims.end()) claims.emplace(item,Claim{device,ticket,until});
        else if (!ticket || ticket!=it->second.ticket) it->second={device,ticket,until};
    }
    void Publish(uint64_t item,uint64_t device,uint64_t ticket,bool tracked,uint64_t now) {
        const auto it=Find(item,device);
        if (it==claims.end() || it->second.ticket!=ticket || it->second.phase!=Phase::Selecting) return;
        it->second={device,ticket,now+2000,Phase::Published,tracked};
    }
    Recovery Keep(uint64_t item,uint64_t device,uint64_t ticket,uint64_t at) {
        const auto it=Find(item,device);
        if (it==claims.end() || !ticket || it->second.ticket!=ticket ||
            it->second.phase==Phase::Kept || at>it->second.until) return Recovery::None;
        const bool tracked=it->second.tracked;
        // A positive owner observation ends this guard immediately. Otherwise
        // tolerate a short empty-owner transition even if the scan was delayed.
        it->second={device,ticket,at+250,Phase::Kept};
        return tracked ? Recovery::RestoreTracking : Recovery::Kept;
    }
    void ObserveOwned(uint64_t item) {
        auto [it,end]=claims.equal_range(item);
        while (it!=end) {
            if (it->second.phase==Phase::Kept) it=claims.erase(it);
            else ++it;
        }
    }
    void Release(uint64_t item,uint64_t device,uint64_t ticket) {
        auto it=Find(item,device);
        if (it!=claims.end() && it->second.ticket==ticket) claims.erase(it);
    }
    void Expire(uint64_t now) {
        std::erase_if(claims,[&](const auto& pair){return pair.second.until<=now;});
    }
    bool Contains(uint64_t item) const { return claims.contains(item); }
    template<class Retained>
    void RetainSelections(Retained retained) {
        std::erase_if(claims,[&](const auto& pair) {
            return pair.second.phase==Phase::Selecting && !retained(pair.second.device);
        });
    }
    void Clear() { claims.clear(); }
};
}