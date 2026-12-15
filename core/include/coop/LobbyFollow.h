#pragma once
#include "Protocol.h"
#include <mutex>
#include <string>

namespace coop {
// One intent per host mission on a connected guest. No game-owned pointers.
// Never dispatch a network-supplied path, brick list, menu action or script.
class LobbyFollow {
    std::mutex guard;
    uint64_t page=0;
    uint32_t epoch=0;
    std::string id;
    double since=0;
    bool issued=false,reported=false;
public:
    enum class Notice { None, Armed, Manual };
    Notice Update(double now,bool guest,bool enabled,bool lobby,uint64_t scope,uint32_t version,
                  const SceneDesc& host) {
        std::lock_guard lock(guard);
        if (!guest || !enabled || !version || host.Empty()) {
            epoch=0; page=0; id.clear(); issued=reported=false;
            return Notice::None;
        }
        if (epoch!=version) { epoch=version; id.clear(); page=0; issued=reported=false; }
        // Already started a mission manually, or left it. Do not bounce
        // someone back into a contract after they deliberately exited.
        if (!lobby) { page=0; issued=true; reported=true; return Notice::None; }
        // An early description can lack a contract or be superseded
        // before any action runs. Do not retain the old id or restart the
        // timeout every frame. A stale page cannot inherit a pending action.
        if (!issued && page!=scope) {
            since=now; page=scope; id.clear(); reported=false;
        }
        if (!issued && !id.empty() && id!=host.contract) id.clear();
        if (!issued && !reported && page && id.empty() && now-since<12. &&
            SceneDesc::ValidId(host.contract)) {
            id=host.contract;
            return Notice::Armed;
        }
        if (!reported && now-since>=12.) {
            reported=true; page=0; issued=true;
            return Notice::Manual;
        }
        return Notice::None;
    }
    void Retire() {
        std::lock_guard lock(guard);
        // A real scene load consumes this intent even if the next status
        // update still describes the menu that started it.
        if (epoch) issued=reported=true;
        page=0;
        id.clear();
    }
    std::string Take(uint64_t scope,double now) {
        std::lock_guard lock(guard);
        if (!page || page!=scope || issued || id.empty() || now<since || now-since>=12.) return {};
        issued=true; page=0; since=now;
        return id;
    }
};
}
