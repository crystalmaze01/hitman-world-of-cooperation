#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace coop {
// Only the game thread walks the SDK's current allocation list. Tokens are local
// lifetimes. Network keys continue to derive from the authored resource path.
class SceneBricks {
    struct Root {
        uint64_t resource;
        const void* slot;
        const void* blueprint;
        uint64_t token = 0;
    };
    std::vector<Root> current, observed;
    uint64_t serial = 0;
    bool retired = false;
    double addDeadline = -1.;

public:
    void Begin() { observed.clear(); }

    void Observe(uint64_t resource, const void* slot, const void* blueprint) {
        if (resource && resource != UINT64_MAX)
            observed.push_back({resource, slot, blueprint});
    }

    bool Finish() {
        std::sort(observed.begin(), observed.end(), [](const Root& a, const Root& b) {
            return a.resource < b.resource;
        });
        auto out = observed.begin();
        auto previous = current.begin();
        size_t retained = 0;
        bool changed = false;
        for (auto it = observed.begin(); it != observed.end();) {
            auto next = it + 1;
            while (next != observed.end() && next->resource == it->resource) ++next;
            // Aliased resource IDs cannot identify a unique path on the wire,
            // even when one of the two instances is still being constructed.
            if (next == it + 1 && it->slot && it->blueprint) {
                while (previous != current.end() && previous->resource < it->resource) ++previous;
                if (previous != current.end() && previous->resource == it->resource &&
                    previous->slot == it->slot && previous->blueprint == it->blueprint) {
                    it->token = previous->token;
                    ++retained;
                } else {
                    it->token = ++serial;
                    changed = true;
                }
                *out++ = *it;
            }
            it = next;
        }
        observed.erase(out, observed.end());
        changed |= observed.size() != current.size();
        retired = retained != current.size();
        current.swap(observed);
        return changed;
    }

    uint64_t Token(uint64_t resource) const {
        const auto it = std::lower_bound(current.begin(), current.end(), resource,
            [](const Root& root, uint64_t id) { return root.resource < id; });
        return it != current.end() && it->resource == resource ? it->token : 0;
    }

    // A retired allocation must disappear from the adapter before its next
    // use. Several newly ready roots can share one expensive blueprint walk.
    bool RefreshDue(bool changed, double now) {
        if (retired) { addDeadline=-1.; return true; }
        if (changed && addDeadline<0.) addDeadline=now+.2;
        if (addDeadline<0. || now<addDeadline) return false;
        addDeadline=-1.;
        return true;
    }
    bool Retired() const { return retired; }
    bool Empty() const { return current.empty(); }
    void Clear() { current.clear(); observed.clear(); retired=false; addDeadline=-1.; }
};
}
