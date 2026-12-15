// Standalone adapter test. The fake engine exposes pin counts and delayed bits.
// Compile with a C++23 compiler and the project's core/include path.
#include "coop/Protocol.h"
#include "coop/DeviceProjection.h"
#include "coop/ActionConflict.h"
#include "coop/UseInventory.h"
#include "coop/SceneResources.h"
#include <algorithm>
#include <cstdio>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

using DK=coop::DeviceKind;
using State=coop::MsgSceneDevice;
using R=coop::ProjectionResult;
using ZString=std::string;
enum class StoryState { Clear, Set, Unknown };
struct Meta {
    size_t m_nTypeSize=0;
    bool m_pTypeFunctions=true;
    Meta* GetTypeInfo() { return this; }
    Meta* GetTypeID(size_t size) { m_nTypeSize=size;return this; }
};
namespace Globals {
    Meta registry;
    Meta* types=&registry;
    Meta** TypeRegistry=&types;
}
template<class T> constexpr size_t ZHMTypeName=sizeof(T);
struct ZObjectRef { void Assign(Meta*,void*){} };
struct IItem {};
struct IItemBase {};
struct ZHM5Item { bool m_pOwner=false; std::string repo="local"; };
struct Node {
    StoryState bit=StoryState::Clear;
    std::vector<std::string> calls;
    coop::ObservationEpoch* clear=nullptr;
    uint64_t m_nEntityID=0;
    ZHM5Item item;
    Node* GetType(){return this;}
};
struct ZEntityRef {
    union {Node* n=nullptr; Node* m_pObj;};
    Node* operator->() const {return n;}
    template<class T> T* QueryInterface() const {return &n->item;}
    operator bool() const { return n!=nullptr; }
    void SignalInputPin(const std::string& pin,ZObjectRef={}) const {
        n->calls.push_back(pin);
        if(n->clear) n->clear->Retire();
    }
};
template<class T> struct TEntityRef : ZEntityRef {
    ZEntityRef m_entityRef;
    TEntityRef(ZEntityRef ref={}):ZEntityRef(ref),m_entityRef(ref){}
};
struct Owner47 {bool Has(bool owner) const {return owner;}};
using Entry=TEntityRef<IItemBase>;
Entry inventory[1];
struct View {Entry *begin,*end;};
View WorldItems(){return {inventory,inventory+1};}
bool ItemUsable(Entry value){return bool(value);}
struct ActorSlot {ZEntityRef m_entityRef;};
struct Handler {ActorSlot m_rActor;};
struct Actor {Handler* m_pInventoryHandler;};
namespace Globals {
    int EntityManager=1,WorldInventory=1;
    uint32_t invalid=0xffffffffu;
    auto* WorldInventory_InvalidTicket=&invalid;
}
enum class EDynamicEntityType {eDET_CharacterInventoryItem};
template<class T,class U> struct ZMemberDelegate {template<class V> ZMemberDelegate(T*,V){}};
using ZRepositoryID=std::string;
namespace Functions {
    struct Generate {template<class... A>uint64_t Call(A...){return 982;}};
    struct Request {
        unsigned count=0;
        uint32_t Call(int,const std::string&,auto,uint64_t,bool,int,ZEntityRef){++count;return 69;}
    };
    Generate generator;
    Request requester;
    auto* ZEntityManager_GenerateDynamicObjectID=&generator;
    auto* ZWorldInventory_RequestNewItem=&requester;
}
namespace coop {enum class LogLevel {Info};}
namespace CoopLog {void Fmt(auto...){}}

StoryState StoryBit(const ZEntityRef& ref) {return ref?ref.n->bit:StoryState::Unknown;}
namespace WorldScript {
    bool replay=false;
    bool Shared(){return true;}
    bool Replaying(){return replay;}
}
uint32_t GetCurrentThreadId(){return 5;}
uint64_t clockTick=100;
uint64_t GetTickCount64(){return clockTick;}
struct SdkWorld {
    struct UseGate {
        ZEntityRef prompt, action, allowed;
        uint64_t until=0, localUntil=0, nextRead=0, pendingUntil=0;
        uint32_t pendingRevision=0;
        bool committed=false, hidden=false, disabled=false;
    };
    std::unordered_map<uint64_t,UseGate> m_UseGates;
    std::unordered_map<void*,uint64_t> m_UseActions;
    bool UpdateUseGate(uint64_t key,uint64_t now);
    bool SetUseGate(uint64_t key,bool committed);
    void ReleaseUseWindows();
    bool WaitUseGate(uint64_t key,uint32_t revision);
    void DrainUseSelections(uint64_t now,bool retiring);
    struct UseModel {
        uint64_t visit,entity,source,item,fingerprint;
        uint32_t ticket;
        double asked;
        const void* slot=nullptr;
        bool ready=false;
    };
    std::vector<UseModel> m_UseModels;
    std::unordered_map<const void*,uint64_t> m_UseSlots;
    bool UseModelSlot(const ZEntityRef& ref) const;
    coop::ProjectionResult ResolveUseModel(const coop::MsgSceneDevice& state,ZEntityRef& local);
    void OnUseModelCreated(uint32_t ticket,TEntityRef<IItemBase> value);
    bool m_RouteHost=true,m_SceneClearing=false,m_Partner=true;
    coop::ObservationEpoch m_MissionEventEpoch;
    Actor* m_PartnerActor=nullptr;
    unsigned hidden=0;
    bool SetItemVisual(ZHM5Item*,ZEntityRef,bool shown,bool pickup) {
        if (shown || pickup) throw std::runtime_error("visible helper");
        ++hidden;return true;
    }
    struct Use {ZEntityRef logic,applied;uint64_t item{},token{},selectedAt{};uint32_t attempted{},clearing{};uint64_t repairDue{};bool active{},observed{};uint64_t ticket{};bool kept{};};
    struct Timed {ZEntityRef ref,feedback,full,room;uint64_t selected{},timerAttempt{},timerDue{};bool timerObserved{};};
    struct Held {uint64_t key,fingerprint;};
    struct Selection {void* slot;uint64_t at;uint8_t kind;Held captured{};uint64_t ticket{};};
    std::vector<uint64_t> m_TimedKeys;
    std::unordered_map<uint64_t,Timed> m_Devices;
    std::unordered_map<uint64_t,Use> m_Uses;
    std::unordered_map<uint64_t,Selection> m_UseSelections;
    std::unordered_map<void*,Held> m_UseInventory;
    struct TrackedItem {bool ours{};double until{};int sent{};};
    std::unordered_set<uint64_t> m_PeerHeldItems;
    std::unordered_map<uint64_t,TrackedItem> m_Items;
    coop::ItemUseClaims m_UseHolds;
    std::mutex m_DeviceMutex;
    coop::ActionConflicts m_UseConflicts;
    uint32_t m_DebitsKept=0;
    bool m_PhaseListening=true;
    void OnUseReceipt(const State& state);
    bool SuppressSecondDebit(void* helper);
    coop::ObservationEpoch m_DeviceEpoch;
    bool m_ItemKeysReady=true,m_InScene=true,available=true;
    double m_Now=0;
    int model=1;
    Node item;
    bool ItemViewLive(uint64_t g) const{return m_DeviceEpoch.Accepts(g);}
    const int* FindItem(uint64_t id,ZEntityRef& ref) {
        if(id!=800 || !available) return nullptr;
        ref={&item};return &model;
    }
    std::string ItemRepository(const int*){return "local";}
    std::string ItemRepository(const ZHM5Item* item){return item->repo;}
    static uint64_t UseFingerprint(const std::string& repo) {
        if (repo=="local") return 0x4430;
        uint64_t hash=14695981039346656037ULL;
        for (unsigned char c:repo) {
            if (c>='A' && c<='F') c+='a'-'A';
            hash=(hash^c)*1099511628211ULL;
        }
        return hash<<3;
    }
    void CollectUses(std::vector<State>&);
    R ProjectUse(const State&);
};
#include "../plugin/Src/UseModels.inl"
#include "../plugin/Src/SharedUses.inl"
#define CHECK(expr) do { if(!(expr)) throw std::runtime_error(#expr); } while(false)

int main(){
    SdkWorld w;
    w.m_DeviceEpoch.Bind();
    w.m_MissionEventEpoch.Bind();
    Node lever,timer,done,silent,apply,bit;
    w.m_Devices[10]={{&lever},{&timer},{&done},{&silent}};
    w.m_TimedKeys={10};
    State start{1,1,10,DK::TimedAction,true,0,1};
    CHECK(w.ProjectUse(start)==R::AwaitingFeedback);
    CHECK(w.ProjectUse(start)==R::AwaitingFeedback && lever.calls.size()==1 && lever.calls[0]=="TurnOn");
    CHECK(silent.calls.empty() && done.calls.empty());
    timer.bit=StoryState::Set;
    CHECK(w.ProjectUse(start)==R::Confirmed);
    auto finish=start; finish.revision=2; finish.first=3;
    CHECK(w.ProjectUse(finish)==R::AwaitingFeedback && silent.calls.size()==1);
    silent.bit=StoryState::Set;
    CHECK(w.ProjectUse(start)==R::Confirmed && lever.calls.size()==1);

    w.m_Uses[20]={{&apply},{&bit}};
    w.m_UseInventory[&w.item]={800,0x4430};
    w.m_UseSelections[20]={&w.item,clockTick,2};
    w.m_Items[800]={true};
    std::vector<State> out;
    w.CollectUses(out);
    CHECK(out.empty() && w.m_UseHolds.Contains(800));
    clockTick+=8001;
    w.CollectUses(out);
    CHECK(out.empty() && !w.m_UseHolds.Contains(800) && w.m_Items.contains(800));
    w.m_UseSelections[20]={&w.item,clockTick,2};
    bit.bit=StoryState::Set;
    w.CollectUses(out); w.CollectUses(out);
    CHECK(out.size()==1 && out[0].first==800 && out[0].second==0x4432 && w.m_Items.empty());
    w.m_UseHolds.Expire(clockTick+1999); CHECK(w.m_UseHolds.Contains(800));
    w.m_UseHolds.Expire(clockTick+2000); CHECK(!w.m_UseHolds.Contains(800));
    auto use=out[0]; use.revision=3;
    CHECK(w.ProjectUse(use)==R::Confirmed && apply.calls.empty());
    bit.bit=StoryState::Clear;
    w.CollectUses(out);
    CHECK(out.size()==2 && !out[1].active);
    w.available=false;
    CHECK(w.ProjectUse(use)==R::AwaitingBinding);
    w.available=true;
    use.second=0x4561;
    CHECK(w.ProjectUse(use)==R::Conflict && apply.calls.empty());
    use.second=0x4432;
    CHECK(w.ProjectUse(use)==R::AwaitingFeedback && apply.calls[0]=="UseItem");
    CHECK(w.ProjectUse(use)==R::AwaitingFeedback && apply.calls.size()==1);
    bit.bit=StoryState::Set;
    CHECK(w.ProjectUse(use)==R::Confirmed);
    auto reset=out[1];reset.revision=4;
    apply.clear=&w.m_DeviceEpoch;
    CHECK(w.ProjectUse(reset)==R::AwaitingBinding && apply.calls.back()=="ClearPoison");
    CHECK(w.ProjectUse(use)==R::AwaitingBinding && apply.calls.size()==2);
    SdkWorld g;
    g.m_DeviceEpoch.Bind();
    g.m_MissionEventEpoch.Bind();
    Node prompt,other,allowed,condition,action;
    prompt.bit=other.bit=allowed.bit=StoryState::Set;
    auto& gate=g.m_UseGates[120];
    gate.prompt={&prompt}; gate.allowed={&allowed};
    g.m_UseGates[121].prompt={&other};
    gate.until=clockTick+8000;
    CHECK(g.UpdateUseGate(120,clockTick) && prompt.calls.size()==1 && prompt.calls.back()=="SetFalse");
    CHECK(other.calls.empty() && allowed.calls.empty());
    prompt.bit=StoryState::Clear;
    clockTick+=8001;
    out.clear();g.CollectUses(out);
    CHECK(prompt.calls.back()=="SetTrue" && !gate.hidden && other.calls.empty());
    CHECK(g.SetUseGate(120,false) && prompt.calls.size()==2);
    prompt.bit=StoryState::Set;
    gate.until=clockTick+8000;
    CHECK(g.UpdateUseGate(120,clockTick+201));
    prompt.bit=StoryState::Clear;
    g.ReleaseUseWindows();
    CHECK(prompt.calls.size()==4 && prompt.calls.back()=="SetTrue");
    g.m_Uses[120]={{&action},{&condition}};
    auto& u=g.m_Uses.at(120);
    condition.bit=StoryState::Set;
    u.active=u.observed=true; u.item=801;u.token=0x4562;
    use.key=120;
    CHECK(g.ProjectUse(use)==R::AwaitingFeedback && action.calls.back()=="ClearPoison");
    CHECK(g.ProjectUse(use)==R::AwaitingFeedback && action.calls.size()==1);
    condition.bit=StoryState::Clear;
    g.CollectUses(out);
    CHECK(out.empty());
    CHECK(g.ProjectUse(use)==R::AwaitingFeedback && action.calls.back()=="UseItem");
    condition.bit=StoryState::Set;
    CHECK(g.ProjectUse(use)==R::Confirmed && u.item==800 && action.calls.size()==2);
    CHECK(allowed.calls.back()=="SetFalse");
    allowed.bit=StoryState::Clear;
    condition.bit=StoryState::Clear;
    g.CollectUses(out);
    CHECK(out.size()==1 && !out[0].active && allowed.calls.back()=="SetTrue");

    Node actor,hidden;
    Handler handler{{{&actor}}};Actor partner{&handler};g.m_PartnerActor=&partner;
    static constexpr const char* ids[]={
#include "../plugin/Src/UseCatalog.inl"
    };
    std::unordered_set<uint64_t> unique;
    for (auto id:ids) CHECK(unique.insert(g.UseFingerprint(id)).second);
    g.available=false;
    use.first=888;use.second=g.UseFingerprint(ids[0])|2;use.revision=91;
    CHECK(g.ProjectUse(use)==R::AwaitingEntity && Functions::requester.count==1);
    CHECK(g.ProjectUse(use)==R::AwaitingEntity && Functions::requester.count==1);
    hidden.item.repo=ids[0];hidden.m_nEntityID=982;
    inventory[0]=Entry(ZEntityRef{&hidden});
    g.OnUseModelCreated(67,inventory[0]);CHECK(!g.hidden);
    hidden.item.m_pOwner=true;
    g.OnUseModelCreated(69,inventory[0]);CHECK(!g.hidden);
    hidden.item.m_pOwner=false;
    g.OnUseModelCreated(69,inventory[0]);CHECK(g.hidden==1 && g.UseModelSlot({&hidden}));
    hidden.m_nEntityID=983;
    CHECK(!g.UseModelSlot({&hidden}) && g.ProjectUse(use)==R::Conflict);
    hidden.m_nEntityID=982;
    CHECK(g.ProjectUse(use)==R::AwaitingFeedback && action.calls.size()==3);
    condition.bit=StoryState::Set;
    CHECK(g.ProjectUse(use)==R::Confirmed && action.calls.size()==3);
    reset.key=120;reset.revision=92;
    CHECK(g.ProjectUse(reset)==R::AwaitingFeedback);
    allowed.bit=StoryState::Clear;
    condition.bit=StoryState::Clear;
    clockTick+=9000;
    out.clear();g.CollectUses(out);
    CHECK(out.empty() && !gate.committed && !u.active && allowed.calls.back()=="SetTrue");
    g.m_MissionEventEpoch.Retire();
    g.OnUseModelCreated(69,inventory[0]);CHECK(g.hidden==1);

    SdkWorld t;
    t.m_DeviceEpoch.Bind();
    Node heat,progress,complete,quiet;
    t.m_TimedKeys={1};
    t.m_Devices[1]={{&heat},{&progress},{&complete},{&quiet}};
    out.clear();progress.bit=StoryState::Set;
    t.CollectUses(out);CHECK(out.size()==1 && out.back().active);
    progress.bit=StoryState::Clear;
    t.m_RouteHost=false;t.CollectUses(out);CHECK(out.size()==1);
    t.m_RouteHost=true;t.CollectUses(out);CHECK(out.size()==2 && !out.back().active);
    progress.bit=StoryState::Set;
    t.CollectUses(out);CHECK(out.size()==3 && out.back().active);
    // A native start is asynchronous. Stream-out of any feedback bit
    // must not look like cancellation or allow a duplicate TurnOn.
    SdkWorld a;
    a.m_DeviceEpoch.Bind();
    Node run,live,end,alt,button;
    button.bit=StoryState::Set;
    a.m_TimedKeys={10};
    a.m_Devices[10]={{&run},{&live},{&end},{&alt}};
    auto& timerGate=a.m_UseGates[10];
    timerGate.prompt={&button};
    out.clear();
    CHECK(a.ProjectUse(start)==R::AwaitingFeedback && button.calls.back()=="SetFalse");
    button.bit=StoryState::Clear;
    live.bit=StoryState::Unknown;
    clockTick+=500;
    a.CollectUses(out);
    CHECK(a.ProjectUse(start)==R::AwaitingFeedback && run.calls.size()==1);
    CHECK(timerGate.hidden && timerGate.pendingUntil && out.empty());
    live.bit=StoryState::Set;
    a.CollectUses(out);
    CHECK(timerGate.committed && !timerGate.pendingUntil && out.empty());
    auto halt=start;halt.revision=2;halt.active=false;halt.first=0;
    end.bit=StoryState::Unknown;
    CHECK(a.ProjectUse(halt)==R::AwaitingFeedback && live.calls.empty());
    end.bit=StoryState::Clear;
    CHECK(a.ProjectUse(halt)==R::AwaitingFeedback && timerGate.committed);
    live.bit=StoryState::Clear;
    a.CollectUses(out);
    CHECK(!timerGate.committed && !timerGate.hidden && button.calls.back()=="SetTrue" && out.empty());
    auto again=start;again.revision=3;
    button.bit=StoryState::Set;
    CHECK(a.ProjectUse(again)==R::AwaitingFeedback);
    button.bit=StoryState::Clear;
    clockTick+=8100;a.CollectUses(out);
    CHECK(!timerGate.hidden && !timerGate.committed && run.calls.size()==2);
    CHECK(a.ProjectUse(again)==R::AwaitingFeedback && !timerGate.hidden && run.calls.size()==2);

    // Independent prompt lease until the effect bit becomes visible.
    SdkWorld b;
    b.m_DeviceEpoch.Bind();
    Node target,flag,visible,canUse;
    visible.bit=canUse.bit=StoryState::Set;
    b.m_Uses[20]={{&target},{&flag}};
    auto& pending=b.m_UseGates[20];
    pending.prompt={&visible};pending.allowed={&canUse};
    State effect{1,1,20,DK::AppliedItem,true,0,800,0x4432};
    CHECK(b.ProjectUse(effect)==R::AwaitingFeedback);
    CHECK(visible.calls.back()=="SetFalse" && canUse.calls.empty());
    const auto deadline=pending.pendingUntil;
    visible.bit=StoryState::Clear;
    clockTick+=450;
    pending.until=0;
    CHECK(b.ProjectUse(effect)==R::AwaitingFeedback && pending.pendingUntil==deadline);
    CHECK(pending.hidden && target.calls.size()==1 && canUse.calls.empty());
    flag.bit=StoryState::Set;
    b.CollectUses(out);
    CHECK(pending.committed && pending.hidden && !pending.pendingUntil && out.empty());
    CHECK(canUse.calls.back()=="SetFalse");
    canUse.bit=StoryState::Clear;
    flag.bit=StoryState::Clear;
    b.CollectUses(out);
    CHECK(!pending.committed && visible.calls.back()=="SetTrue" && out.size()==1);
    CHECK(canUse.calls.back()=="SetTrue");
    visible.bit=canUse.bit=StoryState::Set;
    CHECK(b.WaitUseGate(20,7));
    visible.bit=StoryState::Clear;
    clockTick+=8100;
    CHECK(b.WaitUseGate(20,7) && !pending.hidden && !pending.pendingUntil);
    CHECK(b.WaitUseGate(20,8) && pending.pendingUntil>clockTick);
    b.ReleaseUseWindows();
    CHECK(!pending.pendingUntil);

    // Retire hook writers before indexing. A reused inventory slot
    // cannot substitute the newer item for the selected one.
    SdkWorld r;
    r.m_DeviceEpoch.Bind();
    const auto epoch=r.m_DeviceEpoch.Capture();
    r.m_Uses[20]={{&target},{&flag}};
    r.m_UseInventory[&r.item]={818,0x5670};
    r.m_UseSelections[20]={&r.item,clockTick-1000,2,{800,0x4430}};
    r.m_UseSelections[33]={&r.item,clockTick,2};
    r.DrainUseSelections(clockTick,true);
    CHECK(!r.m_DeviceEpoch.Accepts(epoch) && r.m_UseSelections.empty());
    CHECK(r.m_Uses.at(20).item==800 && r.m_Uses.at(20).token==0x4432);
    r.m_UseHolds.Expire(clockTick+6999);
    CHECK(!r.m_UseHolds.Contains(818) && r.m_UseHolds.Contains(800));
    r.m_DeviceEpoch.Bind();
    r.m_UseInventory.clear();
    flag.bit=StoryState::Set;
    out.clear();r.CollectUses(out);
    CHECK(out.size()==1 && out.front().first==800 && out.front().second==0x4432);
    SdkWorld concurrent;
    concurrent.m_DeviceEpoch.Bind();
    Node normal,helper,child,alternate,drink,applied;
    concurrent.m_UseConflicts.Bind(20,&normal,&helper,&child);
    concurrent.m_Uses[20]={{&drink},{&applied}};
    auto& localUse=concurrent.m_Uses.at(20);
    const auto revision=effect.revision;
    auto* conflict=concurrent.m_UseConflicts.Find(20,&normal);
    CHECK(conflict && !concurrent.m_UseConflicts.Find(20,&alternate));
    conflict->Start(clockTick);
    const auto attempt=concurrent.m_UseConflicts.Observe(20,&normal,809,clockTick);
    concurrent.m_UseSelections[20]={&concurrent.item,clockTick,2,{809,0x4560},attempt};
    concurrent.m_Items[809]={true};
    concurrent.OnUseReceipt(effect);
    CHECK(conflict->Defer(revision,800,clockTick));
    CHECK(concurrent.ProjectUse(effect)==R::AwaitingFeedback && drink.calls.empty());
    applied.bit=StoryState::Set;
    out.clear();
    concurrent.CollectUses(out);
    CHECK(out.empty() && concurrent.m_Items.contains(809) && localUse.item==809);
    CHECK(!concurrent.SuppressSecondDebit(&helper));
    conflict->Complete(5,clockTick);
    WorldScript::replay=true;
    CHECK(!concurrent.SuppressSecondDebit(&helper));
    WorldScript::replay=false;
    CHECK(!concurrent.SuppressSecondDebit(&alternate));
    CHECK(concurrent.SuppressSecondDebit(&child));
    CHECK(!concurrent.SuppressSecondDebit(&helper) && concurrent.m_DebitsKept==1);
    CHECK(concurrent.ProjectUse(effect)==R::AwaitingFeedback && drink.calls.back()=="ClearPoison");
    applied.bit=StoryState::Clear;
    CHECK(concurrent.ProjectUse(effect)==R::AwaitingFeedback && drink.calls.back()=="UseItem");
    applied.bit=StoryState::Set;
    CHECK(concurrent.ProjectUse(effect)==R::Confirmed && localUse.item==800);
    CHECK(concurrent.m_Items.contains(809) && drink.calls.size()==2);
    CHECK(concurrent.m_UseHolds.Contains(809));
    concurrent.m_UseHolds.ObserveOwned(809);
    CHECK(!concurrent.m_UseHolds.Contains(809) && concurrent.m_Items.at(809).ours);
    // Reverse the order. The effect bit was set and the local sender
    // stopped tracking the item before the host decision arrived.
    for (int scenario=0;scenario<4;++scenario) {
        SdkWorld sender;
        sender.m_DeviceEpoch.Bind();
        sender.m_UseConflicts.Bind(20,&normal,&helper,&child);
        sender.m_Uses[20]={{&drink},{&applied}};
        auto* own=sender.m_UseConflicts.Find(20,&normal);
        own->Start(clockTick);
        auto pick=sender.m_UseConflicts.Observe(20,&normal,809,clockTick);
        sender.m_UseSelections[20]={&sender.item,clockTick,2,{809,0x4560},pick};
        sender.m_Items[809]={true};
        applied.bit=StoryState::Set;
        out.clear();
        if (scenario!=3) {
            sender.CollectUses(out);
            CHECK(out.size()==1 && out.back().first==809 && sender.m_Items.empty());
        }
        sender.OnUseReceipt(effect);
        own->Complete(5,clockTick);
        CHECK(sender.SuppressSecondDebit(&child));
        if (scenario==1) sender.m_PeerHeldItems.insert(809);
        if (scenario==2) sender.m_Items[809]={false,22.};
        sender.DrainUseSelections(clockTick,true);
        sender.m_UseConflicts.Clear();
        CHECK(sender.m_Uses.at(20).kept);
        sender.m_DeviceEpoch.Bind();
        out.clear(); sender.CollectUses(out);
        CHECK(out.empty());
        if (scenario==1) CHECK(sender.m_Items.empty());
        else if (scenario==2) CHECK(!sender.m_Items.at(809).ours && sender.m_Items.at(809).until==22.);
        else CHECK(sender.m_Items.at(809).ours);
        sender.m_UseHolds.Expire(clockTick+250);
        CHECK(!sender.m_UseHolds.Contains(809));
    }
    std::puts("PASS receipt before or after local publication, retained inventory, peer precedence, later drop and reindex");
    // Expiration, retirement and a second action cannot inherit the veto.
    conflict->Start(clockTick);
    conflict->Select(809,clockTick);
    concurrent.OnUseReceipt(effect);
    conflict->Complete(5,clockTick);
    concurrent.m_DeviceEpoch.Retire();
    CHECK(!concurrent.SuppressSecondDebit(&helper));
    concurrent.m_UseConflicts.Clear();
    CHECK(!concurrent.m_UseConflicts.Find(20));
    std::puts("PASS contested selection, deferred application, alternate, replay, one inventory debit veto, correction and retirement");
    std::puts("PASS unknown timer, late native acknowledgement, deferred prompt, lease expiry, selection identity and reindex");
    std::puts("PASS prompt lease, cancellation, separate slots, correction, missing model, catalog, ticket retirement, reused slot, timer interrupt and restart");
    std::puts("PASS shared adapter, timer start and finish, delayed feedback, cancellation, single use, missing item, wrong item, duplicate, clear during callback");
}
