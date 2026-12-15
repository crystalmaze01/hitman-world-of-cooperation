#pragma once
#include <cstdint>
#include <optional>

namespace coop::story {
// Merge native one-hot markers for one actor. Two brick changes in one poll
// do not carry ordering. Only an observed input can distinguish that case.
class VariationSample {
public:
    using Choice = std::optional<uint64_t>;
    struct Marker {
        Choice previous, current;
    };

    // A missing bit is an incomplete reading, not an observed cancellation.
    void Add(Choice current, Choice& previous) {
        if (!current) { unreadable = true; return; }
        if (*current) Merge(initial, *current);
        if (previous && previous != current) Merge(changed, *current);
        previous = current;
    }

    // Treat all bricks bound to one actor as a single observation. If one
    // brick is missing, keep the others' edges for the next complete poll.
    void Stage(Choice current, Marker& marker) {
        marker.current = marker.previous;
        Add(current, marker.current);
        if (!current) marker.current.reset();
    }

    void Commit(Marker& marker, bool newInput) const {
        // An explicit native signal supersedes the older baseline, even
        // during a gap. A returning old bit must not override that signal.
        if (!unreadable || newInput) marker.previous = marker.current;
    }

    Choice Resolve(Choice observed, bool newInput) const {
        if (newInput) return observed;
        if (unreadable) return {};
        if (changed) return changed;
        return observed ? observed : initial;
    }

private:
    static void Merge(Choice& result, uint64_t value) {
        if (!result) result = value;
        else if (*result != value) result = 0;
    }
    Choice initial, changed;
    bool unreadable = false;
};
}
