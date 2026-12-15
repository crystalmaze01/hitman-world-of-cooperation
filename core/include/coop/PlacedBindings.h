#pragma once

#include <cstdint>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace coop {
// Both source types use the shipped wire key calculation. A directly placed
// item and a spawner can name the same item. Preserve the earlier authored path.
struct PlacementSource {
    uint64_t path,brick,order,nativeId;
    bool direct,spawner;
    const void* anchor=nullptr;
};
struct PlacementKey { uint64_t id=0,brick=0; const void* anchor=nullptr; };
struct PlacedIdentity {
    PlacementKey key;
    const void* model;
    uint64_t nativeId;
    PlacementKey AfterDetach(const void* currentModel,uint64_t currentId,const PlacementSource* anchor) const {
        return model==currentModel && nativeId==currentId && anchor && anchor->brick==key.brick &&
            anchor->anchor==key.anchor ? key : PlacementKey{};
    }
};
constexpr PlacementKey ResolvePlacement(const PlacementSource* direct,const PlacementSource* spawner,uint64_t nativeId) {
    if (direct && (!direct->direct || direct->nativeId!=nativeId)) direct=nullptr;
    if (spawner && !spawner->spawner) spawner=nullptr;
    const bool spawn=spawner && (!direct || spawner->order<=direct->order);
    const auto* source=spawn ? spawner : direct;
    if (!source) return {};
    const auto path=source->path, component=spawn ? nativeId : uint64_t{0x17E3};
    return {((path ^ (component+0x9E3779B97F4A7C15ull+(path<<6)+(path>>2)))*0x100000001B3ull)|1,source->brick,source->anchor};
}

// Inventory arrays compact on pickup. Compare the opaque slot to a current
// list entry before reading the entity. Only a moved row needs a linear scan.
template<class SlotAt>
std::optional<size_t> FindPlacedRow(const void* slot,size_t previous,size_t count,SlotAt at) {
    if (!slot) return {};
    if (previous<count && at(previous)==slot) return previous;
    for (size_t i=0;i<count;++i)
        if (i!=previous && at(i)==slot) return i;
    return {};
}

// One authored object domain on one machine. Slots are compared as identities;
// no game pointer or receipt is serialized. The mission journal owns the value.
class PlacedBindings {
    struct Binding {
        uint64_t brick;
        const void* slot;
        const void* model;
        uint64_t instance = 0;
    };
    struct Receipt {
        uint64_t observed = 0, applied = 0;
        uint32_t revision = 0;
    };
    std::map<uint64_t,Binding> live, building;
    std::map<uint64_t,Receipt> watched;
    std::set<uint64_t> pending;
    uint64_t serial = 0;

public:
    void Begin() { building.clear(); }
    void Observe(uint64_t id,uint64_t brick,const void* slot,const void* model=nullptr) {
        if (!id || !brick || !slot) return;
        auto [it,added]=building.try_emplace(id,Binding{brick,slot,model});
        if (!added && (it->second.brick!=brick || it->second.slot!=slot || it->second.model!=model))
            it->second.slot=nullptr; // ambiguous until the next complete observation
    }
    void Publish() {
        for (auto& [id,b]:building) {
            if (!b.slot) continue;
            const auto prior=live.find(id);
            if (prior!=live.end() && prior->second.brick==b.brick && prior->second.slot==b.slot && prior->second.model==b.model)
                b.instance=prior->second.instance;
            else {
                b.instance=++serial;
                const auto receipt=watched.find(id);
                if (receipt!=watched.end() && receipt->second.revision) pending.insert(id);
            }
        }
        live.swap(building);
        building.clear();
    }
    uint64_t Instance(uint64_t id) const {
        const auto it=live.find(id);
        return it==live.end() ? 0 : it->second.instance;
    }
    const void* Slot(uint64_t id) const {
        const auto it=live.find(id);
        return it==live.end() ? nullptr : it->second.slot;
    }
    bool Ambiguous(uint64_t id) const {
        const auto it=live.find(id);
        return it!=live.end() && !it->second.slot;
    }
    void ObserveLocal(uint64_t id) {
        if (const auto token=Instance(id); token && (watched.size()<4096 || watched.contains(id)))
            watched[id].observed=token;
    }
    bool OriginHere(uint64_t id) const {
        const auto token=Instance(id);
        const auto it=watched.find(id);
        return token && it!=watched.end() && it->second.observed==token;
    }
    // Called after host acceptance, including the initiator's acknowledgement.
    void Watch(uint64_t id,uint32_t revision) {
        auto& receipt=watched[id];
        if (receipt.revision!=revision) {
            receipt.revision=revision;
            receipt.applied=0;
        }
        const auto token=Instance(id);
        if (token && receipt.applied!=token) pending.insert(id);
    }
    bool Consume(uint64_t id,uint32_t revision) {
        const auto it=watched.find(id);
        const auto token=Instance(id);
        if (it==watched.end() || it->second.revision!=revision || !token || it->second.applied==token) return false;
        it->second.applied=token;
        pending.erase(id); // a synchronous scene change can enqueue the replacement
        return true;
    }
    void Invalidate(uint64_t id) {
        if (const auto it=watched.find(id);it!=watched.end())
            it->second.applied=it->second.observed=0;
    }
    bool Pending(uint64_t id) const { return pending.contains(id); }
    bool HasWatches() const { return !watched.empty(); }
    std::optional<uint64_t> Next() {
        if (pending.empty()) return std::nullopt;
        const auto id=*pending.begin();
        pending.erase(pending.begin());
        return id;
    }
    void ForgetJournal() { watched.clear(); pending.clear(); }
    void Clear() { ForgetJournal(); live.clear(); building.clear(); }
};

struct PlacedWorld {
    PlacedBindings items, doors;
    PlacedBindings& Domain(bool door) { return door ? doors : items; }
    void ForgetJournal() { items.ForgetJournal(); doors.ForgetJournal(); }
    void Clear() { items.Clear(); doors.Clear(); }
};
}
