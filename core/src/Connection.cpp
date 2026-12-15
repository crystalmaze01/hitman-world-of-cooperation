#include "coop/Connection.h"

#include <algorithm>
#include <cmath>

namespace coop {

static constexpr size_t c_HeaderSize = 2 + 2 + 2 + 4 + 1;
static constexpr uint16_t c_SessionMagic = 0x5748;
static constexpr size_t c_AssociationSize = 6;
static constexpr size_t c_MessageHeaderMax = 1 + 1 + 2 + 2;
static constexpr uint8_t c_FlagReliable = 1;

Connection::Connection(Endpoint p_Remote, uint16_t p_InitialSeq, uint16_t p_InitialReliableId, uint64_t p_Association) :
    m_Remote(p_Remote),
    m_Association(p_Association),
    m_LocalSeq(p_InitialSeq),
    m_NextReliableId(p_InitialReliableId),
    m_NextExpectedReliable(p_InitialReliableId) {}

bool Connection::SendReliable(MsgType p_Type, std::vector<uint8_t> p_Payload,bool transition) {
    if (p_Payload.size() > kMaxMessageSize)
        return false;

    if (m_PendingReliable.size() >= kMaxPendingReliable) {
        m_Overflowed = true;
        return false;
    }

    m_PendingReliable.push_back({ m_NextReliableId++, p_Type, std::move(p_Payload) });
    m_PendingReliable.back().transition=transition;
    return true;
}

bool Connection::Acknowledged(uint64_t receipt) const {
    if (!receipt) return false;
    const auto& slot=m_Receipts[receipt%m_Receipts.size()];
    if (slot.id!=receipt) return false;
    const auto& packet=m_SentPackets[slot.seq%m_SentPackets.size()];
    return packet.valid && packet.acked && packet.seq==slot.seq && packet.sendTime==slot.sent;
}

bool Connection::OfferFirstPose(std::vector<uint8_t> payload) {
    if (!AcceptsFirstPose() || payload.empty() || payload.size()>kExtraBytes) return false;
    m_FirstPoses.emplace_back(std::move(payload));
    return true;
}

bool Connection::OfferMotion(std::vector<uint8_t> payload) {
    if (!AcceptsFirstPose() || !Lossy() || payload.empty() || payload.size()>kExtraBytes ||
        m_MotionExtras.size()+m_FirstPoses.size()>=kExtraFrames) return false;
    m_MotionExtras.emplace_back(std::move(payload));
    return true;
}

bool Connection::SendUnreliable(MsgType p_Type, std::vector<uint8_t> p_Payload,uint64_t* receipt,size_t expanded) {
    if (receipt) *receipt=0;
    if (std::max(expanded,p_Payload.size()) > kMaxMessageSize) {
        ++m_Stats.unreliableDropped;
        return false;
    }

    if (receipt) *receipt=++m_NextReceipt;
    m_UnreliableOut.push_back({ p_Type, std::move(p_Payload), receipt ? *receipt : 0, -1., false, expanded });
    return true;
}

bool Connection::OfferBasis(uint64_t receipt,std::vector<uint8_t>&& payload) {
    if (!receipt || payload.empty() || payload.size()>kExtraBytes || m_PendingReliable.size()>16 ||
        m_UnreliableOut.empty()) return false;
    auto& last=m_UnreliableOut.back();
    if (last.type!=MsgType::NpcPose || receipt!=last.receipt || !last.basis.empty()) return false;
    last.basis=std::move(payload);
    return true;
}

double Connection::ResendInterval() const {
    if (m_SmoothedRtt < 0.0)
        return 0.2;

    return std::clamp(m_SmoothedRtt * 1.25 + 0.03, 0.05, 1.0);
}

// Do not make a whole ordered stream wait for exponential backoff if the
// peer has acknowledged several later datagrams. Bound the work to one
// packet at the head of the queue, and only while the link makes progress.
bool Connection::HeadPacketMissing(double now) const {
    if (m_PendingReliable.empty()) return false;
    const auto& head=m_PendingReliable.front();
    if (head.acked || !head.sends || head.sends>3 || now-head.lastSent<.06) return false;
    return GapConfirmed(head.lastPacket,head.lastSent);
}

bool Connection::MissingAfterProgress(uint64_t receipt,double now) const {
    if (!receipt) return false;
    const auto& slot=m_Receipts[receipt%m_Receipts.size()];
    return slot.id==receipt && now-slot.sent>=.15 && GapConfirmed(slot.seq,slot.sent);
}

bool Connection::GapConfirmed(uint16_t packet,double sentAt) const {
    const auto& sent=m_SentPackets[packet % m_SentPackets.size()];
    if (!sent.valid || sent.seq!=packet || sent.acked || sent.sendTime!=sentAt)
        return false;
    unsigned confirmations=0;
    for (unsigned i=1;i<=32;++i) {
        const auto seq=static_cast<uint16_t>(packet+i);
        const auto& later=m_SentPackets[seq % m_SentPackets.size()];
        if (!later.valid || later.seq!=seq || later.sendTime<sentAt) break;
        // A single burst of crowd poses can reorder even on a healthy link.
        if (later.acked && ++confirmations>=3 && later.sendTime-sentAt>=.032) return true;
    }
    return false;
}

void Connection::Flush(double p_Now, std::vector<std::vector<uint8_t>>& p_Out) {
    std::vector<OutMessage> s_Batch;
    const size_t header = c_HeaderSize + (m_Association ? c_AssociationSize : 0);
    static_assert(c_HeaderSize + c_AssociationSize + c_MessageHeaderMax + kMaxMessageSize <= kMaxPacketSize);
    size_t s_BatchBytes = header;
    size_t s_PacketsBuilt = 0;

    size_t extra=0,motion=0,bases=0;
    bool hasBasis=false;
    const auto seal=[&] {
        // Decide only after all regular traffic and reliable copies have
        // their slots. At most one extra rig per non-empty datagram.
        const bool first=extra<m_FirstPoses.size();
        if (!s_Batch.empty() && (hasBasis || first || motion<m_MotionExtras.size()) &&
            s_Batch.size()<255 && m_PendingReliable.size()<=16 && extra+motion+bases<kExtraFrames) {
            size_t bytes=header;
            for (const auto& m:s_Batch) bytes+=c_MessageHeaderMax+m.payload->size();
            const auto fits=[&](size_t size){return bytes+c_MessageHeaderMax+size<=kMaxPacketSize;};
            bool paired=false;
            if (hasBasis && !first) {
                for (auto it=s_Batch.begin();it!=s_Batch.end();++it) {
                    if (!it->basis || !fits(it->basis->size())) continue;
                    s_Batch.insert(it,OutMessage{MsgType::NpcPose,false,0,it->basis});
                    ++bases;
                    ++m_Stats.poseBases;
                    paired=true;
                    break;
                }
            }
            if (!paired && (first || motion<m_MotionExtras.size())) {
                const auto& sample=first ? m_FirstPoses[extra] : m_MotionExtras[motion];
                if (fits(sample.size())) {
                    s_Batch.push_back({MsgType::NpcPose,false,0,&sample});
                    if (first) { ++extra; ++m_Stats.firstPoseExtras; }
                    else { ++motion; ++m_Stats.motionExtras; }
                }
            }
        }
        hasBasis=false;
        WritePacket(s_Batch,p_Now,p_Out);
    };

    const auto s_Push = [&](const OutMessage& p_Msg) -> bool {
        // Keep a single loss from dropping an entire neighbourhood of
        // small compressed rigs. Limit decoded work as well as wire bytes.
        const size_t s_Size=c_MessageHeaderMax+std::max(p_Msg.payload->size(),p_Msg.expanded);

        if (s_BatchBytes + s_Size > kMaxPacketSize || s_Batch.size() == 255) {
            if (s_PacketsBuilt == kMaxPacketsPerFlush)
                return false;

            seal();
            ++s_PacketsBuilt;
            s_Batch.clear();
            s_BatchBytes = header;

            if (s_PacketsBuilt == kMaxPacketsPerFlush)
                return false;
        }

        hasBasis|=p_Msg.basis!=nullptr;
        s_Batch.push_back(p_Msg);
        s_BatchBytes += s_Size;
        return true;
    };

    const double s_Resend = ResendInterval();
    const bool repair=HeadPacketMissing(p_Now);
    const auto missing=repair ? m_PendingReliable.front().lastPacket : uint16_t{};
    const uint16_t s_WindowStart = m_PendingReliable.empty() ? m_NextReliableId : m_PendingReliable.front().id;
    bool s_Full = false;

    for (auto& s_Pending : m_PendingReliable) {
        if (s_Pending.acked)
            continue;

        // Never run further ahead than the receiver's reorder window.
        if (static_cast<uint16_t>(s_Pending.id - s_WindowStart) >= kReliableWindow)
            break;

        // Backed off per message: on a link that drops a lot, a message resent every round trip
        // only added to the load that made it drop.
        const bool expedite=repair && s_Pending.lastPacket==missing && s_Pending.sends<=3;
        if (!expedite && s_Pending.lastSent >= 0.0 && p_Now - s_Pending.lastSent < std::min(1.0, s_Resend * (1u << std::min<uint8_t>(s_Pending.sends > 0 ? s_Pending.sends - 1 : 0, 4))))
            continue;

        if (!s_Push({ s_Pending.type, true, s_Pending.id, &s_Pending.payload })) {
            s_Full = true;
            break;
        }

        if (s_Pending.lastSent >= 0.0)
            ++m_Stats.resends;

        // s_Push can seal the preceding packet. This batch owns the next sequence.
        s_Pending.lastPacket = m_LocalSeq;
        s_Pending.lastSent = p_Now;
        s_Pending.sends = static_cast<uint8_t>(std::min(255, s_Pending.sends + 1));
    }

    // A burst bigger than one flush (a crowded mission's NPC positions, poses and the sync check in
    // one frame) goes over the next frames instead of losing its tail every time: the same NPCs'
    // poses were dropped tick after tick, and those NPCs slid.
    for (auto& s_Msg : m_UnreliableOut) {
        if (s_Msg.queuedAt < 0.0)
            s_Msg.queuedAt = p_Now;

        if (p_Now - s_Msg.queuedAt > kUnreliableHold) {
            s_Msg.sent = true; // stale: let go
            ++m_Stats.unreliableDropped;
            continue;
        }

        if (s_Full)
            continue;

        if (!s_Push({ s_Msg.type, false, 0, &s_Msg.payload, s_Msg.expanded, s_Msg.basis.empty()?nullptr:&s_Msg.basis })) {
            s_Full = true;
            ++m_Stats.unreliableDeferred;
            continue;
        }

        // The push may have flushed a previous packet first. Only the
        // new packet will carry this particular full pose.
        if (s_Msg.receipt)
            m_Receipts[s_Msg.receipt%m_Receipts.size()]={s_Msg.receipt,p_Now,m_LocalSeq};
        s_Msg.sent = true;
    }

    const bool s_KeepAliveDue = m_LastSendTime < 0.0 || p_Now - m_LastSendTime >= 0.1;

    if (!s_Batch.empty() || (s_PacketsBuilt == 0 && (m_AckDirty || s_KeepAliveDue))) {
        // On a lossy link, protect one small transition in spare room in
        // an existing datagram. Same ordered id, no new packet, no delay
        // to the normal retransmit schedule, and no copies under backlog.
        if (Lossy() && !s_Full && s_Batch.size()<255 && p_Now>=m_NextCopy && m_PendingReliable.size()<=16) {
            for (auto& pending:m_PendingReliable) {
                if (!pending.transition || pending.acked || pending.copied || pending.sends!=1 ||
                    p_Now-pending.lastSent<.033 || pending.payload.size()>240 ||
                    s_BatchBytes+c_MessageHeaderMax+pending.payload.size()>kMaxPacketSize) continue;
                s_Batch.push_back({pending.type,true,pending.id,&pending.payload});
                pending.copied=true;
                m_NextCopy=p_Now+.1;
                ++m_Stats.transitionCopies;
                break;
            }
        }
        seal();
    }
    m_FirstPoses.clear();
    m_MotionExtras.clear();

    // Only now: the batches pointed into these payloads until written.
    std::erase_if(m_UnreliableOut, [](const QueuedUnreliable& m) { return m.sent; });

    // Never more than a few seconds' worth (a link that can't carry what we make).
    while (m_UnreliableOut.size() > 2048) {
        m_UnreliableOut.pop_front();
        ++m_Stats.unreliableDropped;
    }
}

void Connection::WritePacket(
    const std::vector<OutMessage>& p_Messages, double p_Now, std::vector<std::vector<uint8_t>>& p_Out
) {
    ByteWriter s_Writer;
    const uint16_t s_Seq = m_LocalSeq++;

    s_Writer.U16(m_Association ? c_SessionMagic : kPacketMagic);
    if (m_Association) {
        s_Writer.U32(static_cast<uint32_t>(m_Association));
        s_Writer.U16(static_cast<uint16_t>(m_Association >> 32));
    }
    s_Writer.U16(s_Seq);
    // Before the first inbound datagram we have no acknowledgement. A zero
    // here used to acknowledge a lost Welcome when a second Hello crossed it.
    s_Writer.U16(m_HasRemoteSeq ? m_RemoteSeq : uint16_t{0xffff});
    s_Writer.U32(m_HasRemoteSeq ? m_RecvBits : 0);
    s_Writer.U8(static_cast<uint8_t>(p_Messages.size()));

    auto& s_Sent = m_SentPackets[s_Seq % m_SentPackets.size()];
    s_Sent.seq = s_Seq;
    s_Sent.valid = true;
    s_Sent.acked = false;
    s_Sent.sendTime = p_Now;
    s_Sent.reliableIds.clear();

    for (const auto& s_Msg : p_Messages) {
        s_Writer.U8(static_cast<uint8_t>(s_Msg.type));
        s_Writer.U8(s_Msg.reliable ? c_FlagReliable : 0);

        if (s_Msg.reliable) {
            s_Writer.U16(s_Msg.reliableId);
            s_Sent.reliableIds.push_back(s_Msg.reliableId);
        }

        s_Writer.U16(static_cast<uint16_t>(s_Msg.payload->size()));
        s_Writer.Raw(s_Msg.payload->data(), s_Msg.payload->size());
    }

    m_Stats.bytesSent += s_Writer.Size();
    ++m_Stats.packetsSent;
    m_LastSendTime = p_Now;
    m_AckDirty = false;

    p_Out.push_back(std::move(s_Writer.Data()));
}

std::optional<uint64_t> Connection::PacketAssociation(const uint8_t* data, size_t size) {
    if (!data || size < c_HeaderSize || size > kMaxPacketSize) return std::nullopt;
    ByteReader reader(data, size);
    uint16_t magic;
    reader.U16(magic);
    if (magic == kPacketMagic) return uint64_t{0}; // legacy Hello and version mismatch reply
    uint32_t low;
    uint16_t high;
    if (magic != c_SessionMagic || size < c_HeaderSize + c_AssociationSize ||
        !reader.U32(low) || !reader.U16(high) || !(low || high))
        return std::nullopt;
    return (static_cast<uint64_t>(high) << 32) | low;
}

bool Connection::IsPacket(const uint8_t* p_Data, size_t p_Size) {
    return PacketAssociation(p_Data, p_Size).has_value();
}

bool Connection::Receive(const uint8_t* p_Data, size_t p_Size, double p_Now) {
    const auto association = PacketAssociation(p_Data, p_Size);
    if (!association) {
        ++m_Stats.packetsMalformed;
        return false;
    }

    if (*association != m_Association) return false;

    ByteReader s_Reader(p_Data, p_Size);
    uint16_t s_Magic, s_Seq, s_Ack;
    uint32_t s_AckBits;
    uint8_t s_Count;

    s_Reader.U16(s_Magic);
    if (m_Association) s_Reader.Skip(c_AssociationSize);
    s_Reader.U16(s_Seq);
    s_Reader.U16(s_Ack);
    s_Reader.U32(s_AckBits);
    s_Reader.U8(s_Count);

    // Parse every message before acting on any, so a malformed packet changes nothing.
    struct Parsed {
        MsgType type;
        bool reliable;
        uint16_t id;
        const uint8_t* data;
        uint16_t size;
    };

    std::vector<Parsed> s_Messages;
    s_Messages.reserve(s_Count);

    for (uint8_t i = 0; i < s_Count; ++i) {
        uint8_t s_Type, s_Flags;
        uint16_t s_Id = 0, s_Len;

        if (!s_Reader.U8(s_Type) || !s_Reader.U8(s_Flags))
            break;

        if (s_Type == 0 || s_Type >= static_cast<uint8_t>(MsgType::Count) || (s_Flags & ~c_FlagReliable)) {
            s_Reader.Fail();
            break;
        }

        const bool s_Reliable = (s_Flags & c_FlagReliable) != 0;

        if (s_Reliable && !s_Reader.U16(s_Id))
            break;

        if (!s_Reader.U16(s_Len) || s_Len > kMaxMessageSize)
            break;

        const uint8_t* s_Payload = s_Reader.Cursor();

        if (!s_Reader.Skip(s_Len))
            break;

        s_Messages.push_back({ static_cast<MsgType>(s_Type), s_Reliable, s_Id, s_Payload, s_Len });
    }

    if (!s_Reader.AtEnd() || s_Messages.size() != s_Count) {
        ++m_Stats.packetsMalformed;
        return false;
    }

    m_Stats.bytesReceived += p_Size;
    ++m_Stats.packetsReceived;
    m_LastReceiveTime = p_Now;

    // Track the remote's sequence numbers for our acks, and spot duplicates and stale packets.
    bool s_IsNewest = false;
    bool s_IsDuplicate = false;
    bool extended=false;

    if (!m_HasRemoteSeq) {
        m_HasRemoteSeq = true;
        m_RemoteSeq = s_Seq;
        m_RecvBits = 0;
        s_IsNewest = true;
        CountArrival(1);
    }
    else if (SeqGreater(s_Seq, m_RemoteSeq)) {
        const uint16_t s_Shift = static_cast<uint16_t>(s_Seq - m_RemoteSeq);
        CountArrival(s_Shift);
        // Every newly skipped slot gets its own deadline. A large jump
        // does bounded work and invalidates the entire previous window.
        m_Gaps[s_Seq%kHistory]={};
        for (uint16_t back=1;back<std::min(s_Shift,kHistory);++back) {
            const auto hole=static_cast<uint16_t>(s_Seq-back);
            m_Gaps[hole%kHistory]={hole,p_Now};
        }

        if (s_Shift > 32)
            m_RecvBits = 0;
        else if (s_Shift == 32)
            m_RecvBits = 1u << 31;
        else
            m_RecvBits = (m_RecvBits << s_Shift) | (1u << (s_Shift - 1));

        m_RemoteSeq = s_Seq;
        s_IsNewest = true;
    }
    else {
        const uint16_t s_Diff = static_cast<uint16_t>(m_RemoteSeq - s_Seq);

        auto& gap=m_Gaps[s_Seq%kHistory];
        if (s_Diff == 0 || s_Diff >= kHistory) {
            s_IsDuplicate = true;
        }
        else if (s_Diff>32) {
            extended=gap.seq==s_Seq && gap.seen>=0. && p_Now>=gap.seen &&
                p_Now-gap.seen<=kLateSampleSeconds;
            s_IsDuplicate=!extended;
            if (extended) gap={};
        }
        else {
            gap={};
            const uint32_t s_Bit = 1u << (s_Diff - 1);

            if (m_RecvBits & s_Bit)
                s_IsDuplicate = true;
            else {
                m_RecvBits |= s_Bit;
                CountArrival(0); // late, but it came: counted when the gap was
            }
        }
    }

    // Reserve the isolated 0xffff acknowledgement for "nothing received".
    // A real isolated 0xffff is harmlessly retried until another packet follows.
    if (s_Ack != 0xffff || s_AckBits != 0)
        ProcessAcks(s_Ack, s_AckBits, p_Now);

    if (s_IsDuplicate)
        return true;

    // This older packet cannot be represented in the ACK bits. Do
    // not trigger an empty reply or replay a transition from it.
    if (!extended) m_AckDirty = true;

    for (const auto& s_Msg : s_Messages) {
        if (extended) {
            if (s_Msg.reliable) continue;
            if (s_Msg.type==MsgType::NpcPose) ++m_Stats.extendedPoses;
            else if (s_Msg.type==MsgType::NpcSnapshot) ++m_Stats.extendedPositions;
            else continue;
        }
        std::vector<uint8_t> s_Payload(s_Msg.data, s_Msg.data + s_Msg.size);

        if (s_Msg.reliable)
            DeliverReliable(s_Msg.id, s_Msg.type, std::move(s_Payload));
        // A packet overtaken by a newer one used to lose all its unreliable messages: with
        // several packets in a frame (a crowd's poses) networks often swap two, and half of some
        // NPCs' poses never arrived (they flicked between their pose and their own legs).
        else {
            m_Stats.unreliableLate += s_IsNewest ? 0 : 1;
            m_Inbox.push_back({ s_Msg.type, std::move(s_Payload), !s_IsNewest });
        }
    }

    return true;
}

void Connection::ProcessAcks(uint16_t p_Ack, uint32_t p_AckBits, double p_Now) {
    for (uint32_t i = 0; i <= 32; ++i) {
        if (i > 0 && !(p_AckBits & (1u << (i - 1))))
            continue;

        const uint16_t s_Seq = static_cast<uint16_t>(p_Ack - i);
        auto& s_Sent = m_SentPackets[s_Seq % m_SentPackets.size()];

        if (s_Sent.valid && s_Sent.seq == s_Seq && !s_Sent.acked)
            OnPacketAcked(s_Sent, p_Now, i == 0);
    }

    while (!m_PendingReliable.empty() && m_PendingReliable.front().acked)
        m_PendingReliable.pop_front();
}

void Connection::OnPacketAcked(SentPacket& p_Packet, double p_Now, bool p_Direct) {
    p_Packet.acked = true;

    // Every acked packet times the round trip, also those acked only in the bits (up to a send
    // interval late): playback's delay is tuned on this estimate, and timing only the newest acks
    // (tried in 0.13.95) let NPCs drift past the chaos test's limit.
    const double s_Sample = p_Now - p_Packet.sendTime;

    if (m_SmoothedRtt >= 0.0)
        m_RttDeviation = m_RttDeviation * 0.9 + std::fabs(s_Sample - m_SmoothedRtt) * 0.1;

    m_SmoothedRtt = m_SmoothedRtt < 0.0 ? s_Sample : m_SmoothedRtt * 0.9 + s_Sample * 0.1;

    // The ping: the packet the partner's ack names (acked as soon as it came), a spike counted
    // less than a drop so one late frame doesn't jump the number on screen.
    if (p_Direct)
        m_Ping = m_Ping < 0.0 ? s_Sample : m_Ping + (s_Sample - m_Ping) * (s_Sample < m_Ping ? 0.2 : 0.08);

    if (p_Packet.reliableIds.empty() || m_PendingReliable.empty())
        return;

    const uint16_t s_Front = m_PendingReliable.front().id;

    for (const uint16_t s_Id : p_Packet.reliableIds) {
        const uint16_t s_Index = static_cast<uint16_t>(s_Id - s_Front);

        if (s_Index < m_PendingReliable.size() && m_PendingReliable[s_Index].id == s_Id)
            m_PendingReliable[s_Index].acked = true;
    }
}

void Connection::DeliverReliable(uint16_t p_Id, MsgType p_Type, std::vector<uint8_t> p_Payload) {
    const uint16_t s_Ahead = static_cast<uint16_t>(p_Id - m_NextExpectedReliable);

    // Already delivered, or too far ahead to be legitimate.
    if (s_Ahead >= kReliableWindow)
        return;

    if (s_Ahead > 0) {
        m_ReliableBuffer.try_emplace(p_Id, Message { p_Type, std::move(p_Payload) });
        return;
    }

    m_Inbox.push_back({ p_Type, std::move(p_Payload) });
    ++m_NextExpectedReliable;

    for (auto s_It = m_ReliableBuffer.find(m_NextExpectedReliable); s_It != m_ReliableBuffer.end();
         s_It = m_ReliableBuffer.find(m_NextExpectedReliable)) {
        m_Inbox.push_back(std::move(s_It->second));
        m_ReliableBuffer.erase(s_It);
        ++m_NextExpectedReliable;
    }
}

bool Connection::PopMessage(Message& p_Out) {
    if (m_Inbox.empty())
        return false;

    p_Out = std::move(m_Inbox.front());
    m_Inbox.pop_front();
    return true;
}

// Every 100 packets that should have come, the share that did, smoothed over a few windows. A
// gap of more than 32 (the partner's game stalled, or a burst lost) counts as at most 32.
void Connection::CountArrival(uint32_t p_Expected) {
    m_LossExpected += std::min<uint32_t>(p_Expected, 32);
    ++m_LossReceived;

    if (m_LossExpected < 100)
        return;

    const double s_Loss = 100.0 * (1.0 - std::min(1.0, static_cast<double>(m_LossReceived) / m_LossExpected));
    m_Stats.lossPercent = m_LossKnown ? m_Stats.lossPercent * 0.6 + s_Loss * 0.4 : s_Loss;
    m_LossKnown = true;
    m_LossExpected = m_LossReceived = 0;
}

ConnectionStats Connection::Stats() const {
    ConnectionStats s_Stats = m_Stats;
    s_Stats.rttMs = m_SmoothedRtt < 0.0 ? 0.0 : m_SmoothedRtt * 1000.0;
    s_Stats.pingMs = m_Ping < 0.0 ? s_Stats.rttMs : std::min(m_Ping * 1000.0, s_Stats.rttMs);
    s_Stats.jitterMs = m_RttDeviation * 1000.0;
    s_Stats.reliablePending = m_PendingReliable.size();
    return s_Stats;
}

} // namespace coop
