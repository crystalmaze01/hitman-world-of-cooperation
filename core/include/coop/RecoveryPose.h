#pragma once
#include "Rescue.h"
#include <array>
#include <vector>

namespace coop::recovery {
inline Quat Mul(Quat a,Quat b) {
    return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y, a.w*b.y+a.y*b.w+a.z*b.x-a.x*b.z,
            a.w*b.z+a.z*b.w+a.x*b.y-a.y*b.x, a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline Quat Inv(Quat q) { return {-q.x,-q.y,-q.z,q.w}; }
inline Vec3 Turn(Quat q,Vec3 v) {
    const auto p=Mul(Mul(q,{v.x,v.y,v.z,0}),Inv(q));
    return {p.x,p.y,p.z};
}
inline Quat Swing(Vec3 a,Vec3 b) {
    const float product=Length(a)*Length(b);
    if (!(product>.00001f)) return {};
    Quat q={a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,product+Dot(a,b)};
    if (Dot(q,q)<1.e-9f) q=std::fabs(a.z)<std::fabs(a.x)?Quat{-a.y,a.x,0,0}:Quat{0,-a.z,a.y,0};
    return Normalize(q);
}
struct Chain { int start=0, mid=0, end=0; };
inline Quat Pitch(float a) { return {std::sin(a*.5f),0,0,std::cos(a*.5f)}; }
inline Quat Yaw(float a) { return {0,0,std::sin(a*.5f),std::cos(a*.5f)}; }
struct Stance { float yaw=0; Vec3 shift{}; };
// Align the helper to the side of the torso, even when they approach
// from the head or feet. This is visual only. Never teleport the player.
inline Stance Beside(const Transform& helper,const Transform& fallen) {
    const auto local=Turn(Inv(fallen.rot),helper.pos-fallen.pos);
    // The head rolls towards +X. Stay beside the upper torso even on an
    // approach from the feet. The front knee needs room for a bent leg.
    const float side=local.y<-.035f ? -1.f : 1.f;
    const auto center=Vec3{.39f,-.025f,0};
    const auto anchor=Vec3{std::clamp(local.x,.30f,.46f),center.y+side*.88f,0};
    const auto relative=Mul(Inv(helper.rot),fallen.rot);
    auto shift=Turn(relative,anchor-local);
    shift.z=0;
    shift=shift*std::min(1.f,1.65f/std::max(.001f,Length(shift)));
    const auto d=Turn(relative,center-local)-shift;
    return {std::atan2(d.x,-d.y),shift};
}

// Keep one world-space mark through the hold. Camera turns and native
// locomotion can otherwise rotate a local-space offset right through the patient.
struct AssistanceMark {
    bool active=false;
    Vec3 point{},forward{};
    float previousYaw=0;
    Stance Follow(const Transform& helper,const Transform& fallen) {
        if (!active) {
            const auto start=Beside(helper,fallen);
            point=helper.pos+Turn(helper.rot,start.shift);
            forward=Turn(Mul(helper.rot,Yaw(start.yaw)),{0,-1,0});
            previousYaw=start.yaw;
            active=true;
        }
        auto shift=Turn(Inv(helper.rot),point-helper.pos);
        shift.z=0;
        shift=shift*std::min(1.f,1.68f/std::max(.001f,Length(shift)));
        const auto d=Turn(Inv(helper.rot),forward);
        const float yaw=std::atan2(d.x,-d.y);
        previousYaw+=std::remainder(yaw-previousYaw,6.2831853f);
        return {previousYaw,shift};
    }
};

// Lock a single anatomical contact during one continuous drag. Positions
// are measured in the same frame on the sending PC, before interpolation.
struct PropAnchor {
    Transform grip{};
    int wrist=-1;
    // Learn the actual pivot relative to the closest hand, not a prescribed
    // offset. Reject an unbound distant sample. Short displacements then
    // follow the *interpolated* wrist including its rotation.
    bool Resolve(const std::array<Transform,2>& hands,Transform& model) {
        const float d0=Distance(model.pos,hands[0].pos), d1=Distance(model.pos,hands[1].pos);
        const int nearest=d0<d1?0:1;
        if (std::min(d0,d1)<.25f) {
            if (wrist<0 || Distance(model.pos,hands[wrist].pos)>.32f) wrist=nearest;
            const auto inv=Inv(hands[wrist].rot);
            grip={Turn(inv,model.pos-hands[wrist].pos),Mul(inv,model.rot)};
            return true;
        }
        if (wrist<0) return std::min(d0,d1)<.36f;
        const auto& hand=hands[wrist];
        const auto corrected=hand.pos+Turn(hand.rot,grip.pos);
        const auto error=Distance(model.pos,corrected);
        if (!(error<1.6f)) { wrist=-1; return false; }
        if (error>.16f) model={corrected,Normalize(Mul(hand.rot,grip.rot))};
        return true;
    }
};

struct Grip {
    int hand=-1, joint=-1;
    void Reset() { *this={}; }
    Vec3 Align(const std::array<Vec3,2>& hands,const std::array<Vec3,6>& points) {
        if (hand<0) {
            float best=.38f;
            for(int i=0;i<2;++i) for(int j=0;j<6;++j) {
                const float d=Distance(hands[i],points[j]);
                if (d<best) { best=d;hand=i;joint=j; }
            }
        }
        if (hand<0) return {};
        const auto delta=hands[hand]-points[joint];
        const float gap=Length(delta);
        if (!(gap<.65f)) { Reset(); return {}; }
        // Keep a small palm clearance and never move the root by a long
        // lever if a blended pose temporarily disagrees with the contact.
        return delta*std::clamp((gap-.028f)/std::max(.001f,gap),0.f,.97f);
    }
};
// Estimate momentum from the moving pelvis, even when the actor root
// is stationary throughout a paired animation. Ignore scene jumps.
struct ReleaseMotion {
    double at=-1;
    Vec3 point{}, velocity{};
    void Sample(double now,Vec3 p) {
        const float dt=float(now-at);
        if (at>=0 && dt>=0 && dt<.003f) return;
        const Vec3 delta=p-point;
        if (at<0 || !(dt>.002f && dt<.2f && Length(delta)<.85f)) velocity={};
        else {
            auto v=delta*(1.f/dt);
            v.z=0;
            const float speed=Length(v);
            if (speed>2.5f) v=v*(2.5f/speed);
            velocity=Lerp(velocity,v,1.f-std::exp(-dt/.085f));
        }
        at=now; point=p;
    }
    Vec3 Consume(double now) {
        if (at<0 || now-at<.06 || now-at>.40) return {};
        at=-1;
        return velocity;
    }
};
inline bool ShowFall(double elapsed,float drop,bool stored) {
    return !stored && elapsed>=0 && elapsed<3.25 && drop<6.f;
}

// Only small, bounded movement from the source clips enters the fitted pose.
// Never transfer a second pelvis rotation or leg chain onto a kneeling actor.
struct Gesture {
    float lean=0;
    std::array<Vec3,2> hands{};
};

struct Rig {
    std::vector<Vec3> offsets;
    std::vector<int16_t> parent;
    std::array<Chain,2> legs{},arms{};
    std::array<int,2> toes{};
    std::vector<Quat> world;
    std::vector<Vec3> pos;
    int head=0;
    bool ready=false;
    void Place(const Pose& p) {
        world[0]=Normalize(p.rotations[0]); pos[0]=p.rootPos;
        for (size_t i=1;i<parent.size();++i) {
            const auto j=parent[i];
            world[i]=Normalize(Mul(world[j],p.rotations[i]));
            pos[i]=pos[j]+Turn(world[j],i==1?p.pelvisPos:offsets[i]);
        }
    }
    bool Bind(const Pose& pose,const std::vector<int16_t>& parents,const std::vector<Vec3>& translations) {
        ready=false; head=0; legs={}; arms={}; toes={}; stance={};
        if (parents.size()!=pose.rotations.size() || translations.size()!=parents.size() ||
            parents.size()<8 || parents.size()>512 || parents[1]!=0) return false;
        for (size_t i=1;i<parents.size();++i)
            if (parents[i]<0 || size_t(parents[i])>=i || !(Length(translations[i])<3.f)) return false;
        parent=parents; offsets=translations; world.resize(parent.size()); pos.resize(parent.size());
        Place(pose);
        if (!(pos[1].z>.35f && pos[1].z<1.5f)) return false;
        // Identify paired limb chains from measured joints on this rig, not fixed indices.
        for (int k=3;k<int(parent.size());++k) {
            const int j=parent[k],i=j>0?parent[j]:-1;
            if (i<2) continue;
            const auto start=pos[i]-pos[1];
            const float a=Length(offsets[j]), b=Length(offsets[k]);
            const size_t side=start.x>0;
            if (std::fabs(start.x)<.035f) continue;
            if (Length(start)<.24f && a>.29f && a<.58f && b>.27f && b<.58f && !legs[side].start)
                legs[side]={i,j,k};
            if (start.z>.24f && start.z<.73f && std::fabs(start.x)>.10f && std::fabs(start.x)<.38f &&
                a>.19f && a<.40f && b>.17f && b<.39f && !arms[side].start)
                arms[side]={i,j,k};
        }
        if (!legs[0].start || !legs[1].start) return false;
        // Reject accessory/twist chains that share a joint or sit on top
        // of an unrelated limb. Partial arm matches must never be posed.
        if (!arms[0].start || !arms[1].start) arms={};
        std::array<bool,512> seen{};
        for (auto pair:{legs,arms}) for (auto chain:pair) if (chain.start) {
            for (int joint:{chain.start,chain.mid,chain.end}) {
                if (seen[joint]) return false;
                seen[joint]=true;
            }
        }
        for (auto pair:{legs,arms}) for (auto chain:pair) if (chain.start)
            for (int j=parent[chain.start];j>0;j=parent[j]) if (seen[j]) return false;
        for (int i=0;i<2;++i) {
            const int foot=legs[i].end;
            for (int k=foot+1;k<int(parent.size());++k) if (parent[k]==foot &&
                Length(offsets[k])>.09f && Length(offsets[k])<.26f &&
                (!toes[i] || Length(offsets[k])>Length(offsets[toes[i]]))) toes[i]=k;
        }
        // Find the central head joint above the shoulders. Exclude every
        // limb descendant, including fingers, sleeves and held props.
        if (arms[0].start) {
            const auto shoulders=(pos[arms[0].start]+pos[arms[1].start])*.5f;
            float best=.17f;
            for (int i=2;i<int(parent.size());++i) {
                int j=i;
                while (j>1 && !seen[j]) j=parent[j];
                if (j!=1) continue;
                const auto d=pos[i]-shoulders;
                if (d.z<.09f || d.z>.30f || std::fabs(d.x)>.095f) continue;
                const float error=Length(d-Vec3{0,-.025f,.18f});
                if (error<best) { best=error; head=i; }
            }
        }
        return ready=true;
    }
    // Prefer a quiet, upright sample from this skeleton over the flinch,
    // turn or last stride during which a rescue started.
    float RestError(const Pose& p) {
        if (!ready || p.rotations.size()!=parent.size() || !arms[0].start) return 100.f;
        Place(p);
        if (pos[1].z<.72f || pos[1].z>1.23f || Length(p.rootPos)>.22f) return 100.f;
        float cost=0;
        for (auto leg:legs) {
            const auto v=pos[leg.end]-pos[leg.start];
            if (v.z>-.65f || pos[leg.end].z>.21f || pos[leg.end].z<.01f) return 100.f;
            cost+=std::fabs(v.x)+std::fabs(v.y);
        }
        for (auto arm:arms) {
            const auto v=pos[arm.end]-pos[arm.start];
            if (v.z>-.32f) return 100.f;
            cost+=.5f*(std::fabs(v.x)+std::fabs(v.y));
        }
        const auto center=(pos[arms[0].start]+pos[arms[1].start])*.5f-pos[1];
        return cost+2*(std::fabs(center.x)+std::fabs(center.y));
    }
    // Build both segments in the same anatomical plane. The distal joint
    // inherits the bend, but never a new, independently chosen twist axis.
    void Orient(Pose& p,int i,Quat q) {
        world[i]=Normalize(q);
        p.rotations[i]=Normalize(Mul(Inv(world[parent[i]]),world[i]));
    }
    void Fold(Pose& p,Chain limb,Quat frame,float upper,float lower,float tip,bool wrist=false) {
        const auto u=limb.start, v=limb.mid, w=limb.end;
        const auto a=Normalize(Mul(Swing(pos[v]-pos[u],{0,0,-1}),world[u]));
        const auto b=Normalize(Mul(Swing(pos[w]-pos[v],{0,0,-1}),world[v]));
        const auto end=wrist ? Mul(b,Mul(Inv(world[v]),world[w])) : world[w];
        Orient(p,u,Mul(frame,Mul(Pitch(upper),a)));
        Orient(p,v,Mul(frame,Mul(Pitch(lower),b)));
        Orient(p,w,Mul(frame,Mul(Pitch(tip),end)));
    }
    // Two-bone reach in component space. Keep the elbow outside the torso,
    // preserve both measured lengths and blend out before getting back up.
    void Reach(Pose& p,Chain arm,Vec3 goal,Vec3 pole,float weight) {
        if (!arm.start || weight<=0) return;
        const int u=arm.start,v=arm.mid,w=arm.end;
        const Vec3 upper=pos[v]-pos[u],lower=pos[w]-pos[v],delta=goal-pos[u];
        const float a=Length(upper),b=Length(lower),len=Length(delta);
        if (!(len>.001f && a>.1f && b>.1f)) return;
        const auto axis=delta*(1.f/len);
        const float d=std::clamp(len,std::fabs(a-b)+.025f,a+b-.009f);
        const float x=(a*a-b*b+d*d)/(2*d);
        const auto perp=pole-axis*Dot(pole,axis);
        if (Length(perp)<.01f) return;
        const auto elbow=axis*x+perp*(std::sqrt(std::max(0.f,a*a-x*x))/Length(perp));
        const auto up=Mul(Swing(upper,elbow),world[u]);
        const auto fore=Mul(Swing(lower,axis*d-elbow),world[v]);
        const auto parentRot=world[parent[u]];
        p.rotations[u]=Nlerp(p.rotations[u],Normalize(Mul(Inv(parentRot),up)),weight);
        p.rotations[v]=Nlerp(p.rotations[v],Normalize(Mul(Inv(up),fore)),weight);
    }
    Stance stance{};
    // Measure the final pose, including IK and any crossfade back to
    // locomotion. A tilted neck can be well below the torso axis.
    float Floor() const {
        float z=pos[1].z-.12f;
        for (auto c:legs)
            z=std::min({z,pos[c.start].z-.115f,pos[c.mid].z-.09f,pos[c.end].z-.085f});
        for (int toe:toes) if (toe) z=std::min(z,pos[toe].z-.025f);
        for (auto c:arms) if (c.start)
            z=std::min({z,pos[c.start].z-.105f,pos[c.mid].z-.069f,pos[c.end].z-.055f});
        if (head) z=std::min(z,pos[head].z-.125f);
        else if (arms[0].start) {
            const auto top=(pos[arms[0].start]+pos[arms[1].start])*.5f;
            z=std::min(z,top.z+.36f*(top.z-pos[1].z)-.135f);
        }
        return z;
    }
    void Apply(Pose& pose,const Pose& crouch,float down,float assist,const Gesture& gesture={}) {
        if (pose.rotations.size()<2 || (down<=0 && assist<=0)) return;
        const float kneel=EaseRescue(down/.54f), roll=EaseRescue((down-.34f)/.66f);
        const float aid=EaseRescue(assist);
        const float plant=EaseRescue(assist/.86f);
        const float flex=std::max(kneel,EaseRescue(assist/.84f));
        if (!ready || parent.size()!=pose.rotations.size()) {
            // Missing rig: retain the player's own crouch throughout the fall.
            if (pose.rotations.size()==crouch.rotations.size()) {
                for (size_t i=1;i<pose.rotations.size();++i) pose.rotations[i]=Nlerp(pose.rotations[i],crouch.rotations[i],flex);
                pose.pelvisPos=Lerp(pose.pelvisPos,crouch.pelvisPos,flex);
            }
            // A pelvis-only roll on an unknown hierarchy could drive the
            // unbent arms and legs into the ground. Keep the matched crouch.
            return;
        }
        const Pose source=pose;
        Place(source);
        const float rollAngle=1.54f*roll;
        const Quat side={0,std::sin(.5f*rollAngle),0,std::cos(.5f*rollAngle)};
        const auto frame=side;
        // All four limbs roll together. The previous world-space pole could
        // cross the hip-ankle line mid-roll and flip a joint through the body.
        const float lean=std::lerp(.37f+.405f*aid,.09f,roll)+gesture.lean;
        // Correct a sideways idle lean before rolling. Keep the neck and
        // shoulder line from following the last stagger into the ground.
        Quat level{};
        if (arms[0].start) {
            const auto torso=(pos[arms[0].start]+pos[arms[1].start])*.5f-pos[1];
            level=Swing(torso,{0,0,1});
        }
        const auto delta=Mul(frame,Mul(Pitch(lean),level));
        const auto hip=Mul(delta,world[1]);
        const auto root=world[0];
        for (int i=0;i<2;++i) {
            const float thigh=std::lerp(i?-.38f:-1.39f,i?-.52f:-.85f,roll);
            const float shin=std::lerp(i?1.745f:.49f,i?.24f:.37f,roll);
            // Let the upper leg settle toward the floor rather than holding
            // both legs parallel in the air. The lower leg stays beneath it.
            const float legRoll=rollAngle-(i?.045f:.28f)*roll*roll;
            const Quat legFrame={0,std::sin(.5f*legRoll),0,std::cos(.5f*legRoll)};
            Fold(pose,legs[i],legFrame,thigh,shin,std::lerp(i?1.57f:0.f,.20f,roll));
            if (arms[i].start) {
                const float arm=std::lerp(-.35f-.18f*aid,i?-.64f:-.41f,roll);
                const float wrist=std::lerp(-1.19f+.41f*aid,i?-2.34f:-2.52f,roll);
                Fold(pose,arms[i],frame,arm,wrist,wrist,true);
            }
        }
        // Rebase each upper limb onto the new torso. Only its parent changed.
        pose.rotations[1]=Normalize(Mul(Inv(root),hip));
        for (const auto& pair:{legs,arms}) for (const auto& limb:pair) if (limb.start) {
            const int j=limb.start;
            const auto originalParent=world[parent[j]];
            pose.rotations[j]=Normalize(Mul(Inv(Mul(delta,originalParent)),world[j]));
        }
        for (size_t i=1;i<pose.rotations.size();++i)
            pose.rotations[i]=Nlerp(source.rotations[i],pose.rotations[i],flex);
        const auto body=Mul(root,pose.rotations[1]);
        const auto facing=Yaw(stance.yaw*plant);
        pose.rotations[1]=Normalize(Mul(Inv(root),Mul(facing,body)));
        Place(pose);
        const auto reach=EaseRescue((assist-.64f)/.36f);
        if (reach>0 && arms[0].start && arms[1].start) {
            for (int i=0;i<2;++i) {
                const float sign=i?1.f:-1.f;
                const auto contact=pos[1]+Turn(facing,{sign*.145f,i?-.70f:-.66f,i?-.035f:-.095f})+Turn(facing,gesture.hands[i]);
                Reach(pose,arms[i],contact,Turn(facing,{sign*.7f,.48f,-.23f}),reach);
            }
        }
        if (reach>0) Place(pose);
        const auto shift=stance.shift*plant+Vec3{.06f*roll,.035f*kneel,-Floor()*EaseRescue(flex*4)};
        pose.pelvisPos=pose.pelvisPos+Turn(Inv(root),shift);
    }
};
}
