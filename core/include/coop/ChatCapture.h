#pragma once
#include <atomic>
#include <cstdint>

namespace coop::hub {
// Shared by game, input and render threads. Stop suppressing actions even if
// the renderer goes away with an outstanding request. No engine handles here.
class ChatCapture {
    std::atomic<uint64_t> until{0};
public:
    void Hold(uint64_t ms) { until.store(ms+1200); }
    void Finish(uint64_t ms) { until.store(ms+80); }
    void Clear() { until.store(0); }
    bool Blocks(uint64_t ms) const { return ms<until.load(); }
};

// Track physical keys while blocked, including a key pressed while typing.
// It must be released before its next press can be used in the world.
struct KeyEdge {
    bool held=false;
    bool Press(bool down,bool allowed) {
        const bool fire=allowed && down && !held;
        held=down;
        return fire;
    }
};
struct HoldGuard {
    bool suppressed=false;
    bool Allow(bool down,bool blocked) {
        suppressed=down && (blocked || suppressed);
        return down && !suppressed;
    }
};
}
