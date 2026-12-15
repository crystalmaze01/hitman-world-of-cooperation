#pragma once
#include "Math.h"
#include <cstddef>
#include <deque>
#include <optional>
#include <type_traits>

namespace coop {

// One stream owns time. Other streams with the same sender (bones, camera,
// props) use the resulting timestamp even if their packets arrived later.
class PlaybackClock {
    struct Minimum { uint64_t ordinal; double offset; };
    std::deque<Minimum> minima;
    uint64_t ordinal=0;
    uint32_t previous=0;
    double stamp=0, measuredAt=0, sentAt=0, cadence=1./30., jitter=0;
    double cursor=0, renderAt=0, offset=0, delay, requested=0;
    bool started=false, priority=false, catching=false;
    void Measure(double arrival,std::size_t capacity);
public:
    explicit PlaybackClock(double seconds);
    std::optional<double> Receive(double arrival,uint32_t milliseconds,bool repair,std::size_t capacity);
    double Advance(double now,const std::vector<double>& corners);
    double Time() const { return cursor; }
    uint32_t LatestMs() const { return previous; }
    double Cadence() const { return cadence; }
    double Delay() const { return delay; }
    void Retarget(double seconds,bool urgent);
    double Wanted(double low,double high) const;
};

// Each sample stores when the approach to it should begin. A motionless NPC
// can wait indefinitely without a second copy of the preceding skeleton.
template<class T>
class TimedBuffer {
    struct Frame { double at,begin; T value; };
    std::deque<Frame> history;
    std::vector<double> corners;
    static constexpr double wrapSeconds=4294967.296;
    double initial,holdGap=0;
    std::size_t limit;
    PlaybackClock clock;
public:
    explicit TimedBuffer(double delay=.1,std::size_t capacity=64)
        : initial(delay),limit(std::max<std::size_t>(1,capacity)),clock(delay) {}

    void Push(double arrival,uint32_t ms,const T& value,bool repair=false) {
        const double cadence=clock.Cadence();
        const auto time=clock.Receive(arrival,ms,repair,limit);
        if (!time) return;
        double begin=history.empty() ? *time : history.back().at;
        if (holdGap>0 && *time-begin>holdGap) {
            double approach=std::max(1./60.,cadence);
            if constexpr (std::is_same_v<T,Transform>) {
                // A lost departure can make the first visible step much
                // longer than normal. Allow a short run-up within the same
                // segment, without sliding through the whole stationary gap.
                // Use a walking pace for a new departure. If already
                // moving, preserve the measured speed up to a jog. Even
                // at walking pace the window never exceeds half a gap.
                double speed=1.5;
                const auto& last=history.back();
                if (history.size()>=2) {
                    const auto& prior=history[history.size()-2];
                    const double dt=last.at-prior.at;
                    if (dt>0 && dt<=holdGap)
                        speed=std::clamp(Distance(last.value.pos,prior.value.pos)/dt,1.5,3.);
                }
                approach=std::max(approach,Distance(last.value.pos,value.pos)/speed);
            }
            begin=*time-std::min(.5*holdGap,approach);
        }
        if (repair && !history.empty()) corners.push_back(*time);
        history.push_back({*time,begin,value});
        if (history.size()>limit) history.pop_front();
        if (!corners.empty() && corners.front()<history.front().at)
            corners.erase(corners.begin(),std::lower_bound(corners.begin(),corners.end(),history.front().at));
    }

    // A compact update can overtake a regular one at the end of a
    // long gap. Fill the unplayed part of that gap, never re-time the
    // playback clock, the newest sample or an already visible transition.
    bool FillPoseGap(uint32_t ms,double playback,const Pose& pose) requires std::is_same_v<T,Pose> {
        if (history.size()<2 || limit<3 || holdGap<=0 || !std::isfinite(playback)) return false;
        const auto& last=history.back();
        const auto& left=history[history.size()-2];
        const auto lag=clock.LatestMs()-ms;
        if (!lag || lag>200 || last.at-left.at<=holdGap || pose.rotations.empty() ||
            pose.rotations.size()!=left.value.rotations.size() ||
            pose.rotations.size()!=last.value.rotations.size()) return false;
        const double at=last.at-.001*lag;
        const double cursor=last.at+std::remainder(playback-last.at,wrapSeconds);
        if (at-left.at<.0005 || at<=cursor || last.begin<cursor) return false;
        const double start=at-left.at>holdGap ?
            at-std::min(.5*holdGap,std::max(1./60.,clock.Cadence())) : left.at;
        // The old interval was holding, so preserve the current pose
        // and approach the inserted key from the existing playhead.
        if (at-cursor<1./60.) return false;
        history.insert(history.end()-1,Frame{at,std::max(start,cursor),pose});
        history.back().begin=at;
        if (history.size()>limit) history.pop_front();
        return true;
    }
    bool SampleAt(double seconds,T& result) const {
        if (history.empty() || !std::isfinite(seconds)) return false;
        const double latest=history.back().at;
        const double at=std::abs(seconds-latest)<wrapSeconds*.5 ? seconds :
            latest+std::remainder(seconds-latest,wrapSeconds);
        if (at>=latest || at<=history.front().at) {
            result=(at>=latest ? history.back() : history.front()).value;
            return true;
        }
        // Find the surrounding samples without walking an entire pose history.
        std::size_t left=0,right=history.size()-1;
        while (right-left>1) {
            const auto middle=left+(right-left)/2;
            if (history[middle].at<=at) left=middle;
            else right=middle;
        }
        const auto& a=history[left];
        const auto& b=history[right];
        if (at<=b.begin) result=a.value;
        else result=Lerp(a.value,b.value,float((at-b.begin)/(b.at-b.begin)));
        return true;
    }

    bool Sample(double now,T& result) {
        if (history.empty() || !std::isfinite(now)) return false;
        const auto at=clock.Advance(now,corners);
        if (!corners.empty() && at>=corners.front())
            corners.erase(corners.begin(),std::upper_bound(corners.begin(),corners.end(),at));
        return SampleAt(at,result);
    }
    void Clear() {
        history.clear();
        corners.clear();
        clock=PlaybackClock(initial);
    }
    void SetHoldGap(double seconds) { holdGap=std::isfinite(seconds) ? seconds : 0; }
    void Retarget(double seconds,bool urgent=false) { clock.Retarget(seconds,urgent); }
    double Wanted(double low,double high) const { return clock.Wanted(low,high); }
    double PlaybackTime() const { return clock.Time(); }
    double Delay() const { return clock.Delay(); }
    bool Empty() const { return history.empty(); }
};

using SnapshotBuffer=TimedBuffer<Transform>;
using PoseBuffer=TimedBuffer<Pose>;

// Compatibility interface for consumers of the original correction policy.
// The current route renderer uses the timeline above.
struct NpcCorrectionPolicy {
    float minDrift=.75f,snapDrift=6.f,localBubble=25.f,blendPerSecond=4.f;
    enum class Action { None, Blend, Snap };
    Action Decide(float drift,float distance) const;
    Transform Blend(const Transform& current,const Transform& target,float dt) const;
};
}