#include "coop/TeamLink.h"
#include "coop/VariationSelection.h"
#include "coop/ActionConflict.h"
#include "coop/UseInventory.h"
#include "coop/CameraAccess.h"
#include "coop/ActorKeywords.h"
#include "coop/ActorRoster.h"
#include "coop/StoryRoutes.h"
#include "coop/ScreenplaySignals.h"
#include "coop/HandInAccess.h"
#include <algorithm>
#include <cmath>

#include "FakeWorld.h"
#include "SessionPair.h"
#include "SessionProbe.h"
#include "TestFramework.h"
#include "coop/Session.h"
#include "coop/BodyDisguise.h"
#include "coop/OutfitVisual.h"
#include "coop/NpcActivity.h"
#include "coop/ActorRoster.h"
#include "coop/RecoveryPose.h"
#include "coop/NativeMotion.h"
#include "coop/BlendSpot.h"
#include "coop/SceneResources.h"
#include "coop/SceneBricks.h"
#include "coop/SceneActionOwners.h"
#include "coop/LoadFault.h"
#include "coop/SaveSelection.h"
#include "coop/StoryProgress.h"
#include "coop/StoryDependencies.h"
#include "coop/RecipientGraph.h"
#include "coop/RecipientSpeech.h"
#include "coop/TeamAccess.h"
#include "coop/PartnerSound.h"
#include "coop/MissionRules.h"
#include "coop/NativeHub.h"
#include "coop/TestPartner.h"
#include "coop/LobbyFollow.h"
#include "coop/MenuLayout.h"
#include <thread>
#include <chrono>
#include "coop/Language.h"

using namespace coop;

TEST(Hub_FollowRequiresActiveGuestCurrentMenuAndValidContract) {
    LobbyFollow lobby;
    using N=LobbyFollow::Notice;
    SceneDesc scene; scene.scene="test"; scene.contract="bad";
    CHECK(lobby.Update(0,true,true,true,4,1,scene)==N::None);
    CHECK(lobby.Take(4,1).empty());
    scene.contract="12345678-1234-1234-1234-1234567890ab";
    CHECK(lobby.Update(1,true,true,true,4,1,scene)==N::Armed);
    CHECK(lobby.Take(8,2).empty());
    CHECK(lobby.Take(4,2)==scene.contract);
    CHECK(lobby.Take(4,3).empty());
    CHECK(lobby.Update(4,true,true,false,8,1,scene)==N::None);
    CHECK(lobby.Update(5,true,true,true,12,1,scene)==N::None);
    CHECK(lobby.Take(12,5).empty());
    CHECK(lobby.Update(6,true,true,true,12,2,scene)==N::Armed);
    CHECK(lobby.Update(7,false,true,true,12,2,scene)==N::None);
    CHECK(lobby.Take(12,7).empty());
    CHECK(lobby.Update(8,true,false,true,12,2,scene)==N::None);
    CHECK(lobby.Update(9,true,true,true,12,2,scene)==N::Armed);
    CHECK(lobby.Take(12,22).empty());
    CHECK(lobby.Update(22,true,true,true,12,2,scene)==N::Manual);
    CHECK(lobby.Update(23,true,true,true,12,2,scene)==N::None);
    CHECK(lobby.Update(24,true,true,true,12,3,scene)==N::Armed);
    lobby.Retire();
    CHECK(lobby.Take(12,25).empty());
}

TEST(Hub_ReplacedContractCannotStarveManualFallbackOrEscapeRetirement) {
    LobbyFollow lobby;
    using N=LobbyFollow::Notice;
    SceneDesc scene; scene.scene="test"; scene.contract="12345678-1234-1234-1234-1234567890ab";
    CHECK(lobby.Update(0,true,true,true,4,1,scene)==N::Armed);
    scene.contract="abcdefab-1234-1234-1234-1234567890ab";
    CHECK(lobby.Update(1,true,true,true,4,1,scene)==N::Armed);
    CHECK(lobby.Take(4,2)==scene.contract);
    CHECK(lobby.Take(4,3).empty());
    CHECK(lobby.Update(4,true,true,true,4,2,scene)==N::Armed);
    scene.contract.clear();
    for (int i=5;i<16;++i) {
        CHECK(lobby.Update(i,true,true,true,4,2,scene)==N::None);
        CHECK(lobby.Take(4,i).empty());
    }
    CHECK(lobby.Update(16,true,true,true,4,2,scene)==N::Manual);
    CHECK(lobby.Update(17,true,true,true,4,2,scene)==N::None);
    scene.contract="abcdefab-1234-1234-1234-1234567890ab";
    CHECK(lobby.Update(18,true,true,true,4,3,scene)==N::Armed);
    lobby.Retire();
    CHECK(lobby.Update(19,true,true,true,8,3,scene)==N::None);
    CHECK(lobby.Take(8,20).empty());
    CHECK(lobby.Update(21,true,true,true,8,4,scene)==N::Armed);
    CHECK(lobby.Update(22,true,false,true,8,4,scene)==N::None);
    CHECK(lobby.Take(8,23).empty());
}

TEST(Hub_LanInvitationKeepsCustomPort) {
    CHECK(hub::InviteAddress("192.0.2.3",47047,47047)=="192.0.2.3");
    CHECK(hub::InviteAddress("192.0.2.3",51000,47047)=="192.0.2.3:51000");
    CHECK(hub::InviteAddress("192.0.2.3:12",51000,47047).empty());
    CHECK(hub::InviteAddress("ABC2D3",51000,47047).empty());
    CHECK(hub::InviteAddress("",51000,47047).empty());
    CHECK(hub::InviteAddress("192.0.2.3",65536,47047).empty());
}
TEST(Hub_DedicatedTilesOnlyOnMatchingSurface) {
    using namespace hub;
    const std::string host=R"({"show-modal":{"config":{"id":"WocP29Hub.host","view":"menu3.modal.ModalDialogGeneric","buttons":[{"type":"cancel"}],"data":{"title":"Host"}}}})";
    const std::string join=R"({"show-modal":{"config":{"buttons":["Close"],"view":"menu3.modal.ModalDialogGeneric","id":"WocP29Pause.join","data":{"title":"Join"}}}})";
    auto req=Parse(host);
    REQUIRE(req);
    CHECK(req->action==Action::Host);
    CHECK(Parse("[ "+host+" ]"));
    CHECK(!Parse("["+host+","+host+"]"));
    CHECK(!Parse(host,Surface::Pause) && !Parse(join,Surface::Hub));
    CHECK(!Parse(host,Surface::Closed));
    CHECK(!Parse("{\"accept\":"+host+"}"));
    CHECK(!Parse(host.substr(0,host.size()-1)+",\"extra\":1}"));
    CHECK(!Parse(host.substr(0,host.size()-1)));
    CHECK(!Tile("WocP29Hub.kick",Surface::Hub));
    auto enter=Parse(join,Surface::Pause);
    REQUIRE(enter);
    CHECK(enter->action==Action::OpenJoin);
    Mailbox q;
    q.Post({Action::Address,"ABC2D3"},.1);
    q.Post(*enter,.2);
    auto editor=q.Take();
    REQUIRE(editor);
    CHECK(editor->address.empty());
    q.Post({Action::Join},.3);
    CHECK(q.Take()->address.empty());
}

TEST(Hub_DialogKeepsItsOwnBackRowOutsideTheScrollArea) {
    using namespace hub;
    CHECK(!Layout(319,700,1.f,Panel::Session).valid());
    CHECK(!Layout(1024,219,1.f,Panel::Section).valid());
    for (auto [w,h]:{std::pair{320,220},{800,600},{1024,768},{1280,720},{1920,1080},
                     {2560,1440},{3440,1440},{3840,2160},{1080,1920}})
        for (auto scale:{.8f,1.f,1.3f,1.6f})
            for (auto kind:{Panel::Join,Panel::Waiting,Panel::Session,Panel::Section})
                for (bool extra:{true,false}) {
                    auto p=Layout(float(w),float(h),scale,kind,extra);
                    REQUIRE(p.valid());
                    CHECK(p.width<w && p.height<h);
                    CHECK(p.heading+p.body+p.footer+p.gap<=p.height+.01f);
                    CHECK(p.body>p.scale*125.f && p.width-2*p.padding>240.f);
                    CHECK(p.BackWidth(false)==p.width);
                    CHECK(std::abs(p.BackWidth(true)+2*(p.gap+p.LinkWidth())-p.width)<.01f);
                    CHECK(p.LinkWidth()>p.scale*110);
                }
}

TEST(Hub_PagePinsRequireMatchingSurfaceAndExplicitAccept) {
    using namespace hub;
    Mailbox box;
    CHECK(!Signal(0));
    CHECK(!Signal(PageId("ChangeOutfit")));
    CHECK(Allowed(Action::CopyLan,{.host=true})==Permit::Yes);
    CHECK(Allowed(Action::CopyLan,{.connected=true})==Permit::HostOnly);
    CHECK(!Signal(PageId("OnCloseMenuOnExit")));
    for (const auto& signal:Signals) {
        const auto* found=Signal(PageId(signal.name));
        REQUIRE(found==&signal);
        const auto other=signal.page==Surface::Hub?Surface::Pause:Surface::Hub;
        CHECK(!NamedSignal(signal.name,other) && !NamedSignal(signal.name,Surface::Closed));
        auto req=NamedSignal(signal.name,signal.page);
        REQUIRE(req && req->action==signal.action);
        box.Enter(signal.page);
        auto scope=box.Token();
        box.Post(*req,1,scope);
        box.Post(found->Make(),1,scope);
        auto click=box.Take(scope);
        REQUIRE(click && click->action==signal.action);
        CHECK(click->setting==signal.setting && click->value==signal.value);
        CHECK(!box.Take(scope));
        box.Enter(Surface::Closed);
        box.Post(*req,2,scope);
        CHECK(!box.Take());
    }
}

TEST(Hub_QuickSettingsRequireExactChoicesAndKeepSurface) {
    using namespace hub;
    Mailbox box;
    for (Surface page:{Surface::Hub,Surface::Pause}) {
        box.Enter(page);
        const std::string prefix=page==Surface::Hub ? "WocP29Hub_" : "WocP29Pause_";
        for (auto [id,setting]:std::array{
            std::pair{"follow",Setting::Follow},std::pair{"wait",Setting::Wait},
            std::pair{"auto",Setting::Auto},std::pair{"stream",Setting::Stream},
            std::pair{"hud",Setting::Hud},std::pair{"radar",Setting::Radar}}) {
            for (int value:{0,1}) {
                const auto name=prefix+id+(value ? "_on" : "_off");
                const auto msg=std::string(R"({"fire-page-pin":{"name":")")+name+R"("}})";
                auto req=Parse(msg,page);
                REQUIRE(req);
                CHECK(req->action==Action::Option && req->setting==setting && req->value==value);
                CHECK(!Parse(R"({"show-modal":{"config":{},"onbutton":[)"+msg+"]}}",page));
                CHECK(!Parse(msg,Surface::Closed));
                CHECK(!NamedSignal(name+"_extra",page) && !NamedSignal(prefix+id,page));
                auto scope=box.Token();
                box.Post(*req,1,scope);
                box.Post(*req,1,scope);
                auto delivered=box.Take(scope);
                REQUIRE(delivered);
                CHECK(delivered->setting==setting && delivered->value==value && !box.Take(scope));
                box.Post(*req,2,scope);
                box.Enter(page,true);
                CHECK(!box.Take(scope) && !box.Take());
            }
        }
        CHECK(!NamedSignal(prefix+"kick",page) && !NamedSignal(prefix+"leave_extra",page));
        const auto leave=NamedSignal(prefix+"leave",page);
        REQUIRE(leave);
        CHECK(leave->action==Action::Leave);
        CHECK(!NamedSignal(prefix+"leave",Surface::Closed));
        const auto ticket=box.Token();
        box.Post(*leave,3,ticket);
        box.Post(*leave,3,ticket);
        const auto queued=box.Take(ticket);
        REQUIRE(queued);
        CHECK(queued->action==Action::Leave && !box.Take(ticket));
        CHECK(!NamedSignal(prefix+"pause_on",page));
    }
}

TEST(Hub_ResolvedModalActivatesOnceAndHonoursMenuLifetime) {
    using namespace hub;
    Mailbox box;
    for (auto page:{Surface::Hub,Surface::Pause}) {
        box.Enter(page);
        const auto scope=box.Token();
        const std::string id=page==Surface::Hub?"WocP29Hub.host":"WocP29Pause.host";
        const std::string config="{\"view\":\"menu3.modal.ModalDialogGeneric\",\"id\":\""+id+"\"}";
        auto req=Parse(config,page);
        REQUIRE(req && req->action==Action::Host);
        CHECK(!Parse(config,Surface::Closed));
        CHECK(!Parse("{\"onbutton\":"+config+"}",page));
        CHECK(!Parse(config.substr(0,config.size()-1)+",\"id\":\""+id+"\"}",page));
        CHECK(!Parse("["+config+","+config+"]",page));
        auto second=Parse("{\"config\":"+config+"}",page);
        REQUIRE(second && second->action==Action::Host);
        box.Post(*req,1.,scope);
        box.Post(*second,1.,scope);
        auto single=box.Take(scope);
        REQUIRE(single && Allowed(single->action,{})==Permit::Yes);
        CHECK(!box.Take(scope));
        box.Post(*req,1.1,scope);
        box.Enter(Surface::Closed);
        CHECK(!box.Take(scope));
    }
}

TEST(Hub_OnlyExactTopLevelNativeActions) {
    using namespace hub;
    auto cmd=Parse(R"({ "set-value" : {"value":"host", "target":"$.@global.WocP29Command"} })");
    REQUIRE(cmd); CHECK(cmd->action==Action::Host);
    CHECK(!Parse(R"({"show-modal":{"onbutton":[{"set-value":{"target":"$.@global.WocP29Command","value":"leave"}}]}})"));
    CHECK(!Parse(R"({"set-value":{"target":"$.@global.WocP29Command","value":"join"},"load-game":{}})"));
    CHECK(!Parse(R"({"set-value":{"target":"$.@global.WocP29Command","value":"other"}})"));
    CHECK(!Parse(R"({"set-value":{"target":"$.@global.CurrentBackgroundImage","value":"host"}})"));
    for (auto name : {"host","join","copy","settings","leave","status"})
        CHECK(Parse(std::string(R"({"set-value":{"target":"$.@global.WocP29Command","value":")")+name+R"("}})"));
}
TEST(Hub_OptionsAreExplicitAndCannotExecuteOtherCommands) {
    using namespace hub;
    for (auto name:{"hud","stream","radar","pause","auto","wait","follow"}) {
        auto on=Command(std::string(name)+".on"),off=Command(std::string(name)+".off");
        REQUIRE(on && off);
        CHECK(on->action==Action::Option && on->setting==off->setting && on->setting!=Setting::None);
        CHECK(on->value==1 && off->value==0);
    }
    for (auto key:{"play","chat","mission","settings","controls","about","ready","countdown","reconnect","invite","kick"})
        CHECK(Command(key));
    CHECK(Command("quality.low")->value==0 && Command("quality.normal")->value==1 && Command("quality.high")->value==2);
    for (auto invalid:{"hud","hud.toggle","hud.on.off","chat.on","quality.3","quality.on","kick ","leave.on","log.on",""})
        CHECK(!Command(invalid));
    CHECK(!Parse(R"({"show-modal":{"onbutton":[{"set-value":{"target":"$.@global.WocP29Command","value":"kick"}}]}})"));
    CHECK(!Parse(R"({"set-value":{"target":"$.@global.WocP29Command","value":"kick","value":"play"}})"));
    auto address=Parse(R"({"set-value":{"target":"$.@global.WocP29Address","value":"status"}})");
    REQUIRE(address); CHECK(address->action==Action::Address);
}
TEST(Hub_RequireRolesAndSessionForLiveActions) {
    using namespace hub;
    Context ctx;
    CHECK(Allowed(Action::Host,ctx)==Permit::Yes);
    CHECK(Allowed(Action::Ready,ctx)==Permit::Connect);
    CHECK(Allowed(Action::Reconnect,ctx)==Permit::NoRetry);
    ctx.retry=true;
    CHECK(Allowed(Action::Reconnect,ctx)==Permit::Yes);
    ctx.busy=true;
    CHECK(Allowed(Action::Reconnect,ctx)==Permit::Wait);
    ctx={true,true,false};
    CHECK(Allowed(Action::Host,ctx)==Permit::LeaveFirst);
    CHECK(Allowed(Action::Join,ctx)==Permit::LeaveFirst);
    CHECK(Allowed(Action::Kick,ctx)==Permit::HostOnly);
    CHECK(Allowed(Action::Invite,ctx)==Permit::HostOnly);
    CHECK(Allowed(Action::Countdown,ctx)==Permit::Yes);
    ctx.host=true;
    CHECK(Allowed(Action::Kick,ctx)==Permit::Yes);
    ctx.connected=false;
    CHECK(Allowed(Action::Kick,ctx)==Permit::Connect);
    CHECK(Allowed(Action::Invite,ctx)==Permit::Yes);
    Mailbox q;
    q.Post({Action::Play},1); q.Post({Action::Address,"127.0.0.1"},1);
    CHECK(q.Take()->action==Action::Play);
    q.Post({Action::Join},2);
    CHECK(q.Take()->address.empty());
    q.Post({Action::Address,"127.0.0.1"},3); q.Post({Action::Reconnect},4);
    CHECK(q.Take()->action==Action::Reconnect);
    q.Post({Action::Join},5);
    CHECK(q.Take()->address.empty());
}

TEST(Hub_PauseOnlyWhileNativePauseIsActive) {
    using namespace hub;
    CHECK(Current(false,true,true,false,Surface::Pause)==Surface::Hub);
    CHECK(Current(true,false,true,false,Surface::Pause)==Surface::Closed);
    CHECK(Current(true,true,false,false,Surface::Pause)==Surface::Closed);
    CHECK(Current(true,true,false,true,Surface::Closed)==Surface::Closed);
    CHECK(Current(true,true,true,false,Surface::Closed)==Surface::Pause);
    CHECK(Current(true,true,false,true,Surface::Pause)==Surface::Pause);
    for(auto key:{"play","chat","mission","settings","controls","about","ready","countdown","status","ping","come","regroup"})
        CHECK(PauseCommand(key));
    for(auto key:{"load","restart","join","host","leave","kick","hud.on","auto.on","invite","reconnect"})
        CHECK(!PauseCommand(key));
    Context ctx{true,true,false};
    for(auto action:{Action::Regroup,Action::Ping,Action::ComeHere}) {
        ctx.synced=false;
        CHECK(Allowed(action,ctx)==Permit::Sync);
        ctx.synced=true;
        CHECK(Allowed(action,ctx)==Permit::Yes);
    }
}
TEST(Hub_SceneAndMenuGenerationInvalidatePendingCallbacks) {
    using namespace hub;
    Mailbox q;
    auto first=q.Token();
    q.Post({Action::Address,"ABC2D3"},.1,first);
    q.Enter(Surface::Pause);
    auto pause=q.Token();
    REQUIRE(pause!=first);
    CHECK(q.Valid(0) && !q.Valid(first) && q.Valid(pause));
    const auto raw=R"({"set-value":{"target":"$.@global.WocP29Pause","value":"regroup"}})";
    CHECK(!Parse(raw,Surface::Hub) && !Parse(raw,Surface::Closed));
    CHECK(!Parse(R"({"set-value":{"target":"$.@global.WocP29Command","value":"kick"}})",Surface::Pause));
    auto req=Parse(raw,Surface::Pause);
    REQUIRE(req);
    q.Post(*req,1,pause);
    q.Enter(Surface::Pause);
    CHECK(!q.Take(first));
    REQUIRE(q.Take(pause));
    q.Post(*req,2,pause);
    q.Enter(Surface::Closed,true);
    CHECK(!q.Valid(pause) && !q.Valid(q.Token()) && q.Valid(0));
    q.Enter(Surface::Pause);
    CHECK(!q.Take());
    q.Post(*req,3,pause);
    CHECK(!q.Take());
    q.Enter(Surface::Hub);
    q.Post({Action::Join},4);
    auto join=q.Take();
    REQUIRE(join);CHECK(join->address.empty());
}
TEST(Hub_ExplicitJoinOnlyAndBoundedLifetime) {
    using namespace hub;
    Mailbox queue;
    auto input=Parse(R"({"set-value":{"target":"$.@global.WocP29Address","value":"192.0.2.3:47047"}})");
    REQUIRE(input);CHECK(input->action==Action::Address);
    CHECK(Address("K7P-2QX") && Address("192.0.2.1"));
    for (auto bad : {"","a.b.c.d","192.0.2.256","127.0.0.1:0","1.2.3.4:65536","1.2.3.4:","1.2.3","1.2.3.4/1","1.2.3.4\n","abcxyz!"})
        CHECK(!Address(bad));
    queue.Post(*input,1);queue.Post({Action::Join},2);queue.Post({Action::Join},2);
    auto join=queue.Take();REQUIRE(join);CHECK(join->action==Action::Join && join->address==input->address);
    CHECK(!queue.Take());
    for (int i=0;i<3;i++) {
        queue.Post(*input,3);
        if (i==0) queue.Clear();
        if (i==1) queue.Post({Action::Invalid},4);
        queue.Post({Action::Join},i==2?94:5);
        auto stale=queue.Take();REQUIRE(stale);CHECK(stale->address.empty());
    }
}

TEST(EntityResolver_TaggedTypeStorageMustBeAddressable) {
    constexpr uintptr_t image=0x140000000, slot=0x1d2263010;
    ClothRefPair pair{0x56d5b55c3d356d5bULL,0x0f4d56d5b5570f4dULL};
    auto probe=[&](uintptr_t at,void* out,size_t n) {
        if ((at!=slot && at!=0x10ff8) || n>sizeof(pair)) return false;
        std::memcpy(out,&pair,n); return true;
    };
    CHECK(slot-8+(pair.entity>>1)==0x2b6adaaff0c0e6b5ULL);
    CHECK(CheckResolverSlot(slot,0,probe,probe,image)==ResolverIssue::InvalidType);
    CHECK(CheckResolverSlot(0x10ff8,0,probe,probe,image)==ResolverIssue::InvalidType);
    CHECK(CheckResolverSlot(slot,0,probe,probe)==ResolverIssue::None);
    for (uintptr_t valid : {0ULL,0x188800ULL,1ULL,0xffffULL,0xffffffffffffe001ULL}) {
        pair.entity=valid;
        CHECK(CheckResolverSlot(slot,0,probe,probe,image)==ResolverIssue::None);
    }
    CHECK(ImpossibleTypeStorage(slot,0x800000000000ULL));
    CHECK(ImpossibleTypeStorage(slot,0x8000000000000001ULL));
    CHECK(ImpossibleTypeStorage(0x11000,0xffffffffffffc001ULL));
    CHECK(!ImpossibleTypeStorage(0x11000,0xffffffffffffe001ULL));
}

TEST(EntityResolver_InteriorRecordRequiresBothCompleteObjects) {
    constexpr uintptr_t base=0x140000000, slot=0x122000, start=slot-56;
    uintptr_t words[16]{};
    for (unsigned i : {0,8}) {
        words[i]=base+0x1b7df50; words[i+1]=1; words[i+2]=base+0x1b7dee8;
        words[i+6]=start+i*8; words[i+7]=start+i*8+16;
    }
    words[5]=0x3f800000;
    auto read=[&](uintptr_t addr,void* out,size_t n) {
        if (addr<start || addr-start+n>sizeof(words)) return false;
        std::memcpy(out,reinterpret_cast<unsigned char*>(words)+(addr-start),n);
        return true;
    };
    CHECK(CheckResolverSlot(slot,0,read,read,base)==ResolverIssue::InteriorRecord);
    CHECK(CheckResolverSlot(slot,0,read,read)==ResolverIssue::None);
    CHECK(CheckResolverSlot(slot-8,0,read,read,base)==ResolverIssue::None);
    for (unsigned i : {0,1,2,6,7,8,9,10,14,15}) {
        ++words[i];
        CHECK(CheckResolverSlot(slot,0,read,read,base)==ResolverIssue::None);
        --words[i];
    }
    CHECK(CheckResolverSlot(slot,0,read,[](uintptr_t,void*,size_t){return false;},base)==ResolverIssue::None);
}

TEST(EntityResolver_NullQueuedHandleBeforeAnyTypeProbe) {
    unsigned reads=0;
    auto read=[&](uintptr_t,void*,size_t) { ++reads; return false; };
    CHECK(CheckResolverSlot(0,0x71000,read,read)==ResolverIssue::NullHandle);
    for (unsigned i=0;i<64;++i) {
        const auto handle=uintptr_t{1}<<i;
        CHECK(CheckResolverSlot(handle,0x71000,read,read)==ResolverIssue::None);
    }
    CHECK(reads>0);
    reads=0;
    CHECK(CheckResolverSlot(0,0x71000,read,read)==ResolverIssue::NullHandle);
    CHECK(!reads);
    auto zeroRecord=[](uintptr_t,void* dest,size_t n){std::memset(dest,0,n);return true;};
    CHECK(CheckResolverSlot(0x41000,0x71000,zeroRecord,read)==ResolverIssue::None);
    CHECK(!reads);
}

TEST(EntityResolver_OnlyConfirmedMaskAndTypedPairsAreSkipped) {
    constexpr uintptr_t slot=0x42000;
    ClothRefPair pair{kMaskType,kMaskWord};
    const auto probe=[&](uintptr_t at,void* out,size_t n) {
        if (at!=slot || n!=sizeof(pair)) return false;
        std::memcpy(out,&pair,n); return true;
    };
    auto read=[&](uintptr_t at,void* out,size_t n) {
        if (at==slot-32 && n==48) {
            ClothRefPair records[]{pair,pair,pair};
            std::memcpy(out,records,n); return true;
        }
        if (at==slot-16 && n==32) {
            ClothRefWindow window{{0x31008,0x31000},pair};
            std::memcpy(out,&window,n); return true;
        }
        if ((at!=0x31000 && at!=0x42080) || n!=8) return false;
        const uintptr_t table=0x71000;
        std::memcpy(out,&table,n); return true;
    };
    CHECK(CheckResolverSlot(slot,0x71000,probe,read)==ResolverIssue::RepeatedMask);
    --pair.object;
    CHECK(CheckResolverSlot(slot,0x71000,probe,read)==ResolverIssue::None);
    pair={0x42088,0x42080};
    CHECK(CheckResolverSlot(slot,0x71000,probe,read)==ResolverIssue::ClothArray);
    CHECK(CheckResolverSlot(slot,0x72000,probe,read)==ResolverIssue::None);
    CHECK(CheckResolverSlot(slot+8,0x71000,probe,read)==ResolverIssue::None);
}

TEST(EntityResolver_AmbroseInvalidRecordOnly) {
    constexpr uintptr_t slot=0x42000;
    uintptr_t raw[]={0xffff,0xaaaaaaaaffffffffULL,0xffff,0xaaaaaaaaffffffffULL,0xffff,0xaaaaaaaaffffffffULL};
    auto read=[&](uintptr_t at,void* out,size_t n) {
        if (at!=slot-32 || n!=sizeof(raw)) return false;
        std::memcpy(out,raw,n); return true;
    };
    CHECK(MaskInsteadOfEntity(slot,read));
    for(auto& word:raw) {
        word^=1;
        CHECK(!MaskInsteadOfEntity(slot,read));
        word^=1;
    }
    CHECK(!MaskInsteadOfEntity(0,read));
    CHECK(!MaskInsteadOfEntity(slot+1,read));
    CHECK(!MaskInsteadOfEntity(slot+8,read));
}

TEST(ClothRefs_ArraySlotOnly) {
    constexpr uintptr_t table=0x71000, slot=0x23010;
    ClothRefWindow w{{0x31008,0x31000},{0x38008,0x38000}};
    uintptr_t left=table,right=table;
    auto read=[&](uintptr_t p,void* dst,size_t size) {
        if (size==sizeof(w) && p==slot-16) { std::memcpy(dst,&w,size); return true; }
        if (size!=8 || (p!=0x31000 && p!=0x38000)) return false;
        std::memcpy(dst,p==0x31000 ? &left : &right,size);
        return true;
    };
    CHECK(StaleClothReference(slot,table,read));
    CHECK(!StaleClothReference(slot+8,table,read));
    CHECK(!StaleClothReference(0,table,read));
    CHECK(!StaleClothReference(slot,0,read));
    CHECK(!StaleClothReference(0x31008,table,read));
    right+=8; CHECK(!StaleClothReference(slot,table,read));
    right=table; left=0; CHECK(!StaleClothReference(slot,table,read));
    left=table; w.current.entity+=8; CHECK(!StaleClothReference(slot,table,read));
    w.current=w.previous; CHECK(!StaleClothReference(slot,table,read));
    w.current={0x40008,0x40000}; CHECK(!StaleClothReference(slot,table,read));
}

TEST(CrashTrace_LabelsExecuteFaults) {
    CHECK(!std::strcmp(AccessOperation(8),"executing"));
    CHECK(!std::strcmp(AccessOperation(1),"writing"));
    CHECK(!std::strcmp(AccessOperation(0),"reading"));
    CHECK(std::strcmp(AccessOperation(17),"writing")!=0);
}

static const SceneDesc c_Miami { "assembly:/_pro/scenes/missions/miami/scene_flamingo.entity",
    { "assembly:/_pro/scenes/missions/miami/mission_flamingo.brick" }, "flamingo" };

static const SceneDesc c_Paris { "assembly:/_pro/scenes/missions/paris/_scene_paris.entity",
    { "assembly:/_pro/scenes/missions/paris/mission_peacock.brick" }, "peacock" };

// Another mission at the same location, and a Part One location in the game's own capitalisation.
static const SceneDesc c_ParisOther { "assembly:/_pro/scenes/missions/paris/_scene_paris.entity",
    { "assembly:/_pro/scenes/missions/paris/mission_other.brick" }, "other" };

static const SceneDesc c_Sapienza { "assembly:/_PRO/Scenes/Missions/CoastalTown/_scene_mission_coastaltown.entity",
    { "assembly:/_PRO/Scenes/Missions/CoastalTown/mission_octopus.brick" }, "octopus" };

static bool HasNote(const FakeWorld& w, const std::string& needle) {
    return std::any_of(w.notes.begin(), w.notes.end(), [&](const std::string& n) { return n.find(needle) != std::string::npos; });
}

TEST(Language_DefaultFollowsLocalTextAndRetainsManualChoice) {
    using namespace Woc;
    CHECK(Preference("")==Language::Game && Preference("invalid")==Language::Game);
    for (auto mode:{Language::Game,Language::Russian,Language::English})
        CHECK(Preference(Code(mode))==mode);
    CHECK(!UseEnglish(Preference("auto"),Language::Russian,true));
    CHECK(UseEnglish(Preference("auto"),Language::English,false));
    CHECK(!UseEnglish(Preference("ru"),Language::English));
    CHECK(UseEnglish(Preference("en"),Language::Russian));
    CHECK(UseEnglish(Language::Game,Language::Game));
    CHECK(!UseEnglish(Language::Game,Language::Game,false));
}

TEST(Language_StableTextAcrossIncompleteMenuReloads) {
    using namespace Woc;
    constexpr auto ru=LabelLanguage("Язык"),en=LabelLanguage("Language");
    static_assert(ru==Language::Russian && en==Language::English);
    CHECK(Agree(ru,LabelLanguage("Отмена"))==ru);
    CHECK(Agree(en,LabelLanguage("Cancel"))==en);
    CHECK(Agree(ru,en)==Language::Game);
    CHECK(Agree(ru,LabelLanguage("UI_DIALOG_CANCEL"))==ru);
    CHECK(Agree(LabelLanguage(""),en)==en);
    CHECK(Agree(LabelLanguage("$loc UI_MENU_PAGE_SETTINGS_LANGUAGE"),LabelLanguage(""))==Language::Game);
    for (auto text:{"Langue","Sprache","Idioma","Lingua","言語","語言","语言"})
        CHECK(LabelLanguage(text)==Language::English);
}

TEST(Language_FieldCommandsHaveAllTranslations) {
    for (auto key:{"Team link","Hold position","Confirmed","Need help","Meet me","Danger","Mark duration (s)"})
        for (int language=1;language<=7;++language) {
            // French "Danger" and English share spelling and may share literal storage.
            const std::string input(key);
            const auto result=Woc::Lookup(input.c_str(),language);
            CHECK(result && result!=input.c_str() && *result);
        }
}

TEST(Language_DefaultAndExplicitPreference) {
    CHECK(Woc::defaultEnglish);
    CHECK(Woc::English());
    CHECK(std::string(Woc::Text("Создать", "Host")) == "Host");
    Woc::english.store(false);
    CHECK(std::string(Woc::Text("Создать", "Host")) == "Создать");
    Woc::english.store(Woc::defaultEnglish);
    CHECK(std::string(Woc::Text("Войти", "Join")) == "Join");
}

TEST(Session_HandshakeAndFollowHostMission) {
    Duo d(10);
    d.HostLoads(c_Miami, 10);
    d.Start();
    d.Step(1.0);

    CHECK(d.host.Status().state == SessionState::Connected);
    CHECK(d.client.Status().state == SessionState::Connected);
    CHECK(d.client.Status().peerName == "Host");
    CHECK(d.host.Status().peerName == "Client");

    // Client is still in the menus: it knows where to go, nobody is synced yet.
    SceneDesc s_HostScene;
    CHECK(d.client.GetHostScene(s_HostScene) && s_HostScene.SameAs(c_Miami));
    CHECK(!d.host.Synced() && !d.client.Synced());

    d.ClientLoads(c_Miami, 10, 0.f);
    CHECK(d.StepUntilSynced(2.0));

    d.Step(0.5);
    CHECK(d.hostWorld.remoteShown && d.clientWorld.remoteShown);
    CHECK(d.hostWorld.remoteSpawns == 1 && d.clientWorld.remoteSpawns == 1);
    CHECK(HasNote(d.clientWorld, "Co-op active"));
}

TEST(Session_WrongMissionIsNotSynced) {
    Duo d(11);
    d.HostLoads(c_Paris, 4);
    d.Start();
    d.ClientLoads(c_ParisOther, 4, 0.f);
    d.Step(2.0);

    CHECK(!d.host.Synced() && !d.client.Synced());
    CHECK(!d.hostWorld.remoteShown && !d.clientWorld.remoteShown);
    CHECK(HasNote(d.clientWorld, "Different mission"));
    CHECK(HasNote(d.clientWorld, "any mission in Paris"));
}

// The same mission, each PC with its own simulation quality brick (a 6-core and an 8-core CPU).
TEST(Session_MachineBricksStillSync) {
    const std::string s_Dir = "assembly:/_pro/scenes/missions/skunk/";
    const SceneDesc s_Host { s_Dir + "scene_skunk.entity", { s_Dir + "mission_skunk.brick", s_Dir + "intel_8core_skunk.brick" }, "Skunk" };
    const SceneDesc s_Client { s_Dir + "scene_skunk.entity", { s_Dir + "intel_6core_skunk.brick", s_Dir + "mission_skunk.brick" }, "Skunk" };
    Duo d(18);
    d.HostLoads(s_Host, 4);
    d.Start();
    d.ClientLoads(s_Client, 4, 0.f);
    CHECK(d.StepUntilSynced(2.0));
    CHECK(!HasNote(d.clientWorld, "Different mission"));

    // Already the host's mission: a client starting it isn't sent anywhere.
    SceneDesc s_Out;
    CHECK(!d.client.RedirectFor(s_Client, s_Out));
    CHECK(LocationDisplayName(s_Host.Location()) == "Whittleton Creek");
}

TEST(Session_DifferentDifficultyIsTold) {
    SceneDesc s_Master = c_Paris;
    s_Master.bricks.push_back("assembly:/_pro/scenes/missions/paris/difficulty_pro1_paris_fashionshow.brick");
    Duo d(19);
    d.HostLoads(c_Paris, 4);
    d.Start();
    d.ClientLoads(s_Master, 4, 0.f);
    d.Step(2.0);

    CHECK(!d.host.Synced() && !d.client.Synced());
    CHECK(HasNote(d.clientWorld, "different difficulties"));
    CHECK(HasNote(d.hostWorld, "another difficulty"));
}

TEST(Scene_LocationFromScenePath) {
    CHECK(c_Miami.Location() == "miami");
    CHECK(c_Sapienza.Location() == "coastaltown");
    CHECK(c_Paris.SameLocationAs(c_ParisOther));
    CHECK(!c_Paris.SameLocationAs(c_Sapienza));
    CHECK(LocationDisplayName(c_Sapienza.Location()) == "Sapienza");
    CHECK(LocationDisplayName("colorado_2") == "Colorado");
    CHECK(LocationDisplayName("somewhere") == "somewhere");

    // Menus and unknown layouts have no location, and never count as the same location.
    const SceneDesc s_Menu { "assembly:/_pro/scenes/frontend/mainmenu.entity", {}, "" };
    const SceneDesc s_Odd { "assembly:/_pro/scenes/missions/", {}, "" };
    CHECK(s_Menu.Location().empty() && s_Odd.Location().empty());
    CHECK(!s_Menu.SameLocationAs(s_Menu));
}

// A player with only some locations (Part One) is never sent to a location they didn't start.
TEST(Session_RedirectOnlyWithinTheSameLocation) {
    Duo d(16);
    d.HostLoads(c_Paris, 2);
    d.Start();
    d.Step(1.0);

    SceneDesc s_Out;
    CHECK(d.client.RedirectFor(c_ParisOther, s_Out) && s_Out.SameAs(c_Paris));
    CHECK(!d.client.RedirectFor(c_Sapienza, s_Out));
    CHECK(!d.client.RedirectFor(c_Miami, s_Out));
    CHECK(!d.client.RedirectFor(c_Paris, s_Out)); // already the host's mission
    CHECK(!d.host.RedirectFor(c_ParisOther, s_Out)); // host never redirects
    CHECK(HasNote(d.clientWorld, "Start any mission in Paris"));
}

TEST(Session_DifferentLocationsTellBothPlayers) {
    Duo d(17);
    d.HostLoads(c_Miami, 2);
    d.Start();
    d.ClientLoads(c_Sapienza, 2, 0.f);
    d.Step(1.5);

    CHECK(!d.host.Synced() && !d.client.Synced());
    CHECK(HasNote(d.clientWorld, "You are in Sapienza, Host is in Miami"));
    CHECK(HasNote(d.hostWorld, "Client is in Sapienza, you are in Miami"));
    CHECK(d.host.Status().peerScene.SameAs(c_Sapienza));

    // Host moves to the client's location: it is told, and the client can now follow.
    d.hostWorld.notes.clear();
    d.HostLoads(c_Sapienza, 2);
    d.Step(1.0);
    CHECK(!HasNote(d.hostWorld, "different location"));

    // Client back to the menus: the host forgets where it was.
    d.clientWorld.UnloadScene();
    d.client.OnLocalSceneUnloaded();
    d.Step(0.5);
    CHECK(d.host.Status().peerScene.Empty());

    d.ClientLoads(c_Sapienza, 2, 0.f);
    CHECK(d.StepUntilSynced(2.0));
    CHECK(d.host.Status().peerScene.Empty());
}

TEST(Session_AvatarsTrackEachOther) {
    Duo d(12);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    // Host runs in a straight line at 6 m/s, client strafes.
    float s_MaxLag = 0.f;
    d.onStep = [&](double t) {
        d.hostWorld.player.pos = { static_cast<float>(6.0 * t), 0.f, 0.f };
        d.clientWorld.player.pos = { 0.f, 0.f, static_cast<float>(3.0 * t) };
        d.hostWorld.player.rot = Normalize({ 0.f, std::sin(static_cast<float>(t) * 0.5f), 0.f, std::cos(static_cast<float>(t) * 0.5f) });
    };

    for (int i = 0; i < 300; ++i) {
        d.Step(1.0 / 60.0);
        // Skip the first half second: the host teleports onto the path when the test starts moving it.
        if (i > 30 && d.clientWorld.remoteShown)
            s_MaxLag = std::max(s_MaxLag, Distance(d.clientWorld.remoteXf.pos, d.hostWorld.player.pos));
    }

    // 200 ms interpolation + 20 ms best-case latency + up to one 33 ms send interval at 6 m/s is about 1.5 m.
    CHECK_MSG(s_MaxLag < 1.7f, "max lag %.2f m", s_MaxLag);

    // Once everyone stops, the stand-ins land exactly.
    d.onStep = nullptr;
    d.Step(1.0);
    CHECK(Distance(d.clientWorld.remoteXf.pos, d.hostWorld.player.pos) < 0.01f);
    CHECK(Distance(d.hostWorld.remoteXf.pos, d.clientWorld.player.pos) < 0.01f);
    CHECK(AngleBetween(d.clientWorld.remoteXf.rot, d.hostWorld.player.rot) < 0.01f);
}

TEST(Session_PoseFollowsTheAvatar) {
    Duo d(21);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    // The host's 47 swings one bone back and forth (a walking leg, say) while moving.
    d.hostWorld.pose.rotations.assign(231, Quat {});
    d.onStep = [&](double t) {
        const float s_A = 0.6f * std::sin(static_cast<float>(t) * 6.f);
        d.hostWorld.pose.rotations[40] = Normalize({ std::sin(s_A * 0.5f), 0.f, 0.f, std::cos(s_A * 0.5f) });
        d.hostWorld.pose.pelvisPos = { 0.f, 0.f, 0.95f + 0.05f * std::sin(static_cast<float>(t) * 12.f) };
        d.hostWorld.player.pos = { static_cast<float>(1.5 * t), 0.f, 0.f };
    };

    for (int i = 0; i < 240; ++i)
        d.Step(1.0 / 60.0);

    CHECK(d.clientWorld.remotePoses > 100);
    CHECK(d.clientWorld.remotePose.rotations.size() == 231);

    // Once the host holds still, the client's copy lands on the same pose.
    d.onStep = nullptr;
    d.Step(1.0);
    CHECK(AngleBetween(d.clientWorld.remotePose.rotations[40], d.hostWorld.pose.rotations[40]) < 0.005f);
    CHECK(Distance(d.clientWorld.remotePose.pelvisPos, d.hostWorld.pose.pelvisPos) < 0.001f);

    // A world without skeletons (the client here) sends no poses.
    CHECK(d.hostWorld.remotePoses == 0);
    CHECK(d.hostWorld.remoteVictimPoses == 0);
}

TEST(Session_VictimStreamsAndReleases) {
    Duo d(22);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    // The client's 47 chokes an NPC: its pose and place reach the host while it lasts.
    d.clientWorld.victim.id = 77;
    d.clientWorld.victim.pose.rotations.assign(231, Quat {});
    d.clientWorld.victim.xf.pos = { 2.f, 1.f, 0.f };
    d.clientWorld.victim.flags = NpcFlag_Alive;

    for (int i = 0; i < 120; ++i)
        d.Step(1.0 / 60.0);

    CHECK(d.hostWorld.remoteVictimPoses > 30);
    CHECK(d.hostWorld.remoteVictim.id == 77);
    CHECK(Distance(d.hostWorld.remoteVictim.xf.pos, d.clientWorld.victim.xf.pos) < 0.001f);

    // Knocked out, then let go: the host is told to release it once.
    d.clientWorld.victim.flags = NpcFlag_Alive | NpcFlag_Pacified;
    d.Step(0.5);
    CHECK(d.hostWorld.remoteVictim.flags == (NpcFlag_Alive | NpcFlag_Pacified));
    d.clientWorld.victim.id = 0;
    d.Step(1.0);
    CHECK(d.hostWorld.remoteVictim.id == 0);
    CHECK(d.hostWorld.remoteVictimReleases == 1);
}

TEST(Session_OutfitChangesPropagate) {
    Duo d(13);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(0.5);

    CHECK(d.clientWorld.remoteOutfit == d.hostWorld.outfit);

    d.hostWorld.outfit = { "0a4ea2b1-4b4b-4e28-a5ad-d1a0c2dd2c7b", 1, 2 };
    d.Step(0.5);
    CHECK(d.clientWorld.remoteOutfit == d.hostWorld.outfit);

    d.clientWorld.outfit = { "11111111-2222-3333-4444-555555555555", 0, 3 };
    d.Step(0.5);
    CHECK(d.hostWorld.remoteOutfit == d.clientWorld.outfit);
}

TEST(Session_HostKillReplicatesToClient) {
    Duo d(14);
    d.HostLoads(c_Miami, 20);
    d.ClientLoads(c_Miami, 20, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(0.5);

    d.hostWorld.KillNpc(0x1005);
    d.Step(1.0);

    CHECK(!d.clientWorld.npcs[0x1005].Alive());
    CHECK(d.clientWorld.killCalls[0x1005] == 1);
    CHECK(d.clientWorld.npcs[0x1006].Alive());
}

TEST(Session_ClientKillIsMadeOfficialByHost) {
    Duo d(15);
    d.HostLoads(c_Miami, 20);
    d.ClientLoads(c_Miami, 20, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(0.5);

    d.clientWorld.npcs[0x1007].flags &= ~NpcFlag_Alive; // client's 47 killed it
    d.Step(1.5);

    CHECK(!d.hostWorld.npcs[0x1007].Alive());
    CHECK(d.hostWorld.killCalls[0x1007] == 1);
    CHECK(d.clientWorld.killCalls[0x1007] == 0); // already dead locally, no double kill
}

TEST(Session_NpcsAreSharedByOwner) {
    Duo d(16);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 2.5f); // client's NPCs start far round their circles
    d.clientWorld.player.pos = FakeWorld::Center(0x1000); // client stands in the middle of NPC 0's circle
    d.hostWorld.player.pos = { 1000.f, 0.f, 1000.f };     // host far from every NPC... but NPC 0 is nearest the client
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(5.0);

    // NPC 0 is the client's to run; every other NPC is nearer... the host is far from all of
    // them too, so ownership goes by who is nearer: the client, for all.
    CHECK(!d.clientWorld.puppets.count(0x1000));
    CHECK(d.hostWorld.puppets.count(0x1000));

    // Both games agree on every NPC, whoever runs it.
    float s_Worst = 0.f;
    for (const auto& [id, npc] : d.hostWorld.npcs)
        s_Worst = std::max(s_Worst, Distance(npc.xf.pos, d.clientWorld.npcs[id].xf.pos));

    CHECK_MSG(s_Worst < 1.0f, "worst disagreement %.2f m", s_Worst);
}

TEST(Story_PrincipalKeepsRouteAcrossProximityAndTransientDrift) {
    Duo d(6016);
    d.HostLoads(c_Miami,10); d.ClientLoads(c_Miami,10,0.f);
    constexpr uint64_t id=0x1009;
    for (auto* world:{&d.hostWorld,&d.clientWorld}) world->npcs.at(id).storyPrincipal=true;
    d.hostWorld.player.pos=FakeWorld::Center(0x1000);
    d.clientWorld.player.pos=FakeWorld::Center(id);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.Step(3,false);
    CHECK(d.clientWorld.puppets.contains(id) && !d.hostWorld.puppets.contains(id));
    d.clientWorld.unplaceable.insert(id);
    d.clientWorld.npcs.at(id).xf.pos.x+=20.f;
    d.Step(3,false);
    CHECK(d.clientWorld.puppets.contains(id));
    d.clientWorld.unplaceable.clear();
    d.Step(1,false);
    CHECK(std::abs(d.clientWorld.npcs.at(id).xf.pos.x-d.hostWorld.npcs.at(id).xf.pos.x)<.5f);
    d.client.ClaimNpc(id,d.t,5.);
    d.Step(1,false);
    CHECK(d.hostWorld.puppets.contains(id) && !d.clientWorld.puppets.contains(id));
    d.hostWorld.player.pos=FakeWorld::Center(id);
    d.clientWorld.player.pos=FakeWorld::Center(0x1000);
    d.Step(10,false);
    CHECK(d.hostWorld.puppets.contains(id));
}

TEST(Scene_ObservationsFromRetiredOrReboundInstancesCannotEnterNewIndex) {
    ObservationEpoch epoch;
    CHECK(!epoch.Accepts(epoch.Capture()));
    epoch.Bind();
    const auto pending=epoch.Capture();
    CHECK(epoch.Accepts(pending));
    epoch.Retire();
    CHECK(!epoch.Accepts(pending));
    epoch.Bind();
    CHECK(!epoch.Accepts(pending));
    const auto second=epoch.Capture();
    epoch.Bind();
    CHECK(!epoch.Accepts(second) && epoch.Accepts(epoch.Capture()));
}

TEST(Story_RequestWaitsForNativeAcceptanceAndCannotRestartConsumedRoute) {
    using S=story::State;
    story::RouteRequest request;
    CHECK(!request.ShouldSend(1.,S::Clear,S::Clear));
    request.wanted=true;
    CHECK(request.ShouldSend(2.,S::Clear,S::Clear));
    CHECK(!request.ShouldSend(3.,S::Clear,S::Clear));
    CHECK(request.ShouldSend(5.,S::Clear,S::Clear));
    CHECK(!request.ShouldSend(6.,S::Set,S::Clear));
    CHECK(!request.ShouldSend(20.,S::Clear,S::Clear));
    story::RouteRequest late{true};
    CHECK(!late.ShouldSend(9.,S::Clear,S::Set));
    story::RouteRequest opaque{true};
    CHECK(opaque.ShouldSend(4.,S::Unknown,S::Unknown));
    CHECK(!opaque.ShouldSend(25.,S::Unknown,S::Unknown));
}

TEST(Actors_BagEventRejectsHandlerDuplicateAndRecycledSlot) {
    ActorRoster<int> roster;
    int a{},b{},slot{},other{};
    roster.Begin();roster.Observe(7,&a,&slot,true);roster.Finish();
    CHECK(!roster.MarkBagged(7,&a,&slot,false));
    CHECK(!roster.MarkBagged(7,&b,&slot,true));
    CHECK(!roster.MarkBagged(7,&a,&other,true));
    CHECK(roster.MarkBagged(7,&a,&slot,true));
    CHECK(!roster.MarkBagged(7,&a,&slot,true));
    roster.Begin();roster.Observe(7,&a,&slot,true);roster.Finish();
    CHECK(roster.Bagged(7,&a) && !roster.Bagged(7,&b));
    roster.Begin();roster.Observe(7,&a,&slot,false);roster.Finish();
    CHECK(!roster.Bagged(7,&a));
    roster.Begin();roster.Observe(7,&a,&slot,true);roster.Finish();
    CHECK(!roster.Bagged(7,&a));
    roster.Begin();roster.Observe(7,&a,&slot,true);roster.Observe(7,&b,&other,true);roster.Finish();
    CHECK(!roster.MarkBagged(7,&a,&slot,true) && !roster.MarkBagged(7,&b,&other,true));
    roster.Clear();
    CHECK(!roster.Bagged(7,&a));
}
TEST(Actors_LifetimeRequiresOneCurrentEnabledNativeInstance) {
    ActorRoster<int> roster;
    int a{},b{},firstSlot{},otherSlot{};
    const auto observe=[&](int* actor,int* slot,bool active) {
        roster.Begin();
        roster.Observe(81,actor,slot,active);
        roster.Finish();
        return roster.Instance(81,actor);
    };
    const auto first=observe(&a,&firstSlot,true);
    REQUIRE(first && observe(&a,&firstSlot,true)==first);
    CHECK(roster.Instance(81,&b)==0);
    uint64_t before=first;
    for (bool reverse:{true,false}) {
        roster.Begin();
        roster.Observe(81,reverse?&b:&a,reverse?&otherSlot:&firstSlot,!reverse);
        roster.Observe(81,reverse?&a:&b,reverse?&firstSlot:&otherSlot,reverse);
        roster.Finish();
        CHECK(!roster.Instance(81,&a) && !roster.Instance(81,&b));
        const auto next=observe(&a,&firstSlot,true);
        REQUIRE(next && next!=before);
        before=next;
    }
    REQUIRE(!observe(&a,&firstSlot,false));
    const auto enabled=observe(&a,&firstSlot,true);
    REQUIRE(enabled && enabled!=before);
    const auto moved=observe(&a,&otherSlot,true);
    REQUIRE(moved && moved!=enabled);
    const auto replaced=observe(&b,&otherSlot,true);
    REQUIRE(replaced && replaced!=moved);
    roster.Begin(); roster.Finish();
    CHECK(!roster.Instance(81,&b));
    const auto returned=observe(&b,&otherSlot,true);
    CHECK(returned && returned!=replaced);
    roster.Clear();
    CHECK(!roster.Instance(81,&b));
    CHECK(observe(&b,&otherSlot,true)!=returned);
}

TEST(Story_OvertakingWaypointRequiresMatchingLiveContinuation) {
    RouteInbox box;
    NpcState npc;
    npc.id=61; npc.screenplayPerformer=true; npc.generation=4; npc.flags=NpcFlag_Alive;
    NpcOwnership grant{61,NpcOwner_Host,4,false,true};
    box.Offer(npc,3,0xfffffff0u,1.,false);
    box.Offer(npc,3,12,1.04,true);
    box.Offer(npc,3,11,1.05,false);
    CHECK(!box.Take({62,NpcOwner_Host,4,false,true},1.06));
    const auto sample=box.Take(grant,1.1);
    REQUIRE(sample);
    CHECK(sample->stamp==12 && sample->received==1.04 && sample->late);
    CHECK(!box.Take(grant,1.11));
    for (auto wrong:{NpcOwnership{61,NpcOwner_Client,4,false,true},
                     NpcOwnership{61,NpcOwner_Host,5,false,true},
                     NpcOwnership{61,NpcOwner_Host,4,false,false}}) {
        box.Offer(npc,3,17,1.2,false);
        CHECK(!box.Take(wrong,1.25));
        CHECK(!box.Take(grant,1.3));
    }
    for (auto gen:{0u,2u,4u,5u}) {
        box.Offer(npc,gen,20,2.,false);
        CHECK(!box.Take(grant,2.1));
    }
    box.Offer(npc,3,21,3.,false);
    CHECK(!box.Take(grant,3.23));
    box.Offer(npc,3,23,4.,false);
    box.Clear();
    CHECK(!box.Take(grant,4.01));
    npc.flags=0;
    box.Offer(npc,3,24,4.,false);
    CHECK(!box.Take(grant,4.01));
    npc.flags=NpcFlag_Alive; npc.screenplayPerformer=false;
    box.Offer(npc,3,25,4.,false);
    CHECK(!box.Take(grant,4.01));
}

TEST(Story_OvertakingWaypointBoundedDuringRosterBurst) {
    RouteInbox box;
    NpcState npc;
    npc.storyPrincipal=true; npc.generation=2; npc.flags=NpcFlag_Alive;
    for (npc.id=1;npc.id<=RouteInbox::Limit+1;++npc.id)
        box.Offer(npc,1,1,1.,false);
    npc.id=RouteInbox::Limit+1;
    const NpcOwnership grant{npc.id,NpcOwner_Host,2,true,true};
    CHECK(!box.Take(grant,1.1));
    box.Offer(npc,1,2,1.3,false);
    REQUIRE(box.Take(grant,1.35));
}

TEST(Actors_LocalNativeLifetimeCannotTravelInANetworkSnapshot) {
    MsgNpcSnapshot packet;
    NpcState npc;
    npc.id=81;
    npc.localInstance=127;
    packet.npcs.push_back(npc);
    const auto bytes=Encode(packet);
    packet.npcs.front().localInstance=128;
    CHECK(Encode(packet)==bytes);
    REQUIRE(Decode(bytes,packet));
    CHECK(packet.npcs.size()==1 && packet.npcs.front().localInstance==0);
}

TEST(Actors_ObserverRebindsStreamedOrReplacedStoryActorWithoutLosingProgress) {
    for (const auto& scene:{c_Sapienza,c_Paris}) for (bool guest:{true,false}) {
        constexpr uint64_t id=0x1002;
        Duo d(2828+guest);
        d.HostLoads(scene,4); d.ClientLoads(scene,4,0.f);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& observer=guest?d.hostWorld:d.clientWorld;
        owner.npcs.at(id).localInstance=11;
        observer.npcs.at(id).localInstance=21;
        owner.npcs.at(id).storyPrincipal=observer.npcs.at(id).storyPrincipal=true;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        owner.speakers.push_back(id);
        owner.deviceChanges={{0,0,500,DeviceKind::StoryCompleted,true}};
        d.Step(2,false);
        REQUIRE(observer.puppets.contains(id) && observer.devices.contains(500));
        auto replacement=observer.npcs.at(id);
        observer.npcs.erase(id);
        d.Step(.65,false);
        CHECK(!observer.puppets.contains(id));
        owner.npcs.at(id).xf.pos.x+=3.f;
        ++replacement.localInstance;
        replacement.xf.pos.y+=5.f;
        observer.npcs.emplace(id,replacement);
        d.Step(1.5,false);
        REQUIRE(observer.puppets.contains(id));
        CHECK(Distance(owner.npcs.at(id).xf.pos,observer.npcs.at(id).xf.pos)<.5f);
        // Same logical ID was replaced between frames. The native switch belongs
        // to the old actor and the fresh instance starts with independent AI.
        observer.puppets.erase(id);
        ++observer.npcs.at(id).localInstance;
        observer.npcs.at(id).xf.pos.y+=4.f;
        d.Step(1.5,false);
        CHECK(observer.puppets.contains(id) && !owner.puppets.contains(id));
        CHECK(Distance(owner.npcs.at(id).xf.pos,observer.npcs.at(id).xf.pos)<.5f);
        CHECK(observer.deviceWrites[500]==1);
    }
}

TEST(LocalTestPartner_KeepTestPrivateAndProtectActiveSessions) {
    using namespace coop::hub;
    CHECK(Allowed(Action::AddBot,{})==Permit::Yes);
    CHECK(Allowed(Action::AddBot,{.active=true})==Permit::LeaveFirst);
    CHECK(Allowed(Action::AddBot,{.reconnecting=true})==Permit::LeaveFirst);
    CHECK(Allowed(Action::AddBot,{.busy=true})==Permit::Wait);
    Context local{.active=true,.connected=true,.host=true,.synced=true,.localTestPartner=true};
    for (auto action:{Action::Invite,Action::Copy,Action::CopyLan}) {
        CHECK(Allowed(action,local)==Permit::LocalOnly);
        CHECK(Allowed(action,{.host=true})==Permit::Yes);
    }
    CHECK(Allowed(Action::Ready,local)==Permit::Yes);
    CHECK(Allowed(Action::RemoveBot,local)==Permit::Yes);
}

TEST(LocalTestPartner_NoUnusedCrowdStreamsInTwoScenes) {
    FakeWorld game("host");
    SessionConfig cfg;
    Session host(game,cfg);
    TestPartner bot(cfg);
    double t=1.;
    bot.Connect(host,t);
    for (int count:{169,300}) {
        game.LoadScene(c_Paris,count,0.f);
        game.skeleton={-1,0,1}; game.pose.rotations.resize(3);
        for (auto& [id,n]:game.npcs) {
            n.xf.pos={0,3,0};
            game.npcPoses[id].rotations.resize(231);
        }
        bool captured=false;
        game.duringNpcWatch=[&]{captured=true;};
        host.OnLocalSceneLoaded();
        for (int i=0;i<750;++i) {
            t+=1./60.;
            host.Tick(t,1.f/60);
            bot.Tick(game,t,1.f/60);
        }
        CHECK(host.Synced() && bot.Synced() && game.remoteShown);
        CHECK(game.remotePoses>0 && !captured && game.watchedNpcs.empty());
        CHECK(host.Status().npcsPuppeted==0 && host.Status().npcsOwnedByClient==0);
        game.duringNpcWatch={};
        bot.RetireScene();
        host.OnLocalSceneUnloaded();
        game.UnloadScene();
    }
}

TEST(LocalTestPartner_ConnectFollowHoldChatMarkRescueReloadAndRemove) {
    for (bool joinInMission:{false,true}) {
        FakeWorld game("host");
        game.life=100;
        SessionConfig cfg;
        Session host(game,cfg);
        TestPartner bot(cfg);
        if (joinInMission) game.LoadScene(c_Paris,8,0.f);
        double t=1.;
        auto step=[&](int count) {
            for(int i=0;i<count;++i) {
                t+=1./60.;
                host.Tick(t,1.f/60);
                bot.Tick(game,t,1.f/60);
            }
        };
        bot.Connect(host,t);
        step(120);
        REQUIRE(host.Status().state==SessionState::Connected);
        CHECK(host.Status().peerName=="ECHO" && host.Status().localTestPartner);
        if (!joinInMission) {
            CHECK(!host.Synced());
            game.LoadScene(c_Paris,8,0.f);
            host.OnLocalSceneLoaded();
        }
        game.skeleton={-1,0,1};
        game.pose.rotations.resize(3);
        step(150);
        REQUIRE(host.Synced() && bot.Synced() && game.remoteShown);
        CHECK(game.remotePoses>0);
        CHECK(host.Status().peerStateKnown && host.Status().peerState.colour==0x6EC7FF);
        host.SendMissionEvent("Coop_ReadyCheck","");
        host.SendMissionEvent("WoC_Link","assist");
        for (int i=0;i<150;++i) { game.player.pos.x+=.08f;step(1); }
        step(60);
        const auto d=Distance(game.remoteXf.pos,game.player.pos);
        CHECK(d>2.f && d<4.f);
        CHECK(std::find(game.peerEvents.begin(),game.peerEvents.end(),"Coop_Ready:")!=game.peerEvents.end());
        CHECK(std::count(game.peerEvents.begin(),game.peerEvents.end(),"WoC_Link:ack")==1);
        host.SendChat("/stay"); step(30);
        REQUIRE(!game.chat.empty());
        const auto held=game.remoteXf.pos;
        for (int i=0;i<400;++i) { game.player.pos.x+=.14f;step(1); }
        host.SendChat("/mark");step(40);
        CHECK(Distance(held,game.remoteXf.pos)<.1f);
        CHECK(!game.marks.empty() && Distance(game.marks.back().second,held)<.1f);
        CHECK(host.Status().npcsOwnedByClient==0 && game.puppets.empty());
        host.SendChat("/follow");step(80);
        CHECK(Distance(game.remoteXf.pos,game.player.pos)<2.f);
        game.skeleton={-1,0,1,1};
        game.pose.rotations.resize(4);
        game.pose.pelvisPos.z=1;
        step(100);
        host.SendChat("/down");step(100);
        REQUIRE(host.Status().peerDown && host.Status().canHelp);
        const auto frames=game.remotePoses;
        game.pose.pelvisPos.z=.45f;
        game.assist=true;step(60);
        CHECK(game.remotePoses>frames && std::abs(game.remotePose.pelvisPos.z-.15f)<.025f);
        game.assist=false;step(45);
        CHECK(host.Status().peerDown && std::abs(game.remotePose.pelvisPos.z-.15f)<.025f);
        game.assist=true;step(165);game.assist=false;
        game.pose.pelvisPos.z=1;
        step(105);
        CHECK(!host.Status().peerDown && game.remotePose.pelvisPos.z>.95f);
        for (auto scene:{c_Paris,c_Sapienza}) {
            bot.RetireScene();host.OnLocalSceneUnloaded();game.UnloadScene();step(30);
            CHECK(!game.remoteShown && !bot.Synced());
            game.LoadScene(scene,6,0.f);game.player.pos={-51,3,7};
            host.OnLocalSceneLoaded();step(150);
            CHECK(host.Synced() && bot.Synced() && game.remoteShown);
            CHECK(Distance(game.remoteXf.pos,game.player.pos)<2.f);
        }
        host.Leave("test",t);
        CHECK(!host.Active() && !game.remoteShown && !host.Status().localTestPartner);
    }
}

TEST(Story_ParticipantRouteSurvivesAmbientScreenplayWithoutLockingAnotherActor) {
    for (const auto& map:{c_Sapienza,c_Paris,c_Miami}) {
        Duo d(7601); constexpr uint64_t id=0x1000;
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(id);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        for (auto& [key,n]:d.hostWorld.npcs) n.screenplayPerformer=true;
        auto& speaking=d.clientWorld.npcs.at(id);
        speaking.action={NpcTask::Dialogue,75};
        d.clientWorld.speakers={id};
        d.Step(1.,false);
        REQUIRE(d.hostWorld.puppets.contains(id));
        d.Step(6.,false);
        CHECK_MSG(d.hostWorld.puppets.contains(id),"ambient performer stole the participant after five seconds");
        // When the line ends its next scripted walk must still come from the participant.
        speaking.action={NpcTask::Approach,76};
        for (int j=0;j<20;++j) { speaking.xf.pos.x+=.18f; d.Step(.12,false); }
        d.Step(.7,false);
        CHECK_MSG(d.hostWorld.puppets.contains(id) && d.hostWorld.decisions.contains(id) &&
            d.hostWorld.decisions.at(id).object==76,"lost dialogue-to-walk transition");
        CHECK(d.clientWorld.puppets.contains(id+1));
        speaking.action={};
        d.Step(6.,false);
        CHECK_MSG(d.clientWorld.puppets.contains(id),"inactive route retained ownership");
    }
}

TEST(Story_ConfirmedNewPhaseReplacesEarlierGuestWalkButNotParallelDialogue) {
    for (const auto& map:{c_Sapienza,c_Paris,c_Miami}) {
        Duo d(7801);
        constexpr uint64_t a=0x1000,b=0x1001;
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        host.player.pos=guest.player.pos=FakeWorld::Center(a);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
        for (auto id:{a,b}) {
            host.npcs.at(id).screenplayPerformer=true;
            guest.npcs.at(id).action={NpcTask::Dialogue,id+300};
            guest.speakers.push_back(id);
        }
        d.Step(2.,false);
        REQUIRE(host.puppets.contains(a) && host.puppets.contains(b));
        d.net->config.loss=.12; d.net->config.duplicate=.12;
        MsgSceneDevice branch{0,0,100,DeviceKind::StoryRoute,true,0,101};
        MsgSceneDevice phase{0,0,102,DeviceKind::StoryRoute,true,0,103,101};
        MsgSceneDevice preset{0,0,ActorVariationKey(a),DeviceKind::ActorVariation,true,0,401,a};
        host.deviceChanges={branch,phase,preset};
        d.Step(.4,false);
        REQUIRE(host.devices.contains(102));
        auto& actor=host.npcs.at(a);
        actor.localStart={102,host.devices.at(100).revision,host.devices.at(102).revision};
        // The guest is still talking. Do not interrupt a real participant.
        d.Step(1.,false);
        CHECK(host.puppets.contains(a));
        actor.action={NpcTask::Approach,103};
        guest.npcs.at(a).action={NpcTask::Approach,999};
        guest.npcs.at(b).action={NpcTask::Approach,998};
        d.Step(1.7,false);
        CHECK_MSG(guest.puppets.contains(a) && !host.puppets.contains(a),"previous participant kept a competing destination");
        for (int j=0;j<20;++j) {
            actor.xf.pos.y+=.20f;
            guest.npcs.at(a).xf.pos.x+=.12f;
            d.Step(.12,false);
        }
        d.Step(1.,false);
        CHECK(guest.devices.at(preset.key).first==401);
        CHECK(guest.decisions.contains(a) && guest.decisions.at(a).object==103);
        CHECK(host.puppets.contains(b) && host.decisions.contains(b) && host.decisions.at(b).object==998);
        CHECK(guest.puppets.contains(a));
        CHECK(Distance(actor.xf.pos,guest.npcs.at(a).xf.pos)<.5f);
        // A later explicit guest interaction must supersede this same phase.
        guest.npcs.at(a).action={NpcTask::Dialogue,1000}; guest.speakers={a};
        d.Step(2.,false); guest.npcs.at(a).action={NpcTask::Acting,1001}; d.Step(5.,false);
        CHECK(host.puppets.contains(a) && host.decisions.contains(a) && host.decisions.at(a).object==1001);
    }
}

TEST(Story_EitherOrderOfPhaseAndGuestWalkWakesTheOwnerPass) {
    for (bool first:{false,true}) {
        SessionConfig config;
        config.ownerCheckInterval=1.;
        Duo d(7803,config);
        constexpr uint64_t id=0x1000;
        d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0.f);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.player.pos=guest.player.pos=FakeWorld::Center(id);
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
        auto& actor=host.npcs.at(id);
        actor.screenplayPerformer=true;
        guest.speakers={id};
        guest.npcs.at(id).action={first?NpcTask::Approach:NpcTask::Dialogue,31};
        d.Step(.35,false);
        REQUIRE(host.puppets.contains(id));
        host.deviceChanges={{0,0,100,DeviceKind::StoryRoute,true,0,101},
                            {0,0,102,DeviceKind::StoryRoute,true,0,103,101}};
        d.Step(.1,false);
        REQUIRE(host.devices.contains(102));
        actor.localStart={102,host.devices.at(100).revision,host.devices.at(102).revision};
        actor.action={NpcTask::Acting,103};
        if (!first) {
            d.Step(.1,false);
            CHECK(host.puppets.contains(id));
            guest.npcs.at(id).action={NpcTask::Approach,32};
        }
        // The normal one-second proximity scan is still in the future.
        d.Step(.35,false);
        CHECK(guest.puppets.contains(id));
        CHECK(guest.decisions.contains(id) && guest.decisions.at(id).object==103);
    }
}

TEST(Story_CancelledReenteredAndUnrelatedStepsCannotReclaimAWalk) {
    constexpr uint64_t id=0x1000;
    Duo d(7802); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.deviceView=guest.deviceView=1;
    host.player.pos=guest.player.pos=FakeWorld::Center(id);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
    guest.speakers={id};
    auto& actor=host.npcs.at(id);
    actor.screenplayPerformer=true;
    guest.npcs.at(id).action={NpcTask::Approach,401};
    d.Step(2.,false);
    REQUIRE(host.puppets.contains(id));
    REQUIRE(host.decisions.contains(id) && host.decisions.at(id).object==401);

    MsgSceneDevice root{0,0,10,DeviceKind::StoryRoute,true,0,11};
    MsgSceneDevice branch{0,0,100,DeviceKind::StoryRoute,true,0,101,11};
    MsgSceneDevice phase{0,0,102,DeviceKind::StoryRoute,true,0,103,101};
    MsgSceneDevice preset{0,0,ActorVariationKey(id),DeviceKind::ActorVariation,true,0,401,id};
    host.deviceChanges={root,branch,phase,preset};
    d.Step(1.,false);
    REQUIRE(host.devices.contains(102));
    const auto visit=host.devices.at(100).revision;
    const auto revision=host.devices.at(102).revision;
    actor.localStart={102,visit+1,revision}; d.Step(1.,false);
    CHECK(host.puppets.contains(id));
    actor.localStart={102,visit,revision+1}; d.Step(1.,false);
    CHECK(host.puppets.contains(id));
    actor.localStart={preset.key,visit,host.devices.at(preset.key).revision}; d.Step(1.,false);
    CHECK(host.puppets.contains(id));
    // The local poll sees the previous native start while an ancestor
    // has just left and then re-entered the same branch.
    auto cancel=root; cancel.first=14;
    host.deviceChanges={cancel}; d.Step(.3,false);
    actor.localStart={102,visit,revision}; d.Step(1.,false);
    CHECK(host.puppets.contains(id));
    host.deviceChanges={root,branch}; d.Step(1.,false);
    CHECK(host.puppets.contains(id));
    host.deviceChanges={phase}; d.Step(.5,false);
    CHECK(host.puppets.contains(id));
    actor.localStart={102,host.devices.at(100).revision,host.devices.at(102).revision};
    actor.action={NpcTask::Acting,103};
    d.Step(1.6,false);
    CHECK(guest.puppets.contains(id) && guest.decisions.contains(id) && guest.decisions.at(id).object==103);
}

TEST(Story_DelayedHandoffDoesNotAttachToAnotherActorInTheSameSlot) {
    for (const auto& map:{c_Sapienza,c_Paris,c_Miami}) for (bool gap:{true,false}) {
        Duo d(7602); constexpr uint64_t id=0x1000;
        d.HostLoads(map,1); d.ClientLoads(map,1,0.f);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.player.pos=guest.player.pos=FakeWorld::Center(id);
        host.npcs.at(id).localInstance=17;
        guest.npcs.at(id).localInstance=24;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        REQUIRE(guest.puppets.contains(id));
        d.net->config.minLatency=d.net->config.maxLatency=.25;
        guest.speakers={id}; d.Step(.1,false);
        auto replacement=host.npcs.at(id);
        ++replacement.localInstance;
        if (gap) {
            host.npcs.erase(id);
            d.Step(.6,false);
        }
        host.npcs[id]=replacement;
        d.Step(2.,false);
        CHECK_MSG(guest.puppets.contains(id) && !host.puppets.contains(id),"an older host stream lent its claim to a new actor");
        guest.speakers={id};
        d.Step(2.,false);
        CHECK_MSG(host.puppets.contains(id),"fresh claim failed after actor replacement");
    }
}

TEST(Story_AdmittedGuestLeaseRetiresOnHostReplacement) {
    Duo d(7612);
    constexpr uint64_t id=0x1000;
    d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0.f);
    d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(id);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
    d.clientWorld.speakers={id};
    d.clientWorld.npcs.at(id).action={NpcTask::Dialogue,75};
    d.Step(.8,false);
    REQUIRE(d.hostWorld.puppets.contains(id));
    auto& next=d.hostWorld.npcs.at(id);
    ++next.localInstance;
    next.screenplayPerformer=true;
    d.Step(.8,false);
    CHECK(d.clientWorld.puppets.contains(id) && !d.hostWorld.puppets.contains(id));
}

TEST(Story_ValidateScriptInstanceAndHostClock) {
    const SpeakerRequest request{3,0xfffffff0u,2.0};
    CHECK(request.Matches(3,0xffffff00u,8));
    CHECK(!request.Matches(4,0xffffff00u,8));
    CHECK(!request.Matches(3,2,8));
    CHECK(!request.Matches(3,0xffffff00u,0xffffffefu));
    Duo d(7610);
    constexpr uint64_t id=0x1000;
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(id);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
    auto& n=d.clientWorld.npcs.at(id);
    n.action={NpcTask::Dialogue,75};
    d.clientWorld.capturedSpeakers={{id,n.localInstance+1,75},{id,n.localInstance,74}};
    d.Step(.8,false);
    REQUIRE(d.clientWorld.puppets.contains(id));
    d.clientWorld.capturedSpeakers={{id,n.localInstance,75}};
    d.Step(.8,false);
    CHECK(d.hostWorld.puppets.contains(id));
}

TEST(Story_UnloadDuringDecisionInvalidatesRemainderOfBatch) {
    Duo d(7611);
    d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f);
    d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(0x1000);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
    auto& guest=d.clientWorld;
    bool fired=false;
    guest.duringDecision=[&]{
        fired=true;
        d.client.OnLocalSceneUnloaded();
        guest.UnloadScene();
    };
    for (auto& [id,n]:d.hostWorld.npcs) n.action={NpcTask::Dialogue,77};
    d.Step(.6,false);
    CHECK(fired);
    CHECK(guest.decisions.empty());
    CHECK(guest.puppets.empty());
}

TEST(Story_SpeakerClaimCannotOutliveTheLocalActorThatStartedIt) {
    for (const auto& map:{c_Sapienza,c_Paris}) for (bool guest:{true,false}) {
        Duo d(7521+guest);
        constexpr uint64_t id=0x1000;
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        auto& claimant=guest?d.clientWorld:d.hostWorld;
        auto& peer=guest?d.hostWorld:d.clientWorld;
        peer.player.pos=FakeWorld::Center(id);
        claimant.player.pos=peer.player.pos+Vec3{90.f,0.f,0.f};
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2.,false);
        REQUIRE(claimant.puppets.contains(id));
        auto old=claimant.npcs.at(id);
        claimant.npcs.erase(id);
        claimant.speakers={id,id};
        d.Step(.5,false);
        ++old.localInstance;
        claimant.npcs.emplace(id,old);
        d.Step(2.,false);
        CHECK_MSG(claimant.puppets.contains(id) && !peer.puppets.contains(id),"missing local speaker stole replacement");
        claimant.speakers={id};
        d.Step(2.,false);
        CHECK_MSG(!claimant.puppets.contains(id) && peer.puppets.contains(id),"fresh speaker was refused");
    }
}

TEST(Story_HostRefusesAnIncapacitatedSpeakerWithoutPoisoningTheNextVisit) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(7524);
        constexpr uint64_t id=0x1000;
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(id);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
        REQUIRE(d.clientWorld.puppets.contains(id));
        // A live announcement on the guest can coincide with a host-side incapacitation.
        d.hostWorld.npcs.at(id).flags |= NpcFlag_Pacified;
        d.client.ClaimNpc(id,d.t,5.,"guest speaker",true);
        d.Step(.25,false);
        for (auto* side:{&d.clientWorld,&d.hostWorld}) {
            side->npcs.at(id).flags=NpcFlag_Alive;
            ++side->npcs.at(id).localInstance;
        }
        d.Step(1.,false);
        CHECK_MSG(d.clientWorld.puppets.contains(id) && !d.hostWorld.puppets.contains(id),"rejected claim revived after wakeup");
        d.clientWorld.speakers={id};
        d.Step(1.,false);
        CHECK_MSG(d.hostWorld.puppets.contains(id) && !d.clientWorld.puppets.contains(id),"fresh interaction blocked");
    }
}

TEST(Story_SurvivingRouteWinsWhenItsFormerOwnerStreamsBackIn) {
    for (const auto& map:{c_Sapienza,c_Paris,c_Miami}) for (bool guest:{true,false}) {
        Duo d(7701+guest);
        constexpr uint64_t id=0x1000;
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        auto& original=guest?d.clientWorld:d.hostWorld;
        auto& survivor=guest?d.hostWorld:d.clientWorld;
        original.player.pos=survivor.player.pos=FakeWorld::Center(id);
        for (auto* world:{&original,&survivor}) {
            world->npcs.at(id).storyPrincipal=true;
            world->npcs.at(id+1).storyPrincipal=true;
        }
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
        original.speakers={id};
        original.npcs.at(id).action={NpcTask::Dialogue,75};
        d.Step(2.,false);
        REQUIRE(survivor.puppets.contains(id));
        auto old=original.npcs.at(id);
        original.npcs.erase(id);
        d.net->config.loss=.12;
        d.net->config.duplicate=.12;
        d.Step(5.5,false);
        CHECK_MSG(survivor.puppets.contains(id),"temporary gap took the current route away");
        d.Step(5.5,false);
        REQUIRE(!survivor.puppets.contains(id));
        auto& continued=survivor.npcs.at(id);
        continued.action={NpcTask::Approach,177};
        continued.xf.pos.y+=26.f;
        const auto destination=continued.xf.pos;
        d.Step(1.,false);
        ++old.localInstance;
        old.action={NpcTask::Acting,13};
        original.npcs.emplace(id,old);
        d.Step(4.,false);
        CHECK_MSG(original.puppets.contains(id) && !survivor.puppets.contains(id),
            "reloaded actor took ownership from the only live route");
        CHECK_MSG(Distance(original.npcs.at(id).xf.pos,destination)<.5f &&
            Distance(continued.xf.pos,destination)<.5f,"restored a stale location over a live walk");
        CHECK_MSG(original.decisions.contains(id) && original.decisions.at(id).object==177,
            "restored a stale action over the current approach");
        CHECK(d.clientWorld.puppets.contains(id+1) && !d.hostWorld.puppets.contains(id+1));
    }
}

TEST(Story_AnInterruptedWalkCanMoveBeforeTheIdleLeaseExpires) {
    for (bool guest:{true,false}) {
        Duo d(7705+guest);
        constexpr uint64_t id=0x1000;
        d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& follower=guest?d.hostWorld:d.clientWorld;
        owner.player.pos=follower.player.pos=FakeWorld::Center(id);
        owner.npcs.at(id).storyPrincipal=follower.npcs.at(id).storyPrincipal=true;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.8,false);
        owner.speakers={id};
        d.Step(2.,false);
        REQUIRE(follower.puppets.contains(id));
        auto& actor=owner.npcs.at(id);
        actor.action={NpcTask::Approach,77};
        for (int i=0;i<30;++i) {
            actor.xf.pos.y+=.16f;
            d.Step(.09,false);
        }
        const auto old=actor;
        owner.npcs.erase(id);
        d.Step(.7,false);
        CHECK(follower.puppets.contains(id));
        d.Step(3.,false);
        CHECK_MSG(!follower.puppets.contains(id),"waiting the full idle timeout despite a confirmed missing walker (guest=%d)",int(guest));
        auto& other=follower.npcs.at(id);
        other.action={NpcTask::Approach,78};
        other.xf.pos.y+=3.f;
        const auto landing=other.xf.pos;
        d.Step(.5,false);
        owner.npcs[id]=old;
        d.Step(1.,false);
        CHECK(owner.puppets.contains(id));
        CHECK(Distance(owner.npcs.at(id).xf.pos,landing)<.5f);
        CHECK(owner.decisions.contains(id) && owner.decisions.at(id).object==78);
    }
}

TEST(Story_SurvivingScreenplayDoesNotJumpBackToAmbientUponReturn) {
    constexpr uint64_t id=0x1000;
    Duo d(7709);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.player.pos=guest.player.pos=FakeWorld::Center(id);
    host.npcs.at(id).screenplayPerformer=true;
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
    auto displaced=host.npcs.at(id);
    host.npcs.erase(id);
    d.Step(10,false);
    auto& actor=guest.npcs.at(id);
    actor.screenplayPerformer=true;
    actor.action={NpcTask::Approach,72};
    actor.xf.pos.y+=22.f;
    d.Step(1.,false);
    host.npcs[id]=displaced;
    d.Step(6.,false);
    CHECK(host.puppets.contains(id) && !guest.puppets.contains(id));
    CHECK(host.decisions.contains(id) && host.decisions.at(id).object==72);
    actor.action={}; actor.screenplayPerformer=false;
    d.Step(3.,false);
    CHECK(!host.puppets.contains(id) && guest.puppets.contains(id));
}

TEST(Story_RouteHandoffIsFairWhenManyActorsUnload) {
    constexpr int count=111;
    Duo d(7780);
    d.HostLoads(c_Sapienza,count); d.ClientLoads(c_Sapienza,count,0);
    for (auto& [id,actor]:d.hostWorld.npcs) actor.storyPrincipal=true;
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
    auto old=d.hostWorld.npcs;
    d.hostWorld.npcs.clear();
    d.Step(14.,false);
    for (auto& [id,n]:d.clientWorld.npcs) n.xf.pos.y+=4.f;
    d.Step(1.,false);
    d.hostWorld.npcs=old;
    d.Step(3.,false);
    unsigned recovered=0;
    for (const auto& [id,n]:d.hostWorld.npcs) {
        if (d.hostWorld.puppets.contains(id) && !d.clientWorld.puppets.contains(id) &&
            std::abs(n.xf.pos.y-old.at(id).xf.pos.y-4.f)<.1f) ++recovered;
    }
    CHECK_MSG(recovered==count,"continuous streams %u / %d",recovered,count);
}

TEST(Story_StaleRouteDoesNotFollowAnObserverWhoCannotContinue) {
    constexpr uint64_t id=0x1000;
    for (bool pacified:{false,true}) {
        Duo d(7720+pacified);
        d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.player.pos=guest.player.pos=FakeWorld::Center(id);
        host.npcs.at(id).storyPrincipal=true;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        auto old=host.npcs.at(id);
        host.npcs.erase(id);
        if (pacified) guest.npcs.at(id).flags|=NpcFlag_Pacified;
        else guest.npcs.erase(id);
        d.Step(11.,false);
        host.npcs[id]=old;
        guest.npcs[id]=old;
        d.Step(2.,false);
        CHECK(!host.puppets.contains(id) && guest.puppets.contains(id));
    }
}

TEST(Story_OldRouteReportsCannotSurviveSceneChange) {
    Duo d(7722);
    constexpr uint64_t id=0x1000;
    d.HostLoads(c_Sapienza,1); d.ClientLoads(c_Sapienza,1,0);
    d.hostWorld.npcs.at(id).storyPrincipal=true;
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
    d.hostWorld.npcs.clear();
    d.Step(7.5,false);
    d.net->config.minLatency=.35; d.net->config.maxLatency=.38;
    d.Step(.7,false);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0);
    d.hostWorld.npcs.at(id).storyPrincipal=true;
    REQUIRE(d.StepUntilSynced(6)); d.Step(3.,false);
    CHECK(!d.hostWorld.puppets.contains(id) && d.clientWorld.puppets.contains(id));
}

TEST(Story_InitiatingSpeakerKeepsRouteAcrossMapsAndAnActorStreamGap) {
    for (const auto& scene:{c_Sapienza,c_Paris}) for (bool guest:{true,false}) {
        Duo d(2020+guest);
        d.HostLoads(scene,4); d.ClientLoads(scene,4,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& peer=guest?d.hostWorld:d.clientWorld;
        constexpr uint64_t id=0x1002;
        owner.speakers.push_back(id);
        owner.deviceChanges={{0,0,500,DeviceKind::StoryCompleted,true}};
        peer.deviceChanges={{0,0,501,DeviceKind::StoryCompleted,true}};
        d.Step(2,false);
        REQUIRE(peer.puppets.contains(id));
        CHECK(peer.devices.contains(500) && owner.devices.contains(501));
        // Owner still streams its player while this individual actor streams out.
        auto npc=owner.npcs.at(id);
        owner.npcs.erase(id);
        peer.player.pos=FakeWorld::Center(id);
        owner.player.pos=FakeWorld::Center(0x1000);
        d.Step(5.5,false);
        CHECK(peer.puppets.contains(id));
        owner.npcs.emplace(id,npc);
        owner.npcs.at(id).xf.pos.x+=2.f;
        d.Step(2,false);
        CHECK(peer.puppets.contains(id));
        CHECK(Distance(peer.npcs.at(id).xf.pos,owner.npcs.at(id).xf.pos)<.5f);
        owner.npcs.erase(id);
        d.Step(9,false);
        CHECK(!peer.puppets.contains(id));
    }
}

TEST(Authority_MissedHostHandoffRecoversAfterAsymmetricReadiness) {
    for (const auto& scene : {c_Sapienza, c_Paris}) {
        Duo d(2121);
        d.HostLoads(scene,4);
        d.ClientLoads(scene,4,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(3));
        constexpr uint64_t id=0x1002;
        d.client.ClaimNpc(id,d.t,1.0,"guest conversation",true);
        d.Step(3,false);
        REQUIRE(d.hostWorld.puppets.contains(id));

        d.clientWorld.inScene=false;
        d.Step(.3,false);
        REQUIRE(d.host.Synced() && !d.client.Synced());
        d.host.ClaimNpc(id,d.t,25.0,"host interaction",true);
        d.Step(1.,false);
        REQUIRE(!d.hostWorld.puppets.contains(id));
        d.hostWorld.npcs.at(id).xf.pos.x+=2.f;
        d.clientWorld.inScene=true;
        d.Step(6.,false);
        REQUIRE(d.clientWorld.puppets.contains(id));
        CHECK(Distance(d.hostWorld.npcs.at(id).xf.pos,d.clientWorld.npcs.at(id).xf.pos)<.5f);
    }
}

TEST(Authority_ClientSceneReentryRecoversGuestOwnedRouteAndNewEpochResetsIt) {
    Duo d(2122);
    d.HostLoads(c_Sapienza,4);
    d.ClientLoads(c_Sapienza,4,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    constexpr uint64_t id=0x1002;
    d.client.ClaimNpc(id,d.t,1.0,"story dialogue",true);
    d.Step(3,false);
    REQUIRE(d.hostWorld.puppets.contains(id));
    d.client.OnLocalSceneUnloaded();
    d.clientWorld.inScene=false;
    d.Step(.4,false);
    d.ClientLoads(c_Sapienza,4,0.f);
    REQUIRE(d.StepUntilSynced(4));
    d.Step(5,false);
    REQUIRE(d.hostWorld.puppets.contains(id));
    CHECK(!d.clientWorld.puppets.contains(id));
    d.clientWorld.npcs.at(id).xf.pos.x+=2.f;
    d.Step(1,false);
    CHECK(Distance(d.hostWorld.npcs.at(id).xf.pos,d.clientWorld.npcs.at(id).xf.pos)<.5f);

    d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
    REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
    CHECK(!d.hostWorld.puppets.contains(id));
    CHECK(d.clientWorld.puppets.contains(id));
}

TEST(Story_OnlyTypedAllInputsAndExactStageGatesAreRequired) {
    using namespace story;
    CHECK(DependentGate(0x7A3CF89D6F4FFD61ull)==StageDone);
    CHECK(DependentGate(0x8F7F67608FD39DC9ull)==StageOpen);
    CHECK(DependentGate(0x8EB9CE6306A06530ull)==TempDone);
    CHECK(DependentGate(0x2DD21F9CFE34FAB2ull)==TempOpen);
    CHECK(DependentGate(0x7CA02802F4029756ull)==CompletedOnce);
    CHECK(DependentGate(0x4B281F9344171303ull)==CompletedOnce);
    CHECK(AllInputs("ZValueBool_Operation_Signal.EEvaluationType",0));
    CHECK(AllInputs("ZValueBool_Operation::EEvaluationType",0));
    for (int other:{1,2,3,4,5,-1}) CHECK(!AllInputs("ZValueBool_Operation.EEvaluationType",other));
    CHECK(!AllInputs("ZValueInt_Comparator.EEvaluationType",0));
}

TEST(Story_MissingMandatoryConditionDelaysOnlyItsOwnAcceptedStage) {
    for (bool guest:{true,false}) {
        Duo d(2525+guest);
        d.HostLoads(c_Sapienza,4); d.ClientLoads(c_Sapienza,4,0.f);
        auto& delayed=guest ? d.hostWorld : d.clientWorld;
        auto& sender=guest ? d.clientWorld : d.hostWorld;
        delayed.deviceView=5;
        delayed.requiredFacts={{92,{91}},{94,{96}}};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        sender.deviceChanges={{0,0,92,DeviceKind::StoryCompleted,true},
            {0,0,93,DeviceKind::StoryStage,true},{0,0,94,DeviceKind::StoryStage,true},
            {0,0,91,DeviceKind::StoryPrerequisite,true}};
        d.Step(2,false);
        REQUIRE(delayed.devices.contains(91) && delayed.devices.contains(93) && delayed.devices.contains(94));
        CHECK(!delayed.devices.contains(92));
        CHECK(delayed.devices.at(91).revision<delayed.devices.at(93).revision);
        delayed.prerequisiteState[91]=story::State::Clear;
        d.Step(3,false);
        CHECK(!delayed.devices.contains(92));
        delayed.prerequisiteState[91]=story::State::Set;
        d.Step(3,false);
        REQUIRE(delayed.devices.contains(92));
        CHECK(delayed.deviceWrites[92]==1 && delayed.deviceWrites[93]==1);

        delayed.deviceView=9; delayed.devices.clear();
        delayed.prerequisiteState.clear();
        d.Step(3,false);
        CHECK(!delayed.devices.contains(92) && delayed.devices.contains(93));
        d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
        delayed.devices.clear(); delayed.prerequisiteState[91]=story::State::Set;
        REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
        CHECK(!delayed.devices.contains(92));
    }
}

TEST(Story_ReindexBudgetsAFullPageOfIndependentAndWaitingBranches) {
    Duo d(2526);
    d.HostLoads(c_Sapienza,4); d.ClientLoads(c_Sapienza,4,0.f);
    auto& receiver=d.clientWorld;
    receiver.deviceView=0;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    // Deliver in small groups through the normal host/network entry point.
    for (uint64_t group=0;group<8;++group) {
        for (uint64_t i=group*8;i<group*8+8;++i) {
            const uint64_t fact=1000+i, stage=2000+i;
            receiver.requiredFacts[stage]={fact};
            receiver.prerequisiteState[fact]=i%2 ? story::State::Clear : story::State::Set;
            d.hostWorld.deviceChanges.push_back({0,0,stage,DeviceKind::StoryCompleted,true});
            d.hostWorld.deviceChanges.push_back({0,0,fact,DeviceKind::StoryPrerequisite,true});
        }
        d.Step(.4,false);
    }
    d.Step(2,false);
    REQUIRE(receiver.devices.empty() && d.hostWorld.devices.size()==128);
    receiver.deviceView=3;
    for (unsigned frame=0;frame<32;++frame) {
        const auto before=receiver.devices.size();
        d.Step(d.dt,false);
        CHECK(receiver.devices.size()-before<=16);
    }
    REQUIRE(receiver.devices.size()==96);
    for (auto& [key,observation]:receiver.prerequisiteState) observation=story::State::Set;
    for (unsigned frame=0;frame<200;++frame) {
        const auto before=receiver.devices.size();
        d.Step(d.dt,false);
        CHECK(receiver.devices.size()-before<=16);
    }
    REQUIRE(receiver.devices.size()==128);
    for (const auto& [key,count]:receiver.deviceWrites) CHECK(count==1);
}

TEST(Story_CompletedOutputAcceptsOnlyAnObservedPositiveWitness) {
    using S=story::State;
    for (auto v:{S::Unknown,S::Clear,S::Set})
        CHECK(story::CompletedValue(S::Set,v,v)==S::Set);
    CHECK(story::CompletedValue(S::Unknown,S::Set,S::Set)==S::Set);
    CHECK(story::CompletedValue(S::Unknown,S::Clear,S::Set)==S::Unknown);
    CHECK(story::CompletedValue(S::Clear,S::Unknown,S::Set)==S::Unknown);
    CHECK(story::CompletedValue(S::Clear,S::Unknown,S::Clear)==S::Clear);
    CHECK(story::BooleanEvaluation("ZValueBool_Operation.EEvaluationType",2,2));
    CHECK(!story::BooleanEvaluation("ZValueBool_Operation.EEvaluationType",0,2));
}

TEST(Story_PublicRevealAndMissionOnlyConsumersCanDifferOnTheSameHostFact) {
    using S=story::State;
    CHECK(story::RevealValue(S::Unknown,S::Set)==S::Set);
    CHECK(story::RevealValue(S::Set,S::Clear)==S::Set);
    CHECK(story::RevealValue(S::Clear,S::Clear)==S::Clear);
    CHECK(story::RevealValue(S::Clear,S::Unknown)==S::Unknown);
    Duo d(2628);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
    auto& guest=d.clientWorld;
    guest.deviceView=5;
    guest.prerequisiteFacts[2001]=1001;
    guest.requiredFacts={{1002,{1001}},{1003,{2001}}};
    guest.prerequisiteState={{2001,S::Set},{1001,S::Clear}};
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    d.hostWorld.deviceChanges={{0,0,1001,DeviceKind::Story,true},{0,0,1002,DeviceKind::StoryCompleted,true},
        {0,0,1003,DeviceKind::StoryCompleted,true}};
    d.Step(2,false);
    CHECK(guest.devices.contains(1003) && !guest.devices.contains(1002));
    guest.prerequisiteState[1001]=S::Set; d.Step(.25,false);
    CHECK(guest.deviceWrites[1002]==1 && guest.deviceWrites[1003]==1);
}

TEST(Story_CyclicWaitsRetainIncomingAndOutgoingIndependentRequirements) {
    story::Dependencies g{{1,{1,2,9}},{2,{3}},{3,{1,7}},{4,{1,3}},{6,{7}},{7,{6,9}}};
    CHECK(story::RemoveCyclicWaits(g)==6);
    CHECK(g.at(1)==std::vector<uint64_t>({9}) && g.at(2).empty());
    CHECK(g.at(3)==std::vector<uint64_t>({7}) && g.at(4)==std::vector<uint64_t>({1,3}));
    CHECK(g.at(6).empty() && g.at(7)==std::vector<uint64_t>({9}));
    story::Dependencies chain;
    for (uint64_t i=1;i<=2000;++i) chain[i]={i+1};
    CHECK(story::RemoveCyclicWaits(chain)==0);
}

TEST(Story_ObservedPredecessorWakesDependentStagesOnBothRoles) {
    for (bool guest:{true,false}) {
        Duo d(2626+guest);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        auto& sender=guest ? d.clientWorld : d.hostWorld;
        auto& receiver=guest ? d.hostWorld : d.clientWorld;
        receiver.deviceView=7;
        receiver.requiredFacts={{102,{101}},{103,{101,102}},{105,{101}}};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        sender.deviceChanges={{0,0,101,DeviceKind::Story,true},{0,0,102,DeviceKind::StoryCompleted,true},
            {0,0,103,DeviceKind::StoryCompleted,true},{0,0,104,DeviceKind::StoryStage,true},
            {0,0,105,DeviceKind::StoryCompleted,true}};
        d.Step(2,false);
        REQUIRE(receiver.devices.contains(101) && receiver.devices.contains(104));
        CHECK(!receiver.devices.contains(102) && !receiver.devices.contains(103) && !receiver.devices.contains(105));
        receiver.prerequisiteState[101]=story::State::Set;
        d.Step(.25,false);
        CHECK(receiver.devices.contains(102) && receiver.devices.contains(105));
        CHECK(!receiver.devices.contains(103));
        // The parent's completion arm becomes true while its unlock arm is
        // locally unavailable. Both accepted facts are required by the export.
        receiver.prerequisiteState[101]=story::State::Clear;
        receiver.prerequisiteState[102]=story::State::Set;
        d.Step(.25,false);
        CHECK(!receiver.devices.contains(103));
        receiver.prerequisiteState[101]=story::State::Set;
        d.Step(.25,false);
        CHECK(receiver.deviceWrites[103]==1 && receiver.deviceWrites[102]==1 && receiver.deviceWrites[105]==1);
    }
}

TEST(Story_TerminalOutcomeEvidenceCannotConfirmAnUnobservedBranch) {
    using T=story::Terminal;
    using A=ProjectionResult;
    CHECK(story::CompareTerminal(T::Finished,17,T::Finished,0)==A::Unobservable);
    CHECK(story::CompareTerminal(T::Finished,17,T::Finished,17)==A::Confirmed);
    CHECK(story::CompareTerminal(T::Finished,17,T::Finished,9)==A::Conflict);
    CHECK(story::CompareTerminal(T::Finished,0,T::Finished,9)==A::Confirmed);
    CHECK(story::CompareTerminal(T::Finished,0,T::Finished,0)==A::Confirmed);
    CHECK(story::CompareTerminal(T::Finished,0,T::Disabled,0)==A::Conflict);
    CHECK(story::CompareTerminal(T::Finished,0,T::None,0)==A::Unobservable);
}

TEST(Story_TerminalGateRetriesOnlyAConfirmedClearAndStopsAfterThreeWrites) {
    using S=story::State;
    story::TerminalDelivery gate;
    CHECK(gate.Write(0.,S::Clear));
    CHECK(!gate.Write(.4,S::Clear));
    CHECK(gate.Write(.5,S::Clear));
    CHECK(gate.Write(1.5,S::Clear));
    CHECK(!gate.Write(3.,S::Clear) && gate.retired);
    for (const auto evidence : {S::Set,S::Unknown}) {
        story::TerminalDelivery observed;
        CHECK(!observed.Write(0.,evidence));
        CHECK(!observed.Write(4.,S::Clear));
    }
}

TEST(Story_TerminalsCommitOncePerInstanceAndSurviveSaveAndGuestReturn) {
    using T=story::Terminal;
    CHECK(story::NativeTerminal(false,false,true)==T::Disabled);
    CHECK(story::NativeTerminal(false,true,false)==T::Failed);
    CHECK(story::NativeTerminal(true,true,false)==T::None);
    for (bool guestFirst : {true,false}) {
        Duo d(2222+guestFirst);
        d.HostLoads(c_Sapienza,4); d.ClientLoads(c_Sapienza,4,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        const auto terminal=[](uint64_t story,T role,uint64_t branch) {
            return MsgSceneDevice{0,0,story,DeviceKind::StoryTerminal,true,0,uint64_t(role),branch};
        };
        auto& first=guestFirst ? d.clientWorld : d.hostWorld;
        auto& second=guestFirst ? d.hostWorld : d.clientWorld;
        auto result=terminal(701,guestFirst?T::Failed:T::Finished,100);
        auto conflict=terminal(701,guestFirst?T::Finished:T::Failed,101);
        CHECK(!terminal(701,T::None,0).Valid());
        CHECK(!terminal(701,static_cast<T>(4),0).Valid());
        CHECK(terminal(701,T::Finished,0).Valid());
        first.deviceChanges={result,result,terminal(703,T::Failed,0)};
        second.deviceChanges={terminal(702,T::Disabled,102)};
        d.Step(1.,false);
        REQUIRE(d.hostWorld.devices.contains(701) && d.clientWorld.devices.contains(702));
        second.deviceChanges={conflict,terminal(701,static_cast<T>(result.first),103)};
        d.Step(1.,false);
        for (auto world : {&d.hostWorld,&d.clientWorld}) {
            CHECK(world->devices.at(701).first==result.first && world->devices.at(701).second==100);
            CHECK(world->devices.at(702).first==uint64_t(T::Disabled));
            CHECK(world->deviceWrites[701]==1);
            CHECK(world->devices.at(703).first==uint64_t(T::Failed) && world->devices.at(703).second==0);
        }
        auto save=d.host.CaptureSave(); REQUIRE(!save.empty());
        d.hostWorld.devices.clear(); d.clientWorld.devices.clear();
        REQUIRE(d.host.LoadSave(save,true,true)); d.Step(4,false);
        REQUIRE(d.hostWorld.devices.contains(701) && d.clientWorld.devices.contains(701));
        CHECK(d.hostWorld.devices.at(701).first==result.first && d.clientWorld.devices.at(701).second==100);
        d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
        REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        d.clientWorld.deviceChanges={conflict}; d.Step(1.,false);
        CHECK(d.hostWorld.devices.at(701).second==101);
    }
}

TEST(Story_LocalProjectionRecoversAcrossDisabledViewsLateBindingsAndMissionChanges) {
    for (bool guest : {true,false}) {
        Duo d(2323+guest);
        d.HostLoads(c_Sapienza,4); d.ClientLoads(c_Sapienza,4,0.f);
        auto& delayed=guest ? d.clientWorld : d.hostWorld;
        auto& sender=guest ? d.hostWorld : d.clientWorld;
        delayed.deviceView=0;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        sender.deviceChanges={{0,0,81,DeviceKind::StoryCompleted,true},
            {0,0,82,DeviceKind::StoryPrerequisite,true},{0,0,83,DeviceKind::StoryStage,true}};
        d.Step(2,false);
        CHECK(delayed.deviceWrites[81]==0 && delayed.projectionAttempts.empty());
        delayed.missingDevices.insert(83);
        delayed.deviceView=7;
        d.Step(.5,false);
        REQUIRE(delayed.storyOrder==std::vector<uint64_t>({82,81}));
        CHECK(delayed.projectionAttempts[83]==1 && !delayed.devices.contains(83));
        delayed.missingDevices.clear();
        d.Step(3,false);
        CHECK(delayed.deviceWrites[83]==1 && delayed.projectionAttempts[83]==2);
        d.Step(4,false);
        CHECK(delayed.deviceWrites[81]==1 && delayed.deviceWrites[83]==1);

        delayed.deviceView=9;
        delayed.storyOrder.clear(); delayed.devices.clear();
        d.Step(1.,false);
        REQUIRE(delayed.storyOrder==std::vector<uint64_t>({82,81,83}));
        delayed.deviceView=0;
        sender.deviceChanges={{0,0,84,DeviceKind::StoryCompleted,true}};
        d.Step(1.,false);
        d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
        delayed.devices.clear(); delayed.deviceView=11;
        REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
        CHECK(delayed.devices.empty() && delayed.deviceWrites[84]==0);
    }
}

TEST(Story_SapienzaLegacyStagesAreInstanceScopedAndBidirectional) {
    const auto child=[](uint64_t root,uint64_t id){return (root^id)*0x100000001B3ull+0x9E3779B97F4A7C15ull;};
    for (bool guest:{true,false}) {
        Duo d(6017+guest);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        auto& sender=guest?d.client:d.host;
        constexpr uint64_t group=45678;
        for (int i=0;i<5;++i) {
            constexpr uint64_t instances[]={story::CourierStage,0xBBD134EBA0AE211Full,0xACDA8832A3E2232Aull,
                0x2D8C13748B5218D6ull,0x73E27C79975A8A7Eull};
            const auto parent=child(group,instances[i]);
            CHECK(parent!=child(group+1,instances[i]));
            auto key=child(parent,story::TempDone);
            CHECK(!to.devices.contains(key));
            from.deviceChanges={{0,0,key,DeviceKind::StoryCompleted,true},{0,0,key,DeviceKind::StoryCompleted,true}};
            d.Step(.5,false);
            CHECK(to.devices.contains(key) && to.deviceWrites[key]==1);
            CHECK(!to.devices.contains(child(parent,story::TempOpen)));
        }
        sender.SendMissionEvent("Coop_StoryVisit","unrelated");
        sender.SendMissionEvent("Coop_StoryVisit","octopus.grave");
        d.Step(.5,false);
        CHECK(std::count(to.peerEvents.begin(),to.peerEvents.end(),"Coop_StoryVisit:octopus.grave")==0);
        const auto request=child(group,story::GraveSetter);
        from.deviceChanges={{0,0,request,DeviceKind::StoryPrerequisite,true},{0,0,request,DeviceKind::StoryPrerequisite,true}};
        d.Step(.5,false);
        CHECK(to.devices.contains(request) && to.deviceWrites[request]==1);
        CHECK(std::count(to.peerEvents.begin(),to.peerEvents.end(),"Coop_StoryVisit:unrelated")==0);
    }
}

TEST(PartnerEffects_FlashWaitsForCorrectVisualAndExpires) {
    sound::FlashQueue q;
    q.Push({123,'S'},0);
    CHECK(!q.Take(456,.01) && q.Take(123,.10) && !q.Take(123,.11));
    q.Push({456,'B'},1);
    CHECK(!q.Take(456,1.3));
    q.Push({456,'H'},2);
    CHECK(q.Take(456,2.1));
    q.Push({456,'E'},3);
    CHECK(!q.Take(456,3.01));
}

TEST(Session_NpcOwnershipFollowsThePlayers) {
    Duo d(33);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);

    // Each runs the NPCs near them; the other plays them as puppets.
    CHECK(!d.hostWorld.puppets.count(0x1000) && d.clientWorld.puppets.count(0x1000));
    CHECK(!d.clientWorld.puppets.count(0x1009) && d.hostWorld.puppets.count(0x1009));

    // The client walks over to NPC 0: it changes hands.
    d.clientWorld.player.pos = FakeWorld::Center(0x1000);
    d.hostWorld.player.pos = FakeWorld::Center(0x1009);
    d.Step(9.0); // past ownerHoldTime (8 s) from the first hand-over
    CHECK(d.hostWorld.puppets.count(0x1000) && !d.clientWorld.puppets.count(0x1000));
    CHECK(d.clientWorld.puppets.count(0x1009) && !d.hostWorld.puppets.count(0x1009));

    float s_Worst = 0.f;
    for (const auto& [id, npc] : d.hostWorld.npcs)
        s_Worst = std::max(s_Worst, Distance(npc.xf.pos, d.clientWorld.npcs[id].xf.pos));

    CHECK_MSG(s_Worst < 1.0f, "worst disagreement %.2f m", s_Worst);

    // Out of sync: nobody's NPCs are puppets any more.
    d.client.Leave("bye", d.t);
    d.Step(1.0);
    CHECK(d.hostWorld.puppets.empty());
}

TEST(Session_NpcsComeBackWhenThePlayersMeet) {
    Duo d(37);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    REQUIRE(d.hostWorld.puppets.count(0x1009));

    // The client comes over and stands beside the host: the host runs every NPC again.
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Step(9.0); // past ownerHoldTime (8 s)
    CHECK_MSG(d.hostWorld.puppets.empty(), "%zu puppets left on the host", d.hostWorld.puppets.size());
    CHECK(d.clientWorld.puppets.size() == d.clientWorld.npcs.size());
}

// An NPC the host runs but doesn't have in its mission (pooled NPCs come in at different times in
// each game): the client's copy keeps its own AI instead of standing frozen as a puppet.
TEST(Session_NpcNobodySendsKeepsItsOwnAi) {
    Duo d(43);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.hostWorld.npcs.erase(0x1005);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    CHECK(d.clientWorld.puppets.count(0x1001));
    CHECK(!d.clientWorld.puppets.count(0x1005));

    // It walks on by itself.
    const Vec3 s_Before = d.clientWorld.npcs[0x1005].xf.pos;
    d.Step(1.0);
    CHECK(Distance(s_Before, d.clientWorld.npcs[0x1005].xf.pos) > 0.5f);

    // The host's game brings it in: from then on it is the host's puppet.
    d.hostWorld.npcs[0x1005] = d.clientWorld.npcs[0x1005];
    d.Step(2.0);
    CHECK(d.clientWorld.puppets.count(0x1005));

    // It leaves the host's mission again: its own AI once its positions have stopped coming.
    d.hostWorld.npcs.erase(0x1005);
    d.Step(6.5);
    CHECK(!d.clientWorld.puppets.count(0x1005));
}

static bool HasLogLine(const FakeWorld& w, const std::string& needle);

// A puppet the game won't let us place (seen in game: one went 30 m off while placed every frame)
// runs its own AI here a while, and is tried as a puppet again after.
TEST(Session_SightingStaysCloseAcrossTheFarRange) {
    SessionConfig cfg;
    cfg.npcFarRange=1.f;
    cfg.ownerCheckInterval=.5;
    cfg.npcInterval=1./15.;
    Duo d(808,cfg,cfg);
    d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0.f);
    auto& guard=d.hostWorld.npcs.at(0x1001);
    d.hostWorld.player.pos=guard.xf.pos;
    d.clientWorld.player.pos=guard.xf.pos+Vec3{40,0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(2)); d.Step(1,false);
    d.host.ReportSighting(guard.id,d.t);
    const auto start=guard.xf.pos;
    const double began=d.t;
    float error=0;
    d.onStep=[&](double now){
        const float elapsed=float(now-began);
        if(elapsed>.55f)error=std::max(error,Distance(guard.xf.pos,d.clientWorld.npcs.at(guard.id).xf.pos));
        guard.xf.pos=start+Vec3{elapsed*4.f,0,0};
    };
    d.Step(1.65,false);
    CHECK_MSG(error<.65f,"alert movement lag %.3f m",error);
}

TEST(Session_LargeDivergenceRetriesFromFreshOwnerPosition) {
    SessionConfig cfg;
    cfg.unfollowDrift=3.f; cfg.unfollowTime=100.; cfg.unfollowTimeMax=160.;
    Duo d(44,cfg,cfg);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
    d.hostWorld.player.pos=FakeWorld::Center(0x1000);
    d.clientWorld.player.pos=d.hostWorld.player.pos+Vec3{1,0,0};
    d.clientWorld.unplaceable.insert(0x1001);
    d.Start(); REQUIRE(d.StepUntilSynced(2)); d.Step(9);
    REQUIRE(!d.clientWorld.puppets.contains(0x1001));
    d.clientWorld.unplaceable.clear();
    auto& host=d.hostWorld.npcs.at(0x1001).xf.pos;
    auto& guest=d.clientWorld.npcs.at(0x1001).xf.pos;
    guest=host+Vec3{35,0,0};
    d.Step(12,false);
    CHECK(d.clientWorld.puppets.contains(0x1001));
    CHECK(Distance(host,guest)<.05f);
}

TEST(Session_SightingReacquiresActorBeforeNormalUnfollowTimeout) {
    SessionConfig cfg; cfg.unfollowDrift=3.f;
    Duo d(44,cfg,cfg);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
    d.hostWorld.player.pos=FakeWorld::Center(0x1000);
    d.clientWorld.player.pos=d.hostWorld.player.pos+Vec3{1,0,0};
    d.clientWorld.unplaceable.insert(0x1001);
    d.Start(); REQUIRE(d.StepUntilSynced(2)); d.Step(9);
    REQUIRE(!d.clientWorld.puppets.contains(0x1001));
    d.clientWorld.unplaceable.clear();
    d.host.ReportSighting(0x1001,d.t);
    d.Step(.25,false);
    CHECK(d.clientWorld.puppets.contains(0x1001));
    CHECK(Distance(d.hostWorld.npcs.at(0x1001).xf.pos,d.clientWorld.npcs.at(0x1001).xf.pos)<.05f);
}

TEST(Session_PuppetThatWontStayPutRunsItsOwnAi) {
    // The fake world's unplaceable NPC walks its own small circle (5-11 m): the drift limit for that.
    SessionConfig s_Cfg;
    s_Cfg.unfollowDrift = 3.f;
    Duo d(44, s_Cfg, s_Cfg);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.clientWorld.unplaceable.insert(0x1001);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(1.0);
    CHECK(d.clientWorld.puppets.count(0x1000));
    d.Step(8.0);
    CHECK(HasLogLine(d.clientWorld, "1001 doesn't stay where it is put"));
    CHECK(!d.clientWorld.puppets.count(0x1001));
    CHECK(d.clientWorld.puppets.count(0x1000)); // the others stay puppets

    // A while later it is tried again (here it still won't, so it goes back to its own AI).
    d.clientWorld.unplaceable.clear();
    d.Step(22.0);
    CHECK(d.clientWorld.puppets.count(0x1001));
}

// Players crossing back and forth by an NPC: it changes hands at most once in ownerHoldTime (each
// change wakes an AI with old orders: flipping NPCs slid and walked through walls).
TEST(Session_NpcOwnershipHoldsAWhile) {
    Duo d(47);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(6.0);
    REQUIRE(!d.hostWorld.puppets.count(0x1000));

    int s_Flips = 0;
    bool s_Was = false;
    d.onStep = [&](double) {
        const bool s_Is = d.hostWorld.puppets.count(0x1000) != 0;
        s_Flips += s_Is != s_Was ? 1 : 0;
        s_Was = s_Is;
    };

    for (int i = 0; i < 4; ++i) {
        std::swap(d.hostWorld.player.pos, d.clientWorld.player.pos);
        d.Step(1.0);
    }

    d.onStep = nullptr;
    CHECK_MSG(s_Flips == 1, "%d changes in 4 s", s_Flips);

    // The players are back where they started: once the hold is over, it is the host's again.
    d.Step(6.0);
    CHECK(!d.hostWorld.puppets.count(0x1000));
}

static bool HasLogLine(const FakeWorld& w, const std::string& needle) {
    for (const auto& s_Line : w.logLines)
        if (s_Line.find(needle) != std::string::npos)
            return true;

    return false;
}

// The sync check: each game sends where it has every NPC; the other says how far apart they are,
// and why for the worst ones. All in the same place when sharing works.
TEST(NpcCheck_RoundRequiresDistinctConsistentPagesAndHandlesWrap) {
    NpcCheckPages pages;
    MsgNpcCheck page;
    page.round=65535; page.total=100; page.parts=3; page.part=2;
    CHECK(pages.Accept(page));
    CHECK(!pages.Accept(page));
    page.part=0; page.total=99; CHECK(!pages.Accept(page));
    page.total=100; page.parts=2; CHECK(!pages.Accept(page));
    page.parts=3; page.round=0; CHECK(!pages.Accept(page));
    page.round=65535; CHECK(pages.Accept(page));
    CHECK(!pages.AllPages());
    page.part=1; CHECK(pages.Accept(page));
    CHECK(pages.AllPages());
    CHECK(NpcCheckPages::Newer(0,65535));
    CHECK(!NpcCheckPages::Newer(65535,0));
    CHECK(!NpcCheckPages::Newer(17,17));
    CHECK(!NpcCheckPages::Newer(16,17));
}

TEST(Session_LostCheckPageDoesNotInventMissingActors) {
    constexpr unsigned count=120;
    Duo d(2728);
    d.HostLoads(c_Miami,count); d.ClientLoads(c_Miami,count,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    d.net->config={.03,.12,.25,.12,false};
    bool partial=false;
    for (unsigned i=0;i<600 && !partial;++i) {
        d.Step(.1,false);
        const auto report=d.host.Status().npcCheck;
        if (report.at>0. && !report.complete && report.compared>0 && report.compared<count) {
            partial=true;
            CHECK(report.onlyOurs==0 && report.onlyTheirs==0);
        }
    }
    REQUIRE(partial);
    d.net->config={};
    d.clientWorld.npcs.erase(0x1000);
    d.Step(22.,false);
    const auto report=d.host.Status().npcCheck;
    CHECK(report.complete && report.onlyOurs==1 && report.compared==count-1);
}

TEST(Session_SyncCheckMeasuresHowFarApartTheGamesAre) {
    Duo d(53);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(16.0);

    auto s_Report = d.host.Status().npcCheck;
    REQUIRE(s_Report.at > 0.0);
    CHECK_MSG(s_Report.compared == 10 && s_Report.same == 10, "%zu compared, %zu same", s_Report.compared, s_Report.same);
    CHECK(d.client.Status().npcCheck.same == 10);

    // A puppet on the client that won't stay where it is put walks off: the host's check finds it
    // out of place, and says the host runs it and it is a puppet on the client.
    d.clientWorld.unplaceable.insert(0x1003);
    d.clientWorld.npcs[0x1003].xf.pos = d.clientWorld.npcs[0x1003].xf.pos + Vec3 { 30.f, 0.f, 0.f };
    // And an NPC only the host's game has.
    d.clientWorld.npcs.erase(0x1007);
    d.Step(11.0);

    // Large route divergence stays authoritative even if the native setter still fails.
    s_Report = d.host.Status().npcCheck;
    CHECK_MSG(s_Report.onlyOurs == 1 && s_Report.same == 8, "%zu same, %zu only the host's", s_Report.same, s_Report.onlyOurs);
    CHECK_MSG(s_Report.worst.find("0000000000001003") != std::string::npos && s_Report.worst.find("there a puppet") != std::string::npos,
        "worst: %s", s_Report.worst.c_str());
    CHECK(d.clientWorld.puppets.contains(0x1003));
    d.clientWorld.unplaceable.clear();
    d.Step(.5,false);
    CHECK(Distance(d.clientWorld.npcs.at(0x1003).xf.pos,d.hostWorld.npcs.at(0x1003).xf.pos)<1.f);
    CHECK(HasLogLine(d.hostWorld, "sync check: 9 NPCs in both games"));
}

TEST(Story_PairedJourneyRequiresBothCurrentVisitsAndNativeEvidence) {
    constexpr story::CoupledRoute r{1,2,3,4,5,6,7,8,9,10};
    CHECK(r.Entry(6,6,7,2));
    CHECK(!r.Entry(6,8,7,2) && !r.Entry(6,6,7,0));
    CHECK(r.Completion(3,3,7,9,5,6,6));
    CHECK(!r.Completion(3,3,7,9,7,6,6));
    CHECK(!r.Completion(3,3,7,9,5,6,4));
    CHECK(!r.Completion(3,3,7,12,5,6,6));
    CHECK(!r.Completion(3,11,7,9,5,6,6));
    CHECK(!r.Completion(3,3,6,9,5,6,6));
    story::CoupledReceipt receipt;
    receipt.Enter(1.,5);
    CHECK(!receipt.TakeEntry(1.,5,false));
    CHECK(receipt.TakeEntry(1.1,5,true));
    receipt.Enter(1.2,5);
    CHECK(!receipt.TakeEntry(1.2,5,true));
    receipt.Finish(2.,11,16);
    CHECK(!receipt.TakeDone(2.,11,16,false));
    CHECK(!receipt.TakeDone(2.,11,17,true));
    CHECK(receipt.TakeDone(2.1,11,16,true));
    receipt.Finish(2.2,11,16);
    CHECK(!receipt.TakeDone(2.2,11,16,true));
    receipt.Finish(3.,12,18);
    CHECK(!receipt.TakeDone(6.,12,18,true));
    MsgSceneDevice call{1,7,r.main,DeviceKind::StoryChoice,true,0,r.target,r.source},decoded;
    call.companionRevision=13;
    auto bytes=Encode(call);
    REQUIRE(Decode(bytes,decoded));
    CHECK(call==decoded);
    bytes.pop_back();
    CHECK(!Decode(bytes,decoded));
    call.wearRevision=2;
    CHECK(!call.Valid());
    call.wearRevision=0;
    call.revision=0;
    CHECK(!call.Valid());
}

TEST(Story_GroupedCommitRejectsNonAuthoritativeMixedOrPartialRecords) {
    MsgDeviceCommit group,decoded;
    group.states={{1,8,7,DeviceKind::StoryRoute,true,0,9},
                  {1,9,10,DeviceKind::StoryRoute,true,0,12,11}};
    auto data=Encode(group);
    REQUIRE(Decode(data,decoded));
    CHECK(decoded.states==group.states);
    data.pop_back(); CHECK(!Decode(data,decoded));
    data=Encode(group); data.push_back(1); CHECK(!Decode(data,decoded));
    auto bad=group;
    bad.states[1].epoch++;
    CHECK(!Decode(Encode(bad),decoded));
    bad=group; bad.states[1].revision++;
    CHECK(!Decode(Encode(bad),decoded));
    bad=group; bad.states[1].key=7;
    CHECK(!Decode(Encode(bad),decoded));
    bad=group; bad.states[1].kind=DeviceKind::StoryChoice;
    CHECK(!Decode(Encode(bad),decoded));
    bad=group; bad.states.resize(1);
    CHECK(!Decode(Encode(bad),decoded));
}

namespace {
constexpr story::CoupledRoute kPair53{781,782,783,784,785,786,787,788,789,790};
MsgSceneDevice StartJourney(Duo& d) {
    const auto& r=kPair53;
    d.Start(); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.Step(1.,false);
    auto& host=d.hostWorld;
    host.pairedCall=r;
    host.deviceChanges={{0,0,r.main,DeviceKind::StoryRoute,true,0,r.prior},
                        {0,0,r.root,DeviceKind::StoryRoute,true,0,r.parent}};
    d.Step(.4,false);
    host.deviceChanges={{0,0,r.child,DeviceKind::StoryRoute,true,0,r.ready,r.parent}};
    d.Step(.4,false);
    MsgSceneDevice action{0,d.clientWorld.devices.at(r.main).revision,r.main,DeviceKind::StoryChoice,true,0,r.target,r.source};
    action.companionRevision=d.clientWorld.devices.at(r.child).revision;
    return action;
}
}

TEST(Story_SlowNativeFeedbackPublishesBothRoutesTogetherAndOnce) {
    const auto& r=kPair53;
    for (bool mainDelayed:{false,true}) {
        Duo d(9053);
        auto action=StartJourney(d);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.rejectedBranches.insert(mainDelayed?r.target:r.step);
        guest.deviceChanges={action,action};
        d.Step(.55,false);
        REQUIRE(host.nativeSignals[r.main]==1);
        CHECK(host.nativeSignals[r.child]==(mainDelayed?0u:1u));
        host.deviceChanges.push_back({0,0,890,DeviceKind::StoryRoute,true,0,891});
        d.Step(.55,false);
        REQUIRE(guest.devices.contains(890));
        CHECK(host.devices.at(r.main).first==r.prior && guest.devices.at(r.main).first==r.prior);
        CHECK(host.devices.at(r.child).first==r.ready && guest.devices.at(r.child).first==r.ready);
        CHECK(!d.host.CaptureSave().empty());
        guest.deviceChanges={action}; // duplicate delivered while the native setter is in flight
        d.Step(.5,false);
        d.net->config.loss=.10;
        d.net->config.duplicate=.25;
        bool torn=false;
        d.onStep=[&](double) {
            for (auto* world:{&host,&guest}) torn|=(world->devices.at(r.main).first==r.target)!=(world->devices.at(r.child).first==r.step);
        };
        host.nativeSelected[mainDelayed?r.main:r.child]=mainDelayed?r.target:r.step;
        d.Step(2,false);
        d.onStep={};
        CHECK(!torn);
        CHECK(guest.devices.at(r.main).first==r.target && guest.devices.at(r.child).first==r.step);
        CHECK(guest.devices.at(r.child).revision==guest.devices.at(r.main).revision+1);
        CHECK(host.nativeSignals[r.main]==1 && host.nativeSignals[r.child]==1);
    }
}

TEST(Story_HostNativeCompletionReservesBeforeSameTickPolling) {
    Duo d(9054);
    const auto& r=kPair53;
    auto action=StartJourney(d);
    auto& host=d.hostWorld;
    host.nativeSelected[r.main]=r.target;
    host.rejectedBranches.insert(r.step);
    host.deviceChanges={{0,0,r.main,DeviceKind::StoryRoute,true,0,r.target},action};
    d.Step(.45,false);
    CHECK(host.nativeSignals[r.main]==0 && host.nativeSignals[r.child]==1);
    CHECK(d.clientWorld.devices.at(r.main).first==r.prior);
    host.nativeSelected[r.child]=r.step;
    d.Step(.45,false);
    CHECK(d.clientWorld.devices.at(r.main).first==r.target && d.clientWorld.devices.at(r.child).first==r.step);
    CHECK(host.nativeSignals[r.main]==0 && host.nativeSignals[r.child]==1);
}

TEST(Story_CoupledWritesCancelOnParentChangeTimeoutDisconnectOrRebind) {
    const auto& r=kPair53;
    for (int reason=0;reason<4;++reason) {
        Duo d(9093+reason);
        auto action=StartJourney(d);
        auto& host=d.hostWorld;
        host.rejectedBranches.insert(r.target);
        d.clientWorld.deviceChanges={action};
        d.Step(.65,false);
        REQUIRE(host.nativeSignals[r.main]==1);
        switch (reason) {
        case 0:
            host.deviceChanges={{0,0,r.root,DeviceKind::StoryRoute,true,0,r.idle}};
            d.Step(.4,false);
            host.deviceChanges={{0,0,r.root,DeviceKind::StoryRoute,true,0,r.parent}};
            break;
        case 1: d.Step(5.5,false); break;
        case 2:
            d.client.Leave("disconnect",d.t); d.Step(.6,false);
            d.client.Join(d.net->Open({0x0A000002,50040}),c_HostEp,d.t);
            REQUIRE(d.StepUntilSynced(3));
            break;
        case 3: host.deviceView=10; break;
        }
        d.Step(.35,false);
        host.nativeSelected[r.main]=r.target;
        host.deviceChanges={{0,0,r.main,DeviceKind::StoryRoute,true,0,r.target}};
        d.Step(.7,false);
        CHECK(host.nativeSignals[r.main]==1 && !host.nativeSignals[r.child]);
        CHECK(d.clientWorld.devices.at(r.main).first==r.target);
    }
}

TEST(Story_CoupledSceneRetirementDuringSetterCannotAdvanceOtherActor) {
    Duo d(9099);
    const auto& r=kPair53;
    auto action=StartJourney(d);
    auto& host=d.hostWorld;
    host.duringPairedWrite=[&]{d.host.OnLocalSceneUnloaded(); host.UnloadScene();};
    d.clientWorld.deviceChanges={action};
    d.Step(.8,false);
    CHECK(!d.host.Synced());
    CHECK(host.nativeSignals[r.main]==1 && !host.nativeSignals[r.child]);
    host.deviceChanges.clear();
    d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
    REQUIRE(d.StepUntilSynced(3));
    CHECK(!host.nativeSignals[r.child]);
}

TEST(Story_UnboundConversationExpiresEvenIfItsControllerHasNotChanged) {
    Duo d(9051);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    auto& host=d.hostWorld;
    auto& guest=d.clientWorld;
    host.conversationChoices={{801,{600,701}}};
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,700}};
    d.Step(.5,false);
    host.missingDevices.insert(600);
    guest.deviceChanges={{0,guest.devices.at(600).revision,600,DeviceKind::StoryChoice,true,0,701,801}};
    d.Step(11.,false);
    host.missingDevices.clear();
    d.Step(2.,false);
    CHECK(!host.nativeChoiceWrites && guest.devices.at(600).first==700);
}

TEST(Camera_SpectatorHandoffCanUnloadDuringTheFirstActorRelease) {
    for (const auto& scene:{c_Sapienza,c_Paris}) {
        Duo d(9059);
        d.HostLoads(scene,12); d.ClientLoads(scene,12,0.f);
        auto& world=d.clientWorld;
        world.keepObserver=true;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
        REQUIRE(world.puppets.size()>1);
        bool fired=false;
        world.duringNpcRelease=[&] {
            fired=true;
            world.inScene=false;
            d.client.OnLocalSceneUnloaded();
        };
        world.life=0;
        d.Step(.3,false);
        CHECK(fired && world.puppets.empty() && !d.client.Synced());
        world.life=100;
        d.ClientLoads(scene,12,0.f);
        REQUIRE(d.StepUntilSynced(4)); d.Step(1.,false);
        CHECK(!world.passive && !world.puppets.empty());
    }
}

TEST(Camera_AccessRetiresBeforeRestoreAndSurvivesReentrantLevelChanges) {
    CameraAccess access;
    CHECK(!access.Capture() && !access.Accepts(0));
    access.Bind();
    for (int i=0;i<1000;++i) {
        const auto old=access.Capture();
        REQUIRE(old);
        access.Phase(true);
        CHECK(access.Accepts(old));
        access.Phase(false);
        CHECK(!access.Accepts(old) && !access.Capture());
        if (i%2) access.Retire();
        access.Phase(true);
        if (i%2) CHECK(!access.Capture());
        access.Bind();
        CHECK(!access.Accepts(old));
        const auto newScene=access.Capture();
        access.Retire();
        CHECK(!access.Accepts(newScene) && !access.Capture());
        access.Bind();
        CHECK(!access.Accepts(newScene));
    }
}

TEST(Actors_RefreshPacketBudgetOwnershipAndClockWrap) {
    MsgNpcResample request{5,{{55,91,0xfffffff0u,2}}},decoded;
    auto bytes=Encode(request);
    REQUIRE(Decode(bytes,decoded));
    REQUIRE(decoded.entries.size()==1);
    const auto e=decoded.entries.front();
    CHECK(e.id==55 && e.generation==91 && e.observedMs==0xfffffff0u && e.segment==2);
    bytes.pop_back();
    CHECK(!Decode(bytes,decoded));
    request.entries.push_back(e);
    CHECK(!Decode(Encode(request),decoded));
    request.entries.clear();
    for (size_t i=0;i<MsgNpcResample::Limit;++i) request.entries.push_back({i+1,91,0xfffffff0u,2});
    CHECK(Decode(Encode(request),decoded));
    request.entries.push_back(e);
    CHECK(!Decode(Encode(request),decoded));
    NpcRefreshBudget budget;
    NpcRefresh refresh;
    CHECK(!refresh.Request(e,90,2,.1,.2,budget));
    CHECK(!refresh.Request(e,91,3,.1,.2,budget));
    CHECK(!refresh.Request(e,91,2,6.,6.1,budget));
    CHECK(!refresh.Request(e,91,2,.1,6.1,budget));
    CHECK(!refresh.AwaitingConvergence(.2));
    CHECK(refresh.Request(e,91,2,.1,.2,budget));
    CHECK(!refresh.Request(e,91,2,.1,.21,budget));
    CHECK(refresh.Pending(.21) && !refresh.Pending(1.));
    refresh.Sent(.22);
    CHECK(refresh.AwaitingConvergence(2.6) && !refresh.AwaitingConvergence(3.5));
    CHECK(!refresh.Pending(.23) && !refresh.Request(e,91,2,.1,.3,budget));
    for (size_t i=1;i<MsgNpcResample::Limit;++i) CHECK(budget.Take(.3));
    CHECK(!budget.Take(.31));
    CHECK(budget.Take(.46));
}

// A streamed copy can accept every packet while a local movement order
// keeps resetting the native root to a different street. Proximity must
// never promote that copy into the new source of truth.
TEST(Actors_DivergentLocalRootCannotStealRouteByProximity) {
    for (bool guest:{true,false}) {
        SessionConfig cfg;
        cfg.ownerHoldTime=.6;
        Duo d(12073+guest,cfg,cfg);
        d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0.f);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& replica=guest?d.hostWorld:d.clientWorld;
        constexpr uint64_t id=0x1000;
        const auto start=owner.npcs.at(id).xf.pos;
        owner.player.pos=start;
        replica.player.pos=start+Vec3{180.f,0,0};
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
        REQUIRE(replica.puppets.contains(id));
        replica.unplaceable.insert(id);
        replica.npcs.at(id).xf.pos=start+Vec3{18.f,0,0};
        // Stay outside the host takeover radius until the discrepancy
        // has survived a repair request.
        d.Step(1.35,false);
        REQUIRE(replica.puppets.contains(id));
        d.net->config={.01,.035,.03,.1,false};
        owner.player.pos=start+Vec3{180.f,0,0};
        replica.player.pos=start;
        bool lost=false;
        float wrong=0;
        d.onStep=[&](double) {
            lost|=!replica.puppets.contains(id);
            wrong=std::max(wrong,Distance(owner.npcs.at(id).xf.pos,start));
        };
        d.Step(3.,false);
        CHECK_MSG(!lost && wrong<.2f,"guest owner=%d lost=%d peak wrong route=%.2f",guest,lost,wrong);
        d.onStep=nullptr;
        replica.unplaceable.clear();
        d.Step(6.,false);
        CHECK(owner.puppets.contains(id) && !replica.puppets.contains(id));
        CHECK(Distance(owner.npcs.at(id).xf.pos,start)<.25f && Distance(replica.npcs.at(id).xf.pos,start)<.25f);
    }
}

TEST(Actors_SevereRouteErrorRequestsFreshSegmentInBothDirections) {
    for (bool guest:{true,false}) {
        Duo d(905+guest);
        d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0.f);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& peer=guest?d.hostWorld:d.clientWorld;
        owner.logLevel=peer.logLevel=LogLevel::Debug;
        constexpr uint64_t id=0x1000;
        owner.player.pos=FakeWorld::Center(id);
        peer.player.pos={300.f,0.f,0.f};
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
        REQUIRE(peer.puppets.contains(id));
        d.net->config={.01,.035,.03,.1,false};
        peer.unplaceable.insert(id);
        peer.npcs.at(id).xf.pos.x+=39.4f;
        bool detached=false;
        d.onStep=[&](double){detached|=!peer.puppets.contains(id);};
        d.Step(3,false);
        CHECK(!detached);
        CHECK(HasLogLine(peer,"retaining owner and requesting fresh movement"));
        CHECK(HasLogLine(owner,"new baseline requested for 0000000000001000"));
        peer.unplaceable.clear();
        d.Step(.5,false);
        CHECK(Distance(owner.npcs.at(id).xf.pos,peer.npcs.at(id).xf.pos)<1.f);
    }
}

TEST(Actors_OnlyTheActiveScreenplayVisitProtectsModerateDrift) {
    SessionConfig cfg;
    cfg.unfollowDrift=3.f;
    Duo d(98,cfg,cfg);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    constexpr uint64_t id=0x1000;
    d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(id);
    auto& actor=d.hostWorld.npcs.at(id);
    actor.screenplayPerformer=true;
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(2,false);
    REQUIRE(d.clientWorld.puppets.contains(id));
    d.clientWorld.unplaceable.insert(id);
    d.clientWorld.npcs.at(id).xf.pos.x+=6.f;
    d.Step(3,false);
    CHECK(d.clientWorld.puppets.contains(id));
    actor.screenplayPerformer=false;
    d.Step(4,false);
    CHECK(!d.clientWorld.puppets.contains(id));
}

// The 10-second health line, and nothing at all when the log is quiet.
TEST(Session_LogsItsHealthEveryTenSeconds) {
    Duo d(59);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.clientWorld.logLevel = LogLevel::Warn;
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(12.0);

    CHECK(HasLogLine(d.hostWorld, "INFO net: hosting"));
    CHECK(HasLogLine(d.hostWorld, "joined from"));
    CHECK(HasLogLine(d.hostWorld, "INFO sync: together in the mission"));
    CHECK(HasLogLine(d.hostWorld, "INFO stats: together | link rtt"));
    CHECK(HasLogLine(d.hostWorld, "changed hands"));
    CHECK(HasLogLine(d.hostWorld, "DEBUG npc:") && HasLogLine(d.hostWorld, "to the client"));
    CHECK_MSG(d.clientWorld.logLines.empty(), "%zu lines on a quiet log", d.clientWorld.logLines.size());

    d.client.Leave("bye", d.t);
    d.Step(1.0);
    CHECK(HasLogLine(d.hostWorld, "partner gone:") && HasLogLine(d.hostWorld, "rtt "));
}

TEST(Session_NpcChasingTheClientGoesToTheClient) {
    Duo d(39);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);

    // Standing together: the host runs everything, the client plays puppets.
    REQUIRE(d.hostWorld.puppets.empty());
    REQUIRE(d.clientWorld.puppets.count(0x1001));

    // A guard arrests the client's 47 in the client's game: the client runs it from then on.
    d.clientWorld.alerts = { { 0x1001, 7 } };
    d.Step(2.0);
    CHECK(d.hostWorld.puppets.count(0x1001) && !d.clientWorld.puppets.count(0x1001));
    CHECK_MSG(d.hostWorld.puppets.size() == 1, "%zu puppets on the host", d.hostWorld.puppets.size());

    // The client saw something first, before pursuit. Send its investigation to the host too.
    d.clientWorld.alerts = { { 0x1001, 7 }, { 0x1002, 4 } };
    d.Step(2.0);
    CHECK(d.hostWorld.puppets.count(0x1002) && !d.clientWorld.puppets.count(0x1002));
    CHECK(!d.hostWorld.puppets.count(0x1003));

    // It calms down: with the players together, it goes back to the host.
    d.clientWorld.alerts.clear();
    d.Step(9.0); // past ownerHoldTime (8 s)
    CHECK(!d.hostWorld.puppets.count(0x1001) && d.clientWorld.puppets.count(0x1001));
}

// A fist fight (or a takedown) the client starts on an NPC the host runs: the client's own game runs
// it at once (a puppet took no hits), and the host hands it over; one the host's 47 is on stays.
TEST(Session_NpcInTheClientsHandsIsRunByTheClient) {
    Duo d(41);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    REQUIRE(d.clientWorld.puppets.count(0x1003));

    d.clientWorld.victim.id = 0x1003;
    d.clientWorld.victim.flags = NpcFlag_Alive;
    d.clientWorld.victim.pose.rotations.assign(4, Quat {});
    d.Step(0.1);
    CHECK_MSG(!d.clientWorld.puppets.count(0x1003), "still a puppet on the client the moment its 47 is on it");
    d.Step(1.5);
    CHECK(d.hostWorld.puppets.count(0x1003) && !d.clientWorld.puppets.count(0x1003));

    // The host's 47 on the same NPC: the host keeps it.
    d.hostWorld.victim.id = 0x1004;
    d.hostWorld.victim.flags = NpcFlag_Alive;
    d.hostWorld.victim.pose.rotations.assign(4, Quat {});
    d.clientWorld.victim.id = 0x1004;
    d.Step(2.0);
    CHECK(!d.hostWorld.puppets.count(0x1004));

    // Both let go: with the players together, everything goes back to the host.
    d.clientWorld.victim.id = 0;
    d.hostWorld.victim.id = 0;
    d.Step(6.0);
    CHECK(!d.hostWorld.puppets.count(0x1003) && d.clientWorld.puppets.count(0x1003));
}

TEST(Session_BothPlayersSeenOneOwner) {
    Duo d(107);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    d.clientWorld.alerts = { { 0x1001, 3 }, { 0x1002, 2 } };
    d.Step(1.0);
    REQUIRE(d.hostWorld.puppets.count(0x1001));
    CHECK(!d.hostWorld.puppets.count(0x1002));
    d.hostWorld.alerts = { { 0x1001, 3 } };
    d.Step(1.0);
    CHECK(d.hostWorld.puppets.count(0x1001) && !d.clientWorld.puppets.count(0x1001));
    d.hostWorld.alerts = { { 0x1001, 6 } };
    d.Step(1.0);
    CHECK(!d.hostWorld.puppets.count(0x1001) && d.clientWorld.puppets.count(0x1001));
    d.clientWorld.alerts = { { 0x1001, 8 } };
    d.Step(1.0);
    CHECK(d.hostWorld.puppets.count(0x1001) && !d.clientWorld.puppets.count(0x1001));
    d.clientWorld.alerts.clear();
    d.Step(3.0);
    CHECK(!d.hostWorld.puppets.count(0x1001) && d.clientWorld.puppets.count(0x1001));
}

TEST(Session_SimultaneousClaimsResolveToOneStream) {
    Duo d(108);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos;
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    d.host.ClaimNpc(0x1001, d.t, 40.0);
    d.client.ClaimNpc(0x1001, d.t, 40.0);
    d.Step(3.0);
    CHECK(!d.hostWorld.puppets.count(0x1001) && d.clientWorld.puppets.count(0x1001));
}

TEST(Session_NpcOurPlayerHitsIsOursToRun) {
    Duo d(43);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    REQUIRE(d.clientWorld.puppets.count(0x1005));

    // The client's 47 throws something at it: its own AI back at once (no wait for a round trip),
    // and the host hands it over.
    d.client.ClaimNpc(0x1005, d.t);
    CHECK_MSG(!d.clientWorld.puppets.count(0x1005), "still a puppet on the client right after its 47 hit it");
    d.Step(1.0);
    CHECK_MSG(d.hostWorld.puppets.count(0x1005), "the host didn't hand over an NPC the client's 47 hit");
    CHECK(!d.clientWorld.puppets.count(0x1005));

    // The host's 47 hits one of its own: nothing changes hands, nothing breaks.
    d.host.ClaimNpc(0x1006, d.t);
    d.Step(0.5);
    CHECK(!d.hostWorld.puppets.count(0x1006));

    // Left alone, with the players together: back to the host in time.
    d.Step(12.0);
    CHECK(!d.hostWorld.puppets.count(0x1005) && d.clientWorld.puppets.count(0x1005));
}

// A coin lands by an NPC in the client's game, which the host's game runs: the client's game runs
// the whole investigation (players saw the guard stand there with a "?" for good).
TEST(Session_NpcLookingIntoSomethingStaysWithItsGame) {
    Duo d(47);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    REQUIRE(d.clientWorld.puppets.count(0x1005));

    d.client.ClaimNpc(0x1005, d.t, 40.0, "looking into something here");
    CHECK_MSG(!d.clientWorld.puppets.count(0x1005), "still a puppet on the client right after its game claimed it");
    d.Step(1.0);
    CHECK(d.hostWorld.puppets.count(0x1005) && !d.clientWorld.puppets.count(0x1005));

    // Still the client's 20 s on, the players standing together (a hit's 3 s claim is long over).
    d.Step(20.0);
    CHECK_MSG(d.hostWorld.puppets.count(0x1005) && !d.clientWorld.puppets.count(0x1005), "handed back in the middle of the investigation");

    // Over: back to the host.
    d.Step(35.0);
    CHECK(!d.hostWorld.puppets.count(0x1005) && d.clientWorld.puppets.count(0x1005));

    // One the client runs already, claimed: the host doesn't take it back while the claim lasts.
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.Step(8.0);
    REQUIRE(!d.clientWorld.puppets.count(0x1009) && d.hostWorld.puppets.count(0x1009));
    d.client.ClaimNpc(0x1009, d.t, 30.0, "looking into something here");
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.hostWorld.player.pos = FakeWorld::Center(0x1009);
    d.Step(15.0);
    CHECK_MSG(!d.clientWorld.puppets.count(0x1009) && d.hostWorld.puppets.count(0x1009), "the host took back an NPC the client's game had claimed");
    d.Step(30.0);
    CHECK(d.clientWorld.puppets.count(0x1009) && !d.hostWorld.puppets.count(0x1009));
}

// An NPC that is anything but calm stays with the game it is searching in (the other game's AI
// knows nothing of what it is looking for).
TEST(Session_NpcThatIsNotCalmDoesNotChangeHands) {
    Duo d(49);
    d.HostLoads(c_Miami, 10);
    d.ClientLoads(c_Miami, 10, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1009);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    REQUIRE(!d.hostWorld.puppets.count(0x1000) && d.clientWorld.puppets.count(0x1000));

    // NPC 0 gets agitated in the host's game (below "alerted"), and the players swap places.
    d.hostWorld.npcs[0x1000].tension = 2;
    d.clientWorld.player.pos = FakeWorld::Center(0x1000);
    d.hostWorld.player.pos = FakeWorld::Center(0x1009);
    d.Step(8.0);
    CHECK_MSG(!d.hostWorld.puppets.count(0x1000) && d.clientWorld.puppets.count(0x1000), "an agitated NPC changed hands");
    CHECK_MSG(!d.hostWorld.puppets.count(0x1009) && d.clientWorld.puppets.count(0x1009), "a calm NPC didn't follow the players");

    // Calm again: it goes to the game that is nearer.
    d.hostWorld.npcs[0x1000].tension = 1;
    d.Step(8.0);
    CHECK(d.hostWorld.puppets.count(0x1000) && !d.clientWorld.puppets.count(0x1000));
}

TEST(Session_PauseHoldsBothGames) {
    Duo d(35);
    d.HostLoads(c_Miami, 2);
    d.ClientLoads(c_Miami, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.clientWorld.paused = true;
    d.Step(0.5);
    CHECK(d.hostWorld.heldPaused);
    d.clientWorld.paused = false;
    d.Step(0.5);
    CHECK(!d.hostWorld.heldPaused);

    // Paused when the partner leaves: let go.
    d.hostWorld.paused = true;
    d.Step(0.5);
    CHECK(d.clientWorld.heldPaused);
    d.host.Leave("bye", d.t);
    d.Step(1.0);
    CHECK(!d.clientWorld.heldPaused);
}

TEST(Guest_OnlyMissionChangeActionsAreBlocked) {
    CHECK(HostOnlyAction(R"({"restart-level":{}})"));
    CHECK(HostOnlyAction(R"({"replan-level":{}})"));
    CHECK(HostOnlyAction(R"({"link":{"page":"loadpage","args":{"saveorload":"load"}}})"));
    CHECK(HostOnlyAction(R"({"show-modal":{"onbutton":[{"savegame-load":{"slot":0}}]}})"));
    CHECK(HostOnlyAction(R"({"load-game":{"slot":1}})"));
    CHECK(!HostOnlyAction(R"({"link":{"page":"savepage","args":{"saveorload":"save"}}})"));
    CHECK(!HostOnlyAction(R"({"title":"restart-level","resume-game":{}})"));
    CHECK(!HostOnlyAction(R"({"exit-to-menu":{},"options":{}})"));
    CHECK(GuestLoadInput("QuickLoadPressed"));
    CHECK(GuestLoadInput("UI_Quick_Load_Game"));
    CHECK(!GuestLoadInput("QuickSavePressed"));
    CHECK(!GuestLoadInput("Reload"));
}

TEST(Investigation_NameAndPersistentProgress) {
    CHECK(InvestigationEvent("IdentifyMaelstrom"));
    CHECK(InvestigationEvent("Target_Identified"));
    CHECK(InvestigationEvent("Found_Clue_1"));
    CHECK(InvestigationEvent("When_Clue_Found"));
    CHECK(InvestigationEvent("ZacharyRoomClueFound"));
    CHECK(InvestigationEvent("ButlerRoomCluesFound"));
    CHECK(InvestigationEvent("AllCluesCollected"));
    CHECK(!InvestigationEvent("BeginTimer"));
    CHECK(!InvestigationEvent("ContractEnd"));
    CHECK(!InvestigationEvent("Kill"));
    CHECK(!InvestigationEvent("ContractFailed"));
    for (bool guest : {false,true}) {
        Duo d(2800+guest);
        d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        from.deviceChanges={{0,0,14,DeviceKind::Intel,true}};
        d.Step(.6,false);
        REQUIRE(to.devices.contains(14));
        CHECK(!to.devices.contains(15)); // one clue does not solve the mystery
        to.deviceChanges={{0,0,14,DeviceKind::Intel,false}};
        from.deviceChanges={{0,0,15,DeviceKind::Investigation,true}};
        d.Step(.6,false);
        CHECK(to.devices.at(14).active);
        REQUIRE(to.devices.contains(15));
        CHECK(to.devices.at(15).active);
        const auto saved=d.host.CaptureSave();
        REQUIRE(!saved.empty());
        d.clientWorld.devices.clear(); d.hostWorld.devices.clear();
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(2,false);
        REQUIRE(d.clientWorld.devices.contains(14) && d.clientWorld.devices.contains(15));
        CHECK(d.hostWorld.devices.at(15).active && d.clientWorld.devices.at(14).active);
    }
}

TEST(Saves_IdentifyNativeReadOnlyDuringTheCurrentLoad) {
    constexpr uint64_t sec=10000000;
    SaveSelection reads;
    reads.Observe("old",91*sec,80*sec,80*sec,100*sec,105*sec);
    reads.Observe("unchanged",101*sec,80*sec,101*sec,100*sec,105*sec);
    reads.Observe("new",101*sec,101*sec,80*sec,100*sec,105*sec);
    reads.Observe("future",107*sec,90*sec,90*sec,100*sec,105*sec);
    CHECK(reads.CanUsePosition());
    reads.Observe("chosen",99*sec,90*sec,90*sec,100*sec,105*sec);
    CHECK(reads.Exact("chosen"));
    CHECK(!reads.CanUsePosition());
    reads.Observe("other",102*sec,90*sec,90*sec,100*sec,105*sec);
    CHECK(!reads.Exact("chosen"));
    CHECK(!reads.Exact("other"));
    CHECK(!reads.CanUsePosition());
    CHECK(!RebuiltMission(true,true,false));
    CHECK(!RebuiltMission(true,false,true));
    CHECK(!RebuiltMission(true,true,true));
    CHECK(RebuiltMission(true,false,false));
}

TEST(Saves_CheckpointAfterDownBleedoutOrNativeDeath) {
    for(int stage=0;stage<3;++stage) {
        Duo d(7217+stage);
        d.HostLoads(c_Miami,0);d.ClientLoads(c_Miami,0,0);
        auto& world=d.clientWorld;
        d.hostWorld.life=world.life=100;
        world.keepObserver=true;
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        world.player.pos={1,1,1};
        d.Step(2,false);
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        world.life=stage==2?0:12;
        d.Step(stage==1?121.:1.,false);
        if(stage==0) CHECK(d.client.Status().down);
        if(stage==1) CHECK(world.passive && world.waiting);
        d.host.OnLocalSceneUnloaded(); d.hostWorld.UnloadScene(); d.Step(.5,false);
        d.hostWorld.LoadScene(c_Miami,0,0);
        d.host.OnLocalSceneLoaded(true);
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(3,false);
        if(stage==2) {
            CHECK(world.restarts==1 && !world.restored && !d.client.Synced());
            d.Step(3,false);
            CHECK(world.restarts==1);
            d.client.OnLocalSceneUnloaded(); world.UnloadScene();
            world.LoadScene(c_Miami,0,0); world.life=100;
            d.client.OnLocalSceneLoaded();
            d.Step(3,false);
        } else CHECK(world.restarts==0 && world.heals==1);
        CHECK(!world.waiting && !world.passive && !d.client.Status().down);
        CHECK(world.restored && d.client.Synced() && d.host.Synced());
    }
}

TEST(Saves_SameSceneHoldUntilBothTransformsSurviveANativeTick) {
    Duo d(5200);
    d.Start(); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
    d.hostWorld.player.pos={23,2,1}; d.clientWorld.player.pos={-15,1,3};
    d.Step(2,false);
    const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
    d.host.OnLocalSceneUnloaded(); d.hostWorld.UnloadScene(); d.Step(.3,false);
    d.hostWorld.LoadScene(c_Miami,3,0);
    d.host.OnLocalSceneLoaded(true);
    d.hostWorld.player.pos={90,10,10};
    d.clientWorld.player.pos={95,1,1};
    d.Step(2,false);
    CHECK(!d.host.Synced()); CHECK(!d.client.Synced());
    CHECK(d.host.ResolvingSave());
    CHECK(!d.host.LoadSave(saved,false));
    d.hostWorld.readyForRestore=false;
    REQUIRE(d.host.LoadSave(saved,true,true));
    d.Step(1,false);
    CHECK(!d.host.Synced()); CHECK(!d.client.Synced()); CHECK(!d.clientWorld.restored);
    d.hostWorld.readyForRestore=true;
    for (int i=0;i<120 && !d.clientWorld.restored;++i) d.Step(d.dt,false);
    REQUIRE(d.clientWorld.restored==1);
    CHECK(!d.client.Synced());
    d.clientWorld.player.pos={100,100,100}; // an intro took control
    d.clientWorld.readyForRestore=false;
    d.Step(.6,false);
    CHECK(!d.host.Synced()); CHECK(!d.client.Synced());
    d.clientWorld.readyForRestore=true;
    REQUIRE(d.StepUntilSynced(3));
    CHECK(!d.clientWorld.restarts);
    CHECK(d.clientWorld.restored==2);
    CHECK(Distance(d.clientWorld.player.pos,{-15,1,3})<.01f);
    CHECK(Distance(d.hostWorld.player.pos,{23,2,1})<.01f);
    d.clientWorld.player.pos={13,12,11};
    d.Step(2,false);
    CHECK(d.clientWorld.restored==2);
    CHECK(Distance(d.clientWorld.player.pos,{13,12,11})<.01f);
}

TEST(Saves_ReconnectBeforeReadyAndAfterReadyEvenWhenHostWasAlone) {
    Duo d(5201);
    d.Start(); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.hostWorld.player.pos={80,2,0}; d.clientWorld.player.pos={-17,2,0};
    d.Step(2,false);
    const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
    d.client.Leave("lost",d.t); d.Step(.6,false);
    REQUIRE(d.host.Status().state==SessionState::Listening);
    d.hostWorld.player.pos={99,9,9};
    REQUIRE(d.host.LoadSave(saved,true,true));
    d.Step(1,false);
    CHECK(Distance(d.hostWorld.player.pos,{80,2,0})<.01f);
    for (int i=0;i<3;i++) {
        d.client.OnLocalSceneUnloaded(); d.clientWorld.UnloadScene();
        d.client.Join(d.net->Open({0x0A000002,static_cast<uint16_t>(50010+i)}),c_HostEp,d.t);
        d.Step(.4,false);
        d.ClientLoads(c_Miami,2,0); // wrong map, must never move
        d.clientWorld.player.pos={77,7,7}; d.Step(.5,false);
        CHECK(!d.client.Synced());
        CHECK(Distance(d.clientWorld.player.pos,{77,7,7})<.01f);
        d.client.OnLocalSceneUnloaded(); d.clientWorld.UnloadScene();
        d.ClientLoads(c_Paris,2,0);
        d.clientWorld.player.pos={88,8,8};
        d.clientWorld.readyForRestore=i!=0;
        d.Step(1.5,false);
        if (!i) { CHECK(!d.host.Synced()); CHECK(!d.client.Synced()); }
        else {
            CHECK(d.host.Synced()); CHECK(d.client.Synced());
            CHECK(Distance(d.clientWorld.player.pos,{-17,2,0})<.01f);
        }
        if (i<2) { d.client.Leave("lost",d.t); d.Step(.5,false); }
    }
    const auto moves=d.clientWorld.restored;
    d.HostLoads(c_Paris,2);
    d.Step(1,false);
    CHECK(d.host.Synced()); CHECK(d.clientWorld.restored==moves);
}

TEST(Saves_SceneClearInsidePositionSetterRetiresBothArrivals) {
    for (bool host : {false,true}) {
        Duo d(5204);
        d.Start(); d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
        d.Step(2,false);
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        auto& world=host?d.hostWorld:d.clientWorld;
        auto& session=host?d.host:d.client;
        world.onRestorePlayer=[&]{session.OnLocalSceneUnloaded();world.UnloadScene();};
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(2,false);
        CHECK(!d.host.Synced()); CHECK(!d.client.Synced());
        CHECK(world.restored==1);
        CHECK(d.clientWorld.restored==(host?0:1));
        world.onRestorePlayer={};
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        REQUIRE(d.StepUntilSynced(3));
        CHECK(world.restored==1);
    }
}

TEST(Saves_NativeLoadBeforeHostingDoesNotAdvertiseIntro) {
    Duo d(5203);
    d.Start(); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.hostWorld.player.pos={-22,3,1}; d.clientWorld.player.pos={4,15,2};
    d.Step(2,false);
    const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
    d.client.Leave("lost",d.t); d.Step(.5,false);
    d.host.Leave("closed",d.t);
    d.hostWorld.player.pos={100,0,0}; d.clientWorld.player.pos={101,0,0};
    d.host.Host(d.net->Open(c_HostEp),true);
    d.client.Join(d.net->Open({0x0A000002,50021}),c_HostEp,d.t);
    d.Step(1,false);
    CHECK(!d.host.Synced()); CHECK(!d.client.Synced());
    REQUIRE(d.host.LoadSave(saved,true,true));
    REQUIRE(d.StepUntilSynced(3));
    CHECK(!d.clientWorld.restarts);
    CHECK(Distance(d.hostWorld.player.pos,{-22,3,1})<.01f);
    CHECK(Distance(d.clientWorld.player.pos,{4,15,2})<.01f);
}

TEST(Saves_NoSnapshotDoesNotRestartOrReusePreviousCheckpoint) {
    Duo d(5202);
    d.Start(); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.Step(1,false);
    const auto saved=d.host.CaptureSave();
    REQUIRE(d.host.LoadSave(saved,true,true));
    d.Step(1,false);
    d.host.OnLocalSceneUnloaded(); d.hostWorld.UnloadScene(); d.Step(.5,false);
    d.hostWorld.LoadScene(c_Paris,2,0); d.host.OnLocalSceneLoaded(true);
    d.clientWorld.player.pos={37,0,9};
    d.Step(.75,false);
    CHECK(!d.host.Synced()); CHECK(!d.client.Synced());
    d.host.FinishSaveLookup();
    REQUIRE(d.StepUntilSynced(2));
    CHECK(!d.clientWorld.restarts);
    CHECK(Distance(d.clientWorld.player.pos,{37,0,9})<.01f);
}

TEST(Saves_ResumeEnvelopeRequiresValidSceneEpochAndEntireTransform) {
    MsgResumeScene input{{2,c_Paris},{}},output;
    input.destination.pos={-5,1,7};
    auto data=Encode(input);
    CHECK(Decode(data,output));
    CHECK(output.info.epoch==2 && output.info.scene.SameAs(c_Paris));
    CHECK(Distance(output.destination.pos,input.destination.pos)<.01f);
    data.pop_back(); CHECK(!Decode(data,output));
    input.info.epoch=0; CHECK(!Decode(Encode(input),output));
    input.info.epoch=3; input.destination.pos.x=1e7f; CHECK(!Decode(Encode(input),output));
    input.destination={}; input.info.scene={}; CHECK(!Decode(Encode(input),output));
}

TEST(Session_OnlyHostCanRestartTheSameMission) {
    Duo d(36);
    d.HostLoads(c_Miami, 2);
    d.ClientLoads(c_Miami, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.client.OnLocalRestart(c_Miami.scene);
    d.Step(0.5);
    CHECK(d.hostWorld.restarts == 0);
    CHECK(d.clientWorld.restarts == 0);

    // A restart of some other mission does nothing here.
    d.host.OnLocalRestart("assembly:/_pro/scenes/missions/paris/_scene_paris.entity");
    d.Step(0.5);
    CHECK(d.clientWorld.restarts == 0);
    d.host.OnLocalRestart(c_Miami.scene);
    d.Step(.5);
    CHECK(d.clientWorld.restarts == 1);
    CHECK(d.hostWorld.restarts == 0);
}

TEST(NpcPose_RefreshAndDeltaCanArriveInEitherOrder) {
    for (int order=0;order<3;++order) {
        ReceivedPoseBasis rx;
        OutgoingPoseBasis tx;
        Pose old,updated,out;
        old.rotations.resize(10);
        updated=old;
        const Quat turn{0,.6f,0,.8f};
        updated.rotations[1]=turn;
        MsgNpcPose first,refresh,delta;
        first.timeMs=0xffffff00u;
        refresh.timeMs=0xfffffff0u;
        delta.timeMs=0x40; delta.full=false;
        REQUIRE(tx.EncodeBones(first,old,{}));
        tx.Full(old,first.timeMs,0);
        REQUIRE(rx.Read(first,out));
        REQUIRE(tx.EncodeBones(refresh,updated,old));
        tx.Full(updated,refresh.timeMs,101);
        CHECK(tx.stamp==first.timeMs);
        if (order==0) REQUIRE(rx.Read(refresh,out));
        Pose next=updated;
        next.rotations[2]=turn;
        REQUIRE(tx.EncodeBones(delta,next,updated));
        REQUIRE(rx.Read(delta,out));
        CHECK(Dot(out.rotations[1],turn)>.999f && Dot(out.rotations[2],turn)>.999f);
        if (order==1) rx.ObserveOvertaken(refresh,delta.timeMs);
        if (order!=2) {
            tx.Confirm();
            CHECK(!tx.receipt && tx.stamp==refresh.timeMs && rx.stamp==tx.stamp);
        }
        delta.timeMs+=80;
        auto rest=next;
        rest.rotations[2]=Quat{};
        REQUIRE(tx.EncodeBones(delta,rest,next));
        REQUIRE(rx.Read(delta,out));
        CHECK(Dot(out.rotations[1],turn)>.999f && out.rotations[2].w>.999f);
        if (order!=2) CHECK(rx.prior.rotations.empty());
        const auto current=rx.stamp;
        rx.ObserveOvertaken(first,delta.timeMs);
        CHECK(rx.stamp==current);
    }
}

TEST(NpcPose_ConfirmedRefreshCannotSurviveDifferentRigOrDiscontinuity) {
    ReceivedPoseBasis rx;
    OutgoingPoseBasis tx;
    MsgNpcPose full;
    full.boneCount=9; full.timeMs=10; full.rotations.resize(9);
    Pose sample;
    REQUIRE(rx.Read(full,sample));
    tx.Full(sample,10,0);
    tx.Full(sample,40,1);
    full.boneCount=6; full.timeMs=50; full.rotations.resize(6);
    REQUIRE(rx.Read(full,sample));
    tx.Full(sample,50,0);
    tx.Confirm();
    CHECK(tx.stamp==50 && tx.rotations.size()==6);
    CHECK(!tx.receipt && rx.prior.rotations.empty());
    MsgNpcPose stale;
    stale.boneCount=9; stale.timeMs=60; stale.full=false; stale.baseAgeMs=50;
    stale.changed.resize(2);
    CHECK(!rx.Read(stale,sample));
    rx={};
    stale.boneCount=6; stale.changed.resize(1); stale.baseAgeMs=10;
    CHECK(!rx.Read(stale,sample));
}

TEST(NpcPose_BaselineWrapAndReturnToRestWithoutIntermediatePackets) {
    NpcPoseBasis base;
    Pose rest, out;
    rest.rotations.resize(33);
    MsgNpcPose msg,wire;
    msg.id=7; msg.timeMs=0xfffffff0;
    REQUIRE(base.EncodeBones(msg,rest,{}));
    REQUIRE(Decode(Encode(msg),wire));
    REQUIRE(base.Read(wire,out));
    const Quat turn={0,.6f,0,.8f};
    Pose lost=rest;
    lost.rotations[2]=turn;
    msg.full=false; msg.timeMs=8;
    REQUIRE(base.EncodeBones(msg,lost,rest));
    CHECK(msg.baseAgeMs==24);
    Pose next=lost;
    next.rotations.back()=turn;
    msg.timeMs=35;
    REQUIRE(base.EncodeBones(msg,next,lost));
    REQUIRE(Decode(Encode(msg),wire));
    REQUIRE(base.Read(wire,out));
    CHECK(out.rotations.size()==33 && Dot(out.rotations[2],turn)>.999f && Dot(out.rotations.back(),turn)>.999f);
    ++wire.baseAgeMs;
    CHECK(!base.Read(wire,out));
    wire=msg; ++wire.boneCount;
    CHECK(!base.Read(wire,out));
    msg.timeMs=53;
    REQUIRE(base.EncodeBones(msg,rest,next));
    CHECK(msg.rotations.empty());
    REQUIRE(Decode(Encode(msg),wire));
    REQUIRE(base.Read(wire,out));
    CHECK(out.rotations[2].w>.999f && out.rotations.back().w>.999f);
    msg.baseAgeMs=0;
    CHECK(!Decode(Encode(msg),wire));
    msg.timeMs=65536;
    CHECK(!base.EncodeBones(msg,rest,next));
}

TEST(NpcPose_RepairRequestsDoNotResetRoutesOrConsumeTheirAllowance) {
    MsgNpcResample request,wire;
    request.epoch=42;
    request.entries={{7,8,900,2,true},{9,2,900,2,false}};
    REQUIRE(Decode(Encode(request),wire));
    REQUIRE(wire.entries.size()==2);
    NpcRefresh refresh;
    NpcRefreshBudget budget;
    CHECK(wire.entries[0].poseOnly && !wire.entries[1].poseOnly);
    CHECK(!refresh.Request(wire.entries[0],8,2,1.,1.1,budget));
    CHECK(!budget.accepted && !refresh.Pending(1.1));
    CHECK(refresh.Request(wire.entries[1],2,2,1.,1.1,budget));
    CHECK(budget.accepted==1);
}

TEST(NpcPose_SeedRepairStopsAfterTwoLostReplacements) {
    for (const bool initial:{true,false}) {
        NpcRefreshBudget budget;
        PoseRefresh seed;
        if (!initial) REQUIRE(seed.Request(1.,budget));
        seed.Published(71,1.,initial);
        REQUIRE(seed.seedReceipt==71);
        seed.Observe(1.4,1.,false,false,budget);
        CHECK(seed.retries==0);
        seed.Observe(1.41,1.,false,true,budget);
        REQUIRE(seed.retries==1 && !seed.seedReceipt && seed.repairUntil>1.41);
        CHECK(!seed.Request(1.42,budget));
        seed.Published(72,1.45,false);
        seed.Observe(1.70,1.45,false,true,budget);
        CHECK(seed.retries==1 && seed.seedReceipt==72); // per-actor cooldown
        seed.Observe(1.81,1.45,false,true,budget);
        REQUIRE(seed.retries==2 && seed.repairUntil>1.81);
        seed.Published(73,1.9,false);
        seed.Observe(2.4,1.9,false,true,budget);
        CHECK(!seed.seedReceipt && !seed.repairUntil);
        REQUIRE(seed.Request(2.5,budget)); // fresh explicit request
        seed.Published(74,2.52,false);
        CHECK(seed.retries==0 && seed.seedReceipt==74);
        seed.Observe(2.95,2.52,true,true,budget);
        CHECK(!seed.repairUntil && !seed.seedReceipt && !seed.retries);
    }
}

TEST(NpcPose_SeedRepairBudgetAndExpiryDoNotRearm) {
    NpcRefreshBudget budget;
    PoseRefresh seed;
    seed.Published(10,4.,true);
    for (size_t i=0;i<MsgNpcResample::Limit;++i) REQUIRE(budget.Take(4.2));
    seed.Observe(4.2,4.,false,true,budget);
    CHECK(!seed.repairUntil && seed.seedReceipt==10 && !seed.retries);
    CHECK(!seed.Request(4.3,budget));
    seed.Observe(4.7,4.,false,true,budget);
    CHECK(!seed.repairUntil && !seed.seedReceipt);
    seed.Published(11,5.,false); // periodic offer, not an unconfirmed seed
    CHECK(!seed.seedReceipt);
    REQUIRE(seed.Request(5.5,budget));
    CHECK(!seed.Request(5.9,budget)); // request already queued for normal sampling
    seed.Published(12,6.6,false);
    CHECK(!seed.seedReceipt && !seed.repairUntil);
}

TEST(NpcPose_LostDeltaAndFullBothRecoverBeforeTheNextPeriodicRefresh) {
    for (bool loseFull:{false,true}) {
        SessionConfig cfg;
        cfg.npcPoseInterval=.04; cfg.npcPoseFullEvery=30.; cfg.adaptiveDelay=false;
        Duo d(8531,cfg,cfg);
        d.net->config={.001,.001,0.,0.,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        auto& pose=d.hostWorld.npcPoses[0x1000];
        auto& shown=d.clientWorld.shownNpcPoses;
        pose.rotations.resize(229);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        REQUIRE(shown.count(0x1000) && shown.at(0x1000).rotations.size()==229);
        d.net->config.cut=true;
        const Quat turn={0,.6f,0,.8f};
        if (loseFull) pose.rotations.resize(231);
        pose.rotations[1]=turn;
        d.Step(.20,false);
        d.net->config.cut=false;
        pose.rotations[2]=turn;
        d.Step(.40,false);
        REQUIRE(shown.count(0x1000));
        const auto& received=shown.at(0x1000).rotations;
        REQUIRE(received.size()==pose.rotations.size());
        CHECK(Dot(received[1],turn)>.999f && Dot(received[2],turn)>.999f);
        pose.rotations[1]=pose.rotations[2]=Quat{};
        d.Step(.35,false);
        REQUIRE(shown.count(0x1000));
        CHECK(shown.at(0x1000).rotations[1].w>.999f && shown.at(0x1000).rotations[2].w>.999f);
    }
}

TEST(Avatar_OvertakenStateIsOrderedByPlayerClockAndVisit) {
    for (bool guestReceives:{false,true}) {
        Duo d(7141);
        d.net->config={.005,.005,0.,0.,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& receiver=guestReceives ? d.client : d.host;
        const auto start=SessionProbe::AvatarTime(receiver);
        REQUIRE(start>0);
        MsgAvatarState a{};
        a.epoch=receiver.Status().epoch;
        a.timeMs=start+25;
        a.incapacitated=1;
        a.downId=47;
        a.secondsLeft=120;
        // Overtaken by a datagram from an unrelated stream.
        SessionProbe::DeliverAvatar(receiver,a,true,d.t);
        REQUIRE(receiver.Status().peerDown && receiver.Status().rescueSeconds==120);
        const auto last=SessionProbe::LastAvatar(receiver);
        auto alive=a;
        alive.downId=alive.incapacitated=0;
        for (auto lag:{0u,10u}) {
            alive.timeMs=a.timeMs-lag;
            SessionProbe::DeliverAvatar(receiver,alive,false,d.t+.03);
            CHECK(receiver.Status().peerDown && SessionProbe::LastAvatar(receiver)==last);
        }
        alive.timeMs=a.timeMs+50;
        ++alive.epoch;
        SessionProbe::DeliverAvatar(receiver,alive,true,d.t+.04);
        CHECK(receiver.Status().peerDown && SessionProbe::LastAvatar(receiver)==last);
        --alive.epoch;
        SessionProbe::DeliverAvatar(receiver,alive,true,d.t+.05);
        CHECK(!receiver.Status().peerDown && SessionProbe::LastAvatar(receiver)>last);
        SessionProbe::DeliverAvatar(receiver,a,true,d.t+.06);
        CHECK(!receiver.Status().peerDown && SessionProbe::AvatarTime(receiver)==alive.timeMs);
    }
}

TEST(Avatar_PlaybackAndHeartbeatCrossTimestampWrapTogether) {
    Duo d(8167);
    d.t=4294965.;
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(1.5)); d.Step(.2,false);
    REQUIRE(SessionProbe::AvatarTime(d.client)>0xfffff000u);
    MsgAvatarState a{};
    a.epoch=d.client.Status().epoch;
    a.timeMs=7;
    SessionProbe::DeliverAvatar(d.client,a,true,d.t);
    REQUIRE(SessionProbe::AvatarTime(d.client)==7);
    a.timeMs=0xfffffff0u;
    SessionProbe::DeliverAvatar(d.client,a,false,d.t+.01);
    CHECK(SessionProbe::AvatarTime(d.client)==7);
}

TEST(Avatar_InterleavedPacketsDoNotReleaseTheCrowd) {
    Duo d(8723);
    d.net->config={.005,.005,0.,0.,false};
    d.HostLoads(c_Miami,32); d.ClientLoads(c_Miami,32,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.6,false);
    REQUIRE(!d.clientWorld.puppets.empty());
    const auto before=d.clientWorld.puppets.size();
    int releases=0;
    d.clientWorld.duringNpcRelease=[&]{ ++releases; };
    MsgAvatarState frame{};
    frame.epoch=d.client.Status().epoch;
    frame.timeMs=SessionProbe::AvatarTime(d.client);
    d.net->config.cut=true;
    for (unsigned i=0;i<14;++i) {
        frame.timeMs+=100;
        SessionProbe::DeliverAvatar(d.client,frame,true,d.t);
        d.Step(.1,false);
    }
    CHECK(!releases && d.clientWorld.puppets.size()==before);
    // Duplicate timestamps do not act as a keepalive during a real loss.
    for (unsigned i=0;i<10;++i) {
        SessionProbe::DeliverAvatar(d.client,frame,false,d.t);
        d.Step(.1,false);
    }
    CHECK(releases>0 && d.clientWorld.puppets.empty());
}

TEST(NpcPose_DelayedAvatarAloneDoesNotRetireAdvancingMotion) {
    for (const bool stillStreaming:{true,false}) {
        SessionConfig cfg;
        cfg.avatarInterval=1.18;
        Duo d(9057,cfg,{});
        d.net->config={.001,.001,0.,0.,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.Step(.48);
        REQUIRE(!d.clientWorld.puppets.empty());
        int retired=0;
        d.clientWorld.duringNpcRelease=[&]{ ++retired; };
        d.net->config.cut=!stillStreaming;
        d.Step(.58);
        if (stillStreaming) CHECK(retired==0 && !d.clientWorld.puppets.empty());
        else CHECK(retired==1 && d.clientWorld.puppets.empty());
    }
}

TEST(NpcPose_DenseRigsWithPropsShareTheSameFullFrameBudget) {
    SessionConfig cfg;
    cfg.npcPoseFullRate=16;
    cfg.npcPoseInterval=.05;
    Duo d(9058,cfg,cfg);
    d.net->config={.001,.001,0.,0.,false};
    d.HostLoads(c_Miami,14); d.ClientLoads(c_Miami,14,0.f);
    for (uint64_t id=0x1000;id<0x100e;++id) {
        d.hostWorld.npcs.at(id).xf.pos=d.clientWorld.npcs.at(id).xf.pos={float(id-0x1000),1,0};
        auto& pose=d.hostWorld.npcPoses[id];
        pose.rotations.resize(kMaxPoseBones);
        pose.visual.key=24;
        pose.visual.local.pos={.1f,0,1.1f};
    }
    d.Start(); d.Step(2.,false);
    REQUIRE(d.client.Synced());
    for (int i=0;i<80;++i) {
        for (auto& [id,pose]:d.hostWorld.npcPoses) {
            const float a=.02f*i;
            pose.rotations.assign(kMaxPoseBones,Quat{0,std::sin(a),0,std::cos(a)});
        }
        d.Step(d.dt,false);
    }
    for (const auto& [id,pose]:d.hostWorld.npcPoses) {
        REQUIRE(d.clientWorld.shownNpcPoses.count(id));
        const auto& remote=d.clientWorld.shownNpcPoses.at(id);
        REQUIRE(remote.rotations.size()==kMaxPoseBones);
        CHECK(remote.visual.key==24 && remote.rotations.back().y>.72f);
    }
}

TEST(NpcPose_NewActorWithSameRootAndBonesStartsANewStream) {
    Duo d(8556);
    d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
    auto& pose=d.hostWorld.npcPoses[0x1000];
    pose.rotations.resize(100);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
    REQUIRE(d.clientWorld.shownNpcPoses.count(0x1000));
    int cleared=0;
    d.clientWorld.duringNpcRelease=[&]{ ++cleared; };
    ++d.hostWorld.npcs.at(0x1000).localInstance;
    pose.rotations[9]={0,.6f,0,.8f};
    d.Step(.9,false);
    CHECK(cleared==1);
    REQUIRE(d.clientWorld.shownNpcPoses.count(0x1000));
    CHECK(d.clientWorld.shownNpcPoses.at(0x1000).rotations[9].y>.59f);
}

TEST(NpcPose_SceneExitInsidePresentationStopsTheFrameAndAllowsReentry) {
    for (int phase=0;phase<5;++phase) {
        Duo d(8592);
        d.HostLoads(c_Sapienza,8); d.ClientLoads(c_Sapienza,8,0.f);
        d.hostWorld.npcPoses[0x1000].rotations.resize(40);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        REQUIRE(d.clientWorld.shownNpcPoses.count(0x1000));
        const bool sender=phase==2 || phase==3;
        auto& world=sender ? d.hostWorld : d.clientWorld;
        auto& session=sender ? d.host : d.client;
        bool fired=false;
        auto unload=[&]{ fired=true; world.inScene=false; session.OnLocalSceneUnloaded(); };
        if (phase==0) world.duringNpcShow=unload;
        if (phase==1) world.duringNpcTransform=unload;
        if (phase==2) world.duringNpcRead=unload;
        if (phase==3) world.duringNpcWatch=unload;
        if (phase==4) {
            world.duringNpcRelease=unload;
            ++d.hostWorld.npcs.at(0x1000).localInstance;
        }
        d.Step(.45,false);
        CHECK(fired && !session.Synced() && world.shownNpcPoses.empty() && world.puppets.empty());
        if (sender) d.HostLoads(c_Sapienza,8);
        else d.ClientLoads(c_Sapienza,8,0.f);
        REQUIRE(d.StepUntilSynced(5)); d.Step(1.,false);
        CHECK(!d.clientWorld.puppets.empty());
    }
}

namespace {
MsgNpcPose EarlyFrame(uint32_t epoch,uint64_t id,uint32_t stamp,uint8_t segment=0) {
    MsgNpcPose p{};
    p.epoch=epoch; p.id=id; p.timeMs=stamp; p.segment=segment;
    p.boneCount=3;
    p.rotations.resize(3);
    return p;
}
MsgNpcSnapshot MatchingPosition(const MsgNpcPose& frame,uint32_t stamp) {
    NpcState n{};
    n.id=frame.id; n.generation=frame.generation; n.segment=frame.segment;
    n.flags=NpcFlag_Alive;
    return {frame.epoch,1,stamp,{n}};
}
}

TEST(PoseInbox_BoundedFullOnlyAndNoDuplicateRenewal) {
    EarlyNpcPoses buffer;
    auto delta=EarlyFrame(5,1,12);
    delta.full=false;
    CHECK(!buffer.Offer(std::move(delta),1.));
    CHECK(!buffer.Offer(EarlyFrame(5,0,12),1.));
    auto invalid=EarlyFrame(5,1,12);
    invalid.rotations.clear();
    CHECK(!buffer.Offer(std::move(invalid),1.));
    for (size_t i=1;i<=EarlyNpcPoses::Limit;++i) REQUIRE(buffer.Offer(EarlyFrame(5,i,12),1.));
    CHECK(!buffer.Offer(EarlyFrame(5,1000,12),1.));
    CHECK(!buffer.Offer(EarlyFrame(5,1,12),1.4));
    CHECK(!buffer.Offer(EarlyFrame(5,1,10),1.41));
    auto move=MatchingPosition(EarlyFrame(5,1,12),12);
    CHECK(!buffer.Take(move.npcs.front(),5,12,1.46));
    REQUIRE(buffer.Offer(EarlyFrame(5,1000,12),1.46));
    REQUIRE(buffer.Offer(EarlyFrame(5,1001,12),1.46));
    buffer.Prune(1.47);
    CHECK(!buffer.Empty());
    buffer.Prune(2.);
    CHECK(buffer.Empty());
    REQUIRE(buffer.Offer(EarlyFrame(5,1002,12),2.1));
    buffer.Clear();
    CHECK(buffer.Empty());
}

TEST(PoseInbox_ChecksSenderAndReceiverClocksAndActorIdentity) {
    for (int mode=0;mode<8;++mode) {
        EarlyNpcPoses buffer;
        auto move=MatchingPosition(EarlyFrame(1,2,900),900);
        auto& actor=move.npcs.front();
        REQUIRE(buffer.Offer(EarlyFrame(1,2,900),1.));
        if (mode==0) ++move.epoch;
        if (mode==1) ++actor.generation;
        if (mode==2) ++actor.segment;
        if (mode==3) actor.flags=0;
        if (mode==4) actor.flags|=NpcFlag_Pacified;
        if (mode==5) move.timeMs=1351;
        if (mode==6) move.timeMs=449;
        CHECK(!buffer.Take(actor,move.epoch,move.timeMs,mode==7?.99:1.04));
        CHECK(buffer.Empty());
    }
    EarlyNpcPoses buffer;
    auto n=MatchingPosition(EarlyFrame(1,2,40),40).npcs.front();
    REQUIRE(buffer.Offer(EarlyFrame(1,2,0xfffffff0u),1.));
    REQUIRE(buffer.Offer(EarlyFrame(1,2,8),1.02));
    REQUIRE(!buffer.Offer(EarlyFrame(1,2,0xffffffffu),1.03));
    ++n.id;
    CHECK(!buffer.Take(n,1,40,1.04));
    --n.id;
    auto sample=buffer.Take(n,1,0xfffffff0u,1.05);
    REQUIRE(sample && sample->pose.timeMs==8 && sample->received==1.02);
    CHECK(buffer.Empty());
}

namespace {
MsgNpcPose EarlyChange(const MsgNpcPose& frame,uint16_t age) {
    auto delta=frame;
    delta.full=false; delta.baseAgeMs=age; delta.timeMs+=age;
    delta.changed={2};
    delta.rotations={{0,.6f,0,.8f}};
    return delta;
}
}

TEST(PoseInbox_OnlyLatestExactUpdateWithinBothWindows) {
    EarlyNpcPoses buffer;
    const auto frame=EarlyFrame(6,234,0xffffff00u,255);
    const auto row=MatchingPosition(frame,frame.timeMs+400).npcs.front();
    REQUIRE(!buffer.Follow(EarlyChange(frame,15),2.));
    REQUIRE(buffer.Empty());
    REQUIRE(buffer.Offer(MsgNpcPose(frame),2.));
    for (int i=0;i<8;i++) {
        auto wrong=EarlyChange(frame,300);
        if (i==0) ++wrong.epoch;
        if (i==1) ++wrong.generation;
        if (i==2) ++wrong.id;
        if (i==3) ++wrong.segment;
        if (i==4) ++wrong.boneCount;
        if (i==5) ++wrong.baseAgeMs;
        if (i==6) wrong.full=true;
        if (i==7) wrong.changed.clear();
        CHECK(!buffer.Follow(std::move(wrong),2.30));
    }
    REQUIRE(buffer.Follow(EarlyChange(frame,300),2.32));
    REQUIRE(buffer.Follow(EarlyChange(frame,400),2.40));
    CHECK(!buffer.Follow(EarlyChange(frame,350),2.41));
    CHECK(!buffer.Follow(EarlyChange(frame,400),2.42));
    CHECK(!buffer.Follow(EarlyChange(frame,851),2.43));
    CHECK(!buffer.Follow(EarlyChange(frame,420),2.39));
    buffer.Prune(2.5);
    auto sample=buffer.Take(row,6,frame.timeMs+402,2.52);
    REQUIRE(sample && sample->update);
    CHECK(sample->referenceExpired);
    CHECK(sample->updated==2.40 && sample->update->timeMs==frame.timeMs+400);
    CHECK(buffer.Empty());
}

TEST(PoseInbox_LatePositionAllowsContinuousUpdatesButNoIndefiniteRenewal) {
    const auto frame=EarlyFrame(7,987,1000,1);
    auto row=MatchingPosition(frame,1780).npcs.front();
    for (int mode:{0,1,2}) {
        EarlyNpcPoses buffer;
        REQUIRE(buffer.Offer(MsgNpcPose(frame),3.));
        REQUIRE(buffer.Follow(EarlyChange(frame,350),3.35));
        CHECK(!buffer.Follow(EarlyChange(frame,801),3.5));
        REQUIRE(buffer.Follow(EarlyChange(frame,700),3.73));
        if (mode==0) {
            auto result=buffer.Take(row,7,1780,3.83);
            REQUIRE(result && result->referenceExpired && result->update);
            CHECK(result->update->timeMs==1700);
        } else if (mode==1) {
            CHECK(!buffer.Follow(EarlyChange(frame,1050),4.20));
            CHECK(!buffer.Take(row,7,2070,4.21));
        } else {
            for (int i=3;i<=5;++i) REQUIRE(buffer.Follow(EarlyChange(frame,static_cast<uint16_t>(i*350)),3.+i*.35));
            CHECK(!buffer.Follow(EarlyChange(frame,2001),4.96));
            CHECK(!buffer.Follow(EarlyChange(frame,1999),5.01));
            CHECK(!buffer.Take(row,7,2920,5.02));
        }
        CHECK(buffer.Empty());
    }
}

TEST(PoseInbox_PairedUpdatesExpireAndRetireWithTheirReference) {
    const auto frame=EarlyFrame(7,987,1000,1);
    for (int mode=0;mode<9;++mode) {
        EarlyNpcPoses buffer;
        REQUIRE(buffer.Offer(MsgNpcPose(frame),3.));
        REQUIRE(buffer.Follow(EarlyChange(frame,350),3.35));
        auto row=MatchingPosition(frame,1440).npcs.front();
        if (mode==0) buffer.Forget(frame.id);
        if (mode==1) buffer.Clear();
        if (mode==2) ++row.generation;
        if (mode==3) row.flags=0;
        if (mode==4) row.flags|=NpcFlag_Pacified;
        if (mode==5) ++row.segment;
        CHECK(!buffer.Take(row,mode==6?8:7,mode==7?1801:1440,mode==8?3.81:3.60));
        CHECK(buffer.Empty());
    }
}

TEST(Session_LateFirstWaypointPresentsFreshUpdateButNeverRenewsExpiredBasis) {
    for (const auto& scene:{c_Paris,c_Miami}) {
        Duo d(4828); d.HostLoads(scene,3); d.ClientLoads(scene,3,0);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& client=d.client;
        auto frame=EarlyFrame(client.Status().epoch,9871,433);
        frame.rotations[2]={.8f,0,0,.6f};
        SessionProbe::Deliver(client,MsgType::NpcPose,frame,d.t);
        const auto change=EarlyChange(frame,333);
        SessionProbe::Deliver(client,MsgType::NpcPose,change,d.t+.4,true);
        REQUIRE(!SessionProbe::HasStream(client,frame.id));
        REQUIRE(!d.clientWorld.puppets.contains(frame.id));
        SessionProbe::Deliver(client,MsgType::NpcSnapshot,MatchingPosition(frame,800),d.t+.46);
        REQUIRE(!SessionProbe::Waiting(client));
        CHECK(SessionProbe::HasPose(client,frame.id,766,d.t+.4));
        CHECK(!SessionProbe::HasBasis(client,frame.id,433));
        Pose out;
        REQUIRE(SessionProbe::LatestPose(client,frame.id,out));
        REQUIRE(out.rotations.size()==3);
        CHECK(std::abs(out.rotations[1].y-.6f)<.01f);
        CHECK(std::abs(out.rotations[2].x-.8f)<.01f);
        SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(frame,550),d.t+.55);
        CHECK(SessionProbe::HasPose(client,frame.id,766,d.t+.4));
        frame.timeMs=1100;
        SessionProbe::Deliver(client,MsgType::NpcPose,frame,d.t+.7);
        CHECK(SessionProbe::HasBasis(client,frame.id,1100));
        SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(frame,100),d.t+.8);
        CHECK(SessionProbe::HasPose(client,frame.id,1200,d.t+.8));
    }
}

TEST(Session_EarlyUpdateWithLiveReferenceKeepsTheNextDeltaDecodable) {
    Duo d(4829); d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    auto& client=d.client;
    auto frame=EarlyFrame(client.Status().epoch,9872,150);
    SessionProbe::Deliver(client,MsgType::NpcPose,frame,d.t);
    SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(frame,100),d.t+.1);
    SessionProbe::Deliver(client,MsgType::NpcSnapshot,MatchingPosition(frame,260),d.t+.11);
    CHECK(SessionProbe::HasPose(client,frame.id,250,d.t+.1));
    CHECK(SessionProbe::HasBasis(client,frame.id,150));
    SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(frame,200),d.t+.2);
    CHECK(SessionProbe::HasPose(client,frame.id,350,d.t+.2));
}

TEST(Story_FirstPoseAndWaypointCanBothOvertakeTheHostContinuation) {
    for (const auto& map:{c_Paris,c_Miami}) {
        Duo d(4851); d.HostLoads(map,3); d.ClientLoads(map,3,0);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& client=d.client;
        const auto epoch=client.Status().epoch;
        for (int order=0;order<3;++order) {
            const auto frameId=uint64_t(9880+order);
            SessionProbe::DeliverOwners(client,{epoch,{{frameId,NpcOwner_Client,1,true,false}}},d.t);
            auto first=EarlyFrame(epoch,frameId,1100);
            first.generation=2;
            auto position=MatchingPosition(first,1120);
            position.npcs.front().screenplayPerformer=true;
            const auto waypoint=[&](double t) {
                SessionProbe::Deliver(client,MsgType::NpcSnapshot,position,t,true);
            };
            if (order==0) waypoint(d.t+.01);
            SessionProbe::Deliver(client,MsgType::NpcPose,first,d.t+.02,true);
            SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(first,40),d.t+.06);
            if (order==1) waypoint(d.t+.07);
            CHECK(!SessionProbe::HasStream(client,frameId));
            CHECK(!d.clientWorld.puppets.contains(frameId));
            SessionProbe::DeliverOwners(client,{epoch,{{frameId,NpcOwner_Host,2,true,true}}},d.t+.09);
            if (order==2) {
                CHECK(!SessionProbe::HasStream(client,frameId));
                waypoint(d.t+.10);
            }
            REQUIRE(SessionProbe::PositionReceived(client,frameId));
            CHECK(SessionProbe::HasPose(client,frameId,1140,d.t+.06));
            CHECK(SessionProbe::HasBasis(client,frameId,1100));
            CHECK(!SessionProbe::Waiting(client));
            SessionProbe::Deliver(client,MsgType::NpcPose,EarlyChange(first,120),d.t+.14);
            CHECK(SessionProbe::HasPose(client,frameId,1220,d.t+.14));
        }
    }
}

TEST(Story_EarlySkeletonNeedsExactAndTimelyHostContinuation) {
    Duo d(4852); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    auto& client=d.client;
    const auto epoch=client.Status().epoch;
    for (int mode=0;mode<7;++mode) {
        const auto id=uint64_t(9960+mode);
        SessionProbe::DeliverOwners(client,{epoch,{{id,NpcOwner_Client,1,true,false}}},d.t);
        auto frame=EarlyFrame(epoch,id,1500);
        frame.generation=mode==0?1u:mode==1?3u:2u;
        if (mode==2) ++frame.epoch;
        SessionProbe::Deliver(client,MsgType::NpcPose,frame,d.t+.01);
        const auto grantTime=d.t+(mode==3?.26:.10);
        SessionProbe::DeliverOwners(client,{epoch,{{id,NpcOwner_Host,2,true,mode!=4 && mode!=5}},mode==5},grantTime);
        auto actual=EarlyFrame(epoch,id,1500,mode==6?1:0);
        actual.generation=2;
        SessionProbe::Deliver(client,MsgType::NpcSnapshot,MatchingPosition(actual,1510),grantTime+.01);
        CHECK(!SessionProbe::PoseReceived(client,id));
        CHECK(!SessionProbe::Waiting(client));
    }
}

TEST(Session_EarlyPoseDecodesFollowingDeltaWithoutCreatingMovement) {
    Duo d(4826); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    auto& receiver=d.client;
    auto frame=EarlyFrame(receiver.Status().epoch,9871,1020);
    SessionProbe::Deliver(receiver,MsgType::NpcPose,frame,d.t,true);
    REQUIRE(SessionProbe::Waiting(receiver));
    CHECK(!SessionProbe::HasStream(receiver,frame.id));
    CHECK(!d.clientWorld.puppets.contains(frame.id));
    SessionProbe::Deliver(receiver,MsgType::NpcSnapshot,MatchingPosition(frame,1010),d.t+.08,true);
    REQUIRE(!SessionProbe::Waiting(receiver));
    REQUIRE(SessionProbe::HasPose(receiver,frame.id,1020,d.t));
    frame.full=false; frame.baseAgeMs=90; frame.timeMs=1110;
    frame.changed={2}; frame.rotations={{0,.6f,0,.8f}};
    SessionProbe::Deliver(receiver,MsgType::NpcPose,frame,d.t+.14);
    CHECK(SessionProbe::HasPose(receiver,frame.id,1110,d.t+.14));
}

TEST(Session_RecoveredCrowdPacketHonorsSceneActorAndMovementLifetime) {
    for (int mode:{0,1,2,3,4}) {
        Duo d(5210+mode); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& client=d.client;
        auto frame=EarlyFrame(client.Status().epoch,9875,1020);
        const auto packet=[&](uint16_t seq,bool sample) {
            Connection tx({1,1},seq,0,45);
            if (sample) {
                tx.SendUnreliable(MsgType::NpcSnapshot,Encode(MatchingPosition(frame,1010)));
                tx.SendUnreliable(MsgType::NpcPose,Encode(frame));
            } else tx.SendUnreliable(MsgType::AvatarState,{0});
            std::vector<std::vector<uint8_t>> batch;
            tx.Flush(0.,batch);
            return batch.at(0);
        };
        Connection rx({2,2},1,0,45);
        Message msg;
        for (auto seq:{3,75}) {
            auto bytes=packet(static_cast<uint16_t>(seq),false);
            REQUIRE(rx.Receive(bytes.data(),bytes.size(),d.t));
            REQUIRE(rx.PopMessage(msg));
        }
        auto delayed=packet(5,true);
        const auto arrival=d.t+.10;
        if (mode==1)
            SessionProbe::Deliver(client,MsgType::NpcDied,MsgNpcDied{frame.epoch,frame.id},d.t);
        if (mode==2)
            SessionProbe::Deliver(client,MsgType::NpcOwners,
                MsgNpcOwners{frame.epoch,{{frame.id,NpcOwner_Client,1}}},d.t);
        if (mode==3) {
            const auto save=d.host.CaptureSave(); REQUIRE(!save.empty());
            REQUIRE(d.host.LoadSave(save,true,true)); d.Step(3.,false);
            REQUIRE(client.Synced() && client.Status().epoch!=frame.epoch);
        }
        if (mode==4) {
            auto newer=EarlyFrame(frame.epoch,frame.id,1100,1);
            SessionProbe::Deliver(client,MsgType::NpcSnapshot,MatchingPosition(newer,1090),d.t);
            SessionProbe::Deliver(client,MsgType::NpcPose,newer,d.t);
        }
        // Keep the transport clock independent of the simulated game load.
        REQUIRE(rx.Receive(delayed.data(),delayed.size(),arrival));
        for (int i=0;i<2;++i) {
            REQUIRE(rx.PopMessage(msg)); REQUIRE(msg.late);
            SessionProbe::DeliverMessage(client,msg,d.t+.10);
        }
        CHECK(SessionProbe::HasPose(client,frame.id,1020,d.t+.10)==(mode==0));
        CHECK(!SessionProbe::Waiting(client));
        if (mode==4) CHECK(SessionProbe::HasPose(client,frame.id,1100,d.t));
    }
}

TEST(Session_NewPoseWaitsAcrossLastOldSegmentButCannotRewindPlayback) {
    Duo d(4827); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    auto& s=d.client;
    auto old=EarlyFrame(s.Status().epoch,9840,1000,255);
    auto fresh=EarlyFrame(old.epoch,old.id,1100,0);
    SessionProbe::Deliver(s,MsgType::NpcSnapshot,MatchingPosition(old,1000),d.t);
    SessionProbe::Deliver(s,MsgType::NpcPose,old,d.t);
    SessionProbe::Deliver(s,MsgType::NpcPose,fresh,d.t+.01);
    SessionProbe::Deliver(s,MsgType::NpcSnapshot,MatchingPosition(old,1050),d.t+.02);
    REQUIRE(SessionProbe::Waiting(s) && SessionProbe::HasPose(s,old.id,1000,d.t));
    SessionProbe::Deliver(s,MsgType::NpcSnapshot,MatchingPosition(fresh,1100),d.t+.03);
    REQUIRE(SessionProbe::HasPose(s,fresh.id,1100,d.t+.01));
    SessionProbe::Deliver(s,MsgType::NpcPose,old,d.t+.04,true);
    fresh.timeMs=1090;
    SessionProbe::Deliver(s,MsgType::NpcPose,fresh,d.t+.05,true);
    CHECK(!SessionProbe::Waiting(s) && SessionProbe::HasPose(s,old.id,1100,d.t+.01));
}

TEST(Session_EarlyPoseCannotCrossOwnershipDeathOrSaveLoad) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4828); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& s=d.client;
        auto p=EarlyFrame(s.Status().epoch,9123,1020);
        auto save=d.host.CaptureSave(); REQUIRE(!save.empty());
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t);
        REQUIRE(SessionProbe::Waiting(s));
        MsgNpcOwners owners{p.epoch,{{p.id,NpcOwner_Client,1}}};
        SessionProbe::Deliver(s,MsgType::NpcOwners,owners,d.t);
        REQUIRE(!SessionProbe::Waiting(s));
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t);
        CHECK(!SessionProbe::Waiting(s));
        ++p.id;
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t);
        SessionProbe::Deliver(s,MsgType::NpcDied,MsgNpcDied{p.epoch,p.id},d.t);
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t);
        CHECK(!SessionProbe::Waiting(s));
        ++p.id;
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t);
        REQUIRE(SessionProbe::Waiting(s));
        REQUIRE(d.host.LoadSave(save,true,true)); d.Step(3.,false);
        REQUIRE(s.Synced() && s.Status().epoch!=p.epoch);
        CHECK(!SessionProbe::Waiting(s));
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t,true);
        p.epoch=s.Status().epoch;
        SessionProbe::Deliver(s,MsgType::NpcSnapshot,MatchingPosition(p,p.timeMs),d.t+.01);
        CHECK(!SessionProbe::HasPose(s,p.id,p.timeMs,d.t));
        SessionProbe::Deliver(s,MsgType::NpcPose,p,d.t+.02);
        CHECK(SessionProbe::HasPose(s,p.id,p.timeMs,d.t+.02));
    }
}

TEST(Interpolation_OvertakenPoseOnlyEntersAStillUnplayedGap) {
    for (const uint32_t base:{1000u,0xffffff00u}) {
        PoseBuffer playback(.2);
        playback.SetHoldGap(.45);
        Pose first,late,last,out;
        first.rotations.resize(3);
        late=last=first;
        late.pelvisPos.z=.5f; last.pelvisPos.z=1.f;
        const double t=base*.001;
        playback.Push(1.,base,first);
        CHECK(!playback.FillPoseGap(base+584,t+.49,late));
        playback.Push(1.7,base+667,last);
        Pose other=late;
        other.rotations.resize(2);
        CHECK(!playback.FillPoseGap(base+584,t+.49,other));
        CHECK(!playback.FillPoseGap(base+584,t+.59,late));
        CHECK(!playback.FillPoseGap(base+584,t+.58,late));
        CHECK(!playback.FillPoseGap(base+584,std::numeric_limits<double>::quiet_NaN(),late));
        CHECK(!playback.FillPoseGap(base+667,t+.49,late));
        CHECK(!playback.FillPoseGap(base+700,t+.49,late));
        CHECK(!playback.FillPoseGap(base+300,t+.1,late));
        const auto delay=playback.Wanted(.01,2.);
        REQUIRE(playback.FillPoseGap(base+584,t+.49,late));
        CHECK(playback.Wanted(.01,2.)==delay);
        CHECK(!playback.FillPoseGap(base+584,t+.49,late));
        REQUIRE(playback.SampleAt(t+.49,out)); CHECK(out.pelvisPos.z<.0001f);
        REQUIRE(playback.SampleAt(t+.584,out)); CHECK(std::fabs(out.pelvisPos.z-.5f)<.0001f);
        REQUIRE(playback.SampleAt(t+.9,out)); CHECK(out.pelvisPos.z==1.f);
        playback.Push(1.85,base+800,first);
        CHECK(!playback.FillPoseGap(base+745,t+.68,late)); // normal movement
        playback.Clear();
        CHECK(!playback.FillPoseGap(base+745,t+.68,late));
    }
}

TEST(NpcPose_HistoricalDeltaCannotPromoteAReference) {
    ReceivedPoseBasis state;
    Pose out;
    MsgNpcPose m;
    m.boneCount=4; m.rotations.resize(4); m.timeMs=100;
    REQUIRE(state.Read(m,out));
    m.timeMs=900; m.rotations[0]={0,.6f,0,.8f};
    REQUIRE(state.Read(m,out));
    CHECK(!state.ReadHistoricalDelta(m,out));
    m.full=false; m.timeMs=980; m.baseAgeMs=880;
    m.changed={2}; m.rotations={{.6f,0,0,.8f}};
    REQUIRE(state.ReadHistoricalDelta(m,out));
    CHECK(out.rotations[0].y==0 && out.rotations[1].x==.6f);
    m.baseAgeMs=80;
    REQUIRE(state.ReadHistoricalDelta(m,out));
    CHECK(out.rotations[0].y==.6f && out.rotations[1].x==.6f);
    m.baseAgeMs=79;
    CHECK(!state.ReadHistoricalDelta(m,out));
    m.baseAgeMs=880; m.boneCount=3;
    CHECK(!state.ReadHistoricalDelta(m,out));
    CHECK(state.stamp==900 && state.prior.stamp==100 && !state.usingPrior);
    CHECK(state.rotations[1].x==0 && state.prior.rotations[1].x==0);
}

TEST(PoseDelivery_UsesSendTimeRejectsOldEvidenceAndBoundsOffers) {
    PoseDelivery d;
    d.Sent(4,1.);
    d.Sent(5,1.08);
    d.Sent(6,1.16);
    d.Observe([](uint64_t token){return token==5;});
    CHECK(d.confirmed==1.08);
    d.Observe([](uint64_t token){return token==4;});
    CHECK(d.confirmed==1.08);
    CHECK(!d.Due(1.29,1.16));
    CHECK(d.Due(1.41,1.25));
    d.Offered(1.41);
    CHECK(!d.Due(1.51,1.42));
    CHECK(!d.Due(1.61,1.39));
    CHECK(!d.Due(1.61,1.60));
    CHECK(d.Due(1.62,1.52));
    for (unsigned i=0;i<8;++i) d.Sent(10+i,1.7+.08*i);
    d.Observe([](uint64_t token){return token<=12;});
    CHECK(d.confirmed==1.08);
    d.Observe([](uint64_t token){return token==17;});
    CHECK(d.confirmed>2.25);
}

TEST(Session_MotionRecoveryOnlyAppliesToActiveNearbyRigsUnderLoss) {
    for (int mode:{0,1,2,3,4}) {
        SessionConfig cfg;
        cfg.npcPoseFullRate=mode==3 ? 1 : 0;
        Duo d(4829,cfg,cfg);
        d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0);
        auto& world=d.hostWorld;
        world.npcs.at(0x1000).xf.pos={mode==2?21.f:3.f,0.f,0.f};
        auto& q=world.npcPoses[0x1000].rotations;
        q.resize(40);
        world.player.pos=d.clientWorld.player.pos={};
        d.Start(); d.Step(2.,false);
        REQUIRE(d.host.Synced());
        if (mode) d.net->config.loss=.15;
        for (int i=0;i<480;++i) {
            if (mode!=4) q[2]=Normalize(Quat{.3f*std::sin(i*.1f),.2f,.1f,.8f});
            d.Step(d.dt,false);
        }
        CHECK(d.host.Synced() && d.client.Synced());
        const auto count=d.host.Status().stats.motionExtras;
        CHECK_MSG(bool(count)==(mode==1),"mode %d extra %llu",mode,static_cast<unsigned long long>(count));
        CHECK(count<=40);
    }
}

TEST(PoseRounds_KeepTwelveHzAtSixtyAndSkipMissedRounds) {
    double due=0,now=0;
    unsigned rounds=0;
    for (int i=0;i<600;++i,now+=1./60.) rounds+=PoseRoundDue(now,1./12.,due);
    CHECK(rounds==120);
    REQUIRE(PoseRoundDue(12.,1./12.,due));
    CHECK(!PoseRoundDue(12.+1./60.,1./12.,due));
}

TEST(Session_FreshBonesKeepNearMotionCurrentDuringLoss) {
    // At a stop, ordinary refresh is 360 ms plus one 15 Hz sample.
    // Nearby animation on a lossy link must get another opportunity
    // earlier, without multiplying refreshes for distant actors.
    for (bool loss:{false,true}) {
        Duo d(4829);
        d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
        auto& world=d.hostWorld;
        for (auto id:{0x1000,0x1001}) {
            world.npcs.at(id).xf.pos={id==0x1000?3.f:21.f,0.f,0.f};
            world.npcPoses[id].rotations.resize(40);
        }
        world.player.pos=d.clientWorld.player.pos={};
        d.Start(); d.Step(2.,false);
        REQUIRE(d.client.Synced());
        if (loss) d.net->config.loss=.15;
        d.Step(4.,false);
        double gaps[2]={};
        for (unsigned i=0;i<240;++i) {
            d.Step(d.dt,false);
            for (int j=0;j<2;++j) {
                const auto sent=SessionProbe::MovementSent(d.host,0x1000+j);
                REQUIRE(sent>=0.);
                gaps[j]=std::max(gaps[j],d.t-sent);
            }
        }
        CHECK(gaps[1]>.32 && gaps[1]<.45);
        if (loss) CHECK_MSG(gaps[0]<.29,"slow near refresh %.3f",gaps[0]);
        else CHECK(gaps[0]>.32 && gaps[0]<.45);
    }
}

TEST(Session_NpcPosesReachTheOtherGame) {
    Duo d(34);
    d.HostLoads(c_Miami, 5);
    d.ClientLoads(c_Miami, 5, 0.f);
    d.hostWorld.player.pos = { 2.f, 0.f, 0.f };
    d.clientWorld.player.pos = { 3.f, 0.f, 0.f }; // the host is nearer NPC 0, and the client near too
    Pose s_Pose;
    s_Pose.rotations.assign(5, Quat { 0.f, 0.f, 0.f, 1.f });
    s_Pose.rotations[2] = Quat { 0.f, 0.7071f, 0.f, 0.7071f };
    d.hostWorld.npcPoses[0x1000] = s_Pose;
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(2.0);

    CHECK(std::find(d.hostWorld.watchedNpcs.begin(), d.hostWorld.watchedNpcs.end(), 0x1000) != d.hostWorld.watchedNpcs.end());
    REQUIRE(d.clientWorld.shownNpcPoses.count(0x1000));
    CHECK(std::fabs(d.clientWorld.shownNpcPoses[0x1000].rotations[2].y - 0.7071f) < 0.01f);
}

// Puppets near the partner follow closely even over a laggy, lossy link.
TEST(Session_NearNpcsStayCloseUnderLag) {
    Duo d(41);
    d.net->config = { 0.03, 0.12, 0.05, 0.0, false };
    d.HostLoads(c_Miami, 25);
    d.ClientLoads(c_Miami, 25, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1006);
    d.clientWorld.player.pos = FakeWorld::Center(0x1006) + Vec3 { 1.f, 0.f, 0.f }; // together: the host runs all
    d.Start();
    REQUIRE(d.StepUntilSynced(3.0));
    d.Step(10.0);

    float s_Worst = 0.f;
    int s_Near = 0;

    for (const auto& [id, npc] : d.hostWorld.npcs) {
        if (Distance(npc.xf.pos, d.clientWorld.player.pos) > 60.f)
            continue;

        ++s_Near;
        s_Worst = std::max(s_Worst, Distance(npc.xf.pos, d.clientWorld.npcs[id].xf.pos));
    }

    CHECK(s_Near >= 5);
    // NPCs walk 1.2 m/s, played back about 0.2 s behind.
    CHECK_MSG(s_Worst < 0.6f, "worst near NPC %.2f m behind", s_Worst);
}

// NPCs far from the partner cost a fraction of what they did at the full rate.
TEST(Session_FarNpcsAreSentLessOften) {
    const auto s_Upload = [](float p_FarRange) -> double {
        SessionConfig s_Config;
        s_Config.npcFarRange = p_FarRange;
        Duo d(42, s_Config);
        d.HostLoads(c_Miami, 100);
        d.ClientLoads(c_Miami, 100, 0.f);
        d.hostWorld.player.pos = { 80.f, 0.f, 400.f };    // among the NPCs: the host runs them all
        d.clientWorld.player.pos = { 80.f, 0.f, 1400.f }; // 1 km off
        d.Start();

        if (!d.StepUntilSynced(3.0))
            return -1.0;

        d.Step(2.0);
        const auto s_Before = d.host.Status().stats.bytesSent;
        d.Step(5.0);
        return (d.host.Status().stats.bytesSent - s_Before) / 5.0;
    };

    const double s_Full = s_Upload(1e9f);
    const double s_Default = s_Upload(SessionConfig {}.npcFarRange);
    CHECK_MSG(s_Default > 0.0 && s_Default < s_Full * 0.45, "far NPCs %.0f B/s, at the full rate %.0f B/s", s_Default, s_Full);
}

TEST(Session_KnockOutsReachThePartnerOnce) {
    Duo d(43);
    d.HostLoads(c_Miami, 4);
    d.ClientLoads(c_Miami, 4, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(2.0);
    REQUIRE(d.clientWorld.puppets.count(0x1001));

    // The host's guard is knocked out (a thrown can, say): down on the client too, no longer a puppet.
    d.hostWorld.npcs[0x1001].flags |= NpcFlag_Pacified;
    d.Step(1.0);
    CHECK(d.clientWorld.knockOuts[0x1001] == 1);
    CHECK(!d.clientWorld.puppets.count(0x1001));

    // The client knocks one out itself: the host follows, and nothing echoes back.
    d.clientWorld.npcs[0x1002].flags |= NpcFlag_Pacified;
    d.Step(1.0);
    CHECK(d.hostWorld.knockOuts[0x1002] == 1);
    CHECK(d.hostWorld.knockOuts.count(0x1001) == 0);
    CHECK(d.clientWorld.knockOuts.count(0x1002) == 0);
    d.Step(2.0);
    CHECK(d.clientWorld.knockOuts[0x1001] == 1 && d.hostWorld.knockOuts[0x1002] == 1);
}

TEST(Session_ChatAndMarksReachThePartner) {
    Duo d(44);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.client.SendChat("guard at the stairs");
    d.host.SendChat("Wait for me", true);
    d.host.SendMark(0x1002, { 1.f, 2.f, 3.f });
    d.Step(0.5);

    REQUIRE(d.hostWorld.chat.size() == 1 && d.clientWorld.chat.size() == 1);
    CHECK(d.hostWorld.chat[0] == "guard at the stairs");
    CHECK(d.clientWorld.chat[0] == "!Wait for me");
    REQUIRE(d.clientWorld.marks.size() == 1);
    CHECK(d.clientWorld.marks[0].first == 0x1002 && std::fabs(d.clientWorld.marks[0].second.z - 3.f) < 1e-4f);
}

// Both learn the other's mod version; the host can send the partner away, who isn't left reconnecting.
TEST(Session_VersionsKnownAndKick) {
    SessionConfig s_Cfg;
    s_Cfg.modVersion = "9.9.9";
    Duo d(51, s_Cfg, s_Cfg);
    d.HostLoads(c_Miami, 2);
    d.ClientLoads(c_Miami, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    CHECK(d.client.Status().peerModVersion == "9.9.9" && d.host.Status().peerModVersion == "9.9.9");

    d.host.KickPeer("the host wants to play alone", d.t);
    d.Step(1.0);
    CHECK(d.host.Status().state == SessionState::Listening);
    CHECK(d.client.Status().state == SessionState::Failed && !d.client.Status().lostConnection);
    CHECK(HasNote(d.clientWorld, "the host wants to play alone"));
    CHECK(HasNote(d.hostWorld, "You removed Client"));
}

// What a player is up to reaches the other soon after it changes, and is forgotten once unheard.
TEST(Session_PlayerStateReachesThePartner) {
    Duo d(46);
    d.HostLoads(c_Miami, 2);
    d.Start();
    d.Step(1.0); // connected, the client still in the menus: the state goes anyway

    MsgPlayerState s_State;
    s_State.flags = PlayerFlag_Trespassing;
    s_State.threat = Threat_Hunted;
    s_State.menu = 4;
    s_State.stats.kills = 2;
    s_State.stats.targets = 1;
    d.host.SetLocalPlayerState(s_State);
    d.Step(0.3);

    REQUIRE(d.client.Status().peerStateKnown);
    CHECK(d.client.Status().peerState == s_State);
    CHECK(d.client.Status().peerSilence < 0.2);

    s_State.threat = Threat_Calm;
    d.host.SetLocalPlayerState(s_State);
    d.Step(0.3);
    CHECK(d.client.Status().peerState.threat == Threat_Calm);

    // Unheard for a few seconds: not known any more (the connection itself lasts longer).
    d.net->config.cut = true;
    d.Step(4.0);
    CHECK(!d.client.Status().peerStateKnown);
    CHECK(d.client.Status().peerSilence > 3.5);
    CHECK(d.client.Status().state == SessionState::Connected);
}

// A partner's game sending chat (or marks) in a flood gets a few through, then one a second.
TEST(Session_FloodsAreCapped) {
    Duo d(47);
    d.HostLoads(c_Miami, 2);
    d.ClientLoads(c_Miami, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    for (int i = 0; i < 100; ++i)
        d.client.SendChat("spam " + std::to_string(i));

    d.Step(2.0);
    CHECK(d.hostWorld.chat.size() >= 8 && d.hostWorld.chat.size() <= 12);
    CHECK(HasNote(d.hostWorld, "Too many messages"));
    CHECK(d.host.Status().floodDropped >= 85);

    // A while later, a line comes through as usual.
    d.Step(10.0);
    const size_t s_Before = d.hostWorld.chat.size();
    d.client.SendChat("are you there?");
    d.Step(0.5);
    REQUIRE(d.hostWorld.chat.size() == s_Before + 1);
    CHECK(d.hostWorld.chat.back() == "are you there?");
}

TEST(TeamLink_TapHoldAndCancelAreDifferentActions) {
    using namespace team;
    Link key;
    CHECK(key.Step(0,true,true,0)==Choice::Closed);
    CHECK(key.Step(85,true,false,0)==Choice::Focus);
    CHECK(key.Step(89,true,false,0)==Choice::Closed);
    key.Step(100,true,true,0);
    CHECK(key.Step(335,true,true,0)==Choice::Closed);
    CHECK(key.visible==Choice::Selecting);
    CHECK(key.Step(560,true,false,0)==Choice::Closed);
    for (auto [input,result]:std::vector<std::pair<unsigned,Choice>>{
        {Link::Up,Choice::Danger},{Link::Down,Choice::Assist},{Link::Left,Choice::Hold},{Link::Right,Choice::Confirm}}) {
        key.Step(600,true,true,0);
        CHECK(key.Step(630,true,true,input)==Choice::Closed);
        CHECK(key.visible==result);
        CHECK(key.Step(1050,true,true,input)==Choice::Closed);
        CHECK(key.Step(1060,true,false,0)==result);
        CHECK(key.visible==Choice::Closed);
        CHECK(key.Step(1070,true,false,0)==Choice::Closed);
    }
}
TEST(TeamLink_NoLeakedReleaseAcrossMenuFocusChatOrEpoch) {
    using namespace team;
    Link key;
    key.Step(0,true,true,Link::Up);
    key.Step(20,false,true,0);
    key.Step(30,true,true,0);
    CHECK(key.Step(60,true,false,0)==Choice::Closed);
    key.Step(70,false,true,0);
    CHECK(key.Step(100,true,false,0)==Choice::Closed);
    key.Step(110,true,true,Link::Left);
    key.Step(150,true,true,0,true);
    CHECK(key.Step(200,true,false,0)==Choice::Closed);
    key.Step(220,true,true,0);
    key.Step(300,true,true,Link::Up|Link::Left);
    CHECK(key.Step(310,true,false,0)==Choice::Closed);
    key.Step(330,true,false,Link::Down);
    key.Step(340,true,true,Link::Down);
    CHECK(key.Step(600,true,false,0)==Choice::Closed);
}
TEST(TeamLink_OnlyKnownSignalsWithinTheirLifetime) {
    for (int i=0;i<int(team::Status::Count);++i) CHECK(team::Read(team::Tokens[i])==i);
    CHECK(team::Read("")==-1);
    CHECK(team::Read("help")==-1);
    CHECK(team::Read("ack extra")==-1);
    CHECK(team::Active(0,2.9));
    CHECK(!team::Active(0,3.0));
    CHECK(team::Active(2,7.99));
    CHECK(!team::Active(2,8.));
    CHECK(!team::Active(1,-.01));
    CHECK(!team::Active(-1,0));
}
TEST(TeamLink_MissionOnlyBidirectionalNoChatPollution) {
    Duo d(48);
    d.Start();
    d.host.SendMissionEvent("WoC_Link","assist");
    d.Step(.3);
    CHECK(d.clientWorld.peerEvents.empty());
    d.HostLoads(c_Miami,3);
    d.ClientLoads(c_Miami,3,0.f);
    REQUIRE(d.StepUntilSynced(3.0));
    d.host.SendMissionEvent("WoC_Link","assist");
    d.host.SendMissionEvent("WoC_Link","junk");
    d.client.SendMissionEvent("WoC_Link","ack");
    d.Step(.6);
    CHECK(std::count(d.clientWorld.peerEvents.begin(),d.clientWorld.peerEvents.end(),"WoC_Link:assist")==1);
    CHECK(std::count(d.hostWorld.peerEvents.begin(),d.hostWorld.peerEvents.end(),"WoC_Link:ack")==1);
    CHECK(std::count(d.clientWorld.peerEvents.begin(),d.clientWorld.peerEvents.end(),"WoC_Link:junk")==0);
    CHECK(d.clientWorld.chat.empty() && d.hostWorld.chat.empty());
}
TEST(PartnerRail_PromptUsesVisiblePartnerAndReleasesOnNpcEntry) {
    team::RailSelection guard;
    const Vec3 front{0,-1,0}, behind{0,1,0};
    guard.BeginLive({},front,&front,behind);
    CHECK(guard.selected);
    guard.Consider({.35f,-1,0});
    CHECK(!guard.selected);
    guard.BeginLive({},front,&behind,front);
    CHECK(!guard.selected);
    guard.BeginLive({},front,nullptr,front);
    CHECK(guard.selected);
}
TEST(PartnerRail_PreserveNearbyNpcIncludingTieAndCrossing) {
    team::RailSelection choice;
    CHECK(!choice.selected);
    const Vec3 front{0,-1,0};
    choice.Begin({},front,front);
    CHECK(choice.selected);
    choice.Consider({1.25f,-1,0});
    CHECK(choice.selected);
    choice.Consider({0,-1,0});
    CHECK(!choice.selected);
    choice.Begin({},front,{.35f,-1,0});
    choice.Consider({0,-1.2f,0});
    CHECK(!choice.selected);
    choice.Begin({},front,{.8f,-.2f,0});
    CHECK(!choice.selected);
    choice.Begin({},front,{0,1,0});
    CHECK(!choice.selected);
    choice.Begin({},front,{0,-1,3});
    CHECK(!choice.selected);
    choice.Begin({},front,{0,-3,0});
    CHECK(!choice.selected);
    choice.Begin({10,5,0},{1,0,0},{11,5,0});
    CHECK(choice.selected);
    choice.Consider({11,5,2});
    CHECK(choice.selected);
    choice.Consider({10.9f,5.02f,0});
    CHECK(!choice.selected);
    choice.Begin({},front,{NAN,-1,0});
    CHECK(!choice.selected);
}

TEST(PartnerRail_AdjacentNpcRemainsAvailableOnEitherSide) {
    team::RailSelection choice;
    // 47 faces his teammate slightly more directly. The stock prompt may
    // still be on the adjacent NPC, e.g. after a camera turn at a railing.
    for (float side:{-.65f,.65f}) {
        for (float depth:{.65f,1.05f,1.65f}) {
            choice.Begin({},{0,-1,0},{0,-.8f,0});
            CHECK(choice.selected);
            choice.Consider({side,-depth,.1f});
            CHECK(!choice.selected);
            choice.Consider({0,4,0});
            CHECK(!choice.selected);
        }
    }
    choice.Begin({},{0,-1,0},{0,-.8f,0});
    choice.Consider({0,1,0});
    choice.Consider({0,-1,2.5f});
    choice.Consider({0,-4,0});
    CHECK(choice.selected);
    choice.Begin({},{0,-1,0},{0,1,0});
    CHECK(!choice.selected);
}

TEST(Session_MarkKindsReachThePartner) {
    Duo d(48);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.host.SendMark(0x1001, { 1.f, 2.f, 3.f }, MarkKind_Danger);
    d.Step(0.3);
    d.host.SendMark(0x1001, { 1.f, 2.f, 3.f }, MarkKind_Remove);
    d.Step(0.3);

    REQUIRE(d.clientWorld.markKinds.size() == 2);
    CHECK(d.clientWorld.markKinds[0] == MarkKind_Danger && d.clientWorld.markKinds[1] == MarkKind_Remove);

    // Taking marks back is never held back as a flood.
    for (int i = 0; i < 20; ++i)
        d.host.SendMark(0x1002, { 0.f, 0.f, 0.f }, MarkKind_Remove);

    d.Step(0.5);
    CHECK(d.clientWorld.markKinds.size() == 22);
}

TEST(Session_LoadingStageReachesThePartner) {
    Duo d(49);
    d.HostLoads(c_Paris, 2);
    d.ClientLoads(c_Paris, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.client.NotifyBusy(d.t, 60, LoadStage_Preparing, c_Paris.scene);
    d.Step(0.3);
    auto s_Status = d.host.Status();
    CHECK(s_Status.peerBusy && s_Status.peerBusyStage == LoadStage_Preparing && s_Status.peerBusyScene == c_Paris.scene);

    d.client.NotifyBusy(d.t, 0);
    d.Step(0.3);
    s_Status = d.host.Status();
    CHECK(!s_Status.peerBusy && s_Status.peerBusyStage == LoadStage_None && s_Status.peerBusyScene.empty());
}

// Packet loss is measured from the partner's packets that never came.
TEST(Session_LossIsMeasured) {
    Duo d(50);
    d.HostLoads(c_Miami, 4);
    d.ClientLoads(c_Miami, 4, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(5.0);
    CHECK(d.client.Status().stats.lossPercent < 1.0);

    d.net->config.loss = 0.2;
    d.Step(15.0);
    const double s_Loss = d.client.Status().stats.lossPercent;
    CHECK(s_Loss > 12.0 && s_Loss < 28.0);
    CHECK(d.client.Status().stats.jitterMs >= 0.0);
}

// A partner whose game said it is loading is waited for, past the usual timeout.
TEST(Session_LoadingPartnerIsWaitedFor) {
    Duo d(45);
    d.HostLoads(c_Miami, 2);
    d.ClientLoads(c_Miami, 2, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.client.NotifyBusy(d.t, 60);
    d.Step(0.3);
    CHECK(d.host.Status().peerBusy);
    // The client's game stalls 20 s (no ticks at all), well past the 10 s timeout.
    for (const double s_End = d.t + 20.0; d.t < s_End;) {
        d.t += d.dt;
        d.net->SetTime(d.t);
        d.host.Tick(d.t, static_cast<float>(d.dt));
    }

    CHECK(d.host.Status().state == SessionState::Connected);
    d.client.OnLocalSceneLoaded(); // done: busy no more
    d.Step(2.0);
    CHECK(d.host.Status().state == SessionState::Connected && !d.host.Status().peerBusy);

    // Without a word, the same silence is a timeout.
    d.net->config.cut = true;
    d.Step(12.0);
    CHECK(d.host.Status().state == SessionState::Listening);
    CHECK(d.client.Status().lostConnection);
}

// The client's connection drops and it joins again from a new address: the host takes it back
// without waiting out the old one's timeout.
TEST(Session_ReconnectTakesTheOldPlace) {
    Duo d(46);
    d.HostLoads(c_Miami, 2);
    d.Start();
    d.Step(1.0);
    REQUIRE(d.host.Status().state == SessionState::Connected);

    d.net->config.cut = true;
    d.Step(4.0);
    d.net->config.cut = false;
    REQUIRE(d.host.Status().state == SessionState::Connected); // still holding the old address

    FakeWorld s_World("again");
    Session s_Again(s_World, Duo::WithName({}, "Client"));
    s_Again.Join(d.net->Open({ 0x0A000002, 50001 }), c_HostEp, d.t);

    for (int i = 0; i < 120; ++i) {
        d.Step(d.dt);
        s_Again.Tick(d.t, static_cast<float>(d.dt));
    }

    CHECK(s_Again.Status().state == SessionState::Connected);
    CHECK(d.host.Status().state == SessionState::Connected);
    CHECK(HasNote(d.hostWorld, "lost connection"));
}

// Playback lag follows the link: small on a steady one, larger when packets come unevenly.
TEST(Session_PlaybackDelayFollowsTheLink) {
    const auto s_Delay = [](double p_Min, double p_Max) -> double {
        Duo d(47);
        d.net->config = { p_Min, p_Max, 0.0, 0.0, false };
        d.HostLoads(c_Miami, 1);
        d.ClientLoads(c_Miami, 1, 0.f);
        d.Start();

        if (!d.StepUntilSynced(3.0))
            return -1.0;

        for (int i = 0; i < 600; ++i) {
            d.hostWorld.player.pos.x += 0.05f;
            d.Step(d.dt);
        }

        return d.client.Status().playbackDelayMs;
    };

    const double s_Steady = s_Delay(0.02, 0.025);
    const double s_Jittery = s_Delay(0.03, 0.2);
    CHECK_MSG(s_Steady < 100.0, "steady link: %.0f ms", s_Steady);
    CHECK_MSG(s_Jittery > 150.0, "jittery link: %.0f ms", s_Jittery);
}

TEST(Session_SlowLinkSendsLessNpcDetail) {
    Duo d(48);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);
    CHECK(!d.host.Status().congested);

    d.net->config.minLatency = d.net->config.maxLatency = 0.4; // the round trip jumps from ~80 to 800 ms
    d.Step(4.0);
    CHECK(d.host.Status().congested);
    CHECK(HasNote(d.hostWorld, "Unstable connection"));

    d.net->config.minLatency = 0.02;
    d.net->config.maxLatency = 0.06;
    d.Step(12.0);
    CHECK(!d.host.Status().congested);
}

// A burst (a mission's first moments send many reliable messages at once) isn't a struggling link.
TEST(Session_BurstIsNotCongestion) {
    Duo d(50);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(2.0);

    // (Taken-back marks: reliable, and never held back as a flood, unlike chat.)
    for (int i = 0; i < 150; ++i)
        d.host.SendMark(0x1000 + i, { 0.f, 0.f, 0.f }, MarkKind_Remove);

    // And the partner's game hitches for 0.6 s (spawning, streaming in textures): one late ack.
    for (const double s_End = d.t + 0.6; d.t < s_End;) {
        d.t += d.dt;
        d.net->SetTime(d.t);
        d.host.Tick(d.t, static_cast<float>(d.dt));
        CHECK(!d.host.Status().congested);
    }

    for (int i = 0; i < 240; ++i) {
        d.Step(d.dt);
        CHECK(!d.host.Status().congested);
    }

    CHECK(!HasNote(d.hostWorld, "Unstable connection"));
    CHECK(d.clientWorld.markKinds.size() == 150);
}


// Every NPC near the partner animates there (not only the nearest few), each from the bones that
// changed, laid over its last whole pose.
TEST(Session_EveryNpcNearThePartnerIsPosed) {
    // (The fake world's NPCs stand 40 m apart: the ranges scaled to have many in them.)
    SessionConfig s_Cfg;
    s_Cfg.npcPoseRange = 130.f;
    s_Cfg.npcPoseNear = 45.f;
    s_Cfg.npcPoseMid = 90.f;
    Duo d(61, s_Cfg);
    d.HostLoads(c_Miami, 30);
    d.ClientLoads(c_Miami, 30, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x100C); // the middle of the crowd
    d.clientWorld.player.pos = FakeWorld::Center(0x100C) + Vec3 { 1.f, 0.f, 0.f }; // together: the host runs them all
    Pose s_Pose;
    s_Pose.rotations.assign(231, Quat {});

    for (uint64_t s_Id = 0x1000; s_Id < 0x1000 + 30; ++s_Id)
        if (Distance(FakeWorld::Center(s_Id), d.clientWorld.player.pos) < 115.f)
            d.hostWorld.npcPoses[s_Id] = s_Pose;

    REQUIRE(d.hostWorld.npcPoses.size() >= 12);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);

    for (const auto& [s_Id, s_Unused] : d.hostWorld.npcPoses)
        CHECK_MSG(d.clientWorld.shownNpcPoses.count(s_Id), "npc %llx not posed (puppet %d, %.0f m)", static_cast<unsigned long long>(s_Id),
            int(d.clientWorld.puppets.count(s_Id)), Distance(FakeWorld::Center(s_Id), d.clientWorld.player.pos));

    // One bone of each turns: only that goes, and it shows.
    const Quat s_Turned = Normalize(Quat { 0.3f, 0.f, 0.f, 0.95f });
    const auto s_Before = d.host.Status().stats.bytesSent;

    for (auto& [s_Id, s_P] : d.hostWorld.npcPoses)
        s_P.rotations[42] = s_Turned;

    d.Step(1.0);
    const double s_Sent = static_cast<double>(d.host.Status().stats.bytesSent - s_Before);

    for (const auto& [s_Id, s_Unused] : d.hostWorld.npcPoses) {
        REQUIRE(d.clientWorld.shownNpcPoses.count(s_Id));
        CHECK(std::fabs(Dot(d.clientWorld.shownNpcPoses[s_Id].rotations[42], s_Turned)) > 0.999f);
        CHECK(d.clientWorld.shownNpcPoses[s_Id].rotations.size() == 231);
    }

    // Whole poses each time would be ~1 KB each, several a second for each NPC.
    CHECK_MSG(s_Sent < 60000.0, "%.0f bytes in a second for %zu npcs", s_Sent, d.hostWorld.npcPoses.size());
}

// The changes of a lost whole pose aren't laid over nothing: the puppet waits for the next whole
// one, and is posed right from then on, even over a lossy link.
TEST(Session_NpcPosesSurviveLoss) {
    Duo d(62);
    d.net->config = { 0.02, 0.06, 0.15, 0.0, false };
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1000) + Vec3 { 1.f, 0.f, 0.f };
    Pose s_Pose;
    s_Pose.rotations.assign(231, Quat {});
    d.hostWorld.npcPoses[0x1000] = s_Pose;
    d.Start();
    REQUIRE(d.StepUntilSynced(4.0));

    for (int i = 0; i < 40; ++i) {
        const float a = 0.05f * static_cast<float>(i);
        d.hostWorld.npcPoses[0x1000].rotations[i % 231] = Normalize(Quat { std::sin(a), 0.f, 0.f, std::cos(a) });
        d.hostWorld.npcPoses[0x1000].rotations[200] = Normalize(Quat { 0.f, std::sin(a), 0.f, std::cos(a) });
        d.Step(0.25);
    }

    d.Step(3.0);
    REQUIRE(d.clientWorld.shownNpcPoses.count(0x1000));
    const auto& s_Shown = d.clientWorld.shownNpcPoses[0x1000];
    REQUIRE(s_Shown.rotations.size() == 231);

    for (size_t b = 0; b < 231; ++b)
        CHECK_MSG(std::fabs(Dot(s_Shown.rotations[b], d.hostWorld.npcPoses[0x1000].rotations[b])) > 0.9995f, "bone %zu", b);
}

// An NPC standing still isn't streamed over and over, and still keeps its pose there.
TEST(Session_StillNpcPosesAreNotResent) {
    Duo d(49);
    d.HostLoads(c_Miami, 1);
    d.ClientLoads(c_Miami, 1, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = FakeWorld::Center(0x1000) + Vec3 { 1.f, 0.f, 0.f };
    Pose s_Pose;
    s_Pose.rotations.assign(200, Quat {});
    d.hostWorld.npcPoses[0x1000] = s_Pose;
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(2.0, false);
    const auto s_Before = d.host.Status().stats.bytesSent;
    d.Step(6.0, false);
    const double s_Rate = (d.host.Status().stats.bytesSent - s_Before) / 6.0;

    // 12 a second would be ~10 KB/s; one every ~0.45 s is about 2 KB/s.
    CHECK_MSG(s_Rate < 4000.0, "host upload %.0f B/s", s_Rate);
    CHECK(d.clientWorld.shownNpcPoses.count(0x1000));
}

TEST(Session_IdleNpcsCostLittleBandwidth) {
    Duo d(17);
    d.HostLoads(c_Miami, 200);
    d.ClientLoads(c_Miami, 200, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.Step(3.0, false); // nobody moves
    const auto s_Before = d.host.Status().stats.bytesSent;
    d.Step(10.0, false);
    const double s_Rate = (d.host.Status().stats.bytesSent - s_Before) / 10.0;

    // Only the 2-second refresh: ~200 * 29 B / 2 s + overhead.
    CHECK_MSG(s_Rate < 6000.0, "idle host upload %.0f B/s", s_Rate);
}

TEST(Session_NewMissionStartsNewEpoch) {
    Duo d(18);
    d.HostLoads(c_Miami, 5);
    d.ClientLoads(c_Miami, 5, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    const uint32_t s_FirstEpoch = d.host.Status().epoch;

    d.hostWorld.UnloadScene();
    d.host.OnLocalSceneUnloaded();
    d.Step(0.5);
    CHECK(!d.client.Synced());
    CHECK(!d.clientWorld.remoteShown);

    d.HostLoads(c_Paris, 5);
    d.Step(0.5);
    SceneDesc s_HostScene;
    CHECK(d.client.GetHostScene(s_HostScene) && s_HostScene.SameAs(c_Paris));
    CHECK(!d.client.Synced()); // client is still in Miami

    d.clientWorld.UnloadScene();
    d.client.OnLocalSceneUnloaded();
    d.ClientLoads(c_Paris, 5, 0.f);
    CHECK(d.StepUntilSynced(2.0));
    CHECK(d.host.Status().epoch == s_FirstEpoch + 1);
    CHECK(d.client.Status().epoch == s_FirstEpoch + 1);

    d.Step(0.5);
    CHECK(d.clientWorld.remoteShown && d.hostWorld.remoteShown);
}

TEST(Session_RapidReentryIgnoresEarlierLoadReply) {
    Duo d(603);
    d.Start();
    d.HostLoads(c_Miami,2);
    d.ClientLoads(c_Miami,2,0);
    d.Step(2,false);
    REQUIRE(d.host.Synced() && d.client.Synced());
    d.net->config={.1,.1,0,0,false};
    d.ClientLoads(c_Miami,2,0);
    d.Step(.05,false);
    CHECK(!d.client.Synced());
    d.ClientLoads(c_Miami,2,0);
    // Only the first round trip can have completed.
    d.Step(.18,false);
    CHECK(!d.client.Synced());
    d.Step(1.,false);
    CHECK(d.host.Synced() && d.client.Synced());
}

TEST(Session_ReentryDuringSaveSelectionWaitsForFinalScene) {
    Duo d(604);
    d.Start();
    d.HostLoads(c_Miami,2);
    d.ClientLoads(c_Miami,2,0);
    d.Step(2,false);
    REQUIRE(d.host.Synced() && d.client.Synced());
    d.hostWorld.LoadScene(c_Miami,2,0.f);
    d.host.OnLocalSceneLoaded(true);
    d.ClientLoads(c_Miami,2,0);
    d.Step(.6,false);
    CHECK(!d.client.Synced() && !d.host.Synced());
    d.host.FinishSaveLookup();
    d.Step(2,false);
    CHECK(d.host.Synced() && d.client.Synced());
}

TEST(Session_RestartSameMissionResyncs) {
    Duo d(19);
    d.HostLoads(c_Miami, 5);
    d.ClientLoads(c_Miami, 5, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.hostWorld.KillNpc(0x1001);
    d.Step(1.0);
    CHECK(!d.clientWorld.npcs[0x1001].Alive());

    // Both restart the mission; deaths from the old run must not leak into the new one.
    d.HostLoads(c_Miami, 5);
    d.ClientLoads(c_Miami, 5, 0.f);
    CHECK(d.StepUntilSynced(3.0));
    d.Step(1.0);
    CHECK(d.clientWorld.npcs[0x1001].Alive());
    CHECK(d.hostWorld.npcs[0x1001].Alive());
}

TEST(Session_LeaveIsSeenByHost) {
    Duo d(20);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(0.5);
    CHECK(d.hostWorld.remoteShown);

    d.client.Leave("Quit to menu", d.t);
    d.Step(1.0);

    CHECK(d.host.Status().state == SessionState::Listening);
    CHECK(!d.hostWorld.remoteShown);
    CHECK(HasNote(d.hostWorld, " left ("));

    // A friend can join again afterwards.
    d.client.Join(d.net->Open({ 0x0A000002, 50001 }), c_HostEp, d.t);
    CHECK(d.StepUntilSynced(3.0));
}

TEST(Session_HostQuitEndsClientSession) {
    Duo d(21);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.host.Leave("Host quit", d.t);
    d.Step(1.0);
    CHECK(d.client.Status().state == SessionState::Failed);
    CHECK(!d.clientWorld.remoteShown);
    CHECK(HasNote(d.clientWorld, "ended the session"));
}

TEST(Session_TimeoutWhenLinkDies) {
    Duo d(22);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));

    d.net->config.cut = true;
    d.Step(d.host.Config().timeout + 1.0);

    CHECK(d.host.Status().state == SessionState::Listening);
    CHECK(d.client.Status().state == SessionState::Failed);
    CHECK(!d.hostWorld.remoteShown && !d.clientWorld.remoteShown);
}

TEST(Session_ConnectTimeoutHasHelpfulMessage) {
    Duo d(23);
    d.client.Join(d.net->Open(c_ClientEp), c_HostEp, d.t); // nobody hosting
    d.Step(d.client.Config().connectTimeout + 1.0);
    CHECK(d.client.Status().state == SessionState::Failed);
    CHECK(d.client.Status().message.find("forwarded UDP port") != std::string::npos);
}

TEST(Session_ThirdPlayerIsTurnedAway) {
    Duo d(24);
    d.HostLoads(c_Miami, 0);
    d.Start();
    d.Step(1.0);

    FakeWorld s_ThirdWorld("third");
    Session s_Third(s_ThirdWorld, SessionConfig {});
    s_Third.Join(d.net->Open({ 0x0A000003, 50000 }), c_HostEp, d.t);

    for (int i = 0; i < 120; ++i) {
        d.Step(1.0 / 60.0);
        s_Third.Tick(d.t, 1.f / 60.f);
    }

    CHECK(s_Third.Status().state == SessionState::Failed);
    CHECK(s_Third.Status().message.find("two players") != std::string::npos);
    CHECK(d.host.Status().peerName == "Client");
}

// The host listens on IP and the relay at once; a friend through the relay plays exactly like one over IP.
TEST(Session_HostOverIpAndRelayAtOnce) {
    auto s_Net = SimNetwork::Create(28);
    const Endpoint s_HostRelay = Endpoint::Relay(1);
    const Endpoint s_FriendRelay = Endpoint::Relay(2);

    FakeWorld s_HostWorld("host"), s_FriendWorld("friend"), s_ThirdWorld("third");
    Session s_Host(s_HostWorld, SessionConfig {}), s_Friend(s_FriendWorld, SessionConfig {}), s_Third(s_ThirdWorld, SessionConfig {});

    s_HostWorld.LoadScene(c_Paris, 3, 0.f);
    s_Host.Host(std::make_unique<MultiSocket>(s_Net->Open(c_HostEp), s_Net->Open(s_HostRelay)));
    s_Friend.Join(s_Net->Open(s_FriendRelay), s_HostRelay, 0.0);

    double t = 0.0;
    auto Step = [&](double p_Seconds) {
        for (const double s_End = t + p_Seconds; t < s_End;) {
            t += 1.0 / 60.0;
            s_Net->SetTime(t);
            s_Host.Tick(t, 1.f / 60.f);
            s_Friend.Tick(t, 1.f / 60.f);
            s_Third.Tick(t, 1.f / 60.f);
        }
    };

    Step(1.0);
    SceneDesc s_Scene;
    REQUIRE(s_Friend.GetHostScene(s_Scene));
    s_FriendWorld.LoadScene(s_Scene, 3, 0.f);
    s_Friend.OnLocalSceneLoaded();
    Step(1.0);

    CHECK(s_Host.Synced() && s_Friend.Synced());
    CHECK(s_Host.Status().peerAddress == s_FriendRelay.ToString());
    CHECK(s_HostWorld.remoteShown && s_FriendWorld.remoteShown);

    // Someone joining by IP while the relayed friend is in is turned away.
    s_Third.Join(s_Net->Open(c_ClientEp), c_HostEp, t);
    Step(2.0);
    CHECK(s_Third.Status().message.find("two players") != std::string::npos);
    CHECK(s_Host.Synced());
}

static void CheckProtocolMismatch(uint32_t version,uint64_t association) {
    auto s_Net = SimNetwork::Create(25);
    FakeWorld s_HostWorld("host");
    Session s_Host(s_HostWorld, SessionConfig {});
    s_Host.Host(s_Net->Open(c_HostEp));

    auto s_Sock = s_Net->Open(c_ClientEp);
    Connection s_Conn(c_HostEp,0,0,association);
    MsgHello s_Hello;
    s_Hello.protocol = version;
    s_Hello.playerName = "Other";
    s_Conn.SendReliable(MsgType::Hello, Encode(s_Hello));

    bool s_GotReject = false;

    for (double t = 0; t < 2.0 && !s_GotReject; t += 1.0 / 60.0) {
        s_Net->SetTime(t);
        std::vector<std::vector<uint8_t>> s_Out;
        s_Conn.Flush(t, s_Out);
        for (auto& p : s_Out) s_Sock->SendTo(c_HostEp, p.data(), p.size());

        s_Host.Tick(t, 1.f / 60.f);

        uint8_t s_Buf[2048];
        Endpoint s_From;
        int n;
        while ((n = s_Sock->RecvFrom(s_From, s_Buf, sizeof(s_Buf))) >= 0) {
            s_Conn.Receive(s_Buf, static_cast<size_t>(n), t);
            Message m;
            while (s_Conn.PopMessage(m)) {
                MsgReject r;
                if (m.type == MsgType::Reject && Decode(m.payload, r) && r.reason.find("protocol") != std::string::npos)
                    s_GotReject = true;
            }
        }
    }

    CHECK(s_GotReject);
    CHECK(s_Host.Status().state == SessionState::Listening);
}

TEST(Session_ProtocolMismatchIsRejected) {
    CheckProtocolMismatch(999,0);
}

TEST(Session_PreviousUnpackedProtocolIsRejectedBeforePlay) {
    CheckProtocolMismatch(51,4141);
}

TEST(Session_GameVersionPolicy) {
    {
        SessionConfig h, c;
        h.gameVersion = "3.240.1";
        c.gameVersion = "3.230.0";
        Duo d(26, h, c);
        d.HostLoads(c_Miami, 0);
        d.Start();
        d.Step(1.0);
        CHECK(d.client.Status().state == SessionState::Connected); // allowed by default, with a warning
        CHECK(HasNote(d.clientWorld, "Game versions differ"));
    }
    {
        SessionConfig h, c;
        h.gameVersion = "3.240.1";
        h.allowGameVersionMismatch = false;
        c.gameVersion = "3.230.0";
        Duo d(27, h, c);
        d.Start();
        d.Step(1.0);
        CHECK(d.client.Status().state == SessionState::Failed);
        CHECK(d.client.Status().message.find("Game version mismatch") != std::string::npos);
    }
}

TEST(Session_WorldDelayLossAndTargetSwitch) {
    for (const int ms : { 50, 100, 150, 250 }) {
        Duo d(200 + ms);
        d.net->config = { ms / 1000., ms / 1000. + 0.01, 0.07, 0.12, false };
        d.HostLoads(c_Miami, 8);
        d.ClientLoads(c_Miami, 8, 0.f);
        d.hostWorld.player.pos = { 1, 2, 3 };
        d.clientWorld.player.pos = { 10, 11, 12 };
        d.Start();
        REQUIRE(d.StepUntilSynced(10));
        d.Step(1.5);
        d.host.ReportSighting(0x1001, d.t);
        d.client.ReportSighting(0x1002, d.t);
        d.clientWorld.alerts = { {0x1002, 7} };
        d.hostWorld.alerts = { {0x1001, 6} };
        const auto last = d.clientWorld.player.pos;
        d.clientWorld.player.pos = { 50, 60, 0 };
        d.hostWorld.itemChanges.push_back({ 0x42, ItemFlag_Taken, {} });
        d.clientWorld.itemChanges.push_back({ 0x42, ItemFlag_Taken, {} });
        d.clientWorld.itemChanges.push_back({ 0x1004, ItemFlag_Body | ItemFlag_BodyHidden, {} });
        d.hostWorld.itemChanges.push_back({ 0x42, ItemFlag_Door | ItemFlag_DoorOpen, {} });
        d.client.SendMissionEvent("Coop_Pin", "1234 4321 2 1");
        d.Step(5);
        for (auto* w : { &d.hostWorld, &d.clientWorld }) {
            REQUIRE(w->focus.contains(0x1001) && w->focus.contains(0x1002));
            CHECK(w->focus.at(0x1001).target == NpcOwner_Host);
            CHECK(w->focus.at(0x1002).target == NpcOwner_Client);
            CHECK(w->focus.at(0x1002).seen && Distance(w->focus.at(0x1002).lastSeen, last) < 0.001f);
        }
        CHECK(d.hostWorld.remoteFocus.contains(0x1002) && !d.hostWorld.remoteFocus.contains(0x1001));
        CHECK(d.clientWorld.remoteFocus.contains(0x1001) && !d.clientWorld.remoteFocus.contains(0x1002));
        CHECK(d.hostWorld.peerItems.size() == 1 && (d.hostWorld.peerItems[0].flags & ItemFlag_BodyHidden));
        CHECK(d.clientWorld.peerItems.size() == 2 && d.clientWorld.peerItems[0].Taken());
        CHECK(d.hostWorld.peerEvents.size() == 1);
        d.hostWorld.alerts = { {0x1002, 8} };
        d.clientWorld.alerts.clear();
        d.Step(4);
        REQUIRE(d.clientWorld.focus.contains(0x1002));
        CHECK(d.clientWorld.focus.at(0x1002).target == NpcOwner_Host);
        CHECK(!d.clientWorld.focus.at(0x1002).seen);
        CHECK(!d.hostWorld.focus.contains(0x1001));
        d.hostWorld.alerts.clear();
        d.Step(4);
        CHECK(d.hostWorld.focus.empty() && d.clientWorld.focus.empty());
        CHECK(d.net->dropped > 0);
    }
}

TEST(Session_MassAlertsAndIndividualHealth) {
    Duo d(304);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.net->config = { 0.01, 0.11, 0.04, 0.05, false };
    for (uint64_t i = 1; i <= kMaxAlerts; ++i)
        d.hostWorld.alerts.push_back({ i, 4 });
    MsgPlayerState a, b;
    a.health = 37; b.health = 0;
    d.host.SetLocalPlayerState(a);
    d.client.SetLocalPlayerState(b);
    d.Step(5);
    REQUIRE(d.clientWorld.peerAlerts.size() == kMaxAlerts);
    CHECK(d.clientWorld.peerAlerts.back().id == kMaxAlerts);
    CHECK(d.client.Status().peerState.health == 37 && d.host.Status().peerState.health == 0);
    d.hostWorld.alerts.clear();
    d.Step(2);
    CHECK(d.clientWorld.peerAlerts.empty());
}

TEST(Session_WorldRejoinAndSceneIsolation) {
    Duo d(302);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.itemChanges = { { 45, ItemFlag_Door | ItemFlag_DoorOpen, {} }, { 45, ItemFlag_Taken, {} } };
    d.clientWorld.itemChanges = { { 123, ItemFlag_Body | ItemFlag_BodyHidden, {} } };
    d.Step(0.6);
    d.hostWorld.itemChanges = { { 45, ItemFlag_Door, {} }, {123, ItemFlag_Body, {}} };
    d.Step(0.6);
    d.client.Leave("reconnect", d.t);
    d.Step(0.8);
    d.clientWorld.peerItems.clear();
    d.client.Join(d.net->Open({ 0x0A000002, 50003 }), c_HostEp, d.t);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    REQUIRE(d.clientWorld.peerItems.size() == 3);
    CHECK(std::count_if(d.clientWorld.peerItems.begin(), d.clientWorld.peerItems.end(), [](auto& c) {
        return c.flags == ItemFlag_Door || c.flags == ItemFlag_Taken || c.flags == (ItemFlag_Body | ItemFlag_BodyHidden);
    }) == 3);
    d.clientWorld.peerItems.clear();
    d.host.OnLocalSceneUnloaded();
    d.client.OnLocalSceneUnloaded();
    d.Step(0.5);
    d.HostLoads(c_Paris, 3);
    d.ClientLoads(c_Paris, 3, 0.f);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    CHECK(d.clientWorld.peerItems.empty());
}

TEST(Session_DragReleaseAndHiddenAreFinal) {
    Duo d(303);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    for (auto* world : { &d.hostWorld, &d.clientWorld }) {
        world->victim.id = 42;
        world->victim.flags = MsgVictimPose::Dragging;
        world->victim.pose.rotations.assign(16, Quat {});
    }
    d.Step(1);
    CHECK(d.hostWorld.remoteVictim.id == 0 && d.clientWorld.remoteVictim.id == 42);
    d.hostWorld.victim.id = 0;
    d.Step(0.25);
    CHECK(d.clientWorld.remoteVictim.id == 0);
    CHECK(d.hostWorld.remoteVictim.id == 42);
    d.clientWorld.itemChanges = { {42, ItemFlag_Body | ItemFlag_BodyHidden, {}} };
    d.Step(1);
    CHECK(d.hostWorld.remoteVictim.id == 0);
    CHECK(d.hostWorld.peerItems.size() == 1);
}

TEST(World_TimedStartAndConsumptionSurviveRebindAndSave) {
    for (bool guest:{true,false}) {
        Duo d(9053+guest);
        d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        from.deviceView=to.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice start{0,0,500,DeviceKind::TimedAction,true,0,1};
        MsgSceneDevice use{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
        MsgSceneDevice reset{0,0,600,DeviceKind::AppliedItem,false};
        to.missingDevices.insert(600);
        from.deviceChanges={start,use,start,use};
        d.Step(.8,false);
        REQUIRE(to.devices.contains(500)); CHECK(to.devices.at(500).first==1);
        CHECK(!to.devices.contains(600));
        to.missingDevices.clear();to.deviceView=2;d.Step(.8,false);
        REQUIRE(to.devices.contains(600));CHECK(to.devices.at(600).first==800);
        const auto rev=to.devices.at(600).revision;
        auto other=use;other.first=801;
        auto done=start;done.first=3;
        from.deviceChanges={done,other};d.Step(.8,false);
        CHECK(to.devices.at(600).revision==rev);
        CHECK(to.devices.at(500).first==3);
        const auto save=d.host.CaptureSave(); REQUIRE(!save.empty());
        auto otherEnd=start;otherEnd.first=2;
        from.deviceChanges={reset,start,otherEnd};d.Step(.8,false);
        CHECK(to.devices.at(500).first==3);
        CHECK(!to.devices.at(600).active);
        from.deviceChanges={other};d.Step(.8,false);
        CHECK(to.devices.at(600).first==801);
        REQUIRE(d.host.LoadSave(save,true,true));d.Step(2,false);
        REQUIRE(to.devices.contains(600) && from.devices.contains(600));
        CHECK(to.devices.at(600).first==800 && from.devices.at(600).first==800);
    }
}
TEST(World_LateModelAndTimerFeedbackResumeIndependentlyBeforeTheSlowSweep) {
    for (bool guest:{true,false}) {
        Duo d(5660);
        d.net->config={.001,.001,0.,0.,false};
        d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        from.deviceView=to.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice start{0,0,500,DeviceKind::TimedAction,true,0,1};
        MsgSceneDevice use{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
        to.pendingFeedback.insert(500);
        to.missingUseModel.insert(600);
        from.deviceChanges={start,use};
        d.Step(.18,false);
        CHECK(!to.devices.contains(500) && !to.devices.contains(600));
        to.missingUseModel.erase(600);
        d.Step(.32,false);
        REQUIRE(to.devices.contains(600));
        CHECK(to.devices.at(600).first==800 && !to.devices.contains(500));
        to.pendingFeedback.erase(500);
        d.Step(.45,false);
        REQUIRE(to.devices.contains(500));
        CHECK(to.devices.at(500).first==1);
        CHECK(to.projectionAttempts.at(500)<=5 && to.projectionAttempts.at(600)<=4);
        const auto checks=to.projectionAttempts;
        d.Step(2.2,false);
        CHECK(to.projectionAttempts.at(500)==checks.at(500) && to.projectionAttempts.at(600)==checks.at(600));
    }
}

TEST(World_ReplacementAndExitRetireLateActionFeedback) {
    Duo d(5661);
    d.net->config={.001,.001,0.,0.,false};
    d.HostLoads(c_Paris,2);d.ClientLoads(c_Paris,2,0);
    auto& to=d.clientWorld;
    d.hostWorld.deviceView=to.deviceView=1;
    d.Start();REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice use{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
    MsgSceneDevice reset{0,0,600,DeviceKind::AppliedItem,false};
    to.pendingFeedback.insert(600);
    d.hostWorld.deviceChanges={use};
    d.Step(.18,false);
    d.hostWorld.deviceChanges={reset};
    d.Step(.07,false);
    to.pendingFeedback.clear();
    d.Step(.24,false);
    REQUIRE(to.devices.contains(600));
    CHECK(!to.devices.at(600).active);
    const auto attempts=to.projectionAttempts.at(600);
    d.Step(2.3,false);
    CHECK(to.projectionAttempts.at(600)==attempts);
    to.pendingFeedback.insert(600);
    d.hostWorld.deviceChanges={use};
    d.Step(.3,false);
    const auto before=to.projectionAttempts.at(600);
    to.inScene=false; d.client.OnLocalSceneUnloaded();
    d.Step(2.4,false);
    CHECK(to.projectionAttempts.at(600)==before);
}

TEST(World_RetainedItemDoesNotReleaseAnotherDeviceOrAttempt) {
    ItemUseClaims holds;
    using R=ItemUseClaims::Recovery;
    holds.Reserve(10,1,1,8100);
    holds.Reserve(10,2,2,8200);
    holds.Publish(10,1,1,true,200);
    CHECK(holds.Keep(10,1,1,210)==R::RestoreTracking);
    CHECK(holds.Keep(10,1,1,211)==R::None);
    holds.ObserveOwned(10);
    CHECK(holds.Contains(10));
    holds.Reserve(10,2,3,8300);
    CHECK(holds.Keep(10,2,2,310)==R::None);
    holds.Release(10,2,2);
    CHECK(holds.Contains(10));
    CHECK(holds.Keep(10,2,3,311)==R::Kept);
    holds.ObserveOwned(10);
    CHECK(!holds.Contains(10));
}

TEST(World_RetainedItemDoesNotRequireAnotherOwnerSample) {
    ItemUseClaims holds;
    using R=ItemUseClaims::Recovery;
    holds.Reserve(1,2,3,8000);
    holds.Reserve(2,2,4,8000);
    holds.Publish(1,2,3,false,40);
    CHECK(holds.Keep(1,2,3,70)==R::Kept);
    holds.Reserve(1,2,3,9000); // a late forwarding signal cannot extend it
    holds.Expire(319);
    CHECK(holds.Contains(1));
    holds.Expire(320);
    CHECK(!holds.Contains(1) && holds.Contains(2));
    CHECK(holds.Keep(2,2,4,8001)==R::None);
    holds.Clear();
    CHECK(!holds.Contains(2));
}

TEST(World_ActionReceiptSurvivesOnlyItsOwnSelection) {
    ActionConflicts index;
    int a{},b{},c{};
    index.Bind(12,&a,&b,nullptr);
    auto* use=index.Find(12);
    REQUIRE(use);
    auto first=index.Observe(12,&a,77,1);
    use->Start(2);
    CHECK(first && index.Observe(12,&c,77,3)==first);
    use->Accept(88,5,4);
    use->Complete(3,5);
    CHECK(index.Skip(&b,3,5));
    use->Start(5);
    auto second=index.Observe(12,&a,77,5);
    CHECK(second!=first);
    int seen=0;
    const auto collect=[&](uint64_t device,uint64_t item,uint64_t ticket,uint64_t at) {
        ++seen;
        CHECK(device==12 && item==77 && ticket==first && at==5);
    };
    index.DrainRetained(collect);
    index.DrainRetained(collect);
    CHECK(seen==1);
    use->Accept(88,6,6);
    use->Complete(3,7);
    CHECK(index.Skip(&b,3,7));
    index.Release();
    index.DrainRetained(collect);
    CHECK(seen==1);
    index.Clear();
    index.Bind(12,&a,&b,nullptr);
    CHECK(index.Observe(12,&a,77,7)!=first);
}

TEST(World_InterruptedSelectionReleasesOnlyTheMatchingLiveAction) {
    ActionConflicts index;
    int a{},b{};
    index.Bind(12,&a,&b,nullptr);
    auto* use=index.Find(12);
    REQUIRE(use);
    use->Start(1);
    auto first=index.Observe(12,&a,77,1);
    index.Interrupt(12,&b,2);
    CHECK(use->Live(2));
    index.Interrupt(12,&a,3);
    CHECK(!use->Live(3));
    use->Start(4);
    index.Observe(12,&a,77,4);
    use->Complete(1,5);
    index.Interrupt(12,&a,6);
    int seen=0;
    index.DrainRetained([&](auto,auto item,auto ticket,auto at){
        ++seen;
        CHECK(ticket==first && at==3 && item==77);
    });
    CHECK(seen==1);
}

TEST(World_ActionRecoveryQueueSaturationDoesNotSuppressTheNextDebit) {
    ActionConflicts index;
    int a{},b{};
    index.Bind(12,&a,&b,nullptr);
    auto* use=index.Find(12);
    REQUIRE(use);
    for (unsigned i=1;i<=33;++i) {
        use->Start(i);
        index.Observe(12,&a,77,i);
        use->Accept(88,i,i);
        use->Complete(3,i);
        CHECK(index.Skip(&b,3,i)==(i<=32));
    }
    unsigned seen=0;
    index.DrainRetained([&](auto,auto,auto,auto){++seen;});
    CHECK(seen==32);
    index.Clear();
    CHECK(!index.Skip(&b,3,34));
}

TEST(World_DebitGuardRequiresATimelyAuthoritativeResultAndLocalSelection) {
    ActionConflict action;
    action.Start(100);action.Select(301,104);
    CHECK(!action.Lost(301,112));
    action.Accept(301,2,113);
    CHECK(!action.Lost(301,120));
    action.Accept(302,1,122);
    CHECK(!action.Lost(301,123));
    action.Accept(302,3,125);
    CHECK(action.Lost(301,127) && action.Defer(3,302,127));
    CHECK(!action.Lost(302,128) && !action.Defer(3,301,128) && !action.SkipDebit(4,128));
    action.Complete(4,130);
    CHECK(!action.SkipDebit(7,130));
    CHECK(action.SkipDebit(4,131) && !action.SkipDebit(4,131));
    action.Start(140);
    CHECK(!action.Lost(301,141));
    action.Select(301,142);action.Complete(4,150);
    CHECK(action.Accept(303,5,151)==ActionConflict::Receipt::Late);
    CHECK(!action.SkipDebit(4,152));
    action.Reset();
    action.Select(301,170);action.Start(180);action.Accept(303,5,190);
    CHECK(action.Lost(301,190));
    action.Accept(0,6,191);action.Complete(4,200);
    CHECK(!action.SkipDebit(4,200));
    action.Start(205);action.Select(301,210);action.Accept(303,7,212);
    action.Complete(4,230);
    CHECK(!action.SkipDebit(4,281));
    action.Start(285);action.Select(301,287);action.Accept(303,8,289);
    action.Complete(4,290);action.Accept(0,9,291);
    CHECK(!action.SkipDebit(4,292));
    action.Start(300);action.Select(301,310);action.Accept(303,8,312);
    action.Start(7000);
    CHECK(!action.Lost(301,8300));
}

TEST(World_DebitGuardRejectsSharedHelpersAndRecycledBindings) {
    int a{},b{},helper{},childA{},childB{};
    ActionConflicts index;
    index.Bind(1,&a,&helper,&childA);index.Bind(2,&b,&helper,&childB);
    auto* one=index.Find(1,&a);
    REQUIRE(one && !index.Find(1,&b));
    one->Start(1);one->Select(300,2);one->Accept(311,3,3);one->Complete(4,4);
    CHECK(!index.Skip(&helper,4,4));
    CHECK(!index.Skip(&childB,4,4));
    CHECK(index.Skip(&childA,4,4));
    one->Start(5);one->Select(300,6);one->Accept(311,4,7);
    index.Release();one->Complete(4,8);
    CHECK(!index.Skip(&childA,4,8));
    index.Clear();
    index.Bind(1,&b,&childA,nullptr);
    CHECK(!index.Find(1,&a) && !index.Skip(&childA,4,9));
}

TEST(World_SimultaneousUsesHaveOneReceiptPerDeviceOnBothPeers) {
    for (const bool guestFirst:{false,true}) {
        Duo d(5710);
        d.net->config={.01,.04,.05,.15,false};
        d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
        auto& host=d.hostWorld;auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice a{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
        auto b=a;b.first=809;b.second=0x5462;
        auto parallel=a;parallel.key=601;parallel.first=812;
        if (guestFirst) {
            guest.deviceChanges={b};
            d.Step(.5,false);
            host.deviceChanges={a,parallel};
        } else {
            host.deviceChanges={a,parallel};
            guest.deviceChanges={b};
        }
        d.Step(2.,false);
        for (auto* side:{&host,&guest}) {
            REQUIRE(side->useReceipts.size()==2);
            REQUIRE(side->devices.contains(600) && side->devices.contains(601));
            CHECK(side->devices.at(600).first==(guestFirst?809u:800u));
            CHECK(side->devices.at(601).first==812);
            CHECK(std::count_if(side->useReceipts.begin(),side->useReceipts.end(),
                [](const auto& msg) { return msg.key==600 && msg.revision!=0; })==1);
        }
        host.deviceView=guest.deviceView=2;
        d.Step(1.,false);
        CHECK(host.useReceipts.size()==2 && guest.useReceipts.size()==2);
    }
}

TEST(World_PairedInventoryDebitsRespectWinnerIdentityAndReceiptOrder) {
    for (bool hostWins:{false,true}) for (bool timely:{false,true}) {
        Duo d(5711);
        d.net->config={.01,.04,.05,.1,false};
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& winner=hostWins?d.hostWorld:d.clientWorld;
        auto& other=hostWins?d.clientWorld:d.hostWorld;
        winner.deviceView=other.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        ActionConflict a,b;
        auto ms=[&]{ return uint64_t(d.t*1000.); };
        winner.duringUseReceipt=[&](const auto& event){a.Accept(event.first,event.revision,ms());};
        other.duringUseReceipt=[&](const auto& event){b.Accept(event.first,event.revision,ms());};
        a.Start(ms());a.Select(800,ms());
        b.Start(ms());b.Select(809,ms());
        winner.deviceChanges={{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432}};
        if (!timely) {
            b.Complete(3,ms());
            CHECK(!b.SkipDebit(3,ms()));
        }
        d.Step(.6,false);
        REQUIRE(winner.useReceipts.size()==1 && other.useReceipts.size()==1);
        a.Complete(2,ms());
        CHECK(!a.SkipDebit(2,ms()));
        if (timely) b.Complete(3,ms());
        CHECK(b.SkipDebit(3,ms())==timely);
        CHECK(!b.SkipDebit(3,ms()));
        b.Start(ms()+10);b.Select(815,ms()+15);
        b.Complete(3,ms()+25);
        CHECK(!b.SkipDebit(3,ms()+26));
    }
}

TEST(World_TemporaryPromptWindowNeverEntersJournal) {
    Duo d(9056);
    d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
    d.hostWorld.deviceView=d.clientWorld.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice lock{0,0,500,DeviceKind::UseWindow,true};
    REQUIRE(lock.Valid() && lock.Pulse());
    auto unlock=lock;unlock.active=false;
    auto bad=lock;bad.first=123;CHECK(!bad.Valid());
    bad=lock;bad.revision=1;CHECK(!bad.Valid());
    d.clientWorld.deviceChanges={lock,unlock};
    lock.key=501; d.hostWorld.deviceChanges={lock};
    d.Step(.6,false);
    REQUIRE(d.hostWorld.pulses.size()==2 && d.clientWorld.pulses.size()==1);
    CHECK(d.hostWorld.pulses[0].active && !d.hostWorld.pulses[1].active);
    CHECK(d.clientWorld.pulses[0].key==501);
    CHECK(!d.hostWorld.devices.contains(500) && !d.clientWorld.devices.contains(501));
    d.hostWorld.deviceView=d.clientWorld.deviceView=2;d.Step(2.5,false);
    CHECK(d.hostWorld.pulses.size()==2 && d.clientWorld.pulses.size()==1);
}
TEST(World_TimedInterruptionOnlyFromHostAndTerminalIsFinal) {
    Duo d(9057);
    d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
    d.hostWorld.deviceView=d.clientWorld.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice start{0,0,500,DeviceKind::TimedAction,true,0,1};
    MsgSceneDevice stop{0,0,500,DeviceKind::TimedAction,false};
    d.clientWorld.deviceChanges={start}; d.Step(.6,false);
    REQUIRE(d.hostWorld.devices.at(500).active);
    d.clientWorld.devices[500]=stop;
    d.clientWorld.deviceChanges={stop};d.Step(.6,false);
    CHECK(d.clientWorld.devices.at(500).active);
    d.hostWorld.deviceChanges={stop}; d.Step(.6,false);
    CHECK(!d.clientWorld.devices.at(500).active);
    d.clientWorld.deviceChanges={start}; d.Step(.6,false);
    CHECK(d.hostWorld.devices.at(500).active);
    start.first=3;
    d.hostWorld.deviceChanges={start,stop};d.Step(.6,false);
    CHECK(d.clientWorld.devices.at(500).first==3);
}
TEST(World_UseResetBeforeHostReceiptAndCompetingProjection) {
    Duo d(9058);
    d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0);
    d.hostWorld.deviceView=d.clientWorld.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice a{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
    MsgSceneDevice reset{0,0,600,DeviceKind::AppliedItem,false};
    auto b=a;b.first=801;b.second=0x4562;
    d.clientWorld.deviceChanges={a,reset};d.Step(1.,false);
    REQUIRE(!d.hostWorld.devices.at(600).active && !d.clientWorld.devices.at(600).active);
    d.clientWorld.deviceChanges={a,reset,b};d.Step(1.,false);
    REQUIRE(d.hostWorld.devices.at(600).first==801 && d.clientWorld.devices.at(600).first==801);
    d.hostWorld.deviceChanges={reset,a};d.Step(.6,false);
    const auto rev=d.clientWorld.devices.at(600).revision;
    d.clientWorld.devices[600]=b;d.clientWorld.deviceChanges={b};d.Step(.8,false);
    CHECK(d.clientWorld.devices.at(600).first==a.first && d.clientWorld.devices.at(600).revision==rev);
    d.hostWorld.devices[600]=b;d.hostWorld.deviceChanges={b};d.Step(.6,false);
    CHECK(d.hostWorld.devices.at(600).first==a.first && d.hostWorld.devices.at(600).revision==rev);
}
TEST(World_ApplicationsRejectMixedOrUnboundData) {
    MsgSceneDevice m{0,0,600,DeviceKind::AppliedItem,true,0,800,0x4432};
    CHECK(m.Valid());m.second=0;CHECK(!m.Valid());m.second=0x4437;CHECK(!m.Valid());
    m.second=0x4432;m.active=false;CHECK(!m.Valid());m.first=m.second=0;CHECK(m.Valid());
    m.kind=DeviceKind::TimedAction;CHECK(m.Valid());
    m.active=true;m.first=4;CHECK(!m.Valid());m.first=1;CHECK(m.Valid());
}
TEST(Session_HiddenActorRejectsLateLivingMotion) {
    Duo d(8953);
    d.HostLoads(c_Miami,3);d.ClientLoads(c_Miami,3,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3));d.Step(2);
    REQUIRE(d.clientWorld.puppets.contains(0x1001));
    d.hostWorld.itemChanges={{0x1001,ItemFlag_Body|ItemFlag_BodyHidden,{}}};
    d.Step(.6);
    for (auto* side:{&d.clientWorld,&d.hostWorld}) side->npcs.at(0x1001).flags=NpcFlag_Alive;
    d.Step(2);
    CHECK(!d.clientWorld.puppets.contains(0x1001));
    CHECK(!d.hostWorld.puppets.contains(0x1001));
    CHECK(d.clientWorld.puppets.contains(0x1002));
}

TEST(Session_HiddenDisabledActorSurvivesReconnect) {
    Duo d(501);
    d.HostLoads(c_Miami, 4);
    d.ClientLoads(c_Miami, 4, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.KnockOutNpc(0x1001);
    d.Step(0.8);
    d.hostWorld.itemChanges = { {0x1001, ItemFlag_Body | ItemFlag_BodyHidden, {}} };
    d.Step(0.5);
    d.hostWorld.npcs.erase(0x1001);
    d.client.Leave("reconnect", d.t);
    d.Step(0.8);
    d.clientWorld.peerItems.clear();
    d.clientWorld.knockOuts.clear();
    d.clientWorld.npcs.at(0x1001).flags = NpcFlag_Alive;
    d.client.Join(d.net->Open({ 0x0A000002, 50005 }), c_HostEp, d.t);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    CHECK(d.clientWorld.knockOuts[0x1001] == 1);
    REQUIRE(d.clientWorld.peerItems.size() == 1);
    CHECK(d.clientWorld.peerItems[0].flags & ItemFlag_BodyHidden);
}

TEST(Session_WorldLongRun) {
    Duo d(305);
    d.HostLoads(c_Miami, 12);
    d.ClientLoads(c_Miami, 12, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.net->config = { 0.05, 0.15, 0.03, 0.04, false };
    for (int i = 0; i < 180; ++i) {
        auto& owner = i % 2 ? d.clientWorld : d.hostWorld;
        owner.itemChanges.push_back({ 73, static_cast<uint8_t>(ItemFlag_Door | (i % 2 ? ItemFlag_DoorOpen : 0)), {} });
        owner.alerts = { { 0x1004, 6 } };
        d.Step(5);
        owner.alerts.clear();
        d.Step(5);
        REQUIRE(d.host.Synced() && d.client.Synced());
        CHECK(d.hostWorld.focus.empty() && d.clientWorld.focus.empty());
    }
    CHECK(d.hostWorld.peerItems.size() == 90);
    CHECK(d.clientWorld.peerItems.size() == 90);
}

TEST(Session_AlarmEvacuationBothWays) {
    for (int latency : {50, 100, 150, 250}) {
        Duo d(800 + latency);
        d.net->config = { latency / 1000., latency / 1000. + 0.025, 0.08, 0.18, false };
        d.HostLoads(c_Paris, 5);
        d.ClientLoads(c_Paris, 5, 0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(8));
        for (int dir = 0; dir < 2; ++dir) {
            auto& side = dir ? d.hostWorld : d.clientWorld;
            auto& partner = dir ? d.clientWorld : d.hostWorld;
            const uint64_t id = 9100 + 10 * dir;
            side.deviceChanges = {{0,0,id,DeviceKind::Fire,true}, {0,0,id,DeviceKind::Fire,true},
                {0,0,id+1,DeviceKind::Zone,true}, {0,0,id+2,DeviceKind::Lockdown,true},
                {0,0,id+3,DeviceKind::VIP,true}, {0,0,id+4,DeviceKind::VIP,true}};
            d.Step(4);
            for (auto* w : {&side,&partner}) {
                for (uint64_t key=id; key < id+5; ++key) {
                    REQUIRE(w->devices.contains(key));
                    CHECK(w->devices.at(key).active && w->deviceWrites.at(key) == 1);
                }
            }
            partner.deviceChanges = {{0,0,id,DeviceKind::Fire,false}, {0,0,id+1,DeviceKind::Zone,false},
                {0,0,id+2,DeviceKind::Lockdown,false}, {0,0,id+3,DeviceKind::VIP,false}};
            d.Step(4);
            for (auto* w : {&side,&partner}) {
                for (uint64_t key=id; key < id+4; ++key)
                    CHECK(!w->devices.at(key).active && w->deviceWrites.at(key) == 2);
                CHECK(w->devices.at(id+4).active && w->deviceWrites.at(id+4) == 1);
            }
        }
    }
}

TEST(Session_ContainerMergeFullFlushAndRestore) {
    Duo d(803);
    d.HostLoads(c_Paris, 4);
    d.ClientLoads(c_Paris, 4, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(5));
    d.net->config = {0.15,0.25,0.06,0.10,false};
    d.hostWorld.deviceChanges = {{0,0,55,DeviceKind::Container,false,2,101},
                                 {0,0,56,DeviceKind::Container,false,1,201}};
    d.clientWorld.deviceChanges = {{0,0,55,DeviceKind::Container,false,2,102},
                                   {0,0,55,DeviceKind::Container,false,2,102}};
    d.Step(4);
    for (auto* w : {&d.hostWorld,&d.clientWorld}) {
        REQUIRE(w->devices.contains(55) && w->devices.contains(56));
        CHECK(w->devices.at(55).active && w->devices.at(55).first == 101 && w->devices.at(55).second == 102);
        CHECK(w->devices.at(56).active && w->devices.at(56).first == 201 && !w->devices.at(56).second);
    }
    d.clientWorld.deviceChanges = {{0,0,55,DeviceKind::Container,false,2,103},
                                   {0,0,57,DeviceKind::Container,false,2,101}};
    d.Step(3);
    CHECK(d.hostWorld.devices.at(55).second == 102);
    CHECK(!d.hostWorld.devices.at(57).first);
    d.hostWorld.deviceChanges = {{0,0,56,DeviceKind::Container,false,1,0,0,true},
                                 {0,0,90,DeviceKind::Fire,true}, {0,0,91,DeviceKind::VIP,true}};
    d.clientWorld.deviceChanges = {{0,0,56,DeviceKind::Container,false,1,201}};
    d.Step(3);
    CHECK(!d.clientWorld.devices.at(56).active && !d.clientWorld.devices.at(56).first);
    d.net->config = {};
    d.client.Leave("reconnect", d.t);
    d.Step(0.8);
    d.clientWorld.devices.clear();
    d.client.Join(d.net->Open({0x0A000002, 50008}), c_HostEp, d.t);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    REQUIRE(d.clientWorld.devices.contains(55) && d.clientWorld.devices.contains(90) && d.clientWorld.devices.contains(91));
    CHECK(d.clientWorld.devices.at(55).active && d.clientWorld.devices.at(55).second == 102);
    CHECK(d.clientWorld.devices.at(90).active && d.clientWorld.devices.at(91).active);
    d.host.OnLocalSceneUnloaded();
    d.client.OnLocalSceneUnloaded();
    d.clientWorld.devices.clear();
    d.Step(0.5);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    CHECK(d.clientWorld.devices.empty());
}

TEST(Drag_ReleaseOnceAndRejectTeleports) {
    recovery::ReleaseMotion r;
    r.Sample(0.,{0,0,1});
    r.Sample(.04,{.35f,0,1.1f});
    CHECK(Length(r.Consume(.05))==0);
    const auto v=r.Consume(.13);
    CHECK(v.x>0 && v.x<=2.5f && v.z==0);
    CHECK(Length(r.Consume(.14))==0);
    r.Sample(.15,{1,2,3});
    r.Sample(.17,{10,20,30});
    CHECK(Length(r.Consume(.27))==0);
    r.Sample(.29,{1,2,3});
    r.Sample(.32,{1.15f,2,3});
    CHECK(Length(r.Consume(1.0))==0);
}

TEST(Drag_StableContactAndRelease) {
    recovery::Grip grip;
    std::array<Vec3,2> hands{{{1,1,1},{5,1,1}}};
    std::array<Vec3,6> contacts{};
    contacts[2]={1.18f,1,1};
    auto delta=grip.Align(hands,contacts);
    CHECK(grip.hand==0 && grip.joint==2);
    CHECK(std::fabs(Distance(contacts[2]+delta,hands[0])-.028f)<.001f);
    contacts[0]=hands[1];
    grip.Align(hands,contacts);
    CHECK(grip.joint==2);
    contacts[2]={2,1,1};
    CHECK(Length(grip.Align(hands,contacts))==0);
    CHECK(grip.hand<0);
    CHECK(recovery::ShowFall(.15,1.f,false));
    CHECK(!recovery::ShowFall(.15,1.f,true));
    CHECK(!recovery::ShowFall(4.,0.f,false));
    CHECK(!recovery::ShowFall(.8,6.f,false));
    CHECK(!recovery::ShowFall(-1.,0.f,false));
}

TEST(Motion_RejectsMissingOrDamagedClips) {
    motion::Bytes out;
    CHECK(motion::Unpack({0x30,1,2,3},out,3));
    CHECK(out.size()==3 && out.back()==3);
    CHECK(!motion::Unpack({0x30,1},out,3));
    CHECK(!motion::Unpack({0x10,1,0,0},out,5));
    CHECK(!motion::Unpack({0x10,1,2,0},out,5));
    CHECK(!motion::Unpack({0xf0,255},out,700));
    CHECK(!motion::Unpack({},out,300000));
    motion::Clip c;
    CHECK(!c.Decode({},{}));
    CHECK(!c.Decode(motion::Bytes(6796),motion::Bytes(1000)));
    CHECK(c.frames.empty());
}

TEST(Drag_BothRolesReceiveFullPairedPose) {
    Duo d(69);
    d.HostLoads(c_Miami,0);
    d.ClientLoads(c_Miami,0,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    for (bool host:{true,false}) {
        auto& from=host ? d.hostWorld : d.clientWorld;
        auto& to=host ? d.clientWorld : d.hostWorld;
        auto& v=from.victim;
        v.id=host ? 71 : 72;
        v.pose.rotations.assign(233,Quat{});
        v.pose.pelvisPos={.1f,.2f,.34f};
        v.xf.pos={1,2,0};
        v.flags=NpcFlag_Alive|NpcFlag_Pacified|MsgVictimPose::Dragging;
        d.Step(.6);
        REQUIRE(to.remoteVictim.id==v.id);
        CHECK(to.remoteVictim.pose.rotations.size()==233);
        CHECK(Distance(to.remoteVictim.pose.pelvisPos,v.pose.pelvisPos)<.005f);
        v.flags|=MsgVictimPose::Dumping;
        d.Step(.35);
        CHECK(to.remoteVictim.flags==v.flags);
        v.id=0;
        d.Step(.5);
        CHECK(to.remoteVictim.id==0);
    }
}

TEST(NativeRating_IndependentSignalsAndRecovery) {
    for(bool guest:{false,true}) {
        Duo d(4501+guest);
        d.HostLoads(c_Miami,3);
        d.ClientLoads(c_Miami,3,0.f);
        d.hostWorld.nativeRating=d.clientWorld.nativeRating=RatingKnown;
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        auto both=[&](uint8_t expected) {
            CHECK(to.displayedRating==expected);
            CHECK(from.displayedRating==expected);
            CHECK(d.client.Status().teamRating==expected);
            CHECK(d.host.Status().teamRating==expected);
        };
        d.Step(.6); both(RatingKnown);
        d.net->config={.1,.08,.04,.12,false};
        from.nativeRating=RatingKnown|RatingRecorded;
        d.Step(2,false); both(RatingKnown|RatingRecorded);
        CHECK(to.nativeRating==RatingKnown);
        to.nativeRating=RatingKnown|RatingLost;
        d.Step(2,false); both(RatingKnown|RatingLost|RatingRecorded);
        from.nativeRating=RatingKnown;
        d.Step(2,false); both(RatingKnown|RatingLost);
        to.nativeRating=RatingKnown;
        d.Step(2,false); both(RatingKnown);
        from.nativeRating=0;
        d.Step(2,false);
        CHECK(to.displayedRating==RatingKnown);
        CHECK(!d.client.Status().teamRating && !d.host.Status().teamRating);
    }
}

TEST(NativeRating_ReconnectAndReset) {
    Duo d(5521);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
    d.hostWorld.nativeRating=RatingKnown;
    d.clientWorld.nativeRating=RatingKnown|RatingRecorded;
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.Step(.7);
    REQUIRE(d.hostWorld.displayedRating==(RatingKnown|RatingRecorded));
    d.client.Leave("test",d.t);
    d.Step(.8);
    CHECK(d.hostWorld.displayedRating==RatingKnown);
    CHECK(d.host.Status().teamRating==0);
    d.client.Join(d.net->Open({0x0A000002,50003}),c_HostEp,d.t);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(.8);
    CHECK(d.hostWorld.displayedRating==(RatingKnown|RatingRecorded));
    d.host.OnLocalSceneUnloaded(); d.client.OnLocalSceneUnloaded();
    d.Step(.5);
    d.clientWorld.nativeRating=RatingKnown;
    d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(.7);
    CHECK(d.client.Status().teamRating==RatingKnown && d.host.Status().teamRating==RatingKnown);
}

TEST(NativeRating_WireValidation) {
    MsgNativeRating r;
    for(unsigned i=0;i<256;++i) {
        const auto packet=Encode(MsgNativeRating{13,uint8_t(i)});
        const bool valid=i==0 || i==1 || i==3 || i==5 || i==7;
        CHECK(Decode(packet,r)==valid);
        if (valid) CHECK(r.bits==i && r.epoch==13);
    }
    CHECK(!Decode(Encode(MsgNativeRating{0,RatingKnown}),r));
    CHECK(!Decode(std::vector<uint8_t>{1,0,0,0},r));
}

TEST(BlendSpot_IndependentInstancesExitAndLostSamples) {
    using namespace coop::blend;
    const auto bench=Token(901), other=Token(902), paper=Token(901,790);
    CHECK(bench && paper && bench!=other && paper!=bench && paper!=Token(902,790));
    Lease lock;
    lock.Accept(901,1.);
    CHECK(lock.Active(1.7,true)==901 && !lock.Active(1.86,true));
    CHECK(!lock.Active(1.1,false) && !lock.Active(.99,true));
    CHECK(!lock.ShouldLeave(901,true,1.1));
    CHECK(lock.ShouldLeave(901,false,1.1));
    CHECK(!lock.ShouldLeave(902,false,1.1));
    CHECK(!lock.ShouldLeave(901,false,2.1));
    lock.Accept(0,1.25);
    CHECK(!lock.Active(1.26,true));
    CHECK(Near({1,1,1},{1,1,1}) && !Near({1,1,1},{1,1,4}));
    CHECK(Display(1.2,1,true,false) && !Display(1.2,1,false,false));
    CHECK(!Display(1.2,1,true,true) && !Display(1.4,1,true,false));
}

TEST(BlendSpot_SeatAndPaperFollowEitherAvatarWithoutChangingInventory) {
    Duo d(1515);
    d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    for (bool host:{false,true}) {
        auto& send=host?d.hostWorld.localVisual:d.clientWorld.localVisual;
        auto& seen=host?d.clientWorld.peerVisual:d.hostWorld.peerVisual;
        send.receiver=blend::Token(901); d.Step(.3,false);
        REQUIRE(seen.receiver==send.receiver);
        send.receiver=blend::Token(901,790);
        send.heldLocal={{.04f,-.41f,1.24f},{0,.70710678f,0,.70710678f}};
        d.Step(.35,false);
        CHECK(!seen.heldKey && seen.heldRepository.empty() && seen.receiver==send.receiver);
        CHECK(Distance(seen.heldLocal.pos,send.heldLocal.pos)<.001f);
        CHECK(AngleBetween(seen.heldLocal.rot,send.heldLocal.rot)<.002f);
        send.heldLocal.pos.z+=.14f; d.Step(.3,false);
        CHECK(Distance(seen.heldLocal.pos,send.heldLocal.pos)<.001f);
        send.receiver=blend::Token(901); send.heldLocal={}; d.Step(.3,false);
        CHECK(seen.receiver==send.receiver);
        send={}; d.Step(.35,false);
        CHECK(seen.receiver==0);
    }
}

TEST(Story_ReceiverBelongsToOneLiveAvatarSample) {
    MsgAvatarState a,b;
    a.receiver=379; a.heldLocal.pos={.2f,.15f,1.56f};
    REQUIRE(Decode(Encode(a),b));
    CHECK(b.receiver==379 && !b.heldKey && Distance(b.heldLocal.pos,a.heldLocal.pos)<.001f);
    a.incapacitated=1; CHECK(!Decode(Encode(a),b));
    a.incapacitated=0; a.heldLocal.pos.z=4.f; CHECK(!Decode(Encode(a),b));
    a.receiver=0; REQUIRE(Decode(Encode(a),b)); CHECK(!b.receiver);
}

TEST(Story_FactsRequirePositiveEvidenceAndRespectTemporaryConditions) {
    using B=story::Binding;
    using S=story::State;
    CHECK(story::Outcome(0x65DAFAB2F900DB38ull));
    CHECK(story::Outcome(0xFB50D76DC587C57Full));
    CHECK(!story::Outcome(story::ConditionsAndUnlocked));
    CHECK(!story::Outcome(0));
    CHECK(!story::Publish(B::Outcome,S::Unknown,S::Unknown,false,false));
    CHECK(!story::Publish(B::Outcome,S::Unknown,S::Clear,true,false));
    CHECK(story::Publish(B::Outcome,S::Unknown,S::Unknown,true,false));
    CHECK(story::Publish(B::Reveal,S::Unknown,S::Set,false,false));
    CHECK(!story::Publish(B::Milestone,S::Clear,S::Set,true,false));
    CHECK(!story::Publish(B::Milestone,S::Unknown,S::Set,true,false));
    CHECK(story::Publish(B::Milestone,S::Set,S::Set,false,false));
    CHECK(!story::Publish(B::Milestone,S::Set,S::Set,true,true));
    story::Delivery d;
    CHECK(!d.Due(10.));
    d.Begin(); d.Sent(10.,S::Clear);
    CHECK(!d.Due(10.1) && d.Due(10.25));
    d.Sent(10.25,S::Clear); d.Sent(10.75,S::Clear);
    CHECK(d.Due(50.) && d.attempts==3);
    d.Begin(); d.Sent(55.,S::Unknown); CHECK(!d.Due(60.));
    d.Begin(); d.Sent(65.,S::Set); CHECK(!d.Due(70.));
}

TEST(Story_CallAndMeetingAdvanceFromEitherPeerWithoutReplayingDialogue) {
    for(bool guest:{false,true}) {
        Duo d(3130+guest);
        d.net->config={.010,.018,0.,.35,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        auto& initiator=guest?d.client:d.host;
        constexpr uint64_t call=0x65DAFAB2F900DB38ull, meet=0xFB50D76DC587C57Full;
        from.deviceChanges={{0,0,500,DeviceKind::Story,true}};
        initiator.SendMissionEvent("Coop_DialogLine","12345");
        d.Step(.25,false);
        CHECK(to.devices.contains(500) && !to.devices.contains(call) && !to.devices.contains(meet));
        from.deviceChanges={{0,0,call,DeviceKind::StoryCompleted,true},
                            {0,0,501,DeviceKind::StoryCompleted,true}};
        d.Step(.2,false);
        REQUIRE(to.devices.contains(call) && to.devices.contains(501));
        CHECK(!to.devices.contains(meet));
        d.net->config={.02,.08,.08,.30,false};
        // Both games may react to the same contact. Commit each key once.
        from.deviceChanges={{0,0,meet,DeviceKind::StoryCompleted,true}};
        to.deviceChanges=from.deviceChanges;
        d.Step(2,false);
        for(auto* world:{&d.hostWorld,&d.clientWorld}) {
            CHECK(world->deviceWrites[call]==1 && world->deviceWrites[meet]==1);
            CHECK(!world->devices.contains(0x7881F62ABFF32C37ull));
        }
    }
}

TEST(WorldDecision_SparseOrderedReceiptsAreStrict) {
    MsgWorldDecision d{},parsed;
    d.receipt={7,1};
    d.revisions[0]=5; d.revisions[7]=19;
    auto bytes=Encode(d);
    REQUIRE(Decode(bytes,parsed));
    CHECK(parsed.revisions==d.revisions);
    CHECK(!Decode(Encode(d.receipt),parsed));
    bytes.pop_back();
    CHECK(!Decode(bytes,parsed));
    bytes=Encode(d); bytes.push_back(1);
    CHECK(!Decode(bytes,parsed));
    bytes=Encode(d);
    std::fill(bytes.end()-4,bytes.end(),uint8_t{0});
    CHECK(!Decode(bytes,parsed));
    d.revisions[7]=5;
    CHECK(!Decode(Encode(d),parsed));
    d.revisions[7]=3;
    CHECK(!Decode(Encode(d),parsed));
    d.revisions={};
    CHECK(Decode(Encode(d),parsed) && parsed.revisions==d.revisions);
}

TEST(HandIn_GuardRequiresExactRecipientSlotAndAward) {
    HandInTransfers guard;
    int slot=0,other=0;
    HandInItem held{1,2,{3,4},true,false},loose{1,2,{3,4},false,true};
    CHECK(guard.Select(7,&slot,held,true,0));
    CHECK(guard.Moving(&slot,loose,0));
    CHECK(!guard.Moving(&slot,loose,600));
    guard.Clear();
    CHECK(!guard.Select(7,&slot,held,false,20));
    CHECK(!guard.Select(7,&slot,loose,true,20));
    CHECK(guard.Select(7,&slot,held,true,20));
    CHECK(!guard.Select(8,&slot,held,true,21));
    CHECK(!guard.Moving(&other,loose,21));
    auto copy=loose; copy.instance++;
    CHECK(!guard.Moving(&slot,copy,21));
    copy=loose; copy.item.first++;
    CHECK(!guard.Moving(&slot,copy,21));
    CHECK(guard.Moving(&slot,loose,22));
    CHECK(guard.Select(7,&slot,held,true,280));
    CHECK(guard.Moving(&slot,loose,621));
    CHECK(!guard.Moving(&slot,loose,622));
    CHECK(guard.Select(7,&slot,held,true,700));
    CHECK(guard.Select(7,&slot,held,true,8600));
    CHECK(!guard.Moving(&slot,loose,8700));
}

TEST(HandIn_ReleaseOnCancelTransferRevocationOrReload) {
    HandInTransfers g;
    int slot=0;
    HandInItem held{1,2,{3,4},true,false},loose{1,2,{3,4},false,true};
    const auto bound=[](auto,auto){return true;};
    CHECK(g.Select(7,&slot,held,true,10));
    CHECK(g.Moving(&slot,loose,20));
    g.Observe({{&slot,held}},21,bound);
    CHECK(!g.Count());
    CHECK(g.Select(7,&slot,held,true,30));
    g.Observe({{&slot,{1,2,{3,4},false,false}}},31,bound);
    CHECK(!g.Count());
    CHECK(g.Select(7,&slot,held,true,40));
    g.Observe({},41,bound);
    CHECK(!g.Count());
    CHECK(g.Select(7,&slot,held,true,50));
    uint64_t revoked=0;
    g.VisitItems([&](uint64_t id){revoked=id;});
    g.Revoke(revoked);
    CHECK(!g.Count());
    CHECK(g.Select(7,&slot,held,true,60));
    g.Clear();
    CHECK(!g.Moving(&slot,loose,61));
}

TEST(HandIn_PhysicalEvidenceCannotCrossInstancesOrAReset) {
    int a{},b{};
    HandInTransfers g;
    HandInItem item{9,31,{13,14},true,false,42};
    const auto bound=[](auto,auto){return true;};
    const auto start=[&] {
        g.Clear();
        REQUIRE(g.Select(19,&a,item,true,10));
        g.Assign(19,&a,11);
        g.Debit(19,12);
    };
    start();
    g.Observe({},13,bound);
    CHECK(!g.Result(19,true,false,14).first);
    g.Observe({},15,bound);
    CHECK(!g.Result(19,false,false,16).first);
    auto receipt=g.Result(19,true,false,17);
    CHECK(receipt.first==9 && receipt.second==42);
    CHECK(!g.Result(19,true,false,18).first);
    start();
    g.Observe({{&b,item}},14,bound);
    CHECK(!g.Count());
    start();
    g.Observe({{&a,item}},14,bound);
    CHECK(!g.Result(19,true,false,15).first);
    g.CheckGrant(9,43);
    CHECK(!g.Count());
    start();
    g.Result(19,false,true,14);
    CHECK(!g.Count());
    start();
    auto other=item;
    other.instance=32;
    g.Observe({{&a,other}},13,bound);
    CHECK(!g.Count());
    start();
    other=item;
    other.held=false;
    g.Observe({{&a,other}},13,bound);
    g.Observe({{&a,item}},14,bound);
    CHECK(!g.Count());
}

TEST(HandIn_GrantAndTransferredFlagsHaveStrictWireShapes) {
    MsgSceneDevice d{1,40,9,DeviceKind::HandIn,true,0,8,7},copy;
    CHECK(Decode(Encode(d),copy) && d==copy);
    d.second=0; CHECK(!d.Valid());
    d.second=uint64_t(UINT32_MAX)+1; CHECK(!d.Valid());
    d.second=7; d.active=false; CHECK(!d.Valid());
    d.active=true; d.first=d.key; CHECK(!d.Valid());
    MsgItem m{1,{8,ItemFlag_Transferred|ItemFlag_Taken,{}},39},out;
    CHECK(Decode(Encode(m),out) && out.change.Transferred() && out.change.Taken());
    m.change.flags=ItemFlag_Transferred; CHECK(!Decode(Encode(m),out));
    m.change.flags=ItemFlag_Door|ItemFlag_Transferred; CHECK(!Decode(Encode(m),out));
    m.change.flags=ItemFlag_Taken|ItemFlag_Transferred; m.revision=0; CHECK(!Decode(Encode(m),out));
}

TEST(HandIn_StaleFeedbackDoesNotBlockOrInventAReset) {
    HandInFeedback f;
    using S=HandInFeedback::Step;
    bool active=true;
    CHECK(f.Project(11,false,100)==S::Send);
    CHECK(f.Project(11,false,2100)==S::Wait);
    CHECK(f.Baseline(false,active,5500) && active);
    CHECK(f.Project(11,false,6100)==S::Timeout);
    CHECK(f.Baseline(false,active,6200) && !active);
    CHECK(f.Project(11,false,6201)==S::Timeout);
    CHECK(!f.Baseline(true,active,6202));
    CHECK(f.Project(12,false,7000)==S::Send);
    CHECK(f.Project(13,false,7001)==S::Send);
    CHECK(f.Project(13,true,7002)==S::Confirmed);
    CHECK(!f.Baseline(false,active,7003));
    CHECK(f.Project(14,false,8000)==S::Send);
    active=true;
    CHECK(f.Baseline(false,active,15000) && !active);
    CHECK(!f.Baseline(true,active,15001));
}

TEST(WorldDecision_OnlyOwnWinnerCanAdvanceOrderedActions) {
    Duo d(7103);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
    auto& h=d.hostWorld; auto& g=d.clientWorld;
    h.deviceView=g.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(5));
    d.Step(.6,false);
    d.net->config={.045,.074,.1,.04,false};
    MsgSceneDevice use{0,0,700,DeviceKind::AppliedItem,true,0,800,0x4432};
    MsgSceneDevice reset{0,0,700,DeviceKind::AppliedItem,false};
    MsgSceneDevice give{0,0,500,DeviceKind::HandIn,true},undo=give;
    undo.active=false;
    MsgSceneDevice start{0,0,600,DeviceKind::TimedAction,true,0,1},finish=start;
    finish.first=2;
    h.deviceChanges={use};
    g.deviceChanges={use,reset,give,undo,give,start,finish,{0,0,501,DeviceKind::StoryPrerequisite,true}};
    d.Step(6,false);
    CHECK(h.devices[700].active && g.devices[700].active);
    CHECK(h.devices[600].first==2 && g.devices[600].first==2);
    CHECK(h.devices[501].active && g.devices[501].active);
    CHECK(g.deviceWrites[500]==1 && h.devices[500].active && g.devices[500].active);
}

TEST(HandIn_OnlyConfirmedAccessOutcomesCreateReceipts) {
    using K=story::WriteKind;
    CHECK(story::ClassifyWrite("ItemGiven","SetTrue")==K::Receipt);
    CHECK(story::ClassifyWrite("OnStart","SetFalse")==K::Reset);
    CHECK(story::ClassifyWrite("ShownInvitation","Toggle")==K::Variable);
    CHECK(story::ClassifyWrite("OnFriskPrompt","SetTrue")==K::None);
    CHECK(story::ClassifyWrite("OnSuccess","SetTrue")==K::Success);
    CHECK(story::HandInValue(true,false)==story::State::Clear);
    CHECK(story::HandInValue(false,false)==story::State::Set);
    CHECK(story::HandInValue(true,true)==story::State::Set);
    CHECK(story::HandInValue(false,true)==story::State::Clear);
    CHECK(story::AccessReceipt("ItemGiven") && story::AccessReceipt("ShownInvitation"));
    for (auto pin:{"OnStart","OnFriskPrompt","OnFriskClean","ItemUsed","Completed","ItemReset"})
        CHECK(!story::AccessReceipt(pin));
    MsgSceneDevice gate{1,2,17,DeviceKind::HandIn,true},copy;
    CHECK(gate.Valid() && gate.EnvironmentState() && !gate.Pulse() && !gate.StoryFact());
    CHECK(Decode(Encode(gate),copy) && copy==gate);
    gate.active=false;
    CHECK(Decode(Encode(gate),copy) && copy==gate);
    gate.first=7; CHECK(!gate.Valid());
}

TEST(Story_RecipientSpeechRequiresWinningVisitAndExpiresWithoutReplay) {
    for (bool guest:{false,true}) {
        Duo d(31354+guest);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& peer=guest ? d.hostWorld : d.clientWorld;
        auto& send=guest ? d.client : d.host;
        auto& other=guest ? d.host : d.client;
        for (auto* side:{&user,&peer}) {
            side->deviceView=3;
            side->recipientGates={{100,701},{101,701},{102,701},{103,702},{104,701},{105,703}};
        }
        auto heard=[](auto& side,int line) {
            return std::count(side.peerEvents.begin(),side.peerEvents.end(),"Coop_DialogLine:"+std::to_string(line));
        };
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.6,false);
        d.net->config={.03,.095,.03,.20,false};
        // The native line can arrive before the give poll and the host decision.
        send.SendMissionEvent("Coop_DialogLine","100");
        send.SendMissionEvent("Coop_DialogLine","100");
        send.SendMissionEvent("Coop_DialogLine","103");
        send.SendMissionEvent("Coop_DialogLine","900");
        d.Step(.3,false);
        CHECK(!heard(peer,100) && !heard(peer,103) && heard(peer,900)==1);
        user.deviceChanges={{0,0,701,DeviceKind::HandIn,true}};
        user.readyRecipients.insert(701);
        d.Step(.4,false);
        REQUIRE(peer.devices.contains(701));
        CHECK(!heard(peer,100));
        peer.readyRecipients.insert(701);
        d.Step(.5,false);
        CHECK(heard(peer,100)==1 && !heard(peer,103));
        // A second initiator cannot claim a different line in the same visit.
        other.SendMissionEvent("Coop_DialogLine","101");
        send.SendMissionEvent("Coop_DialogLine","101");
        send.SendMissionEvent("Coop_DialogLine","100");
        d.Step(.8,false);
        CHECK(heard(peer,101)==1 && !heard(user,101) && heard(peer,100)==1);
        // Gate 702 had no grant within the live window. A later one cannot wake it.
        user.deviceChanges={{0,0,702,DeviceKind::HandIn,true}};
        user.readyRecipients.insert(702); peer.readyRecipients.insert(702);
        peer.readyRecipients.erase(701);
        send.SendMissionEvent("Coop_DialogLine","102");
        d.Step(.45,false);
        user.deviceChanges={{0,0,701,DeviceKind::HandIn,false}};
        d.Step(.4,false);
        user.deviceChanges={{0,0,701,DeviceKind::HandIn,true}};
        peer.readyRecipients.insert(701);
        d.Step(.4,false);
        CHECK(!heard(peer,103) && !heard(peer,102));
        send.SendMissionEvent("Coop_DialogLine","100");
        d.Step(.6,false);
        CHECK(heard(peer,100)==2);
        // Replacing a scene binding must not play an old line on the new actor.
        peer.readyRecipients.erase(701);
        send.SendMissionEvent("Coop_DialogLine","104");
        d.Step(.4,false);
        peer.deviceView=5;
        peer.readyRecipients.insert(701);
        d.Step(.45,false);
        CHECK(!heard(peer,104));
        send.SendMissionEvent("Coop_DialogLine","105");
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        d.net->config={};
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(4,false);
        user.readyRecipients.insert(703); peer.readyRecipients.insert(703);
        user.deviceChanges={{0,0,703,DeviceKind::HandIn,true}}; d.Step(.5,false);
        CHECK(!heard(peer,105) && heard(peer,100)==2);
    }
}

TEST(Story_RecipientProxyDoesNotTurnTimeoutIntoSuccess) {
    auto proxy=[] {
        story::RecipientGraph graph;
        graph.Observe(10,30,"ItemGiven","Start",true);
        graph.Observe(30,40,"OnDone","Done",true);
        graph.Observe(90,40,"OnActTimeout","Done",true);
        graph.Forward(10,50,"ItemGiven","ShownInvitation",true);
        graph.Observe(50,60,"ShownInvitation","SetTrue",true);
        return graph;
    };
    auto g=proxy();
    auto paths=g.Paths();
    REQUIRE(paths.size()==1);
    CHECK(paths[0].proxy==40 && paths[0].drama==50 && paths[0].conversation==30);
    CHECK(paths[0].receipt==60 && paths[0].response<0);
    g.Forward(30,50,"OnDone","Accepted",true);
    g.Observe(50,70,"Accepted","SetTrue",true);
    REQUIRE(g.Paths().size()==1);
    CHECK(g.Paths()[0].response==70);
    auto reset=g;
    reset.Observe(21,70,"Cancel","SetFalse",true);
    REQUIRE(reset.Paths().size()==1);
    CHECK(reset.Paths()[0].response<0);
    g.Forward(90,50,"OnActTimeout","Accepted",true);
    REQUIRE(g.Paths().size()==1);
    CHECK(g.Paths()[0].response<0);
    g.Forward(12,50,"OnCancel","ShownInvitation",true);
    CHECK(g.Paths().empty());
    auto wrong=proxy();
    wrong.Observe(14,30,"OnTrue","Start",true);
    CHECK(wrong.Paths().empty());
    auto unrelated=proxy();
    unrelated.Forward(30,51,"OnDone","Other",true);
    unrelated.Observe(51,71,"Other","SetTrue",true);
    REQUIRE(unrelated.Paths().size()==1);
    CHECK(unrelated.Paths()[0].response<0);
}

TEST(Story_RecipientSpeechCanonicalIdentity) {
    for (auto text:{"","/","-1","1/2","00","1//3","1/2/0","3/02/1","1/3/1x","2/4/1/5",
            "4/5/4294967296","18446744073709551616","1/18446744073709551616/1"})
        CHECK(!story::ReplyCue::Parse(text).line);
    const auto full="18446744073709551615/18446744073709551615/4294967295";
    CHECK(story::ReplyCue::Parse(full).Text()==full);
    const auto simple=story::ReplyCue::Parse("45");
    CHECK(simple.line==45 && !simple.gate && !simple.revision);
}

TEST(Story_RecipientMatchesOnePlainContinuationOnly) {
    auto structure=[] {
        story::RecipientGraph graph;
        graph.Observe(70,80,"OnTrue","Done",true);
        graph.Observe(30,40,"OnDone","SetTrue",true);
        graph.Observe(10,20,"ItemGiven","SetTrue",true);
        graph.Observe(10,30,"ItemGiven","Start",true);
        graph.Observe(10,50,"ItemGiven","Start",true); // cosmetic
        graph.Observe(55,60,"OnDone","SetTrue",true); // unrelated
        return graph;
    };
    auto graph=structure();
    const auto paths=graph.Paths();
    REQUIRE(paths.size()==1 && graph.joins.size()==1);
    CHECK(paths[0].giver==10 && paths[0].receipt==20 && paths[0].response==40 && graph.joins[0]==70);
    graph.Observe(31,30,"Other","Start",true);
    CHECK(graph.Paths().empty());
    graph=structure(); graph.Observe(45,40,"OnFalse","SetFalse",true);
    CHECK(graph.Paths().empty());
    graph=structure(); graph.Observe(21,20,"OnDone","SetTrue",false);
    CHECK(graph.Paths().empty());
    graph=structure(); graph.Observe(33,40,"OnDone","SetTrue",true);
    CHECK(graph.Paths().empty());
    graph=structure(); graph.Observe(12,20,"OnTrue","Toggle",true);
    CHECK(graph.Paths().empty());
}

TEST(Story_RecipientWaitsForJournalAndNativeReceiptAcrossStreamedVisits) {
    for (bool guest:{true,false}) {
        Duo d(31347+guest);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& peer=guest ? d.hostWorld : d.clientWorld;
        user.deviceView=peer.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        d.net->config={.03,.12,.08,.2,false};
        const uint64_t item=73,reply=74,other=75,stage=76;
        peer.requiredFacts={{reply,{item}},{stage,{reply}}};
        // A replay of the final latch can arrive before the item is indexed.
        // A true local default alone must not release the dependent branch.
        peer.prerequisiteState[item]=story::State::Set;
        user.deviceChanges={{0,0,reply,DeviceKind::StoryPrerequisite,true},
                            {0,0,other,DeviceKind::StoryPrerequisite,true},
                            {0,0,stage,DeviceKind::StoryStage,true}};
        d.Step(2,false);
        REQUIRE(peer.devices.contains(other));
        CHECK(!peer.devices.contains(reply) && !peer.devices.contains(stage));
        peer.prerequisiteState[item]=story::State::Clear;
        user.deviceChanges={{0,0,item,DeviceKind::StoryPrerequisite,true}};
        d.Step(2,false);
        REQUIRE(peer.devices.contains(item));
        CHECK(!peer.devices.contains(reply));
        peer.prerequisiteState[item]=story::State::Set;
        d.Step(1,false);
        REQUIRE(peer.devices.contains(reply));
        CHECK(!peer.devices.contains(stage));
        peer.prerequisiteState[reply]=story::State::Set;
        d.Step(1,false);
        CHECK(peer.deviceWrites[reply]==1 && peer.deviceWrites[stage]==1);
        // Recreate the local scene handles and reorder observations.
        peer.deviceView=0; d.Step(.3,false);
        peer.devices.clear(); peer.prerequisiteState.clear();
        peer.deviceView=5; d.Step(.6,false);
        CHECK(peer.devices.contains(item) && !peer.devices.contains(reply) && !peer.devices.contains(stage));
        peer.prerequisiteState[item]=story::State::Set; d.Step(.5,false);
        CHECK(peer.devices.contains(reply) && !peer.devices.contains(stage));
        peer.prerequisiteState[reply]=story::State::Set; d.Step(1,false);
        CHECK(peer.deviceWrites[reply]==2 && peer.deviceWrites[stage]==2);
        // Nobody may wake this visit's delayed reply in a different mission.
        peer.deviceView=7; peer.prerequisiteState.clear(); peer.devices.clear(); d.Step(.5,false);
        d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0);
        REQUIRE(d.StepUntilSynced(6)); peer.prerequisiteState[item]=story::State::Set;
        d.Step(1,false);
        CHECK(!peer.devices.contains(reply));
    }
}

TEST(HandIn_SeparateRecipientsResetAndReceiptSurviveReload) {
    for (bool guest:{true,false}) {
        Duo d(3330+guest); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& observer=guest ? d.hostWorld : d.clientWorld;
        user.deviceView=observer.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        d.net->config={.03,.12,.08,.2,false};
        user.deviceChanges={{0,0,101,DeviceKind::HandIn,true},{0,0,102,DeviceKind::StoryPrerequisite,true}};
        observer.deviceChanges={{0,0,103,DeviceKind::HandIn,true}};
        d.Step(2,false);
        REQUIRE(observer.devices.contains(102) && observer.devices.at(101).active && user.devices.at(103).active);
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        user.deviceChanges={{0,0,101,DeviceKind::HandIn,false}};
        d.Step(2,false);
        CHECK(!observer.devices.at(101).active && observer.devices.at(102).active && observer.devices.at(103).active);
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(4,false);
        for (auto* side:{&user,&observer})
            CHECK(side->devices.at(101).active && side->devices.at(102).active && side->devices.at(103).active);
        d.net->config={}; // orderly disconnect, after the lossy hand-in and restore
        d.client.Leave("test rejoin",d.t); d.Step(1,false);
        d.clientWorld.devices.clear();
        d.client.Join(d.net->Open(c_ClientEp),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(5)); d.Step(2,false);
        REQUIRE(d.clientWorld.devices.contains(101));
        CHECK(d.clientWorld.devices.at(101).active && d.clientWorld.devices.at(102).active);
    }
}

TEST(Access_CatalogIsUniqueAndPickupMatchesOnlyActualCredentials) {
    uint64_t previous=0;
    for (const auto& entry:coop::access::Catalog) {
        CHECK(entry.key>previous && coop::access::Match(entry.repository)==&entry);
        CHECK(coop::access::Find(entry.key)==&entry);
        previous=entry.key;
    }
    const auto* ticket=coop::access::Pickup(R"({"Value":{"RepositoryId": "68EC34DA-3AC5-4A66-8DE3-D3CE00DC154B"}})");
    REQUIRE(ticket);
    CHECK(ticket->key==0xACCEF21334E0F674ull);
    CHECK(!coop::access::Pickup(R"({"ItemName":"Ticket","RepositoryId":"00000000-0000-0000-0000-000000000000"})"));
    CHECK(!coop::access::Pickup(R"({"RepositoryId":"68ec34da-3ac5-4a66-8de3-d3ce00dc154bX"})"));
    CHECK(!coop::access::Pickup(R"({"RepositoryId":"68ec34da)"));
    CHECK(!coop::access::Pickup(R"({"Other":"68ec34da-3ac5-4a66-8de3-d3ce00dc154b"})"));
    CHECK(!coop::access::Find(0xACCE000000000000ull));
}

TEST(Access_LocalAcquisitionDoesNotEchoAndNativeRequestIsOneShot) {
    coop::access::Book picker,peer;
    const auto& id=coop::access::Catalog[0];
    CHECK(!peer.Accept(23) && peer.records.empty());
    CHECK(picker.records[id.key].Observe());
    CHECK(!picker.records[id.key].Observe());
    CHECK(picker.Accept(id.key) && !picker.records[id.key].Due(10));
    REQUIRE(peer.Accept(id.key));
    auto& record=peer.records[id.key];
    REQUIRE(record.Due(10));
    record.Requested(false,10);
    CHECK(!record.Due(10.2) && record.Due(11));
    record.Requested(true,11);
    CHECK(peer.Replica(id.repository,false));
    CHECK(!peer.Replica(id.repository,true));
    CHECK(!record.Observe() && record.owned);
    CHECK(peer.Accept(id.key) && !record.Due(80));
    coop::access::Record rejected;
    rejected.granted=true;
    for (int i=0;i<3;++i) rejected.Requested(false,i*10.);
    CHECK(!rejected.Due(60));
    coop::access::Record race;
    race.granted=true;
    CHECK(!race.Observe() && !race.Due(30));
}

TEST(Access_CardTicketAndInvitationSurviveRejoinAndRestoreNotNewMission) {
    for (bool guest:{true,false}) {
        Duo d(1818+guest);
        d.net->config={.01,.07,.07,.15,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(5));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        constexpr uint64_t ids[]={0xACCE7414CF411DE8ull,0xACCEF21334E0F674ull,0xACCE07F6327638CBull};
        for (auto k:ids) {
            REQUIRE(coop::access::Find(k));
            MsgSceneDevice msg{0,0,k,DeviceKind::Intel,true};
            from.deviceChanges.push_back(msg); from.deviceChanges.push_back(msg);
        }
        d.Step(4,false);
        for (auto k:ids) {
            REQUIRE(to.devices.contains(k));
            CHECK(to.deviceWrites[k]==1 && from.deviceWrites[k]==1 && to.devices.at(k).active);
        }
        auto save=d.host.CaptureSave();
        d.client.Leave("reconnect",d.t); d.Step(1,false);
        d.clientWorld.devices.clear();
        d.client.Join(d.net->Open({0x0A000002,50005}),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(6)); d.Step(3,false);
        for (auto k:ids) CHECK(d.clientWorld.devices.contains(k));
        d.hostWorld.devices.clear(); d.clientWorld.devices.clear();
        REQUIRE(d.host.LoadSave(save,true,true)); d.Step(4,false);
        for (auto k:ids) CHECK(d.clientWorld.devices.contains(k) && d.hostWorld.devices.contains(k));
        d.host.OnLocalSceneUnloaded(); d.client.OnLocalSceneUnloaded(); d.Step(.5,false);
        d.hostWorld.devices.clear(); d.clientWorld.devices.clear();
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
        REQUIRE(d.StepUntilSynced(6)); d.Step(4,false);
        CHECK(d.hostWorld.devices.empty() && d.clientWorld.devices.empty());
    }
}

TEST(Story_GenericStepsDoNotDependOnMapOrCourier) {
    using namespace coop::story;
    CHECK(StageOf(TempOpen)==Stage::Open && StageOf(StageOpen)==Stage::Open);
    CHECK(StageOf(TempDone)==Stage::Done && StageOf(StageDone)==Stage::Done);
    CHECK(StageOf(0x1234)==Stage::None);
    CHECK(PositiveStage(123,456,false) && !PositiveStage(123,456,true));
    const auto hokkaido=(uint64_t(123)^0x3D685A130E224E54ull)*0x100000001B3ull+0x9E3779B97F4A7C15ull;
    CHECK(!PositiveStage(123,hokkaido,false));
    CHECK(Publish(Binding::TeamStep,State::Clear,State::Set,false,false));
    CHECK(!Publish(Binding::TeamStep,State::Clear,State::Clear,false,false));
    CHECK(!Publish(Binding::TeamStep,State::Set,State::Set,true,true));
}

TEST(Story_CourierOutfitCanPrecedeRevealButNeverUnlocksIt) {
    constexpr auto kit="Sapienza_Worker_Delivery_M_HPA491";
    CHECK(!story::CourierReady(false,false,kit));
    CHECK(story::CourierReady(true,false,kit));
    CHECK(!story::CourierReady(true,true,kit));
    CHECK(!story::CourierReady(true,false,"Sapienza_Worker_DeliveryOther"));
    CHECK(!story::CourierReady(true,false,"Sapienza_Worker_Kitchen_M_HPA491"));
    CHECK(!story::CourierReady(true,false,""));
}

TEST(Story_SceneGapRecoversEitherDirectionWithoutRepeatingPulses) {
    for (bool guest:{true,false}) {
        Duo d(7217+guest);
        d.net->config={.03,.04,0.,0.,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.6,false);
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        // Transport keeps ACKing, but the game can't consume the packets yet.
        to.inScene=false;
        from.deviceChanges={{0,0,810,DeviceKind::Story,true},
                            {0,0,811,DeviceKind::StoryStage,true},
                            {0,0,812,DeviceKind::StoryCompleted,true},
                            {0,0,813,DeviceKind::Enter,true}};
        d.Step(.45,false);
        REQUIRE(!to.devices.contains(812));
        to.inScene=true;
        REQUIRE(d.StepUntilSynced(3));
        d.Step(6,false);
        const std::vector<uint64_t> expected{810,811,812};
        CHECK(to.storyOrder==expected);
        CHECK(to.pulses.empty());
        CHECK(to.deviceWrites[812]==1);
        CHECK(from.deviceWrites[812]==1);
        d.Step(5,false);
        CHECK(to.storyOrder==expected);
        CHECK(to.peerEvents.empty());
    }
}

TEST(Story_BurstRejoinAndEpochIsolation) {
    Duo d(7220);
    d.HostLoads(c_Miami,4); d.ClientLoads(c_Miami,4,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.net->config={.015,.09,.08,.2,false};
    for (uint64_t k=900;k<940;++k) {
        MsgSceneDevice data{0,0,k,DeviceKind::StoryCompleted,true};
        d.clientWorld.deviceChanges.push_back(data);
        d.clientWorld.deviceChanges.push_back(data);
    }
    d.Step(6,false);
    REQUIRE(d.hostWorld.storyOrder.size()==40 && d.clientWorld.storyOrder.size()==40);
    d.client.Leave("reconnect",d.t); d.Step(1,false);
    d.clientWorld.storyOrder.clear(); d.clientWorld.devices.clear();
    d.client.Join(d.net->Open({0x0A000002,50004}),c_HostEp,d.t);
    REQUIRE(d.StepUntilSynced(6)); d.Step(5,false);
    CHECK(d.hostWorld.storyOrder==d.clientWorld.storyOrder);
    d.hostWorld.inScene=false;
    d.clientWorld.deviceChanges={{0,0,990,DeviceKind::StoryCompleted,true}};
    d.Step(.2,false);
    d.host.OnLocalSceneUnloaded(); d.client.OnLocalSceneUnloaded();
    d.Step(.3,false);
    d.hostWorld.devices.clear(); d.clientWorld.devices.clear();
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    REQUIRE(d.StepUntilSynced(6)); d.Step(5,false);
    CHECK(d.hostWorld.devices.empty() && d.clientWorld.devices.empty());
}

TEST(BodyDisguise_WaitsForStableRigAndSeparatesRebuilds) {
    BodyRig rig;
    OutfitWindow window;
    int a=1,b=2,c=3;
    CHECK(!rig.Ready(1.,1.,&a,&b,false));
    CHECK(!rig.Ready(1.9,1.,&a,&b,false));
    CHECK(!rig.Ready(2.,1.,&a,&c,false));
    CHECK(!rig.Ready(2.2,1.,&a,&c,false));
    CHECK(rig.Ready(2.4,1.,&a,&c,false));
    CHECK(!rig.Ready(2.5,1.,&a,&c,true));
    CHECK(!rig.Ready(3.,1.,&a,&c,false));
    CHECK(!rig.Ready(3.2,1.,&b,&c,false));
    CHECK(rig.Ready(3.6,1.,&b,&c,false));
    CHECK(!rig.Ready(4.,1.,nullptr,&c,false));
    window.Changed(5.);
    CHECK(!window.Ready(5.071) && !window.Ready(5.6) && window.Ready(5.7));
}

TEST(Story_ShareStageAndCompletionFromEitherPeer) {
    for(bool guest:{false,true}) {
        Duo d(2040+guest);
        d.HostLoads(c_Miami,3);
        d.ClientLoads(c_Miami,3,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        d.net->config={.1,.08,.04,.12,false};
        uint64_t k=130;
        for(auto kind:{DeviceKind::Story,DeviceKind::StoryStage,DeviceKind::StoryCompleted}) {
            MsgSceneDevice msg{0,0,++k,kind,true}, decoded;
            from.deviceChanges={msg,msg};
            d.Step(2,false);
            REQUIRE(to.devices.contains(k));
            CHECK(to.devices.at(k).kind==kind && to.deviceWrites[k]==1);
            msg.active=false;
            CHECK(!Decode(Encode(msg),decoded));
        }
        from.deviceChanges={{0,0,135,DeviceKind::StoryPrerequisite,true}};
        d.Step(.6,false);
        auto saved=d.host.CaptureSave();
        d.clientWorld.devices.clear();
        d.hostWorld.devices.clear();
        d.clientWorld.storyOrder.clear();
        d.hostWorld.storyOrder.clear();
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(3,false);
        for(auto* world:{&d.hostWorld,&d.clientWorld}) {
            const std::vector<uint64_t> expected{135,131,132,133};
            CHECK(world->storyOrder==expected);
            CHECK(world->devices.contains(131) && world->devices.contains(132));
            CHECK(world->devices.contains(133) && !world->devices.contains(134));
        }
    }
}

TEST(Security_CameraAndRecorderUseOppositeNativeFeedbackAndDispatchOnlyOnce) {
    using R=ProjectionResult;
    for (bool recorder:{false,true}) {
        CHECK(SecurityProjection(recorder,false,false,recorder)==R::Confirmed);
        CHECK(SecurityProjection(recorder,true,false,recorder)==R::Confirmed);
        CHECK(SecurityProjection(recorder,false,false,!recorder)==R::Dispatched);
        CHECK(SecurityProjection(recorder,true,false,!recorder)==R::AwaitingFeedback);
        CHECK(SecurityProjection(recorder,false,false,std::nullopt)==R::Dispatched);
        CHECK(SecurityProjection(recorder,true,false,std::nullopt)==R::Unobservable);
        CHECK(SecurityProjection(recorder,true,true,std::nullopt)==R::Confirmed);
    }
}

TEST(Security_DurableFactsSurviveViewGapsWithoutReplayingPulsesOrStaleMissions) {
    for (bool guest:{true,false}) {
        Duo d(2424+guest);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        auto& delayed=guest ? d.clientWorld : d.hostWorld;
        auto& sender=guest ? d.hostWorld : d.clientWorld;
        delayed.deviceView=0;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        sender.deviceChanges={{0,0,81,DeviceKind::Camera,true},{0,0,82,DeviceKind::Recorder,true},
            {0,0,83,DeviceKind::Crowd,true}};
        d.Step(1.,false);
        REQUIRE(delayed.pulses.size()==1);
        CHECK(delayed.deviceWrites[81]==0 && delayed.deviceWrites[82]==0);
        delayed.missingDevices.insert(82); delayed.pendingFeedback.insert(81);
        delayed.deviceView=7;
        d.Step(14,false);
        CHECK(delayed.projectionAttempts[81]==1+kDeviceFeedbackRetries && delayed.deviceWrites[81]==1);
        CHECK(delayed.deviceWrites[82]==0);
        delayed.missingDevices.clear(); d.Step(3,false);
        CHECK(delayed.deviceWrites[82]==1);
        delayed.pendingFeedback.clear();
        delayed.deviceView=9; d.Step(2,false);
        CHECK(delayed.deviceWrites[81]==1 && delayed.deviceWrites[82]==1 && delayed.pulses.size()==1);
        delayed.deviceView=0;
        sender.deviceChanges={{0,0,85,DeviceKind::Camera,true}}; d.Step(1,false);
        d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f);
        delayed.devices.clear(); delayed.deviceView=11;
        REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
        CHECK(delayed.devices.empty() && delayed.deviceWrites[85]==0 && delayed.pulses.size()==1);
    }
}

TEST(Recorder_ShareOnceBothWaysAndRestore) {
    for(bool guest:{false,true}) {
        Duo d(2030+guest);
        d.HostLoads(c_Miami,3);
        d.ClientLoads(c_Miami,3,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        d.net->config={.1,.08,.04,.12,false};
        MsgSceneDevice erased{0,0,71,DeviceKind::Recorder,true};
        MsgSceneDevice decoded;
        REQUIRE(Decode(Encode(erased),decoded));
        CHECK(decoded==erased && !decoded.Pulse());
        from.deviceChanges={{0,0,70,DeviceKind::Camera,true}};
        d.Step(2,false);
        REQUIRE(to.devices.contains(70));
        CHECK(!to.devices.contains(71));
        from.deviceChanges={erased,erased};
        d.Step(2,false);
        REQUIRE(to.devices.contains(71));
        CHECK(to.devices.at(71).active && to.devices.at(71).kind==DeviceKind::Recorder);
        CHECK(to.deviceWrites[71]==1 && !to.devices.contains(72));
        erased.active=false;
        CHECK(!Decode(Encode(erased),decoded));
        to.deviceChanges={erased};
        d.Step(.6,false);
        CHECK(to.deviceWrites[71]==1);
        auto saved=d.host.CaptureSave();
        REQUIRE(!saved.empty());
        d.clientWorld.devices.clear();
        d.hostWorld.devices.clear();
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(3,false);
        for(auto* world:{&d.hostWorld,&d.clientWorld}) {
            REQUIRE(world->devices.contains(71));
            CHECK(world->devices.at(71).active && world->devices.at(71).kind==DeviceKind::Recorder);
            CHECK(!world->devices.contains(72));
        }
    }
}

TEST(Recorder_RejoinAndNewMission) {
    Duo d(303);
    d.HostLoads(c_Miami,3);
    d.ClientLoads(c_Miami,3,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.clientWorld.deviceChanges={{0,0,88,DeviceKind::Recorder,true}};
    d.Step(.8);
    REQUIRE(d.hostWorld.devices.contains(88));
    d.client.Leave("reconnect",d.t);
    d.Step(.8);
    d.clientWorld.devices.clear();
    d.client.Join(d.net->Open({0x0A000002,50003}),c_HostEp,d.t);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    REQUIRE(d.clientWorld.devices.contains(88));
    CHECK(d.clientWorld.devices.at(88).kind==DeviceKind::Recorder);
    d.host.OnLocalSceneUnloaded();
    d.client.OnLocalSceneUnloaded();
    d.Step(.5);
    d.hostWorld.devices.clear();
    d.clientWorld.devices.clear();
    d.HostLoads(c_Paris,3);
    d.ClientLoads(c_Paris,3,0.f);
    REQUIRE(d.StepUntilSynced(5));
    d.Step(1);
    CHECK(d.clientWorld.devices.empty() && d.hostWorld.devices.empty());
}

TEST(Camera_BothDirectionsAndRestore) {
    for(bool guest:{false,true}) {
        Duo d(9130+guest); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        d.net->config={.1,.08,.04,.12,false};
        MsgSceneDevice broken{0,0,99,DeviceKind::Camera,true};
        REQUIRE(broken.Valid());
        from.deviceChanges={broken,broken};
        d.Step(2,false);
        REQUIRE(to.devices.contains(99));
        CHECK(to.devices.at(99).active && !to.devices.contains(100));
        broken.active=false;
        CHECK(!broken.Valid());
        to.deviceChanges={broken};
        d.Step(.5,false);
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        d.hostWorld.devices.clear(); d.clientWorld.devices.clear();
        REQUIRE(d.host.LoadSave(saved,true,true)); d.Step(3,false);
        REQUIRE(d.hostWorld.devices.contains(99) && d.clientWorld.devices.contains(99));
        CHECK(d.hostWorld.devices.at(99).active && d.clientWorld.devices.at(99).active);
    }
}

TEST(Session_DeviceRapidResetAndWireValidation) {
    MsgSceneDevice m {1,1,5,DeviceKind::Container,false,2,77,77}, decoded;
    CHECK(!Decode(Encode(m),decoded));
    m.second = 78;
    REQUIRE(Decode(Encode(m),decoded));
    CHECK(decoded == m);
    m.capacity = 1;
    CHECK(!Decode(Encode(m),decoded));
    m.kind = DeviceKind::VIP;
    CHECK(!Decode(Encode(m),decoded));
    Duo d(815);
    d.HostLoads(c_Paris,2);
    d.ClientLoads(c_Paris,2,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.clientWorld.deviceChanges = {{0,0,55,DeviceKind::Fire,true}, {0,0,55,DeviceKind::Fire,false}};
    d.Step(1);
    CHECK(!d.hostWorld.devices.at(55).active && !d.clientWorld.devices.at(55).active);
}

TEST(Session_ClosetTracksAndSirensNoReplay) {
    for (int latency : {50, 100, 150, 250}) {
        Duo d(1900+latency);
        d.HostLoads(c_Paris, 2);
        d.ClientLoads(c_Paris, 2, 0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        d.net->config = {latency/1000.,latency/1000.+0.025,0.08,0.18,false};
        for (int dir=0; dir<2; ++dir) {
            auto& src = dir ? d.hostWorld : d.clientWorld;
            auto& dst = dir ? d.clientWorld : d.hostWorld;
            const uint64_t k = 6100 + dir*10;
            src.deviceChanges = {{0,0,k,DeviceKind::Enter,true},{0,0,k,DeviceKind::Leave,true},
                {0,0,k,DeviceKind::Dump,true},{0,0,k,DeviceKind::Container,false,2,k+99},
                {0,0,k+1,DeviceKind::Siren,true},{0,0,k+1,DeviceKind::Siren,true},
                {0,0,k+2,DeviceKind::Crowd,true}};
            d.Step(4);
            REQUIRE(dst.pulses.size()==4);
            CHECK(dst.pulses[0].kind==DeviceKind::Enter && dst.pulses[1].kind==DeviceKind::Leave);
            CHECK(dst.pulses[2].kind==DeviceKind::Dump && dst.pulses[3].kind==DeviceKind::Crowd);
            CHECK(dst.pulses[2].key==k && dst.devices.at(k).first==k+99);
            CHECK(dst.deviceWrites[k+1]==1 && dst.devices.at(k+1).active);
            CHECK(src.pulses.empty());
            dst.pulses.clear();
        }
        d.clientWorld.deviceChanges={{0,0,6111,DeviceKind::Siren,false}};
        d.Step(4);
        CHECK(!d.hostWorld.devices.at(6111).active && d.hostWorld.devices.at(6101).active);
        d.net->config={};
        d.client.Leave("reconnect", d.t);
        d.Step(0.8);
        d.clientWorld.devices.clear();
        d.client.Join(d.net->Open({0x0A000002,50009}), c_HostEp, d.t);
        REQUIRE(d.StepUntilSynced(5));
        d.Step(1);
        CHECK(d.clientWorld.devices.at(6101).active && !d.clientWorld.devices.at(6111).active);
        CHECK(d.clientWorld.devices.at(6100).first==6199 && d.clientWorld.pulses.empty());
    }
}

TEST(Session_EvacuationKeepsRouteAcrossPlayers) {
    Duo d(1910);
    d.HostLoads(c_Paris,1);
    d.ClientLoads(c_Paris,1,0.f);
    const auto start=d.hostWorld.npcs.at(0x1000).xf.pos;
    d.hostWorld.player.pos=d.clientWorld.player.pos=start;
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.deviceChanges={{0,0,81,DeviceKind::VIP,true},{0,0,82,DeviceKind::Lockdown,true}};
    d.Step(1,false);
    d.hostWorld.player.pos=start+Vec3{150,0,0};
    d.net->config={0.10,0.125,0.08,0.18,false};
    const auto t0=d.t;
    float corner=100.f;
    d.onStep=[&](double now) {
        float dist=static_cast<float>((now-t0)*4.);
        auto& npc=d.hostWorld.npcs.at(0x1000);
        npc.xf.pos=start+Vec3{std::min(dist,8.f),0,std::clamp(dist-8.f,0.f,8.f)};
        corner=std::min(corner,Distance(d.clientWorld.npcs.at(0x1000).xf.pos,start+Vec3{8,0,0}));
    };
    d.Step(5,false);
    CHECK(d.host.Status().npcsOwnedByClient==0);
    CHECK_MSG(corner<0.35f,"corner missed by %.3f m",corner);
    CHECK(Distance(d.clientWorld.npcs.at(0x1000).xf.pos,start+Vec3{8,0,8})<.06f);
    d.onStep={};
    d.clientWorld.deviceChanges={{0,0,81,DeviceKind::VIP,false}};
    d.Step(2,false);
    CHECK(d.host.Status().npcsOwnedByClient==0);
    d.hostWorld.deviceChanges={{0,0,82,DeviceKind::Lockdown,false}};
    d.Step(3,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
}

TEST(Session_EvacuationRecoverClientCornerAfterDrop) {
    // The client owns a distant actor. During a turn force one whole sampling
    // interval off the wire, then check that the intervening vertex was recovered.
    SessionConfig cfg;
    cfg.npcInterval=0.1;
    cfg.npcFarRange=1000;
    cfg.adaptiveDelay=false;
    Duo d(2010,cfg,cfg);
    d.HostLoads(c_Paris,1);
    d.ClientLoads(c_Paris,1,0.f);
    const auto start=d.clientWorld.npcs.at(0x1000).xf.pos;
    d.clientWorld.player.pos=start;
    d.hostWorld.player.pos=start+Vec3{160,0,0};
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.Step(2,false);
    REQUIRE(d.host.Status().npcsOwnedByClient==1);
    d.clientWorld.deviceChanges={{0,0,85,DeviceKind::VIP,true}};
    d.Step(1,false);
    d.net->config={.25,.25,0,0,false};
    const auto t0=d.t;
    const auto vertex=start+Vec3{.8f,0,0};
    float nearest=100;
    const auto dropped=d.net->dropped;
    d.onStep=[&](double now) {
        const double elapsed=now-t0;
        // 100 ms brackets exactly one send regardless of tick phase.
        d.net->config.cut=elapsed>=.80 && elapsed<.90;
        auto pos=elapsed<.80 ? start : elapsed<.90 ? vertex : vertex+Vec3{0,0,.8f};
        d.clientWorld.npcs.at(0x1000).xf.pos=pos;
        if (elapsed>.60 && elapsed<.80) d.clientWorld.npcs.at(0x1000).xf.pos=start+Vec3{.1f,0,0};
        nearest=std::min(nearest,Distance(d.hostWorld.npcs.at(0x1000).xf.pos,vertex));
    };
    d.Step(2.5,false);
    REQUIRE(d.net->dropped>dropped);
    CHECK_MSG(nearest<.16f,"client turn missed by %.3f m",nearest);
    CHECK(Distance(d.hostWorld.npcs.at(0x1000).xf.pos,vertex+Vec3{0,0,.8f})<.02f);
}

TEST(Protocol_EvacuationWaypointsAndTrackValidation) {
    MsgSceneDevice pulse {1,0,7,DeviceKind::Dump,true}, parsed;
    REQUIRE(Decode(Encode(pulse),parsed));
    pulse.active=false;
    CHECK(!Decode(Encode(pulse),parsed));
    pulse.active=true;
    pulse.revision=15;
    CHECK(!Decode(Encode(pulse),parsed));
    MsgNpcSnapshot m, decoded;
    m.timeMs=15;
    for (uint16_t i=0; i<kMaxNpcsPerSnapshot; ++i) {
        NpcState s;
        s.flags=NpcFlag_Alive;
        s.id=200+i;
        s.xf.pos={float(i),2,3};
        s.routePrevious.pos=s.xf.pos+Vec3{-.932f,.04f,.735f};
        s.routePrevious.rot={0,1,0,0};
        s.routeGapMs=135;
        m.npcs.push_back(s);
    }
    auto bytes=Encode(m);
    REQUIRE(bytes.size()<=kMaxMessageSize);
    REQUIRE(Decode(bytes,decoded));
    REQUIRE(decoded.npcs.size()==kMaxNpcsPerSnapshot);
    for (size_t i=0;i<m.npcs.size();++i) {
        CHECK(decoded.npcs[i].routeGapMs==135 && decoded.npcs[i].flags==NpcFlag_Alive);
        CHECK(Distance(decoded.npcs[i].routePrevious.pos,m.npcs[i].routePrevious.pos)<.009f);
        CHECK(AngleBetween(decoded.npcs[i].routePrevious.rot,m.npcs[i].routePrevious.rot)<.005f);
    }
    bytes.pop_back();
    CHECK(!Decode(bytes,decoded));
    m.npcs.front().routePrevious.pos.x=5000;
    REQUIRE(Decode(Encode(m),decoded));
    CHECK(!decoded.npcs.front().routeGapMs);
}

TEST(Session_CrowdGroupsAndShelterAuthority) {
    for (int ms : {50,100,150,250}) {
        Duo d(2320+ms);
        d.HostLoads(c_Paris,2);
        d.ClientLoads(c_Paris,2,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        d.net->config={ms/1000.,ms/1000.+.025,.08,.18,false};
        d.hostWorld.deviceChanges={{0,0,31,DeviceKind::EvacNode,true},{0,0,32,DeviceKind::EvacNode,true},
            {0,0,87,DeviceKind::VIP,true},{0,0,99,DeviceKind::Refuge,true,0,31}};
        d.clientWorld.deviceChanges={{0,0,10,DeviceKind::CrowdGroup,true},{0,0,10,DeviceKind::CrowdGroup,true},
            {0,0,31,DeviceKind::EvacNode,false},{0,0,99,DeviceKind::Refuge,true,0,32}};
        d.Step(4);
        for (auto* w : {&d.hostWorld,&d.clientWorld}) {
            REQUIRE(w->devices.contains(10) && w->devices.contains(99));
            CHECK(w->deviceWrites[10]==1 && !w->devices.contains(11));
            CHECK(w->devices.at(31).active && w->devices.at(99).first==31);
        }
        d.hostWorld.deviceChanges={{0,0,11,DeviceKind::CrowdGroup,true},{0,0,31,DeviceKind::EvacNode,false},
            {0,0,99,DeviceKind::Refuge,true,0,32}};
        d.Step(4);
        CHECK(!d.clientWorld.devices.at(31).active && d.clientWorld.devices.at(99).first==32);
        d.net->config={};
        d.client.Leave("rejoin",d.t);
        d.Step(.8);
        d.clientWorld.devices.clear();
        d.client.Join(d.net->Open({0x0A000002,50012}),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(4));
        d.Step(1);
        CHECK(d.clientWorld.devices.at(99).first==32 && d.clientWorld.devices.at(11).active);
        d.hostWorld.deviceChanges={{0,0,99,DeviceKind::Refuge,false},{0,0,87,DeviceKind::VIP,false}};
        d.Step(1);
        CHECK(!d.clientWorld.devices.at(99).active && !d.clientWorld.devices.at(99).first);
    }
}

TEST(Session_HostTakesEvacuationTeamOnly) {
    Duo d(2401);
    d.HostLoads(c_Paris,2);
    d.ClientLoads(c_Paris,2,0.f);
    d.hostWorld.player.pos={300,0,0};
    // Both circular paths start within 25 m of this midpoint during the handshake.
    d.clientWorld.player.pos={26,0,0};
    for (auto* w : {&d.hostWorld,&d.clientWorld}) w->npcs.at(0x1000).evacuationActor=true;
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.Step(3,false);
    REQUIRE(d.host.Status().npcsOwnedByClient==2);
    d.clientWorld.deviceChanges={{0,0,55,DeviceKind::CrowdGroup,true}};
    d.Step(2,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
    CHECK(d.clientWorld.puppets.contains(0x1000));
    CHECK(d.hostWorld.puppets.contains(0x1001));
    d.Step(61,false);
    CHECK(d.host.Status().npcsOwnedByClient==2);
}

TEST(Protocol_RejectMalformedRefuges) {
    MsgSceneDevice d{2,1,99,DeviceKind::Refuge,true,0,31}, decoded;
    REQUIRE(Decode(Encode(d),decoded));
    CHECK(d==decoded);
    d.second=32;
    CHECK(!Decode(Encode(d),decoded));
    d.second=0; d.first=99;
    CHECK(!Decode(Encode(d),decoded));
    d.first=0;
    CHECK(!Decode(Encode(d),decoded));
    d.active=false;
    CHECK(Decode(Encode(d),decoded));
    d.kind=DeviceKind::CrowdGroup;
    CHECK(!Decode(Encode(d),decoded));
}

TEST(Outfit_VisualUsesSelectedHeroAndRestoresCarrier) {
    struct Resource { uint64_t id; uint64_t GetID() const {return id;} };
    struct Slot {Resource m_Outfit;};
    struct SlotRef {Slot* m_pInterfaceRef;};
    struct Type {std::vector<SlotRef> m_aVariations;};
    struct TypeRef {Type* m_pInterfaceRef;};
    struct Set {std::vector<TypeRef> m_aCharacters;};
    struct SetRef {Set* m_pInterfaceRef;};
    struct Kit {std::vector<SetRef> m_aCharSets;};
    Slot npc{{12}}, first{{27}}, suit{{47}}, invalid{{UINT64_MAX}};
    Type base{{{&npc}}}, hero{{{&first},{&suit}}};
    Set set{{{&base},{nullptr},{&hero}}};
    Kit kit{{{&set}}};
    auto* carrier=OutfitSlot(&kit,0,0,0,false);
    auto* visual=OutfitSlot(&kit,0,2,1,true);
    REQUIRE(carrier==&npc && visual==&suit);
    int calls=0;
    CHECK(EquipVisual(carrier,visual,[&]{++calls; CHECK(npc.m_Outfit.id==47);}));
    CHECK(calls==1 && npc.m_Outfit.id==12 && suit.m_Outfit.id==47);
    CHECK(!EquipVisual(carrier,&invalid,[&]{++calls; CHECK(npc.m_Outfit.id==12);}));
    CHECK(calls==2 && npc.m_Outfit.id==12);
    CHECK(OutfitSlot(&kit,0,2,255,true)==&first);
    CHECK(!OutfitSlot(&kit,0,2,-1,true) && !OutfitSlot(&kit,9,2,0,true));
    CHECK(!OutfitSlot(&kit,0,1,0,true) && !OutfitSlot(&kit,0,5,0,true));
}

TEST(NpcDecision_OnlyMatchingEndsAndConfirmedCover) {
    NpcActivity a;
    CHECK(!a.Apply(NpcTask::Cover,0,false,{},1));
    CHECK(a.Apply(NpcTask::Approach,13,false,{},1));
    CHECK(a.Apply(NpcTask::Acting,13,false,{},2));
    CHECK(!a.Apply(NpcTask::Approach,13,false,{},3));
    CHECK(a.Apply(NpcTask::Cover,22,false,{},4));
    CHECK(!a.Apply(NpcTask::Acting,13,true,{},5));
    CHECK(!a.Apply(NpcTask::Investigate,33,false,{},6));
    CHECK(a.Apply(NpcTask::Cover,24,false,{},7));
    CHECK(!a.Apply(NpcTask::Cover,22,true,{},8));
    CHECK(a.action.object==24);
    CHECK(!a.Expired({1,0,0},9));
    CHECK(a.Expired({3,0,0},9));
    CHECK(a.Expired({},40));
    CHECK(a.Apply(NpcTask::Cover,24,true,{},10));
    CHECK(!a.action.Active());
}

TEST(NpcDecision_WireBounds) {
    MsgNpcDecisions m {1,22}, out;
    for (size_t i=1;i<=MsgNpcDecisions::Limit;++i)
        m.entries.push_back({i,4,{NpcTask::Cover,0x1234567812345678ull,8},{}});
    auto bytes=Encode(m);
    CHECK(bytes.size()+32<kMaxPacketSize);
    REQUIRE(Decode(bytes,out));
    CHECK(out.entries.size()==MsgNpcDecisions::Limit);
    CHECK(out.entries.back().generation==4);
    CHECK(out.entries.front().action==m.entries.front().action);
    bytes.pop_back();
    CHECK(!Decode(bytes,out));
    bytes[8]=255;
    CHECK(!Decode(bytes,out));
    m.entries[0].id=2;
    CHECK(!Decode(Encode(m),out));
    m.entries[0].id=1;
    m.entries[0].action.object=0;
    CHECK(!Decode(Encode(m),out));
    m.entries[0].action={NpcTask::None,7,3};
    CHECK(!Decode(Encode(m),out));
    m.entries[0].action={NpcTask::Count,7,3};
    CHECK(!Decode(Encode(m),out));
    m.entries[0].action={NpcTask::None,0,9};
    CHECK(!Decode(Encode(m),out));
    m.entries[0].action={};
    CHECK(Decode(Encode(m),out));
}

TEST(Decisions_ReturningObserverProjectsLatestOwnerActionBeforePeriodicRefresh) {
    for (const auto& scene:{c_Sapienza,c_Paris}) for (bool guest:{true,false}) {
        constexpr uint64_t id=0x1001;
        Duo d(2929+guest);
        d.HostLoads(scene,3); d.ClientLoads(scene,3,0.f);
        auto& owner=guest?d.clientWorld:d.hostWorld;
        auto& observer=guest?d.hostWorld:d.clientWorld;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        owner.speakers.push_back(id);
        d.Step(1.,false);
        REQUIRE(observer.puppets.contains(id));
        auto replacement=observer.npcs.at(id);
        observer.npcs.erase(id);
        owner.npcs.at(id).action={NpcTask::Approach,551};
        d.Step(.35,false);
        owner.npcs.at(id).action={NpcTask::Dialogue,552};
        d.Step(.35,false);
        CHECK(!observer.decisions.contains(id));
        replacement.localInstance=29;
        observer.npcs.emplace(id,replacement);
        d.Step(.25,false);
        REQUIRE(observer.decisions.contains(id));
        CHECK(observer.decisions.at(id)==owner.npcs.at(id).action);
        const int before=observer.decisionChanges;
        ++observer.npcs.at(id).localInstance;
        observer.decisions.erase(id); // new native allocation
        d.Step(.25,false);
        REQUIRE(observer.decisions.contains(id));
        CHECK(observer.decisionChanges==before+1);
        CHECK(observer.decisions.at(id)==owner.npcs.at(id).action);
        d.Step(.25,false);
        CHECK(observer.decisionChanges==before+1);
        observer.npcs.erase(id);
        d.Step(.25,false);
        owner.npcs.at(id).action={};
        d.Step(.35,false);
        observer.npcs.emplace(id,replacement);
        const int cancelled=observer.decisionChanges;
        d.Step(.25,false);
        CHECK(!observer.decisions.contains(id) && observer.decisionChanges==cancelled);
    }
}

TEST(Decisions_PendingActionCannotCrossMissionOrReviveACompletedContact) {
    constexpr uint64_t id=0x1001;
    Duo d(2920);
    d.HostLoads(c_Sapienza,3); d.ClientLoads(c_Sapienza,3,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    auto npc=d.clientWorld.npcs.at(id);
    d.clientWorld.npcs.erase(id);
    d.hostWorld.npcs.at(id).action={NpcTask::Cover,991};
    d.Step(.35,false);
    npc.flags|=NpcFlag_Pacified;
    d.clientWorld.npcs.emplace(id,npc);
    d.Step(.25,false);
    CHECK(!d.clientWorld.decisions.contains(id));
    d.clientWorld.npcs.at(id).flags=NpcFlag_Alive;
    d.Step(.25,false);
    CHECK(!d.clientWorld.decisions.contains(id));

    d.clientWorld.npcs.erase(id);
    d.hostWorld.npcs.at(id).action={NpcTask::Approach,992};
    d.Step(.35,false);
    d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f);
    REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    CHECK(!d.clientWorld.decisions.contains(id));
}

TEST(Session_IndependentNpcDecisionsLossAndCleanup) {
    Duo d(2401);
    d.HostLoads(c_Paris,130);
    d.ClientLoads(c_Paris,130,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.net->config={0.10,0.125,0.08,0.18,false};
    for (auto& [id,n] : d.hostWorld.npcs) n.action={id%2?NpcTask::Approach:NpcTask::Cover,id+900};
    d.Step(4,false);
    REQUIRE(d.clientWorld.decisions.size()==130);
    for (const auto& [id,n] : d.hostWorld.npcs) CHECK(d.clientWorld.decisions.at(id)==n.action);
    CHECK(d.clientWorld.decisionChanges==130);
    d.hostWorld.npcs.at(0x1000).action={NpcTask::Cover,77};
    d.hostWorld.npcs.at(0x1001).action.task=NpcTask::Acting;
    d.hostWorld.npcs.at(0x1002).flags|=NpcFlag_Pacified;
    d.hostWorld.npcs.erase(0x1003);
    d.hostWorld.npcs.at(0x1004).action={};
    d.Step(3,false);
    REQUIRE(d.clientWorld.decisions.size()==127);
    CHECK(d.clientWorld.decisions.at(0x1000).object==77);
    CHECK(d.clientWorld.decisions.at(0x1001).task==NpcTask::Acting);
    CHECK(!d.clientWorld.decisions.contains(0x1002));
    CHECK(!d.clientWorld.decisions.contains(0x1003));
    CHECK(!d.clientWorld.decisions.contains(0x1004));
    d.ClientLoads(c_Miami,2,0.f);
    d.Step(0.5,false);
    CHECK(d.clientWorld.decisions.empty());
}

TEST(Session_CoverOwnershipAndSecondPlayerContact) {
    Duo d(2402);
    d.HostLoads(c_Paris,1);
    d.ClientLoads(c_Paris,1,0.f);
    const auto start=d.hostWorld.npcs.at(0x1000).xf.pos;
    d.hostWorld.player.pos=d.clientWorld.player.pos=start;
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.npcs.at(0x1000).action={NpcTask::Cover,515};
    d.Step(1,false);
    d.hostWorld.player.pos=start+Vec3{120,0,0};
    d.Step(3,false);
    CHECK(d.host.Status().npcsOwnedByClient==0);
    REQUIRE(d.clientWorld.decisions.contains(0x1000));
    d.clientWorld.alerts={{0x1000,8}};
    d.Step(1,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
    CHECK(d.clientWorld.decisions.empty());
    d.clientWorld.npcs.at(0x1000).action={NpcTask::Investigate,818};
    d.Step(1,false);
    REQUIRE(d.hostWorld.decisions.contains(0x1000));
    CHECK(d.hostWorld.decisions.at(0x1000).object==818);
    CHECK(d.hostWorld.decisions.at(0x1000).tension==8);
    d.clientWorld.alerts.clear();
    d.hostWorld.player.pos=start;
    d.Step(5,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
    d.clientWorld.npcs.at(0x1000).action={};
    d.Step(2,false);
    CHECK(d.hostWorld.decisions.empty());
    CHECK(d.host.Status().npcsOwnedByClient==0);
}

TEST(Session_DecisionTransitionsUnderLatency) {
    for (int ms : {50,100,150,250}) {
        Duo d(2500+ms);
        d.HostLoads(c_Paris,2);
        d.ClientLoads(c_Paris,2,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        d.Step(0.5,false);
        d.net->config={ms/1000.,ms/1000.+.025,.08,.18,false};
        auto& guard=d.hostWorld.npcs.at(0x1000);
        d.hostWorld.npcs.at(0x1001).action={NpcTask::Investigate,888};
        for (uint64_t key=10;key<=19;++key) {
            guard.action={NpcTask::Cover,key};
            guard.xf.pos={float(key),2.f,1.f};
            d.Step(.16,false);
        }
        d.Step(4,false);
        REQUIRE(d.clientWorld.decisions.size()==2);
        CHECK(d.clientWorld.decisions.at(0x1000).object==19);
        CHECK(d.clientWorld.decisions.at(0x1001).object==888);
        CHECK(Distance(guard.xf.pos,d.clientWorld.npcs.at(0x1000).xf.pos)<.05f);
        CHECK(d.clientWorld.decisionChanges==11);
        guard.action={};
        d.Step(3,false);
        CHECK(!d.clientWorld.decisions.contains(0x1000));
        CHECK(d.clientWorld.decisions.contains(0x1001));
    }
}

TEST(Session_DecisionsBeyondFastAlertPages) {
    Duo d(2403);
    d.HostLoads(c_Paris,320);
    d.ClientLoads(c_Paris,320,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    for (const auto& [id,n] : d.hostWorld.npcs)
        d.hostWorld.alerts.push_back({id,static_cast<uint8_t>(id==0x113f ? 8 : 4)});
    d.Step(3,false);
    REQUIRE(d.clientWorld.decisions.size()==320);
    REQUIRE(d.clientWorld.peerAlerts.size()==320);
    CHECK(d.clientWorld.peerAlerts[0].tension==8);
    CHECK(d.clientWorld.peerAlerts[0].id==0x113f);
    CHECK(d.clientWorld.decisions.at(0x113e).tension==4);
    d.hostWorld.alerts.clear();
    d.Step(2,false);
    CHECK(d.clientWorld.decisions.empty());
    CHECK(d.clientWorld.peerAlerts.empty());
}

TEST(Session_CoverPoseWinsLimitedSkeletonBudget) {
    SessionConfig cfg;
    cfg.npcPoseMax=1;
    Duo d(2404,cfg,cfg);
    d.HostLoads(c_Paris,2);
    d.ClientLoads(c_Paris,2,0.f);
    d.hostWorld.player.pos=d.clientWorld.player.pos={0,0,0};
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    Pose pose;
    pose.rotations.assign(5,Quat{0,0,0,1});
    pose.rotations[2]=Quat{0,0.7071f,0,0.7071f};
    d.hostWorld.npcPoses[0x1001]=pose;
    d.hostWorld.npcs.at(0x1001).action={NpcTask::Cover,990};
    d.Step(2,false);
    REQUIRE(d.hostWorld.watchedNpcs.size()==1);
    CHECK(d.hostWorld.watchedNpcs.front()==0x1001);
    REQUIRE(d.clientWorld.shownNpcPoses.contains(0x1001));
    CHECK(std::fabs(d.clientWorld.shownNpcPoses.at(0x1001).rotations[2].y-0.7071f)<0.01f);
    d.hostWorld.npcs.at(0x1001).action={};
    d.Step(1,false);
    REQUIRE(d.hostWorld.watchedNpcs.size()==1);
    CHECK(d.hostWorld.watchedNpcs.front()==0x1000);
}

TEST(Session_CheckpointRolesSceneValidationAndJournal) {
    Duo d(2501);
    d.HostLoads(c_Paris,3);
    d.ClientLoads(c_Paris,3,0.f);
    d.hostWorld.player.pos={13,4,2};
    d.clientWorld.player.pos={-7,3,1};
    d.clientWorld.player.rot={0,0,.70710678f,.70710678f};
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.clientWorld.deviceChanges={{0,0,0x22,DeviceKind::Intel,true}};
    d.hostWorld.deviceChanges={{0,0,0x23,DeviceKind::Container,false,2,0x1000}};
    d.hostWorld.itemChanges={{0x1000,ItemFlag_Body | ItemFlag_BodyHidden,{}},{55,ItemFlag_Taken,{}}};
    d.hostWorld.npcs.at(0x1000).flags=0;
    d.Step(3,false);
    auto bytes=d.host.CaptureSave();
    REQUIRE(!bytes.empty());
    CHECK(d.client.CaptureSave().empty());
    CHECK(!d.client.LoadSave(bytes,true,true));
    auto bad=bytes;
    bad.back()^=0x1;
    CHECK(!d.host.LoadSave(bad,true));
    bad.resize(bad.size()/2);
    CHECK(!d.host.LoadSave(bad,true));
    d.HostLoads(c_Miami,3);
    CHECK(!d.host.LoadSave(bytes,true,true));
    d.HostLoads(c_Paris,3);
    d.ClientLoads(c_Paris,3,0.f);
    d.hostWorld.player.pos={77,0,0};
    d.clientWorld.player.pos={66,0,0};
    d.clientWorld.devices.clear();
    d.clientWorld.peerItems.clear();
    d.clientWorld.readyForRestore=false;
    CHECK(!d.host.LoadSave(bytes,true));
    d.hostWorld.player.pos={13.2f,4,2};
    REQUIRE(d.host.LoadSave(bytes,false));
    CHECK(!d.hostWorld.restored);
    REQUIRE(d.host.LoadSave(bytes,true));
    d.Step(1,false);
    CHECK(!d.clientWorld.restored);
    d.clientWorld.readyForRestore=true;
    d.Step(3,false);
    CHECK(d.hostWorld.restored==1);
    CHECK(d.clientWorld.restored==1);
    CHECK(Distance(d.hostWorld.player.pos,{13,4,2})<.01f);
    CHECK(Distance(d.clientWorld.player.pos,{-7,3,1})<.01f);
    CHECK(std::fabs(d.clientWorld.player.rot.z-.70710678f)<.001f);
    REQUIRE(d.clientWorld.devices.contains(0x22));
    CHECK(d.clientWorld.devices.at(0x22).active);
    REQUIRE(d.clientWorld.devices.contains(0x23));
    CHECK(d.clientWorld.devices.at(0x23).first==0x1000);
    CHECK(!d.clientWorld.npcs.at(0x1000).Alive());
    CHECK(std::any_of(d.clientWorld.peerItems.begin(),d.clientWorld.peerItems.end(),[](auto& i){return i.id==55 && i.Taken();}));
}

TEST(Session_FinishAfterPacifyEitherPlayer) {
    for (bool client : {false,true}) {
        Duo d(2502+client);
        d.HostLoads(c_Paris,2);
        d.ClientLoads(c_Paris,2,0.f);
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& owner=client?d.clientWorld:d.hostWorld;
        auto& peer=client?d.hostWorld:d.clientWorld;
        peer.npcs.at(0x1000).flags=NpcFlag_Alive|NpcFlag_Pacified;
        d.Step(1,false);
        REQUIRE(owner.npcs.at(0x1000).flags & NpcFlag_Pacified);
        d.net->config={.1,.16,.08,.18,false};
        owner.npcs.at(0x1000).flags=0;
        d.Step(5,false);
        CHECK(!peer.npcs.at(0x1000).Alive());
        CHECK(peer.killCalls[0x1000]==1);
        CHECK(peer.npcs.at(0x1001).Alive());
    }
}

TEST(Story_SpeakerObservationUpgradesOnlyForAParticipatingPlayer) {
    SpeakingRole speaker;
    CHECK(!speaker.Observe(10,1.,12.,false));
    CHECK(speaker.Observe(10,2.,12.,true));
    CHECK(!speaker.Observe(20,3.,90.,false));
    CHECK(speaker.key==10 && speaker.until==14.);
    CHECK(!speaker.Observe(10,5.,12.,false));
    CHECK(!speaker.Observe(10,6.,12.,true));
    CHECK(speaker.Observe(20,7.,15.,true));
    CHECK(!speaker.Observe(30,24.,12.,false));
    CHECK(speaker.key==30 && !speaker.participant);
}

TEST(Story_AmbientLineCannotStealASpeakerButANativeInteractionCan) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(2727);
        d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        d.hostWorld.player.pos=d.clientWorld.player.pos=FakeWorld::Center(0x1000);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
        REQUIRE(d.clientWorld.puppets.contains(0x1000));
        d.clientWorld.npcs.at(0x1000).action={NpcTask::Dialogue,17};
        d.Step(7.,false);
        CHECK(d.clientWorld.puppets.contains(0x1000));
        CHECK(!d.hostWorld.puppets.contains(0x1000));
        d.clientWorld.speakers={0x1000};
        d.Step(2.,false);
        CHECK(d.hostWorld.puppets.contains(0x1000));
        CHECK(!d.clientWorld.puppets.contains(0x1000));
        d.hostWorld.npcs.at(0x1000).action={NpcTask::Dialogue,17};
        d.Step(8.,false);
        CHECK(d.hostWorld.puppets.contains(0x1000));
    }
}

TEST(Session_DistantSpeakerKeepsPoseAndOwnershipAcrossLines) {
    Duo d(2625);
    d.HostLoads(c_Paris,1);
    d.ClientLoads(c_Paris,1,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.player.pos={54,0,0};
    d.clientWorld.player.pos={0,0,0};
    auto& npc=d.clientWorld.npcs.at(0x1000);
    npc.xf.pos={2,0,0};
    npc.action={NpcTask::Dialogue,812};
    d.Step(8,false);
    REQUIRE(d.hostWorld.decisions.contains(0x1000));
    CHECK(d.hostWorld.decisions.at(0x1000).task==NpcTask::Dialogue);
    const auto& watched=d.clientWorld.watchedNpcs;
    CHECK(std::find(watched.begin(),watched.end(),0x1000)!=watched.end());
    CHECK(Distance(d.hostWorld.npcs.at(0x1000).xf.pos,npc.xf.pos)<.1f);
}

TEST(Session_SpeakerTakesPrecedenceOverOrdinaryPatrol) {
    Duo d(2504);
    d.HostLoads(c_Paris,1);
    d.ClientLoads(c_Paris,1,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.Step(.6,false);
    d.clientWorld.speakers={0x1000};
    d.Step(1,false);
    REQUIRE(d.host.Status().npcsOwnedByClient==1);
    auto& npc=d.clientWorld.npcs.at(0x1000);
    npc.action={NpcTask::Dialogue,812};
    npc.xf.pos={8,1,0};
    d.Step(7,false);
    REQUIRE(d.hostWorld.decisions.contains(0x1000));
    CHECK(d.hostWorld.decisions.at(0x1000).task==NpcTask::Dialogue);
    CHECK(Distance(d.hostWorld.npcs.at(0x1000).xf.pos,npc.xf.pos)<.05f);
    npc.action={};
    d.Step(2,false);
    CHECK(!d.hostWorld.decisions.contains(0x1000));
}

TEST(Session_DepositFinalPoseBeforeHide) {
    Duo d(2505);
    d.HostLoads(c_Paris,2);
    d.ClientLoads(c_Paris,2,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.net->config={.12,.15,.08,.18,false};
    auto& v=d.clientWorld.victim;
    v.id=0x1000; v.flags=MsgVictimPose::Dragging|MsgVictimPose::Dumping;
    v.xf.pos={4,5,1}; v.pose.rotations.resize(128);
    d.Step(.8,false);
    d.clientWorld.itemChanges={{0x1000,ItemFlag_Body | ItemFlag_BodyHidden,v.xf}};
    d.clientWorld.deviceChanges={{0,0,200,DeviceKind::Container,false,2,0x1000}};
    d.Step(.2,false);
    v={};
    d.Step(3,false);
    REQUIRE(d.hostWorld.deposits.contains(0x1000));
    CHECK(d.hostWorld.deposits.at(0x1000).body.pose.rotations.size()==128);
    CHECK(d.hostWorld.devices.at(200).first==0x1000);
    CHECK(d.hostWorld.remoteVictim.id==0);
    const auto bytes=d.host.CaptureSave();
    REQUIRE(d.host.LoadSave(bytes,false));
}

TEST(AvatarVisual_IdentityAndTransformTravelTogetherWithoutPlayerState) {
    Duo d(2810);
    d.HostLoads(c_Miami,1); d.ClientLoads(c_Miami,1,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    auto& v=d.hostWorld.localVisual;
    v.heldKey=56; v.heldRepository="fa0346ce-1204-464b-9e91-fb6a0ccaa534";
    v.heldLocal.pos={.3f,-.55f,1.f}; d.Step(.4,false);
    CHECK(d.clientWorld.peerVisual.heldRepository==v.heldRepository);
    CHECK(Distance(d.clientWorld.peerVisual.heldLocal.pos,v.heldLocal.pos)<.01f);
    v.heldRepository[0]='b'; v.heldKey=27; v.heldLocal.pos.z=.8f;
    d.Step(.4,false);
    CHECK(d.clientWorld.peerVisual.heldRepository==v.heldRepository);
    CHECK(d.clientWorld.peerVisual.heldKey==27);
    CHECK(Distance(d.clientWorld.peerVisual.heldLocal.pos,v.heldLocal.pos)<.01f);
    v={}; d.Step(.35,false);
    CHECK(!d.clientWorld.peerVisual.heldKey && d.clientWorld.peerVisual.heldRepository.empty());
}
TEST(AvatarVisual_RejectsFarawayPropAndClearsOnHolster) {
    MsgAvatarState a,b;
    a.heldKey=55; a.heldLocal.pos={.2f,.15f,.8f};
    CHECK(!Decode(Encode(a),b));
    a.heldRepository="fa0346ce-1204-464b-9e91-fb6a0ccaa534";
    a.heldLocal.rot={0,.70710678f,0,.70710678f};
    REQUIRE(Decode(Encode(a),b));
    CHECK(b.heldKey==55 && b.heldRepository==a.heldRepository);
    CHECK(std::fabs(b.heldLocal.rot.y-.70710678f)<.001f);
    a.heldLocal.pos={42,0,0};
    CHECK(!Decode(Encode(a),b));
    a.heldKey=0;
    CHECK(Decode(Encode(a),b));
    CHECK(!b.heldKey && b.heldRepository.empty());
}

TEST(Load_OnlyObservedNullReadsInMatchingPhase) {
    unsigned char a[]={0x41,0x0f,0xb6,0x86,0x78,0x11,0,0,0x24,3,0x3c,3,0xf,0x85,0xc2,3,0,0};
    unsigned char b[]={0x0f,0xb7,0x53,0x62,0x66,0x85,0xd2,0x0f,0x84,0xcf,0,0,0,0x48,0x8b,0xce};
    CHECK(MissingLoadRecord(7,0x306e4e,0x1178,0,12,a)==LoadRead::EmptyActor);
    CHECK(MissingLoadRecord(5,0x13009e1,0x62,7,0,b)==LoadRead::EmptyEntry);
    CHECK(MissingLoadRecord(10,0x306e4e,0x1178,0,12,a)==LoadRead::None);
    CHECK(MissingLoadRecord(7,0x306e4e,0x1178,1,12,a)==LoadRead::None);
    CHECK(MissingLoadRecord(5,0x13009e1,0x62,7,1,b)==LoadRead::None);
    CHECK(MissingLoadRecord(5,0x13009e1,0x63,7,0,b)==LoadRead::None);
    b[3]=0; CHECK(MissingLoadRecord(5,0x13009e1,0x62,7,0,b)==LoadRead::None);
}

TEST(Load_AlternatingLateJoinAndRepeatRestart) {
    Duo d(2612);
    d.Start(); d.Step(.6,false);
    for (int i=0;i<6;i++) {
        if (i%2) d.HostLoads(c_Paris,5); else d.ClientLoads(c_Paris,5,0.f);
        d.Step(.9,false);
        CHECK(!d.host.Synced() && !d.client.Synced());
        CHECK(d.hostWorld.puppets.empty() && d.clientWorld.puppets.empty());
        if (i%2) d.ClientLoads(c_Paris,5,0.f); else d.HostLoads(c_Paris,5);
        REQUIRE(d.StepUntilSynced(4)); d.Step(.8,false);
        d.host.OnLocalSceneUnloaded(); d.hostWorld.inScene=false;
        d.Step(.4,false);
        d.client.OnLocalSceneUnloaded(); d.clientWorld.inScene=false;
        d.Step(.5,false);
        CHECK(d.hostWorld.puppets.empty() && d.clientWorld.puppets.empty());
        CHECK(!d.hostWorld.guard && !d.clientWorld.guard);
    }
}

TEST(Exchange_NativeClothActionBothDirectionsAndSave) {
    for (bool clientFirst : {false,true}) {
        Duo d(2700+clientFirst);
        d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
        auto& first=clientFirst?d.clientWorld:d.hostWorld;
        auto& second=clientFirst?d.hostWorld:d.clientWorld;
        const OutfitDesc a{"outfit-a",2,4}, b{"outfit-b",1,2}, c{"outfit-c",0,3};
        first.outfit=a; second.outfit=c;
        first.player.pos={1,1,0}; second.player.pos={7,1,0};
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
        first.outfit=b; d.Step(.7,false);
        CHECK(first.nativeSpawns==0 && second.nativeSpawns==1);
        REQUIRE(second.bundles.size()==1);
        CHECK(second.bundles.begin()->second.outfit==a);
        CHECK(second.outfit==c);
        const auto saved=d.host.CaptureSave();
        REQUIRE(d.host.LoadSave(saved,false));
        second.player.pos={1,1,0}; d.Step(.5,false);
        CHECK(second.outfit==c);
        second.outfit={"outfit-a",2,0}; // engine selected the hero variant
        d.Step(.8,false);
        CHECK(first.outfit==b && first.nativeRetirements==1);
        REQUIRE(first.bundles.size()==1);
        CHECK(first.bundles.begin()->second.outfit==c);
        CHECK(first.nativeSpawns==1);
        CHECK(second.nativeSpawns==1);
        // The host may have walked to the client while trying the swap.
        if (clientFirst) CHECK(!d.host.LoadSave(saved,false));
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(2,false);
        CHECK(d.host.Status().synced);
        CHECK((clientFirst?d.client:d.host).Status().suitTitle==a.repositoryId);
    }
}
TEST(Exchange_UnrelatedChangeDoesNotConsumeRemoteClothing) {
    Duo d(2702);
    d.HostLoads(c_Paris,0); d.ClientLoads(c_Paris,0,0.f);
    d.hostWorld.outfit={"kit-a",3,5}; d.clientWorld.outfit={"kit-b",1,4};
    d.clientWorld.player.pos={5,0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
    d.hostWorld.outfit={"kit-c",0,2}; d.Step(.6,false);
    d.clientWorld.outfit={"kit-a",3,5}; d.Step(1,false);
    CHECK(d.hostWorld.nativeRetirements==0);
    CHECK(d.hostWorld.bundles.size()==2);
}
TEST(Exchange_MarkerRequiresLiveNativeAction) {
    Duo d(2703);
    d.HostLoads(c_Paris,0); d.ClientLoads(c_Paris,0,0.f);
    d.hostWorld.outfit={"kit-a",3,5}; d.clientWorld.outfit={"kit-b",1,4};
    d.clientWorld.player.pos={5,0,0};
    d.clientWorld.actionsReady=false;
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
    d.hostWorld.outfit={"kit-c",0,2}; d.Step(.6,false);
    REQUIRE(d.clientWorld.bundles.size()==1);
    CHECK(d.client.Status().suitTitle.empty());
    d.clientWorld.actionsReady=true; d.Step(.4,false);
    CHECK(d.client.Status().suitTitle=="kit-a");
    d.clientWorld.actionsReady=false; d.Step(.4,false);
    CHECK(d.client.Status().suitTitle.empty());
}
TEST(Load_RestoreOnlySkipsVerifiedEmptyEntry) {
    unsigned char block[sizeof(kRestoreBlock)];
    std::memcpy(block,kRestoreBlock,sizeof(block));
    auto match=[&](int phase,uintptr_t rva,uintptr_t addr,uintptr_t object,uintptr_t arg,uintptr_t idx) {
        return MissingRestoreObject(phase,rva,addr,object,0x2000,arg,idx,block);
    };
    CHECK(match(7,0x16dc48,0x18,0,0x2000,0));
    CHECK(!match(10,0x16dc48,0x18,0,0x2000,0));
    CHECK(!match(7,0x16dc49,0x18,0,0x2000,0));
    CHECK(!match(7,0x16dc48,0x19,0,0x2000,0));
    CHECK(!match(7,0x16dc48,0x18,1,0x2000,0));
    CHECK(!match(7,0x16dc48,0x18,0,0x3000,0));
    CHECK(!match(7,0x16dc48,0x18,0,0x2000,512));
    for(auto& byte:block) {
        byte^=1; CHECK(!match(7,0x16dc48,0x18,0,0x2000,0)); byte^=1;
    }
}
TEST(Load_DubaiRestartRequiresExactNullRecordAndLoop) {
    unsigned char load[]={0x48,0x8b,0x81,0xa8,0,0,0,0x80,0x78,0x30,0,0x0f,0x84,0x86,1,0,0};
    unsigned char next[]={0xff,0xc5,0x48,0x8d,0x0d,0xa3,0x54,0xca,2,0x41,0x3b,0xef,0x0f,0x82,0xda,0xfd,0xff,0xff};
    CHECK(MissingRestartSlot(7,0x43d823,0xa8,0,0,216,load,next));
    CHECK(RestartBudget(0,216) && RestartBudget(215,216));
    CHECK(RestartBudget(256,216) && !RestartBudget(864,216));
    CHECK(!RestartBudget(0,0) && !RestartBudget(1024,65536));
    CHECK(MissingRestartSlot(7,0x43d823,0xa8,0,0,212,load,next));
    CHECK(!MissingRestartSlot(10,0x43d823,0xa8,0,0,212,load,next));
    CHECK(!MissingRestartSlot(7,0x43d824,0xa8,0,0,212,load,next));
    CHECK(!MissingRestartSlot(7,0x43d823,0xa8,1,0,212,load,next));
    CHECK(!MissingRestartSlot(7,0x43d823,0xa8,0,212,212,load,next));
    next[3]=0; CHECK(!MissingRestartSlot(7,0x43d823,0xa8,0,0,212,load,next));
}
TEST(Spec_DeathPartnerViewAndReturn) {
    for (bool reverse : {false,true}) {
        Duo d(2710+reverse);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
        auto& hurt=reverse?d.clientWorld:d.hostWorld;
        auto& live=reverse?d.hostWorld:d.clientWorld;
        hurt.life=live.life=100; live.cameraReady=true;
        live.player.pos={5,1,0}; live.camera.pos={5,3,2};
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
        CHECK(!hurt.watching);
        hurt.life=14; d.Step(.7,false);
        CHECK(hurt.waiting && !hurt.watching);
        hurt.life=0; d.Step(.8,false);
        CHECK(!hurt.waiting && hurt.watching);
        CHECK(Distance(hurt.view.pos,live.camera.pos)<.03f);
        live.cameraReady=false; live.player.pos.x+=1.f; d.Step(.65,false);
        CHECK(hurt.watching && std::fabs(hurt.view.pos.x-live.player.pos.x)<.1f);
        live.cameraReady=true; d.Step(.65,false);
        CHECK(hurt.watching);
        live.life=0; d.Step(.65,false); CHECK(!hurt.watching && !live.watching);
        live.life=100; d.Step(.6,false); CHECK(hurt.watching);
        hurt.life=100; d.Step(.7,false); CHECK(!hurt.watching);
        hurt.life=0; d.Step(.7,false); CHECK(hurt.watching);
        d.host.Leave("test",d.t); d.Step(.7,false);
        CHECK(!hurt.watching);
    }
}
TEST(Spec_LivingShieldAndRemoteDownValueStaySeparate) {
    for (float health:{1.f,12.f,20.f}) {
        for (float current:{health,88.f,100.f}) {
            CHECK(RescueShield::CanHold(current,100,current,false));
            CHECK(RescueShield::Display(current,health,true)==health);
            CHECK(RescueShield::Display(current,health,false)==current);
        }
        CHECK(RescueShield::Display(0,health,true)==0);
        CHECK(!RescueShield::CanHold(0,100,0,false));
        CHECK(!RescueShield::CanHold(health,100,health,true));
        CHECK(!RescueShield::CanHold(health,100,health+1,false));
        CHECK(!RescueShield::CanHold(health,NAN,health,false));
    }
}
TEST(Spec_CursorOnlyForUnobstructedCamera) {
    ObserverMenu m;
    CHECK(RescueShield::HidePointer(m.Update(true,false,false),false,false,true));
    CHECK(!RescueShield::HidePointer(true,true,false,true));
    CHECK(!RescueShield::HidePointer(true,false,true,true));
    CHECK(!RescueShield::HidePointer(true,false,false,false));
    CHECK(!RescueShield::HidePointer(m.Update(true,true,false),false,false,true));
    CHECK(!RescueShield::HidePointer(m.Update(false,false,false),false,false,true));
}
TEST(Spec_BleedoutStaysInMissionAndCleansUp) {
    Duo d(2903);
    d.HostLoads(c_Paris,0); d.ClientLoads(c_Paris,0,0.f);
    d.hostWorld.life=100; d.clientWorld.life=100;
    d.hostWorld.keepObserver=true;
    d.clientWorld.cameraReady=true;
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    d.hostWorld.life=12; d.Step(.5,false);
    REQUIRE(d.hostWorld.waiting);
    d.Step(121,false);
    CHECK(!d.host.Status().down && d.host.Status().spectating && d.hostWorld.waiting);
    CHECK(!d.client.Status().canHelp);
    d.host.Leave("test",d.t); d.Step(.5,false);
    CHECK(!d.hostWorld.watching && !d.hostWorld.waiting);
}

TEST(Spec_PassiveAfterTimeoutBothRolesAndCameraLoss) {
    for (bool host:{true,false}) {
        Duo d(host ? 7201 : 7202);
        d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f);
        auto& viewer=host ? d.hostWorld : d.clientWorld;
        auto& live=host ? d.clientWorld : d.hostWorld;
        live.life=viewer.life=100; viewer.keepObserver=true; live.cameraReady=true;
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.6,false);
        viewer.life=11; d.Step(.7,false);
        CHECK(viewer.waiting && !viewer.passive);
        d.Step(31,false);
        CHECK(viewer.waiting && !viewer.passive);
        d.Step(89.5,false);
        CHECK(viewer.passive && !live.passive && viewer.watching);
        const auto before=viewer.victimReads;
        live.cameraReady=false;
        d.Step(3,false);
        CHECK(viewer.passive && viewer.victimReads==before);
        live.cameraReady=true; d.Step(1,false);
        CHECK(viewer.watching && viewer.observerTransitions==1);
        d.host.Leave("test",d.t); d.Step(.6,false);
        CHECK(!viewer.passive && !viewer.watching && !viewer.waiting);
        CHECK(viewer.observerTransitions==2);
    }
}

TEST(Spec_NativeDeathNoRetiredRigReadsAndFollowSurvivor) {
    Duo d(7203);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    d.hostWorld.life=d.clientWorld.life=100;
    d.hostWorld.cameraReady=true;
    d.hostWorld.player.pos={1,0,0}; d.clientWorld.player.pos={135,0,0};
    d.hostWorld.npcs.at(0x1000).xf.pos={2,0,0};
    d.clientWorld.npcs.at(0x1000).xf.pos={2,0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.7,false);
    d.clientWorld.life=0; d.Step(.6,false);
    REQUIRE(d.clientWorld.passive);
    const auto poses=d.clientWorld.localPoseReads, victims=d.clientWorld.victimReads;
    d.Step(2,false);
    CHECK(d.clientWorld.localPoseReads==poses && d.clientWorld.victimReads==victims);
    const auto& watched=d.hostWorld.watchedNpcs;
    CHECK(std::find(watched.begin(),watched.end(),0x1000)!=watched.end());
    d.ClientLoads(c_Miami,1,0.f); d.Step(.6,false);
    CHECK(!d.clientWorld.passive && !d.clientWorld.watching);
}

TEST(NpcVisual_FullDeltaBoundsAndInterpolation) {
    MsgNpcPose msg{},out;
    msg.epoch=1; msg.id=1; msg.full=true; msg.boneCount=kMaxPoseBones;
    msg.rotations.resize(kMaxPoseBones);
    msg.visual={77,{{.12f,-.51f,1.2f},{}}};
    auto bytes=Encode(msg);
    CHECK(bytes.size()+36<kMaxPacketSize);
    REQUIRE(Decode(bytes,out));
    Pose a,b;
    REQUIRE(out.ApplyTo(a));
    CHECK(a.visual.key==77 && Distance(a.visual.local.pos,msg.visual.local.pos)<.001f);
    b=a; b.visual.local.pos.z=1.4f;
    auto middle=Lerp(a,b,.5f);
    CHECK(std::fabs(middle.visual.local.pos.z-1.3f)<.001f);
    b.visual.key=88;
    CHECK(Lerp(a,b,.25f).visual.key==77 && Lerp(a,b,.75f).visual.key==88);
    bytes.pop_back(); CHECK(!Decode(bytes,out));
    msg.visual.local.pos.z=10; CHECK(!Decode(Encode(msg),out));
    msg.visual={}; msg.full=false; msg.rotations.clear(); msg.baseAgeMs=50; msg.timeMs=50;
    msg.changed.resize((kMaxPoseBones+7)/8);
    REQUIRE(Decode(Encode(msg),out));
    REQUIRE(out.ApplyTo(a)); CHECK(!a.visual.key);
}

TEST(NpcVisual_EquipSwapAndHideWithStaticBones) {
    Duo d(7204);
    d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0.f);
    d.hostWorld.player.pos={2,0,0}; d.clientWorld.player.pos={3,0,0};
    auto& pose=d.hostWorld.npcPoses[0x1000];
    pose.rotations.resize(32); pose.visual={75,{{.17f,-.4f,1.18f},{}}};
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(2,false);
    auto& seen=d.clientWorld.shownNpcPoses;
    REQUIRE(seen.contains(0x1000)); CHECK(seen.at(0x1000).visual.key==75);
    d.net->config={.04,.09,.04,.08,false};
    pose.visual.key=99; d.Step(1,false);
    REQUIRE(seen.contains(0x1000)); CHECK(seen.at(0x1000).visual.key==99);
    pose.visual={}; d.Step(1.5,false);
    CHECK(!seen.contains(0x1000) || !seen.at(0x1000).visual.key);
    d.host.Leave("test",d.t); d.Step(.6,false);
    CHECK(!seen.contains(0x1000));
}

TEST(Spec_RejectInvalidCamera) {
    MsgAvatarState m,out;
    m.hasCamera=1; m.camera.pos={0,0,30};
    CHECK(!Decode(Encode(m),out));
    m.camera.pos={2,1,1}; m.incapacitated=1;
    CHECK(!Decode(Encode(m),out));
    m.incapacitated=0; CHECK(Decode(Encode(m),out));
}

TEST(Exchange_DynamicItemReachesPeerAndReturns) {
    Duo d(2603);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    const std::string repo="fd56a934-f402-4b02-bdf7-9bf3d6ed9a2b";
    ItemChange loose{590,0,{},repo}; loose.xf.pos={2,1,0};
    d.hostWorld.itemChanges={{590,ItemFlag_Taken,{}},loose};
    d.Step(.6,false);
    REQUIRE(!d.clientWorld.peerItems.empty());
    CHECK(d.clientWorld.peerItems.back().repository==repo);
    d.clientWorld.itemChanges={{590,ItemFlag_Taken,{}}}; d.Step(.6,false);
    REQUIRE(!d.hostWorld.peerItems.empty());
    CHECK(d.hostWorld.peerItems.back().Taken());
    loose.xf.pos={5,1,0}; loose.flags=ItemFlag_Rest;
    d.clientWorld.itemChanges={loose}; d.Step(.5,false);
    CHECK(d.hostWorld.peerItems.back().repository==repo);
    CHECK(d.hostWorld.peerItems.back().xf.pos.x==5.f);
    d.hostWorld.itemChanges={{590,ItemFlag_Taken,{}}}; d.Step(.5,false);
    CHECK(d.clientWorld.peerItems.back().Taken());
    MsgItem wire{1,loose}, decoded;
    wire.change.repository="invalid";
    CHECK(!Decode(Encode(wire),decoded));
    wire.change.repository=repo; wire.change.flags=ItemFlag_Body;
    CHECK(!Decode(Encode(wire),decoded));
}

TEST(Observer_MenuToggleAndAutomaticRelease) {
    ObserverMenu page;
    CHECK(!page.Update(false,true,false));
    CHECK(page.Update(true,false,false));
    CHECK(!page.Update(true,true,false));
    CHECK(!page.Update(true,true,false));
    CHECK(!page.Update(true,false,false));
    CHECK(page.Update(true,true,false));
    CHECK(!page.Update(true,false,true));
    CHECK(!page.Update(false,false,false));
    CHECK(page.Update(true,false,false));
}

TEST(PartnerAudio_OnlyTypedAndFreshSignals) {
    sound::Timeline timeline;
    for(auto s:{"1","12/","/B1","0/E0","0/Sound","15/B42x","13/B4294967296","2/B1/1","100/K1","200/B-5"})
        CHECK(!timeline.Receive(s,100).key);
    CHECK(timeline.Receive("100/B123",110).key==123);
    CHECK(!timeline.Receive("100/B123",112).key);
    CHECK(!timeline.Receive("99/E123",112).key);
    CHECK(!timeline.Receive("111/B123",400).key);
    CHECK(timeline.Receive("251/E123",252).phase=='E');
    sound::Timeline wrap;
    CHECK(wrap.Receive("4294967294/B7",1).key==7);
    CHECK(wrap.Receive("3/E7",4).key==7);
}

TEST(Hearing_BoundedReliableRecords) {
    MsgHearing m{7,500},out;
    for (size_t i=1;i<=MsgHearing::Limit;++i)
        m.entries.push_back({i,static_cast<uint8_t>(1+i%8),i%2 ? HearingMix::Normal : HearingMix::Silenced});
    auto bytes=Encode(m);
    CHECK(bytes.size()+32<kMaxPacketSize);
    REQUIRE(Decode(bytes,out));
    CHECK(out.entries==m.entries);
    bytes.pop_back(); CHECK(!Decode(bytes,out));
    m.entries[0].id=2; CHECK(!Decode(Encode(m),out));
    m.entries[0].id=0; CHECK(!Decode(Encode(m),out));
    m.entries[0]={1,9}; CHECK(!Decode(Encode(m),out));
    m.entries[0]={1,3,static_cast<HearingMix>(3)}; CHECK(!Decode(Encode(m),out));
    m.entries[0]={1,0,HearingMix::Silenced}; CHECK(!Decode(Encode(m),out));
    m.entries[0]={1}; CHECK(Decode(Encode(m),out));
    m.epoch=0; CHECK(!Decode(Encode(m),out));
}

static bool Heard(const FakeWorld& w,uint64_t id,unsigned level) {
    return std::any_of(w.peerAlerts.begin(),w.peerAlerts.end(),[&](const auto& a){
        return a.id==id && a.hearing && a.tension==level;
    });
}

TEST(Hearing_SilencedNoNativeChangeAndLocalImpact) {
    Duo d(5901);
    d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.Step(.6,false);
    sound::Profile quiet; quiet.Set(sound::Head,3);
    d.client.ObserveLocalSound(quiet,d.t); d.Step(.35,false);
    CHECK(d.hostWorld.peerAlerts.empty());
    CHECK(d.host.Status().npcsOwnedByClient==0);
    d.clientWorld.alerts={{0x1001,2}};
    d.Step(.3,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
    CHECK(Heard(d.hostWorld,0x1001,2));
    CHECK(!Heard(d.hostWorld,0x1000,2));
    REQUIRE(d.hostWorld.peerAlerts.size()==1);
    CHECK(d.hostWorld.peerAlerts.front().mix==HearingMix::Silenced);
    CHECK(d.hostWorld.focus.empty() && d.clientWorld.focus.empty());
    d.clientWorld.alerts.clear(); d.Step(.5,false);
    CHECK(d.hostWorld.peerAlerts.empty());
    d.Step(1.2,false);
    d.clientWorld.alerts={{0x1002,2}}; d.Step(.5,false);
    CHECK(!Heard(d.hostWorld,0x1002,2));
}

TEST(Hearing_BothPlayersOneOwnerAndExistingSearch) {
    Duo d(5902);
    d.HostLoads(c_Paris,4); d.ClientLoads(c_Paris,4,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.alerts={{0x1003,3}}; d.Step(.7,false);
    sound::Profile normal,quiet; normal.Set(sound::Head,1); quiet.Set(sound::Tail,4);
    d.host.ObserveLocalSound(normal,d.t); d.client.ObserveLocalSound(quiet,d.t);
    d.hostWorld.alerts={{0x1000,2},{0x1001,2},{0x1003,3}};
    d.clientWorld.alerts={{0x1001,2},{0x1002,2},{0x1003,5}};
    d.Step(.6,false);
    CHECK(Heard(d.clientWorld,0x1000,2));
    CHECK(Heard(d.hostWorld,0x1002,2));
    CHECK(Heard(d.hostWorld,0x1003,5));
    CHECK(std::any_of(d.clientWorld.peerAlerts.begin(),d.clientWorld.peerAlerts.end(),[](const auto& a){
        return a.id==0x1000 && a.mix==HearingMix::Normal;
    }));
    CHECK(std::any_of(d.hostWorld.peerAlerts.begin(),d.hostWorld.peerAlerts.end(),[](const auto& a){
        return a.id==0x1003 && a.mix==HearingMix::Silenced;
    }));
    CHECK(Heard(d.hostWorld,0x1001,2)!=Heard(d.clientWorld,0x1001,2));
    CHECK(d.host.Status().npcsOwnedByClient==d.client.Status().npcsOwnedByClient);
    CHECK(d.hostWorld.focus.empty() && d.clientWorld.focus.empty());
    d.clientWorld.alerts.clear(); d.hostWorld.alerts.clear(); d.Step(.7,false);
    CHECK(d.hostWorld.peerAlerts.empty() && d.clientWorld.peerAlerts.empty());
}

TEST(Hearing_RealActionWithoutNewTensionSurvivesHandoff) {
    Duo d(5903);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    d.client.ObserveLocalSound({},d.t);
    d.clientWorld.npcs.at(0x1001).action={NpcTask::Investigate,0x568};
    d.Step(.6,false);
    CHECK(d.host.Status().npcsOwnedByClient==1);
    REQUIRE(d.hostWorld.decisions.contains(0x1001));
    CHECK(d.hostWorld.decisions.at(0x1001).object==0x568);
    CHECK(d.hostWorld.peerAlerts.empty() && d.hostWorld.focus.empty());
    d.clientWorld.npcs.at(0x1001).action={}; d.Step(.5,false);
    CHECK(!d.hostWorld.decisions.contains(0x1001));
}

TEST(Hearing_LossCrowdCleanupAndSceneChange) {
    Duo d(5904);
    d.HostLoads(c_Paris,300); d.ClientLoads(c_Paris,300,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4)); d.Step(.6,false);
    d.net->config={.085,.12,.055,.14,false};
    sound::Profile normal; normal.Set(sound::Head,2);
    d.host.ObserveLocalSound(normal,d.t);
    for(uint64_t i=0;i<300;++i) d.hostWorld.alerts.push_back({0x1000+i,2});
    d.Step(2.4,false);
    CHECK(Heard(d.clientWorld,0x1000,2));
    CHECK(Heard(d.clientWorld,0x112b,2));
    CHECK(d.clientWorld.peerAlerts.size()==300);
    d.hostWorld.alerts.clear(); d.Step(1.6,false);
    CHECK(d.clientWorld.peerAlerts.empty());
    d.host.ObserveLocalSound(normal,d.t);
    d.hostWorld.alerts={{0x1000,4}}; d.Step(.5,false);
    d.hostWorld.alerts.clear();
    d.ClientLoads(c_Miami,1,0.f); d.HostLoads(c_Miami,1);
    REQUIRE(d.StepUntilSynced(6)); d.Step(.9,false);
    CHECK(d.clientWorld.peerAlerts.empty() && d.hostWorld.peerAlerts.empty());
}

TEST(Hearing_PreexistingAlertIsNotAnotherReactionAndNoAudioReplay) {
    Duo d(5905);
    d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    d.clientWorld.alerts={{0x1000,2}};
    d.Step(.5,false);
    sound::Profile quiet; quiet.Set(sound::Head,4);
    d.client.ObserveLocalSound(quiet,d.t);
    d.clientWorld.npcs.at(0x1001).flags|=NpcFlag_Pacified;
    d.clientWorld.npcs.at(0x1002).flags=0;
    d.clientWorld.alerts={{0x1000,2},{0x1001,2},{0x1002,2}};
    d.Step(.4,false);
    CHECK(d.host.Status().npcsOwnedByClient==0);
    CHECK(!Heard(d.hostWorld,0x1000,2));
    CHECK(!Heard(d.hostWorld,0x1001,2));
    CHECK(!Heard(d.hostWorld,0x1002,2));
    d.clientWorld.alerts.clear();
    d.Step(1.5,false);
    d.client.SendMissionEvent("Coop_ShotAudio",sound::Cue{98,'S',quiet}.Text());
    d.hostWorld.alerts={{0x1000,2}};
    d.Step(.5,false);
    CHECK(!Heard(d.clientWorld,0x1000,2));
}

TEST(Hearing_RecoverAfterPacketGapAndRetireOnPeerLoss) {
    Duo d(5906);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f); d.Start();
    REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    d.net->config.cut=true;
    d.client.ObserveLocalSound({},d.t);
    d.clientWorld.alerts={{0x1000,2}};
    d.Step(.25,false);
    CHECK(!Heard(d.hostWorld,0x1000,2));
    d.net->config.cut=false;
    d.Step(.55,false);
    CHECK(Heard(d.hostWorld,0x1000,2));
    d.net->config.cut=true; d.Step(1.3,false);
    CHECK(!Heard(d.hostWorld,0x1000,2));
    CHECK(d.host.Status().npcsOwnedByClient==0);
}

TEST(PartnerAudio_ProfileRoundtripAndValidation) {
    sound::Profile p;
    for(unsigned i=0;i<sound::Count;++i) p.Set(i,sound::Profile::limits[i]);
    p.Filter(sound::Low,17.625f); p.Filter(sound::High,24000.f);
    const sound::Cue original{0xffffffffu,'B',p};
    const auto read=sound::Cue::Parse(original.Text());
    CHECK(read.profile==p && read.key==original.key && read.phase==original.phase);
    CHECK(read.profile.filters[0]==17626 && read.profile.filters[1]==24000001);
    for(auto s:{"B1~5~0~0","B1~1~0~24000002","B1~1~0~-1","B1~1~0~1x","B1~4294967295~0~0",
                "H1~1~~0","S1~2~0","E1~1~0~0","B1~0~1~2~3","B1~0~0~0/"})
        CHECK(!sound::Cue::Parse(s).key);
    sound::Timeline t;
    CHECK(t.Receive("150/E42",151).phase=='E');
    auto c=t.Receive("135/"+original.Text(),155);
    CHECK(!c.key);
    CHECK(t.Receive("170/E4294967295",171).phase=='E');
    c=t.Receive("160/"+original.Text(),175);
    CHECK(c.phase=='S' && c.profile==p);
}

TEST(PartnerAudio_SameModelChangesMixAndRecoversLostUpdate) {
    sound::Profile normal,quiet;
    normal.Set(sound::Head,1); normal.Set(sound::Tail,2);
    quiet.Set(sound::Head,3); quiet.Set(sound::Tail,4);
    sound::Playback state;
    std::string calls;
    auto emit=[&](bool start){
        calls+=start ? char('0'+state.pendingProfile.Get(sound::Head)) : '-';
        return true;
    };
    state.Push({51,'B',normal},0); state.Tick(.01,51,emit);
    state.Push({51,'H',normal},.05); state.Tick(.06,51,emit);
    CHECK(calls=="1");
    // The first changed packet went missing. A later continuation carries the full mix.
    state.Push({51,'H',quiet},.16); state.Tick(.17,51,emit);
    CHECK(calls=="1-3" && state.activeProfile==quiet);
    state.Push({51,'H',normal},.20); state.Tick(.21,51,emit);
    CHECK(calls=="1-3-1" && state.activeProfile==normal);
    state.Push({99,'B',quiet},.22); state.Tick(.23,51,emit);
    CHECK(state.activeProfile==normal);
    state.Tick(.24,99,emit); CHECK(state.activeProfile==quiet);
    state.Push({51,'B'},.25); state.Tick(.26,51,emit);
    CHECK(state.activeProfile==sound::Profile{});
}

TEST(PartnerAudio_ProfileSentByBothPlayers) {
    Duo d(3441);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.hostWorld.life=d.clientWorld.life=100;
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    sound::Profile a,b;
    a.Set(sound::Head,4); a.Set(sound::Tail,3); a.Filter(sound::Low,42.5f);
    b.Set(sound::Head,2); b.Set(sound::Tail,1);
    const auto outgoing=sound::Cue{123,'B',a}.Text();
    const auto incoming=sound::Cue{123,'B',b}.Text();
    d.host.SendMissionEvent("Coop_ShotAudio",outgoing);
    d.client.SendMissionEvent("Coop_ShotAudio",incoming);
    d.Step(.3,false);
    CHECK(std::count(d.hostWorld.peerEvents.begin(),d.hostWorld.peerEvents.end(),"Coop_ShotAudio:"+incoming)==1);
    CHECK(std::count(d.clientWorld.peerEvents.begin(),d.clientWorld.peerEvents.end(),"Coop_ShotAudio:"+outgoing)==1);
}

TEST(PartnerAudio_EndOvertakesBeginOnlyOnce) {
    sound::Timeline stream;
    CHECK(stream.Receive("50/E24",55).phase=='E');
    CHECK(!stream.Receive("30/B16",56).key);
    auto shortClip=stream.Receive("30/B24",57);
    CHECK(shortClip.key==24 && shortClip.phase=='S');
    CHECK(!stream.Receive("30/B24",58).key);
    sound::Playback playback;
    playback.Push(shortClip,.0);
    int balance=0;
    auto emit=[&](bool start){ balance+=start?1:-1; return true; };
    playback.Tick(.01,24,emit); CHECK(balance==1);
    playback.Tick(.09,24,emit); CHECK(balance==0);
    CHECK(stream.Receive("100/B24",104).phase=='B');
    CHECK(stream.Receive("130/E24",130).phase=='E');
    CHECK(!stream.Receive("100/B24",132).key);
}

TEST(PartnerAudio_OnlyPlayOnMatchingModelAndStopOnTimeout) {
    sound::Playback state;
    std::string events;
    auto emit=[&](bool start){ events+=start?'B':'E'; return true; };
    state.Push({100,'B'},0);
    state.Tick(.02,99,emit); CHECK(events.empty());
    state.Tick(.10,100,emit); CHECK(events=="B");
    state.Push({100,'H'},.19);
    state.Tick(.36,100,emit); CHECK(events=="B");
    state.Tick(.44,100,emit); CHECK(events=="BE");
    state.Push({101,'B'},.5); state.Tick(.74,101,emit); CHECK(events=="BE");
    state.Push({101,'B'},.8); state.Tick(.81,101,emit);
    state.Push({102,'B'},.84); state.Tick(.85,102,emit); CHECK(events=="BEBEB");
    state.Push({101,'E'},.87); state.Tick(.93,102,emit); CHECK(events=="BEBEB");
    state.Push({102,'E'},.94); state.Tick(.95,102,emit); CHECK(events=="BEBEBE");
    state.Push({103,'B'},1.); state.Tick(1.01,103,[](bool){return false;});
    CHECK(!state.active && state.pending==103);
    state.Tick(1.1,103,emit); state.Tick(1.12,0,emit);
    CHECK(events=="BEBEBEBE");
}

TEST(PartnerAudio_BothDirectionsAndNoReplayAfterDeath) {
    Duo d(3321);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.hostWorld.life=d.clientWorld.life=100;
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.4,false);
    d.host.SendMissionEvent("Coop_ShotAudio","B421");
    d.client.SendMissionEvent("Coop_ShotAudio","B512");
    d.Step(.2,false);
    auto count=[](const auto& w,const std::string& s){return std::count(w.peerEvents.begin(),w.peerEvents.end(),"Coop_ShotAudio:"+s);};
    CHECK(count(d.hostWorld,"B512")==1 && count(d.clientWorld,"B421")==1);
    d.client.SendMissionEvent("Coop_ShotAudio","E512"); d.Step(.2,false);
    CHECK(count(d.hostWorld,"E512")==1);
    d.clientWorld.life=0; d.Step(.3,false);
    d.client.SendMissionEvent("Coop_ShotAudio","B512"); d.Step(.4,false);
    CHECK(count(d.hostWorld,"B512")==1);
}

TEST(Rescue_FullHealthBufferAndCleanup) {
    RescueBuffer b;
    const float full=b.Poll(100,100,true);
    CHECK(full>200);
    CHECK(b.Visible(full)==100.f);
    CHECK(b.Poll(full-120,100,true)==1.f);
    CHECK(b.extra==0.f);
    CHECK(b.Poll(b.Poll(100,100,true)-30,100,true)==70.f);
    const float armed=b.Poll(70,100,true);
    CHECK(b.Poll(armed,100,false)==70.f);
    CHECK(b.Poll(0,100,true)==0.f);
    b.Poll(100,100,true);
    CHECK(b.Poll(100,100,true)==100.f);
    CHECK(b.blocked && b.Poll(100,100,true)==100.f);
}

TEST(ItemDisplay_MumbaiRejectsBothFaultingPropertyTables) {
    // R9 and RCX from the two reports at GetProperty<bool>+0xb8.
    CHECK(!ItemPropertySpan(0x480346c119058d48ull,0x4344bbc82f02bd41ull,40));
    CHECK(!ItemPropertySpan(0x480346c119058d48ull,0x480346c119058d70ull,40));
    CHECK(!ItemPropertySpan(0,0,40));
    CHECK(!ItemPropertySpan(0x10000,0x10029,40));
    CHECK(!ItemPropertySpan(0x10000,0x10000+4097*40,40));
    CHECK(ItemPropertySpan(0x10000,0x10000+35*40,40));
}

TEST(ItemDisplay_PrimaryMeshSwitchAndNoGeometry) {
    using enum ItemDisplay;
    const Vec3 hand={.3f,-.2f,.93f};
    CHECK(DrawHeldModel(Visible,Hidden,hand));
    CHECK(!DrawHeldModel(Hidden,Visible,hand));
    CHECK(DrawHeldModel(Unknown,Visible,hand));
    CHECK(!DrawHeldModel(Unknown,Unknown,hand));
    CHECK(!DrawHeldModel(Unknown,Visible,{}));
    CHECK(!DrawHeldModel(Visible,Hidden,{0,.4f,.9f}));
}

TEST(Rescue_KneesFoldBeforeRollAndStableRecovery) {
    Pose idle;
    idle.rotations.resize(14);
    idle.pelvisPos={0,0,.95f};
    std::vector<int16_t> parents={-1,0,1,2,3,1,5,6,1,8,9,1,11,12};
    std::vector<Vec3> offsets={{},{0,0,.95f},{-.12f,0,0},{0,0,-.44f},{0,0,-.43f},
        {.12f,0,0},{0,0,-.44f},{0,0,-.43f},{-.20f,0,.5f},{0,0,-.29f},{0,0,-.26f},
        {.20f,0,.5f},{0,0,-.29f},{0,0,-.26f}};
    recovery::Rig rig;
    REQUIRE(rig.Bind(idle,parents,offsets));
    CHECK(rig.arms[0].start==8 && rig.arms[1].start==11);
    auto p=idle;
    rig.Apply(p,{},.37f,0);
    CHECK(p.pelvisPos.z<.9f && p.pelvisPos.z>.45f);
    CHECK(AngleBetween(p.rotations[2],idle.rotations[2])>.2f);
    CHECK(AngleBetween(p.rotations[3],idle.rotations[3])>.2f);
    CHECK(std::fabs(p.rotations[1].y)<.1f);
    p=idle; rig.Apply(p,{},1.f,0);
    CHECK(p.pelvisPos.z<.36f && p.rotations[1].y>.55f);
    CHECK(AngleBetween(p.rotations[8],idle.rotations[8])>.2f);
    rig.Place(p);
    for (int i : {3,4,6,7,9,10,12,13}) CHECK(rig.pos[i].z>=.04f);
    for (int step=0;step<=90;++step) {
        auto sample=idle;
        rig.Apply(sample,{},step/90.f,0);
        for (auto q:sample.rotations) CHECK(std::fabs(Dot(q,q)-1)<.0001f);
    }
    // Both directions through the roll and the helper's kneel.
    for (bool helper:{false,true}) {
        rig.Place(idle);
        auto before=rig.pos;
        float largest=0,lowest=1; int worstBone=0, worstFrame=0;
        for(int frame=1; frame<=120; ++frame) {
            float x=1.f-std::fabs(frame-60.f)/60.f;
            auto sample=idle;
            rig.Apply(sample,{},helper?0.f:x,helper?x:0.f);
            rig.Place(sample);
            for (int i:{3,4,6,7,9,10,12,13}) {
                float move=Distance(before[i],rig.pos[i]);
                if(move>largest){largest=move; worstBone=i; worstFrame=frame;}
                lowest=std::min(lowest,rig.pos[i].z);
                CHECK(std::fabs(Distance(rig.pos[i],rig.pos[parents[i]])-Length(offsets[i]))<.001f);
            }
            before=rig.pos;
        }
        CHECK_MSG(largest<.115f,"joint step %.4f m helper=%d bone=%d frame=%d",largest,int(helper),worstBone,worstFrame);
        CHECK_MSG(lowest>.025f,"floor %.4f m helper=%d",lowest,int(helper));
    }
    parents[3]=3; CHECK(!rig.Bind(idle,parents,offsets));
}

TEST(SceneResources_ReleasePackageOnEveryClearAndGeneratedAfterDeletion) {
    struct Resources {
        struct Handle {
            int* count=nullptr;
            int tag=0;
            Handle()=default;
            Handle(const Handle&)=delete;
            Handle& operator=(const Handle&)=delete;
            ~Handle(){if (count) *count=10*(*count)+tag;}
        };
        Handle blueprint,factory;
    };
    int order=0;
    SceneResources<Resources, Resources> cache;
    const auto clear = [&](bool full) { cache.BeginClear(full); return cache.EndClear(); };
    CHECK(!cache.PackageFactories() && !cache.GeneratedFactories());
    clear(true);
    CHECK(!cache.AfterClear());
    for (int i=0; i<24; ++i) {
        int requests=0;
        cache.Bind();
        auto& stock=*cache.PackageFactories();
        stock.factory.count=&requests;
        stock.factory.tag=1;
        auto& pair=*cache.GeneratedFactories();
        CHECK(!pair.factory.count && !pair.blueprint.count);
        pair.factory.count=pair.blueprint.count=&order;
        pair.factory.tag=1; pair.blueprint.tag=2;
        cache.CloseAccess();
        CHECK(!cache.PackageFactories() && !cache.GeneratedFactories());
        CHECK(clear(false));
        CHECK(!cache.PackageFactories() && !cache.GeneratedFactories());
        CHECK(requests==1 && !clear(false));
        CHECK(!cache.AfterClear() && order==0);
        if (i%2) {
            // The cleared scene is really deleted before another game frame.
            CHECK(cache.SceneDeleted());
        } else {
            // Same-scene rebuild resumes with its generated helpers. A stale
            // stage notification cannot release the rebound instance.
            cache.Bind();
            CHECK(cache.GeneratedFactories()->factory.count==&order);
            CHECK(!cache.SceneDeleted());
            clear(true); clear(false);
            CHECK(order==0);
            CHECK(cache.AfterClear());
        }
        CHECK(!cache.SceneDeleted());
        CHECK(!cache.PackageFactories());
        cache.Bind();
        CHECK(!cache.PackageFactories()->factory.count);
        CHECK(order==12);
        CHECK(!cache.AfterClear());
        order=0;
    }
}

TEST(Rescue_HelperTurnsKeepTheSameWorldMark) {
    using namespace coop::recovery;
    for(int i=0;i<16;++i) {
        const float angle=i*.39269908f;
        Transform fallen={{4,-3,0},Yaw(.85f)};
        Transform helper={fallen.pos+Turn(fallen.rot,{std::cos(angle),std::sin(angle),0}),Yaw(-.92f)};
        AssistanceMark mark;
        const auto first=mark.Follow(helper,fallen);
        const auto spot=helper.pos+Turn(helper.rot,first.shift);
        const auto local=Turn(Inv(fallen.rot),spot-fallen.pos);
        CHECK(local.x>.27f && local.x<.49f && std::fabs(local.y)>.81f);
        for(int j=1;j<=60;++j) {
            helper.rot=Yaw(-.92f+j*.102f);
            const auto stance=mark.Follow(helper,fallen);
            CHECK(Distance(helper.pos+Turn(helper.rot,stance.shift),spot)<.002f);
            CHECK(Distance(Turn(Mul(helper.rot,Yaw(stance.yaw)),{0,-1,0}),mark.forward)<.002f);
        }
    }
}

TEST(Rescue_ApproachAnglesAndRotatedRig) {
    Pose rest;
    rest.rotations.resize(233);
    rest.pelvisPos={0,0,.95f};
    std::vector<int16_t> parents={-1,0,1,2,3,1,5,6,1,8,9,1,11,12,1,4,7};
    parents.resize(233,1);
    std::vector<Vec3> offsets={{},{0,0,.95f},{-.105f,0,0},{0,0,-.44f},{0,0,-.43f},
        {.105f,0,0},{0,0,-.44f},{0,0,-.43f},{-.20f,0,.5f},{0,0,-.29f},{0,0,-.26f},
        {.20f,0,.5f},{0,0,-.29f},{0,0,-.26f},{0,0,.68f},{0,-.18f,-.04f},{0,-.18f,-.04f}};
    offsets.resize(233);
    // Express the same neutral anatomy in non-identity bone bases.
    using namespace coop::recovery;
    std::vector<Quat> basis(233);
    for (int i=0;i<17;++i) {
        basis[i]=Mul(Yaw(i*.27f),Pitch(i*.31f));
        if (!i) { rest.rotations[0]=basis[0]; continue; }
        const auto inv=Inv(basis[parents[i]]);
        offsets[i]=Turn(inv,offsets[i]);
        rest.rotations[i]=Mul(inv,basis[i]);
    }
    rest.pelvisPos=offsets[1];
    Rig rig; REQUIRE(rig.Bind(rest,parents,offsets));
    REQUIRE(rig.toes[0]==15 && rig.toes[1]==16);
    CHECK(rig.RestError(rest)<.01f);
    auto patient=rest;
    rig.Apply(patient,{},1,0);
    rig.Place(patient);
    const auto lying=rig.pos;
    CHECK(lying[4].z<.23f && lying[7].z<.19f);
    CHECK(lying[15].z>.02f && lying[16].z>.02f);
    auto running=rest;
    running.rotations[2]=Mul(Inv(basis[1]),Mul(Pitch(.85f),basis[2]));
    CHECK(rig.RestError(running)>1.f);
    for (int i=0;i<12;++i) {
        const float angle=i*.523599f;
        Transform helper={{.56f*std::cos(angle),.56f*std::sin(angle),0},Yaw(.81f*angle)};
        rig.stance=Beside(helper,{});
        for (int j=0;j<=60;++j) {
            auto p=rest;
            rig.Apply(p,{},0,j/60.f);
            rig.Place(p);
            for (int toe:rig.toes) CHECK(rig.pos[toe].z>=.015f);
            for (auto leg:rig.legs) {
                const auto a=rig.pos[leg.mid]-rig.pos[leg.start];
                const auto b=rig.pos[leg.end]-rig.pos[leg.mid];
                CHECK(Dot(a,b)>-.85f*Length(a)*Length(b));
            }
            if (j==60) {
                const auto hip=helper.pos+Turn(helper.rot,rig.pos[1]);
                const auto wrist=helper.pos+Turn(helper.rot,(rig.pos[10]+rig.pos[13])*.5f);
                const Vec3 chest={.25f,0,.36f};
                CHECK(Distance(hip,chest)>.68f);
                CHECK(Distance(wrist,chest)<Distance(hip,chest));
                CHECK(rig.pos[6].z<.18f);
                const auto placed=[&](int j){return helper.pos+Turn(helper.rot,rig.pos[j]);};
                for (int foot : {4,7,15,16}) for (int shoulder : {8,11,14})
                    CHECK(Distance(placed(shoulder),lying[foot])>.80f);
                for (int knee : {3,6}) for (int hand : {10,13})
                    CHECK(Distance(placed(knee),lying[hand])>.14f);
                for (auto arm:rig.arms) {
                    CHECK(std::fabs(Distance(placed(arm.mid),placed(arm.end))-.26f)<.002f);
                    CHECK(placed(arm.end).z>.32f && placed(arm.end).z<.59f);
                }
            }
        }
    }
}

TEST(Rescue_ClipsCannotInvertHelperOrSinkPatient) {
    using namespace recovery;
    Pose idle;
    idle.rotations.resize(18);
    idle.pelvisPos={0,0,.95f};
    std::vector<int16_t> parents={-1,0,1,2,3,1,5,6,1,8,9,1,11,12,1,4,7,10};
    std::vector<Vec3> offsets={{},{0,0,.95f},{-.105f,0,0},{0,0,-.44f},{0,0,-.43f},
        {.105f,0,0},{0,0,-.44f},{0,0,-.43f},{-.20f,0,.5f},{0,0,-.29f},{0,0,-.26f},
        {.20f,0,.5f},{0,0,-.29f},{0,0,-.26f},{.06f,-.04f,.68f},
        {0,-.18f,-.04f},{0,-.18f,-.04f},{.2f,-.025f,.73f}};
    Rig rig;
    REQUIRE(rig.Bind(idle,parents,offsets));
    REQUIRE(rig.head==14); // the accessory on the wrist is closer to the centre
    motion::Library clips;
    motion::Clip::Frame bad{};
    bad[49]={.2f,0,-.5f}; bad[74]={-.2f,0,-.5f};
    bad[51]={.4f,0,-.12f}; bad[76]={-.4f,0,-.12f};
    bad[101]={.12f,0,0}; bad[106]={-.12f,0,0};
    bad[102]=bad[107]={0,0,.43f}; bad[103]=bad[108]={0,0,.86f};
    clips.wake.frames={bad,bad};
    clips.rise.frames={bad,bad};
    for (bool helper:{false,true}) for (int angle=0;angle<12;++angle) {
        rig.stance=helper?Stance{(angle-6)*.5235988f,{.25f,-.35f,0}}:Stance{};
        auto last=idle;
        for (int t=0;t<=120;++t) {
            const float amount=1.f-std::fabs(60.f-t)/60.f;
            auto sample=idle;
            clips.Solve(rig,idle,{},sample,helper?0:amount,helper?amount:0,t/120.f);
            rig.Place(sample);
            CHECK(rig.pos[14].z>=.124f);
            for (int foot:{4,7,15,16}) {
                CHECK(rig.pos[foot].z>=.015f);
                CHECK(Distance(rig.pos[14],rig.pos[foot])>.65f);
            }
            if (helper) {
                CHECK(rig.pos[14].z>rig.pos[1].z+.32f);
                CHECK(rig.pos[4].z<rig.pos[1].z && rig.pos[7].z<rig.pos[1].z);
            }
            if (t==60 && helper) CHECK(rig.pos[6].z<.18f);
            if (t==60 && !helper) CHECK(rig.pos[1].z<.36f);
            if (t>0) CHECK(Distance(last.pelvisPos,sample.pelvisPos)<.10f);
            last=sample;
        }
        CHECK(Distance(last.pelvisPos,idle.pelvisPos)<.001f);
    }
    // A hit interrupts the interaction. The old helper offset must not
    // displace the patient, even with no clips available.
    auto hit=idle,ref=idle;
    rig.stance={2.f,{1.5f,0,0}};
    motion::Library{}.Solve(rig,idle,{},hit,1.f,.7f,0.f);
    rig.stance={};
    clips.Solve(rig,idle,{},ref,1.f,0.f,0.f);
    CHECK(Distance(hit.pelvisPos,ref.pelvisPos)<.001f);
    rig.Place(ref);
    rig.pos[14].z=-.20f;
    CHECK(rig.Floor()<-.32f);
}

TEST(Rescue_PropSamplesSurviveShortGapsButRespectExplicitClear) {
    HandContinuity prop;
    CHECK(prop.Keep(.07,0,true,true));
    CHECK(prop.Keep(.22,0,true,true));
    CHECK(!prop.Keep(.33,0,true,true));
    CHECK(!prop.Keep(.35,.35,true,false));
    CHECK(prop.Keep(.5,.4,true,true));
    CHECK(!prop.Keep(.51,.4,true,false));
    CHECK(!prop.Keep(1.,.4,true,true));
    CHECK(!prop.Keep(.05,.4,true,true));
    CHECK(!prop.Keep(.1,.05,false,true));
}

TEST(Rescue_RemainingTimeOnlyOnDownedFrames) {
    MsgAvatarState a{},b{};
    a.downId=17; a.incapacitated=1; a.secondsLeft=kRescueSeconds;
    CHECK(Decode(Encode(a),b) && b.secondsLeft==120);
    a.secondsLeft=121; CHECK(!Decode(Encode(a),b));
    a.secondsLeft=58; a.incapacitated=0; CHECK(!Decode(Encode(a),b));
    a.downId=0; CHECK(Decode(Encode(a),b) && !b.secondsLeft);
}

TEST(Rescue_AnimationAndPropVisibility) {
    Pose f,c;
    f.rotations.resize(8); f.pelvisPos={0,0,1};
    c=f; c.pelvisPos.z=.6f;
    auto s=f;
    recovery::Rig fallback;
    fallback.Apply(s,c,1,0); CHECK(s.pelvisPos.z==c.pelvisPos.z && s.rotations[1].w==1.f);
    s=f; fallback.Apply(s,{},1,0); CHECK(s.pelvisPos.z==1.f && s.rotations[1].w==1.f);
    s=f; fallback.Apply(s,c,0,1); CHECK(s.pelvisPos.z<.65f);
    s=f; fallback.Apply(s,c,0,0); CHECK(s.pelvisPos.z==1.f && s.rotations[1].w==1.f);
    CHECK(PlausibleHand({.32f,-.14f,.85f}));
    CHECK(!PlausibleHand({0,.05f,1.f}));
    CHECK(!PlausibleHand({.1f,.4f,.8f}));
}

TEST(Rescue_ReleaseFocusAndPoseOnBothSides) {
    for (bool reverse:{true,false}) {
        Duo d(2625+reverse);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
        d.hostWorld.life=d.clientWorld.life=100;
        auto& victim=reverse?d.clientWorld:d.hostWorld;
        auto& survivor=reverse?d.hostWorld:d.clientWorld;
        auto& session=reverse?d.client:d.host;
        victim.player.pos=victim.npcs.at(0x1000).xf.pos;
        survivor.player.pos={70,70,0};
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
        session.ReportSighting(0x1000,d.t); d.Step(.3,false);
        REQUIRE(survivor.remoteFocus.contains(0x1000));
        victim.life=0;
        d.Step(.2,false);
        CHECK(!survivor.remoteFocus.contains(0x1000) && !victim.focus.contains(0x1000));
        CHECK(!survivor.puppets.contains(0x1000) && !survivor.shownNpcPoses.contains(0x1000));
        session.ReportSighting(0x1000,d.t); d.Step(.3,false);
        CHECK(!survivor.remoteFocus.contains(0x1000));
    }
}

TEST(Rescue_FatalAndMissingAvatarReleaseNpcSimulation) {
    for (bool clientDown : {false,true}) {
        Duo d(2610+clientDown);
        d.HostLoads(c_Paris,3); d.ClientLoads(c_Paris,3,0.f);
        d.hostWorld.life=d.clientWorld.life=100;
        auto& owner=clientDown?d.clientWorld:d.hostWorld;
        auto& survivor=clientDown?d.hostWorld:d.clientWorld;
        owner.player.pos=owner.npcs.at(0x1000).xf.pos;
        survivor.player.pos={105,105,0};
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(2,false);
        REQUIRE(survivor.puppets.contains(0x1000));
        owner.life=0;
        d.Step(.45,false);
        CHECK(survivor.puppets.empty());
        owner.life=100; d.Step(5,false);
        REQUIRE(survivor.puppets.contains(0x1000));
        owner.missingAvatar=true; d.Step(.25,false);
        CHECK(survivor.puppets.empty());
    }
}

TEST(Session_ImmediateRepeatRescueGetsFreshWindowOnEitherPeer) {
    for(bool reverse:{false,true}) {
        Duo d(7211+reverse);
        d.HostLoads(c_Paris,0);
        d.ClientLoads(c_Paris,0,0.f);
        d.hostWorld.life=d.clientWorld.life=100;
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& patient=reverse?d.client:d.host;
        auto& partner=reverse?d.host:d.client;
        auto& hurt=reverse?d.clientWorld:d.hostWorld;
        auto& aid=reverse?d.hostWorld:d.clientWorld;
        hurt.player.pos={0,0,0};
        aid.player.pos={1,0,0};
        d.Step(.5,false);
        for(int pass=0;pass<3;++pass) {
            hurt.life=12;
            d.Step(.5,false);
            REQUIRE(patient.Status().down && partner.Status().peerDown);
            CHECK(patient.Status().rescueSeconds==120 && partner.Status().rescueSeconds==120);
            CHECK(!partner.Status().rescueProgress);
            d.Step(30,false);
            CHECK(patient.Status().rescueSeconds==90);
            aid.assist=true;
            d.Step(2.4,false);
            aid.assist=false;
            REQUIRE(hurt.heals==pass+1 && !hurt.waiting);
            CHECK(!patient.Status().down && !partner.Status().peerDown);
            CHECK(!patient.Status().rescueSeconds && !partner.Status().rescueSeconds);
            if(pass==1) d.Step(30,false);
        }
    }
}

TEST(Session_ReviveBothRolesRangeAndHold) {
    for (bool reverse : {false,true}) {
        Duo d(2520+reverse);
        d.HostLoads(c_Paris,1);
        d.ClientLoads(c_Paris,1,0.f);
        d.hostWorld.life=d.clientWorld.life=100;
        d.Start();
        REQUIRE(d.StepUntilSynced(4));
        auto& hurt=reverse ? d.clientWorld : d.hostWorld;
        auto& helper=reverse ? d.hostWorld : d.clientWorld;
        helper.player.pos={10,0,0};
        hurt.player.pos={0,0,0};
        d.Step(.6,false);
        hurt.life=15;
        helper.assist=true;
        d.Step(3,false);
        CHECK(hurt.waiting && hurt.heals==0);
        auto& rescuer=reverse?d.host:d.client;
        auto& patient=reverse?d.client:d.host;
        CHECK(patient.Status().rescueSeconds>=117 && patient.Status().rescueSeconds<=118);
        CHECK(std::abs(rescuer.Status().rescueSeconds-patient.Status().rescueSeconds)<=1);
        CHECK(std::fabs(rescuer.Status().rescueDistance-10.f)<.01f);
        helper.player.pos={2,0,0};
        d.Step(1.3,false);
        CHECK(hurt.waiting);
        CHECK(hurt.downWeight>.9f && helper.aidWeight>.9f);
        CHECK(std::fabs(rescuer.Status().rescueDistance-2.f)<.01f && rescuer.Status().canHelp);
        helper.assist=false;
        d.Step(.4,false);
        helper.assist=true;
        d.Step(1.35,false);
        CHECK(hurt.waiting && hurt.heals==0);
        d.net->config={.10,.15,.08,.18,false};
        d.Step(2,false);
        CHECK(!hurt.waiting && hurt.heals==1 && hurt.life==50);
        d.Step(2,false);
        CHECK(hurt.heals==1);
        CHECK(hurt.downWeight==0.f && helper.aidWeight==0.f);
    }
}

TEST(Session_RescueTimeoutDisconnectAndFatalHits) {
    Duo d(2522);
    d.HostLoads(c_Paris,0); d.ClientLoads(c_Paris,0,0.f);
    d.hostWorld.life=100; d.clientWorld.life=100;
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.Step(.5,false);
    d.hostWorld.life=0;
    d.Step(.5,false);
    CHECK(!d.hostWorld.waiting);
    d.hostWorld.life=19;
    d.Step(.6,false);
    REQUIRE(d.hostWorld.waiting);
    d.Step(121,false);
    CHECK(!d.hostWorld.waiting && d.hostWorld.heals==0);
    d.hostWorld.life=90;
    d.Step(9,false);
    d.hostWorld.life=10;
    d.Step(.5,false);
    REQUIRE(d.hostWorld.waiting);
    d.host.Leave("test",d.t);
    CHECK(!d.hostWorld.waiting && d.hostWorld.heals==0);
}

TEST(Session_RejectsOneFrameNpcExcursionAndBreaksFloorInterpolation) {
    Duo d(2523);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    auto& npc=d.hostWorld.npcs.at(0x1000);
    const auto at=npc.xf.pos;
    d.hostWorld.npcPoses[0x1000].rotations.resize(7);
    d.Step(1,false);
    REQUIRE(d.clientWorld.shownNpcPoses.contains(0x1000));
    npc.xf.pos={450,-230,60};
    d.Step(.055,false);
    npc.xf.pos=at;
    d.Step(.6,false);
    CHECK(Distance(d.clientWorld.npcs.at(0x1000).xf.pos,at)<.1f);
    d.hostWorld.npcPoses.clear();
    bool between=false;
    npc.xf.pos=at+Vec3{0,0,7};
    d.onStep=[&](double) {
        const auto z=d.clientWorld.npcs.at(0x1000).xf.pos.z-at.z;
        if (z>.1f && z<6.9f) between=true;
    };
    d.Step(1,false);
    CHECK(!between);
    CHECK(Distance(d.clientWorld.npcs.at(0x1000).xf.pos,npc.xf.pos)<.05f);
    CHECK(!d.clientWorld.shownNpcPoses.contains(0x1000));
}

TEST(Session_MovingNpcDropsStaleSeatedPose) {
    Duo d(2524);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.npcPoses[0x1000].rotations.resize(5);
    d.Step(1,false);
    REQUIRE(d.clientWorld.shownNpcPoses.contains(0x1000));
    d.hostWorld.npcPoses.clear();
    d.onStep=[&](double) { d.hostWorld.npcs.at(0x1000).xf.pos.x+=.035f; };
    d.Step(.65,false);
    CHECK(!d.clientWorld.shownNpcPoses.contains(0x1000));
}

TEST(Session_MovingNpcPoseCanResumeAfterLoss) {
    Duo d(9059);
    d.HostLoads(c_Paris,1); d.ClientLoads(c_Paris,1,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    auto& host=d.hostWorld;
    host.npcPoses[0x1000].rotations.resize(5);
    d.Step(1.,false);
    REQUIRE(d.clientWorld.shownNpcPoses.contains(0x1000));
    d.onStep=[&](double) {host.npcs.at(0x1000).xf.pos.x+=.035f;};
    host.npcPoses.clear();
    d.Step(.6,false);
    CHECK(!d.clientWorld.shownNpcPoses.contains(0x1000));
    d.onStep={};
    host.npcPoses[0x1000].rotations.resize(5);
    host.npcPoses[0x1000].pelvisPos.x=.33f;
    d.Step(.9,false);
    REQUIRE(d.clientWorld.shownNpcPoses.contains(0x1000));
    CHECK(d.clientWorld.shownNpcPoses.at(0x1000).pelvisPos.x>.3f);
}

TEST(Session_MissionEventsReachPeer) {
    Duo d(28);
    d.HostLoads(c_Miami, 0);
    d.Start();
    d.Step(1.0);
    d.host.SendMissionEvent("ContractEnd", "{\"Value\":{}}");
    d.Step(0.5);
    REQUIRE(!d.clientWorld.peerEvents.empty());
    CHECK(d.clientWorld.peerEvents.back() == "ContractEnd:{\"Value\":{}}");
}

TEST(Session_StripBodyBothDirections) {
    Duo d(109);
    d.HostLoads(c_Miami, 5);
    d.ClientLoads(c_Miami, 5, 0.f);
    d.Start();
    REQUIRE(d.StepUntilSynced(5.0));
    d.client.SendMissionEvent("Coop_BodyOutfit", BodyDisguise::StripEvent(0x1001));
    d.host.SendMissionEvent("Coop_BodyOutfit", BodyDisguise::StripEvent(0x1002));
    d.Step(1.0);
    REQUIRE(!d.hostWorld.peerEvents.empty() && !d.clientWorld.peerEvents.empty());
    CHECK(d.hostWorld.peerEvents.back() == "Coop_BodyOutfit:4097 00000000-0000-0000-0000-000000000000 0 0 1");
    CHECK(d.clientWorld.peerEvents.back() == "Coop_BodyOutfit:4098 00000000-0000-0000-0000-000000000000 0 0 1");
}

TEST(BodyDisguise_NoEchoAndBoundedRetries) {
    BodyDisguise local, peer;
    CHECK(!local.Taken() && !local.CanApply(0.0));
    local.ObserveNude();
    CHECK(local.Taken() && local.ShouldSend(0.0));
    local.nextStripSend = 10.0;
    CHECK(!local.ShouldSend(9.9) && local.ShouldSend(10.0));
    peer.peerStripped = true;
    for (int i = 0; i < 4; ++i) {
        const double now = 5.0 * i;
        REQUIRE(peer.CanApply(now));
        peer.Requested(now);
        CHECK(!peer.CanApply(now + 0.1));
    }
    CHECK(!peer.CanApply(60.0));
    peer.ObserveNude();
    CHECK(peer.Taken() && !peer.ShouldSend(60.0));
}

TEST(Session_ItemChangesReachPeer) {
    Duo d(30);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 1.0f);
    d.Start();
    REQUIRE(d.StepUntilSynced(5.0));

    d.clientWorld.itemChanges.push_back({ 0x42, ItemFlag_Taken, {} });
    d.Step(0.5);
    REQUIRE(d.hostWorld.peerItems.size() == 1);
    CHECK(d.hostWorld.peerItems[0].id == 0x42 && d.hostWorld.peerItems[0].Taken());

    ItemChange s_Dropped { 0x42, 0, {} };
    s_Dropped.xf.pos = { 3.f, 4.f, 0.5f };
    // Transfer custody before testing the return path from the host.
    d.clientWorld.itemChanges.push_back(s_Dropped);
    d.Step(0.5);
    REQUIRE(d.hostWorld.peerItems.size()==2 && !d.hostWorld.peerItems.back().Taken());
    d.hostWorld.itemChanges.push_back({0x42, ItemFlag_Taken, {}});
    d.Step(0.5);
    REQUIRE(d.clientWorld.peerItems.size()==1 && d.clientWorld.peerItems.back().Taken());
    d.clientWorld.peerItems.clear();
    d.hostWorld.itemChanges.push_back(s_Dropped);
    d.Step(0.5);
    REQUIRE(d.clientWorld.peerItems.size() == 1);
    CHECK(!d.clientWorld.peerItems[0].Taken());
    CHECK(Distance(d.clientWorld.peerItems[0].xf.pos, s_Dropped.xf.pos) < 0.01f);

    // Where it came to rest, and where a body came to lie: their flags arrive as sent.
    ItemChange s_Rest { 0x42, ItemFlag_Rest, {} };
    s_Rest.xf.pos = { 3.2f, 4.1f, 0.02f };
    ItemChange s_Body { 0x1000, static_cast<uint8_t>(ItemFlag_Body | ItemFlag_Rest), {} };
    s_Body.xf.pos = { -7.f, 2.f, 0.1f };
    d.hostWorld.itemChanges.push_back(s_Rest);
    d.hostWorld.itemChanges.push_back(s_Body);
    d.Step(0.5);
    REQUIRE(d.clientWorld.peerItems.size() == 3);
    CHECK(d.clientWorld.peerItems[1].flags == ItemFlag_Rest && Distance(d.clientWorld.peerItems[1].xf.pos, s_Rest.xf.pos) < 0.01f);
    CHECK(d.clientWorld.peerItems[2].flags == (ItemFlag_Body | ItemFlag_Rest) && d.clientWorld.peerItems[2].id == 0x1000);
}

TEST(Hub_CooperationDetailsAreIndependentOfHostingAndCannotEscapeThePage) {
    using namespace hub;
    for (bool pause:{true,false}) {
        Mailbox box;
        auto surface=pause?Surface::Pause:Surface::Hub;
        box.Enter(surface);
        const std::string prefix=pause?"WocP29Pause.":"WocP29Hub.";
        for (auto dest:{"play","mission","settings","controls"}) {
            const auto click=Tile(prefix+dest,surface);
            REQUIRE(click);
            CHECK(Allowed(click->action,{})==Permit::Yes);
            CHECK(click->action==Command(dest)->action);
            CHECK(!Tile(prefix+dest,pause?Surface::Hub:Surface::Pause));
            CHECK(!Tile(prefix+dest,Surface::Closed));
            const auto before=box.Token();
            box.Post(*click,1.,before);
            box.Enter(Surface::Closed);
            box.Enter(surface);
            CHECK(!box.Take() && !box.Valid(before));
        }
    }
}

TEST(Chat_InputRemainsExclusiveAcrossFocusAndRelease) {
    hub::KeyEdge shortcut,other;
    hub::HoldGuard assistance;
    hub::ChatCapture capture;
    CHECK(shortcut.Press(true,true));
    capture.Hold(1000);
    CHECK(capture.Blocks(1001));
    CHECK(!shortcut.Press(true,false));
    CHECK(!other.Press(true,false));
    CHECK(!assistance.Allow(true,true));
    capture.Hold(2100);
    CHECK(capture.Blocks(2500));
    capture.Finish(2500);
    CHECK(capture.Blocks(2520) && !capture.Blocks(2580));
    CHECK(!shortcut.Press(true,true) && !other.Press(true,true));
    CHECK(!assistance.Allow(true,false));
    CHECK(!shortcut.Press(false,true) && !other.Press(false,true));
    CHECK(!assistance.Allow(false,false));
    CHECK(shortcut.Press(true,true) && other.Press(true,true) && assistance.Allow(true,false));
    capture.Hold(3000);
    CHECK(!capture.Blocks(4200));
    capture.Hold(5000);
    capture.Clear();
    CHECK(!capture.Blocks(5000));
}

TEST(Chat_FocusDropHasBoundedGraceEvenAfterLongTyping) {
    hub::ChatComposer draft;
    CHECK(draft.Begin(5,5,true,true,1));
    CHECK(draft.Active(5,true,true,true,30));
    CHECK(draft.Active(5,true,true,false,30.05));
    CHECK(!draft.Active(5,true,true,false,30.9));
    CHECK(!draft.Active(9,true,true,true,31));
    CHECK(!draft.Active(5,true,false,true,31));
}

TEST(Hub_ChatOnlyClaimsGameplayFocusWhileConnected) {
    using namespace hub;
    Mailbox box;
    ChatComposer draft;
    auto menu=box.Token();
    CHECK(!draft.Begin(menu,menu,true,false,0));
    box.Enter(Surface::Pause);
    CHECK(!draft.Begin(box.Token(),box.Token(),true,true,0));
    box.Enter(Surface::Closed);
    const auto play=box.Token();
    CHECK(!draft.Begin(menu,play,true,true,0));
    CHECK(!draft.Begin(play,play,false,true,0));
    CHECK(draft.Begin(play,play,true,true,1));
    CHECK(draft.Active(play,true,true,false,1.3));
    CHECK(!draft.Active(play,true,true,false,1.7));
    CHECK(!draft.Begin(play,play,true,true,2));
    CHECK(draft.Active(play,true,true,true,10));
    CHECK(!draft.Active(play,false,true,true,10));
    CHECK(!draft.Active(play,true,false,true,10));
    box.Enter(Surface::Closed,true);
    CHECK(!draft.Active(box.Token(),true,true,true,10));
    CHECK(!ChatComposer::Sendable("") && !ChatComposer::Sendable("   \t "));
    CHECK(ChatComposer::Sendable("Привет") && ChatComposer::Sendable("To the exit"));
}

TEST(Protocol_HeroRigVisitExcludesLateSameSizePose) {
    MsgHeroPose msg,out;
    msg.epoch=42; msg.layout=7; msg.timeMs=125;
    msg.pose.rotations.resize(kMaxPoseBones,Quat{0,0,0,1});
    auto data=Encode(msg);
    REQUIRE(data.size()<=kMaxMessageSize);
    REQUIRE(Decode(data,out));
    CHECK(out.Matches(7,kMaxPoseBones) && !out.Matches(8,kMaxPoseBones));
    CHECK(!out.Matches(7,kMaxPoseBones-1));
    data.pop_back();
    CHECK(!Decode(data,out));
    MsgSkeleton layout{{-1,0,1},7},copy;
    REQUIRE(Decode(Encode(layout),copy));
    CHECK(copy.Newer(6) && !copy.Newer(7) && !copy.Newer(8));
    layout.layout=1;
    CHECK(layout.Newer(UINT32_MAX));
    layout.layout=0;
    CHECK(!Decode(Encode(layout),copy));
}

TEST(Session_HoldAndReleaseDuringSameSizeCostumeChange) {
    for(bool reverse:{true,false}) {
        Duo d(6051+reverse);
        d.HostLoads(c_Paris,0); d.ClientLoads(c_Paris,0,1.f);
        auto& patient=reverse?d.clientWorld:d.hostWorld;
        auto& helper=reverse?d.hostWorld:d.clientWorld;
        helper.life=patient.life=100;
        helper.skeleton={-1,0,1,1,0};
        helper.pose.rotations.resize(5,Quat{0,0,0,1});
        helper.rigVisit=2;
        helper.pose.pelvisPos={0,0,1};
        d.Start(); REQUIRE(d.StepUntilSynced(5)); d.Step(1.,false);
        REQUIRE(patient.remoteSkeleton==helper.skeleton && patient.remotePoses>0);
        patient.life=19;
        d.Step(.6,false);
        REQUIRE(patient.waiting);
        helper.assist=true;
        d.Step(.55,false);
        REQUIRE(helper.aidWeight>.5f);
        helper.skeleton={-1,0,1,2,2};
        helper.pose.pelvisPos.z=.4f;
        ++helper.rigVisit;
        d.net->config={.05,.10,.03,.13,false};
        d.Step(.65,false);
        CHECK(patient.remoteSkeleton==helper.skeleton);
        CHECK(std::fabs(patient.remotePose.pelvisPos.z-.4f)<.001f);
        helper.assist=false;
        ++helper.rigVisit;
        helper.pose.pelvisPos.z=.91f;
        d.Step(1,false);
        CHECK(patient.waiting && !patient.heals && helper.aidWeight==0);
        CHECK(std::fabs(patient.remotePose.pelvisPos.z-.91f)<.001f);
        helper.assist=true;
        d.Step(3.2,false);
        CHECK(!patient.waiting && patient.heals==1);
    }
}

TEST(Session_SkeletonSentOnceAndOnChange) {
    Duo d(32);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 1.0f);
    d.clientWorld.skeleton = { -1, 0, 1, 1, 0 };
    d.Start();
    REQUIRE(d.StepUntilSynced(5.0));
    d.Step(1.0);
    CHECK(d.hostWorld.remoteSkeleton == d.clientWorld.skeleton);
    CHECK(d.hostWorld.remoteSkeletons == 1); // not again while it is the same

    // A disguise with another skeleton.
    d.clientWorld.skeleton = { -1, 0, 1, 2, 0, 4 };
    d.Step(1.0);
    CHECK(d.hostWorld.remoteSkeleton == d.clientWorld.skeleton);
    CHECK(d.hostWorld.remoteSkeletons == 2);
}

TEST(Session_AlertsReachPeerBothWays) {
    Duo d(31);
    d.HostLoads(c_Miami, 0);
    d.ClientLoads(c_Miami, 0, 1.0f);
    d.Start();
    REQUIRE(d.StepUntilSynced(5.0));

    d.clientWorld.alerts = { { 0x77, 5 }, { 0x78, 3 } };
    d.hostWorld.alerts = { { 0x91, 8 } };
    d.Step(0.6);
    REQUIRE(d.hostWorld.peerAlerts.size() == 2);
    CHECK(d.hostWorld.peerAlerts[0].id == 0x77 && d.hostWorld.peerAlerts[0].tension == 5);
    REQUIRE(d.clientWorld.peerAlerts.size() == 1);
    CHECK(d.clientWorld.peerAlerts[0].tension == 8);

    // Calmed down there: the next set is empty, and so is ours of theirs.
    d.clientWorld.alerts.clear();
    d.Step(0.6);
    CHECK(d.hostWorld.peerAlerts.empty());
}

// Long run over a bad connection: everything must still converge.
TEST(Session_ChaosSoak) {
    Duo d(29);
    d.net->config = { 0.03, 0.25, 0.2, 0.05, false };
    d.HostLoads(c_Miami, 60);
    d.ClientLoads(c_Miami, 60, 1.0f);
    d.clientWorld.player.pos = { -500.f, 0.f, -500.f }; // away from every NPC
    d.Start();
    REQUIRE(d.StepUntilSynced(5.0));

    // Host and client each kill a batch of NPCs over a minute.
    for (int i = 0; i < 30; ++i) {
        d.Step(2.0);
        const uint64_t s_Id = 0x1000 + static_cast<uint64_t>(i * 2);

        if (i % 2 == 0)
            d.hostWorld.KillNpc(s_Id);
        else
            d.clientWorld.npcs[s_Id].flags &= ~NpcFlag_Alive;

        d.hostWorld.player.pos = { static_cast<float>(i), 0.f, 0.f };
    }

    d.Step(5.0);

    int s_Mismatched = 0;
    float s_WorstDrift = 0.f;

    for (const auto& [id, npc] : d.hostWorld.npcs) {
        const auto& s_Client = d.clientWorld.npcs[id];

        if (npc.Alive() != s_Client.Alive())
            ++s_Mismatched;
        else if (npc.Alive())
            s_WorstDrift = std::max(s_WorstDrift, Distance(npc.xf.pos, s_Client.xf.pos));
    }

    CHECK_MSG(s_Mismatched == 0, "%d NPCs disagree on alive/dead", s_Mismatched);
    // Every NPC is over 60 m from the client, so sent at a quarter of the rate (see the near test).
    CHECK_MSG(s_WorstDrift < 2.5f, "worst NPC drift %.2f m", s_WorstDrift);
    CHECK(Distance(d.clientWorld.remoteXf.pos, d.hostWorld.player.pos) < 0.05f);
    CHECK(d.host.Synced() && d.client.Synced());

    for (const auto& [id, n] : d.hostWorld.killCalls)
        CHECK_MSG(n == 1, "host killed %llx %d times", static_cast<unsigned long long>(id), n);

    for (const auto& [id, n] : d.clientWorld.killCalls)
        CHECK_MSG(n == 1, "client killed %llx %d times", static_cast<unsigned long long>(id), n);
}

// Same flow over real Winsock UDP sockets on 127.0.0.1.
TEST(Session_RealUdpLoopback) {
    std::string s_Error;
    auto s_HostSock = UdpSocket::Open(0, s_Error);
    REQUIRE(s_HostSock);
    const uint16_t s_Port = s_HostSock->LocalPort();

    auto s_ClientSock = UdpSocket::Open(0, s_Error);
    REQUIRE(s_ClientSock);

    Endpoint s_HostEp;
    REQUIRE(ResolveEndpoint("127.0.0.1:" + std::to_string(s_Port), kDefaultPort, s_HostEp, s_Error));
    CHECK(s_HostEp.ip == 0x7F000001 && s_HostEp.port == s_Port);

    FakeWorld s_HostWorld("host"), s_ClientWorld("client");
    Session s_Host(s_HostWorld, SessionConfig {}), s_Client(s_ClientWorld, SessionConfig {});

    s_HostWorld.LoadScene(c_Miami, 5, 0.f);
    s_ClientWorld.LoadScene(c_Miami, 5, 0.f);
    s_Host.Host(std::move(s_HostSock));
    s_Client.Join(std::move(s_ClientSock), s_HostEp, 0.0);

    bool s_Synced = false;
    for (double t = 0.0; t < 3.0 && !s_Synced; t += 1.0 / 60.0) {
        s_Host.Tick(t, 1.f / 60.f);
        s_Client.Tick(t, 1.f / 60.f);
        s_Synced = s_Host.Synced() && s_Client.Synced();
    }

    CHECK(s_Synced);

    s_HostWorld.player.pos = { 12.f, 3.f, -4.f };
    for (double t = 3.0; t < 4.0; t += 1.0 / 60.0) {
        s_Host.Tick(t, 1.f / 60.f);
        s_Client.Tick(t, 1.f / 60.f);
    }

    CHECK(s_ClientWorld.remoteShown && Distance(s_ClientWorld.remoteXf.pos, s_HostWorld.player.pos) < 0.01f);
}

TEST(Socket_ResolveRejectsBadInput) {
    Endpoint e;
    std::string err;
    CHECK(!ResolveEndpoint("", kDefaultPort, e, err));
    CHECK(!ResolveEndpoint("1.2.3.4:99999", kDefaultPort, e, err));
    CHECK(!ResolveEndpoint("1.2.3.4:abc", kDefaultPort, e, err));
    CHECK(ResolveEndpoint(" 10.0.0.5 ", kDefaultPort, e, err) && e.ip == 0x0A000005 && e.port == kDefaultPort);
    // Pasted from a chat, with a tab and a line end: was "Invalid port".
    CHECK(ResolveEndpoint("\t100.64.1.2:47050 \r\n", kDefaultPort, e, err) && e.ip == 0x64400102 && e.port == 47050);
    // IPv6: refused with a word about it, not as a port.
    CHECK(!ResolveEndpoint("fe80::1", kDefaultPort, e, err) && err.find("IPv6") != std::string::npos);
    CHECK(!ResolveEndpoint("[::1]:47047", kDefaultPort, e, err) && err.find("IPv6") != std::string::npos);
}

TEST(Socket_TailscaleAddressIsFromTheAdapters) {
    // Whatever this PC has: empty, or a 100.64.0.0/10 address (never a name lookup's leftovers).
    const std::string s_Address = LocalTailscaleAddress();

    if (!s_Address.empty()) {
        Endpoint e;
        std::string err;
        REQUIRE(ResolveEndpoint(s_Address, kDefaultPort, e, err));
        CHECK((e.ip & 0xFFC00000u) == 0x64400000u);
    }
}

TEST(Socket_SteamFriendAddresses) {
    Endpoint e;
    std::string err;
    CHECK(ResolveEndpoint("steam:12345678901234567", kDefaultPort, e, err) && e.IsSteam() && e.steamId == 12345678901234567ull && !e.IsRelay() && e.ip == 0);
    CHECK(ResolveEndpoint(" steam:12345678901234567\r\n", kDefaultPort, e, err) && e.steamId == 12345678901234567ull);
    CHECK(e.ToString() == "steam:12345678901234567");
    CHECK(!ResolveEndpoint("steam:123", kDefaultPort, e, err) && err.find("Steam") != std::string::npos);
    CHECK(!ResolveEndpoint("steam:1234567890123456x", kDefaultPort, e, err));
    CHECK(Endpoint::Steam(5) != Endpoint::Relay(5));
    CHECK(Endpoint::Steam(5) == Endpoint::Steam(5));
}

namespace {
    // A transport that records what it was given and hands out one datagram from a set endpoint.
    struct Recorder final : IDatagramSocket {
        int* sent;
        Endpoint from;
        bool pending = true;
        Recorder(int* p_Sent, Endpoint p_From) : sent(p_Sent), from(p_From) {}
        bool SendTo(const Endpoint&, const uint8_t*, size_t) override { ++*sent; return true; }
        int RecvFrom(Endpoint& p_From, uint8_t* p_Buffer, size_t) override {
            if (!pending) return -1;
            pending = false;
            p_From = from;
            p_Buffer[0] = 7;
            return 1;
        }
    };
}

TEST(Socket_RoomCodesStayConsistentWithHubAndClearOnError) {
    std::string s="ab-c 2d3";
    CHECK(RelaySocket::NormalizeCode(s,s) && s=="ABC2D3");
    for (auto raw:{"OOO-123","ABC","ABC123","ABCDEI","ABC2D3Q"}) {
        CHECK(!hub::Address(raw));
        CHECK(!RelaySocket::NormalizeCode(raw,s) && s.empty());
    }
    std::string error;
    CHECK(!RelaySocket::Host(Endpoint::Steam(1),error));
    CHECK(!RelaySocket::Join({},"ABC2D3",error));
}

TEST(Socket_RelayChecksRegistrationRoleBoundsAndRetirement) {
    std::string error;
    auto server=UdpSocket::Open(0,error);
    REQUIRE(server);
    Endpoint address{0x7f000001,server->LocalPort()};
    auto host=RelaySocket::Host(address,error);
    REQUIRE(host);
    auto status=host->State();
    Endpoint client;
    uint8_t input[1500]{};
    auto wait=[&](IDatagramSocket& s,Endpoint& origin) {
        for(int i=0;i<60;++i) {
            int n=s.RecvFrom(origin,input,sizeof(input));
            if (n>=0) return n;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return -1;
    };
    REQUIRE(wait(*server,client)==64 && input[4]==1 && input[5]==1);
    uint8_t ok[]={'H','C','R','1',2,0,0,0,0,'A','B','C','2','D','3'};
    std::copy_n(input+6,4,ok+5);
    ok[5]^=1;
    REQUIRE(server->SendTo(client,ok,sizeof(ok)));
    Endpoint peer=Endpoint::Steam(7);
    CHECK(host->RecvFrom(peer,input,sizeof(input))<0);
    CHECK(status->phase==RelayState::Phase::Connecting && peer.IsSteam());
    ok[5]^=1;
    REQUIRE(server->SendTo(client,ok,sizeof(ok)));
    uint8_t payload[]={'H','C','R','1',5,0,0,0,0,82};
    REQUIRE(server->SendTo(client,payload,sizeof(payload)));
    payload[8]=42;
    REQUIRE(server->SendTo(client,payload,sizeof(payload)));
    REQUIRE(wait(*host,peer)==1);
    CHECK(status->phase==RelayState::Phase::Ready && status->code=="ABC2D3");
    CHECK(peer==Endpoint::Relay(42) && input[0]==82);
    CHECK(!host->SendTo(Endpoint::Relay(kRelayHostPeer),input,1));
    CHECK(!host->SendTo(peer,input,1392));
    REQUIRE(host->SendTo(peer,input,1391));
    CHECK(wait(*server,client)==1400 && input[8]==42 && input[9]==82);
    const uint8_t closed[]={'H','C','R','1',6,4,'E',0,'X'};
    REQUIRE(server->SendTo(client,closed,sizeof(closed)));
    for (int i=0;i<50 && status->phase!=RelayState::Phase::Failed;i++) {
        host->RecvFrom(peer,input,sizeof(input));
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    host.reset();
    CHECK(status->phase==RelayState::Phase::Failed && status->code.empty() && status->error=="E?X");
}

TEST(Socket_ChangingPathsCannotCarryAPreviousIdentity) {
    Endpoint remote=Endpoint::Steam(12345678901234567ull);
    std::string err="old error";
    REQUIRE(ResolveEndpoint("127.0.0.1:1024",8000,remote,err));
    CHECK(err.empty());
    CHECK(remote==Endpoint(0x7f000001,1024));
    for (std::string value:{"127.1","127.00.0.1","127.0.0.1:+9","127.0.0.1:01","0x7f000001","steam:18446744073709551616","1.2.3.4:0","1.2.3.4:-1"}) {
        CHECK(!ResolveEndpoint(value,8000,remote,err));
        CHECK(!err.empty());
        CHECK(remote==Endpoint(0x7f000001,1024));
    }
    CHECK(!ResolveEndpoint(std::string("127.0.0.1\0x",11),8000,remote,err));
    CHECK(!hub::Address("0.0.0.0"));
    CHECK(!hub::Address("127.0.0.1:01"));
    CHECK(hub::Address("127.0.0.1:65535"));
    Endpoint invalid{0,0,9,10};
    CHECK(invalid.ToString()=="invalid destination");
    int count=0;
    MultiSocket links(nullptr,nullptr,std::make_unique<Recorder>(&count,Endpoint::Steam(10)));
    const uint8_t sample=1;
    CHECK(!links.SendTo(invalid,&sample,1));
    CHECK(count==0);
}

TEST(Socket_DirectReceiveReplacesIdentityAndDropsTruncatedDatagrams) {
    std::string error;
    auto listener=UdpSocket::Open(0,error), sender=UdpSocket::Open(0,error);
    REQUIRE(listener && sender);
    Endpoint local{0x7f000001,listener->LocalPort()};
    uint8_t data[32]={73};
    REQUIRE(!sender->SendTo(Endpoint::Relay(1),data,1));
    REQUIRE(!sender->SendTo(local,data,65508));
    REQUIRE(sender->SendTo(local,data,sizeof(data)));
    REQUIRE(sender->SendTo(local,data,1));
    Endpoint peer=Endpoint::Relay(4);
    int received=-1;
    for (int repeat=0;repeat<50 && received<0;++repeat) {
        received=listener->RecvFrom(peer,data,2);
        if (received<0) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(received==1 && data[0]==73);
    CHECK(peer==Endpoint(0x7f000001,sender->LocalPort()));
}

TEST(Socket_MultiSocketRoutesThreeTransports) {
    int s_Udp = 0, s_Relay = 0, s_Steam = 0;
    MultiSocket s_Socket(std::make_unique<Recorder>(&s_Udp, Endpoint { 0x7F000001, 47047, 0, 0 }),
        std::make_unique<Recorder>(&s_Relay, Endpoint::Relay(1)), std::make_unique<Recorder>(&s_Steam, Endpoint::Steam(12345678901234567ull)));
    const uint8_t s_Byte = 1;
    CHECK(s_Socket.SendTo(Endpoint::Steam(9), &s_Byte, 1) && s_Steam == 1 && s_Udp == 0 && s_Relay == 0);
    CHECK(s_Socket.SendTo(Endpoint::Relay(2), &s_Byte, 1) && s_Relay == 1);
    CHECK(s_Socket.SendTo(Endpoint { 0x7F000001, 1, 0, 0 }, &s_Byte, 1) && s_Udp == 1);
    // All three transports are read, none starved.
    int s_Kinds = 0;
    for (int i = 0; i < 6; ++i) {
        Endpoint s_From;
        uint8_t s_Buffer[4];
        if (s_Socket.RecvFrom(s_From, s_Buffer, sizeof(s_Buffer)) == 1)
            s_Kinds |= s_From.IsSteam() ? 4 : s_From.IsRelay() ? 2 : 1;
    }
    CHECK(s_Kinds == 7);
    // Without a Steam transport, a Steam endpoint can't be sent to.
    MultiSocket s_NoSteam(std::make_unique<Recorder>(&s_Udp, Endpoint {}), nullptr);
    CHECK(!s_NoSteam.SendTo(Endpoint::Steam(9), &s_Byte, 1));
}

// The client walking round the host 10 m off: no NPC should change hands for it. With "whoever is
// nearer" every NPC the line between them swept over changed hands as they moved (a live session
// in Paris: puppets 1, 117, 24, 163, 212 from one ten seconds to the next).
TEST(Session_NpcsDontChangeHandsAsTheClientCirclesTheHost) {
    Duo d(41);
    d.HostLoads(c_Miami, 15);
    d.ClientLoads(c_Miami, 15, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1007);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 10.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(3.0);

    size_t s_Toggles = 0;
    std::set<uint64_t> s_Before(d.hostWorld.puppets.begin(), d.hostWorld.puppets.end());

    for (int i = 0; i < 80; ++i) {
        const float s_A = static_cast<float>(i) * 0.15f;
        d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 10.f * std::cos(s_A), 0.f, 10.f * std::sin(s_A) };
        d.Step(0.5);
        std::set<uint64_t> s_Now(d.hostWorld.puppets.begin(), d.hostWorld.puppets.end());
        for (uint64_t id : s_Now) s_Toggles += s_Before.count(id) ? 0 : 1;
        for (uint64_t id : s_Before) s_Toggles += s_Now.count(id) ? 0 : 1;
        s_Before = s_Now;
    }

    CHECK_MSG(s_Toggles <= 2, "%zu hand-overs while the client circled 10 m off", s_Toggles);
    CHECK_MSG(d.hostWorld.puppets.empty(), "%zu NPCs run by the client with the host right there", d.hostWorld.puppets.size());
}

// A puppet that only reads as dead in the client's game (nothing killed it there): the host's NPC,
// alive and well, stays alive. With the game's Kill event it is a kill, and the host's dies too.
TEST(Session_DeathIsToldOnlyByTheGameThatKilledIt) {
    Duo d(52);
    d.HostLoads(c_Miami, 3);
    d.ClientLoads(c_Miami, 3, 0.f);
    d.hostWorld.player.pos = FakeWorld::Center(0x1000);
    d.clientWorld.player.pos = d.hostWorld.player.pos + Vec3 { 1.f, 0.f, 0.f };
    d.Start();
    REQUIRE(d.StepUntilSynced(2.0));
    d.Step(2.0);
    REQUIRE(d.clientWorld.puppets.count(0x1001)); // the host runs it

    d.clientWorld.noKillEvent.insert(0x1001);
    d.clientWorld.npcs[0x1001].flags &= ~NpcFlag_Alive;
    d.Step(5.0);
    CHECK_MSG(d.hostWorld.npcs[0x1001].Alive(), "the host's NPC was killed for a puppet that only read as dead");
    CHECK(HasLogLine(d.clientWorld, "1001 reads as dead here, but the partner's game runs it"));

    // A real kill by the client's 47 (the game's Kill event): the host's dies too.
    d.clientWorld.npcs[0x1002].flags &= ~NpcFlag_Alive;
    d.Step(3.0);
    CHECK_MSG(!d.hostWorld.npcs[0x1002].Alive(), "the client's kill didn't reach the host");
}

TEST(WorldJournal_UnreadyReceiverRecoversDoorBodyAndAlarmBothDirections) {
    for (bool guest : {false,true}) {
        Duo d(1980+guest);
        d.net->config = {.02,.04,0.,0.,false};
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& from = guest ? d.clientWorld : d.hostWorld;
        auto& to = guest ? d.hostWorld : d.clientWorld;
        to.inScene = false;
        from.itemChanges = {{501,ItemFlag_Door|ItemFlag_DoorOpen,{}},{502,ItemFlag_Body|ItemFlag_BodyHidden,{}}};
        from.deviceChanges = {{0,0,503,DeviceKind::Fire,true},{0,0,504,DeviceKind::Container,false,2,502},
                              {0,0,505,DeviceKind::Enter,true}};
        d.Step(.4,false);
        CHECK(to.peerItems.empty() && to.devices.empty());
        to.inScene = true;
        REQUIRE(d.StepUntilSynced(3));
        d.net->config = {.015,.08,.08,.25,false};
        d.Step(8,false);
        REQUIRE(to.devices.contains(504) && to.devices.contains(503));
        CHECK(to.devices.at(504).first==502 && to.devices.at(503).active);
        CHECK(to.peerItems.size()==2 && to.pulses.empty());
        to.deviceChanges = {{0,0,503,DeviceKind::Fire,false}};
        d.Step(4,false);
        CHECK(!from.devices.at(503).active && !to.devices.at(503).active);
        CHECK(to.peerItems.size()==2 && to.deviceWrites[504]==1);
    }
}

TEST(WorldJournal_EmptyFlushFencesOldDeposit) {
    Duo d(1901);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    d.hostWorld.deviceChanges = {{0,0,70,DeviceKind::Container,false,2}};
    d.Step(.5,false);
    d.net->config = {.14,.18,0.,0.,false};
    d.clientWorld.deviceChanges = {{0,0,70,DeviceKind::Container,false,2,108}};
    d.hostWorld.deviceChanges = {{0,0,70,DeviceKind::Container,false,2,0,0,true}};
    d.Step(3,false);
    CHECK(d.hostWorld.devices.at(70).first==0 && d.clientWorld.devices.at(70).first==0);
}

TEST(WorldJournal_ReceiptAndBatchRejectInvalidRecordsBeforeCommit) {
    MsgWorldBatch batch, parsed;
    batch.receipt={7,89};
    MsgItem door{7,{321,ItemFlag_Door,{}},0,NpcOwner_Client,false};
    for(size_t i=0; i<MsgWorldBatch::Limit; ++i) batch.actions.emplace_back(door);
    CHECK(Decode(Encode(batch),parsed) && parsed.actions.size()==MsgWorldBatch::Limit);
    CHECK(Encode(batch).size()<=kMaxMessageSize);
    batch.actions.push_back(door);
    CHECK(!Decode(Encode(batch),parsed));
    batch.actions={door,MsgSceneDevice{7,0,61,DeviceKind::Enter,true}};
    CHECK(!Decode(Encode(batch),parsed));
    batch.actions={MsgSceneDevice{8,0,61,DeviceKind::StoryCompleted,true}};
    CHECK(!Decode(Encode(batch),parsed));
    door.restore=true;
    batch.actions={door};
    CHECK(!Decode(Encode(batch),parsed));
    MsgWorldReceipt receipt;
    CHECK(!Decode(Encode(MsgWorldReceipt{0,3}),receipt));
}

TEST(WorldJournal_ParallelStoriesAndItemsKeepSeparateNamespaces) {
    Duo d(1977);
    d.HostLoads(c_Sapienza,4); d.ClientLoads(c_Sapienza,4,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.net->config = {.04,.12,.08,.22,false};
    d.hostWorld.deviceChanges={{0,0,15,DeviceKind::StoryCompleted,true}};
    d.clientWorld.deviceChanges={{0,0,16,DeviceKind::StoryStage,true}};
    d.clientWorld.itemChanges={{15,ItemFlag_Taken,{}},{15,ItemFlag_Door|ItemFlag_DoorOpen,{}}};
    d.Step(5,false);
    for(auto* world:{&d.hostWorld,&d.clientWorld}) {
        CHECK(world->deviceWrites[15]==1 && world->deviceWrites[16]==1);
    }
    CHECK(d.hostWorld.peerItems.size()==2);
}

TEST(WorldJournal_DifferentContractsSharingAllBricksCannotExchangeSteps) {
    constexpr auto first="c166f727-48c6-40b3-b007-000000000001";
    constexpr auto second="c166f727-48c6-40b3-b007-000000000002";
    Duo d(1984);
    SceneDesc a=c_Sapienza, b=c_Sapienza;
    a.contract=first; b.contract=second;
    d.HostLoads(a,2); d.ClientLoads(b,2,0.f); d.Start(); d.Step(2,false);
    CHECK(!d.host.Synced() && !d.client.Synced());
    d.hostWorld.deviceChanges={{0,0,205,DeviceKind::StoryCompleted,true}};
    d.client.SendMissionEvent("Coop_Pin","1234 4321 2 1");
    d.Step(.5,false);
    CHECK(d.clientWorld.devices.empty() && d.hostWorld.peerEvents.empty());
    d.client.OnLocalSceneUnloaded(); d.clientWorld.inScene=false; d.Step(.5,false);
    d.ClientLoads(a,2,0.f);
    REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
    CHECK(d.clientWorld.devices.contains(205));
}

TEST(WorldJournal_LateContractIdentityStopsAnExistingSession) {
    for(bool hostFirst:{false,true}) {
        Duo d(1937+hostFirst);
        d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f); d.Start(); REQUIRE(d.StepUntilSynced(3));
        auto& one=hostFirst?d.hostWorld:d.clientWorld;
        auto& two=hostFirst?d.clientWorld:d.hostWorld;
        one.scene.contract="c166f727-48c6-40b3-b007-000000000003";
        d.Step(.5,false);
        two.scene.contract="c166f727-48c6-40b3-b007-000000000004";
        d.Step(1.,false);
        CHECK(!d.client.Synced() && !d.host.Synced());
        CHECK(HasNote(d.clientWorld,"Different contracts"));
    }
}

TEST(WorldJournal_SceneIdentityKeepsLegacySaveDescriptorsReadable) {
    MsgSceneInfo record{10,c_Paris}, current, legacy;
    record.scene.contract="C166F727-48C6-40B3-B007-000000000003";
    auto bytes=Encode(record);
    REQUIRE(Decode(bytes,current));
    CHECK(current.scene.contract=="c166f727-48c6-40b3-b007-000000000003");
    bytes.resize(bytes.size()-38); // pre-wire-30 scene descriptor in the co-op sidecar
    ByteReader reader(bytes);
    CHECK(legacy.Read(reader,true) && reader.AtEnd() && legacy.scene.contract.empty());
    CHECK(legacy.scene.SameAs(record.scene));
    record.scene.contract="invalid";
    CHECK(!Decode(Encode(record),current));
}

TEST(Appearance_MissedRigChangeRecoversWithoutRepeatedNativeRebuilds) {
    for(bool guest:{false,true}) {
        Duo d(1944+guest); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0.f);
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        to.inScene=false;
        from.outfit={"c166f727-48c6-40b3-b007-000000000003",1,0};
        from.skeleton={-1,0,1,1,2};
        d.Step(.45,false);
        CHECK(to.remoteOutfit!=from.outfit && to.remoteSkeleton!=from.skeleton);
        to.inScene=true;
        REQUIRE(d.StepUntilSynced(3)); d.Step(6,false);
        CHECK(to.remoteOutfit==from.outfit && to.remoteSkeleton==from.skeleton);
        const auto clothes=to.remoteOutfitChanges, rigs=to.remoteSkeletons;
        d.Step(11,false);
        CHECK(to.remoteOutfitChanges==clothes && to.remoteSkeletons==rigs);
    }
}

TEST(WorldJournal_DeathClaimSurvivesSceneGapAndRejoinAfterActorUnloads) {
    constexpr uint64_t id=0x1002;
    Duo d(1987);
    d.HostLoads(c_Miami,6); d.ClientLoads(c_Miami,6,0.f);
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(1.,false);
    d.hostWorld.inScene=false;
    d.clientWorld.npcs.at(id).flags &= ~NpcFlag_Alive;
    d.Step(.9,false);
    CHECK(d.hostWorld.npcs.at(id).Alive());
    d.hostWorld.inScene=true;
    REQUIRE(d.StepUntilSynced(4)); d.Step(5,false);
    REQUIRE(!d.hostWorld.npcs.at(id).Alive());
    CHECK(d.hostWorld.killCalls[id]==1 && d.clientWorld.killCalls[id]==0);
    d.client.Leave("test reconnect",d.t); d.Step(.7,false);
    d.hostWorld.npcs.erase(id); // disabled / streamed out on the host
    d.clientWorld.npcs.at(id).flags |= NpcFlag_Alive;
    d.client.Join(d.net->Open({0x0A000002,50211}),c_HostEp,d.t);
    REQUIRE(d.StepUntilSynced(4)); d.Step(4,false);
    CHECK(!d.clientWorld.npcs.at(id).Alive());
    CHECK(d.hostWorld.killCalls[id]==1 && d.clientWorld.killCalls[id]==1);
}

TEST(SceneBricks_OpaqueIdentityAndAmbiguousOrUnreadyRoots) {
    SceneBricks roots;
    int a{},b{},c{},bp{};
    roots.Begin();
    roots.Observe(0,&a,&bp); roots.Observe(UINT64_MAX,&a,&bp);
    roots.Observe(13,&a,&bp); roots.Observe(14,&b,nullptr);
    REQUIRE(roots.Finish());
    const auto first=roots.Token(13);
    CHECK(first && !roots.Retired() && !roots.Token(14));
    roots.Begin(); roots.Observe(14,&b,&bp); roots.Observe(13,&a,&bp);
    CHECK(roots.Finish() && !roots.Retired() && roots.Token(13)==first);
    const auto other=roots.Token(14);
    roots.Begin(); roots.Observe(13,&a,&bp); roots.Observe(14,&b,&bp);
    CHECK(!roots.Finish() && !roots.Retired());
    roots.Begin(); roots.Observe(13,&a,&bp); roots.Observe(13,nullptr,nullptr); roots.Observe(14,&b,&bp);
    CHECK(roots.Finish() && roots.Retired() && !roots.Token(13) && roots.Token(14)==other);
    roots.Begin(); roots.Observe(13,&a,&bp); roots.Observe(14,&c,&bp);
    CHECK(roots.Finish() && roots.Retired() && roots.Token(13)!=first && roots.Token(14)!=other);
    const auto again=roots.Token(13);
    roots.Begin(); roots.Observe(13,&a,&b);
    CHECK(roots.Finish() && roots.Retired() && roots.Token(13)!=again);
    const auto beforeClear=roots.Token(13);
    roots.Clear(); CHECK(roots.Empty());
    roots.Begin(); roots.Observe(13,&a,&b);
    CHECK(roots.Finish() && roots.Token(13)!=beforeClear);
}

TEST(SceneBricks_AddedRootsShareOneDeadlineRetirementIsImmediate) {
    SceneBricks roots;
    int a{},b{},c{},bp{};
    roots.Begin(); roots.Observe(1,&a,&bp); roots.Finish();
    roots.Begin(); roots.Observe(1,&a,&bp); roots.Observe(2,&b,&bp);
    CHECK(!roots.RefreshDue(roots.Finish(),10.0));
    roots.Begin(); roots.Observe(1,&a,&bp); roots.Observe(2,&b,&bp); roots.Observe(3,&c,&bp);
    CHECK(!roots.RefreshDue(roots.Finish(),10.15));
    CHECK(roots.RefreshDue(false,10.21));
    CHECK(!roots.RefreshDue(false,10.22));
    roots.Begin(); roots.Observe(2,&b,&bp);
    CHECK(roots.RefreshDue(roots.Finish(),10.23));
    roots.Begin(); roots.Observe(2,&b,&bp);
    CHECK(!roots.RefreshDue(roots.Finish(),11.));
}

TEST(SceneActions_AuthoredChildrenInheritClosestTypedOwner) {
    SceneActionOwners index;
    using Role=SceneActionOwners::Role;
    index.Bind(90,11,Role::FireOn); index.Bind(91,11,Role::FireOff);
    index.Inherit(90,100); index.Inherit(100,101); index.Inherit(91,200);
    REQUIRE(index.Find(101) && index.Find(200));
    CHECK(index.Find(101)->owner==11 && index.Find(101)->role==Role::FireOn);
    CHECK(index.Find(200)->role==Role::FireOff);
    index.Bind(300,12,Role::Dump); index.Inherit(100,300); index.Inherit(300,301);
    CHECK(index.Find(301) && index.Find(301)->owner==12 && index.Find(301)->role==Role::Dump);
    index.Inherit(999,400); CHECK(!index.Find(400));
    index.Clear(); CHECK(!index.Find(101) && !index.Find(301));
}

TEST(Storage_IndependentNativeFeedbackAndQuietReadback) {
    using R=ProjectionResult;
    StorageConditions full{true,true,false},empty{false,false,true};
    CHECK(full.Result(true,true)==R::Confirmed && empty.Result(false,false)==R::Confirmed);
    auto flush=full.Changes(false,false);
    CHECK(flush.occupied && flush.full && flush.room);
    StorageConditions delayed{false,false,false};
    auto repair=delayed.Changes(false,false);
    CHECK(!repair.occupied && !repair.full && repair.room);
    CHECK(delayed.Result(false,false)==R::AwaitingFeedback);
    StorageConditions opaque{true,std::nullopt,true};
    CHECK(opaque.Result(true,false)==R::Unobservable && opaque.Changes(true,false).full);
}

TEST(Refuges_IndependentControllersAndRetirement) {
    using R=ProjectionResult;
    RefugeChoices choices;
    const RefugeChoices::Vip a{2,true}, passive{2,false};
    const RefugeChoices::Room room{2,true,true,true},other{7,true,true,true},disabled{2,true,true,false};
    CHECK(choices.Select(8,21,a,room).changed && choices.Masks(2,22));
    CHECK(!choices.Select(8,21,a,room).changed);
    CHECK(choices.Select(9,22,a,room).status==R::Confirmed);
    CHECK(!choices.Masks(2,21) && !choices.Masks(2,22) && choices.Masks(2,23) && !choices.Masks(7,23));
    CHECK(choices.Select(8,23,a,std::nullopt).status==R::AwaitingBinding);
    CHECK(choices.Masks(2,21) && !choices.Masks(2,22));
    CHECK(choices.Select(9,23,a,other).status==R::Conflict && !choices.Masks(2,21));
    CHECK(choices.Select(8,21,a,disabled).status==R::AwaitingDependency);
    CHECK(choices.Select(8,21,passive,room).status==R::AwaitingDependency);
    choices.Select(8,21,a,room); choices.Select(9,21,a,room);
    choices.Retain([](uint64_t vip,uint64_t,int32_t){return vip!=8;});
    CHECK(choices.Masks(2,23));
    choices.Select(9,0,std::nullopt,std::nullopt);
    CHECK(!choices.Masks(2,23));
}

TEST(Environment_LateReceiverGetsLatestSwitchAndBodyWithoutTransientPlayback) {
    for (bool guestActs:{true,false}) for (const auto& scene:{c_Paris,c_Sapienza}) {
        Duo d(3133+guestActs);
        d.HostLoads(scene,4); d.ClientLoads(scene,4,0);
        auto& late=guestActs ? d.hostWorld : d.clientWorld;
        auto& source=guestActs ? d.clientWorld : d.hostWorld;
        late.deviceView=5; late.missingDevices={31,32,33,35};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.03,.095,.03,.045,false};
        source.deviceChanges={{0,0,31,DeviceKind::Fire,true},{0,0,32,DeviceKind::Container,false,2,111},
            {0,0,32,DeviceKind::Dump,true},{0,0,33,DeviceKind::Siren,true},{0,0,34,DeviceKind::Fire,true}};
        d.Step(2,false);
        REQUIRE(late.devices.contains(34));
        CHECK(!late.devices.contains(31) && !late.devices.contains(32) && !late.devices.contains(33));
        source.deviceChanges={{0,0,31,DeviceKind::Fire,false},{0,0,32,DeviceKind::Container,false,2,0,0,true},
            {0,0,33,DeviceKind::Siren,false},{0,0,35,DeviceKind::Siren,true}};
        d.Step(2,false);
        source.deviceChanges={{0,0,32,DeviceKind::Container,false,2,222}};
        d.Step(2,false);
        const auto attempts=late.projectionAttempts[32];
        d.Step(4,false);
        CHECK(late.projectionAttempts[32]==attempts);
        late.missingDevices.erase(32); late.deviceView=7;
        d.Step(.3,false);
        REQUIRE(late.devices.contains(32));
        CHECK(late.devices.at(32).first==222 && !late.devices.at(32).second && !late.devices.at(32).active);
        late.missingDevices.clear(); late.deviceView=9;
        d.Step(.3,false);
        REQUIRE(late.devices.contains(31) && late.devices.contains(33) && late.devices.contains(35));
        CHECK(!late.devices.at(31).active && !late.devices.at(33).active && late.devices.at(35).active);
        CHECK(late.deviceWrites[31]==1 && late.deviceWrites[32]==1 && late.deviceWrites[34]==1);
        CHECK(late.pulses.size()==1 && !late.presentedPulses);
        const auto before=late.deviceWrites[31];
        source.deviceChanges={{0,0,31,DeviceKind::Fire,true},{0,0,31,DeviceKind::Fire,false}};
        d.Step(2,false);
        CHECK(!late.devices.at(31).active && late.deviceWrites[31]==before+2);
        // Same authored keys on another run must not consume this run's pending state.
        late.missingDevices.insert(38);
        source.deviceChanges={{0,0,38,DeviceKind::Fire,true}}; d.Step(1,false);
        d.HostLoads(scene,4); d.ClientLoads(scene,4,0);
        late.missingDevices.clear(); late.deviceView=11;
        REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
        CHECK(!late.devices.contains(38) && late.pulses.size()==1 && !late.presentedPulses);
    }
}

TEST(Environment_RefugeReactsToNodeAndVipInEitherArrivalOrder) {
    for (bool nodeFirst:{true,false}) {
        Duo d(3145+nodeFirst);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& guest=d.clientWorld;
        guest.deviceView=5;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        const uint64_t vip=87, node=99, slot=RefugeKey(vip);
        d.hostWorld.deviceChanges={{0,0,slot,DeviceKind::Refuge,true,0,node}};
        d.Step(.15,false);
        CHECK(!guest.refugeChoices.Masks(1,111));
        MsgSceneDevice start{0,0,vip,DeviceKind::VIP,true},enable{0,0,node,DeviceKind::EvacNode,true};
        d.hostWorld.deviceChanges={nodeFirst ? enable : start}; d.Step(.15,false);
        CHECK(!guest.refugeChoices.Masks(1,111));
        d.hostWorld.deviceChanges={nodeFirst ? start : enable}; d.Step(.15,false);
        CHECK(guest.refugeChoices.Masks(1,111) && !guest.refugeChoices.Masks(1,node));
        enable.active=false; d.hostWorld.deviceChanges={enable}; d.Step(.15,false);
        CHECK(!guest.refugeChoices.Masks(1,111));
        enable.active=true; d.hostWorld.deviceChanges={enable}; d.Step(.15,false);
        CHECK(guest.refugeChoices.Masks(1,111));
        start.active=false; d.hostWorld.deviceChanges={start}; d.Step(.15,false);
        CHECK(!guest.refugeChoices.Masks(1,111));
        guest.missingDevices.insert(99); guest.deviceView=7;
        d.hostWorld.deviceChanges={{0,0,slot,DeviceKind::Refuge,false}};
        d.Step(.2,false);
        guest.missingDevices.clear(); guest.deviceView=9; start.active=true;
        d.hostWorld.deviceChanges={start}; d.Step(.2,false);
        CHECK(!guest.refugeChoices.Masks(1,111));
    }
}

TEST(PlacedBindings_RejectAliasesAndRetainOnlyProvenLiveInstances) {
    PlacedBindings index;
    int a=0,b=0;
    index.Begin(); index.Observe(1,9,&a); index.Observe(1,9,&a); index.Publish();
    const auto first=index.Instance(1); REQUIRE(first);
    index.Watch(1,4); CHECK(index.Consume(1,4)); CHECK(!index.Consume(1,4));
    index.Begin(); index.Observe(2,7,&b); index.Observe(1,9,&a); index.Publish();
    CHECK(index.Instance(1)==first && !index.Next());
    index.Begin(); index.Observe(1,9,&a); index.Observe(1,9,&b); index.Publish();
    CHECK(!index.Instance(1) && index.Ambiguous(1));
    index.Begin(); index.Observe(1,9,&a); index.Publish();
    CHECK(index.Instance(1)!=first && index.Next()==1);
    index.ObserveLocal(1); CHECK(index.OriginHere(1)); CHECK(index.Consume(1,4));
    index.Begin(); index.Observe(1,10,&a); index.Publish();
    CHECK(!index.OriginHere(1) && index.Next()==1);
    index.Watch(1,5); CHECK(!index.Consume(1,4)); CHECK(index.Consume(1,5));
    index.Clear();
    index.Begin(); index.Observe(1,10,&a); index.Publish();
    CHECK(!index.HasWatches() && !index.Next());
}

TEST(PlacedWorld_ReplacementGetsLatestCommitWithoutDisturbingSurvivingBinding) {
    for (bool guest:{true,false}) {
        Duo d(3201+guest);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& from=guest ? d.clientWorld : d.hostWorld;
        auto& to=guest ? d.hostWorld : d.clientWorld;
        for (auto* w:{&from,&to}) {
            w->BindPlaced(true,{{81,1},{82,2}});
            w->BindPlaced(false,{{81,1}});
        }
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        from.itemChanges={{81,ItemFlag_Door|ItemFlag_DoorOpen|ItemFlag_DoorFromFront,{}},
            {82,ItemFlag_Door|ItemFlag_DoorOpen,{}},{81,ItemFlag_Taken,{}}};
        d.Step(1,false);
        REQUIRE(to.peerItems.size()==3); CHECK(from.peerItems.empty());
        to.BindPlaced(true,{{82,2}}); to.BindPlaced(false,{});
        d.Step(.4,false);
        from.itemChanges={{81,ItemFlag_Door,{}},{81,ItemFlag_Rest,{{3,4,5},{}}}};
        d.Step(20,false);
        CHECK(to.peerItems.size()==3);
        to.BindPlaced(true,{{81,7},{82,2}}); to.BindPlaced(false,{{81,7}});
        d.Step(.5,false);
        REQUIRE(to.peerItems.size()==5);
        CHECK(std::any_of(to.peerItems.begin()+3,to.peerItems.end(),[](auto& c) {
            return c.id==81 && c.flags==ItemFlag_Door;
        }));
        CHECK(std::any_of(to.peerItems.begin()+3,to.peerItems.end(),[](auto& c) {
            return c.id==81 && c.flags==ItemFlag_Rest && c.xf.pos.z==5;
        }));
        to.BindPlaced(true,{{81,7},{82,2},{83,3}}); d.Step(.5,false);
        CHECK(to.peerItems.size()==5);
        from.BindPlaced(true,{{81,8},{82,2}}); from.BindPlaced(false,{{81,8}});
        d.Step(.5,false); CHECK(from.peerItems.size()==2);
    }
}

TEST(PlacedWorld_DetachingFromSpawnerKeepsOnlyTheSameNativeItem) {
    int a=1,b=2;
    const PlacedIdentity held{{91,3,&a},&b,42};
    PlacementSource anchor{123,3,7,0,false,true,&a};
    CHECK(held.AfterDetach(&b,42,&anchor).id==91);
    CHECK(!held.AfterDetach(&a,42,&anchor).id && !held.AfterDetach(&b,43,&anchor).id);
    CHECK(!held.AfterDetach(&b,42,nullptr).id);
    ++anchor.brick; CHECK(!held.AfterDetach(&b,42,&anchor).id);
    PlacedBindings index;
    index.Begin(); index.Observe(91,3,&a,&b); index.Publish(); const auto old=index.Instance(91);
    index.Watch(91,4); CHECK(index.Consume(91,4));
    index.Begin(); index.Observe(91,3,&a,&a); index.Publish();
    CHECK(index.Instance(91)!=old && index.Next()==91);
}

TEST(PlacedWorld_CachedInventoryRowChecksItsCurrentOccupant) {
    int a=1,b=2,c=3;
    std::array<const void*,3> slots{&a,&b,&c};
    size_t probes=0;
    const auto at=[&](size_t i){++probes;return slots.at(i);};
    CHECK(FindPlacedRow(&b,1,3,at)==1 && probes==1);
    std::swap(slots[1],slots[2]); probes=0;
    CHECK(FindPlacedRow(&b,1,3,at)==2 && probes==3);
    probes=0;
    CHECK(!FindPlacedRow(&b,2,2,at) && probes==2);
    probes=0; CHECK(!FindPlacedRow(nullptr,0,3,at) && !probes);
}

TEST(PlacedWorld_PreviouslyAppliedDoorAndPickupSurviveReplacementWithoutNewPackets) {
    for (bool guest:{true,false}) {
        Duo d(3207+guest); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& observer=guest ? d.hostWorld : d.clientWorld;
        for (auto* side:{&user,&observer}) {
            side->BindPlaced(true,{{81,1}}); side->BindPlaced(false,{{82,1}});
        }
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        user.itemChanges={{81,ItemFlag_Door|ItemFlag_DoorOpen,{}},{82,ItemFlag_Taken,{}}};
        d.Step(2,false);
        REQUIRE(observer.peerItems.size()==2);
        observer.peerItems.clear();
        // Both initial actions have completed. Only local streamed allocation
        // changes occur. A pending-first-delivery retry alone cannot fix this.
        observer.BindPlaced(true,{}); observer.BindPlaced(false,{});
        d.Step(2,false);
        observer.BindPlaced(true,{{81,2}}); observer.BindPlaced(false,{{82,2}});
        d.Step(1,false);
        CHECK(std::count_if(observer.peerItems.begin(),observer.peerItems.end(),
            [](const auto& c){return c.id==81 && (c.flags&ItemFlag_DoorOpen);})==1);
        CHECK(std::count_if(observer.peerItems.begin(),observer.peerItems.end(),
            [](const auto& c){return c.id==82 && c.Taken();})==1);
    }
}

TEST(PlacedWorld_ConcurrentPickupRejectionRepairsTheLocalObjectOnce) {
    for (bool guestFirst:{true,false}) {
        Duo d(3205+guestFirst); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        for (auto* w:{&d.hostWorld,&d.clientWorld}) w->BindPlaced(false,{{82,1}});
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        auto& winner=guestFirst ? d.clientWorld : d.hostWorld;
        auto& loser=guestFirst ? d.hostWorld : d.clientWorld;
        winner.itemChanges={{82,ItemFlag_Taken,{}}};
        d.Step(1,false);
        REQUIRE(loser.peerItems.size()==1);
        // The native pickup has happened locally despite the previous hide.
        loser.itemChanges={{82,ItemFlag_Taken,{}}};
        d.Step(2,false);
        REQUIRE(loser.peerItems.size()==2); CHECK(loser.peerItems.back().Taken());
        CHECK(winner.peerItems.empty());
        d.Step(4,false); CHECK(loser.peerItems.size()==2);
    }
}

TEST(PlacedWorld_LegacySourceKeysAndReusedDirectSlots) {
    constexpr PlacementSource early{1234,9,10,78,true,false}, spawn{543,8,11,0,false,true},late{4321,5,12,78,true,false};
    const auto legacy=[](uint64_t path,uint64_t part) {
        return ((path ^ (part+0x9E3779B97F4A7C15ull+(path<<6)+(path>>2)))*0x100000001B3ull)|1;
    };
    CHECK(ResolvePlacement(&early,&spawn,78).id==legacy(1234,0x17E3));
    CHECK(ResolvePlacement(&late,&spawn,78).id==legacy(543,78));
    CHECK(ResolvePlacement(&early,nullptr,79).id==0); // slot reused by a different native item
    CHECK(ResolvePlacement(&early,&spawn,79).brick==8);
    CHECK(ResolvePlacement(&spawn,&late,78).id==0);
}

TEST(PlacedWorld_GuestAckTargetsOriginBindingAndProtectsOwnInventory) {
    Duo d(3203); d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    for (auto* w:{&d.hostWorld,&d.clientWorld}) {
        w->BindPlaced(true,{{75,1}}); w->BindPlaced(false,{{76,1}});
    }
    d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(.5,false);
    d.net->config={.22,.25,0,0,false};
    d.clientWorld.itemChanges={{75,ItemFlag_Door|ItemFlag_DoorOpen,{}},{76,ItemFlag_Taken,{}}};
    d.Step(.08,false);
    d.clientWorld.BindPlaced(true,{{75,2}}); d.clientWorld.BindPlaced(false,{{76,2}});
    d.clientWorld.heldItems.insert(76);
    d.Step(2,false);
    REQUIRE(d.clientWorld.peerItems.size()==1);
    CHECK(d.clientWorld.peerItems.front().id==75);
    REQUIRE(d.hostWorld.peerItems.size()==2);
}

TEST(PlacedWorld_SaveRejoinAndNewMissionReuseTheSameKeys) {
    Duo d(3204); d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    for (auto* w:{&d.hostWorld,&d.clientWorld}) {
        w->BindPlaced(true,{{90,1}}); w->BindPlaced(false,{{91,1}});
    }
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.itemChanges={{90,ItemFlag_Door|ItemFlag_DoorOpen,{}}};
    d.clientWorld.itemChanges={{91,ItemFlag_Taken,{}}};
    d.Step(1,false); const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
    d.client.Leave("rejoin",d.t); d.Step(1,false);
    d.clientWorld.peerItems.clear(); d.hostWorld.peerItems.clear();
    d.client.Join(d.net->Open(c_ClientEp),c_HostEp,d.t);
    REQUIRE(d.StepUntilSynced(4)); d.Step(2,false);
    CHECK(d.clientWorld.peerItems.size()==2 && d.hostWorld.peerItems.size()==2);
    d.hostWorld.peerItems.clear(); d.clientWorld.peerItems.clear();
    d.hostWorld.BindPlaced(false,{}); d.clientWorld.BindPlaced(true,{});
    REQUIRE(d.host.LoadSave(saved,true,true)); d.Step(3,false);
    d.hostWorld.BindPlaced(false,{{91,2}}); d.clientWorld.BindPlaced(true,{{90,2}});
    d.Step(.5,false);
    CHECK(d.hostWorld.peerItems.size()==2 && d.clientWorld.peerItems.size()==2);
    d.host.OnLocalSceneUnloaded(); d.client.OnLocalSceneUnloaded();
    d.hostWorld.UnloadScene(); d.clientWorld.UnloadScene(); d.Step(.5,false);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    for (auto* w:{&d.hostWorld,&d.clientWorld}) {
        w->peerItems.clear();
        w->BindPlaced(true,{{90,1}}); w->BindPlaced(false,{{91,1}});
    }
    REQUIRE(d.StepUntilSynced(4)); d.Step(1,false);
    CHECK(d.hostWorld.peerItems.empty() && d.clientWorld.peerItems.empty());
}

TEST(SceneExit_ReentrantCleanupRetiresMissionBeforeAnyNativeEffects) {
    for (bool hostFirst:{true,false}) {
        Duo d(3132);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        auto& leaving=hostFirst ? d.host : d.client;
        auto& world=hostFirst ? d.hostWorld : d.clientWorld;
        auto& observing=hostFirst ? d.clientWorld : d.hostWorld;
        const auto resets=world.itemResets;
        world.duringItemReset=[&] {
            CHECK(!leaving.Synced());
            leaving.SendMissionEvent("Coop_DialogLine","retired");
            leaving.OnLocalSceneUnloaded();
        };
        leaving.OnLocalSceneUnloaded();
        CHECK(world.itemResets==resets+1);
        world.UnloadScene();
        d.Step(.5,false);
        CHECK(std::count(observing.peerEvents.begin(),observing.peerEvents.end(),"Coop_DialogLine:retired")==0);
    }
}

TEST(Environment_RetiringDuringNativeProjectionCannotPublishIntoNewMission) {
    Duo d(3190);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    d.hostWorld.deviceView=5;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    d.hostWorld.duringProjection=[&] {
        d.hostWorld.UnloadScene();
        d.host.OnLocalSceneUnloaded();
        d.hostWorld.deviceView=0;
    };
    d.hostWorld.deviceChanges={{0,0,66,DeviceKind::Fire,true},{0,0,67,DeviceKind::Container,false,2,123}};
    d.Step(.5,false);
    CHECK(!d.hostWorld.inScene && !d.clientWorld.devices.contains(66));
    d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    d.hostWorld.deviceView=7;
    REQUIRE(d.StepUntilSynced(3)); d.Step(3,false);
    CHECK(!d.hostWorld.devices.contains(66) && !d.clientWorld.devices.contains(67));
    CHECK(d.hostWorld.projectionAttempts[66]==1);
}

TEST(Session_RetiredHelloCannotReopenASlotOnTheSameEndpoint) {
    Duo d(3334);
    d.HostLoads(c_Paris,2);
    d.ClientLoads(c_Paris,2,0);
    d.net->config = {0,0,0,0};
    d.Start();
    auto socket = d.net->Open(c_HostEp);
    uint8_t bytes[2048];
    Endpoint from;
    const int size = socket->RecvFrom(from, bytes, sizeof(bytes));
    REQUIRE(size > 0 && from == c_ClientEp);
    auto guest = d.net->Open(c_ClientEp);
    REQUIRE(guest->SendTo(c_HostEp, bytes, size));
    REQUIRE(d.StepUntilSynced(3));
    d.client.Leave("test", d.t);
    d.Step(.5, false);
    REQUIRE(d.host.Status().state == SessionState::Listening);
    REQUIRE(guest->SendTo(c_HostEp, bytes, size));
    d.Step(.2, false);
    CHECK(d.host.Status().state == SessionState::Listening);
    d.client.Join(d.net->Open(c_ClientEp), c_HostEp, d.t);
    REQUIRE(d.StepUntilSynced(3));
    REQUIRE(guest->SendTo(c_HostEp, bytes, size));
    d.Step(.2, false);
    CHECK(d.host.Synced() && d.client.Synced());
}

TEST(SceneResources_DeletionInsidePackageReleaseObservesPendingRetirement) {
    struct Request {
        std::function<void()> onRelease;
        ~Request() { if (onRelease) onRelease(); }
    };
    for (bool full : {false,true}) {
        SceneResources<Request,Request> cache;
        cache.Bind();
        int releases = 0;
        cache.GeneratedFactories()->onRelease = [&] { ++releases; };
        cache.PackageFactories()->onRelease = [&] {
            CHECK(!cache.PackageFactories() && !cache.GeneratedFactories());
            CHECK(!cache.SceneDeleted());
            CHECK(!cache.CanRestoreEntities());
            cache.BeginClear(full);
            CHECK(!cache.EndClear());
        };
        cache.BeginClear(full);
        REQUIRE(cache.EndClear());
        CHECK(releases == 1 && !cache.SceneDeleted() && !cache.AfterClear());
        cache.Bind();
        REQUIRE(cache.PackageFactories() && cache.GeneratedFactories());
    }
}

TEST(SceneResources_EarlyNativeDeletionSurvivesNestedCleanup) {
    struct Request {
        int* releases{};
        ~Request() { if (releases) ++*releases; }
    };
    for (bool full : {false,true}) {
        int stock=0, generated=0;
        SceneResources<Request,Request> cache;
        REQUIRE(cache.Bind());
        cache.PackageFactories()->releases=&stock;
        cache.GeneratedFactories()->releases=&generated;
        cache.BeginClear(full);
        CHECK(cache.CanRestoreEntities());
        CHECK(!cache.SceneDeleted() && !cache.CanRestoreEntities());
        cache.BeginClear(!full);
        CHECK(!cache.Bind() && !cache.PackageFactories() && !cache.GeneratedFactories());
        CHECK(!cache.EndClear() && !cache.CanRestoreEntities());
        CHECK(!cache.AfterClear() && stock==0 && generated==0);
        CHECK(cache.EndClear() && stock==1 && generated==1);
        CHECK(!cache.SceneDeleted() && !cache.AfterClear());
        REQUIRE(cache.Bind());
        CHECK(cache.GeneratedFactories()->releases==nullptr);
    }
}

TEST(Story_RecipientContractsSurviveRebindReconnectAndNativeSlotRestore) {
    constexpr uint64_t first=901, second=902;
    for (bool guest:{true,false}) {
        Duo d(3410+guest); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& peer=guest ? d.hostWorld : d.clientWorld;
        user.deviceView=peer.deviceView=1;
        user.contractEvents=peer.contractEvents={first,second};
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        d.net->config={.03,.12,.08,.2,false};
        d.Step(.5,false); // The sidecar includes the latest remote avatar sample.
        const auto earlier=d.host.CaptureSave(); REQUIRE(!earlier.empty());
        peer.missingDevices.insert(first);
        user.receipts.Observe(first);
        user.receipts.Observe(first);
        REQUIRE(user.receipts.pending.size()==1);
        d.Step(2,false);
        CHECK(peer.nativeTriggers[first]==0);
        peer.missingDevices.clear(); ++*peer.deviceView;
        d.Step(2,false);
        CHECK(peer.nativeTriggers[first]==1 && user.nativeTriggers[first]==0);
        CHECK(peer.receipts.pending.empty());
        peer.receipts.Observe(second);
        ++*peer.deviceView;
        d.Step(2,false);
        CHECK(user.nativeTriggers[second]==1 && peer.nativeTriggers[first]==1);
        const auto snapshot=d.host.CaptureSave(); REQUIRE(!snapshot.empty());
        const auto original=d.hostWorld.nativeTriggers;
        d.hostWorld.receipts={};
        auto corrupt=snapshot; corrupt.back()^=1;
        CHECK(!d.host.LoadSave(corrupt,true,true) && d.hostWorld.receipts.delivered.empty());
        REQUIRE(d.host.LoadSave(snapshot,true,true));
        CHECK(d.hostWorld.receipts.delivered.contains(first) && d.hostWorld.receipts.delivered.contains(second));
        CHECK(d.hostWorld.nativeTriggers==original);
        REQUIRE(d.StepUntilSynced(5));
        d.client.Leave("test reconnect",d.t);
        d.Step(.6,false);
        d.clientWorld.receipts={}; d.clientWorld.nativeTriggers.clear();
        d.client.Join(d.net->Open(c_ClientEp),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(5)); d.Step(2,false);
        CHECK(d.clientWorld.nativeTriggers[first]==1 && d.clientWorld.nativeTriggers[second]==1);
        d.hostWorld.receipts.BeginAuthority(true); // A pending reconnect before returning to an older save.
        REQUIRE(d.host.LoadSave(earlier,true,true));
        CHECK(d.hostWorld.receipts.delivered.empty() && d.hostWorld.receipts.pending.empty());
        d.clientWorld.receipts.BeginAuthority(true); // Queue old facts before the peer learns of rollback.
        REQUIRE(d.StepUntilSynced(5)); d.Step(2,false);
        CHECK(d.hostWorld.receipts.delivered.empty());
        d.clientWorld.receipts.Observe(first); // A real new action on the restored timeline.
        d.Step(2,false);
        CHECK(d.hostWorld.receipts.delivered.contains(first) && !d.hostWorld.receipts.delivered.contains(second));
    }
}

TEST(Custody_NonOwnerCannotReleaseHeldPhysicalItemInEitherRole) {
    for (bool guestWins:{false,true}) {
        Duo d(3505+guestWins); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& winner=guestWins ? d.clientWorld : d.hostWorld;
        auto& other=guestWins ? d.hostWorld : d.clientWorld;
        for (auto* w:{&winner,&other}) w->BindPlaced(false,{{91,1},{92,1}});
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.03,.095,.03,.045,false};
        winner.itemChanges={{91,ItemFlag_Taken,{}}};
        other.itemChanges={{92,ItemFlag_Taken,{}}};
        d.Step(2,false);
        REQUIRE(winner.peerItems.size()==1 && other.peerItems.size()==1);
        // Both know the current host revision. A late native release on the
        // losing copy must still be rejected, including its final physics sample.
        Transform drop{}; drop.pos={3,4,5};
        other.itemChanges={{91,0,drop},{91,ItemFlag_Rest,drop}};
        d.Step(2,false);
        CHECK(winner.peerItems.size()==1);
        REQUIRE(!other.peerItems.empty());
        CHECK(other.peerItems.back().id==91 && other.peerItems.back().Taken());
        // After the owner releases the item the other player can acquire it.
        winner.itemChanges={{91,0,drop}};
        d.Step(2,false);
        REQUIRE(other.peerItems.back().id==91 && !other.peerItems.back().Taken());
        other.itemChanges={{91,ItemFlag_Taken,{}}};
        d.Step(2,false);
        CHECK(winner.peerItems.back().id==91 && winner.peerItems.back().Taken());
    }
}

TEST(ModuleTemplates_ActivationAfterDeletionUsesLiveTypeWithoutStockAssets) {
    struct Token {
        int* releases=nullptr;
        ~Token() { if (releases) ++*releases; }
    };
    struct Classes { ModuleTemplate<Token> ai, unseen, bundle; };
    int retired=0, stock=0, attempts=0, failures=0;
    {
        SceneResources<Token,Token,Classes> bank;
        int missions[3]{};
        CHECK(!bank.ModuleFactories());
        REQUIRE(bank.Bind(missions));
        auto& unseen=bank.ModuleFactories()->unseen;
        CHECK(!unseen.Acquire([&](Token& token) {
            token.releases=&failures;
            CHECK(!unseen.Acquire([](Token&){return true;}));
            return false;
        }));
        CHECK(failures==1);
        auto load=[&](Token& token) { ++attempts; token.releases=&retired; return true; };
        auto* helper=unseen.Acquire(load);
        REQUIRE(helper);
        for (int i=0;i<1000;++i) {
            int* owner=&missions[i%3];
            REQUIRE(bank.Bind(owner));
            auto* active=bank.ModuleFactories();
            REQUIRE(active);
            CHECK(active->unseen.Acquire(load)==helper);
            REQUIRE(active->ai.Acquire(load));
            REQUIRE(active->bundle.Acquire(load));
            bank.PackageFactories()->releases=&stock;
            bank.BeginClear(i%2==1);
            CHECK(!bank.ModuleFactories());
            if (i%3==0) bank.SceneDeleted(owner);
            bank.EndClear();
            bank.SceneDeleted(owner);
            bank.AfterClear();
            CHECK(!bank.ModuleFactories());
            REQUIRE(retired==0);
            CHECK(stock==i+1);
            // The next scene still consults the prior deactivated helper.
            CHECK(helper->releases==&retired);
        }
        CHECK(attempts==3);
    }
    CHECK(retired==3);
}

TEST(SceneResources_InFlightSlotSurvivesOnlyUntilNativeReturn) {
    struct Request {
        int* releases=nullptr;
        ~Request() { if (releases) ++*releases; }
    };
    struct Bank { SceneRequestSlot<Request> active, idle; };
    for (bool full:{false,true}) {
        int old=0, idle=0, fresh=0, oldGenerated=0;
        SceneResources<Bank,Bank> cache;
        REQUIRE(cache.Bind());
        auto active=cache.PackageFactories()->active.Acquire();
        active->releases=&old;
        cache.PackageFactories()->idle.Acquire()->releases=&idle;
        auto generated=cache.GeneratedFactories()->active.Acquire();
        generated->releases=&oldGenerated;
        cache.BeginClear(full);
        cache.EndClear();
        cache.SceneDeleted();
        CHECK(idle==1 && old==0 && oldGenerated==0);
        REQUIRE(cache.Bind());
        auto next=cache.PackageFactories()->active.Acquire();
        next->releases=&fresh;
        CHECK(active!=next && generated!=cache.GeneratedFactories()->active.Acquire());
        active.reset(); generated.reset();
        CHECK(old==1 && oldGenerated==1 && fresh==0);
        next.reset();
        cache.BeginClear(true); cache.EndClear(); cache.AfterClear();
        CHECK(fresh==1);
    }
}

TEST(SceneResources_GeneratedDestructorCannotRebindOrAcquireDuringRetirement) {
    struct Request {
        std::function<void()> closing;
        ~Request() { if (closing) closing(); }
    };
    for (bool full:{true,false}) {
        SceneResources<Request,Request> cache;
        int callbacks=0;
        REQUIRE(cache.Bind());
        cache.GeneratedFactories()->closing=[&] {
            ++callbacks;
            CHECK(!cache.Bind());
            CHECK(!cache.PackageFactories());
            CHECK(!cache.GeneratedFactories());
        };
        cache.BeginClear(full); cache.EndClear();
        // Loading opens before the old entity-deletion notification arrives.
        REQUIRE(cache.Bind());
        CHECK(cache.SceneDeleted());
        CHECK(callbacks==1 && cache.Bind() && cache.PackageFactories());
    }
}

TEST(HandIns_IndependentCopiesAndContestedNativeSelection) {
    HandInCandidates c;
    CHECK(c.Allow());
    c.Placed(false,false); // A physical instance in the scene, before the pickup.
    CHECK(!c.Allow());
    c.Placed(true,true);
    CHECK(c.Allow());
    c.Placed(false,false); // Another 47's physically separate instance.
    CHECK(c.Allow());
    c.Placed(true,false); // Native selector could pick either local copy.
    CHECK(!c.Allow());
    HandInCandidates mirror;
    mirror.Unplaced(true);
    CHECK(!mirror.Allow());
    HandInCandidates native;
    native.Unplaced(false);
    CHECK(native.Allow());
}

TEST(HandIns_HostAwardsOnePhysicalCopyBeforeEitherRoleCanGiveIt) {
    for (bool guestFirst:{false,true}) {
        Duo d(3611+guestFirst);
        d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& winner=guestFirst ? d.clientWorld : d.hostWorld;
        auto& rival=guestFirst ? d.hostWorld : d.clientWorld;
        for (auto* side:{&winner,&rival}) {
            side->BindPlaced(false,{{91,1},{92,1}});
            side->handInCandidates={91,92};
        }
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.03,.095,.03,.045,false};
        winner.itemChanges={{91,ItemFlag_Taken,{}}};
        rival.itemChanges={{92,ItemFlag_Taken,{}}};
        d.Step(2,false);
        CHECK(winner.handInPermits==std::set<uint64_t>{91});
        CHECK(rival.handInPermits==std::set<uint64_t>{92});
        rival.itemChanges={{91,ItemFlag_Taken,{}}};
        d.Step(2,false);
        CHECK(!rival.handInPermits.contains(91) && winner.handInPermits.contains(91));
        winner.itemChanges={{91,0,{}}};
        d.Step(2,false);
        CHECK(!winner.handInPermits.contains(91) && !rival.handInPermits.contains(91));
        rival.itemChanges={{91,ItemFlag_Taken,{}}};
        d.Step(2,false);
        CHECK(!winner.handInPermits.contains(91) && rival.handInPermits.contains(91));
        d.client.Leave("bye",d.t);
        d.Step(2,false);
        CHECK(winner.handInPermits.empty() && rival.handInPermits.empty());
    }
}

TEST(HandIns_CompletedPhysicalTransferSurvivesResetRejoinAndSave) {
    for (bool guest:{true,false}) {
        Duo d(3770+guest); d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
        auto& user=guest ? d.clientWorld : d.hostWorld;
        auto& peer=guest ? d.hostWorld : d.clientWorld;
        for (auto* side:{&user,&peer}) {
            side->BindPlaced(false,{{91,11},{92,12}});
            side->handInCandidates={91,92};
            side->deviceView=1;
        }
        d.Start(); REQUIRE(d.StepUntilSynced(4));
        d.net->config={.03,.095,.03,.045,false};
        user.itemChanges={{91,ItemFlag_Taken,{}},{92,ItemFlag_Taken,{}}};
        d.Step(2,false);
        REQUIRE(user.handInAwards.size()==2);
        const auto grant=user.handInAwards.at(91);
        const auto other=user.handInAwards.at(92);
        MsgSceneDevice give{0,0,501,DeviceKind::HandIn,true,0,91,grant};
        auto gate=give; gate.first=gate.second=0;
        // An early animation, a later receipt in the same round trip and a
        // retry from the same observation must retire only the selected grant.
        constexpr uint64_t credential=0xACCE7414CF411DE8ull;
        REQUIRE(coop::access::Find(credential));
        peer.requiredFacts[503]={502};
        user.deviceChanges={gate,give,give,{0,0,502,DeviceKind::StoryPrerequisite,true},
                            {0,0,credential,DeviceKind::Intel,true}};
        d.Step(3,false);
        REQUIRE(peer.devices.contains(501));
        CHECK(peer.devices.at(501).first==91 && peer.devices.at(501).second==grant);
        CHECK(!user.handInPermits.contains(91) && user.handInAwards.at(92)==other);
        CHECK(peer.handInPermits.empty() && peer.devices.at(502).active);
        // An inventory debit is not proof that the recipient finished speaking.
        peer.prerequisiteState[502]=story::State::Set;
        d.Step(.5,false);
        CHECK(!peer.devices.contains(503));
        user.deviceChanges={{0,0,503,DeviceKind::StoryPrerequisite,true}};
        d.Step(2,false);
        REQUIRE(peer.devices.contains(503));
        peer.deviceView=0; d.Step(.2,false);
        peer.devices.clear(); peer.prerequisiteState.clear(); peer.deviceView=7;
        d.Step(.5,false);
        CHECK(peer.devices.contains(502) && !peer.devices.contains(503));
        peer.prerequisiteState[502]=story::State::Set;
        d.Step(.5,false);
        CHECK(peer.devices.contains(503) && !user.handInPermits.contains(91));
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        gate.active=false;
        user.deviceChanges={gate}; d.Step(2,false);
        CHECK(!peer.devices.at(501).active && !user.handInPermits.contains(91));
        CHECK(peer.devices.at(credential).active && user.devices.at(credential).active);
        // A genuine later release allows a new pickup. Old receipts cannot
        // spend it even though the same side and placement ID are reused.
        user.itemChanges={{91,0,{}}}; d.Step(2,false);
        user.itemChanges={{91,ItemFlag_Taken,{}}}; d.Step(2,false);
        REQUIRE(user.handInAwards.contains(91));
        CHECK(user.handInAwards.at(91)!=grant);
        user.deviceChanges={give}; d.Step(2,false);
        CHECK(user.handInPermits.contains(91) && !peer.devices.at(501).active);
        REQUIRE(d.host.LoadSave(saved,true,true));
        d.Step(4,false);
        CHECK(!user.handInPermits.contains(91) && user.handInPermits.contains(92));
        CHECK(peer.devices.at(501).first==91 && peer.devices.at(502).active && peer.devices.contains(503));
        d.net->config={};
        d.client.Leave("test rejoin",d.t); d.Step(1,false);
        d.clientWorld.devices.clear();
        d.client.Join(d.net->Open(c_ClientEp),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(5)); d.Step(2,false);
        REQUIRE(d.clientWorld.devices.contains(501));
        CHECK(d.clientWorld.devices.at(501).first==91);
        CHECK(peer.devices.at(credential).active && user.devices.at(credential).active);
        CHECK(!user.handInPermits.contains(91) && user.handInPermits.contains(92));
    }
}

TEST(HandIns_GuestCannotSpendHostGrantOrInventAReceipt) {
    Duo d(3824); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    for (auto* side:{&d.hostWorld,&d.clientWorld}) {
        side->BindPlaced(false,{{17,1},{18,1}});
        side->handInCandidates={17,18};
        side->deviceView=1;
    }
    d.Start(); REQUIRE(d.StepUntilSynced(4));
    d.hostWorld.itemChanges={{17,ItemFlag_Taken,{}}};
    d.clientWorld.itemChanges={{18,ItemFlag_Taken,{}}}; d.Step(2,false);
    REQUIRE(d.hostWorld.handInAwards.contains(17) && d.clientWorld.handInAwards.contains(18));
    const auto grant=d.hostWorld.handInAwards.at(17);
    const auto guest=d.clientWorld.handInAwards.at(18);
    d.clientWorld.deviceChanges={{0,0,801,DeviceKind::HandIn,true,0,17,grant},
        {0,0,802,DeviceKind::HandIn,true,0,123,grant}};
    d.clientWorld.itemChanges={{18,ItemFlag_Taken|ItemFlag_Transferred,{}}};
    d.Step(2,false);
    CHECK(!d.hostWorld.devices.contains(801) && !d.hostWorld.devices.contains(802));
    CHECK(d.hostWorld.handInAwards.at(17)==grant && d.clientWorld.handInAwards.at(18)==guest);
    // Two recipients cannot consume the same award.
    d.clientWorld.deviceChanges={{0,0,803,DeviceKind::HandIn,true,0,18,guest},
        {0,0,804,DeviceKind::HandIn,true,0,18,guest}};
    d.Step(2,false);
    CHECK(d.hostWorld.devices.contains(803) && !d.hostWorld.devices.contains(804));
    CHECK(!d.clientWorld.handInPermits.contains(18));
}

TEST(HandIns_ReleaseAndRetakeNeedANewHostGrant) {
    Duo d(3617);
    d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    for (auto* side:{&d.hostWorld,&d.clientWorld}) {
        side->BindPlaced(false,{{91,1},{92,1}});
        side->handInCandidates={91,92};
    }
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    d.clientWorld.itemChanges={{91,ItemFlag_Taken,{}},{92,ItemFlag_Taken,{}}};
    d.Step(1,false);
    REQUIRE(d.clientWorld.handInPermits.size()==2);
    d.net->config.cut=true;
    d.clientWorld.itemChanges={{91,0,{}},{91,ItemFlag_Taken,{}}};
    d.Step(.4,false);
    CHECK(!d.clientWorld.handInPermits.contains(91));
    CHECK(d.clientWorld.handInPermits.contains(92));
    d.net->config.cut=false;
    d.Step(3,false);
    CHECK(d.clientWorld.handInPermits.size()==2);
    CHECK(d.hostWorld.handInPermits.empty());
}

TEST(SceneResources_DeletionFollowsItsOriginalContextAfterMenuOrNextMission) {
    struct Owned {
        std::function<void()> closing;
        ~Owned() { if (closing) closing(); }
    };
    SceneResources<Owned,Owned> cache;
    int a=0,b=0,c=0,old=0,current=0,stock=0;
    for (bool withMenu:{false,true}) {
        REQUIRE(cache.Bind(&a));
        cache.PackageFactories()->closing=[&]{++stock;};
        cache.GeneratedFactories()->closing=[&]{++old; CHECK(!cache.Bind(&c));};
        CHECK(cache.AcceptsClear(&a,&b));
        CHECK(!cache.AcceptsClear(&c,&a));
        cache.BeginClear(false);
        CHECK(cache.EndClear());
        if (withMenu) {
            REQUIRE(cache.Bind(&b));
            cache.GeneratedFactories()->closing=[&]{++current;};
        }
        CHECK(!cache.SceneDeleted(&c));
        CHECK(cache.SceneDeleted(&a));
        CHECK(!cache.SceneDeleted(&a));
        CHECK(current==0);
        if (withMenu) {
            cache.BeginClear(true); cache.EndClear();
            CHECK(cache.AfterClear());
        }
    }
    CHECK(old==2 && current==1 && stock==2);
}

TEST(StoryRoute_NativeReadbackAndRetryAcrossStableAndRejectedBranches) {
    using S=story::State;
    const uint64_t ids[]={1,2};
    for (auto a:{S::Unknown,S::Clear,S::Set}) for (auto b:{S::Unknown,S::Clear,S::Set}) {
        auto actual=story::CurrentMember(ids,[&](auto id){return id==1?a:b;});
        CHECK(actual==(a==S::Set && b==S::Clear ? 1 : a==S::Clear && b==S::Set ? 2 : 0));
    }
    story::BranchDelivery d;
    d.Select(2,7,0);
    CHECK(!d.Due(0,0)); CHECK(d.Due(1,0)); CHECK(!d.Due(1,.2));
    CHECK(d.Due(1,1.)); CHECK(d.Due(1,3.)); CHECK(!d.Due(1,30.));
    CHECK(!d.Due(2,31.) && !d.Due(2,34.));
    CHECK(!d.Due(1,35.) && d.Due(1,35.5));
    d.Select(1,8,36.); CHECK(!d.Due(1,36.)); CHECK(!d.Due(2,37.));
    CHECK(d.Due(2,37.4));
}

TEST(SharedSwitch_OnlyAcceptWitnessedActionFromLivePreviousBranch) {
    const story::SwitchEdge edge{18,7,9,true};
    CHECK(edge.Matches(18,9,55,7));
    CHECK(story::CanChangeBranch(7,7,9));
    CHECK(story::CanChangeBranch(7,9,9)); // native host action already arrived
    CHECK(!story::CanChangeBranch(7,12,9)); // broken while choice was in flight
    CHECK(!edge.Matches(18,9,0,7));
    CHECK(!edge.Matches(19,9,55,7));
    CHECK(!edge.Matches(18,7,55,7));
    CHECK(!edge.Matches(18,9,55,12));
    CHECK(edge.FinishedPlayback(9,7,true));
    CHECK(!edge.FinishedPlayback(9,7,false));
    CHECK(!edge.FinishedPlayback(9,12,true));
}

TEST(SharedSwitch_ForwardersDeduplicateAndRequireReadbackBeforeTimeout) {
    story::SwitchReceipt r;
    const story::SwitchEdge on{18,7,9},off{18,9,7};
    r.Observe(on,10);
    CHECK(!r.Consume(1,9,11));
    r.Arm(7,11);
    r.Observe(off,20);
    CHECK(!r.Waiting(11,21));
    r.Observe(on,50);
    CHECK(!r.Consume(11,7,51));
    CHECK(!r.Consume(12,9,52));
    CHECK(r.Consume(11,9,53));
    r.Observe(on,55);
    CHECK(!r.Consume(11,9,56));
    CHECK(!r.Waiting(11,2050));
    r.Observe(on,2051);
    r.Arm(7,12);
    CHECK(!r.Consume(12,9,2052)); // same state, different visit
    r.Arm(9,13);
    r.Observe(off,2060);
    CHECK(!r.Consume(13,7,4060));
}

TEST(StoryRoute_BothPlayersFollowAcceptedBranchesAcrossStreamingAndRestore) {
    for (const auto& scene:{c_Sapienza,c_Paris}) {
        Duo d(3707);
        d.HostLoads(scene,4); d.ClientLoads(scene,4,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        const MsgSceneDevice normal{0,0,301,DeviceKind::StoryRoute,true,0,401};
        auto branch=normal; branch.first=402;
        auto nested=normal; nested.key=302; nested.first=403; nested.second=402;
        host.deviceChanges={normal}; d.Step(.5,false);
        REQUIRE(guest.devices.at(301).first==401);
        guest.deviceChanges={branch}; d.Step(.4,false);
        CHECK(host.devices.at(301).first==401);
        const auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
        guest.missingDevices={301,302}; guest.deviceView=2;
        host.deviceChanges={branch,nested}; d.Step(.6,false);
        CHECK(guest.devices.at(301).first==401 && !guest.devices.contains(302));
        guest.missingDevices.clear(); guest.deviceView=3; d.Step(.7,false);
        CHECK(guest.devices.at(301).first==402 && guest.devices.at(302).second==402);
        host.restoredRoutes.clear(); host.deviceView=2; d.Step(.3,false);
        CHECK(std::find(host.restoredRoutes.begin(),host.restoredRoutes.end(),301)!=host.restoredRoutes.end());
        REQUIRE(d.host.LoadSave(saved,true,true)); d.Step(2,false);
        CHECK(host.devices.at(301).first==401 && guest.devices.at(301).first==401);
    }
}

TEST(StoryRoute_GuestConversationRequiresAuthoredEdgeAndNativeAcceptance) {
    Duo d(3720); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld; host.deviceView=guest.deviceView=1;
    host.conversationChoices={{801,{600,701}},{802,{600,702}}};
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,700}};
    d.Step(.5,false);
    guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,701,802}};
    d.Step(.5,false); CHECK(host.devices.at(600).first==700);
    host.missingDevices.insert(600);
    guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,701,801}};
    d.Step(1.,false); CHECK(host.devices.at(600).first==700);
    host.missingDevices.clear(); host.deviceView=3; d.Step(2.,false);
    REQUIRE(guest.devices.at(600).first==701 && host.devices.at(600).first==701);
    host.rejectedBranches.insert(702);
    guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,702,802}};
    d.Step(4.,false); CHECK(host.devices.at(600).first==701);
    host.rejectedBranches.clear(); host.missingDevices.insert(600);
    guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,702,802}};
    d.Step(.5,false); host.missingDevices.clear();
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,703}};
    d.Step(2.,false); CHECK(guest.devices.at(600).first==703);
}

TEST(StoryRoute_ProtocolSeparatesGuestIntentFromCanonicalState) {
    MsgSceneDevice selection{3,5,11,DeviceKind::StoryRoute,true,0,12,13};
    MsgWorldBatch batch,decoded;
    batch.receipt={3,17}; batch.actions={selection};
    CHECK(!Decode(Encode(batch),decoded));
    selection.kind=DeviceKind::StoryChoice; batch.actions={selection};
    REQUIRE(Decode(Encode(batch),decoded)); CHECK(decoded.actions.size()==1);
    selection.second=selection.first; CHECK(!selection.Valid());
    selection.kind=DeviceKind::StoryRoute; selection.second=0; CHECK(selection.Valid());
    selection.first=selection.key; CHECK(!selection.Valid());
}

TEST(StoryRoute_ReturnToSameParentRequiresFreshChildVisit) {
    Duo d(3740); d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.deviceView=guest.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice grave{0,0,500,DeviceKind::StoryRoute,true,0,501};
    MsgSceneDevice golf=grave; golf.first=502;
    MsgSceneDevice leaving{0,0,510,DeviceKind::StoryRoute,true,0,512,501};
    host.deviceChanges={grave,leaving}; d.Step(.5,false);
    const auto oldChild=guest.devices.at(510).revision;
    host.deviceChanges={golf}; d.Step(.3,false);
    host.deviceChanges={grave}; d.Step(.3,false);
    guest.devices.erase(510); guest.deviceView=2; d.Step(.5,false);
    CHECK(!guest.devices.contains(510)); // Prior visit's late leaving phase is dormant.
    host.deviceChanges={leaving}; d.Step(.5,false);
    REQUIRE(guest.devices.contains(510));
    CHECK(guest.devices.at(510).revision>guest.devices.at(500).revision);
    CHECK(guest.devices.at(510).revision>oldChild);
}

TEST(SceneResources_DeletionBeforeClearOnClosedLoadingContext) {
    struct Owned { int* drops=nullptr; ~Owned(){ if (drops) ++*drops; } };
    struct Package : Owned { SceneRequestSlot<Owned> inFlight; };
    for (bool generated:{false,true}) {
        int owner=0,foreign=0,stock=0,helpers=0,active=0;
        SceneResources<Package,Owned> cache;
        REQUIRE(cache.Bind(&owner));
        auto* bank=cache.PackageFactories(); bank->drops=&stock;
        auto nativeCall=bank->inFlight.Acquire(); nativeCall->drops=&active;
        if (generated) cache.GeneratedFactories()->drops=&helpers;
        CHECK(!cache.SceneDeleted(&owner)); // A live instance still uses its factories.
        cache.CloseAccess(); // Native load begins and its delete callback precedes ClearScene.
        CHECK(!cache.SceneDeleted(&foreign) && stock==0 && helpers==0);
        CHECK(cache.SceneDeleted(&owner));
        CHECK(stock==1 && helpers==int(generated) && active==0);
        CHECK(!cache.SceneDeleted(&owner) && !cache.PackageFactories());
        cache.BeginClear(false); CHECK(!cache.EndClear());
        nativeCall.reset(); CHECK(active==1);
        CHECK(cache.Bind(&foreign) && cache.GeneratedFactories()->drops==nullptr);
    }
}

TEST(StoryRoute_GuestChoiceAcrossFirstHostBinding) {
    for (bool intervening:{false,true}) {
        Duo d(3741); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        host.conversationChoices={{801,{600,701}}};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        host.missingDevices.insert(600);
        guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,701,801}};
        d.Step(.3,false);
        host.missingDevices.clear(); host.deviceView=2;
        host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,700}};
        d.Step(.3,false);
        if (intervening) host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,703}};
        d.Step(2,false);
        const uint64_t expected=intervening ? 703 : 701;
        REQUIRE(host.devices.contains(600) && guest.devices.contains(600));
        CHECK(host.devices.at(600).first==expected && guest.devices.at(600).first==expected);
    }
}

TEST(StoryRoute_SeparateGuestChoicesCompeteAfterNativeValidation) {
    Duo d(3742); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.deviceView=guest.deviceView=1;
    host.conversationChoices={{801,{600,701}}};
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,700}};
    d.Step(.5,false);
    guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,701,802},
                         {0,0,600,DeviceKind::StoryChoice,true,0,701,801}};
    d.Step(2,false);
    CHECK(guest.devices.at(600).first==701 && host.devices.at(600).first==701);
}

TEST(StoryRoute_TalkButtonRequiresLocalStartExecutionAndAcceptance) {
    for (bool executedFirst:{false,true}) {
        story::DialoguePress use;
        CHECK(!use.Finish(500,executedFirst));
        use.Begin(1000,false);
        CHECK(!use.Finish(1010,true) && !use.Finish(1020,false));
        use.Begin(2000,true);
        CHECK(!use.Finish(2200,executedFirst));
        CHECK(!use.Finish(2200,executedFirst)); // duplicate intermediate notification
        CHECK(use.Finish(2201,!executedFirst));
        CHECK(!use.Finish(2202,executedFirst));
        use.Begin(3000,true);
        CHECK(!use.Finish(3100,executedFirst));
        use={}; // interrupted or a different scene
        CHECK(!use.Finish(3200,!executedFirst));
        use.Begin(4000,true);
        CHECK(!use.Finish(4100,executedFirst) && !use.Finish(15001,!executedFirst));
    }
}

TEST(StoryRoute_PlayerBeginsMeetingAndHostFinishesEachPhase) {
    for (bool guestStarts:{false,true}) {
        Duo d(3861); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        host.conversationChoices={{801,{600,701}}};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice phase{0,0,600,DeviceKind::StoryRoute,true,0,700};
        host.deviceChanges={phase}; d.Step(.5,false);
        phase.first=701;
        if (guestStarts) guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,701,801}};
        else host.deviceChanges={phase};
        d.Step(.6,false);
        REQUIRE(host.devices.at(600).first==701 && guest.devices.at(600).first==701);
        guest.deviceChanges={{0,0,600,DeviceKind::StoryChoice,true,0,702,801}};
        d.Step(.5,false); CHECK(host.devices.at(600).first==701);
        for (auto next:{702u,703u,704u}) {
            phase.first=next; host.deviceChanges={phase}; d.Step(.5,false);
            CHECK(host.devices.at(600).first==next && guest.devices.at(600).first==next);
        }
    }
}

TEST(StoryRoute_HostAdvanceDuringGuestConversationKeepsTheNewerPhase) {
    Duo d(3862); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.deviceView=guest.deviceView=1;
    host.conversationChoices={{801,{600,701}}};
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,700}};
    d.Step(.5,false);
    const auto atStart=guest.devices.at(600).revision;
    host.deviceChanges={{0,0,600,DeviceKind::StoryRoute,true,0,704}};
    d.Step(.5,false); REQUIRE(guest.devices.at(600).revision>atStart);
    guest.deviceChanges={{0,atStart,600,DeviceKind::StoryChoice,true,0,701,801}};
    d.Step(.6,false);
    CHECK(guest.devices.at(600).first==704 && host.devices.at(600).first==704);
}

TEST(StoryRoute_PendingChildChoiceCannotActAcrossParentVisits) {
    for (bool reenter:{false,true}) {
        Duo d(3901);
        d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        host.conversationChoices={{801,{610,712}}};
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice parent{0,0,600,DeviceKind::StoryRoute,true,0,700};
        MsgSceneDevice initial{0,0,610,DeviceKind::StoryRoute,true,0,710,700};
        host.deviceChanges={parent,initial}; d.Step(.5,false);
        const auto oldChild=guest.devices.at(610).revision;
        host.missingDevices.insert(610);
        guest.deviceChanges={{0,oldChild,610,DeviceKind::StoryChoice,true,0,712,801}};
        d.Step(.4,false);
        parent.first=701; host.deviceChanges={parent}; d.Step(.4,false);
        if (reenter) {
            parent.first=700; host.deviceChanges={parent}; d.Step(.4,false);
        }
        host.missingDevices.clear(); d.Step(2,false);
        CHECK(host.nativeChoiceWrites==0);
        CHECK(host.devices.at(610).first==710 && guest.devices.at(610).first==710);
        if (reenter) {
            host.deviceChanges={initial}; d.Step(.4,false);
            REQUIRE(guest.devices.at(610).revision>oldChild);
            guest.deviceChanges={{0,guest.devices.at(610).revision,610,DeviceKind::StoryChoice,true,0,712,801}};
            d.Step(.6,false); CHECK(guest.devices.at(610).first==712);
        }
    }
}

TEST(Profession_CurrentWearReplacesLateOutfitAndSurvivesHeartbeat) {
    for (bool guest:{true,false}) {
        Duo d(4010+guest);
        d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
        auto& from=guest?d.clientWorld:d.hostWorld;
        auto& to=guest?d.hostWorld:d.clientWorld;
        from.life=to.life=100;
        d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
        d.net->config.minLatency=d.net->config.maxLatency=.38;
        from.outfit={"old-kit",0,1}; d.Step(.04,false);
        const auto first=from.wearStamp;
        d.net->config.minLatency=d.net->config.maxLatency=.01;
        from.outfit={"new-kit",1,2}; d.Step(.09,false);
        REQUIRE(from.localProfession=="new-kit");
        // Reliable messages flush in sender order after the delayed datagram.
        d.Step(.5,false);
        REQUIRE(to.peerProfession=="new-kit");
        CHECK(from.wearStamp>first);
        const auto stamp=from.wearStamp;
        d.Step(6.,false);
        CHECK(to.peerProfession=="new-kit" && to.remoteOutfit==from.outfit);
        CHECK(from.wearStamp==stamp);
        // A known visual can originate from a parent kit. It cannot grant a profession.
        from.exactKit=""; d.Step(.3,false);
        CHECK(to.peerProfession.empty() && to.remoteOutfit==from.outfit);
        from.exactKit="exact-kit"; d.Step(.3,false);
        CHECK(to.peerProfession=="exact-kit");
        from.life=0; d.Step(.6,false);
        CHECK(to.peerProfession.empty());
        d.client.Leave("test",d.t); d.Step(.6,false);
        CHECK(from.peerProfession.empty() && to.peerProfession.empty());
    }
}

TEST(Profession_QueuedStoryChoiceNeedsTheSameWearEvenAfterChangingBack) {
    Duo d(4020);
    d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.life=guest.life=100;
    host.deviceView=guest.deviceView=1;
    host.conversationChoices={{801,{610,712}}};
    guest.outfit={"bodyguard",0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.4,false);
    host.deviceChanges={{0,0,610,DeviceKind::StoryRoute,true,0,710}};
    d.Step(.5,false);
    MsgSceneDevice choice{0,guest.devices.at(610).revision,610,DeviceKind::StoryChoice,true,0,712,801};
    choice.wearRevision=guest.wearStamp;
    REQUIRE(choice.wearRevision!=0 && host.peerProfession=="bodyguard");
    host.missingDevices.insert(610);
    guest.deviceChanges={choice}; d.Step(.35,false);
    guest.outfit.repositoryId="tourist"; d.Step(.3,false);
    guest.outfit.repositoryId="bodyguard"; d.Step(.3,false);
    host.missingDevices.clear(); d.Step(1.5,false);
    CHECK(host.nativeChoiceWrites==0 && guest.devices.at(610).first==710);
    choice.wearRevision=guest.wearStamp;
    guest.deviceChanges={choice}; d.Step(.8,false);
    CHECK(host.nativeChoiceWrites==1 && guest.devices.at(610).first==712);
}

TEST(Profession_StoryReceiptCanArriveBeforeTheWearUpdate) {
    Duo d(4030);
    d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    host.life=guest.life=100;
    host.deviceView=guest.deviceView=1;
    host.conversationChoices={{801,{610,712}}};
    guest.outfit={"tourist",0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.4,false);
    host.deviceChanges={{0,0,610,DeviceKind::StoryRoute,true,0,710}};
    d.Step(.5,false);
    MsgSceneDevice choice{0,guest.devices.at(610).revision,610,DeviceKind::StoryChoice,true,0,712,801};
    choice.wearRevision=guest.wearStamp+1;
    guest.deviceChanges={choice}; d.Step(.35,false);
    CHECK(host.nativeChoiceWrites==0);
    guest.outfit.repositoryId="bodyguard"; d.Step(1.3,false);
    CHECK(host.nativeChoiceWrites==1 && guest.devices.at(610).first==712);
}

TEST(Profession_IndependentNativeObjectivesOnEitherPlayerAndSceneRetirement) {
    Duo d(4040);
    d.HostLoads(c_Miami,3); d.ClientLoads(c_Miami,3,0);
    auto& h=d.hostWorld; auto& g=d.clientWorld;
    h.life=g.life=100;
    h.outfit={"engineer",0,0}; g.outfit={"marshal",0,0};
    h.ownObjectiveConditions={211,201,211}; g.ownObjectiveConditions={302};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.6,false);
    const std::vector<uint64_t> both{201,211}, one{302}, other{212};
    REQUIRE(g.peerObjectiveConditions==both && h.peerObjectiveConditions==one);
    const auto hostWear=h.wearStamp, guestWear=g.wearStamp;
    h.ownObjectiveConditions={212};
    g.ownObjectiveConditions.clear(); d.Step(.5,false);
    CHECK(g.peerObjectiveConditions==other && h.peerObjectiveConditions.empty());
    CHECK(h.wearStamp==hostWear && g.wearStamp==guestWear);
    h.exactKit=""; d.Step(.5,false);
    CHECK(g.peerObjectiveConditions.empty() && g.remoteOutfit==h.outfit);
    h.exactKit="current"; d.Step(.5,false);
    CHECK(g.peerObjectiveConditions==other);
    d.HostLoads(c_Sapienza,1); d.Step(.5,false);
    CHECK(g.peerObjectiveConditions.empty() && h.peerObjectiveConditions.empty());
    h.ownObjectiveConditions.clear(); g.ownObjectiveConditions.clear();
    d.ClientLoads(c_Sapienza,1,0); REQUIRE(d.StepUntilSynced(3)); d.Step(.7,false);
    CHECK(g.peerObjectiveConditions.empty() && h.peerObjectiveConditions.empty());
}

TEST(Profession_InventoryCanChangeWithoutChangingDisguise) {
    Duo d(411);
    d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    auto& guest=d.clientWorld;
    d.hostWorld.life=guest.life=100;
    d.hostWorld.outfit={"suit",0,0}; guest.outfit={"suit",0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    const auto wear=guest.wearStamp;
    const uint64_t card=0xDB4E48BBBDF56AB2ull;
    const std::vector<uint64_t> held{card};
    guest.ownObjectiveConditions=held;
    d.Step(.4,false);
    CHECK(d.hostWorld.peerObjectiveConditions==held);
    CHECK(d.hostWorld.ownObjectiveConditions.empty());
    CHECK(guest.wearStamp==wear);
    guest.ownObjectiveConditions.clear();
    d.Step(.4,false);
    CHECK(d.hostWorld.peerObjectiveConditions.empty());
    CHECK(guest.wearStamp==wear);
}

TEST(Profession_RetireSceneDuringNativeConditionQuery) {
    Duo d(412);
    d.HostLoads(c_Sapienza,2); d.ClientLoads(c_Sapienza,2,0);
    d.hostWorld.life=d.clientWorld.life=100;
    d.hostWorld.outfit={"suit",0,0}; d.clientWorld.outfit={"suit",0,0};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    d.hostWorld.ownObjectiveConditions={77};
    bool retired=false;
    d.hostWorld.duringConditionQuery=[&] {
        retired=true;
        d.HostLoads(c_Miami,2);
        d.hostWorld.ownObjectiveConditions.clear();
    };
    d.Step(.6,false);
    REQUIRE(retired);
    CHECK(d.clientWorld.peerObjectiveConditions.empty());
    d.ClientLoads(c_Miami,2,0); REQUIRE(d.StepUntilSynced(3)); d.Step(.5,false);
    CHECK(d.clientWorld.peerObjectiveConditions.empty());
}

TEST(StoryApproach_ThresholdsHaveIndependentReceiptsForEachRouteVisit) {
    story::ApproachReceipt near,far;
    using S=story::State;
    CHECK(!near.Accept(0,8,S::Set));
    CHECK(!near.Accept(5,5,S::Set));
    CHECK(!near.Accept(5,7,S::Unknown));
    CHECK(near.Accept(5,8,S::Clear));
    CHECK(far.Accept(5,9,S::Set));
    CHECK(near.ForVisit(5)==S::Clear && far.ForVisit(5)==S::Set);
    CHECK(near.Accept(5,8,S::Clear) && !near.Accept(5,8,S::Set));
    CHECK(near.Accept(5,10,S::Set) && !near.Accept(5,8,S::Clear));
    CHECK(near.ForVisit(12)==S::Unknown && !near.Accept(12,10,S::Set));
    CHECK(near.Accept(12,13,S::Clear) && near.ForVisit(12)==S::Clear);
}

TEST(StoryApproach_HostOrdersTwoDistancesAcrossLeaveAndReturnOnTwoScenes) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4222); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice route{0,0,600,DeviceKind::StoryRoute,true,0,700};
        MsgSceneDevice near{0,0,610,DeviceKind::StoryRoute,true,0,710,700};
        MsgSceneDevice far{0,0,620,DeviceKind::StoryRoute,true,0,720,700};
        host.deviceChanges={route,near,far}; d.Step(.6,false);
        REQUIRE(guest.devices.contains(610) && guest.devices.contains(620));
        const auto initial=guest.devices.at(610).revision;
        // A guest reaching the closer point cannot finish the host's act.
        near.first=711; guest.deviceChanges={near}; d.Step(.4,false);
        REQUIRE(host.devices.at(610).first==710 && guest.devices.at(610).first==710);
        // The farther threshold passes while the nearer one is still false.
        far.first=721; host.deviceChanges={far}; d.Step(.4,false);
        CHECK(guest.devices.at(620).first==721 && guest.devices.at(610).first==710);
        host.deviceChanges={near}; d.Step(.4,false);
        REQUIRE(guest.devices.at(610).first==711);
        route.first=701; host.deviceChanges={route}; d.Step(.4,false);
        host.deviceChanges={far}; d.Step(.4,false);
        route.first=700; host.deviceChanges={route}; d.Step(.4,false);
        auto visit=guest.devices.at(600).revision;
        near.first=710; far.first=720; host.deviceChanges={far,near}; d.Step(.5,false);
        CHECK(guest.devices.at(610).revision>visit && guest.devices.at(610).revision>initial);
        CHECK(guest.devices.at(610).first==710 && guest.devices.at(620).first==720);
    }
}

TEST(StoryApproach_OptionalBindingsAreHostOnlyAtomicAndScopedToTheScene) {
    Duo d(4223); d.HostLoads(c_Paris,2); d.ClientLoads(c_Paris,2,0);
    auto& host=d.hostWorld; auto& guest=d.clientWorld;
    for (uint64_t id=1;id<=205;++id) host.localBindings.push_back(id);
    guest.localBindings={4000};
    d.Start(); REQUIRE(d.StepUntilSynced(3)); d.Step(.6,false);
    CHECK(guest.hostBindings==host.localBindings && host.hostBindings.empty());
    for (auto size:guest.bindingUpdates) CHECK(size==0 || size==205);
    host.localBindings={11,12}; d.Step(.4,false);
    CHECK(guest.hostBindings==host.localBindings);
    host.localBindings.clear(); d.Step(.4,false);
    CHECK(guest.hostBindings.empty());
    host.localBindings={18}; d.Step(.4,false);
    REQUIRE(guest.hostBindings==host.localBindings);
    d.HostLoads(c_Sapienza,2); host.localBindings.clear(); d.Step(.5,false);
    CHECK(guest.hostBindings.empty());
    d.ClientLoads(c_Sapienza,2,0); REQUIRE(d.StepUntilSynced(3)); d.Step(.4,false);
    CHECK(guest.hostBindings.empty());
}

TEST(StoryApproach_BindingWireRejectsInvalidPageBoundariesAndDuplicates) {
    using M=MsgSceneBindings;
    M decoded;
    auto valid=[&](M page) { return Decode(Encode(page),decoded); };
    CHECK(valid({4,1,0,1,{}}));
    CHECK(!valid({4,0,0,1,{}}) && !valid({0,1,0,1,{}}));
    CHECK(!valid({4,1,1,1,{}}) && !valid({4,1,0,2,{12,13}}));
    CHECK(!valid({4,1,1,2,{}}) && !valid({4,1,0,1,{12,12}}));
    CHECK(!valid({4,1,0,1,{12,9}}) && !valid({4,1,0,1,{0}}));
    CHECK(valid({4,1,1,2,{12,13}}));
}

TEST(StoryAct_PhaseReceiptsAreLocalToTheirVisitAndSequence) {
    story::PhaseReceipt grave,other;
    CHECK(!grave.Accept(0,3,200) && !grave.Accept(3,3,200) && !grave.Accept(3,4,0));
    CHECK(grave.Accept(3,4,200) && grave.Due(0.) && !grave.Due(.5));
    CHECK(!grave.Accept(3,4,201) && grave.Accept(3,4,200) && !grave.Due(.8));
    CHECK(grave.Due(1.) && grave.Due(3.) && !grave.Due(10.));
    CHECK(other.Accept(2,7,300) && other.Due(1.));
    CHECK(grave.Accept(3,8,202) && grave.Due(1.));
    grave.confirmed=true;
    CHECK(grave.Accept(3,8,202) && !grave.Due(100.) && !grave.Accept(10,8,202));
    CHECK(grave.Accept(10,11,200) && grave.Due(100.));
    CHECK(other.phase==300 && other.visit==2);
}

TEST(StoryAct_TwoScreenplaysKeepIndependentHostDecisionsAcrossStreamAndReentry) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4320); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice route{0,0,100,DeviceKind::StoryRoute,true,0,101};
        MsgSceneDevice other{0,0,200,DeviceKind::StoryRoute,true,0,201};
        MsgSceneDevice act{0,0,102,DeviceKind::StoryRoute,true,0,103,101};
        MsgSceneDevice parallel{0,0,202,DeviceKind::StoryRoute,true,0,203,201};
        host.deviceChanges={route,other,act,parallel};
        d.Step(.5,false);
        REQUIRE(guest.devices.at(102).first==103 && guest.devices.at(202).first==203);
        auto shortcut=act; shortcut.first=105;
        guest.deviceChanges={shortcut};
        d.Step(.3,false);
        CHECK(host.devices.at(102).first==103);
        guest.missingDevices.insert(102); guest.deviceView=2;
        host.deviceChanges={shortcut};
        parallel.first=204; host.deviceChanges.push_back(parallel);
        d.Step(.5,false);
        CHECK(guest.devices.at(102).first==103 && guest.devices.at(202).first==204);
        guest.missingDevices.clear(); guest.deviceView=3; d.Step(.6,false);
        CHECK(guest.devices.at(102).first==105);
        const auto jump=guest.devices.at(102).revision;
        auto terminal=act; terminal.first=106; route.first=107;
        host.deviceChanges={terminal,route}; d.Step(.5,false);
        REQUIRE(host.devices.at(100).first==107);
        CHECK(host.devices.at(102).revision>jump && host.devices.at(100).revision>host.devices.at(102).revision);
        route.first=101; host.deviceChanges={route,act}; d.Step(.5,false);
        CHECK(guest.devices.at(102).first==103 && guest.devices.at(102).revision>guest.devices.at(100).revision);
        CHECK(guest.devices.at(202).first==204);
    }
}

TEST(StoryAct_HostRunsOnlyTheActivePerformerAfterTheGuestHadCustody) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4321); d.HostLoads(map,2); d.ClientLoads(map,2,0.f);
        d.hostWorld.player.pos={300,0,0}; d.clientWorld.player.pos={26,0,0};
        d.Start(); REQUIRE(d.StepUntilSynced(4)); d.Step(3,false);
        REQUIRE(d.host.Status().npcsOwnedByClient==2);
        // A guest classifying its local actor cannot make that an authority decision.
        d.clientWorld.npcs.at(0x1001).screenplayPerformer=true;
        d.hostWorld.npcs.at(0x1000).screenplayPerformer=true;
        d.Step(3,false);
        CHECK(d.host.Status().npcsOwnedByClient==1);
        CHECK(d.clientWorld.puppets.contains(0x1000) && d.hostWorld.puppets.contains(0x1001));
        d.hostWorld.npcs.at(0x1000).screenplayPerformer=false;
        d.Step(20,false);
        CHECK(d.host.Status().npcsOwnedByClient==2);
    }
}

TEST(Screenplay_NestedRebindRequiresEveryController) {
    using namespace coop::story;
    RetainedRoutes path;
    path.Link(4,3); path.Link(3,2); path.Link(1,0); path.Link(5,0);
    CHECK(!path.Contains(4) && !path.Contains(3) && !path.Contains(0));
    CHECK(path.Contains(1) && path.Contains(5));
    path.Link(2,1);
    CHECK(path.Contains(4));
    path.Link(1,4);
    CHECK(!path.Contains(1) && !path.Contains(4) && path.Contains(5));
}

TEST(Screenplay_RebindPreservesOnlyUnchangedSourcesInDispatchOrder) {
    using namespace coop::story;
    using S=ScreenplaySignal;
    int a{},b{},c{},d{},e{},f{};
    ScreenplaySignals prior,next;
    for (auto* q:{&prior,&next}) {
        q->Bind(&a,{S::Start,10,11});
        q->Bind(&b,{S::Cue,10,12});
        q->Bind(&c,{S::Start,20,21});
        q->Bind(&d,{S::Start,30,31});
    }
    prior.Bind(&e,{S::Start,40,41});
    next.Bind(&f,{S::Start,40,41});
    next.Bind(&d,{S::Start,30,32});
    prior.Reset(true,true);
    next.Reset(true,true);
    for (auto slot:{&a,&b,&c,&b,&d,&e,&a}) prior.Observe(slot,slot==&b ? S::Terminal : S::Start);
    CHECK(next.Resume(prior,[](auto edge){return edge.group!=20;})==4);
    std::vector<ScreenplayEdge> batch;
    REQUIRE(next.Drain(batch) && batch.size()==4);
    CHECK(batch[0].entry==11 && batch[1].entry==12 && batch[2].entry==12 && batch[3].entry==11);
    CHECK(next.Drain(batch) && batch.empty());
    next.Reset(false,true);
    CHECK(next.Resume(prior,[](auto){return true;})==0);
}

TEST(Screenplay_RebindCarriesOnlyMatchingGuestAcknowledgements) {
    using namespace coop::story;
    using S=ScreenplaySignal;
    int a{},b{},c{};
    ScreenplaySignals prior,next;
    for (auto* q:{&prior,&next}) {
        q->Bind(&a,{S::Start,10,11});
        q->Bind(&b,{S::Start,10,12});
        q->Bind(&c,{S::Start,20,21});
        q->Reset(false,true);
    }
    prior.Expect(&a,8); prior.Expect(&b,9); prior.Expect(&c,11);
    prior.Observe(&a,S::Start); prior.Observe(&c,S::Start);
    CHECK(next.Resume(prior,[](auto edge){return edge.group==10;})==2);
    CHECK(next.Accepted(&a,8) && !next.Accepted(&b,9) && !next.Accepted(&c,11));
    next.Observe(&b,S::Start);
    CHECK(next.Accepted(&b,9));
    next.Reset(false,false);
    CHECK(!next.Resume(prior,[](auto){return true;}));
    CHECK(!next.Accepted(&a,8));
}

TEST(Screenplay_SmallerIndexNeverPublishesOnlyPartOfAnOverflowedBatch) {
    using namespace coop::story;
    using S=ScreenplaySignal;
    int slots[300]{};
    ScreenplaySignals prior,next;
    for (int i=0;i<300;++i) prior.Bind(&slots[i],{S::Cue,5,uint64_t(i+1)});
    next.Bind(slots,{S::Cue,5,1});
    prior.Reset(true,true);next.Reset(true,true);
    for (int i=0;i<257;++i) prior.Observe(slots,S::Terminal);
    CHECK(next.Resume(prior,[](auto){return true;})==0);
    std::vector<ScreenplayEdge> batch;
    CHECK(!next.Drain(batch) && batch.empty());
    next.Observe(slots,S::Terminal);
    CHECK(next.Drain(batch) && batch.size()==1);
}

TEST(World_InventoryReindexRetainsOnlyRunningOriginalAction) {
    int a{},h{},c{},replacement{};
    ActionConflicts index;
    index.Bind(20,&a,&h,&c);
    auto* use=index.Find(20);
    REQUIRE(use);
    use->Start(1);
    auto ticket=index.Observe(20,&a,700,2);
    use->Accept(800,6,3);
    for (unsigned i=1;i<=7;++i) {
        auto old=index.Detach();
        index.Bind(20,&a,&h,&c);
        REQUIRE(index.Resume(old,20,i*1000));
        CHECK(index.Find(20)->Lost(700,i*1000));
    }
    auto prior=index.Detach();
    index.Bind(20,&a,&h,&replacement);
    CHECK(!index.Resume(prior,20,7001));
    index.Clear();
    index.Bind(20,&a,&h,&c);
    CHECK(!index.Resume(prior,20,8001));
    REQUIRE(index.Resume(prior,20,7001));
    index.Find(20)->Complete(1,7002);
    CHECK(index.Skip(&c,1,7003));
    int seen=0;
    index.DrainRetained([&](auto,auto item,auto stamp,auto){++seen;CHECK(item==700 && stamp==ticket);});
    CHECK(seen==1);
    auto done=index.Detach();
    index.Bind(20,&a,&h,&c);
    CHECK(!index.Resume(done,20,7004) && !index.Skip(&c,1,7004));
    CHECK(index.Observe(20,&a,700,7005)!=ticket);
}

TEST(World_InventoryReindexRejectsAmbiguousAndReplacedConsumer) {
    int a{},h{},c{},other{};
    ActionConflicts index;
    index.Bind(20,&a,&h,&c);
    index.Observe(20,&a,700,1);
    auto prior=index.Detach();
    index.Bind(20,&a,&h,&c);
    index.Bind(21,&other,&h,nullptr);
    CHECK(!index.Resume(prior,20,2));
    index.Clear();index.Bind(20,&a,&other,&c);
    CHECK(!index.Resume(prior,20,3));
    index.Clear();index.Bind(20,&a,&h,&c);
    CHECK(!index.Resume(prior,20,402));
    REQUIRE(index.Resume(prior,20,401));
    auto* use=index.Find(20);
    use->Start(401);
    use->Accept(800,4,402);
    CHECK(use->Lost(700,402));
}

TEST(Screenplay_RecordsNativeStartsInOrderAndRejectsSharedEmitters) {
    using namespace coop::story;
    int a{},b{},collision{};
    ScreenplaySignals input;
    ScreenplayEdge first{ScreenplaySignal::Start,50,51},second{ScreenplaySignal::Start,50,52};
    input.Bind(&a,first); input.Bind(&b,second);
    input.Bind(&collision,first); input.Bind(&collision,second);
    input.Reset(true,true);
    input.Observe(&a,ScreenplaySignal::Terminal);
    input.Observe(&collision,ScreenplaySignal::Start);
    for (auto object:{&a,&a,&b,&a}) input.Observe(object,ScreenplaySignal::Start);
    std::vector<ScreenplayEdge> batch;
    REQUIRE(input.Drain(batch));
    REQUIRE(batch.size()==3);
    CHECK(batch[0]==first && batch[1]==second && batch[2]==first);
    REQUIRE(input.Drain(batch));
    CHECK(batch.empty());
}

TEST(Screenplay_RetiredOrOverflowedSignalBatchNeverReplaysAPartialRoute) {
    using namespace coop::story;
    int a{},b{};
    ScreenplaySignals input;
    input.Bind(&a,{ScreenplaySignal::Member,1,2});
    input.Bind(&b,{ScreenplaySignal::Member,1,3});
    input.Reset(true,true);
    for (int i=0;i<257;++i) input.Observe(i%2 ? &a : &b,ScreenplaySignal::Member);
    std::vector<ScreenplayEdge> batch;
    CHECK(!input.Drain(batch));
    CHECK(batch.empty());
    input.Observe(&a,ScreenplaySignal::Member);
    input.Reset(false,false);
    CHECK(input.Drain(batch) && batch.empty());
    input.Reset(true,true);
    input.Observe(&a,ScreenplaySignal::Member);
    CHECK(input.Drain(batch) && batch.size()==1);
}

TEST(Screenplay_GuestUsesOnlyItsDispatchedNativeRevisionAsFeedback) {
    using namespace coop::story;
    int a{},b{};
    ScreenplaySignals input;
    input.Bind(&a,{ScreenplaySignal::Start,50,51});
    input.Bind(&b,{ScreenplaySignal::Start,50,52});
    input.Reset(false,true);
    input.Observe(&a,ScreenplaySignal::Start);
    CHECK(!input.Accepted(&a,6));
    input.Expect(&a,6);
    input.Observe(&b,ScreenplaySignal::Start);
    input.Observe(&a,ScreenplaySignal::Member);
    CHECK(!input.Accepted(&a,6));
    input.Observe(&a,ScreenplaySignal::Start);
    CHECK(input.Accepted(&a,6) && !input.Accepted(&a,7));
    input.Expect(&a,7);
    CHECK(!input.Accepted(&a,6) && !input.Accepted(&a,7));
    input.Reset(false,false);
    input.Observe(&a,ScreenplaySignal::Start);
    CHECK(!input.Accepted(&a,7));
    std::vector<ScreenplayEdge> batch;
    CHECK(input.Drain(batch) && batch.empty());
}

TEST(Screenplay_BranchReentryInvalidatesDescendantsInTheSameNativeFrame) {
    coop::story::ScreenplayVisits visits;
    visits.Seed(10,0,0,11,1);
    visits.Seed(20,10,11,21,2);
    visits.Seed(30,20,21,31,3);
    visits.Seed(40,0,0,41,4);
    CHECK(visits.Visit(30,31)==3 && !visits.Enter(30,31));
    REQUIRE(visits.Enter(10,12));
    CHECK(!visits.Visit(30,31) && !visits.Enter(20,22) && visits.Visit(40,41)==4);
    REQUIRE(visits.Enter(10,11));
    CHECK(!visits.Visit(20,21));
    REQUIRE(visits.Enter(20,21));
    REQUIRE(visits.Enter(30,31));
    CHECK(visits.Visit(30,31)>visits.Visit(20,21) && visits.Visit(20,21)>visits.Visit(10,11));
    CHECK(!visits.Visit(99,1));
}

TEST(Screenplay_MultipleNativeActsAndReturnBeforeNextPollTravelInOrder) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4501); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        MsgSceneDevice route{0,0,100,DeviceKind::StoryRoute,true,0,101};
        MsgSceneDevice start{0,0,110,DeviceKind::StoryRoute,true,0,111,101};
        auto shortcut=start; shortcut.first=112;
        auto leave=route; leave.first=102;
        host.captureStoryWrites=guest.captureStoryWrites=true;
        host.deviceChanges={route,start,shortcut,start,leave,route,shortcut};
        d.Step(.6,false);
        REQUIRE(guest.storyWrites.size()==7);
        REQUIRE(host.committedVisits.size()==4);
        CHECK(host.committedVisits[0]==host.committedVisits[1] && host.committedVisits[1]==host.committedVisits[2]);
        CHECK(host.committedVisits[3]>host.committedVisits[2] && guest.committedVisits.empty());
        uint32_t version=0;
        size_t i=0;
        for (auto expected:{route,start,shortcut,start,leave,route,shortcut}) {
            const auto& actual=guest.storyWrites[i++];
            CHECK(actual.key==expected.key && actual.first==expected.first && actual.revision>version);
            version=actual.revision;
        }
    }
}

TEST(Screenplay_QueuesBoundGuestPhasesUntilTheNativeStartArrives) {
    using namespace coop::story;
    PhasePlayback backlog;
    PhaseReceipt current;
    REQUIRE(backlog.Receive(current,4,5,50,0.));
    REQUIRE(backlog.Receive(current,4,6,51,.01));
    REQUIRE(backlog.Receive(current,4,7,52,.02));
    REQUIRE(backlog.Receive(current,4,7,52,.02));
    CHECK(!backlog.Receive(current,4,7,59,.02));
    CHECK(!backlog.Advance(current,.03,false) && current.phase==50);
    current.confirmed=true;
    CHECK(backlog.Advance(current,.04,false) && current.phase==51 && current.revision==6 && !current.confirmed);
    current.confirmed=true;
    CHECK(backlog.Advance(current,.04,false) && current.phase==52 && current.revision==7);
    CHECK(!backlog.Advance(current,1.,false));
}

TEST(Screenplay_RecoversNewestDecisionOnReentryTimeoutOrQueueLimit) {
    using namespace coop::story;
    PhasePlayback backlog;
    PhaseReceipt current;
    REQUIRE(backlog.Receive(current,1,2,20,0.));
    REQUIRE(backlog.Receive(current,1,3,21,.01));
    REQUIRE(backlog.Receive(current,1,4,22,.02));
    CHECK(backlog.Advance(current,.8,false) && current.phase==22);
    REQUIRE(backlog.Receive(current,1,5,23,.9));
    REQUIRE(backlog.Receive(current,6,7,24,1.));
    CHECK(current.phase==24 && !backlog.Advance(current,2.,false));
    CHECK(!backlog.Receive(current,1,3,21,2.));
    for (uint32_t rev=8;rev<=24;++rev)
        REQUIRE(backlog.Receive(current,6,rev,rev+100,2.));
    CHECK(current.phase==124 && current.revision==24);
    CHECK(!backlog.Advance(current,3.,false));
    REQUIRE(backlog.Receive(current,6,25,130,3.));
    REQUIRE(backlog.Receive(current,6,26,131,3.));
    backlog.Release(current);
    CHECK(current.phase==131 && !current.confirmed && !backlog.Advance(current,4.,false));
}

TEST(Screenplay_ConfirmedTerminalIsProjectedBeforeItsImmediateDestination) {
    using namespace coop::story;
    ScreenplayEdge act{ScreenplaySignal::Start,20,21};
    ScreenplayEdge leave{ScreenplaySignal::Member,10,12};
    ScreenplayEdge end{ScreenplaySignal::Terminal,20,22};
    const std::unordered_map<uint64_t,ScreenplayPlacement> groups{{20,{10,11,22,12,0,0,0}}};
    const std::vector<ScreenplayEdge> source{act,leave,end};
    for (bool completed:{true,false}) {
        ScreenplayVisits visits; visits.Seed(10,0,0,11,5);
        std::vector<ScreenplayEdge> projected;
        ReplayScreenplaySignals(source,visits,groups,[&](auto){return completed;},
            [&](auto edge){projected.push_back(edge);});
        const std::vector<ScreenplayEdge> expected=completed ?
            std::vector<ScreenplayEdge>{act,end,leave} : std::vector<ScreenplayEdge>{act,leave};
        CHECK(projected==expected);
    }
}

TEST(Screenplay_LateCompletionDoesNotFinishAnEarlierVisit) {
    using namespace coop::story;
    ScreenplayEdge enter{ScreenplaySignal::Member,10,11},leave{ScreenplaySignal::Member,10,12};
    ScreenplayEdge act{ScreenplaySignal::Start,20,21},end{ScreenplaySignal::Terminal,20,22};
    const std::unordered_map<uint64_t,ScreenplayPlacement> groups{{20,{10,11,22,12,0,0,0}}};
    ScreenplayVisits visits; visits.Seed(10,0,0,11,5);
    const std::vector<ScreenplayEdge> batch{act,leave,end,enter,act,leave,end};
    std::vector<ScreenplayEdge> output;
    ReplayScreenplaySignals(batch,visits,groups,[](auto){return true;},[&](auto e){output.push_back(e);});
    const std::vector<ScreenplayEdge> wanted{act,leave,enter,act,end,leave};
    CHECK(output==wanted);
}

TEST(Screenplay_RequiresSceneRouteAndIndependentEvidenceForATerminal) {
    using namespace coop::story;
    ScreenplayEdge enter{ScreenplaySignal::Member,10,11};
    ScreenplayEdge act{ScreenplaySignal::Start,20,21},end{ScreenplaySignal::Terminal,20,22};
    const std::unordered_map<uint64_t,ScreenplayPlacement> groups{{20,{10,11,22,0,0,0,0}}};
    ScreenplayVisits visits; visits.Seed(10,0,0,0,0);
    const std::vector<ScreenplayEdge> batch{act,end,enter,end,act};
    std::vector<ScreenplayEdge> output;
    ReplayScreenplaySignals(batch,visits,groups,[](auto){return true;},[&](auto e){output.push_back(e);});
    const std::vector<ScreenplayEdge> wanted{enter,act,end};
    CHECK(output==wanted);
}

TEST(Screenplay_TransientEffectsKeepTheirOwnCountAndDoNotDisplaceTheTerminal) {
    using namespace coop::story;
    ScreenplaySignals signals;
    ScreenplayEdge act{ScreenplaySignal::Start,20,21}, cue{ScreenplaySignal::Cue,20,90};
    ScreenplayEdge end{ScreenplaySignal::Terminal,20,22}, leave{ScreenplaySignal::Member,10,12};
    int a,c,t,l;
    signals.Bind(&a,act); signals.Bind(&c,cue); signals.Bind(&t,end); signals.Bind(&l,leave);
    signals.Reset(true,true);
    signals.Observe(&a,ScreenplaySignal::Start);
    signals.Observe(&c,ScreenplaySignal::Terminal); signals.Observe(&c,ScreenplaySignal::Terminal);
    signals.Observe(&t,ScreenplaySignal::Terminal);
    signals.Observe(&l,ScreenplaySignal::Member);
    signals.Observe(&c,ScreenplaySignal::Terminal);
    std::vector<ScreenplayEdge> batch, applied;
    REQUIRE(signals.Drain(batch));
    auto wanted=std::vector{act,cue,cue,end,leave,cue};
    CHECK(batch==wanted);
    ScreenplayVisits visits; visits.Seed(10,0,0,11,5);
    const std::unordered_map<uint64_t,ScreenplayPlacement> groups{{20,{10,11,22,12,0,0,0}}};
    ReplayScreenplaySignals(batch,visits,groups,[](auto){return true;},[&](auto e){applied.push_back(e);});
    CHECK(applied==wanted);
    applied.clear(); const std::vector late{cue};
    ReplayScreenplaySignals(late,visits,groups,[](auto){return true;},[&](auto e){applied.push_back(e);});
    CHECK(applied.empty());
}

TEST(Screenplay_EffectsWaitForTheirOwnConfirmedNativeActionAndExpire) {
    using namespace coop::story;
    ScreenplayEffects live;
    PhaseReceipt r; REQUIRE(r.Accept(3,4,50));
    live.Receive(3,4,80,0); live.Receive(3,4,81,0); live.Receive(3,5,82,.01);
    CHECK(!live.Take(r,.1));
    r.confirmed=true;
    CHECK(live.Take(r,.2)==80); CHECK(live.Take(r,.2)==81); CHECK(!live.Take(r,.2));
    REQUIRE(r.Accept(3,5,51)); r.confirmed=true; CHECK(live.Take(r,.3)==82);
    live.Receive(3,5,85,1.); CHECK(!live.Take(r,2.1));
    live.Receive(3,5,86,3.); REQUIRE(r.Accept(8,9,50)); r.confirmed=true;
    CHECK(!live.Take(r,3.1));
    for (unsigned i=0;i<34;++i) live.Receive(8,9,100+i,4.);
    CHECK(live.Take(r,4.1)==102);
    live.Clear(); CHECK(!live.Take(r,4.1));
}

TEST(Screenplay_LiveCuesAreOrderedHostOnlyAndNeverRestoredWithAMission) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4721); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.01,.035,.03,.1,false};
        MsgSceneDevice route{0,0,100,DeviceKind::StoryRoute,true,0,101};
        MsgSceneDevice act{0,0,110,DeviceKind::StoryRoute,true,0,111,101};
        auto terminal=act; terminal.first=112;
        MsgSceneDevice cue{0,0,110,DeviceKind::StoryCue,true,0,113,101};
        host.captureStoryWrites=true;
        host.deviceChanges={cue,route,act,cue,cue,terminal,cue};
        guest.deviceChanges={cue}; d.Step(2,false);
        REQUIRE(guest.pulses.size()==3 && host.pulses.empty());
        REQUIRE(host.storyWrites.size()==3);
        CHECK(guest.pulses[0].cueAnchor==host.storyWrites[1].revision);
        CHECK(guest.pulses[1].cueAnchor==guest.pulses[0].cueAnchor);
        CHECK(guest.pulses[1].revision>guest.pulses[0].revision);
        CHECK(guest.pulses[2].cueAnchor==host.storyWrites[2].revision);
        auto other=route; other.first=102;
        host.deviceChanges={other,route,cue}; d.Step(.6,false);
        CHECK(guest.pulses.size()==3);
        host.deviceChanges={act,cue}; d.Step(.6,false);
        REQUIRE(guest.pulses.size()==4);
        d.client.Leave("test reconnect",d.t); d.Step(1.,false);
        guest.devices.clear(); guest.pulses.clear();
        d.client.Join(d.net->Open({0x0A000002,50004}),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(6)); d.Step(2.,false);
        CHECK(guest.devices.at(110).first==111 && guest.pulses.empty());
    }
}

TEST(Screenplay_NetworkCueRequiresAnEpochAndAnOlderCausalRevision) {
    MsgSceneDevice local{0,0,10,DeviceKind::StoryCue,true,0,11,12},decoded;
    CHECK(local.Valid() && !Decode(Encode(local),decoded));
    local.epoch=3; local.revision=7; local.cueAnchor=5;
    CHECK(Decode(Encode(local),decoded) && decoded==local && decoded.Pulse());
    auto wrong=local; wrong.cueAnchor=7; CHECK(!Decode(Encode(wrong),decoded));
    wrong=local; wrong.cueAnchor=0; CHECK(!wrong.Valid());
    wrong=local; wrong.first=wrong.key; CHECK(!wrong.Valid());
    wrong=local; wrong.kind=DeviceKind::StoryRoute; CHECK(!wrong.Valid());
}


TEST(ActorVariation_SeparatesActorChoicesAndWaitsForTheirBindings) {
    for (const auto& map:{c_Paris,c_Sapienza}) {
        Duo d(4820); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.01,.035,.03,.1,false};
        MsgSceneDevice fast{0,0,ActorVariationKey(0x1000),DeviceKind::ActorVariation,true,0,501,0x1000};
        auto normal=fast; normal.first=502;
        MsgSceneDevice other{0,0,ActorVariationKey(0x1001),DeviceKind::ActorVariation,true,0,801,0x1001};
        host.deviceChanges={fast,other}; guest.deviceChanges={normal};
        d.Step(2,false);
        REQUIRE(guest.devices.at(fast.key).first==501 && guest.devices.at(other.key).first==801);
        guest.missingDevices.insert(fast.key); guest.deviceView=2;
        host.deviceChanges={normal}; d.Step(1.,false);
        REQUIRE(guest.devices.at(fast.key).first==501);
        guest.missingDevices.clear(); guest.deviceView=3; d.Step(1.,false);
        REQUIRE(guest.devices.at(fast.key).first==502);
        auto release=normal; release.active=false; release.first=0;
        host.deviceChanges={release}; d.Step(1.,false);
        REQUIRE(!guest.devices.at(fast.key).active);
        d.client.Leave("test reconnect",d.t); d.Step(1.,false);
        guest.devices.clear();
        d.client.Join(d.net->Open({0x0A000002,50004}),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(6)); d.Step(2.,false);
        CHECK(!guest.devices.at(fast.key).active && guest.devices.at(other.key).first==801);
    }
}

TEST(ActorVariation_ValidatesActorScopedDurableRecords) {
    MsgSceneDevice state{3,5,ActorVariationKey(100),DeviceKind::ActorVariation,true,0,301,100},decoded;
    REQUIRE(Decode(Encode(state),decoded) && decoded==state);
    CHECK(state.EnvironmentState() && !state.Pulse());
    auto other=state; other.second=101; CHECK(!other.Valid());
    other=state; other.active=false; CHECK(!other.Valid());
    other.first=0; CHECK(other.Valid() && Decode(Encode(other),decoded) && decoded==other);
    other=state; other.wearRevision=1; CHECK(!other.Valid());
    other=state; other.cueAnchor=1; CHECK(!other.Valid());
    other=state; other.first=state.key; CHECK(!other.Valid());
    other=state; other.capacity=2; CHECK(!other.Valid());
}

TEST(ActorVariation_OrdersInitialObservationsNativeOverridesAndAmbiguousChanges) {
    using Sample=coop::story::VariationSample;
    Sample::Choice a,b;
    Sample first; first.Add(501,a); first.Add(0,b);
    CHECK(first.Resolve({},false)==501);
    Sample next; next.Add(501,a); next.Add(801,b);
    CHECK(next.Resolve(501,false)==801);
    Sample both; both.Add(503,a); both.Add(802,b);
    CHECK(both.Resolve(801,false)==0);
    CHECK(both.Resolve(802,true)==802);
    Sample revoke; revoke.Add(501,a); revoke.Add(802,b);
    CHECK(revoke.Resolve(0,true)==0);
    Sample stale; stale.Add(501,a); stale.Add(802,b);
    CHECK(stale.Resolve(0,false)==0);
    Sample::Choice unknown, fresh;
    Sample unbound; unbound.Add({},unknown); unbound.Add(301,fresh);
    CHECK(!unbound.Resolve({},false));
    CHECK(unbound.Resolve(302,true)==302);
}


TEST(ActorVariation_UnreadableMarkersPreserveChangesAcrossTheWholeActor) {
    using Sample=coop::story::VariationSample;
    Sample::Marker a,b;
    auto poll=[&](Sample::Choice left, Sample::Choice right, Sample::Choice observed, bool input=false) {
        Sample scan;
        scan.Stage(left,a); scan.Stage(right,b);
        auto result=scan.Resolve(observed,input);
        scan.Commit(a,input); scan.Commit(b,input);
        return result;
    };
    CHECK(poll(501,0,{})==501);
    CHECK(!poll({},0,501));
    CHECK(poll(801,0,501)==801);
    CHECK(!poll(802,{},801));
    CHECK(poll(802,0,801)==802);
    CHECK(!poll({},0,802));
    CHECK(poll(0,0,802)==0);
    CHECK(poll(501,0,0)==501);
    CHECK(poll({},0,0,true)==0);
    CHECK(poll(801,0,0)==0);
    CHECK(!poll(802,{},0));
    CHECK(poll(802,903,0)==0);
    CHECK(poll(804,{},904,true)==904);
    CHECK(poll(804,903,904)==904);
}

TEST(ActorVariation_CheckpointRestoresLatestPresetAfterItsScreenplay) {
    Duo d(4821); d.HostLoads(c_Miami,2); d.ClientLoads(c_Miami,2,0);
    d.hostWorld.deviceView=d.clientWorld.deviceView=1;
    d.Start(); REQUIRE(d.StepUntilSynced(3));
    MsgSceneDevice act{0,0,100,DeviceKind::StoryRoute,true,0,101};
    MsgSceneDevice movement{0,0,ActorVariationKey(0x1000),DeviceKind::ActorVariation,true,0,301,0x1000};
    d.hostWorld.deviceChanges={act,movement}; d.Step(2,false);
    auto saved=d.host.CaptureSave(); REQUIRE(!saved.empty());
    auto next=movement; next.first=302;
    d.hostWorld.deviceChanges={next}; d.Step(.5,false);
    REQUIRE(d.clientWorld.devices.at(movement.key).first==302);
    REQUIRE(d.host.LoadSave(saved,true,true));
    d.Step(3,false);
    CHECK(d.hostWorld.devices.at(movement.key).first==301);
    CHECK(d.clientWorld.devices.at(movement.key).first==301);
}


TEST(ActorKeyword_PresenceRequiresBothIndexesAndUnambiguousName) {
    constexpr auto token=story::KeywordToken("local");
    int a=1,b=2,c=3;
    story::KeywordSnapshot s;
    s.Want(token,"local");
    s.Name(50,"other");
    CHECK(!s.Read(token,&a,&b));
    s.Name(7,"local");
    REQUIRE(s.Read(token,&a,&b));
    CHECK(!s.Read(token,&a,&b)->present);
    s.Member(7,&a,true);
    CHECK(!s.Read(token,&a,&b));
    s.Member(7,&a,false);
    REQUIRE(s.Read(token,&a,&b));
    CHECK(s.Read(token,&a,&b)->holder==&a);
    CHECK(s.Read(token,&a,&b)->id==7 && s.Read(token,&a,&b)->present);
    CHECK(!s.Read(token,&c,&c)->present);
    s.Member(7,&b,true); s.Member(7,&b,false);
    CHECK(!s.Read(token,&a,&b));
    CHECK(s.Read(token,&b,&b)->present);
    s.Name(23,"local");
    CHECK(!s.Read(token,&b,&b));
}

TEST(ActorKeyword_RejectVacatedRoleWrongProxyAndRetiredSlot) {
    using story::KeywordOwner;
    CHECK(KeywordOwner(1,2,2,false,0));
    CHECK(!KeywordOwner(1,2,0,false,2));
    CHECK(!KeywordOwner(1,2,1,true,0));
    CHECK(!KeywordOwner(1,2,2,true,3));
    CHECK(!KeywordOwner(1,2,3,true,1));
    CHECK(KeywordOwner(1,2,0,true,1));
    ActorRoster<int> roster;
    int actor=0,old=1,next=2;
    roster.Begin(); roster.Observe(123,&actor,&old,true); roster.Finish();
    const auto previous=roster.Instance(123,&actor,&old);
    REQUIRE(previous);
    roster.Begin(); roster.Observe(123,&actor,&next,true); roster.Finish();
    CHECK(!roster.Instance(123,&actor,&old));
    CHECK(roster.Instance(123,&actor,&next)!=previous);
    roster.Begin(); roster.Observe(123,&actor,&next,true); roster.Observe(123,&actor,&next,true); roster.Finish();
    CHECK(!roster.Instance(123,&actor,&next));
}

TEST(ActorKeyword_BudgetPerInstanceAndRevision) {
    story::KeywordDelivery d;
    CHECK(d.Due(17,18,false,1.));
    CHECK(!d.Due(17,18,false,1.01));
    CHECK(d.Due(17,18,false,1.25));
    CHECK(d.Due(17,18,false,1.75));
    CHECK(!d.Due(17,18,false,3.));
    CHECK(!d.Due(19,17,false,4.));
    CHECK(d.Due(19,18,false,4.));
    CHECK(d.Due(19,19,false,4.01));
    CHECK(!d.Due(19,19,true,6.));
    CHECK(!d.attempts);
}

TEST(ActorKeyword_WireRejectsSwappedActorAndGuestProposal) {
    auto token=story::KeywordToken("role");
    MsgSceneDevice state{3,0,story::ActorKeywordKey(29,token),DeviceKind::ActorKeyword,false,0,token,29};
    MsgSceneDevice decoded;
    REQUIRE(Decode(Encode(state),decoded));
    CHECK(decoded.HostOnlyState() && decoded.EnvironmentState() && !decoded.Pulse() && !decoded.active);
    auto other=state; other.second++; CHECK(!other.Valid());
    other=state; other.first++; CHECK(!other.Valid());
    other=state; other.flush=true; CHECK(!other.Valid());
    other=state; other.capacity=1; CHECK(!other.Valid());
    other=state; other.wearRevision=1; CHECK(!other.Valid());
    MsgWorldBatch input{{3,1},{state}},output;
    CHECK(!Decode(Encode(input),output));
}

TEST(ActorKeyword_RejoinRestoresRemovalAndCheckpointRewindsSeparateActors) {
    for (const auto& map:{c_Sapienza,c_Paris}) {
        Duo d(4822); d.HostLoads(map,2); d.ClientLoads(map,2,0);
        auto& host=d.hostWorld; auto& guest=d.clientWorld;
        host.deviceView=guest.deviceView=1;
        d.Start(); REQUIRE(d.StepUntilSynced(3));
        d.net->config={.01,.035,.03,.1,false};
        auto tag=[](uint64_t id,const char* name) {
            const auto token=story::KeywordToken(name);
            return MsgSceneDevice{0,0,story::ActorKeywordKey(id,token),DeviceKind::ActorKeyword,true,0,token,id};
        };
        auto a=tag(91,"phase"),b=tag(92,"phase"),side=tag(91,"other");
        auto remove=a; remove.active=false;
        host.deviceChanges={a,b,side}; guest.deviceChanges={remove};
        d.Step(2,false);
        REQUIRE(guest.devices.at(a.key).active && guest.devices.at(b.key).active);
        const auto save=d.host.CaptureSave(); REQUIRE(!save.empty());
        host.deviceChanges={remove,remove}; guest.deviceChanges={a}; d.Step(2,false);
        REQUIRE(!guest.devices.at(a.key).active && guest.devices.at(side.key).active);
        d.client.Leave("test reconnect",d.t); d.Step(1.,false);
        guest.devices.clear();
        d.client.Join(d.net->Open({0x0A000002,50004}),c_HostEp,d.t);
        REQUIRE(d.StepUntilSynced(6)); d.Step(2.,false);
        REQUIRE(!guest.devices.at(a.key).active && guest.devices.at(b.key).active);
        REQUIRE(d.host.LoadSave(save,true,true));
        d.Step(3.,false);
        CHECK(host.devices.at(a.key).active && guest.devices.at(a.key).active);
        CHECK(guest.devices.at(side.key).active && guest.devices.at(b.key).active);
    }
}
