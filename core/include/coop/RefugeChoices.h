#pragma once
#include "DeviceProjection.h"
#include <cstdint>
#include <unordered_map>

namespace coop {
// Only verified, locally bound destinations restrict safe rooms. Multiple VIPs
// may share a faction or a room. Transit nodes never enter this collection.
class RefugeChoices {
    struct Choice { int32_t faction; uint64_t room; };
    std::unordered_map<uint64_t,Choice> byController;
public:
    struct Vip { int32_t faction; bool evacuating; };
    struct Room { int32_t faction; bool safe,known,enabled; };
    struct Selection { ProjectionResult status; bool changed; };
    Selection Select(uint64_t controller,uint64_t room,std::optional<Vip> vip,std::optional<Room> node) {
        auto result=ProjectionResult::Confirmed;
        if (room) {
            if (!vip || !node || vip->faction<=0 || node->faction<=0) result=ProjectionResult::AwaitingBinding;
            else if (!node->safe || node->faction!=vip->faction) result=ProjectionResult::Conflict;
            else if (!node->known || !node->enabled || !vip->evacuating) result=ProjectionResult::AwaitingDependency;
        }
        const bool available=room && result==ProjectionResult::Confirmed;
        return {result,Set(controller,available ? vip->faction : 0,available ? room : 0)};
    }
private:
    bool Set(uint64_t controller,int32_t faction,uint64_t room) {
        if (!room) return byController.erase(controller)!=0;
        auto [it,inserted]=byController.try_emplace(controller,Choice{faction,room});
        if (!inserted && it->second.faction==faction && it->second.room==room) return false;
        it->second={faction,room};
        return true;
    }
public:
    bool Masks(int32_t faction,uint64_t room) const {
        bool selected=false;
        for (const auto& entry:byController) {
            if (entry.second.faction!=faction) continue;
            if (entry.second.room==room) return false;
            selected=true;
        }
        return selected;
    }
    template<class StillBound> void Retain(StillBound valid) {
        std::erase_if(byController,[&](const auto& entry){
            return !valid(entry.first,entry.second.room,entry.second.faction);
        });
    }
    bool Empty() const { return byController.empty(); }
    void Clear() { byController.clear(); }
};
}
