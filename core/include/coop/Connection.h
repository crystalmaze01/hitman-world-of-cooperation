#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <vector>

#include "Protocol.h"
#include "Socket.h"

namespace coop {

// Packet layout (little endian):
//   u16 magic, [u48 association on a session link], u16 seq, u16 ack, u32 ackBits, u8 messageCount,
//   then per message: u8 type, u8 flags, [u16 reliableId if flags & 1], u16 length, payload.
// Reliable messages are resent until a packet carrying them is acked, and delivered in order.
// Late unreliable samples are marked for stream-specific ordering. Beyond
// the ACK bitmap only missing, independently clocked NPC samples qualify.
constexpr uint16_t kPacketMagic = 0x4348;
constexpr uint64_t kMaxAssociation = (uint64_t{1} << 48) - 1;

struct Message {
    MsgType type = MsgType::Hello;
    std::vector<uint8_t> payload;
    // Unreliable, in a packet that came after a newer one (overtaken on the way). Streams with
    // their own timestamps (positions, poses) still use it; state that has none drops it.
    bool late = false;
};

struct ConnectionStats {
    // Round trip of every acked packet, including those acked only later in a batch: playback's
    // delay is tuned on it (it covers how late the partner's acks can come).
    double rttMs = 0.0;
    // The link's own round trip ("ping"): only packets the partner acked straight away. What players
    // see; rttMs is up to the partner's send interval higher (players read it as "double ping").
    double pingMs = 0.0;
    uint64_t packetsSent = 0;
    uint64_t packetsReceived = 0;
    uint64_t packetsMalformed = 0;
    uint64_t resends = 0;
    uint64_t transitionCopies = 0;
    uint64_t firstPoseExtras = 0;
    uint64_t motionExtras = 0;
    uint64_t extendedPoses=0, extendedPositions=0, poseBases=0;
    uint64_t bytesSent = 0;
    uint64_t bytesReceived = 0;
    uint64_t unreliableDropped = 0;
    uint64_t unreliableDeferred = 0; // didn't fit a flush, sent with the next
    uint64_t unreliableLate = 0;     // ours received in a packet overtaken by a newer one (still delivered, marked late)
    size_t reliablePending = 0;
    // Of the partner's packets, the share that never arrived (recent, smoothed), and how much the
    // round trip varies.
    double lossPercent = 0.0;
    double jitterMs = 0.0;
};

class Connection {
public:
    static constexpr uint16_t kReliableWindow = 1024;
    static constexpr size_t kMaxPendingReliable = 8192;
    static constexpr size_t kMaxPacketsPerFlush = 16;
    static constexpr double kUnreliableHold = 0.25;

    explicit Connection(Endpoint p_Remote, uint16_t p_InitialSeq = 0, uint16_t p_InitialReliableId = 0, uint64_t p_Association = 0);

    // Returns false if the payload is too large to ever send.
    bool SendReliable(MsgType p_Type, std::vector<uint8_t> p_Payload,bool transition=false);
    // Extra first frames can use residual bandwidth once, never queue for later.
    static constexpr size_t kExtraFrames=5, kExtraBytes=320;
    bool OfferFirstPose(std::vector<uint8_t> payload);
    bool OfferMotion(std::vector<uint8_t> payload);
    bool AcceptsFirstPose() const { return m_FirstPoses.size()<kExtraFrames && m_PendingReliable.size()<=16; }
    // Optional local receipt names the actual packet after batching. It does
    // not guarantee that a game-specific handler accepted the sample.
    bool SendUnreliable(MsgType p_Type, std::vector<uint8_t> p_Payload, uint64_t* receipt=nullptr,size_t expanded=0);
    // Optionally precede the just queued delta with its missing base.
    // The pair is never split and backup bytes cannot defer normal traffic.
    bool OfferBasis(uint64_t receipt,std::vector<uint8_t>&& payload);
    bool Acknowledged(uint64_t receipt) const;
    bool MissingAfterProgress(uint64_t receipt,double now) const;

    // Builds the datagrams that should go out now.
    void Flush(double p_Now, std::vector<std::vector<uint8_t>>& p_Out);

    // Processes one datagram from the remote. Returns false if it was malformed (and ignored).
    bool Receive(const uint8_t* p_Data, size_t p_Size, double p_Now);

    bool PopMessage(Message& p_Out);

    const Endpoint& Remote() const { return m_Remote; }
    double LastReceiveTime() const { return m_LastReceiveTime; }
    bool HasReceived() const { return m_HasRemoteSeq; }
    bool Overflowed() const { return m_Overflowed; }
    ConnectionStats Stats() const;
    bool Lossy() const { return m_Stats.lossPercent>=4. || (m_LossExpected>=32 && m_LossExpected>=m_LossReceived+5); }

    uint64_t Association() const { return m_Association; }
    static std::optional<uint64_t> PacketAssociation(const uint8_t* data, size_t size);

    // Cheap check that a datagram carries our magic and a full header.
    static bool IsPacket(const uint8_t* p_Data, size_t p_Size);

private:
    friend struct SessionProbe; // read-only observability for the two-session test fixtures
    struct PendingReliable {
        uint16_t id;
        MsgType type;
        std::vector<uint8_t> payload;
        double lastSent = -1.0;
        uint16_t lastPacket = 0;
        uint8_t sends = 0; // each resend waits twice as long as the last (up to 1 s)
        bool acked = false;
        bool transition=false,copied=false;
    };

    struct SentPacket {
        uint16_t seq = 0;
        bool valid = false;
        bool acked = false;
        double sendTime = 0.0;
        std::vector<uint16_t> reliableIds;
    };

    struct OutMessage {
        MsgType type;
        bool reliable;
        uint16_t reliableId;
        const std::vector<uint8_t>* payload;
        size_t expanded=0;
        const std::vector<uint8_t>* basis=nullptr;
    };

    void ProcessAcks(uint16_t p_Ack, uint32_t p_AckBits, double p_Now);
    void OnPacketAcked(SentPacket& p_Packet, double p_Now, bool p_Direct);
    void DeliverReliable(uint16_t p_Id, MsgType p_Type, std::vector<uint8_t> p_Payload);
    double ResendInterval() const;
    bool HeadPacketMissing(double now) const;
    bool GapConfirmed(uint16_t packet,double sentAt) const;
    void WritePacket(const std::vector<OutMessage>& p_Messages, double p_Now, std::vector<std::vector<uint8_t>>& p_Out);

    Endpoint m_Remote;
    uint64_t m_Association;

    uint16_t m_LocalSeq;
    std::array<SentPacket, 1024> m_SentPackets {};

    bool m_HasRemoteSeq = false;
    uint16_t m_RemoteSeq = 0;
    uint32_t m_RecvBits = 0;
    // The wire ACK can describe only 32 predecessors. A crowd may send
    // more than this in 100 ms. Keep just the time of each observed hole
    // in the last 128 slots, never an old datagram or a pointer to a rig.
    static constexpr uint16_t kHistory=128;
    static constexpr double kLateSampleSeconds=.2;
    struct Gap {
        uint16_t seq=0;
        double seen=-1.;
    };
    std::array<Gap,kHistory> m_Gaps{};
    bool m_AckDirty = false;

    uint16_t m_NextReliableId;
    std::deque<PendingReliable> m_PendingReliable;

    uint16_t m_NextExpectedReliable;
    std::map<uint16_t, Message> m_ReliableBuffer;

    // Unreliable messages waiting to go. One that doesn't fit this flush (kMaxPacketsPerFlush) goes
    // with the next, unless it is older than kUnreliableHold by then (stale: dropped).
    struct Receipt {
        uint64_t id=0;
        double sent=-1.;
        uint16_t seq=0;
    };
    // Small ring independent of the number of untracked position packets.
    std::array<Receipt,256> m_Receipts{};
    uint64_t m_NextReceipt=0;
    struct QueuedUnreliable {
        MsgType type;
        std::vector<uint8_t> payload;
        uint64_t receipt = 0;
        double queuedAt = -1.0;
        bool sent = false;
        size_t expanded=0;
        std::vector<uint8_t> basis{};
    };
    std::deque<QueuedUnreliable> m_UnreliableOut;
    std::vector<std::vector<uint8_t>> m_FirstPoses;
    std::vector<std::vector<uint8_t>> m_MotionExtras;
    std::deque<Message> m_Inbox;

    double m_NextCopy=0.;
    double m_LastSendTime = -1.0;
    double m_LastReceiveTime = 0.0;
    double m_SmoothedRtt = -1.0;
    double m_RttDeviation = 0.0;
    double m_Ping = -1.0;
    bool m_Overflowed = false;
    // Loss: the partner's sequence numbers seen against those that should have come, by windows.
    uint32_t m_LossExpected = 0;
    uint32_t m_LossReceived = 0;
    bool m_LossKnown = false;
    void CountArrival(uint32_t p_Expected);

    ConnectionStats m_Stats;
};

// True if a is newer than b with 16-bit wraparound.
inline bool SeqGreater(uint16_t a, uint16_t b) {
    return ((a > b) && (a - b <= 32768)) || ((a < b) && (b - a > 32768));
}

} // namespace coop
