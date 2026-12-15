// Build the coop_posecheck target with COOP_BUILD_TESTS enabled.
// For baseline comparisons use this harness with the matching core library.
#include "PoseTraffic.h"
#include <string_view>
#include <chrono>
#include <cmath>
#include <cstdio>
using namespace coop;

int main(int argc,char** argv) {
    // Same actor load, independent seeds. No forced blackouts in the
    // steady cohort. This also measures the cost on a healthy link.
    const bool crowd=argc==2 && std::string_view(argv[1])=="--crowd";
    const bool mixed=argc==2 && std::string_view(argv[1])=="--mixed";
    const bool moving=argc==2 && std::string_view(argv[1])=="--moving";
    const bool articulated=argc==2 && std::string_view(argv[1])=="--articulated";
    const bool trace=argc==2 && std::string_view(argv[1])=="--trace";
    const bool detail=argc==2 && std::string_view(argv[1])=="--entrance";
    const bool startup=detail || (argc==2 && std::string_view(argv[1])=="--startup");
    const bool audit=startup || trace || (argc==2 && std::string_view(argv[1])=="--audit");
    const bool steady=argc==2 && std::string_view(argv[1])=="--steady";
    const bool repeat=argc==2 && std::string_view(argv[1])=="--repeat";
    const bool holdout=argc==2 && std::string_view(argv[1])=="--holdout";
    const bool replicate=argc==2 && std::string_view(argv[1])=="--replicate";
    const bool shifted=crowd || mixed || moving || articulated || repeat || replicate || (argc==2 && std::string_view(argv[1])=="--shifted");
    if (argc>2 || (argc==2 && !audit && !steady && !holdout && !shifted && std::string_view(argv[1])!="--sweep")) return 2;
    const bool sweep=argc==2;
    const int first=crowd ? 111500 : mixed ? 113600 : moving ? 105400 : articulated ? 100300 : audit ? 0 : steady ? 97100 : repeat ? 98200 : replicate ? 96000 : shifted ? 92300 : holdout ? 91000 : 90555;
    constexpr int actors=300, rigs=32, bones=231, cycles=10;
    const SceneDesc scene{"pose-fixture",{},"pose-fixture"};
    for (int loss:{0,5,15}) {
        SessionConfig cfg;
        for (int seed=first;seed<first+(sweep?20:3);++seed) {
            struct Diagnostic { int sample,loss; uint64_t focus; bool stagger; };
            static constexpr Diagnostic cases[]={{90569,15,4123,false},{98203,15,4103,true},{92316,5,4125,true},
                {100308,15,4116,true},{100308,15,4110,true},{100308,15,4115,true},{100318,15,4103,true}};
            static constexpr int entrance[]={91015,113601,100300};
            if (startup) {
                if (loss!=15 || seed>=int(std::size(entrance))) continue;
            } else if (audit && (seed>=(trace?int(std::size(cases)):2) || loss!=cases[seed].loss)) continue;
            const int sample=startup ? entrance[seed] : audit ? cases[seed].sample : seed;
            const bool stagger=startup ? sample!=91015 : audit ? cases[seed].stagger : shifted;
            const bool split=mixed || (startup && sample==113601);
            fixture::Traffic traffic;
            Duo d(sample,cfg,cfg);
            if (trace) traffic.focus=cases[seed].focus;
            if (detail) traffic.focus=seed==0 ? 4102 : seed==1 ? 4115 : 4120;
            const bool dense=crowd || articulated || (trace && sample>=100300) || (startup && sample==100300);
            if (audit || sweep) traffic.Watch(d);
            d.net->config=(holdout || stagger || startup) ? SimNetwork::LinkConfig{.012,.144,loss*.01,.05,false} : SimNetwork::LinkConfig{.018,.074,loss*.01,.01,false};
            d.HostLoads(scene,actors); d.ClientLoads(scene,actors,0.f);
            for (int i=0;i<rigs;++i) {
                const uint64_t id=0x1000+i;
                d.hostWorld.npcPoses[id].rotations.resize(bones);
                d.hostWorld.npcs.at(id).xf.pos=d.clientWorld.npcs.at(id).xf.pos=
                    {float(i%8)*1.5f,4.f+float(i/8)*2.f,0.f};
            }
            // StepUntilSynced also runs the default circular paths which
            // spread rigs across the map. Keep this explicit layout throughout.
            d.Start();
            if (audit || sweep) {
                while (d.t<3.) { d.Step(d.dt,false); traffic.Tick(d); }
                traffic.active=true;
            } else d.Step(3.,false);
            if (!d.host.Synced() || !d.client.Synced()) return 1;
            int matches=0, absent=0, roots=0, missingFrames=0, longest=0;
            std::array<int,rigs> streak{};
            double maxDistance=0.;
            SessionProbe::Availability availability;
            const auto initial=d.net->submittedBytes;
            const double start=d.t;
            const auto timer=std::chrono::steady_clock::now();
            for (int n=0;n<cycles;++n) {
                // Outside steady mode, bone A changes once per cycle inside a
                // network outage. Later bone B changes while A stays put.
                // Vary both the start and duration on independent seeds
                // to avoid aligning packet cuts with the same send slots.
                const int cutStart=stagger ? (sample*7+3*n)%8 : 0;
                const int outage=(holdout || stagger || startup) ? 9+(n+sample)%8 : 12;
                for (int frame=0;frame<60;++frame) {
                    d.net->config.cut=!steady && frame>=cutStart && frame<cutStart+outage;
                    for (int i=0;i<rigs;++i) {
                        const uint64_t id=0x1000+i;
                        auto& q=d.hostWorld.npcPoses.at(id).rotations;
                        const float t=float(d.t)+i;
                        if (frame>=cutStart) q[1]=n%2 ? Quat{} : Quat{0,.6f,0,.8f};
                        if (frame>=cutStart+outage) q[2]=n%2 ? Quat{} : Quat{.6f,0,0,.8f};
                        for (int j=3;j<35;++j) {
                            const float angle=.45f*std::sin(t*3.f+j*.3f);
                            q[j]={0,0,std::sin(angle),std::cos(angle)};
                        }
                        // Additional holdout. Vary all four components of
                        // 152 more bones, with independent phase per rig.
                        if (dense || (split && i%2==0)) {
                            for (int j=35;j<187;++j) {
                                const float f=t*(1.8f+.031f*(j%23))+.731f*j;
                                q[j]=Normalize(Quat{.3f*std::sin(f),.2f*std::cos(1.7f*f),
                                    .4f*std::sin(.83f*f),.8f});
                            }
                        }
                        auto& root=d.hostWorld.npcs.at(id).xf.pos;
                        root.x=float(i%8)*1.5f+std::sin(t);
                        if (moving || split) {
                            // Smooth independent turns in two dimensions.
                            // The actor paths and bone phases do not lock together.
                            root.x=float(i%8)*1.5f+.72f*std::sin(t*.94f);
                            root.y=4.f+float(i/8)*2.f+.56f*std::cos(t*1.14f+i*.307f);
                            if (!split || i%2) for (int j=35;j<62;++j) {
                                const float f=t*(1.34f+.043f*(j%13))+.711f*j;
                                q[j]=Normalize(Quat{.3f*std::sin(f),.2f*std::cos(1.7f*f),
                                    .4f*std::sin(.83f*f),.8f});
                            }
                        }
                    }
                    d.Step(d.dt,false);
                    if (audit || sweep) traffic.Tick(d);
                    availability.Observe(d.client);
                    const auto& shown=d.clientWorld.shownNpcPoses;
                    for (int i=0;i<rigs;++i) {
                        const auto it=shown.find(0x1000+i);
                        if (it==shown.end() || it->second.rotations.size()!=bones) {
                            ++missingFrames;
                            longest=std::max(longest,++streak[i]);
                        } else streak[i]=0;
                    }
                }
                if (!d.client.Synced() || !d.host.Synced()) return 2;
                for (int i=0;i<rigs;++i) {
                    const uint64_t id=0x1000+i;
                    const auto& expected=d.hostWorld.npcPoses.at(id).rotations;
                    const auto& shown=d.clientWorld.shownNpcPoses;
                    if (!shown.count(id) || shown.at(id).rotations.size()!=bones) {
                        ++absent;
                        SessionProbe::Miss(d,id,sample,n,loss,true);
                    }
                    else {
                        const auto& q=shown.at(id).rotations;
                        const bool match=std::fabs(Dot(q[1],expected[1]))>.999f && std::fabs(Dot(q[2],expected[2]))>.999f;
                        matches+=match;
                        if (!match) SessionProbe::Miss(d,id,sample,n,loss,false);
                    }
                    const auto delta=Distance(d.hostWorld.npcs.at(id).xf.pos,d.clientWorld.npcs.at(id).xf.pos);
                    roots+=delta<.5f;
                    if (delta>=.5f) SessionProbe::Drift(d,id,sample,n,loss,delta);
                    maxDistance=std::max(maxDistance,double(delta));
                }
            }
            if (audit && (!traffic.good || (!trace && !detail && !traffic.Report(sample,loss,missingFrames)))) return 3;
            if (sweep && !trace && !detail && (!traffic.good || !traffic.Complete())) return 4;
            const double elapsed=std::chrono::duration<double>(std::chrono::steady_clock::now()-timer).count();
            std::printf("seed=%d loss=%d%% actors=%d rigs=%d bones=%d checkpoints=%d matching=%d absent=%d rootsWithin0.5m=%d frames=%d missingFrames=%d longest=%d maxRootM=%.3f KiB/s=%.2f msPerPairTick=%.3f%s outages=%u offlineFrames=%u maxReleased=%u ownerChanges=%u saturatedFrames=%u%s\n",
                sample,loss,actors,rigs,bones,rigs*cycles,matches,absent,roots,rigs*cycles*60,missingFrames,longest,maxDistance,(d.net->submittedBytes-initial)/1024./(d.t-start),elapsed*1000./(cycles*60.),sweep && !trace && !detail ? traffic.Onset().c_str() : "",
                availability.outages,availability.unavailableFrames,availability.peakLoss,availability.ownerChanges,availability.blocked,split?" planar=1 denseRigs=16 moving=59":dense?" multiAxis=152 moving=184":moving?" multiAxis=27 moving=59 planar=1":"");
        }
    }
}
