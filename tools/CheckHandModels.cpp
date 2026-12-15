// Standalone MSVC test of the actual game-thread model handoff.
// No game process, game resources, or SDK hook installation required.
#include "coop/PropRequests.h"
#include "coop/SceneResources.h"
#include <cstdio>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <functional>
#include <type_traits>

using ZString=std::string;
using ZRepositoryID=std::string;
namespace Hash { uint32_t Crc32(const char* s,size_t n) { return n ? s[0] : 0; } }
struct IItemBase {};
struct IItem {};
struct ZSpatialEntity {
    int writes=0;
    void SetObjectToWorldMatrixFromEditor(int) { ++writes; }
};
int ToMatrix(int xf) {return xf;}
struct ZHM5Item { std::string repo; bool m_pOwner=false; };
struct Node {
    uint64_t m_nEntityID;
    ZHM5Item item;
    ZSpatialEntity spatial;
    Node* GetType(){ return this; }
};
struct ZEntityRef {
    Node* m_pObj=nullptr;
    Node* operator->() const { return m_pObj; }
    template<class T> T* QueryInterface() const {
        if constexpr(std::is_same_v<T,ZSpatialEntity>) return &m_pObj->spatial;
        else return &m_pObj->item;
    }
    operator bool() const { return m_pObj!=nullptr; }
};
template<class T> struct TEntityRef {
    ZEntityRef m_entityRef;
    TEntityRef(ZEntityRef ref={}):m_entityRef(ref){}
};
using Entry=TEntityRef<IItemBase>;
Entry inventory[12];
struct ItemList { const Entry* begin; const Entry* end; };
ItemList WorldItems(){return {inventory,inventory+12};}
bool ItemUsable(const Entry& e){return e.m_entityRef;}
struct Owner47 { bool Has(bool owned) const {return owned;} };
struct Handler { Entry m_rActor; };
struct Actor {
    Handler* m_pInventoryHandler;
    std::function<void()> onRelease{};
    void ReleaseItem(TEntityRef<IItem>,bool) { if (onRelease) onRelease(); }
};
namespace Globals {
    int EntityManager=1,WorldInventory=1;
    uint32_t invalid=0xffffffffu;
    auto* WorldInventory_InvalidTicket=&invalid;
}
enum class EDynamicEntityType {eDET_CharacterInventoryItem};
template<class T,class U> struct ZMemberDelegate {template<class V> ZMemberDelegate(T*,V){}};
namespace Functions {
    struct Generate {uint64_t id=100; uint64_t Call(auto...){return ++id;}} generator;
    struct Request {
        uint32_t ticket=8;
        coop::ObservationEpoch* clear=nullptr;
        uint32_t Call(int,const std::string&,auto,uint64_t,bool,int,ZEntityRef) {
            if (clear) clear->Retire();
            return ticket;
        }
    } requester;
    struct Remove {
        std::vector<uint64_t> removed;
        void Call(int,Entry item) {
            removed.push_back(item.m_entityRef->m_nEntityID);
            for (auto& e:inventory) if (e.m_entityRef.m_pObj==item.m_entityRef.m_pObj) e={};
        }
    } remover;
    auto* ZEntityManager_GenerateDynamicObjectID=&generator;
    auto* ZWorldInventory_RequestNewItem=&requester;
    auto* ZWorldInventory_DestroyItem=&remover;
}
struct SdkWorld {
    coop::ObservationEpoch m_MissionEventEpoch;
    std::mutex m_DeviceMutex;
    bool m_InScene=true,m_Partner=true,m_SceneClearing=false,m_PartnerHidden=false,m_HandMasked=false;
    uint64_t m_HandOwner=1;
    uint32_t m_PeerPropKey=0;
    double m_Now=0,m_PeerPropAt=0,m_HandRefreshAt=0;
    Handler handler;
    Actor actor{&handler};
    Actor* m_PartnerActor=&actor;
    struct { TEntityRef<IItem> item; std::string wanted,shown,failedFor; double failedAt=-100.; } m_HandSlot;
    struct { struct { unsigned active=0; } playback; bool configured=false,reported=false; } m_PartnerAudio;
    coop::PropRequests m_HandModels;
    std::vector<coop::PropRequests::Completion> m_HandCompletions,m_HandReplies;
    struct ItemCopy { uint64_t visit,owner,dynamic; uint32_t ticket; std::string repo; int xf=0; ZEntityRef item{}; };
    std::unordered_map<uint64_t,ItemCopy> m_Copies;
    std::unordered_map<const void*,uint64_t> m_CopyByItem;
    struct SpawnReply { coop::PropRequests::Completion completion; bool back; };
    std::vector<SpawnReply> m_SpawnReplies,m_SpawnReady;
    struct {uint64_t visit,owner,dynamic;uint32_t ticket;std::string shown;} m_BackSlot{};
    int backReady=0,shown=0;
    void FinishBack(uint32_t,Entry){++backReady;}
    void SetItemShown(ZHM5Item*,ZEntityRef,bool){++shown;}
    void OnCopyCreated(uint32_t,Entry);
    void OnStandInItemCreated(uint32_t,Entry);
    void PostSpawn(uint32_t,Entry,bool);
    void PublishSpawn();
    void OnHandCreated(uint32_t,Entry);
    void UpdateHandModel();
    bool CurrentHand() const;
    void EmitPartnerAudio(bool){}
    int hides=0;
    bool SetItemVisual(ZHM5Item*,ZEntityRef,bool shown,bool pickup) {
        hides+=!shown && !pickup; return true;
    }
    static std::string ItemRepository(ZHM5Item* item){ return item->repo; }
    void Show(std::string repo,double t) {
        m_HandSlot.wanted=repo;
        m_PeerPropKey=Hash::Crc32(repo.c_str(),repo.size());
        m_PeerPropAt=m_Now=t;
        UpdateHandModel();
    }
};
#include "../plugin/Src/HandModels.inl"
#include "../plugin/Src/SpawnPublication.inl"
#define CHECK(c) do { if (!(c)) {std::printf("FAIL line %d %s\n",__LINE__,#c);return 1;} } while(0)
int main(){
    SdkWorld w;
    Node actor{12,{}},old{101,{"A"}},fresh{102,{"B"}},other{18,{"B"}},also{103,{"C"}};
    w.handler.m_rActor=Entry({&actor});
    w.m_MissionEventEpoch.Bind();
    w.Show("A",0.);
    w.Show("B",.01);
    CHECK(w.m_HandModels.selected==102 && w.m_HandModels.requests.size()==2);
    // Duplicate ticket for a different id. Callback before inventory insertion.
    std::thread worker([&] { w.OnHandCreated(8,Entry({&fresh})); });
    worker.join();
    w.Show("B",.02);
    CHECK(!w.CurrentHand());
    inventory[8]=Entry({&fresh});
    w.Show("B",.03);
    CHECK(w.CurrentHand() && w.m_HandSlot.shown=="B");
    std::swap(inventory[8],inventory[4]);
    inventory[0]=Entry({&old});
    w.OnHandCreated(8,inventory[0]);
    w.OnHandCreated(8,inventory[4]);
    w.Show("B",.04);
    CHECK(w.CurrentHand() && w.hides==1 && Functions::remover.removed.empty());
    // A changed identity at the same slot must never be displayed or destroyed.
    fresh.m_nEntityID=91;
    CHECK(!w.CurrentHand());
    w.Show("C",.05);
    CHECK(!w.CurrentHand() && w.m_HandModels.selected==103 && Functions::remover.removed.empty());
    inventory[7]=Entry({&also});
    w.OnHandCreated(8,inventory[7]);
    w.Show("C",.06);
    CHECK(w.CurrentHand());
    also.item.m_pOwner=true;
    ++w.m_HandOwner;
    w.Show("C",.07);
    CHECK(!w.CurrentHand() && Functions::remover.removed.empty() && w.m_HandModels.selected==104);
    Node comeBack{104,{"C"}};
    inventory[6]=Entry({&comeBack});
    w.OnHandCreated(8,inventory[6]);
    w.Show("C",.08);
    CHECK(w.CurrentHand());
    w.m_PartnerHidden=true;
    w.Show("C",.09);
    CHECK(!w.CurrentHand() && !w.m_HandModels.selected && Functions::remover.removed.empty() && w.hides==2);
    w.m_PartnerHidden=false;
    w.Show("C",.218);
    CHECK(w.CurrentHand() && w.m_HandModels.selected==104 && Functions::generator.id==104);
    w.m_PartnerHidden=true;
    w.Show("C",.3);
    w.Show("C",1.01);
    CHECK(!w.CurrentHand() && Functions::remover.removed==std::vector<uint64_t>{101});
    w.Show("C",1.2);
    CHECK(Functions::remover.removed.size()==2 && Functions::remover.removed.back()==104);
    w.m_PartnerHidden=false;
    w.Show("B",1.21);
    w.m_MissionEventEpoch.Retire(); w.m_MissionEventEpoch.Bind();
    w.OnHandCreated(8,Entry({&other}));
    w.Show("B",1.22);
    CHECK(!w.CurrentHand() && w.m_HandModels.selected==106);
    w.Show("B",6.3);
    CHECK(w.m_HandModels.selected==107);
    Functions::requester.clear=&w.m_MissionEventEpoch;
    w.Show("A",6.4);
    CHECK(!w.m_HandModels.selected && !w.CurrentHand());
    CHECK(Functions::remover.removed.size()==2);
    SdkWorld pub;
    pub.m_MissionEventEpoch.Bind();
    auto visit=pub.m_MissionEventEpoch.Capture();
    Node drop{200,{"drop"}},back{201,{"back"}},obsolete{199,{"drop"}};
    pub.m_Copies[50]={visit,1,200,7,"drop"};
    pub.m_BackSlot={visit,1,201,7,"back"};
    inventory[1]=Entry({&obsolete});
    std::thread finish([&]{
        pub.OnCopyCreated(7,inventory[1]);
        for (int i=0;i<130;++i) pub.OnCopyCreated(7,Entry({&drop}));
        pub.OnStandInItemCreated(7,Entry({&back}));
    });
    finish.join();
    CHECK(pub.m_SpawnReplies.size()==3 && !pub.shown && !pub.backReady);
    pub.PublishSpawn();
    CHECK(pub.m_SpawnReady.size()==2 && !pub.shown && !obsolete.spatial.writes);
    inventory[2]=Entry({&back});
    pub.PublishSpawn();
    CHECK(pub.backReady==1 && !pub.shown);
    inventory[3]=Entry({&drop});
    pub.PublishSpawn();
    CHECK(pub.shown==1 && drop.spatial.writes==1 && pub.m_CopyByItem.at(&drop)==50);
    pub.OnCopyCreated(7,inventory[3]);
    pub.PublishSpawn();
    CHECK(pub.shown==1);
    pub.m_Copies[50]={visit,1,200,7,"drop"};
    pub.actor.onRelease=[&]{pub.m_Copies.clear(); pub.m_MissionEventEpoch.Retire();};
    pub.OnCopyCreated(7,inventory[3]);
    pub.PublishSpawn();
    CHECK(pub.shown==1 && drop.spatial.writes==1);
    pub.m_MissionEventEpoch.Bind();
    pub.m_Copies[50]={visit,1,200,7,"drop"};
    pub.OnCopyCreated(7,inventory[3]);
    pub.PublishSpawn();
    CHECK(pub.m_SpawnReady.empty() && pub.m_Copies.size()==1 && pub.shown==1);
    std::puts("PASS copy and back publication, duplicate worker replies, delayed inventory, reused ticket, clear during release, stale visit");
    std::puts("PASS hand request adapter, replacement in 10 ms of simulated time, out-of-order callback, ticket reuse, delayed publication, reordered inventory, owner, hide, timeout and scene exit");
}
