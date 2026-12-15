#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "SessionPair.h"
#include "coop/ActorRoster.h"
#include "coop/ActorKeywords.h"
#include "coop/ScreenplaySignals.h"
#include "coop/SceneResources.h"
#include "coop/SceneBricks.h"

using namespace coop;

// Two independent actors lose the original simulation on opposite PCs.
// Use real connection, decision, roster and authority paths with synthetic
// actors. A pass exercises the scene descriptor, never the native map.
static const char* CheckStreamHandoffs(const SceneDesc& scene,size_t index) {
    Duo d(770000u+static_cast<uint32_t>(index));
    d.dt=1./20.;
    d.HostLoads(scene,3); d.ClientLoads(scene,3,0.f);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    constexpr uint64_t a=0x1000,b=0x1001,other=0x1002;
    for (auto* side:{&host,&guest}) {
        side->player.pos=FakeWorld::Center(a);
        for (auto& [id,actor]:side->npcs) actor.storyPrincipal=true;
    }
    d.Start();
    if (!d.StepUntilSynced(3)) return "stream handoff start";
    d.Step(.8,false);
    // Distinct poses reveal a stale presentation even if the script's
    // action ID and root position both match after a streaming handoff.
    auto animate=[](FakeWorld& side,uint64_t id,float x) {
        auto& bones=side.npcPoses[id].rotations;
        bones.resize(8);
        bones[3]={x,0.f,0.f,std::sqrt(1.f-x*x)};
    };
    auto displayed=[](const FakeWorld& side,uint64_t id,float x) {
        const auto it=side.shownNpcPoses.find(id);
        if (it==side.shownNpcPoses.end()) return false;
        const auto& rig=it->second.rotations;
        return rig.size()==8 && std::abs(rig[3].x-x)<.01f;
    };
    animate(host,a,.1f);
    animate(guest,b,.2f);
    guest.speakers={b};
    d.Step(2.,false);
    if (!guest.puppets.contains(a) || !host.puppets.contains(b)) return "stream handoff split";
    if (!displayed(guest,a,.1f) || !displayed(host,b,.2f)) return "initial split pose";
    auto first=host.npcs.at(a),second=guest.npcs.at(b);
    host.npcs.erase(a); guest.npcs.erase(b);
    host.npcPoses.erase(a); guest.npcPoses.erase(b);
    d.Step(5.5,false);
    if (!guest.puppets.contains(a) || !host.puppets.contains(b)) return "short gap lost route";
    d.Step(5.,false);
    if (guest.puppets.contains(a) || host.puppets.contains(b)) return "long gap pinned actor";
    auto& liveA=guest.npcs.at(a); auto& liveB=host.npcs.at(b);
    animate(guest,a,.3f);
    animate(host,b,.4f);
    liveA.action={NpcTask::Approach,71}; liveB.action={NpcTask::Acting,72};
    liveA.xf.pos.y+=22.f; liveB.xf.pos.x-=19.f;
    const auto toA=liveA.xf.pos,toB=liveB.xf.pos;
    d.Step(1.,false);
    ++first.localInstance; ++second.localInstance;
    host.npcs.emplace(a,first); guest.npcs.emplace(b,second);
    d.Step(1.5,false);
    if (!host.puppets.contains(a) || !guest.puppets.contains(b) || !guest.puppets.contains(other) ||
        host.puppets.contains(b) || guest.puppets.contains(a)) return "stream handoff owner";
    for (const auto* side:{&host,&guest})
        if (Distance(side->npcs.at(a).xf.pos,toA)>.5f || Distance(side->npcs.at(b).xf.pos,toB)>.5f)
            return "stream handoff stale waypoint";
    if (!host.decisions.contains(a) || host.decisions.at(a).object!=71 ||
        !guest.decisions.contains(b) || guest.decisions.at(b).object!=72) return "stream handoff stale decision";

    if (!displayed(host,a,.3f) || !displayed(guest,b,.4f)) return "stream handoff stale skeleton";

    // Both actors remain loaded. An ambient phase or just a movement
    // preset must not seize the guest's continuation. A confirmed, newer
    // scripted action for the same actor replaces that walk, not B's act.
    auto& returning=host.npcs.at(a);
    returning.screenplayPerformer=true;
    host.deviceView=guest.deviceView=1;
    const MsgSceneDevice parent{0,0,300,DeviceKind::StoryRoute,true,0,301};
    const MsgSceneDevice phase{0,0,302,DeviceKind::StoryRoute,true,0,303,301};
    const MsgSceneDevice preset{0,0,ActorVariationKey(a),DeviceKind::ActorVariation,true,0,304,a};
    host.deviceChanges={parent,phase,preset};
    d.Step(1.,false);
    if (!host.devices.contains(302) || !host.puppets.contains(a) || !guest.devices.contains(preset.key))
        return "preset without a live action replaced the walk";
    returning.localStart={302,host.devices.at(300).revision,host.devices.at(302).revision};
    animate(host,a,.5f);
    returning.action={NpcTask::Approach,303};
    d.Step(1.5,false);
    if (host.puppets.contains(a) || !guest.puppets.contains(a) || !guest.decisions.contains(a) ||
        guest.decisions.at(a).object!=303 || !guest.decisions.contains(b) || guest.decisions.at(b).object!=72)
        return "new screenplay did not replace only the earlier walk";
    if (!displayed(guest,a,.5f) || !displayed(guest,b,.4f)) return "new screenplay changed unrelated pose";
    return nullptr;
}

static const char* CheckMission(Duo& pair, const SceneDesc& scene, size_t index) {
    auto& host = pair.hostWorld;
    auto& guest = pair.clientWorld;
    host.devices.clear();
    guest.devices.clear();
    guest.peerItems.clear();
    pair.HostLoads(scene,8);
    pair.ClientLoads(scene,8,90.f);
    if (!pair.StepUntilSynced(4)) return "scene handshake";
    // A native load on the host must not force a guest into the intro.
    // Keep the guest inside the mission until the new epoch is confirmed.
    host.player.pos={24,2,5}; guest.player.pos={-3,4,8};
    pair.Step(.35,false);
    const auto checkpoint=pair.host.CaptureSave();
    if (checkpoint.empty()) return "checkpoint capture";
    const auto restarts=guest.restarts;
    pair.host.OnLocalSceneUnloaded(); host.UnloadScene();
    pair.Step(.2,false);
    host.LoadScene(scene,8,0); pair.host.OnLocalSceneLoaded(true);
    host.player.pos={44,0,0}; guest.player.pos={55,0,0};
    pair.Step(.25,false);
    if (pair.host.Synced() || pair.client.Synced()) return "published unresolved checkpoint";
    guest.readyForRestore=false;
    if (!pair.host.LoadSave(checkpoint,true,true)) return "checkpoint validation";
    pair.Step(.45,false);
    if (pair.host.Synced() || pair.client.Synced()) return "guest acknowledged intro position";
    guest.readyForRestore=true;
    if (!pair.StepUntilSynced(3) || restarts!=guest.restarts ||
        Distance(guest.player.pos,{-3,4,8})>.01f || Distance(host.player.pos,{24,2,5})>.01f)
        return "checkpoint positions";
    host.player.pos=guest.player.pos={};
    const uint64_t key = 16 * (index + 1);
    // A native route competes with the peer for multiple sampling intervals.
    constexpr uint64_t driftId=0x1000;
    pair.Step(1.,false);
    if (!guest.puppets.contains(driftId)) return "missing movement owner";
    guest.unplaceable.insert(driftId);
    guest.npcs.at(driftId).xf.pos=host.npcs.at(driftId).xf.pos+Vec3{39.4f,0,0};
    bool detached=false;
    pair.onStep=[&](double){detached|=!guest.puppets.contains(driftId);};
    pair.Step(1.6,false);
    pair.onStep={};
    guest.unplaceable.erase(driftId);
    pair.Step(.4,false);
    if (detached || Distance(guest.npcs.at(driftId).xf.pos,host.npcs.at(driftId).xf.pos)>1.f)
        return "route movement recovery";
    // Opposite initiators in the same scene. Facts are synthetic native-adapter inputs.
    host.deviceChanges = {{0,0,key,DeviceKind::Fire,true}};
    guest.deviceChanges = {{0,0,key+1,DeviceKind::StoryCompleted,true}};
    host.itemChanges = {{key+2,ItemFlag_Body | ItemFlag_BodyHidden,{}}};
    pair.Step(.75);
    if (!host.devices.contains(key+1)) return "guest story missing at host";
    if (!guest.devices.contains(key) || !guest.devices.at(key).active) return "host alarm missing at guest";
    guest.deviceChanges = {{0,0,key,DeviceKind::Fire,false}};
    pair.Step(.75);
    if (host.devices.size()!=2 || guest.devices.size()!=2) return "unexpected device journal";
    if (host.devices.at(key).active || guest.devices.at(key).active) return "alarm still active";
    if (std::none_of(guest.peerItems.begin(),guest.peerItems.end(),
        [key](const auto& change){ return change.id==key+2 && (change.flags & ItemFlag_BodyHidden); }))
        return "missing hidden body";
    for (bool guestActs:{false,true}) {
        auto& user=guestActs ? guest : host;
        auto& peer=guestActs ? host : guest;
        const uint64_t gate=0x9F10000000000000ull+key+2*guestActs;
        const uint64_t outcome=gate+1;
        user.deviceView=peer.deviceView=1;
        peer.missingDevices.insert(gate);
        user.deviceChanges={{0,0,gate,DeviceKind::HandIn,true},{0,0,outcome,DeviceKind::StoryPrerequisite,true}};
        pair.Step(.45,false);
        if (!peer.devices.contains(outcome) || peer.devices.contains(gate)) return "hand-in result before gate binding";
        peer.missingDevices.erase(gate); peer.deviceView=2;
        pair.Step(.5,false);
        if (!peer.devices.contains(gate) || !peer.devices.at(gate).active) return "consumed hand-in still available";
        user.deviceChanges={{0,0,gate,DeviceKind::HandIn,false}};
        pair.Step(.45,false);
        if (peer.devices.at(gate).active || !peer.devices.at(outcome).active) return "reset revoked completed story";
        MsgSceneDevice give{0,0,gate,DeviceKind::HandIn,true},undo=give;
        undo.active=false;
        user.deviceChanges={give,undo,give};
        pair.Step(.75,false);
        if (!peer.devices.at(gate).active || !user.devices.at(gate).active ||
            peer.devices.at(gate)!=user.devices.at(gate) || !peer.devices.at(outcome).active)
            return "interleaved hand-in lost the final action";
        const uint64_t item=gate^0x3434000000000000ull;
        for (auto* side:{&user,&peer}) side->handInCandidates={item,item+1};
        user.itemChanges={{item,ItemFlag_Taken,{}},{item+1,ItemFlag_Taken,{}}};
        pair.Step(.55,false);
        if (!user.handInAwards.contains(item) || !user.handInAwards.contains(item+1))
            return "physical pickup grants absent";
        give.first=item; give.second=user.handInAwards.at(item);
        user.deviceChanges={give,give};
        pair.Step(.65,false);
        if (user.handInPermits.contains(item) || !user.handInPermits.contains(item+1) ||
            peer.devices.at(gate).first!=item || peer.devices.at(gate).second!=give.second)
            return "physical award not retired exactly once";
        user.deviceChanges={undo}; pair.Step(.5,false);
        if (peer.devices.at(gate).active || !peer.devices.at(outcome).active ||
            user.handInPermits.contains(item) || !user.handInPermits.contains(item+1))
            return "physical receipt or independent credential changed on reset";
    }
    {
        const auto id=0xC710000000000000ull+key;
        const story::CoupledRoute r{id,id+1,id+2,id+3,id+4,id+5,id+6,id+7,id+8,id+9};
        host.pairedCall=r;
        host.deviceChanges={{0,0,r.main,DeviceKind::StoryRoute,true,0,r.prior},
                            {0,0,r.root,DeviceKind::StoryRoute,true,0,r.parent}};
        pair.Step(.35,false);
        host.deviceChanges={{0,0,r.child,DeviceKind::StoryRoute,true,0,r.ready,r.parent}};
        pair.Step(.35,false);
        if (!guest.devices.contains(r.main) || !guest.devices.contains(r.child)) return "missing coupled baseline";
        MsgSceneDevice call{0,guest.devices.at(r.main).revision,r.main,DeviceKind::StoryChoice,true,0,r.target,r.source};
        call.companionRevision=guest.devices.at(r.child).revision;
        const auto writes=host.nativeChoiceWrites;
        // The second actor accepts the native transition later. Host
        // sampling must never cancel its own pending choice by publishing
        // the first actor's new position in the route graph.
        host.rejectedBranches.insert(r.step);
        guest.deviceChanges={call,call}; pair.Step(.6,false);
        if (guest.devices.at(r.main).first!=r.prior || host.devices.at(r.main).first!=r.prior ||
            host.nativeSignals[r.main]!=1 || host.nativeSignals[r.child]!=1)
            return "paired journey published only one branch";
        host.rejectedBranches.erase(r.step);
        host.nativeSelected[r.child]=r.step;
        pair.Step(.5,false);
        if (host.nativeSignals[r.main]!=1 || host.nativeSignals[r.child]!=1)
            return "paired native command repeated";
        if (host.nativeChoiceWrites!=writes+1 || guest.devices.at(r.main).first!=r.target ||
            guest.devices.at(r.child).first!=r.step) return "paired journey not confirmed exactly once";
        host.deviceChanges={{0,0,r.main,DeviceKind::StoryRoute,true,0,r.prior}};
        pair.Step(.35,false);
        call.revision=guest.devices.at(r.main).revision; // valid destination visit, stale companion
        guest.deviceChanges={call}; pair.Step(.35,false);
        if (host.nativeChoiceWrites!=writes+1 || guest.devices.at(r.main).first!=r.prior)
            return "old companion restarted meeting";
        host.pairedCall.reset();
    }
    const auto controller=0xE701000000000000ull+key;
    const auto previous=controller+1, chosen=controller+2, dialogue=controller+3;
    host.conversationChoices={{dialogue,{controller,chosen}}};
    host.deviceChanges={{0,0,controller,DeviceKind::StoryRoute,true,0,previous}};
    pair.Step(.35,false);
    guest.deviceChanges={{0,0,controller,DeviceKind::StoryChoice,true,0,chosen,dialogue}};
    pair.Step(.6,false);
    if (!host.devices.contains(controller) || !guest.devices.contains(controller) ||
        host.devices.at(controller).first!=chosen || guest.devices.at(controller).first!=chosen)
        return "guest dialogue did not select a confirmed native route";
    const auto atGuestStart=guest.devices.at(controller).revision;
    guest.missingDevices.insert(controller); guest.deviceView=3;
    host.deviceChanges={{0,0,controller,DeviceKind::StoryRoute,true,0,previous}};
    pair.Step(.35,false);
    if (guest.devices.at(controller).first!=chosen) return "unbound controller switched";
    guest.missingDevices.erase(controller); guest.deviceView=4; pair.Step(.5,false);
    if (guest.devices.at(controller).first!=previous) return "rebound controller selected wrong route";
    guest.deviceChanges={{0,atGuestStart,controller,DeviceKind::StoryChoice,true,0,chosen,dialogue}};
    pair.Step(.4,false);
    if (host.devices.at(controller).first!=previous || guest.devices.at(controller).first!=previous)
        return "dialogue from a previous phase overrode the current route";
    const auto child=controller+4, firstPhase=controller+5, nextPhase=controller+6, source=controller+7;
    MsgSceneDevice nested{0,0,child,DeviceKind::StoryRoute,true,0,firstPhase,previous};
    host.conversationChoices[source]={child,nextPhase};
    host.deviceChanges={nested}; pair.Step(.4,false);
    if (!guest.devices.contains(child)) return "missing first child visit";
    const auto visit=guest.devices.at(child).revision;
    const auto writes=host.nativeChoiceWrites;
    host.missingDevices.insert(child);
    guest.deviceChanges={{0,visit,child,DeviceKind::StoryChoice,true,0,nextPhase,source}};
    pair.Step(.4,false);
    host.deviceChanges={{0,0,controller,DeviceKind::StoryRoute,true,0,chosen}}; pair.Step(.35,false);
    host.deviceChanges={{0,0,controller,DeviceKind::StoryRoute,true,0,previous}}; pair.Step(.35,false);
    host.missingDevices.erase(child); pair.Step(1.5,false);
    if (host.nativeChoiceWrites!=writes || guest.devices.at(child).first!=firstPhase)
        return "prior parent visit reached the native choice handler";
    host.deviceChanges={nested}; pair.Step(.4,false);
    if (guest.devices.at(child).revision<=visit) return "fresh child visit was lost";
    guest.deviceChanges={{0,guest.devices.at(child).revision,child,DeviceKind::StoryChoice,true,0,nextPhase,source}};
    pair.Step(.6,false);
    if (guest.devices.at(child).first!=nextPhase) return "current child conversation remained blocked";
    guest.ownObjectiveConditions={key+11};
    host.ownObjectiveConditions={key+12};
    host.outfit={"role-host-kit",0,0};
    guest.outfit={"role-test-kit",0,0};
    pair.Step(.35,false);
    if (!guest.wearStamp || host.peerProfession!="role-test-kit" || host.peerObjectiveConditions!=guest.ownObjectiveConditions ||
        guest.peerObjectiveConditions!=host.ownObjectiveConditions) return "active wearer not delivered";
    // The chosen subplot already advanced. A delayed interaction must not reuse
    // a previous period of wearing the same outfit to return to its first phase.
    host.conversationChoices[source]={child,firstPhase};
    host.missingDevices.insert(child);
    MsgSceneDevice dressed{0,guest.devices.at(child).revision,child,DeviceKind::StoryChoice,true,0,firstPhase,source};
    dressed.wearRevision=guest.wearStamp;
    guest.deviceChanges={dressed}; pair.Step(.35,false);
    guest.outfit.repositoryId="role-other-kit"; pair.Step(.3,false);
    guest.outfit.repositoryId="role-test-kit"; pair.Step(.3,false);
    host.missingDevices.erase(child); pair.Step(1.2,false);
    if (guest.devices.at(child).first!=nextPhase) return "stale wearer changed current route";
    dressed.wearRevision=guest.wearStamp;
    guest.deviceChanges={dressed}; pair.Step(.65,false);
    if (guest.devices.at(child).first!=firstPhase) return "current wearer could not act";
    const auto near=controller+8, far=controller+9;
    host.localBindings={near,far};
    host.deviceChanges={{0,0,near,DeviceKind::StoryRoute,true,0,controller+10,firstPhase},
                        {0,0,far,DeviceKind::StoryRoute,true,0,controller+11,firstPhase}};
    pair.Step(.45,false);
    if (guest.hostBindings!=host.localBindings || !guest.devices.contains(near) || !guest.devices.contains(far) ||
        guest.devices.at(near).first!=controller+10 || guest.devices.at(far).first!=controller+11)
        return "nested act approach thresholds or native binding inventory lost";
    const auto sequence=controller+12, phone=controller+13, wait=controller+14;
    MsgSceneDevice phase{0,0,sequence,DeviceKind::StoryRoute,true,0,phone,firstPhase};
    host.localBindings.push_back(sequence);
    host.deviceChanges={phase}; pair.Step(.35,false);
    if (!guest.devices.contains(sequence) || guest.devices.at(sequence).first!=phone) return "host screenplay phase missing";
    phase.first=wait; guest.deviceChanges={phase}; pair.Step(.25,false);
    if (host.devices.at(sequence).first!=phone) return "guest timer advanced authoritative screenplay";
    guest.missingDevices.insert(sequence); guest.deviceView=guest.deviceView.value_or(0)+1;
    host.deviceChanges={phase}; pair.Step(.35,false);
    if (guest.devices.at(sequence).first!=phone) return "unloaded screenplay received native action";
    guest.missingDevices.erase(sequence); guest.deviceView=guest.deviceView.value_or(0)+1; pair.Step(.45,false);
    if (guest.devices.at(sequence).first!=wait || guest.devices.at(sequence).revision<=guest.devices.at(child).revision)
        return "host screenplay shortcut lost after guest stream-in";
    auto firstAct=phase; firstAct.first=phone;
    guest.captureStoryWrites=true;
    const auto pulseCount=guest.pulses.size();
    MsgSceneDevice cue{0,0,sequence,DeviceKind::StoryCue,true,0,controller+15,firstPhase};
    // Route a complete short performance through a simulated unrelated
    // stream-in before the next network tick, with one retired neighbour.
    {
        using namespace coop::story;
        using S=ScreenplaySignal;
        int a{},b{},notice{},retired{};
        ScreenplaySignals previous,fresh;
        for (auto* index:{&previous,&fresh}) {
            index->Bind(&a,{S::Start,sequence,phone});
            index->Bind(&b,{S::Start,sequence,wait});
            index->Bind(&notice,{S::Cue,sequence,cue.first});
            index->Bind(&retired,{S::Start,sequence+100,phone});
            index->Reset(true,true);
        }
        RetainedRoutes retained;
        retained.Link(child,controller);
        retained.Link(controller,0);
        for (auto* slot:{&a,&notice,&retired,&b,&notice,&a})
            previous.Observe(slot,slot==&notice ? S::Terminal : S::Start);
        if (fresh.Resume(previous,[&](auto edge){return edge.group==sequence && retained.Contains(child);})!=5)
            return "stream refresh lost a live screenplay or admitted a retired branch";
        std::vector<ScreenplayEdge> events;
        if (!fresh.Drain(events)) return "stream refresh overflow";
        ScreenplayVisits visits;
        visits.Seed(child,0,0,firstPhase,1);
        std::unordered_map<uint64_t,ScreenplayPlacement> groups{
            {sequence,{child,firstPhase,sequence+99,0,1,1,wait}}};
        ReplayScreenplaySignals(events,visits,groups,[](auto){return false;},[&](auto edge) {
            host.deviceChanges.push_back(edge.kind==S::Cue ? cue : edge.entry==phone ? firstAct : phase);
        });
    }
    pair.Step(.35,false);
    guest.captureStoryWrites=false;
    std::vector<uint64_t> observed;
    for (const auto& decision:guest.storyWrites) if (decision.key==sequence) observed.push_back(decision.first);
    if (observed!=std::vector<uint64_t>{phone,wait,phone}) return "fast screenplay starts collapsed or reordered";
    if (guest.pulses.size()!=pulseCount+2 ||
        guest.pulses[pulseCount].cueAnchor>=guest.pulses[pulseCount+1].cueAnchor ||
        guest.pulses[pulseCount+1].revision>=guest.devices.at(sequence).revision)
        return "screenplay cue overtook its cause or disappeared";
    guest.storyWrites.clear();
    // A verified local switch output enters the same host choice channel as
    // dialogue. A later host shutdown wins over duplicate or delayed inputs.
    const auto device=key+0x900000, off=device+1, on=device+2, helper=device+3, broken=device+4;
    host.conversationChoices[helper]={device,on};
    MsgSceneDevice state{0,0,device,DeviceKind::StoryRoute,true,0,off};
    host.deviceChanges={state}; pair.Step(.4,false);
    if (!guest.devices.contains(device)) return "missing switch baseline";
    MsgSceneDevice press{0,guest.devices.at(device).revision,device,DeviceKind::StoryChoice,true,0,on,helper};
    const auto beforeSwitch=host.nativeChoiceWrites;
    guest.deviceChanges={press,press}; pair.Step(.5,false);
    if (host.nativeChoiceWrites!=beforeSwitch+1 || guest.devices.at(device).first!=on) return "duplicate switch effect";
    guest.missingDevices.insert(device); guest.deviceView=78;
    state.first=broken;
    host.deviceChanges={state}; pair.Step(.45,false);
    guest.deviceChanges={press}; pair.Step(.45,false);
    if (host.devices.at(device).first!=broken || host.nativeChoiceWrites!=beforeSwitch+1)
        return "stale switch request overrode broken state";
    guest.missingDevices.erase(device); guest.deviceView=79; pair.Step(.45,false);
    if (guest.devices.at(device).first!=broken) return "streamed switch lost host state";
    host.conversationChoices.erase(helper);
    const auto actorKey=key+0x800000;
    MsgSceneDevice gait{0,0,ActorVariationKey(actorKey),DeviceKind::ActorVariation,true,0,actorKey+1,actorKey};
    auto normal=gait; normal.first=actorKey+2;
    guest.deviceView=80;
    guest.missingDevices.insert(gait.key);
    host.deviceChanges={gait,normal}; guest.deviceChanges={gait};
    pair.Step(.35,false);
    if (guest.devices.contains(gait.key)) return "unbound movement preset applied";
    guest.missingDevices.erase(gait.key); guest.deviceView=81;
    pair.Step(.35,false);
    if (!guest.devices.contains(gait.key) || guest.devices.at(gait.key).first!=normal.first)
        return "obsolete movement preset after stream";
    gait.first=0; gait.active=false; host.deviceChanges={gait};
    pair.Step(.35,false);
    if (guest.devices.at(gait.key).active) return "movement preset survived native override";
    const auto tag=story::KeywordToken("screenplay");
    MsgSceneDevice one{0,0,story::ActorKeywordKey(actorKey,tag),DeviceKind::ActorKeyword,true,0,tag,actorKey};
    auto two=one; two.second++; two.key=story::ActorKeywordKey(two.second,tag);
    auto removed=one; removed.active=false;
    guest.deviceView=82; guest.missingDevices.insert(one.key);
    host.deviceChanges={one,two}; guest.deviceChanges={removed};
    pair.Step(.45,false);
    if (guest.devices.contains(one.key) || !guest.devices.at(two.key).active || !host.devices.at(one.key).active)
        return "keyword crossed entity or authority";
    host.deviceChanges={removed}; guest.deviceChanges={one}; pair.Step(.45,false);
    guest.missingDevices.erase(one.key); guest.deviceView=83; pair.Step(.45,false);
    if (!guest.devices.contains(one.key) || guest.devices.at(one.key).active || !guest.devices.at(two.key).active)
        return "keyword removed in wrong actor or lost after stream";
    host.localBindings.clear();
    pair.Step(.35,false);
    if (!guest.hostBindings.empty()) return "host did not release optional condition authority";
    // A branch loads after its peer already advanced it. The durable fact
    // survives that gap in both roles. Rows exercise the shared adapter
    // contract; the two sessions do not execute the game's native blueprints.
    for (bool hostObserves:{true,false}) {
        auto& late=hostObserves ? host : guest;
        auto& initiator=hostObserves ? guest : host;
        const auto stage=key+(hostObserves ? 3 : 4);
        late.deviceView=5;
        late.missingDevices.insert(stage);
        initiator.deviceChanges={{0,0,stage,DeviceKind::StoryCompleted,true}};
        pair.Step(.35,false);
        if (late.devices.contains(stage)) return "unbound story applied";
        late.deviceView=7;
        late.missingDevices.erase(stage);
        pair.Step(.35,false);
        if (!late.devices.contains(stage) || !late.devices.at(stage).active ||
            !late.devices.at(stage).revision) return "story missing after bind";
        const auto panel=key+(hostObserves ? 5 : 8), box=panel+1;
        late.missingDevices={panel,box};
        const auto pulses=late.presentedPulses, delivered=static_cast<unsigned>(late.pulses.size());
        initiator.deviceChanges={{0,0,panel,DeviceKind::Fire,true},{0,0,box,DeviceKind::Container,false,2,101},
            {0,0,box,DeviceKind::Dump,true}};
        pair.Step(.35,false);
        initiator.deviceChanges={{0,0,panel,DeviceKind::Fire,false},{0,0,box,DeviceKind::Container,false,2,0,0,true}};
        pair.Step(.35,false);
        if (!hostObserves) {
            initiator.deviceChanges={{0,0,box,DeviceKind::Container,false,2,102}};
            pair.Step(.35,false);
        }
        if (late.devices.contains(panel) || late.devices.contains(box)) return "unbound environment applied";
        late.missingDevices.clear(); late.deviceView=9;
        pair.Step(.35,false);
        if (!late.devices.contains(panel) || late.devices.at(panel).active) return "stale fire after bind";
        if (!late.devices.contains(box) || late.devices.at(box).first!=(hostObserves ? 0u : 102u) ||
            late.devices.at(box).active || late.presentedPulses!=pulses || late.pulses.size()!=delivered+1) return "stale container or replayed pulse";
        late.deviceView.reset();
    }
    for (bool guestInitiates:{true,false}) {
        auto& user=guestInitiates ? guest : host;
        auto& observer=guestInitiates ? host : guest;
        const auto id=key+(guestInitiates ? 11 : 13);
        for (auto* side:{&user,&observer}) {
            side->handInCandidates={id};
            side->BindPlaced(false,{{id,1}});
            side->BindPlaced(true,{{id,1},{id+1,2}});
        }
        const auto before=observer.peerItems.size(), local=user.peerItems.size();
        user.itemChanges={{id,ItemFlag_Taken,{}},{id,ItemFlag_Door|ItemFlag_DoorOpen,{}},{id+1,ItemFlag_Door|ItemFlag_DoorOpen,{}}};
        pair.Step(.5,false);
        if (!user.handInPermits.contains(id) || observer.handInPermits.contains(id)) return "incorrect physical hand-in owner";
        if (observer.peerItems.size()!=before+3 || user.peerItems.size()!=local) return "live placed commit or echo";
        observer.BindPlaced(true,{{id+1,2}}); observer.BindPlaced(false,{});
        user.itemChanges={{id,ItemFlag_Door,{}},{id,ItemFlag_Rest,{{3,4,5},{}}}};
        pair.Step(.5,false);
        if (user.handInPermits.contains(id) || observer.handInPermits.contains(id)) return "stale physical hand-in owner";
        const auto dt=pair.dt;
        pair.dt=.2; pair.Step(16,false); pair.dt=dt;
        if (observer.peerItems.size()!=before+3) return "unbound placement applied";
        observer.BindPlaced(true,{{id,7},{id+1,2}}); observer.BindPlaced(false,{{id,7}});
        pair.Step(.4,false);
        if (observer.peerItems.size()!=before+5) return "replacement missed or surviving binding replayed";
        auto updates=std::span(observer.peerItems).subspan(before+3);
        if (!std::any_of(updates.begin(),updates.end(),[&](const auto& c){return c.id==id && c.flags==ItemFlag_Door;}) ||
            !std::any_of(updates.begin(),updates.end(),[&](const auto& c){return c.id==id && c.flags==ItemFlag_Rest && c.xf.pos.z==5;}))
            return "placement restored a stale value";
        user.BindPlaced(true,{{id,8},{id+1,2}}); user.BindPlaced(false,{{id,8}});
        pair.Step(.4,false);
        if (user.peerItems.size()!=local+2) return "initiator lost its own placed state";
    }
    // Finish, leave the debrief on different ticks, then restart this same
    // descriptor. Run both orders for every row, before loading the next row.
    struct Request {
        int* releases=nullptr;
        ~Request() { if (releases) ++*releases; }
    };
    // Either end can observe either clear type. Leave the final pair out of
    // the scene so the following descriptor starts a normal new mission.
    for (const auto [guestFirst,full] : {std::pair{true,false}, {true,true}, {false,false}, {false,true}}) {
        struct Package : Request { SceneRequestSlot<Request> loading; };
        int stock[2]{}, generated[2]{}, pending[2]{};
        int menu[2]{}, menuReleased[2]{};
        int moduleReleased[2]{};
        Request* schema[2]{};
        SceneResources<Package,Request,ModuleTemplate<Request>> leases[2];
        std::shared_ptr<Request> inFlight[2];
        Session* sessions[]={&pair.host,&pair.client};
        FakeWorld* worlds[]={&host,&guest};
        for (int i=0;i<2;++i) {
            // The engine can deliver deletion between the load boundary and
            // ClearScene. Cover this permutation before the ordinary exit.
            int stockBefore=0,helpersBefore=0;
            leases[i].Bind(worlds[i]);
            schema[i]=leases[i].ModuleFactories()->Acquire([&](Request& r){r.releases=&moduleReleased[i];return true;});
            leases[i].PackageFactories()->releases=&stockBefore;
            leases[i].GeneratedFactories()->releases=&helpersBefore;
            leases[i].CloseAccess();
            if (leases[i].SceneDeleted(&leases) || !leases[i].SceneDeleted(worlds[i]) ||
                stockBefore!=1 || helpersBefore!=1 || leases[i].SceneDeleted(worlds[i]))
                return "direct load retained resources through native deletion";
            leases[i].Bind(worlds[i]);
            if (moduleReleased[i] || leases[i].ModuleFactories()->Acquire([](Request&){return false;})!=schema[i])
                return "direct load lost helper type";
            leases[i].PackageFactories()->releases=&stock[i];
            inFlight[i]=leases[i].PackageFactories()->loading.Acquire();
            inFlight[i]->releases=&pending[i];
            leases[i].GeneratedFactories()->releases=&generated[i];
            worlds[i]->peerEvents.clear();
            sessions[i]->SendMissionEvent("ContractEnd","{}");
        }
        pair.Step(.25,false);
        for (auto* world:worlds) {
            if (std::count(world->peerEvents.begin(),world->peerEvents.end(),"ContractEnd:{}")!=1)
                return "missing or duplicate mission completion";
        }
        const int first=guestFirst ? 1 : 0;
        for (int i:{first,1-first}) {
            leases[i].BeginClear(full);
            sessions[i]->OnLocalSceneUnloaded();
            if (guestFirst && i==first)
                sessions[i]->NotifyBusy(pair.t,90,LoadStage_Clearing,scene.scene);
            worlds[i]->UnloadScene();
            const bool early = i==first;
            if (early && (leases[i].SceneDeleted() || leases[i].CanRestoreEntities() || generated[i]))
                return "early deletion lost cleanup barrier";
            if (leases[i].PackageFactories() || leases[i].GeneratedFactories()) return "acquired during scene clear";
            if (!leases[i].EndClear() || stock[i]!=1 || generated[i]!=int(early))
                return "package reference at clear";
            if (leases[i].PackageFactories() || leases[i].GeneratedFactories()) return "reacquired retired resource";
            // Paris exit reports a rebuild before unmount. Full/direct load
            // has an after-clear fallback when there is no intervening stage.
            const bool replaced=!early && !full;
            if (replaced) {
                if (!leases[i].Bind(&menu[i])) return "could not bind replacement context";
                leases[i].GeneratedFactories()->releases=&menuReleased[i];
            }
            if (leases[i].SceneDeleted(&leases) || menuReleased[i]) return "foreign deletion retired a scene";
            const bool released=full ? leases[i].AfterClear() : leases[i].SceneDeleted(worlds[i]);
            if (replaced) {
                if (menuReleased[i] || leases[i].SceneDeleted(worlds[i])) return "late deletion reached new context";
                leases[i].BeginClear(true); leases[i].EndClear();
                if (!leases[i].SceneDeleted(&menu[i]) || menuReleased[i]!=1) return "menu context did not retire";
            }
            if (released==early || generated[i]!=1 || leases[i].SceneDeleted())
                return "generated reference after native deletion";
            if (moduleReleased[i] || schema[i]->releases!=&moduleReleased[i] || leases[i].ModuleFactories())
                return "menu activation lost helper schema or retained play access";
            if (pending[i]) return "SDK output slot freed while native call was active";
            inFlight[i].reset();
            if (pending[i]!=1) return "SDK output slot retained after native return";
            pair.Step(.40,false);
            if (pair.host.Synced() || pair.client.Synced()) return "world stayed synchronized after exit";
            if (i==first && (stock[1-i] || generated[1-i] || !worlds[1-i]->inScene))
                return "exiting player retired the other local scene";
            if (guestFirst && i==first) {
                // The Paris host remained on results while its peer stopped
                // responding. Advance both clocks past the loading grace.
                pair.net->config.cut=true;
                const double previousStep=pair.dt;
                pair.dt=.2;
                pair.Step(20,false);
                if (pair.host.Status().state!=SessionState::Connected)
                    return "host dropped guest during loading grace";
                pair.Step(72,false);
                pair.dt=previousStep;
                if (pair.host.Status().state!=SessionState::Listening ||
                    !pair.client.Status().lostConnection || !host.inScene ||
                    !host.puppets.empty() || !guest.puppets.empty() || stock[0])
                    return "timeout changed host scene or retained a puppet";
            }
        }
        if (!host.puppets.empty() || !guest.puppets.empty()) return "old puppet after both exits";
        if (guestFirst || !full) {
            host.devices.clear();
            guest.devices.clear();
            if (guestFirst) {
                pair.net->config.cut=false;
                pair.client.Join(pair.net->Open(c_ClientEp),c_HostEp,pair.t);
            }
            pair.HostLoads(scene,8);
            pair.ClientLoads(scene,8,90.f);
            if (!pair.StepUntilSynced(4)) return "same-mission restart handshake";
            pair.Step(.25,false);
            if (!host.devices.empty() || !guest.devices.empty()) return "old journal after restart";
        }
    }
    return nullptr;
}

// Worst case for the roster path. All actors are story principals. The
// guest remains in view when the host streams the entire group out at once.
static int BenchmarkHandoffs(int actors,int loss) {
    if (actors<1 || actors>600 || loss<0 || loss>25) return 2;
    Duo d(7777+actors+loss);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/paris/_scene_paris.entity",{},"bench"};
    d.HostLoads(scene,actors); d.ClientLoads(scene,actors,0.f);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    for (auto* side:{&host,&guest}) for (auto& [id,n]:side->npcs) n.storyPrincipal=true;
    d.Start();
    if (!d.StepUntilSynced(3)) return 1;
    d.Step(2.,false);
    if (guest.puppets.size()!=size_t(actors)) return 1;
    d.net->config={.025,.080,loss*.01,.05,false};
    std::vector<double> samples,delays;
    const auto sent=d.net->submittedBytes;
    auto step=[&]() {
        auto start=std::chrono::steady_clock::now();
        d.Step(d.dt,false);
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
    };
    for (int tick=0;tick<150;++tick) {
        for (auto& [id,n]:host.npcs) n.xf.pos.y+=.025f;
        step();
    }
    const auto gap=d.t;
    auto absent=host.npcs;
    host.npcs.clear();
    // Losing a puppet on timeout is not proof of a handoff. Count
    // only confirmed owner changes as received on the guest.
    if (d.client.Status().npcsOwnedByClient) return 1;
    for (int tick=0;tick<900;++tick) {
        step();
        const auto owned=d.client.Status().npcsOwnedByClient;
        if (owned<delays.size() || owned>size_t(actors)) return 1;
        delays.resize(owned,d.t-gap);
    }
    for (auto& [id,n]:guest.npcs) n.xf.pos.y+=20.f;
    for (int j=0;j<90;++j) step();
    const auto destinations=guest.npcs;
    host.npcs=absent;
    for (int j=0;j<180;++j) step();
    int recovered=0;
    for (auto& [id,n]:host.npcs)
        if (host.puppets.contains(id) && !guest.puppets.contains(id) &&
            Distance(n.xf.pos,destinations.at(id).xf.pos)<.5f &&
            Distance(guest.npcs.at(id).xf.pos,destinations.at(id).xf.pos)<.5f) ++recovered;
    if (delays.empty()) return 1;
    std::sort(samples.begin(),samples.end());
    std::sort(delays.begin(),delays.end());
    std::printf("story_actors=%d loss_pct=%d recovered=%d confirmed_s_p50=%.3f p95=%.3f max=%.3f pair_tick_us_p95=%.2f total_sent_bytes=%llu\n",
        actors,loss,recovered,delays[delays.size()/2],delays[delays.size()*95/100],delays.back(),
        samples[samples.size()*95/100],static_cast<unsigned long long>(d.net->submittedBytes-sent));
    return recovered==actors && delays.size()==size_t(actors) && d.host.Synced() && d.client.Synced() ? 0 : 1;
}

static int Benchmark(int seconds,int actors) {
    if (seconds < 1 || seconds > 86400 || actors<1 || actors>1000) return 2;
    Duo pair(1955);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/paris/_scene_paris.entity",{},"bench"};
    pair.HostLoads(scene,actors);
    pair.ClientLoads(scene,actors,40.f);
    pair.Start();
    if (!pair.StepUntilSynced(4)) return 1;
    pair.net->config = {.025,.065,.03,.03,false};
    const auto startSent=pair.net->submittedBytes, startReceived=pair.net->deliveredBytes;
    std::vector<double> samples;
    for (int i=0; i<seconds; ++i) {
        if (i%10 == 0) {
            pair.hostWorld.deviceChanges.push_back({0,0,1,DeviceKind::Fire,(i/10)%2==0});
            pair.clientWorld.deviceChanges.push_back({0,0,2+static_cast<uint64_t>(i%1000),DeviceKind::StoryCompleted,true});
        }
        auto start=std::chrono::steady_clock::now();
        pair.Step(1.);
        samples.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
        if (!pair.host.Synced() || !pair.client.Synced()) return 1;
    }
    std::sort(samples.begin(),samples.end());
    std::printf("seconds=%d actors=%d ms_per_simulated_second_p50=%.3f p95=%.3f delivered=%llu dropped=%llu submitted_bytes_per_s=%.1f received_bytes_per_s=%.1f\n",
        seconds,actors,samples[samples.size()/2],samples[samples.size()*95/100],
        static_cast<unsigned long long>(pair.net->delivered),static_cast<unsigned long long>(pair.net->dropped),
        double(pair.net->submittedBytes-startSent)/seconds,double(pair.net->deliveredBytes-startReceived)/seconds);
    return 0;
}

// Timed separately from the two-session simulation. Include one temporarily
// missing actor, a recycled slot and one lookup per previous native binding.
static int BenchmarkRoster(int frames,int actors) {
    if (frames<2 || frames>100000 || actors<2 || actors>10000) return 2;
    ActorRoster<int> roster;
    std::vector<int> slots(actors), models(2*actors);
    std::vector<double> samples;
    samples.reserve(frames);
    uint64_t accepted=0;
    for (int frame=0;frame<frames;++frame) {
        const auto start=std::chrono::steady_clock::now();
        roster.Begin();
        const int missing=frame%actors;
        const int modelBank=((frame/actors)%2)*actors;
        for (int i=0;i<actors;++i) {
            if (i!=missing) roster.Observe(i+1,&models[modelBank+i],&slots[i],true);
        }
        roster.Finish();
        for (int i=0;i<actors;++i) accepted+=roster.Instance(i+1,&models[modelBank+i])!=0;
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
    }
    std::sort(samples.begin(),samples.end());
    std::printf("frames=%d actors=%d accepted=%llu roster_us_per_frame_p50=%.3f p95=%.3f\n",
        frames,actors,static_cast<unsigned long long>(accepted),samples[frames/2],samples[frames*95/100]);
    return accepted==static_cast<uint64_t>(frames)*(actors-1) ? 0 : 1;
}

// Hide a different group at the receiver before the host changes its activity.
// Once the group returns, time how long until every native test actor displays
// that round's action. The deadline precedes the normal two-second refresh.
static int BenchmarkDecisionProjection(int rounds,int actors) {
    if (rounds<1 || rounds>1000 || actors<4 || actors>1000) return 2;
    Duo pair(2929);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/paris/_scene_paris.entity",{},"bench"};
    pair.HostLoads(scene,actors);
    pair.ClientLoads(scene,actors,0.f);
    pair.Start();
    if (!pair.StepUntilSynced(4)) return 1;
    pair.Step(.5,false);
    std::vector<double> latencies;
    const auto startBytes=pair.net->submittedBytes;
    const auto startTime=pair.t;
    for (int round=0;round<rounds;++round) {
        auto& world=pair.clientWorld;
        std::vector<NpcState> returning;
        const NpcAction expected{NpcTask::Approach,static_cast<uint64_t>(round+1)};
        for (auto& [id,npc]:pair.hostWorld.npcs) {
            if ((id+round)%4) continue;
            returning.push_back(world.npcs.at(id));
            world.npcs.erase(id);
            npc.action=expected;
        }
        pair.Step(.75,false);
        for (auto npc:returning) {
            ++npc.localInstance;
            world.npcs.emplace(npc.id,npc);
        }
        const auto appeared=pair.t;
        const auto projected=[&](const NpcState& npc) {
            auto it=world.decisions.find(npc.id);
            return it!=world.decisions.end() && it->second==expected;
        };
        while (!std::all_of(returning.begin(),returning.end(),projected)) {
            if (pair.t-appeared>=1.) {
                std::printf("round=%d actors=%d missing=%zu\n",round,actors,
                    returning.size()-static_cast<size_t>(std::count_if(returning.begin(),returning.end(),projected)));
                return 1;
            }
            pair.Step(pair.dt,false);
        }
        latencies.push_back(1000.*(pair.t-appeared));
    }
    std::sort(latencies.begin(),latencies.end());
    std::printf("rounds=%d actors=%d simulated_return_ms_p50=%.3f p95=%.3f max=%.3f submitted_bytes_per_s=%.1f\n",
        rounds,actors,latencies[rounds/2],latencies[rounds*95/100],latencies.back(),
        double(pair.net->submittedBytes-startBytes)/(pair.t-startTime));
    return 0;
}

static int BenchmarkBricks(int frames,int count) {
    if (frames<2 || frames>100000 || count<2 || count>10000) return 2;
    SceneBricks roots;
    std::vector<int> slots(count);
    std::vector<double> samples;
    samples.reserve(frames);
    uint64_t changed=0, checksum=0;
    for (int frame=0;frame<frames;++frame) {
        const auto begin=std::chrono::steady_clock::now();
        roots.Begin();
        for (int i=0;i<count;++i) {
            const int j=(frame%2) ? i : count-i-1;
            if (j==0 && frame%120==0) continue;
            roots.Observe(j+1,&slots[j],slots.data());
        }
        changed+=roots.Finish();
        checksum+=roots.Token(count);
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count());
    }
    if (!checksum || changed==0) return 1;
    std::sort(samples.begin(),samples.end());
    std::printf("frames=%d roots=%d changes=%llu brick_us_per_frame_p50=%.3f p95=%.3f\n",
        frames,count,static_cast<unsigned long long>(changed),samples[frames/2],samples[frames*95/100]);
    return 0;
}

// Measure the real session journal with native bindings temporarily absent.
static int BenchmarkEnvironment(int count) {
    if (count<2 || count>2048) return 2;
    Duo pair(3131);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/paris/_scene_paris.entity",{},"bench"};
    pair.HostLoads(scene,2);
    pair.ClientLoads(scene,2,0);
    auto& observer=pair.clientWorld;
    observer.deviceView=5;
    pair.Start();
    if (!pair.StepUntilSynced(3)) return 1;
    for (int i=1;i<=count;++i) {
        const auto key=static_cast<uint64_t>(i);
        observer.missingDevices.insert(key);
        pair.hostWorld.deviceChanges.push_back({0,0,key,DeviceKind::Fire,true});
        if (i%24==0 || i==count) pair.Step(.15,false);
    }
    pair.Step(4,false);
    if (observer.projectionAttempts.size()!=static_cast<size_t>(count) || !observer.devices.empty()) return 1;
    const auto attempts=[&] {
        unsigned total=0;
        for (const auto& entry:observer.projectionAttempts) total+=entry.second;
        return total;
    };
    const auto dormantBaseline=attempts();
    pair.Step(6,false);
    const auto dormant=attempts()-dormantBaseline;
    if (dormant) return 1;
    observer.missingDevices.clear();
    observer.deviceView=7;
    const auto started=pair.t;
    std::vector<double> samples;
    size_t maxApplied=0;
    while (observer.devices.size()<static_cast<size_t>(count) && pair.t-started<5.) {
        const auto applied=observer.devices.size();
        const auto start=std::chrono::steady_clock::now();
        pair.Step(pair.dt,false);
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
        maxApplied=std::max(maxApplied,observer.devices.size()-applied);
    }
    if (samples.empty() || observer.devices.size()!=static_cast<size_t>(count) || maxApplied>16) return 1;
    for (const auto& [key,device]:observer.devices)
        if (!device.active || device.kind!=DeviceKind::Fire || !device.revision || observer.deviceWrites.at(key)!=1) return 1;
    std::sort(samples.begin(),samples.end());
    std::printf("objects=%d dormant_attempts=%u frames=%zu max_applied_per_frame=%zu simulated_restore_ms=%.3f frame_us_p95=%.3f\n",
        count,dormant,samples.size(),maxApplied,(pair.t-started)*1000.,samples[samples.size()*95/100]);
    return 0;
}

static int BenchmarkPlaced(int count) {
    if (count<8 || count>2048) return 2;
    Duo pair(3232);
    const SceneDesc scene{"assembly:/_pro/scenes/missions/paris/_scene_paris.entity",{},"bench"};
    pair.HostLoads(scene,2); pair.ClientLoads(scene,2,0);
    const auto publish=[&](FakeWorld& w,bool replace) {
        w.indexedItems=true;
        for (bool door:{true,false}) {
            auto& bindings=w.placed.Domain(door);
            bindings.Begin();
            for (int i=1;i<=count;++i) {
                w.authored[door].insert(i);
                bindings.Observe(i,replace && i%2==0 ? 2 : 1,&w);
            }
            bindings.Publish();
        }
    };
    publish(pair.hostWorld,false); publish(pair.clientWorld,false);
    pair.Start(); if (!pair.StepUntilSynced(3)) return 1;
    auto& receiver=pair.clientWorld;
    for (int i=1;i<=count;++i) {
        const auto id=static_cast<uint64_t>(i);
        pair.hostWorld.itemChanges.push_back({id,ItemFlag_Door|ItemFlag_DoorOpen,{}});
        pair.hostWorld.itemChanges.push_back({id,ItemFlag_Taken,{}});
        if (i%16==0 || i==count) pair.Step(.15,false);
    }
    pair.Step(2,false);
    if (receiver.peerItems.size()!=2ull*count) return 1;
    receiver.peerItems.clear();
    publish(receiver,false);
    pair.Step(1,false);
    if (!receiver.peerItems.empty()) return 1;
    auto begin=std::chrono::steady_clock::now();
    publish(receiver,true);
    const double publishUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
    const auto started=pair.t;
    const auto expected=2u*(count/2);
    std::vector<double> samples;
    size_t maxApplied=0;
    while (receiver.peerItems.size()<expected && pair.t-started<5.) {
        const auto before=receiver.peerItems.size();
        begin=std::chrono::steady_clock::now();
        pair.Step(pair.dt,false);
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count());
        maxApplied=std::max(maxApplied,receiver.peerItems.size()-before);
    }
    if (samples.empty() || receiver.peerItems.size()!=expected || maxApplied>16) return 1;
    std::set<std::pair<uint64_t,bool>> seen;
    for (const auto& change:receiver.peerItems)
        if (change.id%2 || !seen.emplace(change.id,(change.flags&ItemFlag_Door)!=0).second) return 1;
    std::sort(samples.begin(),samples.end());
    std::printf("objects=%d replaced=%zu survivor_writes=0 frames=%zu max_applied_per_frame=%zu simulated_restore_ms=%.3f publish_us=%.3f frame_us_p95=%.3f\n",
        2*count,seen.size(),samples.size(),maxApplied,(pair.t-started)*1000.,publishUs,samples[samples.size()*95/100]);
    return 0;
}

static int BenchmarkScreenplays(int frames,int groups) {
    using namespace coop::story;
    if (frames<2 || frames>100000 || groups<1 || groups>85) return 2;
    ScreenplaySignals signals;
    ScreenplayVisits baseline;
    std::unordered_map<uint64_t,ScreenplayPlacement> placements;
    std::vector<int> emitters(4*groups);
    for (int i=0;i<groups;++i) {
        const uint64_t k=10*(i+1);
        baseline.Seed(k,0,0,k+1,1);
        placements.emplace(k+3,ScreenplayPlacement{k,k+1,k+5,k+2,0,0,0});
        signals.Bind(&emitters[4*i],{ScreenplaySignal::Start,k+3,k+4});
        signals.Bind(&emitters[4*i+1],{ScreenplaySignal::Member,k,k+2});
        signals.Bind(&emitters[4*i+3],{ScreenplaySignal::Cue,k+3,k+6});
        signals.Bind(&emitters[4*i+2],{ScreenplaySignal::Terminal,k+3,k+5});
    }
    signals.Reset(true,true);
    std::vector<double> samples;
    std::vector<ScreenplayEdge> batch;
    size_t accepted=0;
    for (int frame=0;frame<frames;++frame) {
        const auto start=std::chrono::steady_clock::now();
        for (int i=0;i<groups;++i) {
            signals.Observe(&emitters[4*i],ScreenplaySignal::Start);
            signals.Observe(&emitters[4*i+1],ScreenplaySignal::Member);
            signals.Observe(&emitters[4*i+2],ScreenplaySignal::Terminal);
            signals.Observe(&emitters[4*i+3],ScreenplaySignal::Terminal);
        }
        if (!signals.Drain(batch)) return 1;
        auto visits=baseline;
        ReplayScreenplaySignals(batch,visits,placements,[](auto){return true;},[&](auto){++accepted;});
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
    }
    if (accepted!=size_t(frames)*groups*4) return 1;
    std::sort(samples.begin(),samples.end());
    std::printf("frames=%d groups=%d native_signals_per_frame=%d accepted=%zu frame_us_p50=%.3f frame_us_p95=%.3f\n",
        frames,groups,4*groups,accepted,samples[samples.size()/2],samples[samples.size()*95/100]);
    return 0;
}

static int BenchmarkKeywords(int passes,int actors) {
    if (passes<1 || passes>100000 || actors<1 || actors>10000) return 2;
    std::vector<std::string> labels;
    for (int id=0;id<1000;++id) labels.push_back("keyword_"+std::to_string(id));
    std::vector<int> holders(actors);
    std::vector<double> samples;
    size_t accepted=0;
    for (int pass=0;pass<passes;++pass) {
        const auto start=std::chrono::steady_clock::now();
        {
            story::KeywordSnapshot s;
            for (int i=0;i<42;++i) s.Want(story::KeywordToken(labels[i]),labels[i]);
            for (int i=0;i<1000;++i) s.Name(i,labels[i]);
            for (int i=0;i<actors;++i) {
                s.Member(i%42,&holders[i],true);
                s.Member(i%42,&holders[i],false);
                for (int j=0;j<7;++j) s.Member(100+j,&holders[i],true);
            }
            for (int i=0;i<actors;++i) {
                auto where=s.Read(story::KeywordToken(labels[i%42]),&holders[i],&holders[i]);
                if (where && where->present && where->id==i%42) ++accepted;
            }
        }
        samples.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count());
    }
    if (accepted!=size_t(passes)*actors) return 1;
    std::sort(samples.begin(),samples.end());
    std::printf("keyword_samples=%d actors=%d names=1000 tracked=42 accepted=%zu sample_us_p50=%.3f sample_us_p95=%.3f\n",
        passes,actors,accepted,samples[samples.size()/2],samples[samples.size()*95/100]);
    return 0;
}

int main(int argc,char** argv) {
    if (argc==4 && std::string(argv[1])=="--benchmark-handoffs") return BenchmarkHandoffs(std::atoi(argv[2]),std::atoi(argv[3]));
    if (argc==4 && std::string(argv[1])=="--benchmark-keywords") return BenchmarkKeywords(std::atoi(argv[2]),std::atoi(argv[3]));
    if (argc==4 && std::string(argv[1])=="--benchmark-screenplays") return BenchmarkScreenplays(std::atoi(argv[2]),std::atoi(argv[3]));
    if (argc==3 && std::string(argv[1])=="--benchmark-placed") return BenchmarkPlaced(std::atoi(argv[2]));
    if (argc==3 && std::string(argv[1])=="--benchmark-environment") return BenchmarkEnvironment(std::atoi(argv[2]));
    if (argc==4 && std::string(argv[1])=="--benchmark-bricks")
        return BenchmarkBricks(std::atoi(argv[2]),std::atoi(argv[3]));
    if (argc==4 && std::string(argv[1])=="--benchmark-decisions")
        return BenchmarkDecisionProjection(std::atoi(argv[2]),std::atoi(argv[3]));
    if (argc==4 && std::string(argv[1])=="--benchmark-roster")
        return BenchmarkRoster(std::atoi(argv[2]),std::atoi(argv[3]));
    if ((argc==3 || argc==4) && std::string(argv[1])=="--benchmark")
        return Benchmark(std::atoi(argv[2]),argc==4 ? std::atoi(argv[3]) : 80);
    if (argc!=3) {
        std::puts("Usage: coop_missioncheck scenes.tsv results.tsv | --benchmark-handoffs actors loss_percent | --benchmark-keywords passes actors | --benchmark seconds [actors] | --benchmark-roster frames actors | --benchmark-decisions rounds actors | --benchmark-bricks frames roots | --benchmark-environment objects | --benchmark-placed objects-per-domain");
        return 2;
    }
    std::ifstream input(argv[1]);
    std::ofstream output(argv[2]);
    if (!input || !output) return 2;
    Duo pair(1900);
    pair.Start();
    std::string line;
    size_t index=0, failed=0;
    while (std::getline(input,line)) {
        const auto first=line.find('\t'), second=line.find('\t',first+1);
        if (first==std::string::npos || second==std::string::npos) return 2;
        SceneDesc scene{line.substr(first+1,second-first-1),{},{}};
        const auto identifier=line.substr(0,first);
        if (SceneDesc::ValidId(identifier)) scene.contract=identifier;
        std::istringstream names(line.substr(second+1));
        std::string brick;
        while (std::getline(names,brick,'|')) scene.bricks.push_back(brick);
        const char* reason=CheckMission(pair,scene,index);
        if (!reason) reason=CheckStreamHandoffs(scene,index);
        ++index;
        output << line.substr(0,first) << '\t' << (reason?reason:"pass") << '\n';
        if (reason) ++failed;
    }
    std::printf("descriptors=%zu failures=%zu streamed_route_handoffs_per_descriptor=2 pose_checks_per_descriptor=6 live_phase_after_handoff_per_descriptor=1 exit_orders_per_descriptor=2 clear_modes_per_order=2 late_bind_orders_per_descriptor=2 late_environment_orders_per_descriptor=2 placed_replacements_per_descriptor=2 hand_in_orders_per_descriptor=2 physical_transfer_roles_per_descriptor=2 direct_load_retirement_per_descriptor=8 switch_duplicate_stale_rebind_per_descriptor=1 guest_dialogue_and_route_rebind_per_descriptor=1 stale_dialogue_finish_per_descriptor=1 stale_child_visit_per_descriptor=1 changed_wearer_per_descriptor=1 nested_approach_thresholds_per_descriptor=2 screenplay_shortcuts_after_stream_per_descriptor=1 retained_screenplay_edges_per_descriptor=5 rejected_retired_edges_per_descriptor=1 ordered_same_tick_screenplay_starts_per_descriptor=3 anchored_live_cues_per_descriptor=2 movement_rebind_and_release_per_descriptor=1 actor_keyword_pair_rebind_per_descriptor=1 route_recovery_per_descriptor=1 coupled_call_duplicate_and_timeout_per_descriptor=1 save_hold_and_arrival_per_descriptor=1 module_schema_activation_per_descriptor=8 delayed_pair_per_descriptor=1\n",index,failed);
    return index && !failed && output.good() ? 0 : 1;
}
