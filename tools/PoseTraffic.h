#pragma once
#include "SessionProbe.h"
#include <cstdio>
#include <string>
#include <cmath>

namespace coop::fixture {
// Observation only. Count submitted datagrams before simulated delay,
// duplication or loss. All times are in the test driver's clock domain.
struct Traffic {
    struct Actor {
        double selected=-1, position=-1, received=-1, full=-1, decoded=-1, shown=-1;
        unsigned fulls{}, lost{}, missing{}, streak{}, peak{};
        bool initialLost{};
    };
    struct Counts {
        size_t packets{}, bytes{}, positions{}, seeds{}, refresh{}, delta{}, fulls{}, deltas{}, overhead{};
    };
    std::array<Actor,32> actors{};
    Counts startup{}, motion{};
    bool good=true, active=false;
    static void First(double& marker,double now) { if (marker<0) marker=now; }

    uint64_t focus=0;
    bool Packet(bool owner,double now,const uint8_t* buf,size_t size,bool lost) {
        const auto session=Connection::PacketAssociation(buf,size);
        if (!session || size>kMaxPacketSize) return false;
        ByteReader packet(buf,size);
        uint8_t n=0;
        if (!packet.Skip(*session?16:10) || !packet.U8(n)) return false;
        auto& c=active ? motion : startup;
        if (!owner && !focus) return true;
        ++c.packets;
        c.bytes+=size;
        c.overhead+=*session?17:11;
        for (unsigned i=0;i<n;++i) {
            uint8_t kind=0, flags=0;
            uint16_t len=0;
            if (!packet.U8(kind) || !packet.U8(flags) || !packet.Skip(flags&1?2:0) ||
                !packet.U16(len) || len>packet.Remaining()) return false;
            c.overhead+=flags&1?6:4;
            ByteReader payload(packet.Cursor(),len);
            if (!packet.Skip(len)) return false;
            if (!owner) {
                if (kind==uint8_t(MsgType::NpcResample)) {
                    MsgNpcResample request;
                    if (!request.Read(payload) || !payload.AtEnd()) return false;
                    for (const auto& e:request.entries)
                        if (e.id==focus && e.poseOnly)
                            std::printf("request actor=%llu t=%.3f basis=%u lost=%d\n",
                                static_cast<unsigned long long>(focus),now,e.observedMs,int(lost));
                }
                continue;
            }
            if (kind==uint8_t(MsgType::NpcSnapshot)) {
                MsgNpcSnapshot s;
                if (!s.Read(payload) || !payload.AtEnd()) return false;
                c.positions+=len;
                for (const auto& a:s.npcs)
                    if (a.id-0x1000<actors.size()) First(actors[a.id-0x1000].position,now);
            }
            if (kind!=uint8_t(MsgType::NpcPose)) continue;
            MsgNpcPose p;
            if (!p.Read(payload) || !payload.AtEnd() || p.id-0x1000>=actors.size()) return false;
            if (p.id==focus)
                std::printf("wire actor=%llu t=%.3f stamp=%u base=%u full=%d bytes=%u lost=%d\n",
                    static_cast<unsigned long long>(focus),now,p.timeMs,p.timeMs-p.baseAgeMs,
                    int(p.full),unsigned(len),int(lost));
            auto& a=actors[p.id-0x1000];
            if (p.full) {
                ++c.fulls;
                if (!a.fulls++) {
                    a.initialLost=lost;
                    c.seeds+=len;
                    First(a.full,now);
                } else c.refresh+=len;
                a.lost+=lost;
            } else {
                ++c.deltas;
                c.delta+=len;
            }
        }
        return packet.AtEnd();
    }
    void Arrival(const Session& client,double now,const uint8_t* data,size_t n) const {
        const auto association=Connection::PacketAssociation(data,n);
        ByteReader packet(data,n);
        uint16_t seq;
        uint8_t count;
        if (!association || !packet.Skip(*association?8:2) || !packet.U16(seq) ||
            !packet.Skip(6) || !packet.U8(count)) return;
        for (unsigned i=0;i<count;++i) {
            uint8_t kind,flags;
            uint16_t len;
            if (!packet.U8(kind) || !packet.U8(flags) || !packet.Skip(flags&1?2:0) ||
                !packet.U16(len) || len>packet.Remaining()) return;
            ByteReader payload(packet.Cursor(),len);
            if (!packet.Skip(len)) return;
            if (kind!=uint8_t(MsgType::NpcPose)) continue;
            MsgNpcPose p;
            if (p.Read(payload) && p.id==focus)
                std::printf("arrival actor=%llu t=%.3f stamp=%u seq=%u behind=%u\n",
                    static_cast<unsigned long long>(focus),now,p.timeMs,unsigned(seq),SessionProbe::Ahead(client,seq));
        }
    }
    void Watch(Duo& d) {
        if (focus) d.net->onReceive=[this,&d](double now,const Endpoint& from,const uint8_t* data,size_t n) {
            if (from==c_HostEp) Arrival(d.client,now,data,n);
        };
        d.net->observe=[this](double now,const Endpoint& from,const uint8_t* data,size_t n,bool lost) {
            if ((from==c_HostEp || focus) && !Packet(from==c_HostEp,now,data,n,lost)) good=false;
        };
    }
    void Tick(const Duo& d) {
        if (focus) { SessionProbe::TracePose(d,focus); return; }
        for (size_t i=0;i<actors.size();++i) {
            auto& a=actors[i];
            const auto id=0x1000+i;
            if (SessionProbe::Selected(d.host,id)) First(a.selected,d.t);
            if (SessionProbe::PositionReceived(d.client,id)) First(a.received,d.t);
            if (SessionProbe::PoseReceived(d.client,id)) First(a.decoded,d.t);
            if (d.clientWorld.shownNpcPoses.contains(id)) {
                First(a.shown,d.t);
                a.streak=0;
            } else if (active) {
                ++a.missing;
                a.peak=std::max(a.peak,++a.streak);
            }
        }
    }
    bool Complete() const {
        for (const auto& a:actors)
            if (a.selected<0 || a.full<a.selected || a.shown<a.full) return false;
        return true;
    }
    // Count ticks from first selection and from first transmission, even
    // before the ten-second motion window. Never drop a slow starter.
    std::string Onset() const {
        long selection=0, delivery=0, slowest=0, deliveryMax=0, late=0;
        for (const auto& a:actors) {
            const long total=std::lround((a.shown-a.selected)*60.);
            const long after=std::lround((a.shown-a.full)*60.);
            selection+=total; delivery+=after;
            slowest=std::max(slowest,total); deliveryMax=std::max(deliveryMax,after);
            if (total>30) ++late;
        }
        return " onsetSum="+std::to_string(selection)+" onsetMax="+std::to_string(slowest)+
            " afterSum="+std::to_string(delivery)+" afterMax="+std::to_string(deliveryMax)+
            " overHalf="+std::to_string(late)+" startupBytes="+std::to_string(startup.bytes);
    }
    bool Report(int seed,int loss,int absent) const {
        if (!good) return false;
        for (const auto* c:{&startup,&motion})
            std::printf("traffic seed=%d loss=%d phase=%s packets=%zu bytes=%zu spare=%zu header=%zu movement=%zu seedBytes=%zu furtherFull=%zu delta=%zu fullCount=%zu deltaCount=%zu\n",
                seed,loss,c==&startup?"startup":"motion",c->packets,c->bytes,c->packets*kMaxPacketSize-c->bytes,
                c->overhead,c->positions,c->seeds,c->refresh,c->delta,c->fulls,c->deltas);
        int gaps=0;
        for (size_t i=0;i<actors.size();++i) {
            const auto& a=actors[i];
            if (a.position<0 || a.selected<0 || a.full<0 || a.received<0 || a.decoded<0 || a.shown<0) return false;
            gaps+=int(a.missing);
            std::printf("entry seed=%d loss=%d actor=%zu position=%.3f received=%.3f selected=%.3f full=%.3f wait_ms=%.1f decoded=%.3f shown=%.3f firstLost=%d fullCount=%u lost=%u missing=%u peak=%u\n",
                seed,loss,0x1000+i,a.position,a.received,a.selected,a.full,(a.full-a.selected)*1000.,
                a.decoded,a.shown,int(a.initialLost),a.fulls,a.lost,a.missing,a.peak);
        }
        return gaps==absent;
    }
};
}
