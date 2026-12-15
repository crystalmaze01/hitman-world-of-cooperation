#pragma once
#include <cstdint>
#include <string>

namespace coop {
// Windows FILETIME ticks. File access is optional and can be delayed or
// disabled. It is evidence only during a native load, never an instruction
// to load a save. Count reads even for slots without a valid sidecar.
struct SaveSelection {
    std::string readSlot;
    bool ambiguous=false;
    void Observe(const std::string& slot,uint64_t access,uint64_t modified,
                 uint64_t previous,uint64_t transition,uint64_t now) {
        constexpr uint64_t second=10000000;
        if (!transition || now<transition || access>now || access<=modified ||
            access<=previous || (access<transition && transition-access>5*second)) return;
        if (!readSlot.empty() && readSlot!=slot) ambiguous=true;
        else readSlot=slot;
    }
    bool Exact(const std::string& slot) const {
        return !ambiguous && !readSlot.empty() && readSlot==slot;
    }
    bool CanUsePosition() const { return readSlot.empty() && !ambiguous; }
};

inline bool RebuiltMission(bool sameScene,bool fullUnload,bool nativeSave) {
    return sameScene && !fullUnload && !nativeSave;
}
}
