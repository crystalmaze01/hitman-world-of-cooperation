#pragma once
#include <atomic>
#include <cstdint>

namespace coop {
// One stamp covers both scene identity and playing intervals. The level
// notification may arrive on a loader thread and never touches SDK objects.
class CameraAccess {
    static constexpr uint64_t Playing=1, Bound=2, Live=Playing|Bound;
    std::atomic<uint64_t> state{Playing}; // SDK may already be in play at attach
    void Change(uint64_t bit,bool enabled) {
        auto old=state.load();
        do {
            if (bool(old&bit)==enabled) return;
        } while (!state.compare_exchange_weak(old,((old+4)&~bit)|(enabled?bit:0)));
    }
public:
    void Phase(bool playing) { Change(Playing,playing); }
    void Bind() { Change(Bound,true); }
    void Retire() { Change(Bound,false); }
    uint64_t Capture() const {
        const auto value=state.load();
        return (value&Live)==Live ? value : 0;
    }
    bool Accepts(uint64_t stamp) const { return stamp && stamp==Capture(); }
};
}
