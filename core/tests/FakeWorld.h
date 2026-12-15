#pragma once
#include "coop/RefugeChoices.h"
#include "coop/StoryProgress.h"
#include "coop/StoryRoutes.h"

#include <cmath>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "coop/Session.h"

// Stands in for HITMAN: a player, an optional partner stand-in, and NPCs walking circles.
class FakeWorld final : public coop::IGameWorld {
public:
    explicit FakeWorld(std::string p_Name) : name(std::move(p_Name)) {}

    bool IsInScene() const override { return inScene; }
    coop::SceneDesc CurrentScene() const override { return scene; }
    std::string_view CurrentContract() const override { return scene.contract; }

    // The session's log lines ("category: text"), the last 4000 kept (the bot runs for hours).
    bool LogEnabled(coop::LogLevel p_Level) const override { return p_Level <= logLevel; }
    void Log(coop::LogLevel p_Level, const char* p_Category, const std::string& p_Text) override {
        logLines.push_back(std::string(coop::LogLevelName(p_Level)) + " " + p_Category + ": " + p_Text);

        if (logLines.size() > 4000)
            logLines.erase(logLines.begin(), logLines.begin() + 1000);
    }

    int restored = 0;
    bool readyForRestore = true;
    std::function<void()> onRestorePlayer;
    bool RestorePlayer(const coop::Transform& xf) override {
        if (!inScene || !readyForRestore) return false;
        player = xf;
        ++restored;
        if (onRestorePlayer) onRestorePlayer();
        return true;
    }
    std::unordered_map<uint64_t,coop::MsgVictimPose> deposits;
    void StoreDepositPose(const coop::MsgVictimPose& deposit) override { deposits[deposit.id]=deposit; }
    bool guard=false, missingAvatar=false, cameraReady=false, watching=false;
    coop::Transform camera, view;
    coop::MsgAvatarState localVisual, peerVisual;
    void ReadHandVisual(coop::MsgAvatarState& s) const override {
        s.receiver=localVisual.receiver;
        s.heldKey=localVisual.heldKey;
        s.heldRepository=localVisual.heldRepository;
        s.heldLocal=localVisual.heldLocal;
    }
    void ShowHandVisual(const coop::MsgAvatarState& s) override { peerVisual=s; }
    bool ReadCamera(coop::Transform& out) const override { out=camera; return cameraReady; }
    bool Spectate(const coop::Transform* xf) override {
        if (xf) view=*xf;
        watching=xf!=nullptr;
        return watching;
    }
    std::map<uint32_t,coop::MsgWardrobe> bundles;
    int nativeSpawns=0, nativeRetirements=0;
    bool actionsReady=true;
    bool BundleReady(uint32_t id) const override { return actionsReady && bundles.contains(id); }
    void TrackBundle(const coop::MsgWardrobe& p,bool peer) override {
        if (!bundles.contains(p.id) && peer) ++nativeSpawns;
        bundles[p.id]=p;
    }
    void ForgetBundle(uint32_t id,bool peer) override {
        if (bundles.erase(id) && peer) ++nativeRetirements;
    }
    float downWeight=0, aidWeight=0;
    void GuardLethalHit(bool v) override { guard=v; }
    void RescueMotion(float a,float b) override { downWeight=a; aidWeight=b; }
    uint8_t life = 255;
    bool waiting = false, assist = false, keepObserver=false;
    bool KeepObserver() const override { return keepObserver; }
    bool passive=false;
    int observerTransitions=0, victimReads=0, localPoseReads=0;
    void ObserverOnly(bool v) override {
        if (passive!=v) ++observerTransitions;
        passive=v;
    }
    int heals = 0;
    uint8_t RescueHealth() const override { return life; }
    bool BeginRescue() override { waiting = true; return true; }
    bool HoldRescue() override { return waiting; }
    bool Helping() const override { return assist; }
    void EndRescue(bool helped) override {
        waiting = false;
        if (helped) { life=50; ++heals; }
    }
    std::vector<uint64_t> speakers;
    std::vector<coop::DialogueClaim> capturedSpeakers;
    std::vector<coop::DialogueClaim> TakeDialogueClaims() override {
        auto out=std::exchange(capturedSpeakers,{});
        for (auto id:speakers) if (auto n=npcs.find(id);n!=npcs.end())
            out.push_back({id,n->second.localInstance,0});
        speakers.clear();
        return out;
    }
    bool GetLocalAvatar(coop::Transform& p_Out) const override {
        if (!inScene || missingAvatar)
            return false;

        p_Out = player;
        return true;
    }

    bool GetLocalOutfit(coop::OutfitDesc& p_Out) const override {
        if (!inScene || outfit.repositoryId.empty())
            return false;

        p_Out = outfit;
        return true;
    }

    void ShowRemoteAvatar(const coop::Transform& p_Xf) override {
        if (!remoteShown)
            ++remoteSpawns;

        remoteShown = true;
        remoteXf = p_Xf;
    }

    void HideRemoteAvatar() override {
        remoteShown = false;
        ++remoteHides;
    }

    bool GetLocalPose(coop::Pose& p_Out) override {
        ++localPoseReads;
        if (!inScene || pose.rotations.empty())
            return false;

        p_Out = pose;
        return true;
    }

    void ShowRemotePose(const coop::Pose& p_Pose) override {
        remotePose = p_Pose;
        ++remotePoses;
    }

    bool GetLocalVictim(uint64_t& p_Id, coop::Transform& p_Xf, coop::Pose& p_Pose, uint8_t& p_Flags) override {
        ++victimReads;
        if (!inScene || !victim.id)
            return false;

        p_Id = victim.id;
        p_Xf = victim.xf;
        p_Pose = victim.pose;
        p_Flags = victim.flags;
        return true;
    }

    void ShowRemoteVictim(uint64_t p_Id, const coop::Transform& p_Xf, const coop::Pose& p_Pose, uint8_t p_Flags) override {
        remoteVictim = { p_Id, p_Xf, p_Pose, p_Flags };
        ++remoteVictimPoses;
    }

    void ReleaseRemoteVictim() override {
        remoteVictim = {};
        ++remoteVictimReleases;
    }

    std::vector<uint64_t> ownObjectiveConditions,peerObjectiveConditions;
    mutable std::function<void()> duringConditionQuery;
    void ReadOutfitConditions(std::vector<uint64_t>& out) const override {
        const auto own=ownObjectiveConditions;
        if (auto callback=std::move(duringConditionQuery)) callback();
        out=own;
    }
    void SetPeerOutfitConditions(const std::vector<uint64_t>& keys) override { peerObjectiveConditions=keys; }
    std::string peerProfession, localProfession;
    std::optional<std::string> exactKit;
    uint64_t wearStamp=0;
    bool ReadWornOutfit(coop::OutfitDesc& appearance,std::string& exact) const override {
        if (!GetLocalOutfit(appearance)) return false;
        exact=exactKit.value_or(appearance.repositoryId);
        return true;
    }
    void SetPeerProfessionOutfit(const std::string& exact) override { peerProfession=exact; }
    void SetLocalProfessionOutfit(const std::string& exact,uint64_t serial) override {
        localProfession=exact; wearStamp=serial;
    }
    void SetRemoteOutfit(const coop::OutfitDesc& p_Outfit) override {
        remoteOutfit = p_Outfit;
        ++remoteOutfitChanges;
    }

    void ListNpcs(std::vector<coop::NpcState>& p_Out) const override {
        if (!inScene)
            return;

        for (const auto& [s_Id, s_Npc] : npcs)
            p_Out.push_back(s_Npc);
    }

    void SetNpcTransform(uint64_t p_Id, const coop::Transform& p_Xf) override {
        if (duringNpcTransform) { std::exchange(duringNpcTransform,{})(); return; }
        // A puppet whose placing doesn't take (as one whose legs walk it off between placings).
        if (unplaceable.count(p_Id))
            return;

        if (auto s_It = npcs.find(p_Id); s_It != npcs.end()) {
            s_It->second.xf = p_Xf;
            npcPhase[p_Id] = PhaseFromPosition(p_Id, p_Xf.pos);
            ++npcCorrections;
        }
    }

    void SetNpcPuppet(uint64_t p_Id, bool p_Puppet) override {
        if (p_Puppet)
            puppets.insert(p_Id);
        else
            puppets.erase(p_Id);
    }

    void ShowNpcPose(uint64_t p_Id, const coop::Pose& p_Pose) override {
        shownNpcPoses[p_Id] = p_Pose;
        if (duringNpcShow) std::exchange(duringNpcShow,{})();
    }
    std::function<void()> duringNpcRelease, duringNpcShow, duringNpcRead, duringNpcTransform, duringNpcWatch;
    void ClearNpcPose(uint64_t p_Id) override {
        shownNpcPoses.erase(p_Id);
        if (duringNpcRelease) std::exchange(duringNpcRelease,{})();
    }
    void WatchNpcPoses(const std::vector<uint64_t>& p_Ids) override {
        watchedNpcs = p_Ids;
        if (!p_Ids.empty() && duringNpcWatch) std::exchange(duringNpcWatch,{})();
    }

    bool GetNpcPose(uint64_t p_Id, coop::Pose& p_Out) override {
        const auto s_It = npcPoses.find(p_Id);

        if (s_It == npcPoses.end())
            return false;

        p_Out = s_It->second;
        if (duringNpcRead) std::exchange(duringNpcRead,{})();
        return true;
    }

    // NPCs the game gave no Kill event for here (a puppet that only reads as dead).
    std::unordered_set<uint64_t> noKillEvent;
    bool KilledHere(uint64_t p_Id) const override { return !noKillEvent.count(p_Id); }

    void KillNpc(uint64_t p_Id) override {
        ++killCalls[p_Id];

        if (auto s_It = npcs.find(p_Id); s_It != npcs.end())
            s_It->second.flags &= ~coop::NpcFlag_Alive;
    }

    void CollectItemChanges(std::vector<coop::ItemChange>& p_Out) override {
        p_Out.insert(p_Out.end(), itemChanges.begin(), itemChanges.end());
        itemChanges.clear();
    }

    bool indexedItems=false;
    coop::PlacedWorld placed;
    std::set<uint64_t> authored[2], heldItems;
    void BindPlaced(bool door,std::initializer_list<std::pair<uint64_t,uint64_t>> objects) {
        indexedItems=true;
        auto& domain=placed.Domain(door);
        domain.Begin();
        for (const auto& [id,brick]:objects) {
            authored[door].insert(id);
            domain.Observe(id,brick,this);
        }
        domain.Publish();
    }
    coop::PlacedWorld* PlacedIndex() override { return indexedItems ? &placed : nullptr; }
    bool HasLocalItem(uint64_t id) override { return heldItems.contains(id); }
    void ApplyPeerItem(const coop::ItemChange& change) override {
        const bool door=(change.flags & coop::ItemFlag_Door)!=0;
        if (indexedItems && !(change.flags & coop::ItemFlag_Body) && authored[door].contains(change.id) &&
            !placed.Domain(door).Instance(change.id)) return;
        peerItems.push_back(change);
    }
    std::vector<uint64_t> handInCandidates;
    std::set<uint64_t> handInPermits;
    std::map<uint64_t,uint32_t> handInAwards;
    void UpdateHandInAccess(const std::function<uint32_t(uint64_t)>& owns) override {
        handInPermits.clear();
        handInAwards.clear();
        for (auto id:handInCandidates) if (auto rev=owns(id)) {
            handInPermits.insert(id);
            handInAwards[id]=rev;
        }
    }
    std::function<void()> duringItemReset;
    void ResetItems() override {
        handInPermits.clear(); handInAwards.clear();
        ++itemResets;
        if (auto callback=std::exchange(duringItemReset,{})) callback();
    }
    uint8_t nativeRating=0, displayedRating=0;
    uint8_t ReadNativeRating() override { return nativeRating; }
    void DisplayNativeRating(uint8_t local,uint8_t peer) override {
        const auto team=coop::TeamRating(local,peer);
        displayedRating=team ? team : nativeRating;
    }
    std::vector<coop::MsgSceneDevice> deviceChanges, storyWrites;
    bool captureStoryWrites=false;
    std::vector<uint32_t> committedVisits;
    void OnHostRouteCommitted(const coop::MsgSceneDevice&,uint32_t visit) override {
        if (captureStoryWrites) committedVisits.push_back(visit);
    }
    std::unordered_map<uint64_t, coop::MsgSceneDevice> devices;
    std::unordered_map<uint64_t, int> deviceWrites;
    std::vector<uint64_t> storyOrder;
    std::optional<uint64_t> deviceView;
    std::unordered_set<uint64_t> missingDevices;
    std::unordered_set<uint64_t> pendingFeedback;
    std::unordered_map<uint64_t,uint64_t> recipientGates;
    std::unordered_set<uint64_t> readyRecipients;
    uint64_t RecipientGate(uint64_t line) const override {
        const auto it=recipientGates.find(line);
        return it==recipientGates.end()?0:it->second;
    }
    bool RecipientReady(uint64_t gate) const override { return readyRecipients.contains(gate); }
    std::unordered_map<uint64_t,std::vector<uint64_t>> requiredFacts;
    std::unordered_map<uint64_t,coop::story::State> prerequisiteState;
    std::unordered_map<uint64_t,uint64_t> prerequisiteFacts;
    uint64_t PrerequisiteFact(uint64_t observation) const override {
        const auto it=prerequisiteFacts.find(observation);
        return it==prerequisiteFacts.end() ? observation : it->second;
    }
    std::span<const uint64_t> StagePrerequisites(uint64_t stage) const override {
        const auto it=requiredFacts.find(stage);
        if (it==requiredFacts.end()) return {};
        return it->second;
    }
    coop::story::State ReadPrerequisite(uint64_t key) const override {
        const auto it=prerequisiteState.find(key);
        return it==prerequisiteState.end() ? coop::story::State::Unknown : it->second;
    }
    coop::RefugeChoices refugeChoices;
    std::unordered_map<uint64_t,unsigned> projectionAttempts;
    std::unordered_set<uint64_t> missingUseModel;
    std::optional<uint64_t> DeviceView() const override { return deviceView; }
    std::set<uint64_t> contractEvents;
    coop::story::ContractReceipts receipts;
    std::map<uint64_t,unsigned> nativeTriggers;
    void BeginReceiptAuthority(bool host) override { receipts.BeginAuthority(host); }
    std::vector<uint64_t> NativeReceipts() const override { return {receipts.delivered.begin(),receipts.delivered.end()}; }
    void RestoreNativeReceipts(const std::vector<uint64_t>& keys) override {
        receipts.Restore(keys);
    }
    // Native graph fixture: a specific completed conversation reaches one
    // specific public branch. The engine can reject a guarded transition.
    std::map<uint64_t,std::pair<uint64_t,uint64_t>> conversationChoices;
    unsigned nativeChoiceWrites=0;
    std::optional<coop::story::CoupledRoute> pairedCall;
    std::unordered_map<uint64_t,uint64_t> nativeSelected;
    std::unordered_map<uint64_t,unsigned> nativeSignals;
    std::function<void()> duringPairedWrite;
    std::optional<coop::story::CoupledRoute> CoupledFor(uint64_t source) const override {
        if (pairedCall && pairedCall->source==source) return pairedCall;
        return {};
    }
    coop::ProjectionResult AdvanceCoupled(coop::story::CoupledProgress& pair,const coop::MsgSceneDevice& action) override {
        if (CoupledFor(action.second)!=pair.route) return coop::ProjectionResult::Conflict;
        const auto& r=pair.route;
        return pair.Advance([&](uint64_t key)->uint64_t {
            if (!inScene || missingDevices.contains(key) || !devices.contains(key)) return 0;
            if (nativeSelected.contains(key)) return nativeSelected.at(key);
            return devices.at(key).first;
        },[&](uint64_t member) {
            const auto key=member==r.target?r.main:r.child;
            ++nativeSignals[key];
            if (key==r.main) ++nativeChoiceWrites;
            if (!rejectedBranches.contains(member)) {
                nativeSelected[key]=member;
                deviceChanges.push_back({0,0,key,coop::DeviceKind::StoryRoute,true,0,member,key==r.child?r.parent:0});
            }
            if (duringPairedWrite) std::exchange(duringPairedWrite,{})();
            return inScene;
        });
    }
    std::set<uint64_t> rejectedBranches;
    std::vector<uint64_t> localBindings,hostBindings;
    std::vector<size_t> bindingUpdates;
    std::span<const uint64_t> SharedConditionBindings() const override { return localBindings; }
    void SetHostConditionBindings(const std::vector<uint64_t>& keys) override {
        hostBindings=keys; bindingUpdates.push_back(keys.size());
    }
    std::vector<uint64_t> restoredRoutes;
    void RestoreStoryRoute(const coop::MsgSceneDevice& route) override { restoredRoutes.push_back(route.key); }
    coop::ProjectionResult TryStoryChoice(const coop::MsgSceneDevice& action,uint64_t previous,coop::MsgSceneDevice& result) override {
        using R=coop::ProjectionResult;
        if (missingDevices.contains(action.key)) return R::AwaitingBinding;
        if (action.companionRevision) return R::Conflict;
        auto edge=conversationChoices.find(action.second);
        if (edge==conversationChoices.end() || edge->second.first!=action.key || edge->second.second!=action.first)
            return R::Conflict;
        if (previous && devices.contains(action.key) && devices.at(action.key).first!=previous) return R::Conflict;
        if (rejectedBranches.contains(action.first)) return R::AwaitingFeedback;
        const auto owner=devices.find(action.key);
        result={0,0,action.key,coop::DeviceKind::StoryRoute,true,0,action.first,
            owner==devices.end() ? 0 : owner->second.second};
        ++nativeChoiceWrites;
        return R::Confirmed;
    }

    coop::ProjectionResult ProjectDevice(const coop::MsgSceneDevice& state,bool host) override {
        ++projectionAttempts[state.key];
        if (duringProjection) {
            auto callback=std::exchange(duringProjection,{});
            callback();
            return coop::ProjectionResult::AwaitingFeedback;
        }
        if (state.OrderedUse()) {
            if (pendingFeedback.contains(state.key)) return coop::ProjectionResult::AwaitingFeedback;
            if (missingUseModel.contains(state.key)) return coop::ProjectionResult::AwaitingEntity;
        }
        if (missingDevices.contains(state.key)) return state.EnvironmentState() ?
            coop::ProjectionResult::AwaitingBinding : coop::ProjectionResult::AwaitingEntity;
        if (contractEvents.contains(state.key) && state.kind==coop::DeviceKind::Investigation) {
            if (receipts.Reserve(state.key)) {
                ++nativeTriggers[state.key];
                receipts.Observe(state.key); // synchronous native feedback
            }
            return coop::ProjectionResult::Dispatched;
        }
        if (state.EnvironmentState()) {
            if (state.kind==coop::DeviceKind::Refuge && !host) {
                std::optional<coop::RefugeChoices::Vip> vip;
                std::optional<coop::RefugeChoices::Room> room;
                const auto controller=coop::RefugeKey(state.key);
                if (devices.contains(controller) && !missingDevices.contains(controller))
                    vip=coop::RefugeChoices::Vip{1,devices.at(controller).active};
                if (devices.contains(state.first) && !missingDevices.contains(state.first))
                    room=coop::RefugeChoices::Room{1,true,true,devices.at(state.first).active};
                const auto selection=refugeChoices.Select(controller,state.first,vip,room);
                if (selection.status!=coop::ProjectionResult::Confirmed) return selection.status;
            }
            const auto prior=devices.find(state.key);
            if (prior==devices.end() || prior->second!=state) ApplyDevice(state);
            return coop::ProjectionResult::Confirmed;
        }
        if (state.SecurityFact()) {
            if (!devices.contains(state.key)) ApplyDevice(state);
            if (pendingFeedback.contains(state.key)) return coop::ProjectionResult::AwaitingFeedback;
            return coop::ProjectionResult::Confirmed;
        }
        ApplyDevice(state);
        return coop::ProjectionResult::Confirmed;
    }
    void CollectDevices(std::vector<coop::MsgSceneDevice>& out) override {
        out.swap(deviceChanges);
        // Single-tick fixture actions start at the phase currently visible.
        for (auto& action:out)
            if (action.kind==coop::DeviceKind::StoryChoice && !action.revision && devices.contains(action.key))
                action.revision=devices.at(action.key).revision;
        for (auto key:receipts.pending) out.push_back({0,0,key,coop::DeviceKind::Investigation,true});
        receipts.pending.clear();
    }
    std::vector<coop::MsgSceneDevice> pulses;
    unsigned presentedPulses=0;
    std::function<void()> duringProjection;
    std::vector<coop::MsgSceneDevice> useReceipts;
    std::function<void(const coop::MsgSceneDevice&)> duringUseReceipt;
    void OnUseReceipt(const coop::MsgSceneDevice& d) override {
        useReceipts.push_back(d);
        if (duringUseReceipt) duringUseReceipt(d);
    }
    void ApplyDevice(const coop::MsgSceneDevice& d) override {
        if (d.Pulse()) {
            pulses.push_back(d); // transport delivery and native availability are independent
            if ((!deviceView || *deviceView) && !missingDevices.contains(d.key)) ++presentedPulses;
            return;
        }
        if (d.EnvironmentState() && missingDevices.contains(d.key)) return;
        devices[d.key] = d;
        if (d.kind==coop::DeviceKind::StoryRoute) nativeSelected.erase(d.key);
        if (captureStoryWrites && d.kind==coop::DeviceKind::StoryRoute) storyWrites.push_back(d);
        ++deviceWrites[d.key];
        if (d.kind==coop::DeviceKind::Story || d.kind==coop::DeviceKind::StoryCompleted ||
            d.kind==coop::DeviceKind::StoryStage || d.kind==coop::DeviceKind::StoryPrerequisite) storyOrder.push_back(d.key);
    }
    void CollectAlerts(std::vector<coop::NpcAlert>& p_Out) override { p_Out = alerts; }
    uint64_t rigVisit=0;
    uint64_t LocalRigVisit() const override { return rigVisit; }
    bool GetLocalSkeleton(std::vector<int16_t>& p_Out) override {
        p_Out = skeleton;
        return !skeleton.empty();
    }
    void SetRemoteSkeleton(const std::vector<int16_t>& p_Parents) override {
        remoteSkeleton = p_Parents;
        ++remoteSkeletons;
    }
    std::unordered_map<uint64_t, coop::NpcAction> decisions;
    bool TestPatientPose(const std::vector<int16_t>& parents,const coop::Pose& source,float amount,coop::Pose& result) override {
        if (source.rotations.empty() || source.rotations.size()!=parents.size()) return false;
        result=source;
        result.pelvisPos.z=1-.85f*amount;
        return true;
    }
    int decisionChanges = 0;
    std::function<void()> duringDecision;
    void PeerDecision(uint64_t id, const coop::NpcAction& action) override {
        ++decisionChanges;
        if (action.Active()) decisions[id] = action;
        else decisions.erase(id);
        if (auto callback=std::exchange(duringDecision,{})) callback();
    }
    void ForgetNpcAction(uint64_t id) override {
        if (npcs.contains(id)) npcs.at(id).action = {};
    }
    std::unordered_map<uint64_t, coop::MsgGuardFocus> focus;
    std::unordered_set<uint64_t> remoteFocus;
    void GuardFocus(const coop::MsgGuardFocus& f, bool remote) override {
        if (f.target == coop::MsgGuardFocus::None) focus.erase(f.id);
        else focus[f.id] = f;
        if (remote) remoteFocus.insert(f.id);
        else remoteFocus.erase(f.id);
    }
    void ApplyPeerAlerts(const std::vector<coop::NpcAlert>& p_Alerts) override { peerAlerts = p_Alerts; }

    void OnPeerMissionEvent(const std::string& p_Name, const std::string& p_Json) override {
        peerEvents.push_back(p_Name + ":" + p_Json);
    }

    void Notify(const std::string& p_Text) override { notes.push_back(p_Text); }
    bool IsLocallyPaused() const override { return paused; }
    void SetPartnerPaused(bool p_Paused) override { heldPaused = p_Paused; }
    void RestartMission() override { ++restarts; }
    void KnockOutNpc(uint64_t p_Id) override {
        ++knockOuts[p_Id];

        if (auto s_It = npcs.find(p_Id); s_It != npcs.end())
            s_It->second.flags |= coop::NpcFlag_Pacified;
    }
    void OnPeerChat(const std::string& p_Text, bool p_Quick) override { chat.push_back((p_Quick ? "!" : "") + p_Text); }
    void OnPeerMark(uint64_t p_Id, const coop::Vec3& p_Pos, uint8_t p_Kind) override {
        marks.push_back({ p_Id, p_Pos });
        markKinds.push_back(p_Kind);
    }

    // Test helpers.
    void LoadScene(const coop::SceneDesc& p_Scene, int p_NpcCount, float p_PhaseOffset) {
        inScene = true;
        scene = p_Scene;
        refugeChoices.Clear();
        npcs.clear();
        npcPhase.clear();

        for (int i = 0; i < p_NpcCount; ++i) {
            const uint64_t s_Id = 0x1000 + i;
            npcPhase[s_Id] = p_PhaseOffset;
            coop::NpcState s_Npc;
            s_Npc.id = s_Id;
            s_Npc.flags = coop::NpcFlag_Alive;
            s_Npc.xf.pos = NpcPosition(s_Id, p_PhaseOffset);
            npcs[s_Id] = s_Npc;
        }
    }

    void UnloadScene() {
        inScene = false;
        placed.Clear(); heldItems.clear();
        authored[0].clear(); authored[1].clear();
        scene = {};
        npcs.clear();
    }

    // Every NPC walks its own circle at 1.2 m/s.
    void StepNpcs(float p_Dt) {
        for (auto& [s_Id, s_Npc] : npcs) {
            if (!s_Npc.Alive() || puppets.count(s_Id))
                continue;

            float& s_Phase = npcPhase[s_Id];
            s_Phase += p_Dt * 1.2f / Radius(s_Id);
            s_Npc.xf.pos = NpcPosition(s_Id, s_Phase);
        }
    }

    static float Radius(uint64_t p_Id) { return 5.f + static_cast<float>(p_Id % 7); }

    static coop::Vec3 Center(uint64_t p_Id) {
        const float s_I = static_cast<float>(p_Id - 0x1000);
        return { 40.f * std::fmod(s_I, 5.f), 0.f, 40.f * std::floor(s_I / 5.f) };
    }

    static coop::Vec3 NpcPosition(uint64_t p_Id, float p_Phase) {
        const coop::Vec3 s_C = Center(p_Id);
        const float s_R = Radius(p_Id);
        return { s_C.x + s_R * std::cos(p_Phase), 0.f, s_C.z + s_R * std::sin(p_Phase) };
    }

    static float PhaseFromPosition(uint64_t p_Id, coop::Vec3 p_Pos) {
        const coop::Vec3 s_C = Center(p_Id);
        return std::atan2(p_Pos.z - s_C.z, p_Pos.x - s_C.x);
    }

    std::string name;
    bool inScene = false;
    coop::SceneDesc scene;
    coop::Transform player;
    coop::OutfitDesc outfit { "fd56a934-f402-4b02-bdf7-9bf3d6ed9a2b", 0, 0 };

    bool remoteShown = false;
    coop::Transform remoteXf;
    coop::OutfitDesc remoteOutfit;
    coop::Pose pose;
    coop::Pose remotePose;
    int remotePoses = 0;

    struct Victim {
        uint64_t id = 0;
        coop::Transform xf;
        coop::Pose pose;
        uint8_t flags = 0;
    };
    Victim victim;       // the NPC our 47 is taking down (id 0: none)
    Victim remoteVictim; // the partner's, as last shown
    int remoteVictimPoses = 0;
    std::vector<coop::ItemChange> itemChanges; // ours, waiting to be collected
    std::vector<coop::ItemChange> peerItems;   // the partner's, as applied
    int itemResets = 0;
    std::vector<coop::NpcAlert> alerts;     // ours
    std::set<uint64_t> puppets;             // NPCs the partner runs (AI off here)
    std::set<uint64_t> unplaceable;         // SetNpcTransform does nothing for these
    coop::LogLevel logLevel = coop::LogLevel::Debug;
    std::vector<std::string> logLines;
    bool paused = false;                    // our player has a pause menu open
    bool heldPaused = false;                // held paused for the partner
    int restarts = 0;                       // restarted for the partner
    std::map<uint64_t, int> knockOuts;      // knocked out for the partner
    std::vector<std::string> chat;          // the partner's lines ("!" first: a quick message)
    std::vector<std::pair<uint64_t, coop::Vec3>> marks;
    std::vector<uint8_t> markKinds;
    std::map<uint64_t, coop::Pose> npcPoses;      // our NPCs' poses, as GetNpcPose gives them
    std::map<uint64_t, coop::Pose> shownNpcPoses; // the partner's NPCs' poses, as shown here
    std::vector<uint64_t> watchedNpcs;
    std::vector<int16_t> skeleton;          // ours
    std::vector<int16_t> remoteSkeleton;    // the partner's, as last received
    int remoteSkeletons = 0;
    std::vector<coop::NpcAlert> peerAlerts; // the partner's, as last applied
    int remoteVictimReleases = 0;
    int remoteSpawns = 0;
    int remoteHides = 0;
    int remoteOutfitChanges = 0;

    std::map<uint64_t, coop::NpcState> npcs;
    std::map<uint64_t, float> npcPhase;
    std::map<uint64_t, int> killCalls;
    int npcCorrections = 0;

    std::vector<std::string> notes;
    std::vector<std::string> peerEvents;
};
