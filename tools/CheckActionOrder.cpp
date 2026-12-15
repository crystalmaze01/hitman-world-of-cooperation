// Compare the actual Session implementation of two complete release builds.
#include "SessionPair.h"
#include <cstdio>

int main() {
    using namespace coop;
    unsigned lostWinner=0,replayed=0,missedTerminal=0,independent=0,diverged=0;
    for (unsigned seed=7100;seed<7124;++seed) {
        Duo d(seed);
        d.net->config={.045,.074,seed%2?.1:0.,.04,false};
        d.HostLoads({"order",{},"order"},3);
        d.ClientLoads({"order",{},"order"},3,0);
        auto& host=d.hostWorld;auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start();
        if (!d.StepUntilSynced(6)) return 2;
        d.Step(.6,false);
        MsgSceneDevice give{0,0,500,DeviceKind::HandIn,true},undo=give;
        undo.active=false;
        MsgSceneDevice start{0,0,600,DeviceKind::TimedAction,true,0,1},finish=start;
        finish.first=2;
        MsgSceneDevice use{0,0,700,DeviceKind::AppliedItem,true,0,800,0x4432};
        MsgSceneDevice reset{0,0,700,DeviceKind::AppliedItem,false};
        // Both press on the same tick. The guest cancels its own selection
        // before receiving the host's first decision for the same object.
        host.deviceChanges={use};
        guest.deviceChanges={use,reset,give,undo,give,start,finish,
                             {0,0,501,DeviceKind::StoryPrerequisite,true}};
        d.Step(6,false);
        if (!d.host.Synced() || !d.client.Synced()) return 2;
        if (!host.devices[700].active || !guest.devices[700].active) ++lostWinner;
        if (guest.deviceWrites[500]!=1) ++replayed;
        if (host.devices[600].first!=2 || guest.devices[600].first!=2) ++missedTerminal;
        if (!host.devices[501].active || !guest.devices[501].active) ++independent;
        for (auto k:{500,501,600,700}) if (host.devices[k]!=guest.devices[k]) ++diverged;
        if (!host.devices[500].active || !guest.devices[500].active) ++diverged;
    }
    std::printf("runs=24 lost_host_winner=%u replayed_hand_in=%u missed_timer_terminal=%u missing_independent=%u diverged=%u\n",
                lostWinner,replayed,missedTerminal,independent,diverged);
    return lostWinner || replayed || missedTerminal || independent || diverged ? 3 : 0;
}