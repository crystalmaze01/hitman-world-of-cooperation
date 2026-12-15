#pragma once
#include "SessionPair.h"

namespace coop {
// Fixtures can observe both ends without changing packet scheduling.
// Explicit delivery is used only in the order and lifetime tests.
struct SessionProbe {
    static uint32_t AvatarTime(const Session& s) { return s.m_PeerClockMs; }
    static double LastAvatar(const Session& s) { return s.m_LastPeerFrame; }
    static void DeliverMessage(Session& s,const Message& msg,double now) {
        s.HandleMessage(msg,now);
    }
    static void DeliverAvatar(Session& s,const MsgAvatarState& frame,bool late,double now) {
        s.HandleMessage({MsgType::AvatarState,Encode(frame),late},now);
    }
    template<class T> static void Deliver(Session& s,MsgType type,const T& frame,double now,bool late=false) {
        s.HandleMessage({type,Encode(frame),late},now);
    }
    static double MovementSent(const Session& s,uint64_t id) {
        const auto it=s.m_NpcSent.find(id);
        return it==s.m_NpcSent.end() ? -1. : it->second.time;
    }
    static void DeliverOwners(Session& s,const MsgNpcOwners& owners,double now) {
        s.m_TickNow=now;
        Deliver(s,MsgType::NpcOwners,owners,now);
    }
    static bool Waiting(const Session& s) { return !s.m_EarlyPoses.Empty(); }
    static bool HasStream(const Session& s,uint64_t id) { return s.m_Puppets.contains(id); }
    static bool HasPose(const Session& s,uint64_t id,uint32_t stamp,double received) {
        const auto it=s.m_Puppets.find(id);
        return it!=s.m_Puppets.end() && it->second.hasPoseTime && it->second.poseTimeMs==stamp &&
            it->second.lastPose==received && !it->second.pose.Empty();
    }
    static bool LatestPose(const Session& s,uint64_t id,Pose& pose) {
        const auto it=s.m_Puppets.find(id);
        return it!=s.m_Puppets.end() && it->second.pose.SampleAt(it->second.poseTimeMs*.001,pose);
    }
    static bool HasBasis(const Session& s,uint64_t id,uint32_t expected) {
        const auto it=s.m_Puppets.find(id);
        return it!=s.m_Puppets.end() && !it->second.basis.rotations.empty() && it->second.basis.stamp==expected;
    }
    static bool Selected(const Session& s,uint64_t id) {
        return std::find(s.m_PoseIds.begin(),s.m_PoseIds.end(),id)!=s.m_PoseIds.end();
    }
    static bool PositionReceived(const Session& s,uint64_t id) {
        const auto it=s.m_Puppets.find(id);
        return it!=s.m_Puppets.end() && it->second.hasPosition;
    }
    static bool PoseReceived(const Session& s,uint64_t id) {
        const auto it=s.m_Puppets.find(id);
        return it!=s.m_Puppets.end() && it->second.hasPoseTime;
    }
    static unsigned Ahead(const Session& client,uint16_t seq) {
        const auto* c=client.m_Conn.get();
        if (!c || !c->m_HasRemoteSeq) return 0;
        const auto distance=static_cast<uint16_t>(c->m_RemoteSeq-seq);
        return distance<32768 ? unsigned(distance) : 0;
    }
    static void TracePose(const Duo& d,uint64_t id) {
        const auto tx=d.host.m_PoseSent.find(id);
        const auto rx=d.client.m_Puppets.find(id);
        if (d.t<3. && (int(d.t*60+.5)%5)==0) {
            std::printf("opening actor=%llu t=%.3f synced=%d ready=%d streams=%zu available=%d shown=%zu hostEpoch=%u clientEpoch=%u\n",
                static_cast<unsigned long long>(id),d.t,int(d.client.IsSynced()),int(d.host.IsSynced()),
                d.client.m_Puppets.size(),int(!d.client.m_PeerUnavailable),d.clientWorld.shownNpcPoses.size(),
                unsigned(d.host.m_Epoch),unsigned(d.client.m_Epoch));
        }
        if (tx==d.host.m_PoseSent.end() || rx==d.client.m_Puppets.end()) return;
        const auto& s=tx->second;
        const auto& p=rx->second;
        const auto token=s.basis.receipt ? s.basis.receipt : s.seedReceipt;
        const auto& conn=*d.host.m_Conn;
        std::printf("sample actor=%llu t=%.3f base=%u offered=%u ack=%d gap=%d repair=%d tries=%u "
                    "root=%u pose=%u age=%.3f decoder=%u prior=%u request=%d wanted=%u expired=%d shown=%d playback=%.3f delay=%.3f poseWanted=%.3f\n",
            static_cast<unsigned long long>(id),d.t,s.basis.stamp,s.basis.receipt?s.basis.offered.stamp:0u,
            int(conn.Acknowledged(token)),int(conn.MissingAfterProgress(token,d.t)),
            int(s.repairUntil>d.t),unsigned(s.retries),p.positionTimeMs,p.poseTimeMs,d.t-p.lastPose,
            p.basis.stamp,p.basis.usingPrior?p.basis.prior.stamp:0u,int(p.requestPose),
            p.requestPose?p.missingBasis:0u,int(p.hasPoseTime && p.pose.Empty()),
            int(d.clientWorld.shownNpcPoses.contains(id)),p.xf.PlaybackTime(),p.xf.Delay(),p.pose.Wanted(0.,2.));
    }
    struct Availability {
        bool missing=false;
        unsigned outages=0,unavailableFrames=0,peakLoss=0,blocked=0,ownerChanges=0;
        size_t active=0;
        void Observe(const Session& receiver) {
            const bool lost=receiver.m_PeerUnavailable;
            if (lost && !missing) ++outages;
            if (lost) ++unavailableFrames;
            if (active>receiver.m_Puppets.size())
                peakLoss=std::max(peakLoss,unsigned(active-receiver.m_Puppets.size()));
            active=receiver.m_Puppets.size();
            missing=lost;
            ownerChanges=receiver.m_LogCount.ownerChanges;
            if (receiver.m_PoseRequestBudget.resetAt>receiver.m_TickNow &&
                receiver.m_PoseRequestBudget.accepted>=MsgNpcResample::Limit) ++blocked;
        }
    };
    struct Boundary {
        int id=-1;
        double submitted=-1,delivered=-1;
        unsigned attempts=0,held=0;
        void Observe(const Session& guest,const Session& host,uint64_t actor,double ms) {
            if (delivered>=0 || !guest.m_Conn || !host.m_Conn) return;
            for (const auto& pending:guest.m_Conn->m_PendingReliable) {
                if (pending.type!=MsgType::NpcDecisions) continue;
                if (id<0) {
                    MsgNpcDecisions msg;
                    if (!Decode(pending.payload,msg)) continue;
                    for (const auto& e:msg.entries) {
                        if (e.id!=actor || e.action.task!=NpcTask::Approach) continue;
                        id=pending.id;
                        submitted=ms;
                        break;
                    }
                }
                if (id==pending.id) attempts=pending.sends+unsigned(pending.copied);
            }
            if (id<0) return;
            const auto& rx=*host.m_Conn;
            if (rx.m_ReliableBuffer.contains(static_cast<uint16_t>(id))) ++held;
            if (SeqGreater(rx.m_NextExpectedReliable,static_cast<uint16_t>(id))) delivered=ms;
        }
    };
    static void Drift(const Duo& d,uint64_t id,int seed,int cycle,int loss,float delta) {
        const auto rx=d.client.m_Puppets.find(id);
        const auto tx=d.host.m_NpcSent.find(id);
        if (rx==d.client.m_Puppets.end() || tx==d.host.m_NpcSent.end()) {
            std::printf("drift seed=%d loss=%d cycle=%d id=%llu error=%.3f noStream=1\n",
                seed,loss,cycle,static_cast<unsigned long long>(id),double(delta));
            return;
        }
        const auto& p=rx->second;
        std::printf("drift seed=%d loss=%d cycle=%d id=%llu error=%.3f bound=%d age=%.3f sendAge=%.3f "
                    "stampAge=%.3f delayed=%.3f playbackAge=%.3f senderX=%.3f latestX=%.3f shownX=%.3f\n",
            seed,loss,cycle,static_cast<unsigned long long>(id),double(delta),int(d.client.m_Puppeted.contains(id)),
            d.t-p.lastData,d.t-tx->second.time,d.t-p.positionTimeMs*.001,p.xf.Delay(),d.t-p.xf.PlaybackTime(),
            double(d.hostWorld.npcs.at(id).xf.pos.x),double(p.latest.x),double(d.clientWorld.npcs.at(id).xf.pos.x));
    }
    static void Miss(const Duo& d,uint64_t id,int seed,int cycle,int loss,bool absent) {
        const auto tx=d.host.m_PoseSent.find(id);
        const auto rx=d.client.m_Puppets.find(id);
        if (tx==d.host.m_PoseSent.end() || rx==d.client.m_Puppets.end()) {
            std::printf("miss seed=%d loss=%d cycle=%d id=%llu absent=%d noStream=1\n",
                seed,loss,cycle,static_cast<unsigned long long>(id),int(absent));
            return;
        }
        const auto& s=tx->second;
        const auto& p=rx->second;
        std::printf("miss seed=%d loss=%d cycle=%d id=%llu absent=%d basisMatch=%d request=%d "
                    "basisAge=%.3f sendAge=%.3f poseAge=%.3f rootAge=%.3f skew=%d anchor=%.3f "
                    "observed=%d segment=%u congested=%d retry=%.3f\n",
            seed,loss,cycle,static_cast<unsigned long long>(id),int(absent),int(s.basis.stamp==p.basis.stamp),
            int(p.requestPose),d.t-s.fullAt,d.t-s.time,d.t-p.lastPose,d.t-p.lastData,
            int(int32_t(p.positionTimeMs-p.poseTimeMs)),double(Distance(p.latest,p.poseAnchor)),
            int(p.poseObserved),unsigned(p.segment),int(d.host.m_Congested),s.nextRepair-d.t);
    }
};
}
