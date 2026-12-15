// Execute every placed phase through two real Session instances. The native
// start bit and roster are supplied by a fixture. No game content runs here.
#include "SessionProbe.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>
#include <string_view>

using namespace coop;
namespace {
struct Placement {
    uint64_t root,mode,done,owner,branch,screen,actor,relay,poll,pending,target,stateChild,innerPoll;
    int index;
    bool terminal;
};
constexpr Placement entries[]={
#include "../../plugin/Src/ActPhaseBindings.inc"
};

struct Timing {
    double host=-1,owner=-1,motion=-1,action=-1,phase=-1,all=-1;
    uint64_t bytes=0,drops=0,copies=0;
    SessionProbe::Boundary guest;
};
const char* Check(const Placement& entry, const Placement& finish,int loss,Timing& time,uint32_t offset) {
    // Use the generated actor, owner, branch and phase keys as the fixture's
    // scene-local identities. The engine resolves instance paths at runtime.
    const auto actor=entry.actor;
    const auto second=actor^0x101;
    Duo d(static_cast<uint32_t>(entry.relay)+loss+offset);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/cooperative_test.entity",{},"screenplay"};
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    d.HostLoads(scene,0);d.ClientLoads(scene,0,0.f);
    for (auto* side:{&host,&guest}) {
        side->deviceView=1;
        side->player.pos={0,0,0};
        for (auto id:{actor,second}) {
            auto& npc=side->npcs[id];
            npc.id=id; npc.flags=NpcFlag_Alive; npc.localInstance=side==&host ? 71 : 93;
            npc.xf.pos={id==actor ? 1.f : -1.f,0.f,0.f};
            npc.screenplayPerformer=true;
        }
    }
    d.Start();
    // The generic circle animation derives its position from a small
    // sequential test id. Keep our explicit positions for full-width ids.
    while ((!d.host.Synced() || !d.client.Synced()) && d.t<3.) d.Step(d.dt,false);
    if (!d.host.Synced() || !d.client.Synced()) return "handshake";
    d.Step(.5,false);
    guest.speakers={actor,second};
    guest.npcs.at(actor).action={NpcTask::Dialogue,21};
    guest.npcs.at(second).action={NpcTask::Approach,22};
    d.Step(2.,false);
    if (!host.puppets.contains(actor) || !host.puppets.contains(second)) return "claims";
    d.net->config={.025,.080,loss*.01,.05,false};
    const MsgSceneDevice branch{0,0,entry.owner,DeviceKind::StoryRoute,true,0,entry.branch};
    MsgSceneDevice step{0,0,entry.mode,DeviceKind::StoryRoute,true,0,entry.relay,entry.branch};
    host.deviceChanges={branch,step};
    d.Step(.35,false);
    if (!host.devices.contains(entry.owner) || !host.devices.contains(entry.mode)) return "commit";
    auto& npc=host.npcs.at(actor);
    npc.localStart={entry.mode,host.devices.at(entry.owner).revision,host.devices.at(entry.mode).revision};
    npc.action={NpcTask::Approach,entry.relay};
    d.Step(.9,false);
    if (!host.puppets.contains(actor)) return "line interrupted";
    guest.npcs.at(actor).action={NpcTask::Approach,23};
    const auto begin=d.t;
    auto ready=[&] {
        return guest.puppets.contains(actor) && guest.decisions.contains(actor) &&
            guest.decisions.at(actor).object==entry.relay && guest.devices.contains(entry.mode) &&
            guest.devices.at(entry.mode).first==entry.relay;
    };
    auto copied=[&]{ return d.host.Status().stats.transitionCopies+d.client.Status().stats.transitionCopies; };
    const auto sent=d.net->submittedBytes, dropped=d.net->dropped, prior=copied();
    auto record=[&] {
        const double elapsed=(d.t-begin)*1000.;
        time.guest.Observe(d.client,d.host,actor,elapsed);
        auto first=[&](double& mark,bool ok) { if (ok && mark<0) mark=elapsed; };
        first(time.host,d.host.Status().npcsOwnedByClient==1);
        first(time.owner,d.client.Status().npcsOwnedByClient==1);
        first(time.motion,guest.puppets.contains(actor));
        first(time.action,guest.decisions.contains(actor) && guest.decisions.at(actor).object==entry.relay);
        first(time.phase,guest.devices.contains(entry.mode) && guest.devices.at(entry.mode).first==entry.relay);
    };
    record();
    while (!ready() && d.t-begin<8.) {
        d.Step(d.dt,false);
        record();
    }
    if (!ready()) return "handoff";
    time.all=(d.t-begin)*1000.;
    time.bytes=d.net->submittedBytes-sent;
    time.drops=d.net->dropped-dropped;
    time.copies=copied()-prior;
    if (time.host<=0 || time.owner<time.host || time.motion<time.owner || time.action<time.owner)
        return "generation";
    for (int i=0;i<20;++i) {
        npc.xf.pos.y+=.10f;
        d.Step(.08,false);
    }
    const auto destination=npc.xf.pos;
    step.first=finish.relay;
    host.deviceChanges={step};
    npc.localStart={}; npc.screenplayPerformer=false;
    d.Step(3.,false);
    if (!guest.devices.contains(entry.mode) || guest.devices.at(entry.mode).first!=finish.relay) return "terminal";
    if (Distance(guest.npcs.at(actor).xf.pos,destination)>.5f || Distance(npc.xf.pos,destination)>.5f)
        return "position";
    if (!host.puppets.contains(second) || !host.decisions.contains(second) || host.decisions.at(second).object!=22)
        return "parallel";
    if (!d.host.Synced() || !d.client.Synced()) return "session";
    return nullptr;
}
}

int main(int argc,char** argv) {
    if (argc>2 || (argc==2 && std::string_view(argv[1])!="--sweep")) return 2;
    const int runs=argc==2 ? 8 : 1;
    std::map<uint64_t,Placement> ends;
    std::set<uint64_t> relays;
    for (const auto& e:entries) {
        if (!e.actor || !e.mode || !e.owner || !e.branch || !e.relay || !relays.insert(e.relay).second) return 2;
        if (e.terminal && !ends.emplace(e.mode,e).second) return 2;
    }
    std::vector<double> samples;
    int failed=0;
    std::puts("mode\tactor\tentry\tloss_pct\ttransfer_ms\trun\thost_ms\towner_ms\tmotion_ms\taction_ms\tphase_ms\tbytes\tdrops\tsubmit_ms\tdeliver_ms\tattempts\theld_ticks\tcopies\tresult");
    std::map<uint64_t,int> count;
    for (const auto& e:entries) {
        if (e.index!=count[e.mode]++) return 2;
        if (e.terminal) continue;
        const auto it=ends.find(e.mode);
        if (it==ends.end() || it->second.actor!=e.actor || it->second.owner!=e.owner ||
            it->second.branch!=e.branch || it->second.index<=e.index) return 2;
        for (int run=0;run<runs;++run) for (int loss:{0,15}) {
            Timing time;
            const auto failure=Check(e,it->second,loss,time,run*0x9e3779b9u);
            if (failure) ++failed;
            else samples.push_back(time.all);
            std::printf("%016llx\t%016llx\t%016llx\t%d\t%.1f\t%d\t%.1f\t%.1f\t%.1f\t%.1f\t%.1f\t%llu\t%llu\t%.1f\t%.1f\t%u\t%u\t%llu\t%s\n",static_cast<unsigned long long>(e.mode),
                static_cast<unsigned long long>(e.actor),static_cast<unsigned long long>(e.relay),loss,time.all,run,
                time.host,time.owner,time.motion,time.action,time.phase,
                static_cast<unsigned long long>(time.bytes),static_cast<unsigned long long>(time.drops),
                time.guest.submitted,time.guest.delivered,time.guest.attempts,time.guest.held,static_cast<unsigned long long>(time.copies),
                failure ? failure : "pass");
        }
    }
    if (samples.empty() || count.size()!=ends.size()) return 2;
    std::sort(samples.begin(),samples.end());
    std::fprintf(stderr,"groups=%zu tests=%zu failures=%d p50_ms=%.1f p95_ms=%.1f max_ms=%.1f\n",
        ends.size(),samples.size()+failed,failed,samples[samples.size()/2],samples[samples.size()*95/100],samples.back());
    return failed?1:0;
}
