// Standalone CPU/traffic comparison for a local session, no Glacier or GPU.
#include "FakeWorld.h"
#include "coop/Session.h"
#include "coop/TestPartner.h"
#include <chrono>
#include <cstdio>

int main() {
    using namespace coop;
    for (int count:{169,300}) {
        FakeWorld game("host");
        SessionConfig cfg;
        Session host(game,cfg);
        TestPartner bot(cfg);
        double t=1.;
        bot.Connect(host,t);
        game.LoadScene(SceneDesc{"assembly:/scene/test.entity",{},"echo"},count,0.f);
        game.skeleton={-1,0,1};
        game.pose.rotations.resize(3);
        for (auto& [id,n]:game.npcs) {
            n.xf.pos={0,3,0};
            game.npcPoses[id].rotations.resize(231);
        }
        int captures=0;
        host.OnLocalSceneLoaded();
        const auto ticks=[&](int n) {
            for (int i=0;i<n;++i) {
                t+=1./60.;
                host.Tick(t,1.f/60);
                bot.Tick(game,t,1.f/60);
                if (!game.watchedNpcs.empty()) ++captures;
            }
        };
        ticks(750);
        if (!host.Synced() || !bot.Synced()) return 1;
        const auto initial=host.Status().stats.bytesSent;
        const int before=game.remotePoses;
        captures=0;
        const auto start=std::chrono::steady_clock::now();
        ticks(1800);
        const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if (!host.Synced() || !bot.Synced() || !game.remoteShown || game.remotePoses<=before) return 2;
        std::printf("actors=%d ms_per_pair_tick=%.5f host_bytes=%llu frames_with_watch=%d partner_poses=%d\n",
            count,ms/1800.,static_cast<unsigned long long>(host.Status().stats.bytesSent-initial),captures,
            int(game.remotePoses-before));
        bot.RetireScene();
        host.OnLocalSceneUnloaded();
        game.UnloadScene();
    }
}
