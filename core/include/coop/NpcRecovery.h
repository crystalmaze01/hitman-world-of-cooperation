#pragma once
#include "Protocol.h"
#include <algorithm>
#include <array>
#include <optional>
#include <unordered_map>
#include <utility>

namespace coop {
// A 12 Hz clock should fire every five 60 Hz ticks, even when the frame
// clock accumulated small rounding errors. Do not repay a hitch with bursts.
inline bool PoseRoundDue(double now,double interval,double& due) {
    if (now+1.e-6<due) return false;
    due=now+interval-std::clamp(now-due,0.,std::max(0.,interval*.25));
    return true;
}

// Only per-rig feedback can distinguish a quiet skeleton from a
// run of lost updates while the rest of the peer is still responsive.
// Times are owner-local send times, not the peer's clock or ACK time.
struct PoseDelivery {
    struct Sample { uint64_t token=0; double time=0.; };
    std::array<Sample,5> history{};
    unsigned head=0;
    double confirmed=-100.,nextOffer=0.;
    void Sent(uint64_t token,double now) {
        history[head]={token,now};
        head=(head+1)%history.size();
    }
    template<class Ack> void Observe(Ack ack) {
        for (auto& sample:history) {
            if (sample.token && (sample.time<=confirmed || ack(sample.token))) {
                confirmed=std::max(confirmed,sample.time);
                sample.token=0;
            }
        }
    }
    bool Due(double now,double last) const {
        return now>=nextOffer && confirmed>=0. && now-confirmed>=.25 && now-last>=.04 && now-last<.20;
    }
    void Offered(double now) { nextOffer=now+.2; }
};

// One bounded refresh request per reporting interval, even if a crowded
// area returns all its actors at once. No queues survive a scene change.
struct NpcRefreshBudget {
    double resetAt=0.;
    size_t accepted=0;
    bool Take(double now) {
        if (now>=resetAt) { accepted=0; resetAt=now+.25; }
        if (accepted>=MsgNpcResample::Limit) return false;
        ++accepted;
        return true;
    }
};

// A short outage can swallow the first full skeleton and its replacement.
// Use the normal per-actor cooldown and shared budget. Never keep sending
// full poses indefinitely on evidence from unrelated packets.
struct PoseRefresh {
    double repairUntil=0, nextRepair=0;
    uint64_t seedReceipt=0;
    uint8_t retries=0;
    static constexpr uint8_t Limit=2;
    bool Request(double now,NpcRefreshBudget& budget) {
        if (now<nextRepair || now<repairUntil || !budget.Take(now)) return false;
        retries=0;
        seedReceipt=0;
        repairUntil=now+1.;
        nextRepair=now+.35;
        return true;
    }
    void Observe(double now,double sentAt,bool acknowledged,bool gap,NpcRefreshBudget& budget) {
        if (!seedReceipt) return;
        if (acknowledged || now-sentAt>.65) {
            seedReceipt=0;
            return;
        }
        if (!gap || retries>=Limit || now<nextRepair || now<repairUntil || !budget.Take(now)) return;
        ++retries;
        seedReceipt=0;
        repairUntil=now+.4;
        nextRepair=now+.35;
    }
    void Published(uint64_t receipt,double now,bool needs) {
        const bool repair=now<repairUntil;
        if (!repair) retries=0;
        seedReceipt=(needs || repair) && retries<Limit ? receipt : 0;
        repairUntil=0;
    }
};

// A transport ACK may precede the first usable position. Retain at most
// one full skeleton and its latest independently decodable update per
// actor. Neither creates authority or movement. The immutable reference
// cannot be renewed by a delta. Compare clocks only within a single peer.
class EarlyNpcPoses {
public:
    static constexpr size_t Limit=64;
    static constexpr uint32_t WindowMs=450;
    // The usual full-pose interval is two seconds. Stop regardless of
    // update cadence so an actor without positions cannot occupy a slot forever.
    static constexpr uint32_t MaxBaseMs=2000;
    struct Sample {
        MsgNpcPose pose;
        double received;
        std::optional<MsgNpcPose> update;
        double updated=0.;
        bool referenceExpired=false;
        const MsgNpcPose& Latest() const { return update ? *update : pose; }
    };
    bool Follow(MsgNpcPose&& frame,double now) {
        if (frame.full || !frame.baseAgeMs || frame.baseAgeMs>MaxBaseMs ||
            frame.changed.size()!=(frame.boneCount+7u)/8u) return false;
        const auto it=pending.find(frame.id);
        if (it==pending.end()) return false;
        auto& sample=it->second;
        const auto& base=sample.pose;
        // Each update must be recent in both clock domains and name the
        // original full frame, never a delta against another delta.
        const auto step=frame.timeMs-sample.Latest().timeMs;
        if (!step || step>WindowMs || Expired(sample,now) ||
            frame.timeMs-frame.baseAgeMs!=base.timeMs ||
            base.epoch!=frame.epoch || base.generation!=frame.generation ||
            base.segment!=frame.segment || base.boneCount!=frame.boneCount) return false;
        sample.update=std::move(frame);
        sample.updated=now;
        return true;
    }
    bool Empty() const { return pending.empty(); }
    void Clear() { pending.clear(); nextPrune=0.; }
    void Prune(double now) {
        if (pending.empty() || now<nextPrune) return;
        std::erase_if(pending,[now](const auto& pair){ return Expired(pair.second,now); });
        nextPrune=now+.2;
    }
    void Forget(uint64_t id) { if (!pending.empty()) pending.erase(id); }
    // Ownership generations are monotonic within a scene. Only a
    // timely continuation from the host can retain pre-grant samples.
    void OnGrant(const NpcOwnership& change,uint32_t epoch,double now,double lifetime,bool allow) {
        if (pending.empty()) return;
        const auto it=pending.find(change.id);
        if (it==pending.end()) return;
        const auto& sample=it->second;
        if (!allow || !change.continuing || change.owner!=NpcOwner_Host ||
            sample.pose.epoch!=epoch || sample.pose.generation!=change.generation ||
            now<sample.received || now-sample.received>lifetime)
            pending.erase(it);
    }
    bool Offer(MsgNpcPose&& pose,double now) {
        if (!pose.id || !pose.full || !pose.boneCount || pose.boneCount>kMaxPoseBones ||
            pose.rotations.size()!=pose.boneCount) return false;
        const auto id=pose.id;
        if (auto slot=pending.find(id);slot!=pending.end()) {
            const auto& prior=slot->second.pose;
            if (prior.epoch!=pose.epoch || prior.generation!=pose.generation ||
                static_cast<int32_t>(pose.timeMs-prior.timeMs)<=0) return false;
        } else if (pending.size()>=Limit) {
            std::erase_if(pending,[now](const auto& pair){ return Expired(pair.second,now); });
            if (pending.size()>=Limit) return false;
        }
        pending.insert_or_assign(id,Sample{std::move(pose),now,{},0.,false});
        return true;
    }
    std::optional<Sample> Take(const NpcState& npc,uint32_t epoch,uint32_t stamp,double now) {
        const auto it=pending.find(npc.id);
        if (it==pending.end()) return {};
        auto& sample=it->second;
        const auto& pose=sample.pose;
        const auto aligned=[stamp](const MsgNpcPose& p) {
            const auto dt=int32_t(p.timeMs-stamp);
            return dt>=-int32_t(WindowMs) && dt<=int32_t(WindowMs);
        };
        sample.referenceExpired=!Fresh(sample.received,now) || !aligned(pose);
        if (sample.update && (!Fresh(sample.updated,now) || !aligned(*sample.update)))
            sample.update.reset();
        if (!Expired(sample,now) && pose.epoch==epoch && pose.generation==npc.generation && npc.Alive() &&
            !(npc.flags & NpcFlag_Pacified) && (!sample.referenceExpired || sample.update)) {
            if (pose.segment==npc.segment) {
                auto result=std::move(sample);
                pending.erase(it);
                return result;
            }
            // One last packet from the preceding segment can overtake
            // the new segment's position. It cannot consume that pose.
            if (int32_t(sample.Latest().timeMs-stamp)>0 && pose.segment==uint8_t(npc.segment+1)) return {};
        }
        pending.erase(it);
        return {};
    }
private:
    static bool Fresh(double received,double now) {
        return now>=received && now-received<=WindowMs*.001;
    }
    static bool Expired(const Sample& sample,double now) {
        return now-sample.received>MaxBaseMs*.001 ||
               !Fresh(sample.update ? sample.updated : sample.received,now);
    }
    double nextPrune=0.;
    std::unordered_map<uint64_t,Sample> pending;
};

// Full poses are immutable decoding baselines. Never apply a packet to
// the previous delta: even when two adjacent packets are lost, the next
// packet completely describes the current difference from the same frame.
struct NpcPoseBasis {
    uint32_t stamp=0;
    std::vector<Quat> rotations;

    bool Matches(const MsgNpcPose& msg) const {
        return !rotations.empty() && rotations.size()==msg.boneCount &&
               msg.baseAgeMs && msg.timeMs-msg.baseAgeMs==stamp;
    }
    bool Read(const MsgNpcPose& msg,Pose& out) {
        if (msg.full) {
            if (!msg.boneCount || msg.rotations.size()!=msg.boneCount || !msg.ApplyTo(out)) return false;
            stamp=msg.timeMs;
            rotations=out.rotations;
            return true;
        }
        if (!Matches(msg)) return false;
        out.rotations=rotations;
        return msg.ApplyTo(out);
    }

    // Quantize once and retain the actual reconstructed rotations for
    // change detection. Returning to the reference can require an empty
    // mask even though the previous frame had a large difference.
    bool EncodeBones(MsgNpcPose& msg,Pose& sample,const Pose& previous) const {
        const auto count=sample.rotations.size();
        const auto age=msg.timeMs-stamp;
        if (!count || count>kMaxPoseBones || (!msg.full &&
            (count!=rotations.size() || age==0 || age>65535))) return false;
        msg.boneCount=static_cast<uint16_t>(count);
        msg.baseAgeMs=msg.full ? 0 : static_cast<uint16_t>(age);
        msg.rotations.clear();
        msg.changed.assign(msg.full ? 0 : (count+7)/8,0);
        bool changed=msg.full || previous.rotations.size()!=count;
        for (size_t i=0;i<count;++i) {
            auto& q=sample.rotations[i];
            q=UnpackQuat(PackQuat(q));
            if (msg.full) msg.rotations.push_back(q);
            else if (std::fabs(Dot(q,rotations[i]))<.99999f) {
                msg.changed[i/8]|=static_cast<uint8_t>(1u<<(i%8));
                msg.rotations.push_back(q);
            } else q=rotations[i];
            if (!changed && std::fabs(Dot(q,previous.rotations[i]))<.99999f) changed=true;
        }
        return changed;
    }
};

// During a periodic refresh, the owner can still send deltas against
// the last delivered frame. Preserve that frame until a delta actually
// selects the new one. Never carry a reference across a rig size change.
struct ReceivedPoseBasis : NpcPoseBasis {
    NpcPoseBasis prior;
    bool usingPrior=false;

    bool ReadHistoricalDelta(const MsgNpcPose& msg,Pose& out) const {
        if (msg.full) return false;
        const auto& base=Matches(msg) ? static_cast<const NpcPoseBasis&>(*this) : prior;
        if (!base.Matches(msg)) return false;
        out.rotations=base.rotations;
        return msg.ApplyTo(out);
    }

    // A delta against the existing base can overtake its replacement.
    // Accept that replacement as a decoder only, never roll playback back.
    void ObserveOvertaken(const MsgNpcPose& msg,uint32_t presented) {
        if (!msg.full || !msg.boneCount || msg.boneCount!=rotations.size() ||
            msg.rotations.size()!=msg.boneCount || presented-msg.timeMs>500u ||
            static_cast<int32_t>(msg.timeMs-stamp)<=0 || presented==msg.timeMs) return;
        if (!usingPrior) {
            prior.stamp=stamp;
            prior.rotations.swap(rotations);
        }
        stamp=msg.timeMs;
        rotations=msg.rotations;
        usingPrior=true;
    }

    bool Read(const MsgNpcPose& msg,Pose& out) {
        if (msg.full) {
            if (!msg.boneCount || msg.rotations.size()!=msg.boneCount || !msg.ApplyTo(out)) return false;
            if (rotations.size()!=msg.boneCount) {
                prior.rotations.clear();
                usingPrior=false;
            } else if (!usingPrior) {
                prior.stamp=stamp;
                prior.rotations.swap(rotations);
            }
            stamp=msg.timeMs;
            rotations=out.rotations;
            return true;
        }
        if (Matches(msg)) {
            if (!NpcPoseBasis::Read(msg,out)) return false;
            usingPrior=false;
            prior.rotations.clear();
            return true;
        }
        if (!prior.Read(msg,out)) return false;
        usingPrior=true;
        return true;
    }
};

// A periodic refresh becomes a delta reference after transport delivery.
// A lost refresh leaves the previous immutable reference usable. Initial
// rigs, dense frames and explicit repair requests can still seed immediately.
struct OutgoingPoseBasis : NpcPoseBasis {
    NpcPoseBasis offered;
    uint64_t receipt=0;
    void Full(const Pose& sample,uint32_t time,uint64_t token) {
        receipt=token;
        auto& next=token ? offered : static_cast<NpcPoseBasis&>(*this);
        next.stamp=time;
        next.rotations=sample.rotations;
        if (!token) offered.rotations.clear();
    }
    void Confirm() {
        if (!receipt) return;
        receipt=0;
        stamp=offered.stamp;
        rotations.swap(offered.rotations);
        offered.rotations.clear();
    }
};

// Stored on the owner's existing movement baseline. The peer cites an
// owner timestamp, so clock skew between the two machines is irrelevant.
struct NpcRefresh {
    double expires=0.,next=0.,boostUntil=0.,holdUntil=0.;
    bool AwaitingConvergence(double now) const { return now<holdUntil; }
    bool Request(const MsgNpcResample::Entry& e,uint32_t generation,uint8_t segment,
                 double lastSent,double now,NpcRefreshBudget& budget) {
        const auto lastMs=static_cast<uint32_t>(static_cast<uint64_t>(lastSent*1000.));
        if (e.poseOnly || e.generation!=generation || e.segment!=segment || lastMs-e.observedMs>5000u ||
            now-lastSent>5. || now<next || now<expires || !budget.Take(now)) return false;
        // A resample is evidence that the replica cannot follow the
        // current route. It is not a claim for control. Cover two repair
        // cycles including a lost request, without a permanent lease.
        holdUntil=now+3.25;
        expires=now+.75;
        return true;
    }
    bool Pending(double now) const { return expires>now; }
    void Sent(double now) {
        expires=0.;
        next=now+1.;
        boostUntil=now+.65;
    }
};

// A large separation is evidence of competing routes. Keep a live owner
// instead of letting the local autonomous path extend the discrepancy.
inline constexpr float kNpcRouteSeparation=12.f;
inline constexpr double kNpcDriftSample=.25;
}
