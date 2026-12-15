// Run the production hand-in adapter against typed stand-ins, without a game.
// The bit, item owner and ItemUsed values are inputs, not inferred outcomes.
#include "coop/HandInAccess.h"
#include "coop/ActionConflict.h"
#include "coop/SceneResources.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <functional>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
static uint64_t ticks=100;
static uint64_t GetTickCount64() {return ticks;}
struct WorldScript {
    static inline bool replay=false,shared=true;
    static bool Replaying(){return replay;}
    static bool Shared(){return shared;}
};
struct Guid {uint64_t m_nHigh=2,m_nLow=3;};
struct Descriptor {Guid m_ItemID,m_RepositoryId;};
struct ZSubaction {
    struct Requirement {
        Descriptor* m_pInterfaceRef=nullptr;
        operator bool() const {return m_pInterfaceRef!=nullptr;}
    } m_RequiredItem;
};
using ZString=std::string;
enum class StoryState {Unknown,Clear,Set};
struct ZEntityType {
    ZSubaction action;
    StoryState bit=StoryState::Set;
    coop::ObservationEpoch* interrupt=nullptr;
    int writes=0;
};
struct ZEntityBlueprintFactoryBase {};
struct ZEntityRef {
    ZEntityType** m_pObj=nullptr;
    operator bool() const {return m_pObj!=nullptr;}
    template<class T> T* QueryInterface() const {return &(*m_pObj)->action;}
    void SignalInputPin(const std::string& pin) const {
        auto& current=**m_pObj;
        ++current.writes;
        current.bit=pin=="SetTrue"?StoryState::Set:StoryState::Clear;
        if (current.interrupt) current.interrupt->Retire();
    }
};
static StoryState StoryBit(const ZEntityRef& ref){return (*ref.m_pObj)->bit;}
struct IItem {};
template<class T> struct TEntityRef {ZEntityRef m_entityRef;T* ptr;};
struct ZObjectRef {
    const char* pszTypeName;
    size_t m_nTypeSize;
    const void* data;
    auto GetTypeID() const {return this;}
    auto GetTypeInfo() const {return this;}
    auto GetData() const {return data;}
};
struct ZHM5Item {ZEntityRef m_pOwner,m_rSpawner;Descriptor* m_pItemConfigDescriptor;};
struct SdkWorld {
    coop::ObservationEpoch m_DeviceEpoch;
    std::mutex m_DeviceMutex;
    bool m_InScene=true,m_SceneClearing=false,m_PhaseListening=true;
    coop::ActionConflicts m_UseConflicts;
    struct Held {uint64_t key=0;};
    struct Pending {void* slot;uint64_t at;uint8_t kind;Held captured{};uint64_t ticket=0;};
    std::map<void*,uint64_t> m_UseSources;
    std::map<void*,Held> m_UseInventory;
    std::map<uint64_t,Pending> m_UseSelections;
    struct Placement {uint64_t id=9;} placement;
    auto PlacementOf(const ZEntityRef&,const ZHM5Item&) const {return placement;}
    uint64_t ItemKeyOf(const ZEntityRef&) const {return placement.id;}
    struct Placed {
        struct Items {
            uint64_t instance=101;
            bool ambiguous=false;
            uint64_t Instance(uint64_t) const {return instance;}
            bool Ambiguous(uint64_t) const {return ambiguous;}
        } items;
    } m_Placed;
    std::unordered_set<void*> m_CopyByItem;
    struct Access {
        std::vector<int> records;
        bool Replica(bool,bool) const {return true;}
    } m_Access;
    bool ItemRepository(const ZHM5Item*) const {return true;}
    using ItemGuid=coop::HandInGuid;
    using HandInItem=coop::HandInItem;
    struct GiveAction { ZEntityRef permission,source; ItemGuid item; int lastPermit=-1; ZEntityRef consumer{}; };
    struct HandInSource { uint64_t key; ItemGuid item; bool permitted=false; };
    std::map<uint64_t,GiveAction> m_GiveActions;
    std::set<ItemGuid> m_HandInPlacedTypes;
    std::unordered_map<void*,HandInSource> m_GiveSources;
    std::unordered_map<void*,uint64_t> m_GiveConsumers;
    void ObserveGiveInput(void* helper,const ZObjectRef* assignment);
    coop::HandInTransfers::Inventory m_HandInInventory;
    coop::HandInTransfers m_HandInSelections;
    struct GiveInventory {bool placed=false,mirrored=false,other=false;std::vector<uint64_t> held;};
    struct HandInScan {std::map<ItemGuid,GiveInventory> groups;coop::HandInTransfers::Inventory physical;std::unordered_set<void*> watched;};
    std::map<ItemGuid,GiveInventory> m_GiveInventory;
    bool m_NewGiveInventory=false,m_HandInOfflineReset=false,m_HandInSession=false;
    void IndexGiveAction(ZEntityType**,ZEntityBlueprintFactoryBase*,uint64_t);
    void PrepareGiveInventory(HandInScan&);
    void SampleGiveItem(HandInScan&,GiveInventory&,const ZEntityRef&,const ZHM5Item&,bool) const;
    void PublishGiveInventory(HandInScan,uint64_t);
    void ObserveHandInSelection(void*,const ZObjectRef&);
    void UpdateHandInAccess(const std::function<uint32_t(uint64_t)>&);
    void ResetHandInAccess();

    ZEntityType nodes[7];
    ZEntityType* slot[7];
    Descriptor descriptor;
    ZEntityBlueprintFactoryBase factory;
    unsigned alias=0;
    ZEntityRef AudioChild(ZEntityRef root,uint64_t id,ZEntityBlueprintFactoryBase* bp,
                          ZEntityBlueprintFactoryBase** next=nullptr) {
        constexpr uint64_t path[]={0x996B9A0ECC3397AEull,0x612734C54B707F46ull,
                                   0x94EFBDB3D72B0FB9ull,0x8D3F75D05C8A615Bull};
        if (id==0xc470003600000001ull) return {slot+1};
        if (id==0x6C410044EF6FD2CAull) return {slot+6};
        CHECK(next && bp==&factory && alias<4 && path[alias]==id);
        ++alias;
        *next=bp;
        return root;
    }
    SdkWorld() {
        for (int i=0;i<7;++i) slot[i]=nodes+i;
        nodes[0].action.m_RequiredItem={&descriptor};
        IndexGiveAction(slot,&factory,1);
        CHECK(alias==4 && m_GiveActions.at(1).source.m_pObj==slot);
        m_GiveSources.emplace(slot,HandInSource{1,{}});
        CHECK(m_GiveActions.at(1).consumer.m_pObj==slot+6);
        m_GiveConsumers.emplace(slot+6,1);
        m_DeviceEpoch.Bind();
    }
    bool scan(int owner,bool granted) {
        const auto generation=m_DeviceEpoch.Capture();
        HandInScan view;
        PrepareGiveInventory(view);
        ZEntityRef ref{slot+2};
        ZHM5Item item{{owner?slot+owner:nullptr},{slot+5},&descriptor};
        auto it=view.groups.find({2,3});
        if (owner>=0 && it!=view.groups.end()) {
            if (view.watched.contains(ref.m_pObj)) view.physical.try_emplace(ref.m_pObj);
            SampleGiveItem(view,it->second,ref,item,owner==3);
        }
        auto p=view.physical.find(slot+2);
        const bool suppressed=p!=view.physical.end() && m_HandInSelections.Moving(slot+2,p->second,ticks);
        PublishGiveInventory(std::move(view),generation);
        UpdateHandInAccess([&](uint64_t id){return granted && id==9;});
        return suppressed;
    }
    void bind(void* target,int index=2) {
        TEntityRef<IItem> data{{slot+index},nullptr};
        const ZObjectRef assignment{"TEntityRef<IItem>",sizeof(data),&data};
        ObserveGiveInput(target,&assignment);
    }
    void select() {
        TEntityRef<IItem> data{{slot+2},nullptr};
        ObserveHandInSelection(slot,{"TEntityRef<IItem>",sizeof(data),&data});
    }
};
#include "../plugin/Src/HandInAccess.inl"

static void test() {
    SdkWorld w;
    const auto count=[&]{return w.m_HandInSelections.Count();};
    // Distinguish the typed assignment from the later debit, then wait
    // for the original instance to leave and the stock result to arrive.
    auto give=w.slot+6;
    auto& transfers=w.m_HandInSelections;
    w.scan(3,true); w.select(); w.bind(give);
    w.ObserveGiveInput(w.slot+5,nullptr);
    w.scan(4,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give,4); w.ObserveGiveInput(give,nullptr);
    w.scan(4,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give);
    WorldScript::replay=true; w.ObserveGiveInput(give,nullptr); WorldScript::replay=false;
    w.scan(4,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.scan(3,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    CHECK(w.scan(0,true));
    w.scan(4,true);
    CHECK(!transfers.Result(1,false,false,ticks).first);
    auto evidence=transfers.Result(1,true,false,ticks);
    CHECK(evidence.first==9 && evidence.second==1);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.scan(4,true); transfers.Result(1,false,true,ticks);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.UpdateHandInAccess([](uint64_t){return 87u;});
    w.scan(4,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    ++w.m_Placed.items.instance; w.scan(4,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.placement.id=0; // the original address now holds an unrelated object
    w.scan(0,true);
    CHECK(!count());
    w.placement.id=9;
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.m_Placed.items.ambiguous=true;
    w.scan(-1,true);
    CHECK(!count());
    w.m_Placed.items.ambiguous=false;
    w.scan(3,true); w.select(); w.bind(give); w.ObserveGiveInput(give,nullptr);
    w.scan(-1,true);
    CHECK(!transfers.Result(1,true,false,ticks).first);
    ticks+=150;
    w.scan(-1,true);
    CHECK(transfers.Result(1,true,false,ticks).first==9);
    w.placement.id=9;
    w.scan(3,false);
    w.select();
    CHECK(count()==0 && w.nodes[1].bit==StoryState::Clear);
    w.scan(3,true);
    CHECK(w.nodes[1].bit==StoryState::Set);
    ZEntityRef ref{w.slot+2};
    w.ObserveHandInSelection(w.slot,{"Unrelated",sizeof(ref),&ref});
    w.ObserveHandInSelection(w.slot,{"ZEntityRef",sizeof(ref)-1,&ref});
    WorldScript::replay=true; w.select(); WorldScript::replay=false;
    WorldScript::shared=false; w.select(); WorldScript::shared=true;
    CHECK(!count());
    w.ObserveHandInSelection(w.slot,{"ZEntityRef",sizeof(ref),&ref});
    CHECK(count()==1);
    CHECK(w.scan(0,true)); // temporary empty owner
    CHECK(!w.scan(4,true) && !count()); // actor inventory
    w.scan(3,true); w.select();
    CHECK(w.scan(5,true)); // authored spawner during hand-off
    CHECK(!w.scan(3,true) && !count()); // cancelled
    w.select();
    CHECK(w.scan(0,true));
    ticks+=600;
    CHECK(!w.scan(0,true) && !count());
    w.scan(3,true); w.select();
    ++w.m_Placed.items.instance;
    CHECK(!w.scan(0,true) && !count());
    w.scan(3,true); w.select();
    w.UpdateHandInAccess([](uint64_t){return false;});
    CHECK(!count() && w.nodes[1].bit==StoryState::Clear);
    w.scan(3,true); w.select();
    w.descriptor.m_RepositoryId.m_nLow=42;
    CHECK(!w.scan(0,true) && !count());
    w.descriptor.m_RepositoryId.m_nLow=3;
    w.m_Placed.items.ambiguous=true;
    w.scan(3,true); w.select();
    CHECK(!count() && w.nodes[1].bit==StoryState::Clear);
    w.m_Placed.items.ambiguous=false;
    w.m_CopyByItem.insert(w.slot+2);
    w.scan(3,true); w.select();
    CHECK(!count());
    w.m_CopyByItem.clear();
    w.scan(3,true); w.select();
    CHECK(count());
    w.ResetHandInAccess();
    w.select();
    CHECK(!count() && w.m_HandInInventory.empty());
    // A previous scan finishing after a scene replacement must not republish a grant.
    SdkWorld::HandInScan interrupted;
    w.PrepareGiveInventory(interrupted);
    ZHM5Item oldItem{{w.slot+3},{w.slot+5},&w.descriptor};
    w.SampleGiveItem(interrupted,interrupted.groups.at({2,3}),{w.slot+2},oldItem,true);
    CHECK(interrupted.physical.size()==1);
    auto retired=w.m_DeviceEpoch.Capture();
    w.m_DeviceEpoch.Retire();
    w.m_DeviceEpoch.Bind();
    w.PublishGiveInventory(std::move(interrupted),retired);
    w.UpdateHandInAccess([](uint64_t){return true;});
    w.select();
    CHECK(!count() && w.m_HandInInventory.empty() && w.nodes[1].bit==StoryState::Clear);
    w.scan(3,true);
    w.select();
    CHECK(count());
    w.ResetHandInAccess();
    w.nodes[1].interrupt=&w.m_DeviceEpoch;
    const auto generation=w.m_DeviceEpoch.Capture();
    w.scan(3,false);
    CHECK(!w.m_DeviceEpoch.Accepts(generation));
    w.select();
    CHECK(!count());
}
int main() {
    try { test(); } catch (const std::exception& e) {
        std::fprintf(stderr,"FAIL %s\n",e.what());return 1;
    }
    std::puts("PASS hand-in adapter, typed assignment, debit, wrong helper, replay, delayed removal, instance change, new award, gate reset, typed selection, grant, empty owner, actor, cancel, expiry, reuse, revoke, changed requirement, copy, disconnect, late inventory publication and clear");
}