// Route end and actor re-entry under packet loss. This measures positions
// exposed by two real Session instances with synthetic actors at 60 Hz.
#include "SessionPair.h"
#include <algorithm>
#include <array>
#include <cstdio>

int main() {
    using namespace coop;
    const SceneDesc scene{"route-fixture",{},"route-fixture"};
    constexpr uint64_t id=0x1000;
    int result=0;
    for (int loss:{0,5,15}) {
        unsigned stops=0,stale=0,missing=0;
        float maxError=0,afterReload=0;
        double maxSettle=0;
        for (unsigned seed=2500;seed<2508;++seed) {
            Duo d(seed);
            d.net->config={.018,.074,loss*.01,.01,false};
            for (int run=0;run<2;++run) {
                d.HostLoads(scene,12);
                d.ClientLoads(scene,12,0.f);
                const Vec3 origin=FakeWorld::Center(id)+Vec3{float(run*45),0,0};
                for (auto* world:{&d.hostWorld,&d.clientWorld}) {
                    auto& actor=world->npcs.at(id);
                    actor.storyPrincipal=true;
                    actor.screenplayPerformer=true;
                    actor.localInstance=run+1;
                    actor.xf.pos=origin;
                    world->player.pos=origin+Vec3{0,3,0};
                }
                if (!run) d.Start();
                d.net->config.cut=false;
                double start=d.t;
                while (!(d.host.Synced() && d.client.Synced()) && d.t-start<8.) d.Step(d.dt,false);
                if (!d.host.Synced() || !d.client.Synced()) return 2;
                for (int n=0;n<80;++n) {
                    d.Step(d.dt,false);
                    const auto error=Distance(d.clientWorld.npcs.at(id).xf.pos,origin);
                    if (run) {
                        afterReload=std::max(afterReload,error);
                        if (error>.05f) ++stale;
                    }
                }
                const std::array<Vec3,3> path{{{1.4f,0,0},{1.4f,1.4f,0},{0,1.4f,0}}};
                Vec3 prior=origin;
                for (const Vec3 delta:path) {
                    const Vec3 end=origin+delta;
                    for (int n=1;n<=42;++n) {
                        d.net->config.cut=n>=31; // lose the final 200 ms
                        d.hostWorld.npcs.at(id).xf.pos=Lerp(prior,end,n/42.f);
                        d.Step(d.dt,false);
                    }
                    d.net->config.cut=false;
                    int lastOutside=0;
                    for (int n=1;n<=60;++n) {
                        d.Step(d.dt,false);
                        const float error=Distance(d.clientWorld.npcs.at(id).xf.pos,end);
                        if (error>.05f) lastOutside=n;
                        if (n==60) {
                            maxError=std::max(error,maxError);
                            if (error>.05f) ++missing;
                        }
                    }
                    maxSettle=std::max(maxSettle,(lastOutside+1)*d.dt);
                    prior=end;
                    ++stops;
                }
                // Place old motion in transit while both peers restart the
                // same descriptor with identical actor IDs at a new origin.
                d.hostWorld.npcs.at(id).xf.pos=prior+Vec3{.1f,0,0};
                d.Step(.07,false);
            }
        }
        std::printf("loss=%d%% stops=%u missed_after_1s=%u max_end_error_m=%.3f max_settle_s=%.3f stale_reload_frames=%u max_reload_error_m=%.3f\n",
                    loss,stops,missing,maxError,maxSettle,stale,afterReload);
        if (stops!=48 || missing || stale) result=3;
    }
    return result;
}