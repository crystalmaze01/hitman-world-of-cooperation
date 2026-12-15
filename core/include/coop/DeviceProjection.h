#pragma once
#include <optional>

namespace coop {

enum class ProjectionResult {
    Dispatched, Confirmed, AwaitingEntity, AwaitingFeedback, Unconfirmed, Unobservable, Conflict, AwaitingBinding, AwaitingDependency
};

// Native feedback may lag an input. Inspect it again at most three times.
// A missing entity has a separate lifetime and does not consume this budget.
constexpr unsigned kDeviceFeedbackRetries = 3;

// The stock container has three separate native conditions. Its two Bool
// setters and its actual value entities have different authored IDs.
struct StorageConditions {
    std::optional<bool> occupied, full, room;
    struct Writes { bool occupied,full,room; };
    Writes Changes(bool wantedOccupied,bool wantedFull) const {
        return {occupied!=wantedOccupied,full!=wantedFull,room!=!wantedFull};
    }
    ProjectionResult Result(bool wantedOccupied,bool wantedFull) const {
        if (!occupied || !full || !room) return ProjectionResult::Unobservable;
        const auto w=Changes(wantedOccupied,wantedFull);
        return (w.occupied || w.full || w.room) ? ProjectionResult::AwaitingFeedback : ProjectionResult::Confirmed;
    }
};

// The camera exposes "intact", while the recorder exposes "erased".
constexpr ProjectionResult SecurityProjection(bool recorder, bool applied, bool observed,
                                              std::optional<bool> feedback) {
    if (observed || (feedback && *feedback==recorder)) return ProjectionResult::Confirmed;
    if (!applied) return ProjectionResult::Dispatched;
    return feedback ? ProjectionResult::AwaitingFeedback : ProjectionResult::Unobservable;
}

}
