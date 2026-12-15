#pragma once
#include <charconv>
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace coop::sound {
// Compact per-event copy of the Wwise selectors. A zero means unavailable.
// These are bounded audio choices, never entity IDs, resource names or pin IDs.
enum Channel : unsigned { Head, Tail, Family, Class, Mode, Special, Location, Low, High, Count };
struct Profile {
    static constexpr std::array<unsigned,Count> limits{4,4,5,5,2,5,2,5,5};
    uint32_t choices=0;
    std::array<uint32_t,2> filters{};
    bool operator==(const Profile&) const =default;
    unsigned Get(unsigned i) const { return i<Count ? ((choices>>(3*i))&7u) : 0; }
    void Set(unsigned i,unsigned v) {
        if(i<Count && v<=limits[i]) choices=(choices&~(7u<<(3*i)))|(v<<(3*i));
    }
    void Filter(unsigned i,float v) {
        if((i==Low || i==High) && std::isfinite(v) && v>=0 && v<=24000)
            filters[i-Low]=1u+uint32_t(std::lround(double(v)*1000.));
    }
    bool Valid() const {
        if(choices>>(3*Count) || filters[0]>24000001 || filters[1]>24000001) return false;
        for(unsigned i=0;i<Count;++i) if(Get(i)>limits[i]) return false;
        return true;
    }
};
struct Cue {
    uint32_t key=0;
    char phase='B';
    Profile profile{};
    std::string Text() const {
        auto s=std::string(1,phase)+std::to_string(key);
        if(phase!='E' && profile!=Profile{})
            s+="~"+std::to_string(profile.choices)+"~"+std::to_string(profile.filters[0])+"~"+std::to_string(profile.filters[1]);
        return s;
    }
    static Cue Parse(std::string_view text) {
        if(text.size()<2 || text.size()>40 ||
           (text[0]!='B' && text[0]!='H' && text[0]!='E' && text[0]!='S')) return {};
        Cue c; c.phase=text[0];
        auto cur=text.data()+1;
        const auto end=text.data()+text.size();
        auto number=[&](uint32_t& v) {
            const auto r=std::from_chars(cur,end,v);
            if(r.ec!=std::errc{} || r.ptr-cur>10) return false;
            cur=r.ptr; return true;
        };
        if(!number(c.key) || !c.key) return {};
        if(cur==end) return c; // Fix 3 item-only event
        if(c.phase=='E') return {};
        for(auto p:{&c.profile.choices,&c.profile.filters[0],&c.profile.filters[1]})
            if(cur==end || *cur++!='~' || !number(*p)) return {};
        return cur==end && c.profile.Valid()?c:Cue{};
    }
};

struct Timeline {
    bool known=false;
    uint32_t last=0, previous=0, endedKey=0;
    bool hasPrevious=false;
    Cue Receive(std::string_view payload,uint32_t clock) {
        const auto sep=payload.find('/');
        if (!sep || sep==std::string_view::npos || sep>10) return {};
        uint32_t stamp=0;
        auto r=std::from_chars(payload.data(),payload.data()+sep,stamp);
        if(r.ec!=std::errc{} || r.ptr!=payload.data()+sep) return {};
        const auto cue=Cue::Parse(payload.substr(sep+1));
        const auto age=static_cast<int32_t>(clock-stamp);
        if(!cue.key || age< -350 || age>220) return {};
        if(known && static_cast<int32_t>(stamp-last)<=0) {
            // The end packet can overtake a short onset. Recover it once,
            // without restarting a loop or accepting a duplicate onset.
            if(cue.phase!='B' || endedKey!=cue.key || stamp==last || last-stamp>85 ||
                (hasPrevious && static_cast<int32_t>(stamp-previous)<=0)) return {};
            endedKey=0;
            return {cue.key,'S',cue.profile};
        }
        hasPrevious=known; previous=last;
        endedKey=cue.phase=='E'?cue.key:0;
        known=true; last=stamp;
        return cue;
    }
};

// A flash is a one-shot visual, even for an ongoing audio loop. It has
// no gameplay side effects. Wait briefly for the matching streamed model.
struct FlashQueue {
    uint32_t key=0;
    double expires=0;
    void Push(const Cue& c,double now) {
        if (c.key && c.phase!='E') { key=c.key; expires=now+.22; }
    }
    bool Take(uint32_t model,double now) {
        if (now>expires) key=0;
        if (!key || key!=model) return false;
        key=0;
        return true;
    }
};

struct Playback {
    uint32_t active=0, pending=0;
    double start=0, stop=0, expires=0;
    bool shortCue=false;
    Profile pendingProfile{},activeProfile{};
    void Push(Cue cue,double now) {
        if(!cue.key) return;
        if(cue.phase=='E') {
            if(active==cue.key) stop=std::max(start+.055,now);
            if(pending==cue.key) shortCue=true;
        } else if(cue.phase=='H' && active==cue.key && now<stop && activeProfile==cue.profile) {
            stop=now+.24;
        } else {
            pending=cue.key; pendingProfile=cue.profile; expires=now+.22; shortCue=cue.phase=='S';
        }
    }
    // Reacquire the current cosmetic entity every frame. During a swap the
    // cue can get there before the visual, but cannot play on the old one.
    template<class Emit>
    void Tick(double now,uint32_t displayed,Emit emit) {
        if (pending && now>expires) pending=0;
        if (active && (active!=displayed || now>=stop || pending==displayed)) {
            emit(false);
            active=0;
        }
        if (!pending || pending!=displayed) return;
        if (emit(true)) {
            active=pending; activeProfile=pendingProfile; start=now;
            stop=now+(shortCue?.065:.24);
            pending=0;
        }
    }
};
}
