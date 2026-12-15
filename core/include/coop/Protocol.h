#pragma once

#include <array>
#include <variant>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "Bytes.h"
#include "Math.h"

namespace coop {

// Bump on any wire format change. Peers with different values refuse to connect.
// 2: clients only follow the host within the same location, and report their own scene.
// 9: chat, marks, loading notices, knock-outs, compact NPC snapshots.
// 10: player status (alerts, menus, mission stats), mark kinds, what a loading partner loads.
// 11: the host's mod version in Welcome, a player's colour and "away" in their status.
// 16: NPC poses carry only the bones that changed (MsgNpcPose); item and body rest places.
// 19: 0.15.0 (Steam addresses, NPC ownership ranges, deaths told by the game that killed): 0.14.0 can't
//     join it (it would share NPCs by other rules), and updates itself.
// 20: epoch-scoped world changes, per-guard focus and paged alert snapshots.
// 21: scene-local alarm, evacuation and storage devices.
// 22: reversible sirens, one-shot container tracks and redundant evacuation waypoints.
// 23: per-group crowd evacuation, route nodes and host-confirmed VIP destinations.
// 24: owner-scoped NPC action transitions with scene object and pose anchors.
// 25: shared intel, speaking actors and co-op save positions.
// 30: application receipts for persistent scene actions and journal reconciliation.
// 31: authoritative scripted-actor classification in claims and owner samples.
// 32: explicit NPC authority generations and ownership reconciliation.
// 33: immutable, instance-scoped native terminal outcomes.
// 34: join-scoped datagrams and reversible stock hand-in state.
// 35: authoritative branch selection for authored state controllers.
// 36: ordered current wearer and reversible mission-role eligibility.
// 37-39: screenplay decisions, live cues and actor movement presets.
// 40: reversible actor keyword membership, keyed by actor and authored name.
// 41: temporary performer state and generation-scoped movement refresh requests.
// 42: resume destination and scene identity travel together, before readiness.
// 43: publish an ordered set of host decisions in one reliable message.
// 44: transient native action windows and explicit timer cancellation.
// 45: each NPC delta names its full pose. Pose repair leaves routes intact.
// 46: a same-scene re-entry requires a reply to the current load ticket.
// 47: acknowledge the exact ordered operations accepted in each guest batch.
// 48: patient countdown and explicit hand-in ownership.
// 49: the hero pose and its reliable bone layout share a revision.
// 50: speaker requests refer to an owner generation and its observed movement clock.
// 51: shared route availability after streaming loss, confirmed by a host handoff.
// 52: independently decodable packed pose words and sparse bone masks.
constexpr uint32_t kProtocolVersion = 52;
constexpr uint8_t kRescueSeconds=120;
constexpr float kRescueReach=2.5f;

constexpr uint16_t kDefaultPort = 47047;
constexpr size_t kMaxPacketSize = 1200;
constexpr size_t kMaxMessageSize = 1100;
constexpr size_t kMaxStringLen = 512;
constexpr size_t kMaxBricks = 64;
constexpr size_t kMaxEventJson = 900;
constexpr uint16_t kMaxNpcsPerSnapshot = 28;
constexpr uint16_t kMaxAlerts = 160;
// 4 bytes a bone; HITMAN's human rig has 231.
constexpr uint16_t kMaxPoseBones = 256;

enum class MsgType : uint8_t {
    Hello = 1,
    Welcome,
    Reject,
    Disconnect,
    SceneInfo,
    SceneReady,
    AvatarState,
    Outfit,
    NpcSnapshot,
    NpcDied,
    NpcKillRequest,
    MissionEvent,
    Pose,
    VictimPose,
    Item,
    Alerts,
    Skeleton,
    NpcOwners,
    NpcPose,
    Pause,
    Restart,
    Chat,
    Mark,
    Busy,
    NpcKnockedOut,
    PlayerState,
    NpcCheck,
    NpcClaim,
    GuardFocus,
    VictimEnd,
    SceneDevice,
    NpcDecisions,
    ResumeScene,
    DepositPose,
    Wardrobe,
    Hearing,
    NativeRating,
    WorldBatch,
    WorldReceipt,
    WorldDigest,
    SceneBindings,
    NpcResample,
    DeviceCommit,
    RouteAvailability,
    Count,
};

const char* MsgTypeName(MsgType p_Type);

struct SceneDesc {
    std::string scene;
    std::vector<std::string> bricks;
    std::string codename;
    std::string contract; // verified mission UUID from local gameplay telemetry, when available
    static bool ValidId(std::string_view id);

    // The same scene with the same mission bricks, in any order. The bricks each game picks for its
    // own PC (see IsMachineBrick) are left out: two PCs often don't agree on them.
    bool SameAs(const SceneDesc& p_Other) const;
    bool Empty() const { return scene.empty(); }

    // A brick the game adds for this PC, not for the mission: the simulation quality ones some
    // missions have (New York, Whittleton Creek, Miami...), chosen by the CPU's core count:
    // "intel_6core_skunk.brick", "scenario_flamingo_intel_8cores.brick".
    static bool IsMachineBrick(const std::string& p_Brick);
    // The same scene, its bricks apart by a difficulty's ("difficulty_hard_vermont_skunk.brick").
    bool DiffersInDifficulty(const SceneDesc& p_Other) const;
    // The mission bricks: lowercase and sorted, machine bricks left out.
    std::vector<std::string> MissionBricks() const;

    // The mission's location folder, lowercase: "paris" for ".../scenes/missions/paris/...".
    // Empty when the scene isn't under scenes/missions/.
    std::string Location() const;

    // Both scenes are at the same, known location. Every mission at a location comes with that
    // location, so a player who could start one mission there owns the others too.
    bool SameLocationAs(const SceneDesc& p_Other) const;
};

// "Sapienza" for "coastaltown"; falls back to the folder name.
std::string LocationDisplayName(const std::string& p_Location);

struct OutfitDesc {
    std::string repositoryId; // GUID string of the global outfit kit
    int32_t charset = 0;
    int32_t variation = 0;

    bool operator==(const OutfitDesc& p_Other) const {
        return repositoryId == p_Other.repositoryId && charset == p_Other.charset && variation == p_Other.variation;
    }

    bool operator!=(const OutfitDesc& p_Other) const { return !(*this == p_Other); }
};

enum NpcFlags : uint8_t {
    NpcFlag_Alive = 1 << 0,
    NpcFlag_Pacified = 1 << 1,
};

// Only observed activity. An alert level alone never selects a cover or a suspect.
enum class NpcTask : uint8_t { None, Approach, Acting, Investigate, Cover, Dialogue, Count };
struct NpcAction {
    NpcTask task = NpcTask::None;
    uint64_t object = 0;
    uint8_t tension = 0;
    bool Active() const { return task != NpcTask::None || tension != 0; }
    bool operator==(const NpcAction&) const = default;
};

struct NpcDecision {
    uint64_t id = 0;
    uint32_t generation = 0;
    NpcAction action;
    Transform xf;
};

struct MsgNpcDecisions {
    static constexpr size_t Limit = 24;
    uint32_t epoch = 0, timeMs = 0;
    std::vector<NpcDecision> entries;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Proof observed by the host inside its own mission. It is never populated
// from movement packets. Two concurrent plays cannot resolve each other.
struct ScreenplayStart {
    uint64_t group{};
    uint32_t visit{},revision{};
};

struct NpcState {
    uint64_t id = 0; // entity id from the scene template, identical on both machines for the same scene
    Transform xf;
    uint8_t flags = 0;
    uint8_t tension = 0; // its own alert level (EGameTension) in the lister's game; not sent

    // Optional previous waypoint from the same owner, at snapshot time minus routeGapMs.
    uint8_t routeGapMs = 0;
    Transform routePrevious {};
    bool evacuationActor = false; // local SDK classification only, never supplied by a peer
    NpcAction action {}; // local evidence, sent separately from movement
    bool poseObserved = false;
    bool storyPrincipal = false; // observed native role, carried only by its owner
    uint32_t generation = 0;
    uint8_t segment = 0;
    uint64_t localInstance = 0; // native lifetime token on this PC only, excluded from the wire
    bool screenplayPerformer=false; // Live owner observation. Expires with the movement stream.
    ScreenplayStart localStart{}; // local only, like localInstance
    bool Alive() const { return (flags & NpcFlag_Alive) != 0; }
};

struct MsgHello {
    uint32_t protocol = kProtocolVersion;
    std::string modVersion;
    std::string gameVersion;
    std::string playerName;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgWelcome {
    std::string hostName;
    std::string gameVersion;
    std::string modVersion;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgReject {
    std::string reason;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgSceneInfo {
    uint32_t epoch = 0;
    SceneDesc scene;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r, bool legacy);
    bool Read(ByteReader& r) { return Read(r,false); }
};

// Client to host: our 47 hit (shot, threw something at, struck) an NPC the host's game runs. The
// hit lands in our game, where the NPC was a puppet whose own AI was off: it ignored knock-outs. The
// client runs it from that moment (it is un-puppeted at once), and the host hands it over.
struct MsgNpcClaim {
    uint32_t epoch = 0;
    uint64_t id = 0;
    // How long the claim is for, in tenths of a second (a hit: 3 s; an NPC looking into a noise
    // its game heard: the length of an investigation).
    uint16_t tenths = 30;
    bool story = false;
    uint32_t generation = 0, observedMs = 0; // story only, never a native handle

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Live only. MsgSceneInfo is also part of older sidecars and must keep
// its exact binary layout. The destination belongs to the guest only.
struct MsgResumeScene {
    MsgSceneInfo info;
    Transform destination;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgSceneReady {
    uint32_t epoch = 0;
    // Nonzero when a guest retires a previous local visit and when the
    // host acknowledges that visit after sending the current descriptor.
    uint32_t loadTicket = 0;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgWardrobe {
    enum : uint8_t { Drop, Request, Grant, Consume, Failed };
    uint32_t epoch = 0, id = 0;
    uint8_t op = Drop;
    Transform xf;
    OutfitDesc outfit;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgAvatarState {
    uint32_t epoch = 0;
    uint32_t timeMs = 0; // sender clock
    Transform xf;
    uint32_t heldKey = 0;
    Transform heldLocal {};
    std::string heldRepository; // Same datagram as the visual transform.
    uint32_t downId = 0, assistId = 0;
    uint8_t rescueProgress = 0;
    uint8_t secondsLeft = 0; // only sent while down, on the patient clock
    uint8_t incapacitated = 0;
    uint8_t hasCamera = 0;
    Transform camera;
    uint64_t receiver = 0; // optional scene accessory, never a repository or an inventory item

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// The sender's 47's skeleton pose, sent unreliably at the avatar rate.
struct MsgPose {
    uint32_t epoch = 0;
    uint32_t timeMs = 0; // sender clock, same as MsgAvatarState
    Pose pose;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Do not change the body record embedded in victim and NPC packets.
struct MsgHeroPose : MsgPose {
    uint32_t layout=0;
    void Write(ByteWriter& w) const { w.U32(layout); MsgPose::Write(w); }
    bool Read(ByteReader& r) { return r.U32(layout) && MsgPose::Read(r); }
    bool Matches(uint32_t current,size_t bones) const {
        return layout==current && (!bones || bones==pose.rotations.size());
    }
};

// An NPC the sender's 47 is taking down or dragging: its pose and place, so the other machine
// plays the same choke, kill or drag on its copy of that NPC. Unreliable, at the avatar rate.
struct MsgVictimPose {
    static constexpr uint8_t Dragging = 1 << 2;
    static constexpr uint8_t Dumping = 1 << 3;
    MsgPose body; // epoch, sender time and the NPC's pose
    uint64_t id = 0;
    Transform xf;
    uint8_t flags = 0; // NpcFlag_* plus Dragging

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// An NPC's skeleton pose, from the game that runs it, for its puppet in the other game. Most of
// a walking NPC's 231 bones (face, fingers) hardly move, so after a full pose only the bones that
// changed since that full pose go (a bit for each bone says which). No
// intermediate unreliable message is required to reconstruct a delta.
struct MsgNpcPose {
    uint32_t epoch = 0;
    uint32_t timeMs = 0;
    uint64_t id = 0;
    bool full = true;
    uint16_t boneCount = 0;         // the whole skeleton's
    Vec3 rootPos, pelvisPos;        // sent to the millimetre
    std::vector<uint8_t> changed;   // !full: one bit a bone, (boneCount + 7) / 8 bytes
    std::vector<Quat> rotations;    // full: every bone; else the changed ones, in bone order
    uint32_t generation = 0;
    uint8_t segment = 0;

    NpcVisual visual{};
    uint16_t baseAgeMs=0; // deltas only, measured on the wrapping sender clock
    // Bound the amount of decoded work lost together in one datagram.
    size_t ExpandedSize() const {
        return 36u+(visual.key?24u:0u)+(full?0u:2u+(boneCount+7u)/8u)+4u*rotations.size();
    }
    // Lays this over p_Base (the receiver's last full pose of this NPC). False if it can't be.
    bool ApplyTo(Pose& p_Base) const;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgOutfit {
    OutfitDesc outfit;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Separate from the outfit embedded in old wardrobe sidecars.
struct MsgWornOutfit {
    uint32_t epoch=0;
    uint64_t revision=0;
    std::string professionKit; // exact native kit, empty if the wearer is unavailable
    MsgOutfit appearance;
    // The sample changes independently of the worn outfit. Each key identifies
    // the local hero predicate of one placed stock outfit objective.
    uint64_t sample=1;
    std::vector<uint64_t> conditions;
    static constexpr size_t MaxConditions=96;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// An observer may ask for a new baseline, never supply a replacement
// transform or change who is allowed to control the actor.
struct MsgNpcResample {
    struct Entry {
        uint64_t id;
        uint32_t generation;
        uint32_t observedMs;
        uint8_t segment;
        bool poseOnly=false; // observedMs names the exact missing full pose
    };
    static constexpr size_t Limit=16;
    uint32_t epoch=0;
    std::vector<Entry> entries;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgNpcSnapshot {
    uint32_t epoch = 0;
    uint32_t tick = 0;
    uint32_t timeMs = 0; // sender clock, for playing it back smoothly
    std::vector<NpcState> npcs;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};



enum ItemFlags : uint8_t {
    ItemFlag_Taken = 1 << 0, // in someone's hands or pockets, so gone from the world
    // Not an item but a door (id: its scene key), opened or closed by that player.
    ItemFlag_Door = 1 << 1,
    ItemFlag_DoorOpen = 1 << 2,
    ItemFlag_DoorFromFront = 1 << 3, // the player was on the door's +Y side
    // Not an item but a body (id: the NPC's), moved in the sender's game since it went down
    // (dragged, dumped) and at rest now, at xf. The receiver moves its own there (see SdkWorld).
    ItemFlag_Body = 1 << 4,
    ItemFlag_BodyHidden = 1 << 5, // put away there: in a closet, a container, over a ledge
    // At rest: an item that stopped moving, or a body that came to lie still in the game it fell
    // in. The receiver holds its copy there a while against its own physics.
    ItemFlag_Rest = 1 << 6,
    // Host-only outcome of an exact physical give. Still absent from the
    // floor, but the original pickup no longer authorizes another give.
    ItemFlag_Transferred = 1 << 7,
};

// An item from the scene (same entity id on both machines) that a player took, or put back into
// the world (dropped, placed, thrown: then sent again as it moves, until it settles).
struct ItemChange {
    uint64_t id = 0;
    uint8_t flags = 0;
    Transform xf;

    std::string repository; // type of a loose dynamic item, for the receiving world's inventory
    bool Taken() const { return (flags & ItemFlag_Taken) != 0; }
    bool Transferred() const { return (flags & ItemFlag_Transferred) != 0; }
};

// The controller and its selected destination use distinct slots in the
// existing journal. This mapping works in either direction.
constexpr uint64_t RefugeKey(uint64_t controller) { return controller ^ 0xe71af62c9b817525ull; }

// Separate the per-actor variation register from native scene object keys.
constexpr uint64_t ActorVariationKey(uint64_t actor) { return actor ^ 0x7984b0d1db7e3095ull; }

enum class DeviceKind : uint8_t {
    Fire, Zone, VIP, Lockdown, Container, Siren, Dump, Enter, Leave, Crowd,
    CrowdGroup, EvacNode, Refuge, Intel, Investigation, Camera, Recorder, Story, StoryStage, StoryCompleted, StoryPrerequisite, StoryTerminal, HandIn, StoryRoute, StoryChoice, StoryCue, ActorVariation, ActorKeyword, TimedAction, AppliedItem, UseWindow, Count
};

struct MsgSceneDevice {
    uint32_t epoch = 0, revision = 0;
    uint64_t key = 0;
    DeviceKind kind = DeviceKind::Fire;
    bool active = false; // container: native full signal or all slots accounted for
    uint8_t capacity = 0;
    uint64_t first = 0, second = 0; // storage: NPCs; Refuge: first is the selected scene node
    bool flush = false; // request only, never part of a snapshot
    uint64_t wearRevision = 0; // only profession-qualified StoryChoice messages
    uint32_t cueAnchor = 0; // live host cue: revision of the originating screenplay decision
    uint32_t companionRevision=0; // paired StoryChoice only, bound to the other controller's visit
    bool OrderedUse() const {
        return kind==DeviceKind::AppliedItem || kind==DeviceKind::TimedAction || kind==DeviceKind::HandIn;
    }
    bool Pulse() const {
        return kind == DeviceKind::UseWindow || kind == DeviceKind::StoryCue || kind == DeviceKind::Dump || kind == DeviceKind::Enter || kind == DeviceKind::Leave || kind == DeviceKind::Crowd;
    }
    bool HostOnlyState() const {
        return kind==DeviceKind::EvacNode || kind==DeviceKind::Refuge || kind==DeviceKind::StoryRoute ||
               kind==DeviceKind::ActorVariation || kind==DeviceKind::ActorKeyword;
    }
    int RestoreOrder() const {
        if (kind==DeviceKind::ActorKeyword) return 7;
        if (kind==DeviceKind::ActorVariation) return 6; // authored starts may select an earlier preset
        if (kind==DeviceKind::StoryRoute) return second ? 5 : 4;
        if (kind==DeviceKind::EvacNode || kind==DeviceKind::StoryPrerequisite) return 0;
        if (kind==DeviceKind::StoryTerminal) return 3;
        return kind==DeviceKind::Refuge ? 2 : 1;
    }
    bool StoryFact() const {
        return active && (kind==DeviceKind::StoryTerminal || kind==DeviceKind::Story || kind==DeviceKind::StoryStage ||
            kind==DeviceKind::StoryCompleted || kind==DeviceKind::StoryPrerequisite || kind==DeviceKind::Intel || kind==DeviceKind::Investigation);
    }
    bool SecurityFact() const { return active && (kind==DeviceKind::Camera || kind==DeviceKind::Recorder); }
    bool RecoverableFact() const { return StoryFact() || SecurityFact(); }
    bool EnvironmentState() const {
        switch (kind) {
            case DeviceKind::Fire: case DeviceKind::Zone: case DeviceKind::VIP:
            case DeviceKind::Lockdown: case DeviceKind::Siren: case DeviceKind::Container:
            case DeviceKind::CrowdGroup: case DeviceKind::EvacNode: case DeviceKind::Refuge: case DeviceKind::HandIn: case DeviceKind::StoryRoute: case DeviceKind::ActorVariation: case DeviceKind::ActorKeyword:
            case DeviceKind::TimedAction: case DeviceKind::AppliedItem:
                return true;
            default: return false;
        }
    }
    bool operator==(const MsgSceneDevice&) const = default;
    bool Valid() const;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgItem {
    uint32_t epoch = 0;
    ItemChange change;
    uint32_t revision = 0; // client's observed version, or host's committed version
    uint8_t author = 0;
    bool restore = false;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r, bool legacy);
    bool Read(ByteReader& r) { return Read(r,false); }
};

struct MsgNpcDied {
    uint32_t epoch = 0;
    uint64_t id = 0;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

using WorldAction = std::variant<MsgItem, MsgSceneDevice, MsgNpcDied>;

// All records are validated before the first one is installed. Only
// durable host decisions are permitted. Requests still use WorldBatch.
struct MsgDeviceCommit {
    static constexpr size_t Limit=8;
    std::vector<MsgSceneDevice> states;
    bool Valid() const;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgWorldReceipt {
    uint32_t epoch = 0;
    uint64_t serial = 0;
    void Write(ByteWriter& w) const { w.U32(epoch); w.U64(serial); }
    bool Read(ByteReader& r) { return r.U32(epoch) && epoch && r.U64(serial) && serial; }
};

struct MsgWorldBatch {
    static constexpr size_t Limit = 8;
    MsgWorldReceipt receipt;
    std::vector<WorldAction> actions;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Host response only. A matching value in a broadcast is not proof of
// authorship. Zero means the host did not commit this slot as a new action.
struct MsgWorldDecision {
    MsgWorldReceipt receipt;
    std::array<uint32_t,MsgWorldBatch::Limit> revisions{};
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// A live advertisement of optional native bindings, scoped to this mission.
struct MsgSceneBindings {
    static constexpr size_t PerPage=96, MaxPages=64;
    uint32_t epoch=0, revision=0;
    uint8_t page=0, pages=1;
    std::vector<uint64_t> keys;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Inventory, doors, moved bodies, scene devices, confirmed NPC deaths.
struct MsgWorldDigest {
    uint32_t epoch = 0;
    std::array<uint64_t,6> sums{};
    void Write(ByteWriter& w) const {
        w.U32(epoch);
        for (auto sum : sums) w.U64(sum);
    }
    bool Read(ByteReader& r) {
        if (!r.U32(epoch) || !epoch) return false;
        for (auto& sum : sums) if (!r.U64(sum)) return false;
        return true;
    }
};

// An NPC that is alert in the sender's game, by its own doing there: how alert (EGameTension,
// above ambient). The receiver keeps its copy at least that alert.
enum class HearingMix : uint8_t { Unknown, Normal, Silenced };
struct NpcAlert {
    uint64_t id = 0;
    uint8_t tension = 0;
    bool hearing = false; // local overlay only, not part of MsgAlerts
    HearingMix mix = HearingMix::Unknown; // from the reliable owner record
};

// Native changes only. Noisemaker profile is metadata, never a command to
// generate a new in-world stimulus or a sighting on the receiving machine.
struct HeardNpc {
    uint64_t id = 0;
    uint8_t level = 0; // 0 releases the overlay, 1 = observed action only
    HearingMix mix = HearingMix::Unknown;
    bool operator==(const HeardNpc&) const = default;
};
struct MsgHearing {
    uint32_t epoch = 0, timeMs = 0;
    static constexpr size_t Limit = 96;
    std::vector<HeardNpc> entries;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Every NPC alert in the sender's game, a few times a second (unreliable: the next one replaces it).
struct MsgAlerts {
    uint32_t epoch = 0;
    std::vector<NpcAlert> alerts;
    uint32_t serial = 0;
    uint8_t page = 0;
    uint8_t pages = 1;
    static constexpr size_t PerPage = 112;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// The sender's 47's skeleton: each bone's parent (-1 for the root), the layout its poses are in.
// It changes with some outfits, so it is sent again whenever it does (reliable).
// Outfit data is also embedded in old wardrobe sidecars. Scope the network
// representation separately so those save records retain their original layout.
template<class T> struct SceneAppearance {
    uint32_t epoch = 0;
    T data;
    void Write(ByteWriter& w) const { w.U32(epoch); data.Write(w); }
    bool Read(ByteReader& r) { return r.U32(epoch) && epoch && data.Read(r); }
};

struct MsgSkeleton {
    std::vector<int16_t> parents;
    uint32_t layout=0; // zero denotes poses before the first binding
    bool Newer(uint32_t current) const {
        return layout && (!current || (layout!=current && uint32_t(layout-current)<0x80000000u));
    }

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Shared NPCs: each one is run by one player's game, its owner (whoever is nearer, decided by the
// host), and played as a puppet in the other's.
enum NpcOwner : uint8_t {
    NpcOwner_Host = 0,
    NpcOwner_Client = 1,
};

// Only a named sighting carries a position. Tension alone must never reveal a moving player.
struct MsgGuardFocus {
    static constexpr uint8_t None = 2;
    uint32_t epoch = 0;
    uint64_t id = 0;
    uint8_t target = None;
    bool seen = false;
    Vec3 lastSeen {};
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgVictimEnd {
    uint32_t epoch = 0;
    uint64_t id = 0;
    uint32_t timeMs = 0;
    void Write(ByteWriter& w) const { w.U32(epoch); w.U64(id); w.U32(timeMs); }
    bool Read(ByteReader& r) { return r.U32(epoch) && r.U64(id) && id && r.U32(timeMs); }
};

// Guest -> host. A short-lived report about the last movement stream that
// both PCs saw. It cannot grant ownership or change native state on receipt.
struct MsgRouteAvailability {
    struct Entry {
        uint64_t id{};
        uint32_t generation{}, sampleMs{};
        bool guestPresent{};
    };
    static constexpr size_t Limit=48;
    uint32_t epoch{};
    std::vector<Entry> entries;
    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct NpcOwnership {
    uint64_t id = 0;
    uint8_t owner = NpcOwner_Host;
    uint32_t generation = 0;
    bool story = false;
    bool continuing = false;
};

constexpr size_t kMaxOwnershipsPerMsg = 80;

// Host -> client: owners that changed (an NPC not listed yet is the host's). Reliable.
// Every 10 s, where the sender's game has each NPC it lists (those it runs and those it plays as
// the receiver's puppets), so the receiver can measure how far apart the two games are. Only
// logged and shown (CO-OP > Diagnostics); unreliable, in parts of kMaxNpcChecksPerMsg.
constexpr size_t kMaxNpcChecksPerMsg = 48;
enum NpcCheckFlags : uint8_t {
    NpcCheck_Alive = 1 << 0,
    NpcCheck_Pacified = 1 << 1,
    NpcCheck_SenderRuns = 1 << 2,  // the sender's game runs it (its AI); else it's the receiver's
    NpcCheck_Puppet = 1 << 3,      // the sender plays it from the receiver's stream now
};
struct NpcCheckEntry {
    uint64_t id = 0;
    Vec3 pos;
    uint8_t flags = 0;
};
struct MsgNpcCheck {
    uint32_t epoch = 0;
    uint16_t round = 0;  // which check this part belongs to
    uint8_t part = 0;
    uint8_t parts = 1;
    uint16_t total = 0;  // NPCs in the whole check
    std::vector<NpcCheckEntry> npcs;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

struct MsgNpcOwners {
    uint32_t epoch = 0;
    std::vector<NpcOwnership> owners;
    bool repair = false;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// The sender's player has a pause menu open (1) or closed it (0). Reliable.
struct MsgPause {
    uint8_t paused = 0;

    void Write(ByteWriter& w) const { w.U8(paused); }
    bool Read(ByteReader& r) { return r.U8(paused) && paused <= 1; }
};

// The sender restarted this mission (the scene); the receiver restarts it too. Reliable.
struct MsgRestart {
    std::string scene;

    void Write(ByteWriter& w) const { w.Str(scene); }
    bool Read(ByteReader& r) { return r.Str(scene, 256); }
};

// A line of chat (or a quick message) from the sender's player. Reliable.
constexpr size_t kMaxChatLen = 160;

struct MsgChat {
    uint8_t quick = 0; // 1: one of the quick messages (shown highlighted)
    std::string text;

    void Write(ByteWriter& w) const { w.U8(quick); w.Str(text); }
    bool Read(ByteReader& r) { return r.U8(quick) && quick <= 1 && r.Str(text, kMaxChatLen); }
};

// The sender's player marked an NPC (by id) or, with id 0, a place, for the receiver to see. Reliable.
enum MarkKind : uint8_t {
    MarkKind_Normal = 0,
    MarkKind_Danger = 1, // explicit danger selection
    MarkKind_Remove = 2, // the sender took their mark back
};

struct MsgMark {
    uint32_t epoch = 0;
    uint64_t id = 0;
    Vec3 pos;
    uint8_t kind = MarkKind_Normal;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// The sender's game is about to stall (loading or clearing a mission) for up to that many seconds,
// so the receiver waits that long before calling it timed out; 0: busy no more. Reliable, flushed
// at once. With the loading stage it is at (LoadStage_*) and the scene it loads, if it knows.
enum LoadStage : uint8_t {
    LoadStage_None = 0,
    LoadStage_Clearing,
    LoadStage_Loading,
    LoadStage_Preparing,
    LoadStage_Activating,
    LoadStage_Starting,
    LoadStage_Count,
};

const char* LoadStageName(uint8_t p_Stage);

struct MsgBusy {
    uint16_t seconds = 0;
    uint8_t stage = LoadStage_None;
    std::string scene;

    void Write(ByteWriter& w) const { w.U16(seconds); w.U8(stage); w.Str(scene); }
    bool Read(ByteReader& r) { return r.U16(seconds) && seconds <= 600 && r.U8(stage) && stage < LoadStage_Count && r.Str(scene, 256); }
};

// What the sender's player is up to, and their mission so far: their part of the co-op HUD, the
// team's Silent Assassin watch and the debrief. Unreliable, a few times a second.
enum PlayerFlags : uint8_t {
    PlayerFlag_Trespassing = 1 << 0,
    PlayerFlag_EvidenceGone = 1 << 1, // camera footage of them destroyed or erased
    PlayerFlag_Away = 1 << 2,         // their game isn't the window in front (they tabbed out)
};

// The NPCs' alert level around the player, as the game names it ("Ambient", "AlertedLow", ...).
enum Threat : uint8_t {
    Threat_Calm = 0,
    Threat_AlertedLow,
    Threat_AlertedHigh,
    Threat_Hunted,
    Threat_Arrest,
    Threat_Combat,
    Threat_Count,
};

struct PlayerStats {
    uint16_t kills = 0;          // everyone they killed (targets too)
    uint16_t targets = 0;
    uint16_t knockouts = 0;
    uint16_t nonTargetKills = 0;
    uint16_t spotted = 0;        // times an NPC spotted them
    uint16_t bodiesFound = 0;
    uint16_t recorded = 0;       // times a security camera caught them
    uint16_t challenges = 0;

    bool operator==(const PlayerStats&) const = default;
};

// The original HUD has independent flags for disqualification and recording.
// Zero means that this build has no matching controller, never a green icon.
enum NativeRatingFlag : uint8_t {
    RatingKnown=1, RatingLost=2, RatingRecorded=4
};
constexpr bool RatingValid(uint8_t bits) {
    return bits==0 || ((bits&RatingKnown)!=0 && bits<=7);
}
constexpr uint8_t TeamRating(uint8_t mine,uint8_t theirs) {
    return mine && theirs && RatingValid(mine) && RatingValid(theirs) ? uint8_t(mine|theirs) : 0;
}
struct MsgNativeRating {
    uint32_t epoch=0;
    uint8_t bits=0;
    void Write(ByteWriter& w) const { w.U32(epoch); w.U8(bits); }
    bool Read(ByteReader& r) {
        return r.U32(epoch) && epoch && r.U8(bits) && RatingValid(bits);
    }
};

struct MsgPlayerState {
    uint8_t flags = 0;
    uint8_t threat = Threat_Calm;
    uint8_t menu = 0;            // the game menu they have open (EGameUIMenu + 1), 0: none
    uint32_t colour = 0;         // the colour they picked for themselves (0xRRGGBB), 0: the default
    PlayerStats stats;
    std::string heldItem;        // the item in their 47's hands (its repository id), empty: none

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
    uint8_t health = 255; // 0..100; 255 if the current SDK cannot read it
    bool operator==(const MsgPlayerState&) const = default;
};

struct MsgMissionEvent {
    std::string name;
    std::string json;
    uint32_t epoch = 0;

    void Write(ByteWriter& w) const;
    bool Read(ByteReader& r);
};

// Quaternion components quantized to int16, renormalized on read.
void WriteTransform(ByteWriter& w, const Transform& p_Xf);
bool ReadTransform(ByteReader& r, Transform& p_Xf);

// Decode a message payload into T. Fails on trailing garbage too.
template <class T>
bool Decode(const std::vector<uint8_t>& p_Payload, T& p_Out) {
    ByteReader s_Reader(p_Payload);
    return p_Out.Read(s_Reader) && s_Reader.AtEnd();
}

template <class T>
std::vector<uint8_t> Encode(const T& p_Msg) {
    ByteWriter s_Writer;
    p_Msg.Write(s_Writer);
    return std::move(s_Writer.Data());
}

} // namespace coop
