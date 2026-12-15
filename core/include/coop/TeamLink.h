#pragma once
#include "Math.h"
#include <cstdint>
#include <string_view>

namespace coop::team {
// The binding is sampled on the game thread. No OS key repeat or sticky
// modifier state. Losing focus cancels the gesture through physical release.
enum class Choice : uint8_t { Closed, Selecting, Focus, Danger, Hold, Confirm, Assist };
struct Link {
    static constexpr uint64_t HoldMs=235;
    static constexpr unsigned Up=1, Left=2, Right=4, Down=8;
    bool held=false, armed=false;
    uint64_t started=0;
    unsigned previous=0;
    Choice visible=Choice::Closed;
    Choice Step(uint64_t ms,bool allowed,bool pressed,unsigned arrows,bool cancel=false) {
        const unsigned edge=arrows & ~previous;
        previous=arrows;
        const bool start=pressed && !held;
        held=pressed;
        if (!allowed || cancel || (armed && ms<started)) {
            armed=false;
            return visible=Choice::Closed;
        }
        if (start) { armed=true; started=ms; }
        if (!armed) return Choice::Closed;
        if (edge || (arrows && (arrows & (arrows-1)))) {
            switch(arrows) {
            case Up: visible=Choice::Danger; break;
            case Left: visible=Choice::Hold; break;
            case Right: visible=Choice::Confirm; break;
            case Down: visible=Choice::Assist; break;
            default: visible=Choice::Selecting; break;
            }
        }
        if (visible==Choice::Closed && ms-started>=HoldMs) visible=Choice::Selecting;
        if (pressed) return Choice::Closed;
        armed=false;
        const Choice result=visible;
        visible=Choice::Closed;
        return result==Choice::Closed ? Choice::Focus : result==Choice::Selecting ? Choice::Closed : result;
    }
};

// A single transient status per participant. The receiver translates it
// independently of the sender. Never run arbitrary text as an action.
enum class Status : int { Confirm, Hold, Assist, Approach, Count };
inline constexpr std::string_view Tokens[]={"ack","hold","assist","meet"};
static_assert(sizeof(Tokens)/sizeof(*Tokens)==int(Status::Count));
inline int Read(std::string_view text) {
    for (int i=0;i<int(Status::Count);++i) if (Tokens[i]==text) return i;
    return -1;
}
inline bool Active(int value,double age) {
    return value>=0 && value<int(Status::Count) && age>=0 && age<(value==int(Status::Confirm)?3.:8.);
}

// The SDK exposes a local permission, not the native prompt target. Never
// take it away if another live character could be the target. An over-shoulder
// camera can select the actor to either side even when the partner is closer.
class RailSelection {
    Vec3 origin{},forward{};
    bool InReach(Vec3 pos) const {
        const auto d=pos-origin;
        const auto along=d.x*forward.x+d.y*forward.y;
        const auto across=std::abs(d.x*forward.y-d.y*forward.x);
        return std::abs(d.z)<=1.f && along>.03f && along<=2.25f &&
               across<=.42f+.40f*along && across<=1.05f;
    }
public:
    bool selected=false;
    void Begin(Vec3 at,Vec3 facing,Vec3 other) {
        origin=at;
        forward=facing;
        const auto length=forward.x*forward.x+forward.y*forward.y;
        selected=length>.8f && length<1.2f && InReach(other);
    }
    // Evaluate the visible stand-in, including local interpolation and offsets.
    // The engine cannot interact with a packet position.
    void BeginLive(Vec3 at,Vec3 facing,const Vec3* live,Vec3 sent) {
        Begin(at,facing,live?*live:sent);
    }
    void Consider(Vec3 npc) {
        if (selected && InReach(npc)) selected=false;
    }
};
}
