#include "coop/Protocol.h"
#include "coop/ActorKeywords.h"
#include "coop/PosePacking.h"
#include <bit>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <string_view>
#include <utility>

namespace coop {

const char* MsgTypeName(MsgType p_Type) {
    switch (p_Type) {
        case MsgType::Hello: return "Hello";
        case MsgType::Welcome: return "Welcome";
        case MsgType::Reject: return "Reject";
        case MsgType::Disconnect: return "Disconnect";
        case MsgType::SceneInfo: return "SceneInfo";
        case MsgType::SceneReady: return "SceneReady";
        case MsgType::AvatarState: return "AvatarState";
        case MsgType::Outfit: return "Outfit";
        case MsgType::NpcSnapshot: return "NpcSnapshot";
        case MsgType::NpcDied: return "NpcDied";
        case MsgType::NpcKillRequest: return "NpcKillRequest";
        case MsgType::MissionEvent: return "MissionEvent";
        case MsgType::Item: return "Item";
        case MsgType::Alerts: return "Alerts";
        case MsgType::Skeleton: return "Skeleton";
        case MsgType::NpcOwners: return "NpcOwners";
        case MsgType::NpcPose: return "NpcPose";
        case MsgType::Pause: return "Pause";
        case MsgType::Restart: return "Restart";
        case MsgType::Chat: return "Chat";
        case MsgType::Mark: return "Mark";
        case MsgType::Busy: return "Busy";
        case MsgType::NpcKnockedOut: return "NpcKnockedOut";
        case MsgType::PlayerState: return "PlayerState";
        case MsgType::NpcCheck: return "NpcCheck";
        case MsgType::NpcClaim: return "NpcClaim";
        case MsgType::GuardFocus: return "GuardFocus";
        case MsgType::VictimEnd: return "VictimEnd";
        case MsgType::SceneDevice: return "SceneDevice";
        case MsgType::Hearing: return "Hearing";
        case MsgType::WorldBatch: return "WorldBatch";
        case MsgType::WorldReceipt: return "WorldReceipt";
        case MsgType::WorldDigest: return "WorldDigest";
        case MsgType::SceneBindings: return "SceneBindings";
        case MsgType::NpcResample: return "NpcResample";
        case MsgType::DeviceCommit: return "DeviceCommit";
        case MsgType::RouteAvailability: return "RouteAvailability";
        case MsgType::NativeRating: return "NativeRating";
        case MsgType::NpcDecisions: return "NpcDecisions";
        case MsgType::ResumeScene: return "ResumeScene";
        case MsgType::DepositPose: return "DepositPose";
        case MsgType::Wardrobe: return "Wardrobe";
        case MsgType::Pose: return "Pose";
        case MsgType::VictimPose: return "VictimPose";
        default: return "Unknown";
    }
}

static bool EqualsIgnoreCase(const std::string& a, const std::string& b) {
    if (a.size() != b.size())
        return false;

    for (size_t i = 0; i < a.size(); ++i) {
        const auto ca = static_cast<unsigned char>(a[i]);
        const auto cb = static_cast<unsigned char>(b[i]);

        if (std::tolower(ca) != std::tolower(cb))
            return false;
    }

    return true;
}

// Glacier resource paths are case-insensitive ("_PRO" and "_pro" both appear).
static std::string Lower(std::string p_Text) {
    for (auto& c : p_Text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    return p_Text;
}

static std::string_view FileName(std::string_view p_Path) {
    const auto s_Slash = p_Path.find_last_of("/\\");
    return s_Slash == std::string_view::npos ? p_Path : p_Path.substr(s_Slash + 1);
}

bool SceneDesc::IsMachineBrick(const std::string& p_Brick) {
    // "intel_", a core count, "core": every simulation quality brick in the game's missions is
    // named so (from the missions' own brick lists).
    const std::string s_Lower = Lower(p_Brick);
    const std::string_view s_Name = FileName(s_Lower);

    for (size_t s_At = s_Name.find("intel_"); s_At != std::string_view::npos; s_At = s_Name.find("intel_", s_At + 1)) {
        size_t s_End = s_At + 6;

        while (s_End < s_Name.size() && std::isdigit(static_cast<unsigned char>(s_Name[s_End])))
            ++s_End;

        if (s_End > s_At + 6 && s_Name.substr(s_End, 4) == "core")
            return true;
    }

    return false;
}

std::vector<std::string> SceneDesc::MissionBricks() const {
    std::vector<std::string> s_Out;

    for (const auto& s_Brick : bricks)
        if (!IsMachineBrick(s_Brick))
            s_Out.push_back(Lower(s_Brick));

    std::sort(s_Out.begin(), s_Out.end());
    return s_Out;
}

bool SceneDesc::ValidId(std::string_view id) {
    if (id.size()!=36 || id=="00000000-0000-0000-0000-000000000000") return false;
    for (size_t i=0; i<id.size(); ++i) {
        const auto c=static_cast<unsigned char>(id[i]);
        if ((i==8 || i==13 || i==18 || i==23) ? c!='-' : !std::isxdigit(c)) return false;
    }
    return true;
}

bool SceneDesc::SameAs(const SceneDesc& p_Other) const {
    return (contract.empty() || p_Other.contract.empty() || EqualsIgnoreCase(contract,p_Other.contract)) &&
        EqualsIgnoreCase(scene, p_Other.scene) && MissionBricks() == p_Other.MissionBricks();
}

bool SceneDesc::DiffersInDifficulty(const SceneDesc& p_Other) const {
    if (!EqualsIgnoreCase(scene, p_Other.scene))
        return false;

    const auto s_Mine = MissionBricks();
    const auto s_Theirs = p_Other.MissionBricks();
    std::vector<std::string> s_Apart;
    std::set_symmetric_difference(s_Mine.begin(), s_Mine.end(), s_Theirs.begin(), s_Theirs.end(), std::back_inserter(s_Apart));

    return std::any_of(s_Apart.begin(), s_Apart.end(), [](const std::string& p_Brick) {
        return FileName(p_Brick).substr(0, 11) == "difficulty_";
    });
}

std::string SceneDesc::Location() const {
    std::string s_Lower = scene;

    for (auto& c : s_Lower)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    static constexpr std::string_view c_Marker = "/scenes/missions/";
    const auto s_Start = s_Lower.find(c_Marker);

    if (s_Start == std::string::npos)
        return {};

    const auto s_From = s_Start + c_Marker.size();
    const auto s_End = s_Lower.find('/', s_From);

    if (s_End == std::string::npos || s_End == s_From)
        return {};

    return s_Lower.substr(s_From, s_End - s_From);
}

bool SceneDesc::SameLocationAs(const SceneDesc& p_Other) const {
    const std::string s_Mine = Location();
    return !s_Mine.empty() && s_Mine == p_Other.Location();
}

std::string LocationDisplayName(const std::string& p_Location) {
    // Folder names as they appear in scene paths (checked against the missions' scene paths in
    // Peacock's contract data).
    // Only used in messages, never to decide anything; unknown folders are shown as-is.
    static const std::pair<std::string_view, std::string_view> c_Names[] = {
        { "thefacility", "ICA Facility" }, { "paris", "Paris" }, { "coastaltown", "Sapienza" },
        { "marrakesh", "Marrakesh" }, { "bangkok", "Bangkok" }, { "colorado", "Colorado" },
        { "hokkaido", "Hokkaido" }, { "miami", "Miami" }, { "colombia", "Santa Fortuna" },
        { "mumbai", "Mumbai" }, { "skunk", "Whittleton Creek" }, { "northamerica", "Whittleton Creek" },
        { "theark", "Isle of Sgail" }, { "northsea", "Isle of Sgail" }, { "sheep", "Hawke's Bay" },
        { "hawk", "Himmelstein" }, { "salty", "Hantu Port" }, { "caged", "Siberia" }, { "snug", "the Safehouse" },
        { "greedy", "New York" }, { "opulent", "Haven Island" }, { "golden", "Dubai" },
        { "ancestral", "Dartmoor" }, { "edgy", "Berlin" }, { "wet", "Chongqing" },
        { "elegant", "Mendoza" }, { "trapped", "Carpathian Mountains" }, { "rocky", "Ambrose Island" },
    };

    for (const auto& [s_Folder, s_Name] : c_Names) {
        // Prefix match, so variants like "colorado_2" still get a name.
        if (p_Location.rfind(s_Folder, 0) == 0)
            return std::string(s_Name);
    }

    return p_Location.empty() ? std::string("an unknown location") : p_Location;
}

void WriteTransform(ByteWriter& w, const Transform& p_Xf) {
    w.F32(p_Xf.pos.x);
    w.F32(p_Xf.pos.y);
    w.F32(p_Xf.pos.z);

    const Quat s_Rot = Normalize(p_Xf.rot);
    const auto s_Quantize = [](float v) {
        return static_cast<int16_t>(std::lround(std::clamp(v, -1.f, 1.f) * 32767.f));
    };

    w.I16(s_Quantize(s_Rot.x));
    w.I16(s_Quantize(s_Rot.y));
    w.I16(s_Quantize(s_Rot.z));
    w.I16(s_Quantize(s_Rot.w));
}

bool ReadTransform(ByteReader& r, Transform& p_Xf) {
    int16_t s_Q[4];

    if (!r.F32(p_Xf.pos.x) || !r.F32(p_Xf.pos.y) || !r.F32(p_Xf.pos.z))
        return false;

    for (auto& s_Component : s_Q) {
        if (!r.I16(s_Component))
            return false;
    }

    // Positions in HITMAN levels stay well within a few km of the origin. Written so NaN fails too
    // (a NaN position handed to the game's physics can crash it).
    constexpr float c_MaxCoord = 100000.f;

    if (!(std::fabs(p_Xf.pos.x) <= c_MaxCoord) || !(std::fabs(p_Xf.pos.y) <= c_MaxCoord) || !(std::fabs(p_Xf.pos.z) <= c_MaxCoord))
        return r.Fail();

    p_Xf.rot = Normalize({ s_Q[0] / 32767.f, s_Q[1] / 32767.f, s_Q[2] / 32767.f, s_Q[3] / 32767.f });
    return true;
}

void MsgHello::Write(ByteWriter& w) const {
    w.U32(protocol);
    w.Str(modVersion);
    w.Str(gameVersion);
    w.Str(playerName);
}

bool MsgHello::Read(ByteReader& r) {
    return r.U32(protocol) && r.Str(modVersion, 64) && r.Str(gameVersion, 64) && r.Str(playerName, 64);
}

void MsgWelcome::Write(ByteWriter& w) const {
    w.Str(hostName);
    w.Str(gameVersion);
    w.Str(modVersion);
}

bool MsgWelcome::Read(ByteReader& r) {
    return r.Str(hostName, 64) && r.Str(gameVersion, 64) && r.Str(modVersion, 32);
}

void MsgReject::Write(ByteWriter& w) const {
    w.Str(reason);
}

bool MsgReject::Read(ByteReader& r) {
    return r.Str(reason, kMaxStringLen);
}

void MsgSceneInfo::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.Str(scene.scene);
    w.Str(scene.codename);
    w.U8(static_cast<uint8_t>(scene.bricks.size()));

    for (const auto& s_Brick : scene.bricks)
        w.Str(s_Brick);
    w.Str(scene.contract);
}

bool MsgSceneInfo::Read(ByteReader& r, bool legacy) {
    uint8_t s_Count;

    if (!r.U32(epoch) || !r.Str(scene.scene, kMaxStringLen) || !r.Str(scene.codename, 128) || !r.U8(s_Count))
        return false;

    if (s_Count > kMaxBricks)
        return r.Fail();

    scene.bricks.resize(s_Count);

    for (auto& s_Brick : scene.bricks) {
        if (!r.Str(s_Brick, kMaxStringLen))
            return false;
    }

    scene.contract.clear();
    if (legacy) return true;
    if (!r.Str(scene.contract,36) || (!scene.contract.empty() && !SceneDesc::ValidId(scene.contract))) return false;
    std::transform(scene.contract.begin(),scene.contract.end(),scene.contract.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    return true;
}

void MsgResumeScene::Write(ByteWriter& w) const {
    info.Write(w);
    WriteTransform(w,destination);
}

bool MsgResumeScene::Read(ByteReader& r) {
    return info.Read(r) && info.epoch && !info.scene.Empty() &&
        ReadTransform(r,destination) && !r.Remaining();
}

void MsgNpcClaim::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U64(id);
    w.U16(tenths);
    w.U8(story ? 1 : 0);
    if (story) { w.U32(generation); w.U32(observedMs); }
}

bool MsgNpcClaim::Read(ByteReader& r) {
    uint8_t role;
    if (!r.U32(epoch) || !r.U64(id) || !r.U16(tenths) || !r.U8(role) || role>1 || !id) return false;
    story=role!=0;
    generation=observedMs=0;
    return !story || (tenths>=1 && tenths<=1200 && r.U32(generation) && r.U32(observedMs));
}

void MsgSceneReady::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(loadTicket);
}

bool MsgSceneReady::Read(ByteReader& r) {
    return r.U32(epoch) && r.U32(loadTicket);
}

void MsgWardrobe::Write(ByteWriter& w) const {
    w.U32(epoch); w.U32(id); w.U8(op);
    if (op == Drop) { WriteTransform(w,xf); MsgOutfit{outfit}.Write(w); }
}
bool MsgWardrobe::Read(ByteReader& r) {
    if (!r.U32(epoch) || !r.U32(id) || !id || !r.U8(op) || op > Failed) return false;
    if (op != Drop) return true;
    MsgOutfit m;
    if (!ReadTransform(r,xf) || !m.Read(r) || m.outfit.repositoryId.empty()) return false;
    outfit = std::move(m.outfit);
    return true;
}

void MsgAvatarState::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(timeMs);
    WriteTransform(w, xf);
    w.U32(heldKey);
    if (heldKey) { w.Str(heldRepository); WriteTransform(w,heldLocal); }
    w.U32(downId); w.U32(assistId); w.U8(rescueProgress); w.U8(incapacitated);
    if (downId) w.U8(secondsLeft);
    w.U8(hasCamera);
    if (hasCamera) WriteTransform(w,camera);
    if (receiver) { w.U64(receiver); WriteTransform(w,heldLocal); }
}

bool MsgAvatarState::Read(ByteReader& r) {
    receiver=0; secondsLeft=0;
    heldRepository.clear();
    return r.U32(epoch) && r.U32(timeMs) && ReadTransform(r, xf) && r.U32(heldKey) &&
        (!heldKey || (r.Str(heldRepository,36) && heldRepository.size()==36 &&
        ReadTransform(r,heldLocal) && Distance({},heldLocal.pos) < 3.0f)) &&
        r.U32(downId) && r.U32(assistId) && r.U8(rescueProgress) && rescueProgress <= 100 &&
        !(downId && assistId) && (downId || !rescueProgress) && r.U8(incapacitated) && incapacitated <= 1 &&
        (!downId || (incapacitated && r.U8(secondsLeft) && secondsLeft<=kRescueSeconds)) &&
        r.U8(hasCamera) && hasCamera<=1 && (!hasCamera || (!downId && !incapacitated &&
        ReadTransform(r,camera) && Distance(camera.pos,xf.pos)<=12.f)) &&
        (!r.Remaining() || (!heldKey && !downId && !incapacitated && r.U64(receiver) && receiver &&
            ReadTransform(r,heldLocal) && Distance({},heldLocal.pos)<2.5f && !r.Remaining()));
}

void MsgVictimPose::Write(ByteWriter& w) const {
    body.Write(w);
    w.U64(id);
    WriteTransform(w, xf);
    w.U8(flags);
}

bool MsgVictimPose::Read(ByteReader& r) {
    return body.Read(r) && r.U64(id) && ReadTransform(r, xf) && r.U8(flags);
}

namespace {
int16_t Millimetres(float p_Metres) {
    return static_cast<int16_t>(std::clamp(std::lround(p_Metres * 1000.f), -32000L, 32000L));
}
}

bool MsgNpcPose::ApplyTo(Pose& p_Base) const {
    if (full) {
        p_Base.rotations = rotations;
    }
    else {
        if (p_Base.rotations.size() != boneCount || changed.size() != (boneCount + 7u) / 8u)
            return false;

        size_t s_Next = 0;

        for (size_t i = 0; i < boneCount; ++i) {
            if (!(changed[i / 8] & (1u << (i % 8))))
                continue;

            if (s_Next >= rotations.size())
                return false;

            p_Base.rotations[i] = rotations[s_Next++];
        }
    }

    p_Base.rootPos = rootPos;
    p_Base.pelvisPos = pelvisPos;
    p_Base.visual=visual;
    return true;
}

void MsgNpcPose::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(timeMs);
    w.U64(id);
    w.U32(generation); w.U8(segment);

    for (const Vec3* s_Pos : { &rootPos, &pelvisPos }) {
        w.U16(static_cast<uint16_t>(Millimetres(s_Pos->x)));
        w.U16(static_cast<uint16_t>(Millimetres(s_Pos->y)));
        w.U16(static_cast<uint16_t>(Millimetres(s_Pos->z)));
    }

    const uint16_t s_Count = std::min<uint16_t>(boneCount, kMaxPoseBones);
    w.U16(s_Count);
    using namespace pose_wire;
    const auto flagsAt=w.Size();
    uint8_t flags=(full ? Full : 0) | (visual.key ? Prop : 0);
    w.U8(flags);
    if (visual.key) { w.U32(visual.key); WriteTransform(w,visual.local); }

    size_t count=s_Count;
    if (!full) {
        w.U16(baseAgeMs);
        const size_t bytes=(s_Count+7u)/8u;
        std::array<uint8_t,kMaxPoseBones/8> mask{};
        std::copy_n(changed.begin(),std::min(bytes,changed.size()),mask.begin());
        size_t first=0,last=bytes;
        while (last && !mask[last-1]) --last;
        while (first<last && !mask[first]) ++first;
        if (last-first+2<bytes) {
            flags|=ShortMask;
            w.U8(uint8_t(first));
            w.U8(uint8_t(last-first));
            w.Raw(mask.data()+first,last-first);
        } else w.Raw(mask.data(),bytes);
        count=0;
        for (size_t i=first;i<last;++i) count+=std::popcount(mask[i]);
    }
    Words words;
    for (size_t i=0;i<count;++i)
        words[i]=PackQuat(i<rotations.size()?rotations[i]:Quat{});
    std::array<uint8_t,Capacity> block;
    if (const auto packed=Pack(words,count,block)) {
        flags|=Planes;
        w.Raw(block.data(),packed);
    } else for (size_t i=0;i<count;++i) w.U32(words[i]);
    w.Data()[flagsAt]=flags;
}

bool MsgNpcPose::Read(ByteReader& r) {
    if (!r.U32(epoch) || !r.U32(timeMs) || !r.U64(id) || !id || !r.U32(generation) || !r.U8(segment))
        return false;

    for (Vec3* s_Pos : { &rootPos, &pelvisPos }) {
        uint16_t s_X, s_Y, s_Z;

        if (!r.U16(s_X) || !r.U16(s_Y) || !r.U16(s_Z))
            return false;

        s_Pos->x = static_cast<int16_t>(s_X) / 1000.f;
        s_Pos->y = static_cast<int16_t>(s_Y) / 1000.f;
        s_Pos->z = static_cast<int16_t>(s_Z) / 1000.f;
    }

    uint8_t s_Full = 0;

    if (!r.U16(boneCount) || !r.U8(s_Full))
        return false;

    visual={};
    if (s_Full&0x80) {
        if (boneCount<2 || !r.U32(visual.key) || !ReadTransform(r,visual.local) || !visual.Valid()) return r.Fail();
        s_Full &= 0x7fu;
    }
    using namespace pose_wire;
    if (boneCount>kMaxPoseBones || (s_Full & ~(Full|ShortMask|Planes))) return r.Fail();
    full=(s_Full & Full)!=0;
    if (full && (s_Full & ShortMask)) return r.Fail();
    changed.clear();
    rotations.clear();
    size_t s_Rotations = boneCount;

    baseAgeMs=0;
    if (!full) {
        if (!r.U16(baseAgeMs) || !baseAgeMs) return r.Fail();
        changed.resize((boneCount + 7u) / 8u);
        s_Rotations = 0;

        if (s_Full & ShortMask) {
            uint8_t first,n;
            if (!r.U8(first) || !r.U8(n) || n+2u>=changed.size() ||
                first+n>changed.size() || (!n && first)) return r.Fail();
            if (!r.Raw(changed.data()+first,n)) return false;
            if (n && (!changed[first] || !changed[first+n-1])) return r.Fail();
        } else if (!changed.empty() && !r.Raw(changed.data(),changed.size())) return false;

        // Bits past the last bone must be clear.
        if (boneCount % 8 && !changed.empty() && (changed.back() >> (boneCount % 8)))
            return r.Fail();

        for (const uint8_t s_Byte : changed)
            for (int b = 0; b < 8; ++b)
                s_Rotations += (s_Byte >> b) & 1u;
    }

    rotations.resize(s_Rotations);
    if (s_Full & Planes) {
        Words words;
        if (!Unpack(r,s_Rotations,words)) return false;
        for (size_t i=0;i<s_Rotations;++i) rotations[i]=UnpackQuat(words[i]);
        return true;
    }

    for (auto& s_Rot : rotations) {
        uint32_t s_Packed = 0;

        if (!r.U32(s_Packed))
            return false;

        s_Rot = UnpackQuat(s_Packed);
    }

    return true;
}

void MsgPose::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(timeMs);

    for (const Vec3* s_Pos : { &pose.rootPos, &pose.pelvisPos }) {
        w.F32(s_Pos->x);
        w.F32(s_Pos->y);
        w.F32(s_Pos->z);
    }

    const size_t s_Count = std::min<size_t>(pose.rotations.size(), kMaxPoseBones);
    w.U16(static_cast<uint16_t>(s_Count));

    for (size_t i = 0; i < s_Count; ++i)
        w.U32(PackQuat(pose.rotations[i]));
}

bool MsgPose::Read(ByteReader& r) {
    if (!r.U32(epoch) || !r.U32(timeMs))
        return false;

    for (Vec3* s_Pos : { &pose.rootPos, &pose.pelvisPos }) {
        if (!r.F32(s_Pos->x) || !r.F32(s_Pos->y) || !r.F32(s_Pos->z))
            return false;

        // Root and pelvis are offsets from the character's origin: a few metres at most.
        if (!std::isfinite(s_Pos->x) || !std::isfinite(s_Pos->y) || !std::isfinite(s_Pos->z) ||
            std::fabs(s_Pos->x) > 10.f || std::fabs(s_Pos->y) > 10.f || std::fabs(s_Pos->z) > 10.f)
            return r.Fail();
    }

    uint16_t s_Count = 0;

    if (!r.U16(s_Count))
        return false;

    if (s_Count > kMaxPoseBones)
        return r.Fail();

    pose.rotations.resize(s_Count);

    for (auto& s_Rot : pose.rotations) {
        uint32_t s_Packed = 0;

        if (!r.U32(s_Packed))
            return false;

        s_Rot = UnpackQuat(s_Packed);
    }

    return true;
}

void MsgOutfit::Write(ByteWriter& w) const {
    w.Str(outfit.repositoryId);
    w.I32(outfit.charset);
    w.I32(outfit.variation);
}

bool MsgOutfit::Read(ByteReader& r) {
    if (!r.Str(outfit.repositoryId, 64) || !r.I32(outfit.charset) || !r.I32(outfit.variation))
        return false;

    if (outfit.charset < 0 || outfit.charset > 255 || outfit.variation < 0 || outfit.variation > 255)
        return r.Fail();

    return true;
}

void MsgSceneBindings::Write(ByteWriter& w) const {
    w.U32(epoch); w.U32(revision); w.U8(page); w.U8(pages);
    w.U8(static_cast<uint8_t>(keys.size()));
    for (auto key:keys) w.U64(key);
}

bool MsgSceneBindings::Read(ByteReader& r) {
    uint8_t count=0;
    if (!r.U32(epoch) || !epoch || !r.U32(revision) || !revision || !r.U8(page) || !r.U8(pages) ||
        !pages || pages>MaxPages || page>=pages || !r.U8(count) || count>PerPage ||
        (page+1<pages && count!=PerPage) || (pages>1 && !count)) return false;
    keys.clear();
    for (unsigned i=0;i<count;++i) {
        uint64_t key=0;
        if (!r.U64(key) || !key || (!keys.empty() && keys.back()>=key)) return false;
        keys.push_back(key);
    }
    return true;
}

void MsgWornOutfit::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U64(revision);
    w.Str(professionKit);
    appearance.Write(w);
    w.U64(sample);
    w.U8(static_cast<uint8_t>(conditions.size()));
    for (auto key:conditions) w.U64(key);
}

bool MsgWornOutfit::Read(ByteReader& r) {
    uint8_t count;
    if (!r.U32(epoch) || !epoch || !r.U64(revision) || !revision || !r.Str(professionKit,64) ||
        !appearance.Read(r) || !r.U64(sample) || !sample || !r.U8(count) || count>MaxConditions ||
        (!professionKit.empty() && appearance.outfit.repositoryId.empty()) || (professionKit.empty() && count))
        return false;
    conditions.clear();
    for (unsigned i=0;i<count;++i) {
        uint64_t key;
        if (!r.U64(key) || !key || (!conditions.empty() && conditions.back()>=key)) return false;
        conditions.push_back(key);
    }
    return true;
}

void MsgNpcResample::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U8(static_cast<uint8_t>(entries.size()));
    for (const auto& e:entries) {
        w.U64(e.id); w.U32(e.generation); w.U32(e.observedMs); w.U8(e.segment); w.Bool(e.poseOnly);
    }
}

bool MsgNpcResample::Read(ByteReader& r) {
    uint8_t count=0;
    if (!r.U32(epoch) || !epoch || !r.U8(count) || !count || count>Limit) return r.Fail();
    entries.clear();
    for (unsigned i=0;i<count;++i) {
        Entry e{};
        if (!r.U64(e.id) || !e.id || !r.U32(e.generation) || !r.U32(e.observedMs) || !r.U8(e.segment) || !r.Bool(e.poseOnly)) return r.Fail();
        for (const auto& previous:entries) if (previous.id==e.id) return r.Fail();
        entries.push_back(e);
    }
    return true;
}

void MsgNpcSnapshot::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(tick);
    w.U32(timeMs);
    w.U8(static_cast<uint8_t>(npcs.size()));

    // Rotations packed into 32 bits (as bones are): 16 bytes a transform instead of 20.
    for (const auto& s_Npc : npcs) {
        w.U64(s_Npc.id);
        w.U32(s_Npc.generation); w.U8(s_Npc.segment);
        w.F32(s_Npc.xf.pos.x);
        w.F32(s_Npc.xf.pos.y);
        w.F32(s_Npc.xf.pos.z);
        w.U32(PackQuat(s_Npc.xf.rot));
        // At most 38 bytes per actor (1077 bytes for a full batch). Relative
        // centimetres keep a missed corner without changing idle NPC traffic.
        const auto delta = s_Npc.routePrevious.pos - s_Npc.xf.pos;
        const bool trail = s_Npc.routeGapMs && std::fabs(delta.x) <= 1.27f &&
            std::fabs(delta.y) <= 1.27f && std::fabs(delta.z) <= 1.27f;
        w.U8(s_Npc.flags | (s_Npc.screenplayPerformer ? 0x10 : 0) | (s_Npc.storyPrincipal ? 0x20 : 0) | (s_Npc.poseObserved ? 0x40 : 0) | (trail ? 0x80 : 0));
        if (trail) {
            w.U8(s_Npc.routeGapMs);
            for (float v : {delta.x,delta.y,delta.z})
                w.U8(static_cast<uint8_t>(128 + std::lround(v * 100.f)));
            w.U32(PackQuat(s_Npc.routePrevious.rot));
        }
    }
}

bool MsgNpcSnapshot::Read(ByteReader& r) {
    uint8_t s_Count;

    if (!r.U32(epoch) || !r.U32(tick) || !r.U32(timeMs) || !r.U8(s_Count))
        return false;

    if (s_Count > kMaxNpcsPerSnapshot)
        return r.Fail();

    npcs.resize(s_Count);

    for (auto& s_Npc : npcs) {
        uint32_t s_Rot = 0;

        if (!r.U64(s_Npc.id) || !s_Npc.id || !r.U32(s_Npc.generation) || !r.U8(s_Npc.segment) ||
            !r.F32(s_Npc.xf.pos.x) || !r.F32(s_Npc.xf.pos.y) || !r.F32(s_Npc.xf.pos.z) ||
            !r.U32(s_Rot) || !r.U8(s_Npc.flags))
            return false;

        if (!(std::fabs(s_Npc.xf.pos.x) <= 1e5f) || !(std::fabs(s_Npc.xf.pos.y) <= 1e5f) || !(std::fabs(s_Npc.xf.pos.z) <= 1e5f))
            return r.Fail();

        s_Npc.xf.rot = UnpackQuat(s_Rot);

        s_Npc.localInstance = 0;
        s_Npc.poseObserved = (s_Npc.flags & 0x40) != 0;
        s_Npc.storyPrincipal = (s_Npc.flags & 0x20) != 0;
        s_Npc.screenplayPerformer = (s_Npc.flags & 0x10) != 0;
        s_Npc.flags &= ~0x70;
        s_Npc.routeGapMs = 0;
        if (s_Npc.flags & 0x80) {
            s_Npc.flags &= 0x7f;
            uint8_t x, y, z;
            if (!r.U8(s_Npc.routeGapMs) || !s_Npc.routeGapMs || !r.U8(x) || !r.U8(y) || !r.U8(z) ||
                !x || !y || !z || !r.U32(s_Rot)) return r.Fail();
            s_Npc.routePrevious = {s_Npc.xf.pos + Vec3{(x - 128) * .01f, (y - 128) * .01f, (z - 128) * .01f},
                UnpackQuat(s_Rot)};
        }
        if (s_Npc.flags & ~(NpcFlag_Alive | NpcFlag_Pacified))
            return r.Fail();
    }

    return true;
}

void MsgMark::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U64(id);
    w.F32(pos.x);
    w.F32(pos.y);
    w.F32(pos.z);
    w.U8(kind);
}

bool MsgMark::Read(ByteReader& r) {
    if (!r.U32(epoch) || !r.U64(id) || !r.F32(pos.x) || !r.F32(pos.y) || !r.F32(pos.z) || !r.U8(kind))
        return false;

    // Not NaN either: comparisons with NaN fail, so they are written to pass only for real numbers.
    if (!(std::fabs(pos.x) <= 1e5f) || !(std::fabs(pos.y) <= 1e5f) || !(std::fabs(pos.z) <= 1e5f) || kind > MarkKind_Remove)
        return r.Fail();

    return true;
}

const char* LoadStageName(uint8_t p_Stage) {
    switch (p_Stage) {
        case LoadStage_Clearing: return "leaving the mission";
        case LoadStage_Loading: return "loading";
        case LoadStage_Preparing: return "preparing the level";
        case LoadStage_Activating: return "setting up the mission";
        case LoadStage_Starting: return "starting";
        default: return "loading";
    }
}

void MsgPlayerState::Write(ByteWriter& w) const {
    w.U8(flags);
    w.U8(threat);
    w.U8(menu);
    w.U32(colour);

    for (const uint16_t s_Value : { stats.kills, stats.targets, stats.knockouts, stats.nonTargetKills, stats.spotted,
             stats.bodiesFound, stats.recorded, stats.challenges })
        w.U16(s_Value);

    w.Str(heldItem);
    w.U8(health);
}

bool MsgPlayerState::Read(ByteReader& r) {
    if (!r.U8(flags) || !r.U8(threat) || !r.U8(menu) || !r.U32(colour))
        return false;

    for (uint16_t* s_Value : { &stats.kills, &stats.targets, &stats.knockouts, &stats.nonTargetKills, &stats.spotted,
             &stats.bodiesFound, &stats.recorded, &stats.challenges })
        if (!r.U16(*s_Value))
            return false;

    if (!r.Str(heldItem, 64) || !r.U8(health) || (health != 255 && health > 100))
        return false;

    if ((flags & ~(PlayerFlag_Trespassing | PlayerFlag_EvidenceGone | PlayerFlag_Away)) || threat >= Threat_Count || menu > 32 || colour > 0xFFFFFF)
        return r.Fail();

    return true;
}

void MsgNpcDied::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U64(id);
}

bool MsgNpcDied::Read(ByteReader& r) {
    return r.U32(epoch) && r.U64(id);
}

bool MsgSceneDevice::Valid() const {
    if (!key || kind >= DeviceKind::Count || (wearRevision && kind!=DeviceKind::StoryChoice))
        return false;
    if (companionRevision && (kind!=DeviceKind::StoryChoice || !revision || wearRevision)) return false;
    if (kind==DeviceKind::StoryCue)
        return active && first && second && first!=second && key!=first && key!=second && !capacity && !flush &&
               ((!epoch && !revision && !cueAnchor) || (epoch && cueAnchor && revision>cueAnchor));
    if (cueAnchor) return false;
    // Timed actions record the start separately from either native finish.
    // Applied items carry the placed key, repository fingerprint and a small
    // local reference-kind discriminator. No native handle crosses the wire.
    if (kind==DeviceKind::HandIn)
        return !capacity && !flush && ((!first && !second) ||
            (active && first && first!=key && second && second<=UINT32_MAX));
    if (kind==DeviceKind::UseWindow)
        return !revision && !capacity && !flush && !first && !second;
    if (kind==DeviceKind::TimedAction)
        return active==(first!=0) && first<=3 && !second && !capacity && !flush;
    if (kind==DeviceKind::AppliedItem)
        return !capacity && !flush && (active ?
            first && first!=key && (second>>3) && (second&7)>=1 && (second&7)<=4 :
            !first && !second);
    if (kind==DeviceKind::ActorKeyword)
        return first && second && key==story::ActorKeywordKey(second,first) &&
               key!=first && key!=second && !capacity && !flush;
    if (kind==DeviceKind::ActorVariation)
        return second && key==ActorVariationKey(second) && key!=first && first!=second &&
               active==(first!=0) && !capacity && !flush;
    if (kind==DeviceKind::StoryChoice)
        return active && first && second && first!=second && first!=key && second!=key && !capacity && !flush;
    if (kind == DeviceKind::StoryRoute)
        return active && first && first!=key && second!=first && second!=key && !capacity && !flush;
    if (kind == DeviceKind::StoryTerminal)
        return active && first>=1 && first<=3 && !capacity && !flush;
    if (kind == DeviceKind::Refuge)
        return !capacity && !flush && !second && (active == (first != 0)) && first != key;
    if ((kind == DeviceKind::CrowdGroup || kind == DeviceKind::Investigation || kind == DeviceKind::Camera ||
         kind == DeviceKind::Recorder || kind == DeviceKind::Story || kind == DeviceKind::StoryStage ||
         kind == DeviceKind::StoryCompleted || kind == DeviceKind::StoryPrerequisite) && !active) return false;
    if (Pulse() && (!active || revision)) return false;
    if (kind != DeviceKind::Container)
        return !first && !second && !capacity && !flush;
    return (capacity == 1 || capacity == 2) && (!second || (first && first != second && capacity == 2)) &&
        (!flush || (!first && !second && !active));
}

void MsgSceneDevice::Write(ByteWriter& w) const {
    w.U32(epoch); w.U32(revision); w.U64(key); w.U8(static_cast<uint8_t>(kind)); w.Bool(active);
    w.U8(capacity); w.U64(first); w.U64(second); w.Bool(flush);
    if (kind==DeviceKind::StoryChoice) { w.U64(wearRevision); w.U32(companionRevision); }
    if (kind==DeviceKind::StoryCue) w.U32(cueAnchor);
}

bool MsgSceneDevice::Read(ByteReader& r) {
    uint8_t type;
    if (!r.U32(epoch) || !r.U32(revision) || !r.U64(key) || !r.U8(type) || !r.Bool(active) ||
        !r.U8(capacity) || !r.U64(first) || !r.U64(second) || !r.Bool(flush))
        return false;
    kind = static_cast<DeviceKind>(type);
    wearRevision=0; cueAnchor=0; companionRevision=0;
    if (kind==DeviceKind::StoryCue && (!epoch || !r.U32(cueAnchor))) return false;
    return (kind!=DeviceKind::StoryChoice || (r.U64(wearRevision) && r.U32(companionRevision))) && Valid();
}

void MsgItem::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U64(change.id);
    w.U8(change.flags);
    WriteTransform(w, change.xf);
    w.U32(revision);
    w.U8(author);
    w.U8(restore ? 1 : 0);
    w.Str(change.repository);
}

bool MsgItem::Read(ByteReader& r, bool legacy) {
    uint8_t replay;
    if (!r.U32(epoch) || !r.U64(change.id) || !change.id || !r.U8(change.flags) || !ReadTransform(r, change.xf) ||
        !r.U32(revision) || !r.U8(author) || author > 1 || !r.U8(replay) || replay > 1)
        return false;
    restore = replay != 0;
    const auto f = change.flags;
    change.repository.clear();
    if (!legacy && !r.Str(change.repository,36)) return false;
    if (!change.repository.empty()) {
        if ((f != 0 && f != ItemFlag_Rest) || !SceneDesc::ValidId(change.repository)) return false;
    }
    if (f & ItemFlag_Door)
        return !(f & ~(ItemFlag_Door | ItemFlag_DoorOpen | ItemFlag_DoorFromFront));
    if (f & ItemFlag_Body)
        return f == ItemFlag_Body || f == (ItemFlag_Body | ItemFlag_BodyHidden) || f == (ItemFlag_Body | ItemFlag_Rest);
    if (f==(ItemFlag_Taken|ItemFlag_Transferred)) return !legacy && revision;
    return f == 0 || f == ItemFlag_Taken || f == ItemFlag_Rest;
}

bool MsgDeviceCommit::Valid() const {
    if (states.size()<2 || states.size()>Limit) return false;
    for (size_t i=0;i<states.size();++i) {
        const auto& d=states[i];
        if (!d.epoch || d.epoch!=states.front().epoch || !d.revision || !d.HostOnlyState() ||
            d.Pulse() || d.flush || !d.Valid() || (i && d.revision!=states[i-1].revision+1u)) return false;
        for (size_t j=0;j<i;++j) if (states[j].key==d.key) return false;
    }
    return true;
}

void MsgDeviceCommit::Write(ByteWriter& w) const {
    w.U8(static_cast<uint8_t>(states.size()));
    for (const auto& d:states) d.Write(w);
}

bool MsgDeviceCommit::Read(ByteReader& r) {
    uint8_t count;
    if (!r.U8(count) || count<2 || count>Limit) return false;
    states.resize(count);
    for (auto& d:states) if (!d.Read(r)) return false;
    return !r.Remaining() && Valid();
}

void MsgWorldDecision::Write(ByteWriter& w) const {
    static_assert(MsgWorldBatch::Limit==8);
    receipt.Write(w);
    uint8_t mask=0;
    for (size_t i=0;i<revisions.size();++i)
        if (revisions[i]) mask|=static_cast<uint8_t>(1u<<i);
    w.U8(mask);
    for (auto rev:revisions) if (rev) w.U32(rev);
}

bool MsgWorldDecision::Read(ByteReader& r) {
    uint8_t mask;
    if (!receipt.Read(r) || !r.U8(mask)) return false;
    revisions={};
    uint32_t prior=0;
    for (size_t i=0;i<revisions.size();++i) if (mask&(1u<<i)) {
        if (!r.U32(revisions[i]) || revisions[i]<=prior) return false;
        prior=revisions[i];
    }
    return !r.Remaining();
}

void MsgWorldBatch::Write(ByteWriter& w) const {
    receipt.Write(w);
    w.U8(static_cast<uint8_t>(actions.size()));
    for (const auto& action : actions) {
        w.U8(static_cast<uint8_t>(action.index()));
        std::visit([&](const auto& value) { value.Write(w); }, action);
    }
}

bool MsgWorldBatch::Read(ByteReader& r) {
    uint8_t count;
    if (!receipt.Read(r) || !r.U8(count) || !count || count > Limit) return false;
    actions.clear();
    for (uint8_t i = 0; i < count; ++i) {
        uint8_t tag;
        if (!r.U8(tag)) return false;
        if (tag == 0) {
            MsgItem item;
            if (!item.Read(r) || item.epoch != receipt.epoch || item.author != NpcOwner_Client || item.restore)
                return false;
            actions.emplace_back(std::move(item));
        } else if (tag == 1) {
            MsgSceneDevice device;
            if (!device.Read(r) || device.epoch != receipt.epoch || device.Pulse() ||
                device.HostOnlyState()) return false;
            actions.emplace_back(device);
        } else if (tag == 2) {
            MsgNpcDied death;
            if (!death.Read(r) || !death.id || death.epoch!=receipt.epoch) return false;
            actions.emplace_back(death);
        } else return false;
    }
    return true;
}

void MsgNpcDecisions::Write(ByteWriter& w) const {
    w.U32(epoch); w.U32(timeMs);
    const size_t count = std::min(entries.size(), Limit);
    w.U8(static_cast<uint8_t>(count));
    for (size_t i = 0; i < count; ++i) {
        const auto& d = entries[i];
        w.U64(d.id); w.U32(d.generation);
        w.U8(static_cast<uint8_t>(d.action.task)); w.U64(d.action.object); w.U8(d.action.tension);
        WriteTransform(w, d.xf);
    }
}

bool MsgNpcDecisions::Read(ByteReader& r) {
    uint8_t count;
    if (!r.U32(epoch) || !r.U32(timeMs) || !r.U8(count) || !count || count > Limit) return false;
    entries.clear();
    for (uint8_t i = 0; i < count; ++i) {
        NpcDecision d;
        uint8_t task;
        if (!r.U64(d.id) || !d.id || !r.U32(d.generation) || !r.U8(task) ||
            task >= static_cast<uint8_t>(NpcTask::Count) || !r.U64(d.action.object) ||
            (task == 0) != (d.action.object == 0) || !r.U8(d.action.tension) ||
            (d.action.tension && (d.action.tension < 3 || d.action.tension > 8)) ||
            !ReadTransform(r, d.xf)) return false;
        for (const auto& prior : entries) if (prior.id == d.id) return false;
        d.action.task = static_cast<NpcTask>(task);
        entries.push_back(d);
    }
    return true;
}

void MsgGuardFocus::Write(ByteWriter& w) const {
    w.U32(epoch); w.U64(id); w.U8(target); w.U8(seen ? 1 : 0);
    if (seen) { w.F32(lastSeen.x); w.F32(lastSeen.y); w.F32(lastSeen.z); }
}

bool MsgGuardFocus::Read(ByteReader& r) {
    uint8_t hasPosition;
    if (!r.U32(epoch) || !r.U64(id) || !id || !r.U8(target) || target > None ||
        !r.U8(hasPosition) || hasPosition > 1 || (target == None && hasPosition))
        return false;
    seen = hasPosition != 0;
    lastSeen = {};
    return !seen || (r.F32(lastSeen.x) && r.F32(lastSeen.y) && r.F32(lastSeen.z) &&
        std::isfinite(lastSeen.x) && std::isfinite(lastSeen.y) && std::isfinite(lastSeen.z));
}

void MsgHearing::Write(ByteWriter& w) const {
    w.U32(epoch); w.U32(timeMs);
    const size_t count = std::min(entries.size(), Limit);
    w.U8(static_cast<uint8_t>(count));
    for (size_t i=0; i<count; ++i) {
        w.U64(entries[i].id); w.U8(entries[i].level); w.U8(static_cast<uint8_t>(entries[i].mix));
    }
}

bool MsgHearing::Read(ByteReader& r) {
    uint8_t count;
    if (!r.U32(epoch) || !epoch || !r.U32(timeMs) || !r.U8(count) || !count || count>Limit) return false;
    entries.clear();
    for (unsigned i=0; i<count; ++i) {
        HeardNpc e;
        uint8_t mix;
        if (!r.U64(e.id) || !e.id || !r.U8(e.level) || e.level>8 || !r.U8(mix) ||
            mix>static_cast<uint8_t>(HearingMix::Silenced) || (!e.level && mix)) return false;
        for (const auto& prior : entries) if (prior.id==e.id) return false;
        e.mix=static_cast<HearingMix>(mix);
        entries.push_back(e);
    }
    return true;
}

void MsgAlerts::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U32(serial); w.U8(page); w.U8(pages);
    const size_t s_Count = std::min<size_t>(alerts.size(), PerPage);
    w.U16(static_cast<uint16_t>(s_Count));

    for (size_t i = 0; i < s_Count; ++i) {
        w.U64(alerts[i].id);
        w.U8(alerts[i].tension);
    }
}

bool MsgAlerts::Read(ByteReader& r) {
    uint16_t s_Count;

    if (!r.U32(epoch) || !r.U32(serial) || !r.U8(page) || !r.U8(pages) || !r.U16(s_Count))
        return false;

    if (!pages || pages > 2 || page >= pages || s_Count > PerPage || (page && s_Count > kMaxAlerts - PerPage))
        return r.Fail();

    alerts.resize(s_Count);

    for (auto& s_Alert : alerts)
        if (!r.U64(s_Alert.id) || !s_Alert.id || !r.U8(s_Alert.tension) || s_Alert.tension > 8)
            return false;

    return true;
}

void MsgNpcCheck::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U16(round);
    w.U8(part);
    w.U8(parts);
    w.U16(total);
    const size_t s_Count = std::min(npcs.size(), kMaxNpcChecksPerMsg);
    w.U8(static_cast<uint8_t>(s_Count));

    for (size_t i = 0; i < s_Count; ++i) {
        w.U64(npcs[i].id);
        w.F32(npcs[i].pos.x);
        w.F32(npcs[i].pos.y);
        w.F32(npcs[i].pos.z);
        w.U8(npcs[i].flags);
    }
}

bool MsgNpcCheck::Read(ByteReader& r) {
    uint8_t s_Count;

    if (!r.U32(epoch) || !r.U16(round) || !r.U8(part) || !r.U8(parts) || !r.U16(total) || !r.U8(s_Count))
        return false;

    if (s_Count > kMaxNpcChecksPerMsg || parts == 0 || part >= parts)
        return r.Fail();

    npcs.resize(s_Count);

    for (auto& s_Npc : npcs) {
        if (!r.U64(s_Npc.id) || !r.F32(s_Npc.pos.x) || !r.F32(s_Npc.pos.y) || !r.F32(s_Npc.pos.z) || !r.U8(s_Npc.flags))
            return false;

        if (!std::isfinite(s_Npc.pos.x) || !std::isfinite(s_Npc.pos.y) || !std::isfinite(s_Npc.pos.z))
            return r.Fail();
    }

    return true;
}

void MsgRouteAvailability::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U8(static_cast<uint8_t>(entries.size()));
    for (const auto& e:entries) {
        w.U64(e.id); w.U32(e.generation); w.U32(e.sampleMs); w.Bool(e.guestPresent);
    }
}

bool MsgRouteAvailability::Read(ByteReader& r) {
    uint8_t count{};
    if (!r.U32(epoch) || !epoch || !r.U8(count) || !count || count>Limit) return r.Fail();
    entries.clear();
    for (unsigned i=0;i<count;++i) {
        Entry e;
        if (!r.U64(e.id) || !e.id || !r.U32(e.generation) || !r.U32(e.sampleMs) ||
            !r.Bool(e.guestPresent) || (!e.guestPresent && !e.generation)) return r.Fail();
        for (const auto& prior:entries) if (prior.id==e.id) return r.Fail();
        entries.push_back(e);
    }
    return true;
}

void MsgNpcOwners::Write(ByteWriter& w) const {
    w.U32(epoch);
    w.U8(repair ? 1 : 0);
    const size_t s_Count = std::min(owners.size(), kMaxOwnershipsPerMsg);
    w.U8(static_cast<uint8_t>(s_Count));

    for (size_t i = 0; i < s_Count; ++i) {
        w.U64(owners[i].id);
        w.U8(owners[i].owner | (owners[i].story ? 2 : 0) | (owners[i].continuing ? 4 : 0));
        w.U32(owners[i].generation);
    }
}

bool MsgNpcOwners::Read(ByteReader& r) {
    uint8_t s_Count, mode;
    if (!r.U32(epoch) || !epoch || !r.U8(mode) || mode > 1 || !r.U8(s_Count))
        return false;
    repair = mode != 0;

    if (s_Count > kMaxOwnershipsPerMsg)
        return r.Fail();

    owners.resize(s_Count);

    for (auto& s_Owner : owners) {
        if (!r.U64(s_Owner.id) || !r.U8(s_Owner.owner) || !r.U32(s_Owner.generation))
            return false;

        s_Owner.story = (s_Owner.owner & 2) != 0;
        s_Owner.continuing = (s_Owner.owner & 4) != 0;
        if (s_Owner.continuing && (repair || !s_Owner.generation)) return r.Fail();
        s_Owner.owner &= ~6u;
        if (!s_Owner.id || s_Owner.owner > NpcOwner_Client || (!s_Owner.generation && s_Owner.owner != NpcOwner_Host))
            return r.Fail();
    }

    return true;
}

void MsgSkeleton::Write(ByteWriter& w) const {
    w.U32(layout);
    const size_t s_Count = std::min<size_t>(parents.size(), kMaxPoseBones);
    w.U16(static_cast<uint16_t>(s_Count));

    for (size_t i = 0; i < s_Count; ++i)
        w.I16(parents[i]);
}

bool MsgSkeleton::Read(ByteReader& r) {
    uint16_t s_Count;

    if (!r.U32(layout) || !layout || !r.U16(s_Count))
        return false;

    if (s_Count > kMaxPoseBones)
        return r.Fail();

    parents.resize(s_Count);

    for (size_t i = 0; i < s_Count; ++i) {
        if (!r.I16(parents[i]))
            return false;

        // A tree: every bone's parent comes before it.
        if (parents[i] < -1 || parents[i] >= static_cast<int16_t>(i))
            return r.Fail();
    }

    return true;
}

void MsgMissionEvent::Write(ByteWriter& w) const {
    w.Str(name);
    w.Str(json);
    w.U32(epoch);
}

bool MsgMissionEvent::Read(ByteReader& r) {
    return r.Str(name, 128) && r.Str(json, kMaxEventJson) && r.U32(epoch);
}

} // namespace coop
