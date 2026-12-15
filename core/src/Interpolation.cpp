#include "coop/Interpolation.h"

namespace coop {

PlaybackClock::PlaybackClock(double seconds)
    : delay(std::isfinite(seconds) && seconds>=0 ? seconds : .1) {}

void PlaybackClock::Measure(double arrival,std::size_t capacity) {
    // A monotonic queue gives the fastest delivery in the last N actual
    // packets in O(1) amortized work, including ties and window expiry.
    const double sample=arrival-stamp;
    ++ordinal;
    while (!minima.empty() && ordinal-minima.front().ordinal>=capacity) minima.pop_front();
    while (!minima.empty() && minima.back().offset>=sample) minima.pop_back();
    minima.push_back({ordinal,sample});
    if (ordinal>1) {
        const double age=std::max(0.,arrival-measuredAt);
        jitter=std::max(jitter*std::exp(-age/6.),std::min(1.,sample-minima.front().offset));
        const double interval=stamp-sentAt;
        if (interval>0 && interval<1.) cadence+=.1*(interval-cadence);
    }
    measuredAt=arrival;
    sentAt=stamp;
}

std::optional<double> PlaybackClock::Receive(double arrival,uint32_t milliseconds,bool repair,std::size_t capacity) {
    if (!std::isfinite(arrival)) return std::nullopt;
    const uint32_t elapsed=milliseconds-previous;
    if (ordinal && (!elapsed || elapsed>=0x80000000u)) return std::nullopt;
    stamp+=double(elapsed)/1000.;
    previous=milliseconds;
    // A recovered waypoint shares its successor's arrival and must not
    // raise the latency estimate. The first point still needs a clock base.
    if (!repair || !ordinal) Measure(arrival,capacity);
    return stamp;
}

void PlaybackClock::Retarget(double seconds,bool urgent) {
    if (!std::isfinite(seconds) || seconds<0) return;
    requested=seconds;
    priority=urgent;
    if (urgent && !started) delay=std::min(delay,requested);
}

double PlaybackClock::Wanted(double low,double high) const {
    return std::clamp(cadence+jitter+.012,low,std::max(low,high));
}

double PlaybackClock::Advance(double now,const std::vector<double>& corners) {
    if (minima.empty() || !std::isfinite(now) || (started && now<=renderAt)) return cursor;
    const double dt=started ? now-renderAt : 0.;
    auto approach=[dt](double from,double to,double speed) {
        const double step=speed*dt;
        return from+std::clamp(to-from,-step,step);
    };
    const double fastest=minima.front().offset;
    offset=started ? approach(offset,fastest,.1) : fastest;
    if (requested>0) delay=approach(delay,requested,priority && requested<delay ? .60 : .05);
    const double ideal=now-offset-delay;
    double next=ideal;
    if (catching && ideal-cursor<.45) next=std::min(ideal,cursor+1.6*dt);
    catching=next<ideal;
    // Multiple missing turns can arrive together. Visit one per frame.
    // Once a stall exceeds the recovery window, prefer the fresh route.
    for (double corner:corners) {
        if (corner>next) break;
        if (next-corner>=.35) continue;
        next=corner;
        catching=true;
        break;
    }
    cursor=next;
    renderAt=now;
    started=true;
    return cursor;
}

NpcCorrectionPolicy::Action NpcCorrectionPolicy::Decide(float drift,float distance) const {
    if (!(std::isfinite(drift) && std::isfinite(distance) && drift>=minDrift && distance>=localBubble))
        return Action::None;
    return drift<snapDrift ? Action::Blend : Action::Snap;
}

Transform NpcCorrectionPolicy::Blend(const Transform& current,const Transform& target,float dt) const {
    if (!(dt>0 && std::isfinite(dt) && std::isfinite(blendPerSecond) && blendPerSecond>0)) return current;
    const float fraction=blendPerSecond*dt;
    return fraction>=1.f ? target : Lerp(current,target,fraction);
}
}