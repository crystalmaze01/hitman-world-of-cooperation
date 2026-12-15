// Optional integration test. Pass the player's own Runtime/chunk0.rpkg.
// This fixture contains no game assets or captured game state.
#include "coop/NativeMotion.h"
#include <cstdio>
using namespace coop;
using namespace coop::motion;

#define REQUIRE(test) do { if (!(test)) { std::printf("FAIL line %d: %s\n",__LINE__,#test); return 1; } } while(false)

int wmain(int argc,wchar_t**argv) {
    Library lib;
    REQUIRE(argc==2 && lib.Load(std::filesystem::path(argv[1])));
    REQUIRE(lib.wake.frames.size()==135 && lib.rise.frames.size()==245);
    REQUIRE(lib.kneel.frames.size()==36 && lib.work.frames.size()==138);
    for(const auto* mesh:{&lib.body,&lib.extended}) {
        REQUIRE(mesh->parents.size()==(mesh==&lib.body?231u:233u));
        REQUIRE(mesh->bindError<.002f);
        std::printf("bind joints=%zu maximum_error_mm=%.4f\n",mesh->parents.size(),mesh->bindError*1000);
        Rig r;
        auto src=mesh->rest;
        auto wrong=mesh->parents;
        wrong[mesh->legs[0].end]=0;
        REQUIRE(!mesh->Fit(r,src,wrong,mesh->offsets));
        wrong.pop_back();
        REQUIRE(!mesh->Fit(r,src,wrong,mesh->offsets));
        auto offsets=mesh->offsets;
        offsets[mesh->arms[0].mid].x+=.2f;
        REQUIRE(!mesh->Fit(r,src,mesh->parents,offsets));
        REQUIRE(!mesh->Fit(r,src,{},offsets));
        REQUIRE(mesh->Fit(r,src,{},mesh->offsets));
        REQUIRE(r.parent==mesh->parents);
        REQUIRE(mesh->Fit(r,src,mesh->parents,mesh->offsets));
        for (bool inverse:{false,true}) {
            auto live=src;
            if (inverse) Conjugate(live);
            RecoveryBasis basis;
            basis.Sample(r,live);
            REQUIRE(basis.best<1.f && basis.inverse==inverse);
            basis.Convert(live);
            lib.Solve(r,src,{},live,0,1,.6f);
            basis.Convert(live);
            if (inverse) Conjugate(live);
            r.Place(live);
            for (auto leg:r.legs) REQUIRE(r.pos[leg.end].z<r.pos[r.head].z-.3f);
        }
        // The bind mesh puts the toe joint at z=0. The game idle sample
        // used for the last release frame includes sole clearance.
        r.Place(src);
        src.rootPos.z-=r.Floor();
        Pose sample;
        for(const auto& take:{lib.kneel.Sample(1),lib.work.Sample(.3f),lib.rise.Sample(0)})
            REQUIRE(Retarget(r,take,src,sample,0,{}));
        for(bool helper:{true,false}) {
            float jump=0,low=5,high=0,minz=5;
            for(float angle:{-1.2f,0.f,1.2f}) {
                r.stance={angle,{.08f,-.05f,0}};
                auto prev=src;
                for(int i=1;i<=180;++i) {
                    auto s=src;
                    float a=std::clamp(std::min(i/60.f,(180-i)/60.f),0.f,1.f);
                    lib.Solve(r,src,{},s,helper?0:a,helper?a:0,i/180.f);
                    r.Place(s);
                    std::array<coop::Transform,2> hands;
                    REQUIRE(mesh->Wrists(s,hands));
                    for (int j=0;j<2;++j) REQUIRE(Distance(hands[j].pos,r.pos[r.arms[j].end])<.001f);
                    coop::recovery::PropAnchor anchor;
                    auto prop=hands[0];
                    REQUIRE(anchor.Resolve(hands,prop));
                    prop.pos.z+=.85f;
                    hands[1]=hands[0];
                    REQUIRE(anchor.Resolve(hands,prop) && Distance(prop.pos,hands[0].pos)<.001f);
                    prop.pos.z+=2;
                    REQUIRE(!anchor.Resolve(hands,prop));
                    for(auto p:r.pos) REQUIRE(Length(p)<6.f);
                    for(auto q:s.rotations) REQUIRE(std::abs(Dot(q,q)-1.f)<.01f);
                    for(auto pair:{r.arms,r.legs}) for(auto limb:pair)
                        for(auto j:{limb.mid,limb.end})
                            REQUIRE(std::abs(Distance(r.pos[j],r.pos[r.parent[j]])-Length(r.offsets[j]))<.001f);
                    minz=std::min(minz,r.Floor());
                    const float z=r.pos[r.head].z;
                    if(a==1) {
                        REQUIRE(helper?(z>.55f && z<1.25f):(z>.04f && z<.30f));
                        for (auto leg:r.legs) {
                            REQUIRE(Distance(r.pos[leg.end],r.pos[r.head])>.52f);
                            REQUIRE(helper?r.pos[leg.end].z<z-.18f:r.pos[leg.end].z<.52f);
                        }
                        low=std::min(low,z);
                        high=std::max(high,z);
                    }
                    jump=std::max(jump,Distance(prev.pelvisPos,s.pelvisPos));
                    prev=s;
                }
                REQUIRE(Distance(prev.pelvisPos,src.pelvisPos)<.0001f);
            }
            std::printf("joints=%zu role=%s hold_head_m=%.3f..%.3f peak_pelvis_step_m=%.4f min_floor_m=%.4f\n",
                        mesh->parents.size(),helper?"helper":"patient",low,high,jump,minz);
            REQUIRE(jump<.08f && minz>-.001f);
        }
    }
    std::puts("PASS recovery clips 135/245/36/138, two stock meshes, two roles, three angles, 2160 frames");
    return 0;
}