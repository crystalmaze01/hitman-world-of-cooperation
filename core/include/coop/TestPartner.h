#pragma once
#include "Session.h"
#include <array>
#include <cstring>
#include <deque>
#include <memory>

namespace coop {
// One optional second client. Both peers run on the game thread, with no public
// listener, relay, console command file or connection to a second game process.
class TestPartner final : private IGameWorld {
    struct Packet { std::array<uint8_t,kMaxPacketSize> bytes; uint16_t size; };
    struct Bus { std::array<std::deque<Packet>,2> inbox; };
    struct Link final : IDatagramSocket {
        std::shared_ptr<Bus> bus;
        unsigned index;
        Link(std::shared_ptr<Bus> b,unsigned side):bus(std::move(b)),index(side) {}
        static Endpoint Address(unsigned i) { return {0x7f000001u,static_cast<uint16_t>(44000+i)}; }
        bool SendTo(const Endpoint& dest,const uint8_t* bytes,size_t n) override {
            auto& out=bus->inbox[1-index];
            if (dest!=Address(1-index) || !bytes || !n || n>kMaxPacketSize || out.size()>=512) return false;
            auto& p=out.emplace_back();
            p.size=static_cast<uint16_t>(n);
            std::memcpy(p.bytes.data(),bytes,n);
            return true;
        }
        int RecvFrom(Endpoint& from,uint8_t* bytes,size_t n) override {
            auto& in=bus->inbox[index];
            if (in.empty()) return -1;
            const auto count=in.front().size;
            if (n<count || !bytes) { in.pop_front(); return -1; }
            from=Address(1-index);
            std::memcpy(bytes,in.front().bytes.data(),count);
            in.pop_front();
            return count;
        }
    };
    struct World {
        SceneDesc scene;
        Transform here{},leader{};
        OutfitDesc suit;
        Pose pose,patient;
        float down=0;
        std::vector<int16_t> parents;
        std::deque<Transform> path;
        bool visible=false,stay=false,waiting=false;
        uint8_t hp=100;
        float length=0;
        void Beside(const Transform& target) {
            path.clear(); length=0;
            here=leader=target;
            // Small lateral separation before we have a walkable route.
            const auto q=target.rot;
            here.pos.x+=1.55f*(1.f-2.f*(q.y*q.y+q.z*q.z));
            here.pos.y+=1.55f*2.f*(q.x*q.y+q.w*q.z);
            path.push_back(target);
        }
        void Follow(const Transform& target) {
            leader=target;
            visible=true;
            if (stay || waiting || down>0 || hp<=20) return;
            if (path.empty()) { Beside(target);return; }
            const auto gap=Distance(path.back().pos,target.pos);
            if (!std::isfinite(gap)) return;
            if (gap>8.f) { Beside(target);return; }
            if (gap<.08f) { here.rot=target.rot;return; }
            path.push_back(target);
            length+=gap;
            // Retrace the observed walk, including stairs. Never extrapolate
            // through a door or join the two sides of a scene discontinuity.
            while (path.size()>1 && (length>3.2f || path.size()>64)) {
                length=std::max(0.f,length-Distance(path[0].pos,path[1].pos));
                path.pop_front();
                here=path.front();
            }
        }
    } world;
    uint64_t rig=0;
    bool ready=false, acknowledge=false;
    std::deque<std::string> messages;
    Session client; // destroyed before its IGameWorld
    static SessionConfig PeerConfig(SessionConfig config) {
        config.playerName="ECHO";
        config.localTestPartner=false;
        return config;
    }
    bool IsInScene() const override { return !world.scene.Empty(); }
    SceneDesc CurrentScene() const override { return world.scene; }
    std::string_view CurrentContract() const override {return world.scene.contract;}
    bool GetLocalAvatar(Transform& out) const override {out=world.here; return IsInScene();}
    void ShowRemoteAvatar(const Transform& at) override { if (IsInScene()) world.Follow(at); }
    void HideRemoteAvatar() override {world.visible=false;}
    bool GetLocalOutfit(OutfitDesc& out) const override {out=world.suit;return !out.repositoryId.empty();}
    void SetRemoteOutfit(const OutfitDesc& suit) override {world.suit=suit;}
    uint64_t LocalRigVisit() const override {return rig;}
    void SetRemoteSkeleton(const std::vector<int16_t>& bones) override {
        if (world.parents!=bones) {world.parents=bones; world.pose={}; world.patient={}; ++rig;}
    }
    bool GetLocalSkeleton(std::vector<int16_t>& out) override {out=world.parents;return !out.empty();}
    void ShowRemotePose(const Pose& pose) override {
        if ((!world.stay || world.pose.rotations.empty()) && !world.waiting && world.down<=0 &&
            pose.rotations.size()==world.parents.size()) world.pose=pose;
    }
    bool GetLocalPose(Pose& out) override {
        if (world.down>0 || world.waiting) {
            if (world.patient.rotations.empty()) return false;
            out=world.patient;
            return true;
        }
        if (world.pose.rotations.empty()) return false;
        out=world.pose; return true;
    }
    void ListNpcs(std::vector<NpcState>&) const override {}
    void SetNpcTransform(uint64_t,const Transform&) override {}
    void KillNpc(uint64_t) override {}
    void Notify(const std::string&) override {}
    void RescueMotion(float down,float) override {
        world.down=down;
        if (down<=0) world.patient={};
    }
    uint8_t RescueHealth() const override {return world.hp;}
    bool BeginRescue() override {return world.waiting=true;}
    bool HoldRescue() override {return world.waiting;}
    void EndRescue(bool helped) override {
        world.waiting=false;world.hp=helped?100:0;
        // Preserve the spot of the fall. Beside() would warp to the helper's
        // other side as soon as the first post-revival frame arrived.
        if (helped) { world.path={world.here};world.length=0; }
    }
    void OnPeerMissionEvent(const std::string& name,const std::string&) override {
        if (name=="Coop_ReadyCheck") ready=true;
        if (name=="WoC_Link") acknowledge=true;
    }
    void OnPeerChat(const std::string& text,bool quick) override {
        if (!quick && messages.size()<8) messages.push_back(text);
    }
    void Commands() {
        if (acknowledge) { client.SendMissionEvent("WoC_Link","ack"); acknowledge=false; }
        if (ready) {client.SendMissionEvent("Coop_Ready","");ready=false;}
        for (const auto& text:messages) {
            if (!client.Synced() || !world.visible) continue;
            if (text=="/mark") client.SendMark(0,world.here.pos,MarkKind_Danger);
            else if (text=="/stay") {world.stay=true;client.SendChat("ECHO / STAY");}
            else if (text=="/follow" && !world.waiting) {
                world.stay=false;world.Beside(world.leader);client.SendChat("ECHO / FOLLOW");
            } else if (text=="/down" && world.hp>=35) {
                world.hp=10;
            } else client.SendChat("ECHO  /  /stay   /follow   /mark   /down");
        }
        messages.clear();
    }
public:
    explicit TestPartner(const SessionConfig& config):client(*this,PeerConfig(config)) {}
    TestPartner(const TestPartner&)=delete;
    TestPartner& operator=(const TestPartner&)=delete;
    void Connect(Session& host,double now) {
        auto bus=std::make_shared<Bus>();
        host.Config().localTestPartner=true;
        host.Host(std::make_unique<Link>(bus,0));
        client.Join(std::make_unique<Link>(bus,1),Link::Address(0),now);
    }
    void RetireScene() {
        if (IsInScene()) client.OnLocalSceneUnloaded();
        world={}; messages.clear(); ready=acknowledge=false; ++rig;
    }
    void Tick(IGameWorld& host,double now,float dt) {
        MsgPlayerState state{};
        state.colour=0x6EC7FF; state.health=world.hp;
        client.SetLocalPlayerState(state);
        // Sample only the bot's own envelope. Never mirror the helper's
        // kneel onto the patient. The pose follows the ordinary wire path.
        if (world.down>0 && !host.TestPatientPose(world.parents,world.pose,world.down,world.patient))
            world.patient={};
        client.Tick(now,dt);
        if (!client.Synced()) {
            SceneDesc next;
            if (!host.IsInScene() || !client.GetHostScene(next)) {
                if (IsInScene()) RetireScene();
            } else if (!IsInScene() || !next.SameAs(world.scene) || next.contract!=world.scene.contract) {
                if (IsInScene()) RetireScene();
                Transform start;
                if (host.GetLocalAvatar(start) && next.SameAs(host.CurrentScene())) {
                    world.scene=std::move(next);
                    world.Beside(start);
                    client.OnLocalSceneLoaded();
                }
            }
        }
        Commands();
    }
    bool Synced() const { return client.Synced(); }
};
}
