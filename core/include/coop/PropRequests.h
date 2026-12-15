#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace coop {
// An inventory ticket can be reused. A completion carries only an opaque
// slot, never a borrow on a game entity. Confirm its dynamic id from a
// fresh inventory publication before consuming the completion.
struct PropRequests {
    struct Completion { uint64_t visit; uint32_t ticket; void* slot; };
    struct Entry {
        uint64_t visit,owner,id;
        uint32_t ticket;
        double asked;
        std::string repository;
        void* slot=nullptr;
        size_t index=0;
        bool retired=false;
        double missing=-1;
        double hiddenAt=-1;
        bool cancelled=false;
        bool Match(const Completion& c,uint64_t dynamic) const {
            return c.slot && !slot && c.visit==visit && c.ticket==ticket && dynamic==id;
        }
    };
    static constexpr size_t Capacity=24;
    std::vector<Entry> requests;
    uint64_t selected=0;
    void Cancel() {
        for (auto& r:requests) r.retired=r.cancelled=true;
        selected=0;
    }
    void Reset() { requests.clear(); selected=0; }
    bool Admit(uint64_t visit,uint64_t owner,uint64_t id,uint32_t ticket,
               double now,std::string_view repository) {
        if (!visit || !owner || !id || repository.empty() || requests.size()>=Capacity || selected ||
            std::any_of(requests.begin(),requests.end(),[&](const auto& r){ return r.id==id; })) return false;
        selected=id;
        requests.push_back({visit,owner,id,ticket,now,std::string(repository)});
        return true;
    }
    // Never let an obsolete request delay a new selection. Keep the identity
    // of a retired request for late cleanup, without owning an SDK pointer.
    void Select(uint64_t visit,uint64_t owner,double now,std::string_view repository) {
        std::erase_if(requests,[&](Entry& r) {
            if (r.visit!=visit || r.owner!=owner || r.repository!=repository || now<r.asked ||
                (!r.slot && now-r.asked>=5.)) r.retired=true;
            if (r.retired && selected==r.id) selected=0;
            return r.visit!=visit || (r.retired && !r.slot && now-r.asked>=30.);
        });
    }
    // A renderer visibility edge is not an inventory removal. Only reuse
    // an already published proxy after a brief gap in the same visit.
    static constexpr double Grace=.85;
    bool Resume(uint64_t visit,uint64_t owner,double now,std::string_view repo) {
        if (selected || repo.empty()) return false;
        for (auto& r:requests) {
            if (!r.retired || r.cancelled || r.owner!=owner || r.visit!=visit || r.repository!=repo ||
                !r.slot || r.missing>=0 || r.hiddenAt<0 || now<r.hiddenAt || now-r.hiddenAt>=Grace) continue;
            selected=r.id; r.retired=false; r.hiddenAt=-1;
            return true;
        }
        return false;
    }
    void Bind(const Completion& c,uint64_t id,size_t index) {
        for (auto& r:requests) if (r.Match(c,id)) { r.slot=c.slot; r.index=index; break; }
    }
    void Forget(uint64_t id) {
        if (selected==id) selected=0;
        std::erase_if(requests,[&](const auto& r){return r.id==id;});
    }
    bool Owns(const void* slot,uint64_t id) const {
        return id && std::any_of(requests.begin(),requests.end(),[&](const auto& r){
            return r.id==id && (!slot || !r.slot || r.slot==slot);
        });
    }
};
}
