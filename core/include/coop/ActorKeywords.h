#pragma once
#include <cstdint>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <optional>

namespace coop::story {
// Engine keyword numbers and object pointers are local to one process.
// The actor path and the exact authored name are stable across load orders.
constexpr uint64_t KeywordToken(std::string_view name) {
    uint64_t hash=14695981039346656037ull;
    for (unsigned char c:name) hash=(hash^c)*1099511628211ull;
    return name.empty() ? 0 : hash;
}
constexpr uint64_t ActorKeywordKey(uint64_t actor,uint64_t token) {
    uint64_t v=(actor^0x9ca74eb45903b6d1ull)*0x9e3779b97f4a7c15ull;
    v=(v^(v>>29)^token)*0xbf58476d1ce4e5b9ull;
    return v^(v>>31);
}

// An authored candidate alone is not proof of a live role. Reject an
// unassigned performer and a proxy which already points at somebody else.
template<class T>
bool KeywordOwner(T actor,T object,T proxy,bool dynamic,T assigned) {
    const auto same=[&](T ref){return ref && (ref==actor || ref==object);};
    return actor && object && (dynamic ? same(assigned) && (!proxy || same(proxy)) : same(proxy));
}

// Build once per sample. A transient mismatch between the manager's two
// indexes must not turn a missing actor into a "remove" command.
struct KeywordSnapshot {
    KeywordSnapshot()=default;
    KeywordSnapshot(const KeywordSnapshot&)=delete;
    KeywordSnapshot& operator=(const KeywordSnapshot&)=delete;
    using Holder=const void*;
    struct Membership {
        std::string_view label;
        std::optional<int32_t> id;
        bool conflict=false;
        std::unordered_set<Holder> forward,reverse;
    };
    struct Observation { int32_t id; Holder holder; bool present; };
    std::unordered_map<uint64_t,Membership> byName;
    std::unordered_map<int32_t,Membership*> byId;
    void Want(uint64_t token,std::string_view label) {
        auto [it,added]=byName.try_emplace(token);
        if (added) it->second.label=label;
        else if (it->second.label!=label) it->second.conflict=true;
    }
    void Name(int32_t id,std::string_view label) {
        auto it=byName.find(KeywordToken(label));
        if (it==byName.end()) return;
        auto& m=it->second;
        if (m.label!=label || m.id || id<0) { m.conflict=true; return; }
        m.id=id;
        const auto [used,added]=byId.emplace(id,&m);
        if (!added) m.conflict=used->second->conflict=true;
    }
    void Member(int32_t id,Holder holder,bool reverse) {
        auto it=byId.find(id);
        if (it==byId.end() || !holder) return;
        (reverse ? it->second->reverse : it->second->forward).insert(holder);
    }
    std::optional<Observation> Read(uint64_t token,Holder wrapper,Holder object) const {
        auto it=byName.find(token);
        if (!wrapper || !object || it==byName.end()) return {};
        const auto& m=it->second;
        if (m.conflict || !m.id) return {};
        const bool a=m.forward.contains(wrapper),b=m.forward.contains(object);
        if (a!=m.reverse.contains(wrapper) || b!=m.reverse.contains(object) || (a && b && wrapper!=object)) return {};
        return Observation{*m.id,a ? wrapper : object,a || b};
    }
};

// A delegate may reject or reverse a write immediately. Never spin in the
// native callback. A new journal revision or actor incarnation gets a new budget.
struct KeywordDelivery {
    uint64_t instance=0;
    uint32_t revision=0;
    unsigned attempts=0;
    double next=0.;
    bool Due(uint64_t actor,uint32_t version,bool matched,double now) {
        if (!actor || !version || version<revision) return false;
        if (actor!=instance || version!=revision) *this={actor,version};
        if (matched) {
            if (now>=next+1.) attempts=0;
            return false;
        }
        if (attempts>=3 || now<next) return false;
        next=now+0.25*(1u<<attempts++);
        return true;
    }
};
}
