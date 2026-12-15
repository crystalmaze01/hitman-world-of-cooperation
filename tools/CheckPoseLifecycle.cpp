// Standalone Windows fixture. Exercise the real frame copy and cleanup logic
// with local arrays only. No installation, game process or SDK is needed.
#include "../plugin/Src/PoseHook.cpp"
#include "coop/NpcPlacement.h"
#include <cstdio>
#include <thread>
#include <latch>
#include <limits>
using namespace PoseHook;
#define CHECK(expr) do { if (!(expr)) { std::printf("FAIL %d %s\n",__LINE__,#expr); return 1; } } while(false)

static std::latch entered(1),resume(1),enterPin(1),resumePin(1);
static int waitPin=0,waitSlot=0,waitEarlier=0;
static std::latch enterEarlier(1),resumeEarlier(1);
static std::latch enterSlot(1),resumeSlot(1);
static void Native(void*,void* pause,uint8_t*,const void*,uint64_t,uint64_t,uint64_t) {
    if (pause==&waitPin) { enterPin.count_down(); resumePin.wait(); }
    else if (pause==&waitEarlier) { enterEarlier.count_down(); resumeEarlier.wait(); }
    else if (pause==&waitSlot) { enterSlot.count_down(); resumeSlot.wait(); }
    else if (pause) { entered.count_down(); resume.wait(); }
}

static std::vector<Bone> Frame(size_t n,float z) {
    std::vector<Bone> bones(n);
    for (auto& b:bones) b.rot[3]=1.f;
    bones.at(1).pos[2]=z;
    return bones;
}
static float Sample(void* who,size_t n,void* pause=nullptr) {
    auto frame=Frame(n,1.f);
    struct Output { uint64_t unused; Bone* bones; uint32_t count; } out{0,frame.data(),uint32_t(n)};
    Update(who,pause,reinterpret_cast<uint8_t*>(&out),nullptr,0,0,0);
    return frame[1].pos[2];
}
static float NativeRoot(void* who,float x,void* pause=nullptr) {
    auto frame=Frame(231,1.f);
    struct Output { uint64_t unused; Bone* bones; uint32_t count; } out{0,frame.data(),uint32_t(frame.size())};
    const float matrix[16]={1,0,0,0,0,1,0,0,0,0,1,0,x,0,0,1};
    Update(who,pause,reinterpret_cast<uint8_t*>(&out),matrix,0,0,0);
    return x+frame[0].pos[0];
}
int main() {
    int a=1,b=2,c=3,rigA=4,rigB=5,owner=6,guest=7;
    int npcs[65]={};
    g_Original=Native;
    std::vector<Bone> pose;
    for (int i=0;i<64;++i) CHECK(SetPoseFor(&npcs[i],Frame(231,.6f)));
    CHECK(!SetPoseFor(&npcs[64],Frame(231,.6f)));
    CHECK(SetSource(&a,0,&rigA,&owner));
    CHECK(!SetSourceOverride(&a,Frame(231,.25f)));
    CHECK(Sample(&a,231)==1.f && SourceBoneCount()==231);
    CHECK(SetSourceOverride(&a,Frame(231,.25f)));
    CHECK(Sample(&a,231)==.25f && TakeSourcePose(pose) && pose[1].pos[2]==1.f);
    CHECK(!SetSource(&a,0,&rigA,&owner) && Sample(&a,231)==.25f);
    CHECK(SetSource(&b,0,&rigA,&owner));
    CHECK(!TakeSourcePose(pose) && !SourceBoneCount() && Sample(&a,231)==1.f);
    CHECK(Sample(&b,231)==1.f && !SetSourceOverride(&a,Frame(231,.3f)));
    CHECK(SetSourceOverride(&b,Frame(231,.3f)) && Sample(&b,231)==.3f);
    CHECK(SetSource(&b,0,&rigB,&owner) && !TakeSourcePose(pose));
    CHECK(Sample(&b,231)==1.f && SetSourceOverride(&b,Frame(231,.31f)));
    CHECK(SetSource(&b,0,&rigB,&guest) && Sample(&b,231)==1.f);
    CHECK(SetSourceOverride(&b,Frame(231,.4f)));
    CHECK(Sample(&b,233)==1.f && Sample(&b,231)==1.f);
    CHECK(SetSourceOverride(&b,Frame(231,.4f)));
    ClearSourceOverride();
    CHECK(Sample(&b,231)==1.f);
    CHECK(SetSourceOverride(&b,Frame(231,.41f)));
    float delayed=0;
    std::thread worker([&] { delayed=Sample(&b,231,&owner); });
    entered.wait();
    SetSource(&a,0,&rigA,&owner);
    SetSource(&b,0,&rigB,&guest);
    resume.count_down(); worker.join();
    CHECK(!TakeSourcePose(pose) && !SourceBoneCount() && delayed==1.f);
    CHECK(Sample(&b,231)==1.f);
    CHECK(SetSource(&c,1) && Sample(&c,231)==1.f);
    RetireAnimator(&c);
    CHECK(!TakeSourcePose(pose,1));
    CHECK(SetTarget(&c,&rigA,&guest));
    SetTargetPose(Frame(231,.5f),false);
    CHECK(Sample(&c,231)==.5f && Sample(&c,233)==1.f);
    std::vector<int32_t> map(233,-1); map[1]=1;
    SetTargetMap(map);
    CHECK(Sample(&c,233)==.5f);
    CHECK(SetTarget(&c,&rigB,&guest) && !TargetBoneCount());
    CHECK(!TargetNativePose(pose) && Sample(&c,233)==1.f);
    CHECK(SetSourceOverride(&b,Frame(231,.41f)));
    RetireAnimator(&b);
    CHECK(!SourceBoneCount() && !TakeSourcePose(pose) && Sample(&b,231)==1.f);
    CHECK(Sample(&npcs[63],231)==.6f);
    Uninstall();
    CHECK(!TakeSourcePose(pose) && !TargetBoneCount());
    // A worker processing only a world pin must ignore a publication
    // replaced while the native animation was still evaluating.
    int route=0;
    Pin pin{&route,{0,0,0,1},{0,0,0}};
    std::vector<Pin> first{pin};
    SetPins(first);
    CHECK(std::abs(NativeRoot(&route,2.f))<.001f);
    CHECK(NativeRoot(&route,40.9f)==40.9f);
    coop::NpcPlacement track;
    const auto publish=[&] {
        std::vector<Pin> packet{pin};
        SetPins(packet);
    };
    for (float distance:{6.f,18.f,40.9f,51.8f,65.9f}) {
        track={};
        const coop::Vec3 actual{distance,0,0};
        CHECK(!track.Observe(123,1.,actual,{}));
        CHECK(!track.Observe(123,1.03,actual,{}));
        CHECK(!track.Confirmed(1.03));
        CHECK(track.Observe(123,1.06,actual,{}));
        CHECK(track.Confirmed(1.06) && track.SuppressMotion(1.06));
        pin.binding=track.instance;
        pin.observed[0]=track.native.x;
        pin.corroborated=track.Confirmed(1.06);
        publish();
        CHECK(std::abs(NativeRoot(&route,distance))<.001f);
        CHECK(Presented(&route,123,0,0,0));
        CHECK(!Presented(&route,124,0,0,0) && !Presented(&route,123,10,0,0));
        publish();
        CHECK(Presented(&route,123,0,0,0));
        publish();
        CHECK(!Presented(&route,123,0,0,0));
        CHECK(std::abs(NativeRoot(&route,distance))<.001f);
        CHECK(NativeRoot(&route,distance+8.f)==distance+8.f);
        CHECK(!Presented(&route,123,0,0,0));
        CHECK(!track.Confirmed(1.3) && !track.SuppressMotion(1.9));
        CHECK(!track.Observe(123,1.09,{},{}) && !track.Confirmed(1.09) && track.SuppressMotion(1.09));
        CHECK(!track.Observe(124,1.12,actual,{}) && !track.Confirmed(1.12) && !track.SuppressMotion(1.12));
    }
    const auto stats=TakePinStats();
    CHECK(stats.distant==10 && stats.unusable>=6);
    // A worker still evaluating a retired actor must not receive the
    // replacement's coordinates, even if its animator address is reused.
    float oldRoot=0;
    std::thread pending([&]{oldRoot=NativeRoot(&route,2.f,&waitPin);});
    enterPin.wait();
    ClearPins();
    ++pin.binding;
    publish();
    resumePin.count_down();
    pending.join();
    CHECK(oldRoot==2.f);
    pin.rot[3]=0.f;
    publish();
    CHECK(NativeRoot(&route,2.f)==2.f);
    pin.rot[3]=1.f;
    pin.pos[0]=std::numeric_limits<float>::quiet_NaN();
    publish();
    CHECK(NativeRoot(&route,2.f)==2.f);
    pin.pos[0]=0.f;
    std::vector<Pin> duplicate{pin,pin};
    SetPins(duplicate);
    CHECK(NativeRoot(&route,2.f)==2.f);
    publish();
    CHECK(std::abs(NativeRoot(&route,2.f))<.001f);
    CHECK(SetPoseFor(&route,Frame(231,.35f)));
    CHECK(Sample(&route,233)==1.f && Sample(&route,231)==.35f);
    SetWatched({&route});
    std::thread slow([&]{ delayed=Sample(&route,231,&waitSlot); });
    enterSlot.wait();
    ClearPoseFor(&route);
    SetWatched({});
    CHECK(SetPoseFor(&route,Frame(231,.75f)));
    SetWatched({&route});
    resumeSlot.count_down();
    slow.join();
    CHECK(delayed==1.f && !WatchedPose(&route,pose));
    CHECK(Sample(&route,231)==.75f && WatchedPose(&route,pose));
    const auto captured=g_WatchedAt[0];
    CHECK(WatchedPose(&route,pose) && g_WatchedAt[0]==captured);
    g_WatchedAt[0]-=c_WatchLife+std::chrono::milliseconds(1);
    CHECK(!WatchedPose(&route,pose));
    SetWatched({&route});
    CHECK(!WatchedPose(&route,pose));
    std::thread earlier([&]{ delayed=Sample(&route,233,&waitEarlier); });
    enterEarlier.wait();
    const float applied=Sample(&route,231);
    const auto newer=g_WatchedAt[0];
    resumeEarlier.count_down();
    earlier.join();
    CHECK(applied==.75f && delayed==1.f);
    CHECK(WatchedPose(&route,pose) && pose.size()==231 && newer==g_WatchedAt[0]);
    SetWatched({});
    CHECK(!WatchedPose(&route,pose));
    std::puts("PASS stale captures expire, watch reads cannot renew them, newer native evaluation wins");
    ClearExtraPoses();
    CHECK(NativeRoot(&route,2.f)==2.f && Sample(&route,231)==1.f);
    publish();
    Uninstall();
    CHECK(NativeRoot(&route,2.f)==2.f);
    publish();
    CHECK(NativeRoot(&route,65.9f)==65.9f); // no calibration across unload
    ClearPins();
    std::puts("PASS hand attachment placement receipts, recycled watch and pose slots during evaluation, invalid transforms and post-repair hold");
    std::puts("PASS corroborated world roots at 6, 18, 40.9, 51.8, 65.9 m, reject wrong actor, stale frame, duplicate, layout change, clear during evaluation, uninstall");
    std::puts("PASS production pose lifecycle, 64 active NPCs, source and target replacement, same-size rig, count change, owner, cancel, delayed worker, victim and unload");
    return 0;
}