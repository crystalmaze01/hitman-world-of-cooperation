#pragma once
#include "coop/PartnerSound.h"
#include <mutex>
#include <array>

// Pin callbacks may run off the game thread. Pointer values are only identity
// tokens here. No cached entity is ever dereferenced, even on a model swap.
class PartnerAudio {
    using Profile=coop::sound::Profile;
    struct Sample {
        void* root=nullptr;
        Profile profile{};
        uint64_t touched=0;
    };
    std::mutex mutex;
    std::array<Sample,128> samples{};
    uint64_t serial=0;
    void* localGraph=nullptr;
    void* localRoot=nullptr;
    uint32_t localKey=0;
    bool observed=false;
    coop::sound::Cue out{};
public:
    coop::sound::Playback playback;
    Profile applied{};
    bool configured=false;
    bool reported=false;
    void Reset() {
        std::lock_guard lock(mutex);
        localGraph=localRoot=nullptr; localKey=0; observed=false; out={}; serial=0; samples={};
        playback={}; applied={}; configured=false; reported=false;
    }
    void Choice(void* root,unsigned channel,unsigned value,float filter=-1.f) {
        if(!root || channel>=coop::sound::Count) return;
        std::lock_guard lock(mutex);
        auto* s=&samples[0];
        for(auto& slot:samples) {
            if(slot.root==root) { s=&slot; break; }
            if(slot.touched<s->touched) s=&slot;
        }
        if(s->root!=root) *s={root};
        s->touched=++serial;
        auto update=[&](Profile& p){
            if(value) p.Set(channel,value);
            p.Filter(channel,filter);
        };
        update(s->profile);
        if(root==localRoot && out.key && out.phase!='E') update(out.profile);
    }
    void ObserveLocal(void* graph,uint32_t key,bool start,void* root=nullptr,Profile live={}) {
        std::lock_guard lock(mutex);
        localGraph=graph; localRoot=root; localKey=key;
        if(root) for(const auto& slot:samples) if(slot.root==root) {
            // Live selector state wins. Observed Wwise inputs also cover
            // audio graphs whose nested blueprint isn't exposed by the SDK.
            for(unsigned i=0;i<coop::sound::Count;++i)
                if(!live.Get(i)) live.Set(i,slot.profile.Get(i));
            for(unsigned i=0;i<2;++i)
                if(!live.filters[i] && live.Get(i+coop::sound::Low)==slot.profile.Get(i+coop::sound::Low))
                    live.filters[i]=slot.profile.filters[i];
            break;
        }
        observed=true;
        out={key,start?'B':'H',live};
    }
    void ObserveSoundPin(void* graph,bool start) {
        std::lock_guard lock(mutex);
        if(!graph || graph!=localGraph || !localKey) return;
        out.key=localKey;
        out.phase=start?'B':(out.phase=='B' || out.phase=='S' || (observed && out.phase=='H'))?'S':'E';
    }
    coop::sound::Cue Take(bool* gameplay=nullptr) {
        std::lock_guard lock(mutex);
        if(gameplay) *gameplay=observed;
        observed=false;
        const auto v=out;
        out.key=0; out.phase='E';
        return v;
    }
};
