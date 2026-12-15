#pragma once
#include "RecoveryPose.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string_view>

namespace coop::motion {
using namespace recovery;
using Bytes=std::vector<uint8_t>;
template<class T> inline T At(const Bytes& data,size_t off) {
    T v{};
    if (off<=data.size() && sizeof(T)<=data.size()-off) std::memcpy(&v,data.data()+off,sizeof(T));
    return v;
}

// Decode one bounded raw LZ4 resource block, never an entire package.
inline bool Unpack(const Bytes& in,Bytes& out,size_t expected) {
    if (!expected || expected>256*1024) return false;
    size_t i=0;
    out.clear(); out.reserve(expected);
    auto length=[&](size_t& n) {
        if (n==15) {
            uint8_t x;
            do {
                if (i>=in.size()) return false;
                x=in[i++]; n+=x;
                if (n>expected) return false;
            } while (x==255);
        }
        return true;
    };
    while (i<in.size()) {
        const auto token=in[i++];
        size_t count=token>>4;
        if (!length(count) || count>in.size()-i || count>expected-out.size()) return false;
        out.insert(out.end(),in.begin()+i,in.begin()+i+count); i+=count;
        if (i==in.size()) return out.size()==expected;
        if (in.size()-i<2) return false;
        const size_t back=in[i]+256u*in[i+1]; i+=2;
        if (!back || back>out.size()) return false;
        count=token&15;
        if (!length(count) || count+4>expected-out.size()) return false;
        for (size_t j=0;j<count+4;++j) { const auto v=out[out.size()-back]; out.push_back(v); }
    }
    return false;
}
struct Asset {
    uint64_t id;
    size_t size;
    uint32_t fingerprint;
    Bytes data{};
    bool Load(std::ifstream& f,uint64_t offset,uint32_t packed) {
        const auto n=packed&0x3fffffffu;
        if (!n || n>256*1024 || offset>0x7fffffffffffffffULL) return false;
        Bytes block(n);
        if (!f.seekg(static_cast<std::streamoff>(offset)) ||
            !f.read(reinterpret_cast<char*>(block.data()),n)) return false;
        constexpr uint8_t mask[]={0xdc,0x45,0xa6,0x9c,0xd3,0x72,0x4c,0xab};
        if (packed&0x80000000u) for(size_t i=0;i<n;++i) block[i]^=mask[i%8];
        if (!Unpack(block,data,size)) return false;
        uint32_t sum=2166136261u;
        for (auto v:data) sum=(sum^v)*16777619u;
        return sum==fingerprint;
    }
};

// Only the validated 117-joint biped MRTR and its 66-track MJBA layout.
// Sample rotations in rig space, then transfer limb directions to the
// runtime mesh. Bone indices from MRTR never index the 233-bone mesh.
struct Clip {
    using Frame=std::array<Vec3,117>;
    std::vector<Frame> frames;
    bool Decode(const Bytes& rig,const Bytes& take) {
        frames.clear();
        if (rig.size()!=6796 || take.size()<0x328 || At<uint32_t>(rig,128)!=117 ||
            At<uint32_t>(take,104)!=117 || At<uint32_t>(take,108)!=66 ||
            At<uint32_t>(take,120)!=260 || take[0x2ec]!=1) return false;
        const size_t n=At<uint32_t>(take,0x2c8), stat=At<uint16_t>(take,0x2dc);
        if (n<2 || n>400 || stat>66) return false;
        const size_t end=stat+(66-stat)*n;
        if (0x328+8*(end+132)>take.size()) return false;
        const auto quat=[&](size_t index) {
            const size_t p=0x328+8*index;
            auto f=[&](size_t j){return float(At<uint16_t>(take,p+j*2))/32767.5f-1.f;};
            return Normalize(Quat{f(0),f(1),f(2),f(3)});
        };
        std::array<int,117> parent{};
        std::array<Vec3,117> offsets{};
        std::array<Quat,117> rest{};
        for(int i=1;i<117;++i) {
            parent[i]=At<int32_t>(rig,0x90+i*4);
            offsets[i]=At<Vec3>(rig,0x270+i*16)*.01f;
            rest[i]=At<Quat>(rig,0x9c0+i*16);
            if (parent[i]<0 || parent[i]>=i || !(Length(offsets[i])<3.f)) return false;
        }
        std::vector<Frame> result(n);
        for(size_t t=0;t<n;++t) {
            auto q=rest;
            size_t fixed=0,moving=stat+t*(66-stat);
            for(size_t j=0;j<66;++j) {
                const auto bone=At<uint16_t>(take,0x16c+j*2);
                if (!bone || bone>=117 || At<uint16_t>(take,0x80+2*bone)!=j) return false;
                const auto flag=[&](int p){return (take[p+(j>>3)]>>(j%8))&1;};
                Quat v=quat(flag(0x2f0)?fixed++:moving++);
                if (flag(0x310)) v=Mul(quat(end+2*j+1),Mul(v,quat(end+2*j)));
                q[bone]=Normalize(v);
            }
            if (fixed!=stat) return false;
            auto& p=result[t];
            for(int i=1;i<117;++i) {
                const int k=parent[i];
                p[i]=p[k]+Turn(q[k],offsets[i]);
                q[i]=Normalize(Mul(q[k],q[i]));
                if (!(Length(p[i])<4.f)) return false;
            }
        }
        frames.swap(result);
        return true;
    }
    Frame Sample(float phase) const {
        Frame f{};
        if(frames.empty() || !std::isfinite(phase)) return f;
        const float u=std::clamp(phase,0.f,1.f)*float(frames.size()-1);
        const size_t i=static_cast<size_t>(u),j=std::min(i+1,frames.size()-1);
        for(size_t k=0;k<f.size();++k) f[k]=Lerp(frames[i][k],frames[j][k],u-float(i));
        return f;
    }
};

// Use the original upper-body rhythm without the clip's root, thigh or
// spine rotations. They describe a different actor in a different stance.
// A cancelled revive retraces the same contact instead of changing clips.
inline Gesture SampleGesture(const Clip& clip,float phase,bool helping,float envelope) {
    Gesture g{};
    if (clip.frames.empty() || !std::isfinite(phase) || !(envelope>0 && envelope<=1)) return g;
    const auto p=clip.Sample(phase);
    const auto up=(p[49]+p[74])*.5f-p[3];
    if (!(Length(up)>.25f && Length(up)<.85f)) return g;
    const float tilt=std::atan2(std::hypot(up.x,up.y),up.z);
    g.lean=std::clamp(tilt-(helping?1.14f:.85f),-.10f,.085f)*envelope;
    if (helping) for (int i=0;i<2;++i) {
        const int j=i?49:74;
        const auto v=p[j+2]-p[j];
        if (!(Length(v)>.12f && Length(v)<.85f)) continue;
        g.hands[i]=Vec3{std::clamp(v.x*.16f,-.04f,.04f),
                        std::clamp((v.y+.16f)*.2f,-.045f,.045f),
                        std::clamp((v.z+.43f)*.3f,-.04f,.04f)}*envelope;
    }
    return g;
}

// Read the bind pose and joint chains from the player's installed mesh.
// A match requires parent links and measured lengths, never just a bone count.
// Keep all accessory rotations from the live outfit.
struct Mesh {
    std::vector<int16_t> parents;
    std::vector<Vec3> offsets;
    Pose rest;
    std::array<Chain,2> arms{},legs{};
    std::array<int,2> toes{};
    int head=0;
    float bindError=0;
    // Evaluate only the two wrist chains. No allocations or full rig solve
    // per NPC. The anchor must also be confirmed by an observed close grip.
    bool Wrists(const Pose& p,std::array<Transform,2>& result) const {
        if (parents.size()!=p.rotations.size() || offsets.size()!=parents.size() || parents.size()<8)
            return false;
        for (int i=0;i<2;++i) {
            int j=arms[i].end;
            if (j<=1 || size_t(j)>=parents.size()) return false;
            Transform xf{{},p.rotations[j]};
            unsigned depth=0;
            while (j>0) {
                const int next=parents[j];
                if (next<0 || next>=j || ++depth>64) return false;
                const auto q=p.rotations[next];
                xf.pos=Turn(q,xf.pos+(j==1?p.pelvisPos:offsets[j]));
                xf.rot=Mul(q,xf.rot);
                j=next;
            }
            xf.pos=xf.pos+p.rootPos;
            if (!(Length(xf.pos)<3.f && std::abs(Dot(xf.rot,xf.rot)-1.f)<.03f)) return false;
            result[i]=xf;
        }
        return true;
    }
    bool Read(const Bytes& data) {
        const auto header=At<uint32_t>(data,0);
        const auto n=At<uint32_t>(data,header);
        const auto info=At<uint32_t>(data,header+8),pose=At<uint32_t>(data,header+12);
        if (header>=data.size() || (n!=231 && n!=233) ||
            info>data.size() || pose>data.size() || info+64*n>data.size() || pose+32*n>data.size()) return false;
        // Glacier stores inverse local rotations in BORG. Validate the
        // reconstructed joint centres against the independent inverse bind
        // matrices in this mesh before using any part of it for animation.
        const auto matrices=At<uint32_t>(data,header+16);
        if (matrices>data.size() || 48*n>data.size()-matrices) return false;
        Mesh result;
        std::vector<Transform> joints(n);
        for (uint32_t i=0;i<n;++i) {
            const size_t field=info+i*64;
            const auto parent=At<int32_t>(data,field+12);
            const auto q=At<Quat>(data,pose+32*i);
            const auto v=At<Vec3>(data,pose+32*i+16);
            if ((i && (parent<0 || parent>=int(i))) || !(Length(v)<3.f) || !(std::abs(Dot(q,q)-1)<.01f)) return false;
            result.parents.push_back(static_cast<int16_t>(parent));
            result.offsets.push_back(v);
            const auto local=Inv(Normalize(q));
            result.rest.rotations.push_back(local);
            const Transform parentFrame=i?joints[parent]:Transform{};
            joints[i]={parentFrame.pos+Turn(parentFrame.rot,v),Normalize(Mul(parentFrame.rot,local))};
            const size_t m=matrices+48*i;
            const auto origin=At<Vec3>(data,m+36);
            const Vec3 reference{-Dot(At<Vec3>(data,m),origin),-Dot(At<Vec3>(data,m+12),origin),
                                 -Dot(At<Vec3>(data,m+24),origin)};
            const auto error=Distance(joints[i].pos,reference);
            if (!(error<.002f)) return false;
            result.bindError=std::max(result.bindError,error);
            const auto text=reinterpret_cast<const char*>(data.data()+field+28);
            const auto end=std::find(text,text+34,'\0');
            const std::string_view name(text,end-text);
            if (name=="head") result.head=i;
            if (name.size()<3 || name[1]!='_' || (name[0]!='l' && name[0]!='r')) continue;
            const int s=name[0]=='l';
            const auto joint=name.substr(2);
            if (joint=="upperarm") result.arms[s].start=i;
            if (joint=="forearm") result.arms[s].mid=i;
            if (joint=="hand") result.arms[s].end=i;
            if (joint=="thigh") result.legs[s].start=i;
            if (joint=="calf") result.legs[s].mid=i;
            if (joint=="foot") result.legs[s].end=i;
            if (joint=="toe0") result.toes[s]=i;
        }
        if (!result.head || !result.toes[0] || !result.toes[1]) return false;
        for (auto pair:{result.arms,result.legs}) for (auto limb:pair)
            if (!limb.start || result.parents[limb.mid]!=limb.start || result.parents[limb.end]!=limb.mid) return false;
        result.rest.pelvisPos=result.offsets[1];
        *this=std::move(result);
        return true;
    }
    bool Fit(Rig& rig,Pose& start,const std::vector<int16_t>& live,const std::vector<Vec3>& measured) const {
        // The animator can publish the pose before publishing its hierarchy.
        // Accept an absent table only for a complete match on every main chain
        // (millimetres, not the normal tolerance for animated translations).
        // An explicitly conflicting table is never replaced by a guessed one.
        const bool pending=live.empty();
        const auto& layout=pending?parents:live;
        if (!head || layout.size()!=parents.size() || measured.size()!=layout.size() ||
            start.rotations.size()!=layout.size()) return false;
        Pose base=start;
        std::vector<bool> primary(layout.size());
        for (auto leaf:{head,toes[0],toes[1],arms[0].end,arms[1].end})
            for (int j=leaf;j>0;j=parents[j]) primary[j]=true;
        for (size_t j=1;j<layout.size();++j) {
            if (layout[j]<0 || size_t(layout[j])>=j || !(Length(measured[j])<3.f)) return false;
            if (!primary[j]) continue;
            if (layout[j]!=parents[j] || (j>1 && !(Distance(measured[j],offsets[j])<(pending?.003f:.045f)))) return false;
            base.rotations[j]=rest.rotations[j];
        }
        base.rotations[0]=rest.rotations[0];
        base.rootPos={}; base.pelvisPos=rest.pelvisPos;
        Rig matched;
        matched.parent=layout; matched.offsets=measured;
        matched.pos.resize(layout.size()); matched.world.resize(layout.size());
        matched.legs=legs; matched.arms=arms; matched.toes=toes; matched.head=head;
        matched.Place(base);
        if (!(matched.pos[head].z>1.45f && matched.pos[head].z<1.95f)) return false;
        for (auto leg:legs) if (!(matched.pos[leg.end].z>-.05f && matched.pos[leg.end].z<.24f)) return false;
        matched.ready=true;
        rig=std::move(matched);
        start=std::move(base);
        return true;
    }
};

// Transfer anatomical directions in component space. A track number in an
// animation is never used as a mesh index. Grounding is solved on the outfit.
inline bool Retarget(Rig& rig,const Clip::Frame& take,const Pose& base,Pose& dst,float yaw,Vec3 shift) {
    if (!rig.ready || !rig.head || !rig.arms[0].start || !rig.arms[1].start ||
        !rig.toes[0] || !rig.toes[1] || rig.parent.size()!=base.rotations.size()) return false;
    const auto turn=Yaw(yaw);
    auto dir=[&](int a,int b) {return Turn(turn,take[b]-take[a]);};
    const auto torso=dir(3,9);
    if (!(Length(torso)>.45f && Length(torso)<.85f)) return false;
    rig.Place(base);
    const auto up=rig.pos[rig.head]-rig.pos[1];
    const auto level=Swing(up,torso);
    const auto axis=torso*(1.f/Length(torso));
    auto transverse=[&](Vec3 v){return v-axis*Dot(axis,v);};
    const auto side=transverse(Turn(level,rig.pos[rig.arms[1].start]-rig.pos[rig.arms[0].start]));
    const auto target=transverse(dir(74,49));
    if (!(Length(side)>.18f && Length(target)>.18f)) return false;
    dst=base;
    rig.Orient(dst,1,Mul(Mul(Swing(side,target),level),rig.world[1]));
    rig.Place(dst);
    for (int i=0;i<2;++i) {
        const auto leg=rig.legs[i],arm=rig.arms[i];
        const int hip=i?101:106,shoulder=i?49:74;
        auto aim=[&](int j,int child,int source) {
            const auto desired=dir(source,source+1);
            if (!(Length(desired)>.04f && Length(desired)<.61f)) return false;
            const auto current=rig.pos[child]-rig.pos[j];
            rig.Orient(dst,j,Mul(Swing(current,desired),rig.world[j]));
            return true;
        };
        if (!aim(leg.start,leg.mid,hip) || !aim(leg.mid,leg.end,hip+1) ||
            !aim(leg.end,rig.toes[i],hip+2) || !aim(arm.start,arm.mid,shoulder) ||
            !aim(arm.mid,arm.end,shoulder+1)) return false;
    }
    rig.Place(dst);
    const float ground=rig.Floor();
    if (!(ground>-.5f && ground<1.3f)) return false;
    dst.pelvisPos=dst.pelvisPos+Turn(Inv(rig.world[0]),shift-Vec3{0,0,ground});
    return true;
}

// Infer the transform convention from the player's actual standing sample.
// The stock bind pose is only a reference. Check world-space head, knees and
// feet before authorising any transfer into a new outfit.
inline void Conjugate(Pose& p) {
    for (auto& q:p.rotations) q=Inv(q);
}
struct RecoveryBasis {
    bool inverse=true; // mesh convention until the animator supplies a standing frame
    float best=100;
    void Sample(Rig& r,Pose pose) {
        if (!r.ready || !r.head || r.parent.size()!=pose.rotations.size()) return;
        for (bool alt:{false,true}) {
            if (alt) Conjugate(pose);
            r.Place(pose);
            const auto head=r.pos[r.head];
            if (!(head.z>1.28f && head.z<2.1f && r.pos[1].z>.64f)) continue;
            float cost=std::abs(head.z-1.68f);
            for (auto leg:r.legs) {
                const auto foot=r.pos[leg.end],knee=r.pos[leg.mid];
                if (!(foot.z>-.12f && foot.z<.38f && knee.z>foot.z+.12f && knee.z<r.pos[1].z-.04f)) cost=100;
                cost+=std::abs(foot.z-.1f);
            }
            // The hips of a neutral pose can be nearly invariant under
            // conjugation. Check both wrist chains as well as the ankles.
            for (auto arm:r.arms) if (arm.end) {
                const auto wrist=r.pos[arm.end],shoulder=r.pos[arm.start];
                cost+=std::max(0.f,wrist.z-shoulder.z+.28f);
            }
            if (cost+.025f<best) { best=cost; inverse=alt; }
        }
    }
    void Convert(Pose& p) const { if (inverse) Conjugate(p); }
};

struct Library {
    Clip wake, rise, kneel, work;
    Mesh body,extended;
    bool Load(const std::filesystem::path& path) {
        std::ifstream f(path,std::ios::binary);
        Bytes head(25);
        if (!f.read(reinterpret_cast<char*>(head.data()),25) || At<uint32_t>(head,0)!=0x52504b32) return false;
        const auto count=At<uint32_t>(head,13);
        if (!count || count>1200000 || At<uint32_t>(head,17)!=count*20) return false;
        Bytes index(count*20);
        if (!f.read(reinterpret_cast<char*>(index.data()),index.size())) return false;
        Asset rig{0x00e71e841b0c2b05ULL,6796,0x6fc5e27b},
            help{0x00e4e8b4124c573bULL,52248,0xecb78e7f},
            up{0x0064368fe01c4620ULL,150408,0xb0657cf1};
        for(auto* a:{&rig,&help,&up}) {
            for(size_t k=0;k<index.size();k+=20) if(At<uint64_t>(index,k)==a->id) {
                if (!a->Load(f,At<uint64_t>(index,k+8),At<uint32_t>(index,k+16))) return false;
                break;
            }
            if (a->data.empty()) return false;
        }
        auto optional=[&](Asset a,auto read) {
            for (size_t k=0;k<index.size();k+=20) if (At<uint64_t>(index,k)==a.id) {
                f.clear();
                if (a.Load(f,At<uint64_t>(index,k+8),At<uint32_t>(index,k+16))) read(a.data);
                break;
            }
        };
        optional({0x004307C8964506D1ULL,25576,0x1bb22258},[&](auto& b){ kneel.Decode(rig.data,b); });
        optional({0x0061992F6C7FF771ULL,57720,0x781456ca},[&](auto& b){ work.Decode(rig.data,b); });
        optional({0x000F413E7EC5ADF2ULL,99472,0x6e89f0ee},[&](auto& b){ body.Read(b); });
        optional({0x00A5A0DAA8D375B4ULL,98512,0x49457cbc},[&](auto& b){ extended.Read(b); });
        return wake.Decode(rig.data,help.data) && rise.Decode(rig.data,up.data);
    }

    void Solve(Rig& rig,const Pose& start,const Pose& crouch,Pose& live,
               float down,float aid,float phase) const {
        if (start.rotations.size()!=live.rotations.size() || (down<=0 && aid<=0)) return;
        // A hit can interrupt a rescue. Never combine a helper's offset
        // and a patient's roll in the same frame.
        if (down>0) aid=0;
        if (!rig.ready || rig.parent.size()!=live.rotations.size()) {
            // Keep the unmodified game pose on an unverified skeleton.
            return;
        }
        const bool helping=aid>0;
        const float amount=helping?aid:down;
        const float envelope=helping?EaseRescue((aid-.55f)/.45f):4.f*down*(1.f-down);
        const auto g=SampleGesture(helping?wake:rise,helping?phase:1.f-down,helping,envelope);
        auto fitted=start;
        rig.Apply(fitted,crouch,down,aid,g);
        Pose native;
        if (helping && !kneel.frames.empty()) {
            // Decelerate into the kneel before transitioning to the work
            // take. Also play the reverse transition on cancellation.
            const float contact=EaseRescue((aid-.72f)/.28f);
            auto take=kneel.Sample(aid*(1.f+.35f*(1.f-aid)));
            if (contact>0 && !work.frames.empty()) {
                const auto working=work.Sample(std::clamp((phase-.22f)*.65f,0.f,.55f));
                for (size_t i=0;i<take.size();++i) take[i]=Lerp(take[i],working[i],contact);
            }
            const auto plant=EaseRescue(aid);
            if (Retarget(rig,take,start,native,rig.stance.yaw*plant,rig.stance.shift*plant)) {
                rig.Place(native);
                // Align both wrists towards the patient while preserving the
                // measured reach and the original motion of the working arms.
                for (int i=0;i<2;++i) {
                    const float sign=i?1.f:-1.f;
                    const auto facing=Yaw(rig.stance.yaw);
                    const auto goal=rig.pos[1]+Turn(facing,Vec3{sign*.16f,-.69f,-.12f}+g.hands[i]);
                    rig.Reach(native,rig.arms[i],goal,Turn(facing,{sign*.7f,.45f,-.25f}),.65f*contact);
                }
                fitted=std::move(native);
            }
        } else if (down>.55f && !rise.frames.empty() &&
            Retarget(rig,rise.frames.front(),start,native,-1.57079633f,{})) {
            // Only the grounded beginning of the get-up take. The following
            // roll was authored with root motion for a different scene.
            fitted=Lerp(fitted,native,EaseRescue((down-.55f)/.45f));
        }
        // Release to the game only near standing. Applying rotations to a
        // live crouch/hit reaction can fold the legs over the torso.
        const float lock=EaseRescue(amount/.32f);
        if (lock<1.f) fitted=Lerp(live,fitted,lock);
        rig.Place(fitted);
        const float floor=rig.Floor();
        if (!(floor>-.8f && floor<.8f)) return;
        if (floor<0) fitted.pelvisPos=fitted.pelvisPos+Turn(Inv(rig.world[0]),{0,0,-floor});
        // Reject anatomically impossible final holds even when a clip has
        // the expected number of joints. Intermediate transitions can vary.
        if (amount>.97f && rig.head && rig.legs[0].end && rig.legs[1].end) {
            const auto head=rig.pos[rig.head];
            for (auto leg:rig.legs) {
                const auto foot=rig.pos[leg.end];
                if (!(Distance(foot,head)>.52f && foot.z<(helping?head.z-.18f:.52f))) return;
            }
        }
        live=std::move(fitted);
    }
};
}
