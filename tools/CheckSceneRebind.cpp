// Offline test of the production RefreshSceneIndex function. Minimal value
// types stand in for the SDK. It does not open a game, script or network port.
#include "coop/ActionConflict.h"
#include "coop/HandInAccess.h"
#include "coop/UseInventory.h"
#include "coop/SceneResources.h"
#include "coop/ScreenplaySignals.h"
#include "coop/VariationSelection.h"
#include "coop/Log.h"
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_set>
#include <stdexcept>
using namespace coop::story;
using S=ScreenplaySignal;
template<class T> using Map=std::unordered_map<uint64_t,T>;
template<class T> using Slots=std::unordered_map<void*,T>;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(0)
static uint64_t ticks=1000;
static uint64_t GetTickCount64() {return ticks;}
namespace CoopLog { template<class... T> void Fmt(T...) {} }
struct Ref {void* m_pObj=nullptr;};
struct SdkWorld {
    struct Member {Ref native,script;};
    struct Controller {
        Ref native,teamGate,localGate;
        uint64_t parentController{},parentState{},published{},profession{},finishedDialogue{},choiceWear{};
        uint32_t publishedVisit{},choiceRevision{};
        double choiceUntil{};
        bool interactive{};
        std::vector<uint64_t> members;
        BranchDelivery selection;
    };
    struct PhaseGroup {
        struct Entry {uint64_t key;void* emitter;Ref relay,pending,poll,target,notice;bool terminal{};};
        uint64_t controller{},branch{},screen{},terminalTarget{},terminalMember{};
        Ref mode,done,running,performer;
        std::vector<Entry> entries,effects;
        PhaseReceipt receipt;
        int armedVisit{},maskedVisit{},playback{},live{},restore{},nativeStart{};
    };
    struct ApproachGate {
        uint64_t controller{},branch{},positive{},negative{};
        Ref nativeMode,peerValue,poll,yes,no,localGate,result;
        int receipt{},applied{};
    };
    struct Button {Ref native,helper,flag,actor; DialoguePress use;uint32_t startRevision{};};
    struct Choice {uint64_t conversation,branch,controller;void* source;bool button;bool operator==(const Choice&) const=default;};
    struct TalkSignal {size_t edge; bool native,flag;};
    struct ChoiceSignal {size_t edge;uint32_t pin;};
    struct Pair {CoupledRoute route;uint64_t setter,nextSetter;CoupledReceipt receipt;};
    struct Signal {void* object;uint32_t pin;uint64_t source;bool operator==(const Signal&) const=default;};
    struct Layout {bool invalid{};std::vector<uint64_t> members,outputs;};
    struct DevicePin {void* object;uint32_t pin;bool input;uint64_t time;};
    struct Use {Ref logic,applied,normal,alternate,consumer,interactions,mechanics;
        uint64_t active{},observed{},attempted{},clearing{},repairDue{},item{},token{},selectedAt{},ticket{},kept{};};
    struct Gate {Ref prompt,action,allowed;bool hidden{},disabled{};uint64_t until{};};
    struct Give {Ref permission,source;coop::HandInGuid item;Ref consumer{};};
    struct Source {uint64_t key;};
    Map<Give> m_GiveActions;
    Slots<Source> m_GiveSources;
    coop::HandInTransfers m_HandInSelections;
    coop::ItemUseClaims m_UseHolds;
    struct Conversation {int hero{},remoteUntil{},localPlayerLineUntil{},startRevision{};uint64_t choiceController{};std::vector<uint64_t> lines;uint64_t recipientGate{};};
    // Compilation-only fields of unrelated systems. No game API is simulated.
    enum class DK { TimedAction, HandIn };
    struct Device {
        Ref ref,nonempty,full,room,fullValue,occupiedValue,feedback,linked;
        DK kind{};
        bool handInResult{};
        coop::HandInFeedback transfer;
        int capacity{},story{},storageStamp{},timerAttempt{},timerObserved{},timerDue{},delivery{},repairAt{},resetSeen{},
            lastPulse{},lastPulseAt{},active{},occupied{},known{},compromised{},masked{},candidateAt{},candidatePos{},faction{},safe{};
        uint64_t selected{},candidate{};
    };
    struct Other {
        Ref controller,proxy,role,object,wrapper,mode,actor,relay,mark,target,ref,zone,action,mesh,attachment,script,flag;
        const char* label="";
        uint64_t actorKey{},key{},token{},brick{},spot{};
        VariationSample::Marker marker;
        int published{},wanted{},delivery{},appliedInstance{},observed{},observedKey{},known{},open{},masked{},
            rest{},local{},seen{},attached{},moved{},visible{},last{},playing{};
        std::vector<Other> entries,bindings;
        struct Activity {uint64_t object;} activity;
    };
    struct Activity {struct {uint64_t object;} action;};
    struct Refuge {template<class F> void Retain(F) {}} m_RefugeChoices;
    struct Bricks {bool Retired() const {return true;}} m_SceneBricks;
    Map<Other> m_KeywordGroups,m_Variations,m_Endings,m_Doors,m_BlendSpots,m_BlendProps,m_Phones,m_Lines,
               m_DialogueFlags,m_ScriptRefs,m_NearItems,m_Speaking,m_DoorQuietUntil;
    Other m_BlendPeer;
    Map<Activity> m_NpcActivities;
    struct Claim { uint64_t id; };
    std::vector<Claim> m_DialogueClaims;
    uint64_t m_BlendOwn{},m_BlendLocked{},m_LocalPhone{},m_PeerPhone{},m_VisitKey{},m_Visit{};
    Ref m_VisitFlag;
    bool m_BlendYield{},m_InScene=true,m_SceneClearing{},m_DoorsFound{},m_ItemKeysReady{},m_RouteHost{},m_PhaseListening=true;
    std::atomic<bool> m_SwitchListening{};
    double m_Now=1.;
    unsigned m_DebitsKept=0;
    coop::ObservationEpoch m_DeviceEpoch;
    std::mutex m_DeviceMutex;
    coop::ActionConflicts m_UseConflicts;
    ScreenplaySignals m_PhaseSignals;
    Map<uint64_t> m_KeyBricks;
    Map<SwitchReceipt> m_SwitchInputs;
    Map<Layout> m_SwitchLayouts;
    std::vector<Choice> m_ChoiceEdges;
    Map<Button> m_TalkButtons;
    Slots<TalkSignal> m_TalkSignals;
    Slots<ChoiceSignal> m_ChoiceSources;
    Map<Pair> m_Coupled;
    std::vector<Signal> m_CoupledSignals;
    Map<Ref> m_RouteSetters;
    Slots<uint64_t> m_UseActions,m_DeviceWatch;
    std::vector<DevicePin> m_DevicePins;
    Map<PhaseGroup> m_ActPhases;
    Map<ApproachGate> m_Approaches;
    Map<Controller> m_StateControllers;
    Map<Member> m_StateMembers;
    Map<Device> m_Devices;
    Map<Use> m_Uses;
    Map<Gate> m_UseGates;
    Map<Conversation> m_Conversations;
    enum class Change { Neighbour, Parent, Emitter, Actor, Consumer, EndScene, Switch, PairSetter, Gate, Helper, Recipient, Permission, Ambiguous, Availability, GiveConsumer };
    Change change=Change::Neighbour;
    int node[100]{};
    void DrainUseSelections(uint64_t,bool retiring) {CHECK(retiring);m_DeviceEpoch.Retire();}
    void ClearDevices(bool scene) {
        CHECK(!scene);
        m_DeviceEpoch.Retire();m_UseConflicts.Clear();m_SwitchListening=false;
        m_PhaseSignals={};
    }
    void UpdateRefugeMasks() {CHECK(m_DeviceEpoch.Accepts(m_DeviceEpoch.Capture()));}
    void RefreshSceneIndex();
    void BuildSceneIndex(bool refreshing) {
        CHECK(!(m_DeviceEpoch.Capture()&1));
        if (change==Change::EndScene) {m_SceneClearing=true;m_DeviceEpoch.Retire();return;}
        m_DoorsFound=true;
        for (auto k:{1,2,3,10,11,12,20,21,30,31,40,50,60,70,71,72,73,74,81,91,92})
            m_KeyBricks[k]=change==Change::Parent && k==1 ? 2 : 1;
        m_KeyBricks[93]=1;
        auto& variation=m_Variations[93];
        variation.actor={node+(change==Change::Actor ? 95 : 94)};
        variation.mode={node+96};
        variation.entries.emplace_back().mark={node+(change==Change::Emitter ? 98 : 97)};
        auto& root=m_StateControllers[1]; root.members={2,3};
        auto& child=m_StateControllers[10]; child.members={11,12};child.parentController=1;child.parentState=2;
        auto& side=m_StateControllers[20]; side.members={21};side.interactive=true;
        for (auto k:{2,3,11,12,21}) m_StateMembers[k].native={node+k};
        m_SwitchLayouts[20].outputs={change==Change::Switch ? 9ull : 8ull};
        m_SwitchInputs[20]={};
        auto& g=m_ActPhases[30]; g.controller=10;g.branch=11;
        void* emitter=node+(change==Change::Emitter ? 32 : 31);
        g.entries.push_back({31,emitter});
        m_PhaseSignals.Bind(emitter,{S::Start,30,31});
        m_PhaseSignals.Bind(node+21,{S::Member,20,21});
        m_PhaseSignals.Reset(m_RouteHost,true);
        m_ChoiceEdges={{40,12,10,node+40,true}};
        auto& b=m_TalkButtons[40];b.actor={node+(change==Change::Actor ? 45 : 44)};b.native={node+40};
        m_TalkSignals[node+40]={0,true,false};
        auto& u=m_Uses[50];u.normal={node+51};u.consumer={node+(change==Change::Consumer ? 54 : 52)};
        m_UseGates[50].prompt={node+(change==Change::Gate ? 56 : 55)};
        m_UseConflicts.Bind(50,node+51,u.consumer.m_pObj,node+(change==Change::Helper?57:53));
        auto& give=m_GiveActions[81];
        give.consumer={node+(change==Change::GiveConsumer?90:89)};
        give.source={node+(change==Change::Recipient?85:82)};
        give.permission={node+(change==Change::Permission?86:83)};
        m_GiveSources[give.source.m_pObj].key=change==Change::Ambiguous?0:81;
        auto& response=m_Conversations[91];
        response.lines={92};
        response.recipientGate=81;
        m_Lines[92].ref={node+32};
        auto& d=m_Devices[81];
        d.kind=DK::HandIn;
        d.ref={node+(change==Change::Availability?87:84)};
        m_UseActions[node+51]=50;
        m_Coupled[60]={{60,20,21,22,1,3,2,10,11,12},70,71,{}};
        m_CoupledSignals={{node+60,1,60}};
        m_RouteSetters[70]={node+70};m_RouteSetters[71]={node+(change==Change::PairSetter ? 75 : 71)};
        for (auto k:{40,51,60,80}) m_DeviceWatch[node+k]=1;
        if (!refreshing) m_DeviceEpoch.Bind();
    }
};
static bool operator!=(Ref a,Ref b) {return a.m_pObj!=b.m_pObj;}
#include "../plugin/Src/SceneRebind.inl"

static void test(SdkWorld::Change change,bool host) {
    using C=SdkWorld::Change;
    SdkWorld w;
    w.m_RouteHost=host;
    w.BuildSceneIndex(false);
    const auto old=w.m_DeviceEpoch.Capture();
    w.m_StateControllers[1].selection.Select(2,1,1.);
    auto& child=w.m_StateControllers[10];
    child.selection.Select(11,2,1.);
    child.finishedDialogue=40; child.choiceRevision=2; child.choiceUntil=2.5;
    w.m_TalkButtons[40].startRevision=2;
    w.m_TalkButtons[40].use.Begin(990,true);
    w.m_TalkButtons[40].use.Finish(995,true);
    w.m_StateControllers[20].selection.Select(21,3,1.);
    w.m_SwitchInputs[20].Arm(21,3);
    w.m_SwitchInputs[20].Observe({80,21,22,false},990);
    w.m_Coupled[60].receipt.Finish(.8,3,4);
    w.m_ActPhases[30].armedVisit=2;
    w.m_ActPhases[30].nativeStart=host ? 8 : 0;
    w.m_Variations.at(93).marker={42,99};
    if (!host) w.m_PhaseSignals.Expect(w.node+31,8);
    w.m_PhaseSignals.Observe(w.node+31,S::Start);
    w.m_PhaseSignals.Observe(w.node+21,S::Member);
    auto* a=w.m_UseConflicts.Find(50);
    CHECK(a);
    a->Start(940);
    w.m_UseConflicts.Observe(50,w.node+51,500,950);
    a->Accept(501,3,970);
    for (int id:{40,51,60,80}) w.m_DevicePins.push_back({w.node+id,1,false,980});
    w.m_GiveActions.at(81).item={88,99};
    CHECK(w.m_HandInSelections.Select(81,w.node+88,{600,1,{88,99},true,false},true,970));
    auto& gate=w.m_UseGates.at(50);
    gate.hidden=true;
    gate.until=1234;
    w.m_UseHolds.Reserve(500,50,5,1200);
    w.m_UseHolds.Reserve(600,50,6,1200);
    w.m_UseHolds.Publish(600,50,6,true,970);
    w.m_Conversations.at(91).remoteUntil=121;
    w.m_Lines.at(92).last=105;
    w.change=change;
    w.RefreshSceneIndex();
    CHECK(!w.m_DeviceEpoch.Accepts(old));
    if (change==C::EndScene) {
        CHECK(!w.m_DeviceEpoch.Accepts(w.m_DeviceEpoch.Capture()));
        return;
    }
    CHECK(w.m_DeviceEpoch.Accepts(w.m_DeviceEpoch.Capture()));
    const bool phase=change!=C::Parent && change!=C::Emitter;
    const bool talk=change!=C::Parent && change!=C::Actor;
    const bool call=change!=C::Parent && change!=C::PairSetter;
    const bool action=change!=C::Consumer && change!=C::Gate && change!=C::Helper;
    const bool transfer=change!=C::GiveConsumer && change!=C::Recipient && change!=C::Permission && change!=C::Ambiguous && change!=C::Availability;
    CHECK((w.m_Conversations.at(91).remoteUntil==121)==transfer);
    CHECK((w.m_Lines.at(92).last==105)==transfer);
    CHECK(w.m_HandInSelections.Moving(w.node+88,{600,1,{88,99},false,true},1001)==transfer);
    CHECK(w.m_UseGates.at(50).hidden==(change!=C::Gate));
    CHECK(w.m_UseGates.at(50).until==(action?1234:0));
    CHECK(w.m_UseHolds.Contains(500)==action);
    CHECK(w.m_UseHolds.Contains(600));
    CHECK(w.m_DevicePins.size()==unsigned(talk)+unsigned(call)+unsigned(action));
    CHECK(bool(w.m_StateControllers.at(10).selection.revision)==(change!=C::Parent));
    CHECK(bool(w.m_ActPhases.at(30).armedVisit)==phase);
    CHECK(w.m_ActPhases.at(30).nativeStart==(phase && host ? 8 : 0));
    CHECK((w.m_Variations.at(93).marker.previous==42)==(change!=C::Actor && change!=C::Emitter));
    CHECK(!w.m_Variations.at(93).marker.current);
    CHECK(w.m_TalkButtons.at(40).use.Finish(1001,false)==talk);
    CHECK(bool(w.m_StateControllers.at(10).finishedDialogue)==(talk && !host));
    CHECK(w.m_SwitchInputs.at(20).Consume(3,22,1001)==(!host && change!=C::Switch));
    CHECK(w.m_Coupled.at(60).receipt.TakeDone(1.,3,4,true)==call);
    auto* resumed=w.m_UseConflicts.Find(50);
    CHECK(resumed);
    resumed->Complete(1,1010);
    CHECK(w.m_UseConflicts.Skip(w.node+53,1,1010)==action);
    CHECK(!w.m_UseConflicts.Skip(w.node+53,1,1010));
    std::vector<ScreenplayEdge> batch;
    CHECK(w.m_PhaseSignals.Drain(batch));
    if (host) {
        CHECK(batch.size()==1+unsigned(phase) && batch.back().entry==21);
        if (phase) CHECK(batch.front().entry==31);
    } else {
        CHECK(batch.empty());
        CHECK(w.m_PhaseSignals.Accepted(w.node+31,8)==phase);
    }
}
int main() {
    using C=SdkWorld::Change;
    try {
        for (auto change:{C::Neighbour,C::Parent,C::Emitter,C::Actor,C::Consumer,C::EndScene,C::Switch,C::PairSetter,C::Gate,
                          C::Helper,C::Recipient,C::Permission,C::Ambiguous,C::Availability,C::GiveConsumer})
            for (bool host:{false,true}) test(change,host);
    } catch (const std::exception& e) {
        std::fprintf(stderr,"FAIL %s\n",e.what());return 1;
    }
    std::puts("PASS 30 RefreshSceneIndex scenarios, two roles, unrelated unload, parent, emitter, actor, helper, clear, switch, paired setter, gate, child, recipient, permission, ambiguous source, availability and give consumer");
}