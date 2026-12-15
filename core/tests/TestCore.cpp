#include <algorithm>
#include <cmath>
#include <limits>
#include <random>

#include "SimNetwork.h"
#include "TestFramework.h"
#include "coop/Connection.h"
#include "coop/Interpolation.h"
#include "coop/Log.h"
#include "coop/Protocol.h"
#include "coop/PosePacking.h"
#include "coop/RouteAvailability.h"
#include "coop/ScreenplaySignals.h"

using namespace coop;

TEST(Screenplay_ConfirmedLiveActionIsLocalAndUnique) {
    struct Entry { uint64_t key; bool terminal; std::optional<bool> live; };
    Entry entries[]={{11,false,false},{22,false,true},{33,true,{}}};
    const auto read=[&]{return story::UniqueLiveAct(entries,[](const Entry& e){return e.live;});};
    CHECK(read()==22);
    entries[0].live=true;
    CHECK(!read());
    entries[1].live.reset();
    CHECK(!read());
    entries[1].live=false;
    CHECK(read()==11);
    entries[0].live=false;
    CHECK(!read());

    MsgNpcSnapshot packet{1,2,350},decoded;
    auto& n=packet.npcs.emplace_back();
    n.id=714; n.flags=NpcFlag_Alive; n.screenplayPerformer=true;
    auto bytes=Encode(packet);
    n.localStart={81,95,96};
    CHECK(Encode(packet)==bytes);
    REQUIRE(Decode(bytes,decoded) && decoded.npcs.size()==1);
    CHECK(decoded.npcs[0].screenplayPerformer && !decoded.npcs[0].localStart.revision);
}

TEST(Protocol_RouteReportsAndCommittedContinuation) {
    MsgRouteAvailability page{42}, out;
    for (uint32_t i=0;i<MsgRouteAvailability::Limit;++i)
        page.entries.push_back({i+1,901u+i,0xffffffedu+i,bool(i%2)});
    auto bytes=Encode(page);
    REQUIRE(bytes.size()<=kMaxMessageSize && Decode(bytes,out));
    CHECK(out.entries.back().sampleMs==page.entries.back().sampleMs);
    CHECK(out.entries.front().generation==901u && !out.entries.front().guestPresent);
    bytes.back()=2;
    CHECK(!Decode(bytes,out));
    page.entries.back().id=1;
    CHECK(!Decode(Encode(page),out));
    page.entries.back().id=900;
    page.entries.push_back({901,22,22,true});
    CHECK(!Decode(Encode(page),out));
    page.entries={{1,0,100,false}};
    CHECK(!Decode(Encode(page),out));
    page.entries={{1,0,100,true}};
    CHECK(Decode(Encode(page),out));
    page.epoch=0;
    CHECK(!Decode(Encode(page),out));
    MsgNpcOwners owners{2,{{45,NpcOwner_Client,7,true,true}}}, accepted;
    REQUIRE(Decode(Encode(owners),accepted));
    CHECK(accepted.owners.front().continuing && accepted.owners.front().story);
    owners.repair=true;
    CHECK(!Decode(Encode(owners),accepted));
}

TEST(Authority_RouteReportMustMatchAnObservedStreamAndDirection) {
    RouteAvailability streams;
    streams.Offer({2,3,40,true},2.);
    CHECK(streams.streams.empty());
    streams.Sample(2,3,40,1.,true);
    auto& rec=streams.streams.at(2);
    streams.Offer({2,2,40,true},2.);
    streams.Offer({2,3,41,true},2.);
    streams.Offer({2,3,39,false},2.);
    streams.Offer({2,3,4000,false},2.);
    CHECK(rec.offerUntil==0);
    streams.Offer({2,3,0xfffffff0u,true},3.);
    CHECK(rec.offerUntil>3. && rec.guestPresent);
    streams.Sample(2,3,45,3.2,true);
    CHECK(rec.offerUntil==0);
    streams.Offer({2,3,50,false},4.);
    CHECK(!rec.guestPresent && rec.offerUntil>4.);
    using B=RouteAvailability::Binding;
    for (bool host:{true,false}) for (bool guestOwns:{true,false}) {
        rec.local=B::Blocked;
        CHECK(!RouteAvailability::Agrees(rec,host,guestOwns));
        for (auto binding:{B::Live,B::Missing}) {
            rec.local=binding;
            CHECK(RouteAvailability::Agrees(rec,host,guestOwns)==((binding==B::Live)==(host==guestOwns)));
        }
    }
    streams.Sample(2,3,55,5.,false);
    CHECK(streams.streams.empty());
}

TEST(Authority_OnlySustainedMovementShortensTheRouteGrace) {
    RouteAvailability track;
    auto sample=[&](uint32_t t,float x,uint8_t segment=0) {
        track.Sample(7,1,t,t*.001,true,{x,0,0},segment);
        return track.streams.at(7).Grace(8.);
    };
    CHECK(sample(1000,0)==8.);
    CHECK(sample(1100,.15f)==8.);
    CHECK(sample(1180,.15f)==8.);
    CHECK(sample(1260,.3f)==1.5);
    CHECK(sample(1320,.3f)==1.5);
    CHECK(sample(1500,.3f)==1.5);
    CHECK(sample(1680,.3f)==8.);
    CHECK(sample(1800,35.f)==8.);
    CHECK(sample(1900,35.2f)==8.);
    CHECK(sample(2000,35.4f,1)==8.);
    CHECK(track.Superseded(7,1,1999));
    CHECK(track.Superseded(7,1,2000));
    CHECK(!track.Superseded(7,1,2001));
    CHECK(!track.Superseded(7,2,1000));
}

TEST(Protocol_WorldStateValidation) {
    MsgGuardFocus f { 1, 9, NpcOwner_Client, true, { 4, 5, 6 } }, decoded;
    REQUIRE(Decode(Encode(f), decoded));
    CHECK(decoded.seen && decoded.target == NpcOwner_Client && decoded.lastSeen.y == 5);
    f.target = MsgGuardFocus::None;
    CHECK(!Decode(Encode(f), decoded));
    f.target = NpcOwner_Host;
    f.lastSeen.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(!Decode(Encode(f), decoded));
    MsgItem item { 1, { 99, ItemFlag_Body | ItemFlag_Door, {} } }, out;
    CHECK(!Decode(Encode(item), out));
    item.change.flags = ItemFlag_BodyHidden;
    CHECK(!Decode(Encode(item), out));
    MsgAlerts page, incoming;
    page.pages = 2;
    for (size_t i = 1; i <= MsgAlerts::PerPage; ++i)
        page.alerts.push_back({ i, 8 });
    CHECK(Encode(page).size() <= kMaxMessageSize);
    CHECK(Decode(Encode(page), incoming));
    page.page = 2;
    CHECK(!Decode(Encode(page), incoming));
    MsgPlayerState player, other;
    player.health = 101;
    CHECK(!Decode(Encode(player), other));
}

TEST(Bytes_Wire45KnownSequenceAndBoundedPatches) {
    ByteWriter w;
    w.U16(0);w.I16(-2);w.F32(1.f);w.Bool(true);w.Str("A");
    CHECK(w.PatchU16(0,0x1234));
    const std::vector<uint8_t> expected{0x34,0x12,0xfe,0xff,0,0,0x80,0x3f,1,1,0,65};
    CHECK(!w.PatchU16(SIZE_MAX,0) && !w.PatchU16(w.Size()-1,0));
    CHECK(w.Data()==expected);
    REQUIRE(w.Raw(w.Data().data(),w.Size()));
    CHECK(w.Size()==2*expected.size() && std::equal(expected.begin(),expected.end(),w.Data().begin()+expected.size()));
    CHECK(!w.Raw(nullptr,1) && w.Raw(nullptr,0));
}

TEST(Bytes_IncompleteReadPreservesCursorAndDestination) {
    uint8_t input[7]{};
    for (size_t n=0;n<8;++n) {
        ByteReader reader(input,n);
        uint64_t value=9;
        CHECK(!reader.U64(value) && value==9 && reader.Cursor()==input);
        CHECK(!reader.Raw(nullptr,0) && reader.Remaining()==0);
    }
    ByteReader invalid(nullptr,3),empty(nullptr,0);
    CHECK(!invalid.Ok() && !invalid.Skip(1));
    CHECK(empty.Raw(nullptr,0) && empty.AtEnd());
}

TEST(Log_ExistingSettingsRemainCompatible) {
    LogLevel parsed=LogLevel::Debug;
    for (unsigned i=0;i<5;++i) {
        const auto level=LogLevel(i);
        CHECK(ParseLogLevel(LogLevelName(level),parsed) && parsed==level);
        CHECK(ParseLogLevel(std::to_string(i),parsed) && parsed==level);
    }
    CHECK(ParseLogLevel("  VERbose\n",parsed) && parsed==LogLevel::Debug);
    CHECK(ParseLogLevel("w A R n i n g",parsed) && parsed==LogLevel::Warn);
    CHECK(!ParseLogLevel("verbose!",parsed) && !ParseLogLevel("",parsed) && parsed==LogLevel::Warn);
}

TEST(Bytes_RoundTrip) {
    ByteWriter w;
    w.U8(0xAB);
    w.U16(0xBEEF);
    w.U32(0xDEADBEEF);
    w.U64(0x0123456789ABCDEFull);
    w.I16(-1234);
    w.I32(-123456789);
    w.F32(3.5f);
    w.Bool(true);
    w.Str("assembly:/_pro/scenes/missions/miami/scene_flamingo.entity");

    ByteReader r(w.Data());
    uint8_t a; uint16_t b; uint32_t c; uint64_t d; int16_t e; int32_t f; float g; bool h; std::string s;

    CHECK(r.U8(a) && a == 0xAB);
    CHECK(r.U16(b) && b == 0xBEEF);
    CHECK(r.U32(c) && c == 0xDEADBEEF);
    CHECK(r.U64(d) && d == 0x0123456789ABCDEFull);
    CHECK(r.I16(e) && e == -1234);
    CHECK(r.I32(f) && f == -123456789);
    CHECK(r.F32(g) && g == 3.5f);
    CHECK(r.Bool(h) && h);
    CHECK(r.Str(s, 512) && s == "assembly:/_pro/scenes/missions/miami/scene_flamingo.entity");
    CHECK(r.AtEnd());
}

TEST(Bytes_ReaderFailsSafely) {
    const uint8_t s_Data[] = { 1, 2, 3 };
    ByteReader r(s_Data, sizeof(s_Data));
    uint32_t v;
    CHECK(!r.U32(v));
    CHECK(!r.Ok());

    uint8_t b;
    CHECK(!r.U8(b)); // stays failed

    // String longer than the limit.
    ByteWriter w;
    w.Str(std::string(100, 'x'));
    ByteReader r2(w.Data());
    std::string s;
    CHECK(!r2.Str(s, 99));

    // String length pointing past the end.
    const uint8_t s_Bad[] = { 0xFF, 0x00, 'a' };
    ByteReader r3(s_Bad, sizeof(s_Bad));
    CHECK(!r3.Str(s, 1000));
}

TEST(Bytes_RejectsNonFiniteFloats) {
    for (float s_Bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                          -std::numeric_limits<float>::infinity() }) {
        ByteWriter w;
        w.F32(s_Bad);
        ByteReader r(w.Data());
        float f;
        CHECK(!r.F32(f));
    }
}

TEST(Protocol_RoundTripAll) {
    {
        MsgHello m { kProtocolVersion, "0.1.0", "3.240.1", "Alice" }, o;
        CHECK(Decode(Encode(m), o) && o.protocol == m.protocol && o.modVersion == "0.1.0" && o.gameVersion == "3.240.1" &&
            o.playerName == "Alice");
    }
    {
        MsgSceneInfo m, o;
        m.epoch = 7;
        m.scene.scene = "assembly:/_pro/scenes/missions/paris/_scene_paris.entity";
        m.scene.bricks = { "assembly:/_pro/scenes/missions/paris/mission_peacock.brick", "b2" };
        m.scene.codename = "peacock";
        CHECK(Decode(Encode(m), o) && o.epoch == 7 && o.scene.SameAs(m.scene) && o.scene.codename == "peacock");
    }
    {
        MsgAvatarState m, o;
        m.epoch = 3;
        m.timeMs = 99;
        m.xf.pos = { 1.5f, -2.25f, 30.f };
        m.xf.rot = Normalize({ 0.1f, 0.7f, -0.2f, 0.6f });
        CHECK(Decode(Encode(m), o));
        CHECK(o.epoch == 3 && o.timeMs == 99);
        CHECK(Distance(o.xf.pos, m.xf.pos) < 1e-6f);
        CHECK(AngleBetween(o.xf.rot, m.xf.rot) < 0.001f);
    }
    {
        MsgNpcOwners page, out;
        page.epoch=42; page.repair=true;
        for (size_t i=0; i<kMaxOwnershipsPerMsg; ++i)
            page.owners.push_back({i+1, static_cast<uint8_t>(i%2), 70000u+static_cast<uint32_t>(i)});
        page.owners.back().story=true;
        CHECK(Encode(page).size()<=kMaxMessageSize);
        REQUIRE(Decode(Encode(page),out) && out.owners.back().story && out.repair && out.owners.size()==page.owners.size());
        CHECK(out.owners.back().generation==page.owners.back().generation);
        page.owners[1].generation=0;
        CHECK(!Decode(Encode(page),out));
    }
    {
        MsgNpcSnapshot m, o;
        m.epoch = 2;
        m.tick = 5;

        for (uint16_t i = 0; i < kMaxNpcsPerSnapshot; ++i) {
            NpcState s;
            s.id = 0xFEEDE71590000000ull + i;
            s.xf.pos = { static_cast<float>(i), 1.f, 2.f };
            s.flags = NpcFlag_Alive;
            s.generation=80000;
            m.npcs.push_back(s);
        }

        const auto s_Bytes = Encode(m);
        CHECK(s_Bytes.size() <= kMaxMessageSize);
        CHECK(Decode(s_Bytes, o) && o.npcs.size() == kMaxNpcsPerSnapshot && o.npcs.back().id == m.npcs.back().id);

        CHECK(o.npcs.back().generation==80000);
        m.npcs.push_back(m.npcs[0]); // one over the cap
        CHECK(!Decode(Encode(m), o));
    }
    {
        MsgOutfit m { { "fd56a934-f402-4b02-bdf7-9bf3d6ed9a2b", 2, 1 } }, o;
        CHECK(Decode(Encode(m), o) && o.outfit == m.outfit);

        m.outfit.charset = -1;
        CHECK(!Decode(Encode(m), o));
    }
    {
        MsgNpcDied m { 4, 0x1234 }, o;
        CHECK(Decode(Encode(m), o) && o.epoch == 4 && o.id == 0x1234);
    }
    {
        MsgMissionEvent m { "ContractEnd", "{\"x\":1}" }, o;
        CHECK(Decode(Encode(m), o) && o.name == m.name && o.json == m.json);
    }
    {
        MsgChat m { 1, "Wait for me" }, o;
        CHECK(Decode(Encode(m), o) && o.quick == 1 && o.text == m.text);
        m.text.assign(kMaxChatLen + 1, 'x');
        CHECK(!Decode(Encode(m), o));
    }
    {
        MsgMark m { 3, 0x1002, { 1.f, -2.f, 3.5f } }, o;
        CHECK(Decode(Encode(m), o) && o.epoch == 3 && o.id == 0x1002 && Distance(o.pos, m.pos) < 1e-6f);
        m.pos.x = 1e7f;
        CHECK(!Decode(Encode(m), o));
    }
    {
        MsgBusy m { 120 }, o;
        CHECK(Decode(Encode(m), o) && o.seconds == 120 && o.stage == LoadStage_None && o.scene.empty());
        m = { 60, LoadStage_Preparing, "assembly:/_pro/scenes/missions/paris/_scene_paris.entity" };
        CHECK(Decode(Encode(m), o) && o.stage == LoadStage_Preparing && o.scene == m.scene);
        m.stage = LoadStage_Count;
        CHECK(!Decode(Encode(m), o));
    }
    {
        // Marks: their kind, and never a NaN or far-off place.
        MsgMark m { 3, 7, { 1.f, 2.f, 3.f }, MarkKind_Danger }, o;
        CHECK(Decode(Encode(m), o) && o.kind == MarkKind_Danger);
        m.kind = 9;
        CHECK(!Decode(Encode(m), o));
        m.kind = MarkKind_Remove;
        m.pos.y = std::numeric_limits<float>::quiet_NaN();
        CHECK(!Decode(Encode(m), o));
    }
    {
        // A NaN position anywhere a transform is read is refused (the game's physics can't take one).
        MsgAvatarState m, o;
        m.xf.pos = { 1.f, std::numeric_limits<float>::quiet_NaN(), 0.f };
        CHECK(!Decode(Encode(m), o));
        m.xf.pos = { 1.f, std::numeric_limits<float>::infinity(), 0.f };
        CHECK(!Decode(Encode(m), o));
        MsgNpcSnapshot s, so;
        NpcState n;
        n.id = 1;
        n.xf.pos = { std::numeric_limits<float>::quiet_NaN(), 0.f, 0.f };
        s.npcs.push_back(n);
        CHECK(!Decode(Encode(s), so));
    }
    {
        MsgPlayerState m, o;
        m.flags = PlayerFlag_Trespassing;
        m.threat = Threat_Hunted;
        m.menu = 4;
        m.stats.kills = 3;
        m.stats.challenges = 65535;
        m.colour = 0x3080FF;
        m.flags |= PlayerFlag_Away;
        m.heldItem = "73875794-5A86-410E-84A4-1B5B2F7E5A54";
        CHECK(Decode(Encode(m), o) && o == m && o.heldItem == m.heldItem);
        m.heldItem = std::string(65, 'x'); // longer than any repository id
        CHECK(!Decode(Encode(m), o));
        m.heldItem.clear();
        m.colour = 0x1000000;
        CHECK(!Decode(Encode(m), o));
        m.colour = 0;
        m.threat = Threat_Count;
        CHECK(!Decode(Encode(m), o));
        m.threat = 0;
        m.flags = 0x80;
        CHECK(!Decode(Encode(m), o));
    }
    {
        // NPC snapshots pack rotations into 32 bits: still well within a degree.
        MsgNpcSnapshot m, o;
        NpcState s;
        s.id = 7;
        s.xf.pos = { -310.25f, 12.5f, 4.f };
        s.xf.rot = Normalize({ 0.f, 0.f, 0.38f, 0.92f });
        s.flags = NpcFlag_Alive | NpcFlag_Pacified;
        m.npcs.push_back(s);
        CHECK(Decode(Encode(m), o) && o.npcs.size() == 1 && Distance(o.npcs[0].xf.pos, s.xf.pos) < 1e-6f);
        CHECK(AngleBetween(o.npcs[0].xf.rot, s.xf.rot) < 0.01f && o.npcs[0].flags == s.flags);
    }
}

TEST(Math_QuatPackingIsAccurate) {
    std::mt19937 s_Rng(7);
    std::uniform_real_distribution<float> s_Dist(-1.f, 1.f);
    float s_Worst = 0.f;

    for (int i = 0; i < 20000; ++i) {
        const Quat s_Q = Normalize({ s_Dist(s_Rng), s_Dist(s_Rng), s_Dist(s_Rng), s_Dist(s_Rng) });
        s_Worst = std::max(s_Worst, AngleBetween(s_Q, UnpackQuat(PackQuat(s_Q))));
    }

    // Identity and its negation survive exactly enough.
    CHECK(AngleBetween(UnpackQuat(PackQuat({ 0.f, 0.f, 0.f, 1.f })), {}) < 0.002f);
    CHECK(AngleBetween(UnpackQuat(PackQuat({ 0.f, 0.f, 0.f, -1.f })), {}) < 0.002f);
    CHECK_MSG(s_Worst < 0.25f * 3.14159265f / 180.f, "worst error %.3f degrees", s_Worst * 180.f / 3.14159265f);
}

TEST(Protocol_PoseFitsAndRoundTrips) {
    std::mt19937 s_Rng(3);
    std::uniform_real_distribution<float> s_Dist(-1.f, 1.f);
    MsgPose m, o;
    m.epoch = 9;
    m.timeMs = 1234;
    m.pose.rootPos = { 0.f, 0.f, 0.02f };
    m.pose.pelvisPos = { 0.01f, -0.03f, 0.95f };

    for (int i = 0; i < 231; ++i)
        m.pose.rotations.push_back(Normalize({ s_Dist(s_Rng), s_Dist(s_Rng), s_Dist(s_Rng), s_Dist(s_Rng) }));

    const auto s_Bytes = Encode(m);
    CHECK_MSG(s_Bytes.size() <= kMaxMessageSize, "%zu bytes", s_Bytes.size());
    REQUIRE(Decode(s_Bytes, o));
    CHECK(o.epoch == 9 && o.timeMs == 1234 && o.pose.rotations.size() == 231);
    CHECK(Distance(o.pose.pelvisPos, m.pose.pelvisPos) < 1e-6f);

    float s_Worst = 0.f;
    for (size_t i = 0; i < 231; ++i)
        s_Worst = std::max(s_Worst, AngleBetween(o.pose.rotations[i], m.pose.rotations[i]));
    CHECK(s_Worst < 0.004f);

    // The largest rig still fits; a pelvis kilometres away doesn't decode.
    m.pose.rotations.resize(kMaxPoseBones);
    CHECK(Encode(m).size() <= kMaxMessageSize);
    m.pose.pelvisPos.z = 5000.f;
    CHECK(!Decode(Encode(m), o));
}


TEST(Protocol_NpcClaimRoundTripsAndRejectsNoId) {
    MsgNpcClaim m { 7, 0x1234abcdull, 450 }, o;
    REQUIRE(Decode(Encode(m), o));
    CHECK(o.epoch == 7 && o.id == 0x1234abcdull && o.tenths == 450);
    auto story=Encode(MsgNpcClaim{7,m.id,50,true,31,0xfffffff0u});
    REQUIRE(Decode(story,o));
    CHECK(o.story && o.generation==31 && o.observedMs==0xfffffff0u);
    for (int i=0;i<8;i++) { story.pop_back(); CHECK(!Decode(story,o)); }
    // An id of 0 names no NPC: refused, not applied to "nobody".
    CHECK(!Decode(Encode(MsgNpcClaim { 7, 0 }), o));
    // Cut short: refused.
    auto s_Bytes = Encode(m);
    s_Bytes.pop_back();
    CHECK(!Decode(s_Bytes, o));
}

TEST(PosePacking_PreservesEveryWordOrUsesRaw) {
    using namespace pose_wire;
    Words input{},result{};
    std::array<uint8_t,Capacity> block{};
    std::mt19937 rnd(41358);
    for (size_t n=0;n<=kMaxPoseBones;++n) {
        for (int kind=0;kind<5;++kind) {
            for (size_t i=0;i<n;++i) {
                switch (kind) {
                    case 0: input[i]=0; break;
                    case 1: input[i]=rnd(); break;
                    case 2: input[i]=0x12340000u|(rnd()&0xffffu); break;
                    case 3: input[i]=i%132<128 ? rnd() : 0; break;
                    default: input[i]=i<130 ? 0xababababu : rnd(); break;
                }
            }
            const auto used=Pack(input,n,block);
            if (!kind && n>=3) CHECK(used);
            if (!used) continue;
            REQUIRE(used<n*4);
            ByteReader reader(block.data(),used);
            REQUIRE(Unpack(reader,n,result) && reader.AtEnd());
            CHECK(std::equal(input.begin(),input.begin()+n,result.begin()));
            ByteReader truncated(block.data(),used-1);
            CHECK(!Unpack(truncated,n,result));
        }
    }
    for (size_t i=0;i<input.size();++i) input[i]=0x01010101u*uint32_t(i);
    CHECK(!Pack(input,input.size(),block));
    CHECK(!Pack(input,input.size()+1,block));
}

TEST(Protocol_PackedPoseAndSparseMaskRoundTrip) {
    using namespace pose_wire;
    MsgNpcPose m,o;
    m.epoch=7; m.id=43; m.timeMs=10; m.generation=3; m.segment=1;
    m.boneCount=kMaxPoseBones;
    m.visual.key=31; m.visual.local.pos={.1f,.2f,1.3f};
    m.rotations.assign(kMaxPoseBones,Quat{});
    m.rotations[131]=Normalize(Quat{.3f,.6f,.2f,.7f});
    auto data=Encode(m);
    REQUIRE(m.ExpandedSize()==1084 && data.size()<320 && data[35]==(Planes|Full|Prop));
    REQUIRE(Decode(data,o) && o.rotations.size()==kMaxPoseBones);
    CHECK(o.visual.key==31 && o.generation==3 && o.segment==1);
    for (size_t i=0;i<m.rotations.size();++i) {
        const auto expected=UnpackQuat(PackQuat(m.rotations[i]));
        const auto& q=o.rotations[i];
        CHECK(q.x==expected.x && q.y==expected.y && q.z==expected.z && q.w==expected.w);
    }
    for (size_t i=0;i<data.size();++i) {
        std::vector<uint8_t> prefix(data.begin(),data.begin()+i);
        CHECK(!Decode(prefix,o));
    }
    m.full=false; m.baseAgeMs=12; m.visual={};
    m.changed.assign(32,0); m.rotations.clear();
    data=Encode(m);
    REQUIRE(data.size()==40 && data[35]==ShortMask && Decode(data,o));
    CHECK(o.rotations.empty() && o.changed==m.changed && !o.visual.key);
    m.changed[31]=255;
    m.rotations.assign(8,Quat{});
    data=Encode(m);
    REQUIRE(data[35]==(Planes|ShortMask) && Decode(data,o));
    CHECK(o.changed==m.changed && o.rotations.size()==8 && o.baseAgeMs==12);
    m.changed.front()=1; m.rotations.emplace_back();
    data=Encode(m);
    REQUIRE(!(data[35]&ShortMask) && Decode(data,o));
    CHECK(o.changed==m.changed && o.rotations.size()==9);
}

TEST(Protocol_PackedPoseRejectsBrokenRunsAndMasks) {
    MsgNpcPose m,o;
    m.id=43; m.boneCount=9; m.rotations.assign(9,Quat{});
    auto bytes=Encode(m);
    REQUIRE(bytes.size()>37 && (bytes[35]&pose_wire::Planes));
    bytes[36]=255;
    CHECK(!Decode(bytes,o));
    bytes[36]=127;
    CHECK(!Decode(bytes,o));
    bytes=Encode(m); bytes[35]|=8;
    CHECK(!Decode(bytes,o));
    bytes=Encode(m); bytes[35]|=pose_wire::ShortMask;
    CHECK(!Decode(bytes,o));
    m.full=false; m.baseAgeMs=1; m.boneCount=231;
    m.changed.assign(29,0); m.changed[28]=1; m.rotations.resize(1);
    bytes=Encode(m);
    REQUIRE(bytes.size()==45 && Decode(bytes,o));
    for (int i:{38,39,40}) {
        auto wrong=bytes; wrong[i]=255;
        CHECK(!Decode(wrong,o));
    }
    bytes[40]=0;
    CHECK(!Decode(bytes,o));
}

TEST(Connection_PreviewUsesOnlySpareBytesInCurrentFlush) {
    Connection sender({1,1},65535,0,42), receiver({2,2},1,0,42);
    std::vector<std::vector<uint8_t>> batch,ack;
    uint64_t a=0,b=0;
    CHECK(!sender.OfferFirstPose({}));
    CHECK(!sender.OfferFirstPose(std::vector<uint8_t>(321,0)));
    CHECK(!sender.SendUnreliable(MsgType::NpcPose,{1},&a,kMaxMessageSize+1));
    REQUIRE(sender.SendUnreliable(MsgType::NpcPose,{1},&a,960));
    REQUIRE(sender.SendUnreliable(MsgType::NpcPose,{2},&b,960));
    for (size_t i=0;i<Connection::kExtraFrames;++i)
        REQUIRE(sender.OfferFirstPose({uint8_t(i+10)}));
    CHECK(!sender.OfferFirstPose({99}));
    sender.Flush(0.,batch);
    REQUIRE(batch.size()==2 && sender.Stats().firstPoseExtras==2);
    REQUIRE(receiver.Receive(batch[1].data(),batch[1].size(),.04));
    Message msg;
    REQUIRE(receiver.PopMessage(msg)); CHECK(msg.payload==std::vector<uint8_t>{2});
    REQUIRE(receiver.PopMessage(msg)); CHECK(msg.payload==std::vector<uint8_t>{11});
    CHECK(!receiver.PopMessage(msg));
    receiver.Flush(.04,ack);
    REQUIRE(ack.size()==1 && sender.Receive(ack[0].data(),ack[0].size(),.08));
    CHECK(!sender.Acknowledged(a) && sender.Acknowledged(b));
    batch.clear();
    REQUIRE(sender.OfferFirstPose(std::vector<uint8_t>(320,0)));
    REQUIRE(sender.SendUnreliable(MsgType::AvatarState,std::vector<uint8_t>(1100,0)));
    sender.Flush(.09,batch);
    REQUIRE(batch.size()==1 && batch[0].size()<=kMaxPacketSize);
    CHECK(sender.Stats().firstPoseExtras==2);
    batch.clear();
    REQUIRE(sender.OfferFirstPose({4}));
    sender.Flush(.10,batch);
    CHECK(batch.empty());
    REQUIRE(sender.SendUnreliable(MsgType::AvatarState,{5}));
    sender.Flush(.11,batch);
    CHECK(sender.Stats().firstPoseExtras==2);
    for (int i=0;i<17;++i) REQUIRE(sender.SendReliable(MsgType::Hello,{1}));
    CHECK(!sender.OfferFirstPose({7}));
}

TEST(Protocol_NpcPoseCarriesOnlyChangedBones) {
    MsgNpcPose m, o;
    m.epoch = 3;
    m.timeMs = 1234;
    m.id = 0xfeedfacecafebeefull;
    m.full = true;
    m.boneCount = 231;
    m.rootPos = { 0.001f, -0.25f, 0.f };
    m.pelvisPos = { 0.f, 0.02f, 1.05f };
    m.rotations.assign(231, Quat {});
    m.rotations[7] = Normalize(Quat { 0.2f, 0.1f, 0.f, 0.97f });

    // A whole one: every bone, and it fits a packet.
    auto s_Bytes = Encode(m);
    CHECK_MSG(s_Bytes.size() <= kMaxMessageSize, "%zu bytes", s_Bytes.size());
    REQUIRE(Decode(s_Bytes, o));
    CHECK(o.full && o.boneCount == 231 && o.rotations.size() == 231 && o.id == m.id);
    CHECK(std::fabs(o.pelvisPos.z - 1.05f) < 0.001f && std::fabs(o.rootPos.y + 0.25f) < 0.001f);
    Pose s_Have;
    REQUIRE(o.ApplyTo(s_Have));
    CHECK(s_Have.rotations.size() == 231 && std::fabs(Dot(s_Have.rotations[7], m.rotations[7])) > 0.9999f);

    // Three bones changed: a small message, laid over the whole one.
    MsgNpcPose c;
    c.epoch = 3;
    c.timeMs = 1300;
    c.baseAgeMs=static_cast<uint16_t>(c.timeMs-m.timeMs);
    c.id = m.id;
    c.full = false;
    c.boneCount = 231;
    c.pelvisPos = { 0.f, 0.03f, 1.04f };
    c.changed.assign((231 + 7) / 8, 0);
    const Quat s_Turned = Normalize(Quat { 0.f, 0.38f, 0.f, 0.92f });

    for (const int b : { 1, 100, 230 }) {
        c.changed[b / 8] |= static_cast<uint8_t>(1u << (b % 8));
        c.rotations.push_back(s_Turned);
    }

    s_Bytes = Encode(c);
    CHECK_MSG(s_Bytes.size() < 80, "%zu bytes", s_Bytes.size());
    REQUIRE(Decode(s_Bytes, o));
    CHECK(!o.full && o.rotations.size() == 3 && o.timeMs-o.baseAgeMs==m.timeMs);
    REQUIRE(o.ApplyTo(s_Have));
    CHECK(std::fabs(Dot(s_Have.rotations[100], s_Turned)) > 0.9999f && std::fabs(Dot(s_Have.rotations[230], s_Turned)) > 0.9999f);
    CHECK(std::fabs(Dot(s_Have.rotations[7], m.rotations[7])) > 0.9999f); // untouched
    CHECK(std::fabs(s_Have.pelvisPos.z - 1.04f) < 0.001f);

    // Changes for a pose of another size (or none yet) can't be laid down.
    Pose s_None;
    CHECK(!o.ApplyTo(s_None));

    // A bit past the last bone is a broken message.
    c.boneCount = 230;
    c.changed.assign((230 + 7) / 8, 0);
    c.changed.back() = 0x80;
    c.rotations.assign(1, Quat {});
    auto s_Bad = Encode(c);
    CHECK(!Decode(s_Bad, o));
}

TEST(Protocol_VictimPoseFitsAndRoundTrips) {
    MsgVictimPose m, o;
    m.body.epoch = 4;
    m.body.timeMs = 77;
    m.body.pose.rotations.assign(231, Quat {});
    m.id = 0x1234567890abcdefull;
    m.xf.pos = { 3.f, -2.f, 1.f };
    m.flags = NpcFlag_Pacified;

    const auto s_Bytes = Encode(m);
    CHECK_MSG(s_Bytes.size() <= kMaxMessageSize, "%zu bytes", s_Bytes.size());
    REQUIRE(Decode(s_Bytes, o));
    CHECK(o.id == m.id && o.flags == NpcFlag_Pacified && o.body.pose.rotations.size() == 231);
    CHECK(Distance(o.xf.pos, m.xf.pos) < 1e-6f);
}

TEST(Protocol_SceneReadyBindsEpochToLoadTicket) {
    for (uint32_t epoch : {0u,15u}) {
        auto bytes=Encode(MsgSceneReady{epoch,99});
        MsgSceneReady out;
        REQUIRE(Decode(bytes,out));
        CHECK(out.epoch==epoch && out.loadTicket==99);
        bytes.resize(4);
        CHECK(!Decode(bytes,out));
    }
}

TEST(Protocol_RejectsTrailingBytes) {
    auto s_Bytes = Encode(MsgSceneReady { 5 });
    s_Bytes.push_back(0);
    MsgSceneReady o;
    CHECK(!Decode(s_Bytes, o));
}

TEST(Protocol_RejectsAbsurdPositions) {
    MsgAvatarState m;
    m.xf.pos = { 1e9f, 0.f, 0.f };
    MsgAvatarState o;
    CHECK(!Decode(Encode(m), o));
}

TEST(Protocol_SceneCompareIgnoresCase) {
    SceneDesc a { "assembly:/_PRO/Scenes/Missions/Miami/scene_flamingo.entity", { "assembly:/_PRO/a.brick" }, "" };
    SceneDesc b { "assembly:/_pro/scenes/missions/miami/scene_flamingo.entity", { "assembly:/_pro/a.brick" }, "x" };
    CHECK(a.SameAs(b));
    b.bricks.push_back("extra");
    CHECK(!a.SameAs(b));
}

// New York, Whittleton Creek and others add a brick for the PC's core count: two PCs with
// different CPUs are still in the same mission (both were told they weren't, 0.11.0).
TEST(Protocol_SceneCompareIgnoresMachineBricks) {
    const std::string s_Mission = "assembly:/_PRO/scenes/missions/skunk/mission_skunk.brick";
    SceneDesc a { "assembly:/_pro/scenes/missions/skunk/scene_skunk.entity",
        { s_Mission, "assembly:/_pro/scenes/missions/skunk/intel_8core_skunk.brick" }, "Skunk" };
    SceneDesc b { "assembly:/_pro/scenes/missions/skunk/scene_skunk.entity", { s_Mission }, "Skunk" };
    CHECK(a.SameAs(b) && b.SameAs(a));

    b.bricks.push_back("assembly:/_pro/scenes/missions/skunk/intel_6core_skunk.brick");
    CHECK(a.SameAs(b));
    CHECK(SceneDesc::IsMachineBrick("assembly:/_pro/scenes/missions/miami/scenario_flamingo_intel_6cores.brick"));
    CHECK(SceneDesc::IsMachineBrick("assembly:/_pro/scenes/missions/Greedy/mission_raccoon/intel_8core_racoon.brick"));
    CHECK(!SceneDesc::IsMachineBrick(s_Mission));
    CHECK(!SceneDesc::IsMachineBrick("assembly:/_pro/scenes/missions/x/intel_core.brick"));
    CHECK(!SceneDesc::IsMachineBrick("assembly:/_pro/intel_8core/mission.brick")); // only the file name counts

    // Order doesn't matter either; another mission brick does.
    SceneDesc c { a.scene, { "y.brick", "x.brick" }, "" };
    SceneDesc d { a.scene, { "X.brick", "y.brick" }, "" };
    CHECK(c.SameAs(d));
    d.bricks.push_back("z.brick");
    CHECK(!c.SameAs(d) && !c.DiffersInDifficulty(d));
}

TEST(Protocol_SceneDifficultyDifference) {
    const std::string s_Scene = "assembly:/_pro/scenes/missions/Greedy/mission_raccoon/scene_raccoon_basic.entity";
    const std::string s_Mission = "assembly:/_pro/scenes/missions/Greedy/mission_raccoon/mission_raccoon.brick";
    SceneDesc s_Normal { s_Scene, { s_Mission }, "Raccoon" };
    SceneDesc s_Master { s_Scene, { s_Mission, "assembly:/_pro/scenes/missions/Greedy/mission_raccoon/difficulty_hard_raccoon.brick" }, "Raccoon" };
    CHECK(!s_Normal.SameAs(s_Master));
    CHECK(s_Normal.DiffersInDifficulty(s_Master) && s_Master.DiffersInDifficulty(s_Normal));
    CHECK(!s_Normal.DiffersInDifficulty(s_Normal));
}

template <class T>
static void FuzzDecoder(std::mt19937& p_Rng, const std::vector<uint8_t>& p_Seed, int p_Iterations) {
    std::uniform_int_distribution<int> s_Byte(0, 255);

    for (int i = 0; i < p_Iterations; ++i) {
        std::vector<uint8_t> s_Data = p_Seed;
        const int s_Mutations = 1 + static_cast<int>(p_Rng() % 8);

        for (int m = 0; m < s_Mutations; ++m) {
            switch (p_Rng() % 4) {
                case 0:
                    if (!s_Data.empty())
                        s_Data[p_Rng() % s_Data.size()] = static_cast<uint8_t>(s_Byte(p_Rng));
                    break;
                case 1:
                    if (!s_Data.empty())
                        s_Data.resize(p_Rng() % s_Data.size());
                    break;
                case 2:
                    s_Data.push_back(static_cast<uint8_t>(s_Byte(p_Rng)));
                    break;
                default:
                    s_Data.insert(s_Data.begin() + (s_Data.empty() ? 0 : p_Rng() % s_Data.size()),
                        static_cast<uint8_t>(s_Byte(p_Rng)));
                    break;
            }
        }

        T s_Out;
        Decode(s_Data, s_Out); // must not crash or overread; result doesn't matter
    }
}

TEST(Fuzz_AllDecoders) {
    std::mt19937 s_Rng(1234);
    constexpr int c_Iterations = 20000;

    MsgSceneInfo s_Scene;
    s_Scene.scene.scene = "assembly:/_pro/scenes/missions/paris/_scene_paris.entity";
    s_Scene.scene.bricks = { "a", "b", "c" };

    MsgNpcSnapshot s_Snapshot;
    s_Snapshot.npcs.resize(5);

    FuzzDecoder<MsgHello>(s_Rng, Encode(MsgHello { 1, "0.1.0", "3.240.1", "Bob" }), c_Iterations);
    FuzzDecoder<MsgWelcome>(s_Rng, Encode(MsgWelcome { "Host", "3.240.1" }), c_Iterations);
    FuzzDecoder<MsgReject>(s_Rng, Encode(MsgReject { "nope" }), c_Iterations);
    FuzzDecoder<MsgSceneInfo>(s_Rng, Encode(s_Scene), c_Iterations);
    FuzzDecoder<MsgSceneReady>(s_Rng, Encode(MsgSceneReady { 1 }), c_Iterations);
    FuzzDecoder<MsgAvatarState>(s_Rng, Encode(MsgAvatarState {}), c_Iterations);
    {
        MsgPose s_Pose;
        s_Pose.pose.rotations.resize(40);
        FuzzDecoder<MsgPose>(s_Rng, Encode(s_Pose), c_Iterations);
    }
    FuzzDecoder<MsgWornOutfit>(s_Rng, Encode(MsgWornOutfit{1,1,"kit",{{"kit",0,0}}}), c_Iterations);
    FuzzDecoder<MsgOutfit>(s_Rng, Encode(MsgOutfit {}), c_Iterations);
    FuzzDecoder<MsgNpcSnapshot>(s_Rng, Encode(s_Snapshot), c_Iterations);
    FuzzDecoder<MsgNpcDied>(s_Rng, Encode(MsgNpcDied { 1, 2 }), c_Iterations);
    FuzzDecoder<MsgMissionEvent>(s_Rng, Encode(MsgMissionEvent { "Kill", "{}" }), c_Iterations);
    FuzzDecoder<MsgChat>(s_Rng, Encode(MsgChat { 0, "hello there" }), c_Iterations);
    FuzzDecoder<MsgMark>(s_Rng, Encode(MsgMark { 1, 2, { 3.f, 4.f, 5.f } }), c_Iterations);
    FuzzDecoder<MsgBusy>(s_Rng, Encode(MsgBusy { 60, LoadStage_Loading, "scene" }), c_Iterations);
    FuzzDecoder<MsgPlayerState>(s_Rng, Encode(MsgPlayerState { PlayerFlag_Trespassing, 2, 3, {} }), c_Iterations);
}

// Drives two Connections over the simulated network.
struct ConnectionPair {
    ConnectionPair(uint32_t p_Seed, uint16_t p_Seq, uint16_t p_RelId) :
        net(SimNetwork::Create(p_Seed)),
        sa(net->Open({ 1, 1 })),
        sb(net->Open({ 2, 2 })),
        a({ 2, 2 }, p_Seq, p_RelId),
        b({ 1, 1 }, static_cast<uint16_t>(p_Seq + 31000), p_RelId) {}

    void Step(double p_Now) {
        net->SetTime(p_Now);
        Pump(*sa, a, p_Now, inboxA);
        Pump(*sb, b, p_Now, inboxB);

        std::vector<std::vector<uint8_t>> s_Out;
        a.Flush(p_Now, s_Out);
        for (auto& d : s_Out) sa->SendTo({ 2, 2 }, d.data(), d.size());

        s_Out.clear();
        b.Flush(p_Now, s_Out);
        for (auto& d : s_Out) sb->SendTo({ 1, 1 }, d.data(), d.size());
    }

    static void Pump(IDatagramSocket& p_Sock, Connection& p_Conn, double p_Now, std::vector<Message>& p_Inbox) {
        uint8_t s_Buf[2048];
        Endpoint s_From;
        int n;

        while ((n = p_Sock.RecvFrom(s_From, s_Buf, sizeof(s_Buf))) >= 0) {
            p_Conn.Receive(s_Buf, static_cast<size_t>(n), p_Now);
            Message m;
            while (p_Conn.PopMessage(m)) p_Inbox.push_back(std::move(m));
        }
    }

    std::shared_ptr<SimNetwork> net;
    std::unique_ptr<IDatagramSocket> sa, sb;
    Connection a, b;
    std::vector<Message> inboxA, inboxB;
};

static void RunReliableChaos(uint32_t p_Seed, uint16_t p_Seq, uint16_t p_RelId, double p_Loss, int p_Count) {
    ConnectionPair p(p_Seed, p_Seq, p_RelId);
    p.net->config = { 0.01, 0.2, p_Loss, 0.1, false };

    int s_Sent = 0;
    int s_Unreliable = 0;
    double t = 0.0;

    for (; t < 120.0; t += 1.0 / 60.0) {
        // Feed a few messages per tick in both directions, mixed with unreliable traffic.
        for (int k = 0; k < 4 && s_Sent < p_Count; ++k, ++s_Sent) {
            ByteWriter w;
            w.U32(static_cast<uint32_t>(s_Sent));
            p.a.SendReliable(MsgType::MissionEvent, w.Data());
            p.b.SendReliable(MsgType::MissionEvent, w.Data());
        }

        ByteWriter u;
        u.U32(static_cast<uint32_t>(s_Unreliable++));
        p.a.SendUnreliable(MsgType::AvatarState, u.Data());

        p.Step(t);

        if (s_Sent == p_Count && p.a.Stats().reliablePending == 0 && p.b.Stats().reliablePending == 0)
            break;
    }

    const auto s_Check = [&](const std::vector<Message>& p_Inbox, const char* p_Side) {
        uint32_t s_Expected = 0;
        bool s_InOrder = true;
        int64_t s_LastUnreliable = -1;
        bool s_UnreliableMonotonic = true;
        size_t s_Late = 0;

        for (const auto& m : p_Inbox) {
            ByteReader r(m.payload);
            uint32_t v = 0;
            r.U32(v);

            if (m.type == MsgType::MissionEvent) {
                if (v != s_Expected) s_InOrder = false;
                ++s_Expected;
            }
            // Unreliable ones arrive newest first, each newer than the last, except those marked
            // late (in a packet a newer one overtook), which are older.
            else if (m.late) {
                if (static_cast<int64_t>(v) >= s_LastUnreliable) s_UnreliableMonotonic = false;
                ++s_Late;
            }
            else {
                if (static_cast<int64_t>(v) <= s_LastUnreliable) s_UnreliableMonotonic = false;
                s_LastUnreliable = v;
            }
        }

        CHECK_MSG(s_InOrder && s_Expected == static_cast<uint32_t>(p_Count), "%s got %u of %d reliable, in order=%d",
            p_Side, s_Expected, p_Count, s_InOrder);
        CHECK_MSG(s_UnreliableMonotonic, "%s saw stale unreliable messages not marked late (%zu late)", p_Side, s_Late);
    };

    s_Check(p.inboxB, "B");
    s_Check(p.inboxA, "A");
    CHECK_MSG(t < 120.0, "did not drain within 120 s (pending a=%zu b=%zu)", p.a.Stats().reliablePending,
        p.b.Stats().reliablePending);
}

TEST(Connection_NoAckBeforeFirstReceive) {
    Connection client({1, 47047}), host({2, 47047});
    std::vector<std::vector<uint8_t>> packets;
    host.SendReliable(MsgType::Welcome, {1});
    host.Flush(0.0, packets);
    REQUIRE(!packets.empty());
    packets.clear(); // Welcome lost
    client.SendReliable(MsgType::Hello, {2});
    client.Flush(0.3, packets);
    REQUIRE(!packets.empty());
    REQUIRE(host.Receive(packets[0].data(), packets[0].size(), 0.4));
    CHECK(host.Stats().reliablePending == 1);
    packets.clear();
    host.Flush(1.0, packets);
    REQUIRE(!packets.empty());
    REQUIRE(client.Receive(packets[0].data(), packets[0].size(), 1.1));
    Message m;
    REQUIRE(client.PopMessage(m));
    CHECK(m.type == MsgType::Welcome);
}

namespace {
std::vector<uint8_t> CrowdDatagram(uint16_t sequence,bool mixed=false) {
    Connection sender({1,1},sequence,0,42);
    if (mixed) {
        sender.SendReliable(MsgType::Hello,{91});
        sender.SendUnreliable(MsgType::AvatarState,{92});
        sender.SendUnreliable(MsgType::NpcSnapshot,{93});
    }
    sender.SendUnreliable(MsgType::NpcPose,{94});
    std::vector<std::vector<uint8_t>> batch;
    sender.Flush(0.,batch);
    return batch.at(0);
}
}

TEST(Connection_CrowdBeyondAckWindowOnlyRecoversMissingActorSamples) {
    for (int initial:{12,65530}) {
        Connection receiver({2,2},1,0,42);
        Message msg;
        auto feed=[&](uint16_t step,double now,bool mixed=false) {
            auto packet=CrowdDatagram(static_cast<uint16_t>(initial+step),mixed);
            return receiver.Receive(packet.data(),packet.size(),now);
        };
        REQUIRE(feed(0,0.));
        REQUIRE(receiver.PopMessage(msg));
        REQUIRE(feed(46,.03));
        REQUIRE(receiver.PopMessage(msg));
        std::vector<std::vector<uint8_t>> acks;
        receiver.Flush(.04,acks);
        REQUIRE(acks.size()==1);
        REQUIRE(feed(3,.05,true));
        REQUIRE(receiver.PopMessage(msg)); CHECK(msg.late && msg.type==MsgType::NpcSnapshot && msg.payload[0]==93);
        REQUIRE(receiver.PopMessage(msg)); CHECK(msg.late && msg.type==MsgType::NpcPose && msg.payload[0]==94);
        CHECK(!receiver.PopMessage(msg));
        REQUIRE(feed(3,.06,true));
        REQUIRE(feed(0,.06,true));
        CHECK(!receiver.PopMessage(msg));
        CHECK(receiver.Stats().extendedPoses==1 && receiver.Stats().extendedPositions==1);
        acks.clear();
        receiver.Flush(.07,acks);
        CHECK(acks.empty()); // cannot ACK a packet 43 places back
        // Discarding an old reliable copy must not consume its ordered ID.
        REQUIRE(feed(47,.09,true));
        REQUIRE(receiver.PopMessage(msg)); CHECK(msg.type==MsgType::Hello && !msg.late);
    }
}

TEST(Connection_CrowdGapExpiresAndOrdinaryArrivalsStayConsumed) {
    Connection receiver({2,2},0,0,42);
    Message msg;
    auto read=[&](uint16_t seq,double now) {
        auto packet=CrowdDatagram(seq);
        return receiver.Receive(packet.data(),packet.size(),now) && receiver.PopMessage(msg);
    };
    REQUIRE(read(0,.01)); REQUIRE(read(12,.02));
    REQUIRE(read(5,.03)); CHECK(msg.late);
    REQUIRE(read(51,.04)); CHECK(!msg.late);
    CHECK(!read(5,.05)); // already received inside the 32-bit bitmap
    CHECK(!read(4,.221)); // a later gap must not renew this one
    REQUIRE(read(14,.226)); CHECK(msg.late);
    REQUIRE(read(220,.24));
    CHECK(!read(92,.26)); // outside the bounded history
    REQUIRE(read(93,.27)); CHECK(msg.late);
    CHECK(!read(93,.28));
    CHECK(receiver.Stats().extendedPoses==2);
}

TEST(Connection_CrowdGapIgnoresMalformedOrWrongSessionData) {
    Connection receiver({2,2},0,0,42),foreign({2,2},0,0,17);
    Message msg;
    for (auto seq:{100,167}) {
        auto packet=CrowdDatagram(uint16_t(seq));
        REQUIRE(receiver.Receive(packet.data(),packet.size(),.1));
        REQUIRE(receiver.PopMessage(msg));
    }
    auto packet=CrowdDatagram(102);
    CHECK(!receiver.Receive(packet.data(),packet.size()-1,.12));
    CHECK(!foreign.Receive(packet.data(),packet.size(),.13));
    REQUIRE(receiver.Receive(packet.data(),packet.size(),.14));
    REQUIRE(receiver.PopMessage(msg)); CHECK(msg.late);
    CHECK(!receiver.PopMessage(msg));
}

TEST(Connection_RepairBasisCannotSplitDelayOrReplaceItsDelta) {
    for (int mode:{0,1,2,3,4}) {
        Connection a({1,1}),b({2,2});
        std::vector<std::vector<uint8_t>> batch;
        uint64_t receipt=0;
        const auto size=mode==1 ? kMaxMessageSize : 60u;
        REQUIRE(a.SendUnreliable(MsgType::NpcPose,std::vector<uint8_t>(size,2),&receipt));
        CHECK(!a.OfferBasis(0,{1}));
        CHECK(!a.OfferBasis(receipt+1,{1}));
        CHECK(!a.OfferBasis(receipt,std::vector<uint8_t>(Connection::kExtraBytes+1,1)));
        if (mode==2) REQUIRE(a.OfferFirstPose({3}));
        if (mode==3) {
            uint64_t other=0;
            REQUIRE(a.SendUnreliable(MsgType::AvatarState,{4},&other));
            CHECK(!a.OfferBasis(other,{1}));
            CHECK(!a.OfferBasis(receipt,{1}));
        } else {
            // Even the largest normal message leaves room for a
            // one-byte test payload. Exercise a non-fitting basis too.
            REQUIRE(a.OfferBasis(receipt,std::vector<uint8_t>(mode==1?200u:1u,1)));
            CHECK(!a.OfferBasis(receipt,{9}));
        }
        if (mode==4) for (int i=0;i<17;++i) REQUIRE(a.SendReliable(MsgType::Hello,{5}));
        a.Flush(.01,batch);
        REQUIRE(batch.size()==1);
        CHECK(batch[0].size()<=kMaxPacketSize);
        REQUIRE(b.Receive(batch[0].data(),batch[0].size(),.02));
        Message msg;
        for (int i=0;mode==4 && i<17;++i) REQUIRE(b.PopMessage(msg));
        if (mode==0) {
            REQUIRE(b.PopMessage(msg)); CHECK(msg.payload[0]==1);
        }
        REQUIRE(b.PopMessage(msg)); CHECK(msg.payload.size()==size && msg.payload[0]==2);
        if (mode==2 || mode==3) {
            REQUIRE(b.PopMessage(msg)); CHECK(msg.payload[0]==(mode==2?3:4));
        }
        CHECK(!b.PopMessage(msg));
        CHECK(a.Stats().poseBases==(mode==0?1u:0u));
        CHECK(!a.OfferBasis(receipt,{1}));
    }
}

TEST(Connection_FullPoseReceiptsTrackTheActualDatagramAndExpire) {
    Connection sender({1,1},65535,0,42), receiver({2,2},1,0,42);
    uint64_t a=0,b=0,c=1;
    std::vector<std::vector<uint8_t>> batch,ack;
    REQUIRE(sender.SendUnreliable(MsgType::NpcPose,std::vector<uint8_t>(900,1),&a));
    REQUIRE(sender.SendUnreliable(MsgType::NpcPose,std::vector<uint8_t>(900,2),&b));
    CHECK(!sender.SendUnreliable(MsgType::NpcPose,std::vector<uint8_t>(kMaxMessageSize+1),&c));
    CHECK(a && b && a!=b && !c);
    sender.Flush(0.,batch);
    REQUIRE(batch.size()==2);
    CHECK(!sender.Acknowledged(a) && !sender.Acknowledged(b));
    REQUIRE(receiver.Receive(batch[1].data(),batch[1].size(),.04));
    receiver.Flush(.04,ack);
    REQUIRE(ack.size()==1);
    REQUIRE(sender.Receive(ack[0].data(),ack[0].size(),.08));
    CHECK(!sender.Acknowledged(a) && sender.Acknowledged(b));
    REQUIRE(receiver.Receive(batch[0].data(),batch[0].size(),.09));
    ack.clear();
    receiver.Flush(.09,ack);
    REQUIRE(ack.size()==1);
    CHECK(sender.Receive(ack[0].data(),ack[0].size(),.11));
    CHECK(sender.Acknowledged(a) && sender.Acknowledged(b));
    batch.clear();
    for (int i=0;i<257;++i)
        REQUIRE(sender.SendUnreliable(MsgType::NpcPose,{3},&c));
    sender.Flush(.13,batch);
    CHECK(!sender.Acknowledged(a) && !sender.Acknowledged(b) && !sender.Acknowledged(c));
}

TEST(Connection_FreshPoseSeedNeedsAProvenGap) {
    Connection sender({1,1}),receiver({2,2});
    uint64_t seed=0;
    sender.SendUnreliable(MsgType::NpcPose,{1},&seed);
    std::vector<std::vector<uint8_t>> first,next,ack;
    sender.Flush(0.,first);
    REQUIRE(first.size()==1);
    CHECK(!sender.MissingAfterProgress(seed,.25));
    for (int i=1;i<=3;++i) {
        next.clear();
        sender.SendUnreliable(MsgType::AvatarState,{2});
        sender.Flush(.02*i,next);
        REQUIRE(next.size()==1);
        CHECK(receiver.Receive(next.front().data(),next.front().size(),.09));
    }
    receiver.Flush(.10,ack);
    REQUIRE(ack.size()==1);
    CHECK(sender.Receive(ack.front().data(),ack.front().size(),.11));
    CHECK(!sender.MissingAfterProgress(seed,.12));
    CHECK(sender.MissingAfterProgress(seed,.16));
    CHECK(receiver.Receive(first.front().data(),first.front().size(),.18));
    ack.clear();
    receiver.Flush(.19,ack);
    REQUIRE(ack.size()==1);
    CHECK(sender.Receive(ack.front().data(),ack.front().size(),.22));
    CHECK(!sender.MissingAfterProgress(seed,.23) && sender.Acknowledged(seed));
}

TEST(Connection_PoseRecoveryYieldsToFirstFramesAndExistingDatagrams) {
    Connection a({1,1}),b({2,2});
    std::vector<std::vector<uint8_t>> batch;
    CHECK(!a.OfferMotion({10}));
    for (int i=0;i<34;++i) {
        b.SendUnreliable(MsgType::AvatarState,{0});
        batch.clear(); b.Flush(i*.01,batch);
        REQUIRE(batch.size()==1);
        if (i==0 || i==33) REQUIRE(a.Receive(batch[0].data(),batch[0].size(),.35));
    }
    REQUIRE(a.Lossy());
    CHECK(!a.OfferMotion({}));
    CHECK(!a.OfferMotion(std::vector<uint8_t>(kMaxMessageSize,0)));
    REQUIRE(a.OfferMotion({2}));
    REQUIRE(a.OfferFirstPose({1}));
    a.SendUnreliable(MsgType::AvatarState,{3});
    batch.clear(); a.Flush(.36,batch);
    REQUIRE(batch.size()==1 && a.Stats().firstPoseExtras==1 && !a.Stats().motionExtras);
    batch.clear();
    REQUIRE(a.OfferMotion({2})); a.Flush(.37,batch);
    CHECK(batch.empty());
    a.SendUnreliable(MsgType::AvatarState,{3});
    a.Flush(.38,batch);
    CHECK(!a.Stats().motionExtras);
    for (size_t i=0;i<Connection::kExtraFrames;++i) REQUIRE(a.OfferMotion({2}));
    CHECK(!a.OfferMotion({10}));
    a.SendUnreliable(MsgType::AvatarState,{3});
    batch.clear(); a.Flush(.39,batch);
    REQUIRE(batch.size()==1 && a.Stats().motionExtras==1);
    REQUIRE(b.Receive(batch[0].data(),batch[0].size(),.40));
    Message msg;
    REQUIRE(b.PopMessage(msg)); CHECK(msg.payload==std::vector<uint8_t>{3});
    REQUIRE(b.PopMessage(msg)); CHECK(msg.payload==std::vector<uint8_t>{2});
    CHECK(!b.PopMessage(msg));
}

TEST(Connection_TransitionCopiesAreBoundedAndReuseTheOrderedId) {
    for (int mode:{0,1,2,3,4}) {
        Connection a({1,1}),b({2,2});
        std::vector<std::vector<uint8_t>> batch;
        // Two received packets separated by a burst of loss.
        for (int i=0;i<34;++i) {
            b.SendUnreliable(MsgType::AvatarState,{0});
            batch.clear(); b.Flush(i*.01,batch);
            REQUIRE(batch.size()==1);
            if (i==0 || i==33 || mode==0) CHECK(a.Receive(batch[0].data(),batch[0].size(),.35));
        }
        const bool copy=mode==1;
        a.SendReliable(MsgType::NpcDecisions,std::vector<uint8_t>(mode==2?241:32,1),mode!=3);
        a.SendReliable(MsgType::NpcOwners,{2},mode==1);
        batch.clear(); a.Flush(.36,batch);
        REQUIRE(batch.size()==1);
        auto original=batch.front();
        batch.clear(); a.Flush(.40,batch);
        CHECK(batch.empty()); // cannot create an extra datagram
        a.SendUnreliable(MsgType::AvatarState,std::vector<uint8_t>(mode==4?1100:16,0));
        a.SendUnreliable(MsgType::AvatarState,std::vector<uint8_t>(mode==4?48:16,0));
        a.Flush(.41,batch);
        REQUIRE(batch.size()==1);
        CHECK(a.Stats().transitionCopies==unsigned(copy));
        CHECK(b.Receive(batch[0].data(),batch[0].size(),.43));
        batch.clear(); a.SendUnreliable(MsgType::AvatarState,{0}); a.Flush(.44,batch);
        // Mode 4 had no room in the previous datagram. The next one fits.
        CHECK(a.Stats().transitionCopies==unsigned(copy || mode==4));
        CHECK(b.Receive(original.data(),original.size(),.45));
        int decisions=0,owners=0;
        Message item;
        while (b.PopMessage(item)) {
            if (item.type==MsgType::NpcDecisions) ++decisions;
            if (item.type==MsgType::NpcOwners) { CHECK(decisions==1); ++owners; }
        }
        CHECK(decisions==1 && owners==1);
    }
}

TEST(Connection_ConfirmedGapUnblocksOneOrderedBatchAcrossWrap) {
    Connection sender({1,1},65533,65535,42), receiver({2,2},1,65535,42);
    using Packets=std::vector<std::vector<uint8_t>>;
    Packets lost;
    sender.SendReliable(MsgType::NpcOwners,{1});
    sender.SendReliable(MsgType::NpcDecisions,{2});
    sender.Flush(0,lost);
    sender.Flush(.21,lost);
    REQUIRE(lost.size()==2);
    for (int i=1;i<=3;++i) {
        Packets next;
        sender.SendReliable(MsgType::MissionEvent,{static_cast<uint8_t>(2+i)});
        sender.Flush(.21+i*.02,next);
        REQUIRE(next.size()==1);
        CHECK(receiver.Receive(next[0].data(),next[0].size(),.30+i*.02));
    }
    Message message;
    CHECK(!receiver.PopMessage(message));
    Packets ack;
    receiver.Flush(.36,ack);
    REQUIRE(ack.size()==1);
    CHECK(sender.Receive(ack[0].data(),ack[0].size(),.38));
    Packets recovery;
    sender.Flush(.38,recovery);
    REQUIRE(sender.Stats().resends==4);
    REQUIRE(recovery.size()==1);
    CHECK(receiver.Receive(recovery[0].data(),recovery[0].size(),.43));
    // Delayed original and its repeat cannot play the same action twice.
    for (const auto& packet:lost) CHECK(receiver.Receive(packet.data(),packet.size(),.44));
    for (int i=1;i<=5;++i) {
        REQUIRE(receiver.PopMessage(message));
        REQUIRE(message.payload.size()==1);
        CHECK(message.payload[0]==i);
    }
    CHECK(!receiver.PopMessage(message));
    ack.clear();
    receiver.Flush(.45,ack);
    REQUIRE(ack.size()==1);
    CHECK(sender.Receive(ack[0].data(),ack[0].size(),.50));
    CHECK(sender.Stats().reliablePending==0);
}

TEST(Connection_RepeatedAckAndSameFrameBurstsDoNotProveLoss) {
    for (int count:{2,6}) {
        Connection sender({1,1}), receiver({2,2});
        std::vector<std::vector<uint8_t>> packets,ack;
        sender.SendReliable(MsgType::MissionEvent,{1});
        sender.Flush(0,packets);
        sender.Flush(.21,packets);
        for (int i=1;i<=count;++i) {
            sender.SendUnreliable(MsgType::AvatarState,{2});
            sender.Flush(count==2?.21+i*.02:.21,packets);
            const auto& packet=packets.back();
            CHECK(receiver.Receive(packet.data(),packet.size(),.33));
        }
        receiver.Flush(.34,ack);
        REQUIRE(ack.size()==1);
        for (int i=0;i<5;++i) CHECK(sender.Receive(ack[0].data(),ack[0].size(),.38));
        sender.Flush(.38,packets);
        CHECK(sender.Stats().resends==1);
        sender.Flush(1.5,packets);
        CHECK(sender.Stats().resends==2);
    }
}

TEST(Connection_ReliableInOrderUnderChaos) {
    RunReliableChaos(1, 0, 0, 0.25, 3000);
}

TEST(Connection_ReliableSurvivesSequenceWrap) {
    RunReliableChaos(2, 65400, 64000, 0.2, 4000);
}

TEST(Connection_ReliableUnderHeavyLoss) {
    RunReliableChaos(3, 100, 100, 0.5, 600);
}

TEST(Connection_MeasuresRtt) {
    ConnectionPair p(4, 0, 0);
    p.net->config = { 0.05, 0.05, 0.0, 0.0, false };

    for (double t = 0.0; t < 3.0; t += 1.0 / 60.0)
        p.Step(t);

    // 50 ms each way plus up to one tick of ack delay on each side.
    const double s_Rtt = p.a.Stats().rttMs;
    CHECK_MSG(s_Rtt > 95.0 && s_Rtt < 140.0, "rtt %.1f ms", s_Rtt);
}

// The partner sends (and so acks) only every 100 ms, as a quiet client does: the ping players see
// stays the link's own round trip, the playback estimate covers the ack wait too ("double ping").
TEST(Connection_PingIsTheLinkNotTheAckWait) {
    ConnectionPair p(5, 0, 0);
    p.net->config = { 0.03, 0.03, 0.0, 0.0, false };
    int s_Tick = 0;

    for (double t = 0.0; t < 6.0; t += 1.0 / 60.0, ++s_Tick) {
        p.net->SetTime(t);
        ConnectionPair::Pump(*p.sa, p.a, t, p.inboxA);
        ByteWriter u;
        u.U32(static_cast<uint32_t>(s_Tick));
        p.a.SendUnreliable(MsgType::AvatarState, u.Data());
        std::vector<std::vector<uint8_t>> s_Out;
        p.a.Flush(t, s_Out);
        for (auto& d : s_Out) p.sa->SendTo({ 2, 2 }, d.data(), d.size());

        // B takes in and answers only every sixth tick.
        if (s_Tick % 6 == 0) {
            ConnectionPair::Pump(*p.sb, p.b, t, p.inboxB);
            s_Out.clear();
            p.b.Flush(t, s_Out);
            for (auto& d : s_Out) p.sb->SendTo({ 1, 1 }, d.data(), d.size());
        }
    }

    const auto s_Stats = p.a.Stats();
    CHECK_MSG(s_Stats.pingMs > 55.0 && s_Stats.pingMs < 95.0, "ping %.1f ms (link 60 ms)", s_Stats.pingMs);
    CHECK_MSG(s_Stats.rttMs > s_Stats.pingMs + 15.0, "rtt %.1f ms should cover the ack wait over ping %.1f", s_Stats.rttMs, s_Stats.pingMs);
}

TEST(Connection_RejectsOversizedMessages) {
    Connection c({ 1, 1 });
    CHECK(!c.SendReliable(MsgType::MissionEvent, std::vector<uint8_t>(kMaxMessageSize + 1)));
    CHECK(c.SendReliable(MsgType::MissionEvent, std::vector<uint8_t>(kMaxMessageSize)));

    std::vector<std::vector<uint8_t>> s_Out;
    c.Flush(0.0, s_Out);
    REQUIRE(!s_Out.empty());

    for (const auto& d : s_Out)
        CHECK(d.size() <= kMaxPacketSize);
}

// A burst of unreliable messages bigger than one flush goes out over the next flushes, in order;
// only what is still waiting after kUnreliableHold is dropped.
TEST(Connection_UnreliableBurstSpreadsOverFlushes) {
    Connection s_Sender({ 1, 1 });
    Connection s_Receiver({ 2, 2 });

    for (int i = 0; i < 40; ++i) {
        std::vector<uint8_t> s_Payload(1000, static_cast<uint8_t>(i));
        s_Sender.SendUnreliable(MsgType::NpcSnapshot, std::move(s_Payload));
    }

    std::vector<std::vector<uint8_t>> s_Out;
    s_Sender.Flush(0.0, s_Out);
    CHECK_MSG(s_Out.size() <= Connection::kMaxPacketsPerFlush + 1, "%zu packets in one flush", s_Out.size());
    const size_t s_First = s_Out.size();

    for (double t = 1.0 / 60.0; t < 0.1; t += 1.0 / 60.0)
        s_Sender.Flush(t, s_Out);

    for (const auto& d : s_Out)
        s_Receiver.Receive(d.data(), d.size(), 0.2);

    Message s_Msg;
    int s_Got = 0, s_Expected = 0;
    bool s_InOrder = true;

    while (s_Receiver.PopMessage(s_Msg)) {
        if (s_Msg.type != MsgType::NpcSnapshot)
            continue;

        s_InOrder &= !s_Msg.payload.empty() && s_Msg.payload[0] == s_Expected;
        ++s_Expected;
        ++s_Got;
    }

    CHECK_MSG(s_Got == 40, "%d of 40 arrived (first flush %zu packets)", s_Got, s_First);
    CHECK(s_InOrder);
    CHECK(s_Sender.Stats().unreliableDropped == 0 && s_Sender.Stats().unreliableDeferred > 0);

    // Waiting longer than the hold: stale, dropped.
    for (int i = 0; i < 40; ++i)
        s_Sender.SendUnreliable(MsgType::NpcSnapshot, std::vector<uint8_t>(1000, 1));

    s_Out.clear();
    s_Sender.Flush(1.0, s_Out);
    s_Sender.Flush(1.0 + Connection::kUnreliableHold + 0.05, s_Out);
    CHECK(s_Sender.Stats().unreliableDropped > 0);
}

TEST(Fuzz_ConnectionReceive) {
    std::mt19937 s_Rng(99);

    // Real packets to mutate.
    Connection s_Sender({ 1, 1 });
    for (int i = 0; i < 20; ++i) {
        s_Sender.SendReliable(MsgType::Outfit, Encode(MsgOutfit {}));
        s_Sender.SendUnreliable(MsgType::AvatarState, Encode(MsgAvatarState {}));
    }

    std::vector<std::vector<uint8_t>> s_Seeds;
    s_Sender.Flush(0.0, s_Seeds);
    REQUIRE(!s_Seeds.empty());

    Connection s_Victim({ 2, 2 });

    for (int i = 0; i < 100000; ++i) {
        std::vector<uint8_t> d = s_Seeds[s_Rng() % s_Seeds.size()];

        if (i % 3 == 0) {
            d.resize(s_Rng() % 64);
            for (auto& b : d) b = static_cast<uint8_t>(s_Rng());
            if (d.size() >= 2) { d[0] = kPacketMagic & 0xFF; d[1] = kPacketMagic >> 8; }
        }
        else {
            const int s_Mut = 1 + static_cast<int>(s_Rng() % 6);
            for (int m = 0; m < s_Mut && !d.empty(); ++m) d[2 + s_Rng() % (d.size() - 2)] = static_cast<uint8_t>(s_Rng());
            if (s_Rng() % 4 == 0) d.resize(s_Rng() % (d.size() + 1));
        }

        s_Victim.Receive(d.data(), d.size(), i * 0.001);

        Message m;
        while (s_Victim.PopMessage(m)) {
            CHECK(m.payload.size() <= kMaxMessageSize);
        }
    }

    CHECK(s_Victim.Stats().packetsMalformed > 0);
}

TEST(Interpolation_PlaysBackWithDelay) {
    SnapshotBuffer b(0.1);
    Transform x0, x1;
    x0.pos = { 0, 0, 0 };
    x1.pos = { 10, 0, 0 };

    Transform out;
    CHECK(!b.Sample(0.0, out));

    b.Push(1.0, 1000, x0);
    b.Push(2.0, 2000, x1);

    CHECK(b.Sample(1.05, out) && out.pos.x == 0.f);           // before the first snapshot + delay
    CHECK(b.Sample(1.6, out) && std::fabs(out.pos.x - 5.f) < 1e-4f); // halfway (1.5 + 0.1)
    CHECK(b.Sample(5.0, out) && out.pos.x == 10.f);           // holds the last pose

    // Out-of-order snapshots are dropped.
    Transform stale;
    stale.pos = { -100, 0, 0 };
    b.Push(2.1, 1000, stale);
    CHECK(b.Sample(5.0, out) && out.pos.x == 10.f);
}

// NPCs are sent only while they move: one standing 1.5 s and then walking must stand still in
// playback until it really walks, not glide across the whole gap.
TEST(Interpolation_StillGapIsHeld) {
    SnapshotBuffer b(0.1);
    b.SetHoldGap(0.6);
    Transform x;
    Transform out;

    x.pos = { 0, 0, 0 };
    b.Push(1.0, 1000, x); // stops here
    x.pos = { 0.1f, 0, 0 };
    b.Push(2.5, 2500, x); // walks off 1.5 s later
    x.pos = { 0.2f, 0, 0 };
    b.Push(2.567, 2567, x);

    // 1.0 s into the stand (sender time 2.0, played back at 2.1): still where it stopped.
    CHECK(b.Sample(2.1, out) && out.pos.x == 0.f);
    // And just after it set off, moving as sent.
    CHECK(b.Sample(2.6, out) && out.pos.x > 0.05f && out.pos.x <= 0.1f);

    // Without the hold (the avatar stream, sent all the time), a gap is played across as before.
    SnapshotBuffer c(0.1);
    x.pos = { 0, 0, 0 };
    c.Push(1.0, 1000, x);
    x.pos = { 0.1f, 0, 0 };
    c.Push(2.5, 2500, x);
    CHECK(c.Sample(2.1, out) && out.pos.x > 0.f);
}

TEST(Interpolation_ShortLostWalkAndRunRespectPreviousSpeed) {
    for (bool run:{false,true}) {
        SnapshotBuffer b(.1);
        b.SetHoldGap(.6);
        Transform x,out;
        b.Push(1.,1000,x);
        x.pos.x=run ? .3f : .1f;
        b.Push(1.1,1100,x);
        const auto start=x.pos.x;
        x.pos.x+=.45f;
        b.Push(1.9,1900,x);
        CHECK(b.SampleAt(1.59,out) && out.pos.x==start);
        CHECK(b.SampleAt(1.75,out));
        CHECK(std::fabs(out.pos.x-(start+(run ? 0.f : .225f)))<.001f);
        CHECK(b.SampleAt(1.9,out) && std::fabs(out.pos.x-x.pos.x)<.001f);
    }
}

TEST(Interpolation_LostDepartureUsesBoundedRunUp) {
    SnapshotBuffer b(.1);
    b.SetHoldGap(.6);
    Transform x,out;
    b.Push(1.,1000,x);
    x.pos.x=.9f;
    b.Push(2.5,2500,x);
    CHECK(b.SampleAt(2.19,out) && out.pos.x==0.f);
    CHECK(b.SampleAt(2.35,out) && std::fabs(out.pos.x-.45f)<.001f);
    CHECK(b.SampleAt(2.5,out) && out.pos.x==.9f);
    b.Clear(); // a new segment cannot borrow any of the previous movement
    x.pos.x=8.f;
    b.Push(2.6,2600,x);
    CHECK(b.SampleAt(2.55,out) && out.pos.x==8.f);
    x.pos.x=12.f;
    b.Push(6.,6000,x);
    CHECK(b.SampleAt(5.69,out) && out.pos.x==8.f);
}

TEST(Interpolation_SmoothUnderJitter) {
    // Sender moves at 6 m/s and sends every 33 ms; each packet takes 20-80 ms.
    // Jitter (60 ms) plus the send interval fits inside the 100 ms playback delay.
    SnapshotBuffer b(0.1);
    std::mt19937 s_Rng(5);
    std::uniform_real_distribution<double> s_Latency(0.02, 0.08);

    struct Pending { double arrive; uint32_t ms; float x; };
    std::vector<Pending> s_InFlight;
    float s_MaxJump = 0.f, s_Prev = 0.f;
    bool s_HavePrev = false;
    const double c_Clock = 5000.0; // sender clock runs 5000 s ahead of ours

    for (int frame = 0; frame < 600; ++frame) {
        const double t = frame / 60.0;

        if (frame % 2 == 0)
            s_InFlight.push_back({ t + s_Latency(s_Rng), static_cast<uint32_t>((t + c_Clock) * 1000.0), static_cast<float>(6.0 * t) });

        std::sort(s_InFlight.begin(), s_InFlight.end(), [](auto& a, auto& b) { return a.arrive < b.arrive; });

        while (!s_InFlight.empty() && s_InFlight.front().arrive <= t) {
            Transform x;
            x.pos.x = s_InFlight.front().x;
            b.Push(t, s_InFlight.front().ms, x);
            s_InFlight.erase(s_InFlight.begin());
        }

        Transform out;
        if (frame > 30 && b.Sample(t, out)) {
            if (s_HavePrev) s_MaxJump = std::max(s_MaxJump, std::fabs(out.pos.x - s_Prev));
            s_Prev = out.pos.x;
            s_HavePrev = true;
        }
    }

    // Ideal per-frame step is 0.1 m; a stall would show up as a 0.2 m catch-up step.
    CHECK_MSG(s_MaxJump < 0.12f, "max per-frame jump %.3f m", s_MaxJump);
}

TEST(Interpolation_ReentryResetsPriorStreamCadenceAndDelay) {
    SnapshotBuffer b(.2);
    b.Push(2.,1000,{});
    b.Push(2.4,1400,{});
    b.Retarget(.07,true);
    CHECK(b.Wanted(0.,1.)>.07 && b.Delay()==.07);
    Transform x;
    CHECK(b.Sample(2.5,x));
    b.Clear();
    CHECK(b.Empty() && b.Delay()==.2 && b.PlaybackTime()==0.);
    CHECK(std::fabs(b.Wanted(0.,1.)-(1./30.+.012))<1e-8);
    b.Push(0.,0,{});
    CHECK(b.Sample(.3,x) && std::fabs(b.PlaybackTime()-.1)<1e-8);
}

TEST(Interpolation_SeveralRecoveredTurnsDoNotCutTheCorner) {
    SnapshotBuffer b(.05);
    Transform x;
    b.Push(0.,0,x);
    CHECK(b.Sample(.1,x));
    x.pos={0,1,0}; b.Push(.35,100,x,true);
    x.pos={1,1,0}; b.Push(.35,200,x,true);
    x.pos={1,0,0}; b.Push(.35,300,x);
    CHECK(b.Sample(.35,x) && x.pos.y==1 && x.pos.x==0);
    CHECK(b.Sample(.42,x) && x.pos.y==1 && x.pos.x==1);
    CHECK(b.Sample(.55,x) && x.pos.y==0 && x.pos.x==1);
    CHECK(b.Wanted(0.,1.)<.14);
}

TEST(Interpolation_SplitDatagramsUseOneSenderTimeAcrossWrap) {
    SnapshotBuffer avatar(.1);
    PoseBuffer body(.1);
    Pose p;
    Transform t;
    avatar.Push(1.,0xffffff9cu,t);
    t.pos.x=1; avatar.Push(1.1,0,t);
    t.pos.x=2; avatar.Push(1.2,100,t);
    p.rootPos.x=1;body.Push(1.18,0,p);
    p.rootPos.x=2;body.Push(1.28,100,p);
    REQUIRE(avatar.Sample(1.25,t));
    REQUIRE(body.SampleAt(avatar.PlaybackTime(),p));
    CHECK(std::fabs(t.pos.x-1.5f)<1e-4f && std::fabs(t.pos.x-p.rootPos.x)<1e-4f);
}

TEST(Interpolation_SafeCapacityBadTimeAndRepeatedFrames) {
    SnapshotBuffer b(.1,0);
    Transform x;
    b.Push(NAN,99,x);
    CHECK(b.Empty());
    b.Push(1.,100,x);
    b.SetHoldGap(.001);
    x.pos.x=80;
    b.Push(2.,200,x);
    CHECK(b.Sample(2.,x) && x.pos.x==80);
    const double first=b.PlaybackTime();
    CHECK(b.Sample(1.5,x) && b.PlaybackTime()==first);
    CHECK(!b.SampleAt(NAN,x) && !b.Sample(INFINITY,x));
    CHECK(NpcCorrectionPolicy{}.Decide(NAN,42)==NpcCorrectionPolicy::Action::None);
}

TEST(Interpolation_FastestArrivalExpiresEvenWithEqualOffsets) {
    SnapshotBuffer b(.1,3);
    Transform x;
    b.Push(0.,0,x);
    b.Push(.25,250,x);
    b.Push(.75,500,x);
    CHECK(b.Sample(1.,x) && std::fabs(b.PlaybackTime()-.9)<1e-7);
    b.Push(1.,750,x);
    CHECK(b.Sample(1.25,x) && std::fabs(b.PlaybackTime()-1.15)<1e-7);
    b.Push(1.25,1000,x);
    CHECK(b.Sample(1.5,x) && std::fabs(b.PlaybackTime()-1.375)<1e-7);
}

TEST(Interpolation_CorrectionPolicy) {
    NpcCorrectionPolicy p;
    using A = NpcCorrectionPolicy::Action;

    CHECK(p.Decide(0.2f, 50.f) == A::None);  // tiny drift
    CHECK(p.Decide(2.f, 50.f) == A::Blend);  // drift, far from the player
    CHECK(p.Decide(20.f, 50.f) == A::Snap);  // way off
    CHECK(p.Decide(20.f, 3.f) == A::None);   // near the local player: leave it alone

    Transform a, b;
    b.pos = { 10, 0, 0 };
    const auto s_Half = p.Blend(a, b, 0.125f); // 4/s * 0.125 s = halfway
    CHECK(std::fabs(s_Half.pos.x - 5.f) < 1e-4f);
}

TEST(Connection_SameEndpointRetiredAcksAndDataCannotEnterANewJoin) {
    Endpoint endpoint{1, 1500};
    Connection current(endpoint, 0, 0, 91);
    Connection previous(endpoint, 0, 0, 90);
    Connection peer(endpoint, 0, 0, 91);
    Connection oldPeer(endpoint, 0, 0, 90);
    std::vector<std::vector<uint8_t>> packets;
    const auto packet = [&](Connection& link, double now) {
        packets.clear();
        link.Flush(now, packets);
        return packets.at(0);
    };
    // Both links start their reliable and datagram sequences at zero.
    REQUIRE(previous.SendReliable(MsgType::Chat, {}));
    const auto oldFirst = packet(previous, 0.);
    REQUIRE(oldPeer.Receive(oldFirst.data(), oldFirst.size(), .01));
    REQUIRE(oldPeer.SendReliable(MsgType::Disconnect, Encode(MsgReject{"old"})));
    const auto oldAck = packet(oldPeer, .02);
    REQUIRE(current.SendReliable(MsgType::Chat, std::vector<uint8_t>(kMaxMessageSize, 17)));
    const auto fresh = packet(current, .04);
    REQUIRE(fresh.size() <= kMaxPacketSize);
    CHECK(!current.Receive(oldAck.data(), oldAck.size(), .05));
    CHECK(!current.HasReceived() && current.Stats().reliablePending == 1);
    Message msg;
    CHECK(!current.PopMessage(msg));
    REQUIRE(peer.Receive(fresh.data(), fresh.size(), .06));
    REQUIRE(peer.PopMessage(msg));
    CHECK(msg.payload == std::vector<uint8_t>(kMaxMessageSize, 17));
    const auto ack = packet(peer, .07);
    REQUIRE(current.Receive(ack.data(), ack.size(), .08));
    CHECK(current.HasReceived() && current.Stats().reliablePending == 0);
}

TEST(Profession_RejectsAmbiguousOrUnwornConditionSnapshots) {
    MsgWornOutfit worn{9,7,"kit",{{"look",1,2}},2,{15,32}};
    MsgWornOutfit result;
    REQUIRE(Decode(Encode(worn),result));
    CHECK(result.conditions==worn.conditions && result.sample==2 && result.revision==7);
    for (const std::vector<uint64_t>& bad:std::vector<std::vector<uint64_t>>{{4,4},{7,4},{0},std::vector<uint64_t>(97,1)}) {
        worn.conditions=bad;
        CHECK(!Decode(Encode(worn),result));
    }
    worn.conditions={4};
    worn.professionKit.clear();
    CHECK(!Decode(Encode(worn),result));
    worn.conditions.clear();
    CHECK(Decode(Encode(worn),result) && result.conditions.empty());
}
