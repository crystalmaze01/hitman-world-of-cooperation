#pragma once
#include "coop/ChatCapture.h"
#include "coop/StoryDependencies.h"
#include "coop/RecipientGraph.h"
#include "coop/CameraAccess.h"
#include "coop/StoryRoutes.h"
#include "coop/ActorKeywords.h"
#include "coop/ScreenplaySignals.h"
#include "coop/VariationSelection.h"

#include <atomic>
#include <deque>
#include <functional>
#include <list>
#include <mutex>
#include <string>
#include <utility>
#include <unordered_map>
#include <unordered_set>

#include "coop/Session.h"
#include "coop/BlendSpot.h"
#include "coop/BodyDisguise.h"
#include "coop/NativeMotion.h"
#include "coop/OutfitVisual.h"
#include "coop/PropRequests.h"
#include "coop/SceneResources.h"
#include "coop/SceneBricks.h"
#include "coop/RefugeChoices.h"
#include "coop/SceneActionOwners.h"
#include "coop/ActionConflict.h"
#include "coop/UseInventory.h"
#include "coop/HandInAccess.h"
#include "coop/StoryProgress.h"
#include "coop/TeamAccess.h"
#include "coop/NpcActivity.h"
#include "coop/ActorRoster.h"
#include "coop/NpcPlacement.h"

#include "Log.h"
#include "PartnerPuppet.h"
#include "PartnerAudio.h"
#include "PoseHook.h"
#include "WorldScript.h"

#include "Glacier/EntityFactory.h"
#include "Glacier/Enums.h"
#include "Glacier/ZEntity.h"
#include "Glacier/ZMath.h"
#include "Glacier/ZResource.h"

class ZActor;
class ZHM5Item;
class ZGlobalOutfitKit;
class ZTemplateEntityFactory;
class IItem;
class IItemBase;

// IGameWorld backed by the running game through ZHMModSDK. Game thread only,
// except the chat log which the render thread reads under m_ChatMutex.
class SdkWorld final : public coop::IGameWorld {
public:
    // The render thread only refreshes this atomic input deadline.
    coop::hub::ChatCapture chatInput;
    mutable coop::hub::HoldGuard assistanceGuard; // game thread
    // coop::IGameWorld
    bool IsInScene() const override { return m_InScene; }
    bool LogEnabled(coop::LogLevel p_Level) const override { return CoopLog::On(p_Level); }
    void Log(coop::LogLevel p_Level, const char* p_Category, const std::string& p_Text) override { CoopLog::Write(p_Level, p_Category, p_Text); }
    coop::SceneDesc CurrentScene() const override { return m_Scene; }
    std::string_view CurrentContract() const override { return m_Scene.contract; }
    void ObserveContract(const std::string& event,const std::string& json);
    bool GetLocalAvatar(coop::Transform& p_Out) const override;
    bool GetLocalOutfit(coop::OutfitDesc& p_Out) const override;
    bool ReadWornOutfit(coop::OutfitDesc&,std::string&) const override;
    void SetLocalProfessionOutfit(const std::string& exact,uint64_t serial) override;
    void SetPeerProfessionOutfit(const std::string& exact) override;
    void ReadOutfitConditions(std::vector<uint64_t>& out) const override;
    void SetPeerOutfitConditions(const std::vector<uint64_t>& keys) override;
    void ShowRemoteAvatar(const coop::Transform& p_Xf) override;
    void HideRemoteAvatar() override;
    void SetRemoteOutfit(const coop::OutfitDesc& p_Outfit) override;
    bool GetLocalPose(coop::Pose& p_Out) override;
    void ShowRemotePose(const coop::Pose& p_Pose) override;
    uint64_t LocalRigVisit() const override { return m_RigVisit; }
    bool GetLocalSkeleton(std::vector<int16_t>& p_Out) override;
    void SetRemoteSkeleton(const std::vector<int16_t>& p_Parents) override;
    bool GetLocalVictim(uint64_t& p_Id, coop::Transform& p_Xf, coop::Pose& p_Pose, uint8_t& p_Flags) override;
    void ShowRemoteVictim(uint64_t p_Id, const coop::Transform& p_Xf, const coop::Pose& p_Pose, uint8_t p_Flags) override;
    void ReleaseRemoteVictim() override;
    void ListNpcs(std::vector<coop::NpcState>& p_Out) const override;
    void SetNpcTransform(uint64_t p_Id, const coop::Transform& p_Xf) override;
    void SetNpcPuppet(uint64_t p_Id, bool p_Puppet) override;
    bool IsLocallyPaused() const override;
    void SetPartnerPaused(bool p_Paused) override;
    void RestartMission() override;
    void CancelPendingRestart() override { m_RestartAskedAt=-1.; m_RestartForPartner=false; }
    // A restart we made for the partner: not told back to them (see HitmanCoop's scene load).
    bool TakeRestartForPartner() {
        const bool s_Was = m_RestartForPartner;
        m_RestartForPartner = false;
        return s_Was;
    }
    bool m_RestartForPartner = false;
    // The partner's restart, made from the frame update once our mission is playing and nothing of
    // ours holds it paused (see UpdateRestart).
    void UpdateRestart(bool p_Playing);
    double m_RestartAskedAt = -1.0;
    void ShowNpcPose(uint64_t p_Id, const coop::Pose& p_Pose) override;
    void ClearNpcPose(uint64_t p_Id) override;
    void RetireNpcPresentation(uint64_t id) override;
    void WatchNpcPoses(const std::vector<uint64_t>& p_Ids) override;
    bool GetNpcPose(uint64_t p_Id, coop::Pose& p_Out) override;
    // Puppets asked for before the mission has run a few seconds (their AI must have set itself
    // up first, like the stand-in's), applied once it has.
    std::unordered_map<uint64_t, bool> m_PendingPuppets;
    // NPCs the session made puppets (run by the partner's game), so letting go of the partner's
    // victim leaves one of them a puppet.
    std::unordered_set<uint64_t> m_SessionPuppets;
    // Still following the peer's transforms and pose, with local perception running.
    std::unordered_set<uint64_t> m_LocalObservers;
    std::unordered_set<uint64_t> m_PeerPursuit;
    void GuardFocus(const coop::MsgGuardFocus& p_Focus, bool p_Remote) override;
    // Alert levels we raised for the partner's alerts (see ApplyPeerAlerts): let down again once
    // their alert ends, and never told back as ours.
    std::unordered_map<uint64_t, int32_t> m_RaisedForPeer;
    double m_PeerAlertsAt = -100.0;
    double m_SceneReadyAt = 0.0;
    void ApplyPendingPuppets();
    std::vector<PoseHook::Bone> m_NpcPoseBones;
    struct VisualOverride {
        const void* identity=nullptr; // comparison only
        uint32_t key=0;
        coop::Transform before{}, applied{};
        coop::Vec3 appliedWorld{};
        bool positioned=false;
        coop::recovery::PropAnchor anchor;
        bool wasVisible=false, valueVisible=false, hasValue=false, refreshed=false;
    };
    std::unordered_map<uint64_t,VisualOverride> m_NpcVisuals;
    coop::NpcVisual ReadNpcVisual(ZActor* actor) const;
    void ApplyNpcVisual(uint64_t id,ZActor* actor,const coop::NpcVisual& visual,const coop::Pose* pose=nullptr);
    void KillNpc(uint64_t p_Id) override;
    void OnPeerMissionEvent(const std::string& p_Name, const std::string& p_Json) override;
    void CollectItemChanges(std::vector<coop::ItemChange>& p_Out) override;
    void ApplyPeerItem(const coop::ItemChange& p_Change) override;
    coop::PlacedWorld* PlacedIndex() override { return &m_Placed; }
    void ApplyPlaced(const coop::ItemChange& change,bool own) override;
    void ResetItems() override;
    void UpdateHandInAccess(const std::function<uint32_t(uint64_t)>& owns) override;
    void ObserveHandInSelection(void* source,const ZObjectRef& value);
    void ObserveGiveInput(void* helper,const ZObjectRef* assignment);
    bool HasLocalItem(uint64_t p_Id) override;
    void CollectAlerts(std::vector<coop::NpcAlert>& p_Out) override;
    void SetItemSide(bool client) override { m_ItemClient=client; }
    bool m_ItemClient=false;
    void TrackBundle(const coop::MsgWardrobe&,bool) override;
    void ForgetBundle(uint32_t,bool) override;
    void TickBundles() override;
    bool BundleReady(uint32_t) const override;
    bool ReadCamera(coop::Transform&) const override;
    bool Spectate(const coop::Transform*) override;
    coop::CameraAccess m_CameraAccess;
    uint64_t m_SpecStamp=0;
    void ForgetSpectator() { m_Watching=false; m_SpecCamera=nullptr; m_SpecStamp=0; }
    void RetireCamera() { m_CameraAccess.Retire(); ForgetSpectator(); }
    const void* m_SpecCamera=nullptr;
    coop::Transform m_BeforeSpec, m_LastSpecView;
    bool KeepObserver() const override { return true; }
    void ObserverOnly(bool active) override;
    bool PassiveViewer() const {return m_PassiveViewer.load(std::memory_order_relaxed);}
    // A fallen player still needs their animator and the normal HUD.
    // Only the local pursuit policy is shared with the spectator state.
    bool LocalPursuitOff() const { return PassiveViewer() || m_Wounded.load(std::memory_order_relaxed); }
    std::atomic<bool> m_PassiveViewer=false,m_Wounded=false;
    mutable bool m_ClearLocalPursuit=false;
    bool FollowView(const coop::Transform&,coop::Transform&) const override;
    void LateSpectate();
    bool m_Watching=false;
    std::string SuitTitle(const coop::OutfitDesc&) const override;
    uint8_t LocalHealth() const;
    std::atomic<bool> m_DeathEvent{false};
    void NoteHeroDeath() { m_DeathEvent=true; }
    uint8_t RescueHealth() const override {
        const auto hp=LocalHealth();
        return m_DeathEvent.load() ? 0 : hp;
    }
    void GuardLethalHit(bool enable) override;
    void RescueMotion(float down,float bend) override;
    bool TestPatientPose(const std::vector<int16_t>& parents,const coop::Pose& seed,float down,coop::Pose& out) override;
    coop::motion::RecoveryBasis m_RescueBasis;
    coop::motion::Rig m_EchoRig;
    coop::Pose m_EchoStart,m_EchoSeed;
    coop::RescueBuffer m_Buffer;
    const void* m_BufferHealth=nullptr;
    void* BindLocalPose();
    bool m_RescueOverride=false;
    uint32_t m_ActiveBoneCount=0;
    uint64_t m_RigVisit=0;
    float m_Prone=0.f, m_Bend=0.f;
    double m_AidStarted=0;
    coop::Pose m_Crouch, m_FallStart, m_FrameRescuePose, m_Upright;
    double m_NextUpright=0;
    float m_UprightCost=1.f;
    bool m_HaveFrameRescuePose=false;
    coop::recovery::Rig m_RecoveryRig, m_GripRig;
    coop::recovery::Grip m_Grip;
    bool m_ManualCarry=false;
    void EndCarry(ZActor* actor);
    coop::recovery::ReleaseMotion m_ReleaseMotion;
    uint64_t m_FallId=0;
    double m_FallAt=-100;
    float m_FallHeight=0;
    double m_LastVictimBones=-100;
    coop::recovery::AssistanceMark m_AssistanceMark;
    std::vector<PoseHook::Bone> m_RescueBones;
    bool BeginRescue() override;
    bool HoldRescue() override;
    void EndRescue(bool helped) override;
    bool Helping() const override;
    const void* m_RescuePlayer = nullptr;
    coop::Transform m_DownAnchor {};
    float m_DownHP = 0;
    void ApplyPeerAlerts(const std::vector<coop::NpcAlert>& p_Alerts) override;
    size_t m_PeerAlertCount = 0; // NPCs kept alert for the partner (test channel)
    void Notify(const std::string& p_Text) override;
    void KnockOutNpc(uint64_t p_Id) override;
    void OnPeerChat(const std::string& p_Text, bool p_Quick) override;
    void OnPeerMark(uint64_t p_Id, const coop::Vec3& p_Pos, uint8_t p_Kind) override;

    // One point of interest per agent. A new point supersedes that agent's old one.
    void SetMarkLifetime(double seconds) { m_MarkSeconds=seconds; }
    void ResetTeamLink() { m_Marks.clear(); m_PartnerSignal=-1; m_PartnerSignalAt=-100.; m_PulseUntil=0.; }
    double MarkSeconds() const { return m_MarkSeconds; }
    // What our player is aiming at (the screen centre): the NPC nearest the line of sight, or the
    // floor where that line meets it. False if neither.
    bool PickAimed(uint64_t& p_Id, coop::Vec3& p_Pos, std::string& p_Label);
    void AddMark(uint64_t p_Id, const coop::Vec3& p_Pos, bool p_Ours, const std::string& p_Label, bool p_Danger = false);
    bool HasFocus(uint64_t id,const coop::Vec3& pos) const;
    // That one mark of ours or the partner's taken away.
    void RemoveMark(bool p_Ours, uint64_t p_Id, const coop::Vec3& p_Pos);
    // Once a frame: a marked NPC that went down takes its mark with it (and both are told).
    void UpdateMarks();
    void SetViewSize(float p_Width, float p_Height) { m_ViewWidth = p_Width; m_ViewHeight = p_Height; }
    // The partner's disguise as the game names it ("Kitchen Assistant"), or "their suit".
    std::string PartnerDisguise() const;
    // Our partner's pause holds ours this long at most (an AFK partner can't freeze our game).
    static constexpr double c_PauseHoldMax = 120.0;
    void UpdatePauseCap();
    // Soft system sounds for the partner's chat, marks and alerts.
    void SetEffectsSound(bool enabled) { m_EffectsSound=enabled; }
    // The partner asked where we are (or we asked): their name tag and arrow pulse a few seconds.
    void Pulse() { m_PulseUntil = m_Now + 5.0; }
    // Distances said in feet instead of metres.
    void SetFeet(bool p_On) { m_Feet = p_On; }
    std::string Distance(float p_Metres) const;
    // Which partner notifications show (the chat log and history keep everything).
    // The partner's pause holds ours unless it is only their map or notebook and we said so.
    void SetPartnerMenuIgnored(bool p_Ignored) { m_PartnerMenuIgnored = p_Ignored; }
    void SetLocalPauseMenu(bool p_Active) { m_LocalPauseMenu = p_Active; }
    // Mission events of ours first (ready checks, countdowns ...): true when it handled one.
    std::function<bool(const std::string&, const std::string&)> m_EventHook;
    // The partner's signal (team::Status) over their head, and since when.
    int m_PartnerSignal = -1;
    double m_PartnerSignalAt = -100.0;
    // Living mission targets, for the radar's target assist.
    bool m_ListTargets = false;

    // What the overlay draws, gathered on the game thread each frame for the render thread.
    struct Overlay {
        bool inMission = false;
        bool hidden = false;        // a game menu or a cutscene: nothing drawn over it
        bool partnerShown = false;
        coop::Vec3 partnerHead;
        coop::Vec3 partnerFeet;
        float partnerDistance = 0.f;
        float partnerHeight = 0.f;  // metres above our 47 (below: negative)
        std::string partnerDisguise;
        std::vector<std::pair<bool, std::string>> pickups; // (ours, item title)
        // The partner's silhouette while our Instinct is held: their stand-in's bones in the world,
        // each with its parent's index (-1 for the root).
        bool instinct = false;
        bool gameGlow = false;      // the game's own Instinct glow shows the partner: nothing drawn over it
        std::vector<coop::Vec3> partnerBones;
        std::vector<int32_t> partnerParents;
        bool pulse = false;         // "where are you?": the partner's tag stands out
        int signal = -1;            // the partner's signal over their head (team::Status), -1: none
        float signalAge = 0.f;
        float markSeconds = 20.f;
        std::vector<coop::Vec3> targets; // target assist (radar), if on
        coop::Vec3 camera;
        coop::Vec3 cameraForward;
        coop::Vec3 cameraRight;     // the screen's right, in the world (the radar's sideways)
        coop::Vec3 local;
        struct Marker {
            coop::Vec3 pos;
            coop::Vec3 ground;      // where it is on the ground (the radar)
            std::string label;
            bool ours = false;
            bool danger = false;
            bool target = false;
            float age = 0.f;
            float distance = 0.f;
        };
        std::vector<Marker> marks;
    };
    Overlay BuildOverlay() const;

    // Our 47 just behind the partner's stand-in, facing their way. False (and why) if it can't.
    bool RegroupToPartner(std::string& p_Why);
    // Off: the partner's pause menu doesn't pause our game (they are told it is open).
    void SetPauseTogether(bool p_On);
    // Whether our game should be held for the partner now (their pause, and our settings).
    bool WantPartnerHold() const { return m_PartnerWantsPause && m_PauseTogether && !m_PauseCapped && !m_PartnerMenuIgnored; }
    bool PartnerHoldsPause() const { return m_PartnerWantsPause; }
    double PartnerPausedFor() const { return m_PartnerWantsPause && m_PartnerPauseSince >= 0.0 ? m_Now - m_PartnerPauseSince : 0.0; }

    struct ChatLine {
        std::string text;
        bool ours = false;
        bool quick = false;
        double time = 0.0;
    };
    void AddChat(const std::string& p_Text, bool p_Ours, bool p_Quick);
    std::deque<ChatLine> CopyChat() const;
    void ClearChat();
    // The partner's lines so far (all of them, not just those kept): what is new since the Chat tab was seen.
    size_t PartnerChatCount() const;
    size_t m_PartnerChatCount = 0; // under m_ChatMutex

    // Called by the plugin.
    void OnSceneLoading(const coop::SceneDesc& p_Scene);
    void OnSceneCleared(bool full);
    void FinishSceneClear(const void* deletedContext=nullptr);
    bool AcceptsSceneClear(const void* sender,const void* primary) const { return m_SceneFactories.AcceptsClear(sender,primary); }

    // Polls whether the local 47 now exists. Returns true on the frame the mission becomes playable.
    bool UpdateSceneState(bool playing);
    double m_StablePlayerSince=-1.;
    const void* m_StablePlayer=nullptr;

    bool IsPartnerActor(const void* p_Character) const;
    void SetPartnerName(const std::string& p_Name) { m_PartnerName = p_Name; }
    // The partner's silhouette in Instinct: the game's own glow on their stand-in (a type of
    // ERenderGlowTypes; 0 off), shown only while our Instinct is held, like the game's targets.
    // -1: automatic (the game's own glow, allies type, once its colour is the partner's; the mod's
    // drawn silhouette until then or when the game's settings can't be found). 0: always drawn.
    // 1..29: that glow type of the game's (tests).
    void SetPartnerGlow(int p_Type) { m_PartnerGlow = p_Type; m_PartnerGlowAt = -100.0; }
    int PartnerGlow() const { return m_PartnerGlow < 0 ? (m_GlowColoured > 0 ? 2 : 0) : m_PartnerGlow; }
    void UpdatePartnerGlow(bool p_Show = true);
    bool InstinctHeld() const;
    // Instinct set to toggle in the game's options: each press turns it on or off ([partner] instinct_toggle).
    void SetInstinctToggle(bool p_Toggle) { m_InstinctToggle = p_Toggle; }
    bool m_InstinctToggle = false;
    mutable bool m_InstinctOn = false, m_InstinctWasDown = false;
    // Test: every property of the scene's entities whose name mentions glow, instinct or outline.
    std::string DescribeGlowProperties() const;
    // The game's own Instinct colours (its render settings entities, m_Glow<Type>Color...): which
    // class holds them, how many are loaded, and the colours of the types co-op may take over.
    std::string DescribeGlowSettings() const;
    // The "allies" glow type (no mission uses it) recoloured in the game's render settings, so the
    // partner glows in the game's own Instinct, in the partner colour. Number of settings changed.
    int ApplyPartnerGlowColour();
    void SetPartnerGlowColour(float p_R, float p_G, float p_B) { m_GlowColour[0] = p_R; m_GlowColour[1] = p_G; m_GlowColour[2] = p_B; m_GlowColouredAt = -100.0; m_GlowColoured = 0; }
    int GlowColoured() const { return m_GlowColoured; }
    // Test: the stand-in's raw pose (each bone's rotation, position and parent) and world matrix.
    std::string DumpStandInPose() const;
    void UpdatePeerAlerts();

    // For the test channel.
    bool HasPartner() const { return static_cast<bool>(m_Partner) && !m_PartnerHidden; }
    bool PartnerSpawnFailed() const { return m_PartnerSpawnFailed; }
    // For diagnostics: the stand-in's state, and why it isn't shown if it isn't.
    std::string DescribeStandIn() const;
    std::string ItemOwnersTest() const;
    size_t LastNpcCount() const { return m_NpcsById.size(); }
    bool GetPartnerPosition(coop::Vec3& p_Out) const;
    coop::Vec3 PartnerWanted() const { return m_PartnerWanted; }
    std::string DescribeNotAliveNpcs() const;
    std::string DescribePartner() const;
    std::string DumpRemoteBones(size_t p_Count) const; // test: the partner's pose as last given
    // Test channel: the stand-in's actor disabled or enabled the way level scripts do it
    // (ZActorPickerEffectState), or its geometry shown.
    std::string StandInTest(const std::string& p_What);
    // Test channel: the next stand-in spawns without its behaviour tree (1), its HTN domain (2) or both (3).
    void SetBrainless(int p_Mask) { m_Brainless = p_Mask; }
    int m_Brainless = 0;
    // Test channel: animation data of 47, the stand-in and one NPC.
    std::string DumpBones(size_t p_Bytes) const;
    std::string DumpAnimators();
    // Test channel: KillActor on the nearest NPC with a given damage event and death behaviour,
    // then what state it ended in.
    std::string TakedownTest(int p_DamageEvent, int p_DeathBehavior);
    std::string DescribeNearestNpc() const;
    std::string DescribeVictim() const;
    std::string KnockOutTest(uint32_t p_DeathType, uint32_t p_DeathContext);
    // Test channel: the stand-in copies the local 47's skeleton pose every frame.
    void SetMirror(bool p_On) { m_Mirror = p_On; m_PoseIdentity = false; }
    // Test: the partner's victim (the bot echoing our own takedown) is played by the nearest other
    // NPC whose skeleton fits, since our own victim is busy being ours.
    void SetVictimTest(bool p_On) { m_VictimTest = p_On; }
    // Test: 0 applies both the partner's victim transform and pose, 1 the pose only, 2 the move only.
    void SetVictimTestApply(int p_Mode) { m_VictimTestApply = p_Mode; }
    // Test: stops sending our victim, as walking away from the body would.
    void SetVictimSend(bool p_On) { m_VictimSendOff = !p_On; }
    void AddPartnerGuards() { GuardPartnerAi(true); }
    void SetGuardOnSpawn(bool p_On) { m_GuardOnSpawn = p_On; }
    // Only switch the visual resource. A hero-only kit must never be assigned to the NPC.
    void SetHeroSuitStandIn(bool on) { m_HeroSuitStandIn = on; if (m_PartnerActor) ApplyPartnerOutfit(); }
    bool m_HeroSuitStandIn = true;
    coop::OutfitWindow m_OutfitWindow;
    double m_RetrySuitAt = -1.0;
    unsigned m_SuitRetries = 0;
    // Test: the nearest item as if the partner took it (true), or put it back (false).
    std::string ItemTest(bool p_Take);
    std::string DoorTest();
    std::string RigScanTest();
    std::string DoorToggleTest();
    std::string DoorState();
    std::string GoToDoorTest();

    // Doors (sent along with items, see coop::ItemFlag_Door), by their scene key.
    struct Door {
        ZEntityRef ref;
        bool open = false;
        bool known = false;
    };
    std::unordered_map<uint64_t, Door> m_Doors;
    uintptr_t m_RatingController=0, m_RatingView=0;
    uint8_t m_DrawnRating=0, m_LastOwnRating=0;
    double m_RatingRefresh=0;
    bool m_RatingLogged=false;
    bool m_DoorsFound = false;
    std::unordered_map<uint64_t, double> m_DoorQuietUntil;
    double m_DoorsSearchAt = 0.0;
    void FindDoors();
    bool ReadSceneBricks();
    void RefreshSceneIndex();
    void BuildSceneIndex(bool refreshing);
    coop::SceneBricks m_SceneBricks;
    coop::PlacedWorld m_Placed;
    struct PlacedItem { const void* slot; coop::PlacedIdentity identity; size_t row; };
    mutable std::unordered_map<uint64_t,size_t> m_ItemRows;
    coop::PlacementKey PlacementOf(const ZEntityRef& ref,const ZHM5Item& item) const;
    std::unordered_map<const void*,coop::PlacementSource> m_ItemSources;
    std::vector<PlacedItem> m_PlacedScratch;
    double m_NextPlacedUpdate=0.;
    void RefreshPlacedItems(bool newIndex);
    uint64_t m_IndexingBrick = 0;
    std::unordered_map<uint64_t,uint64_t> m_KeyBricks;
    template<class Map> auto& Indexed(Map& map, uint64_t key) {
        m_KeyBricks[key] = m_IndexingBrick;
        return map[key];
    }
    void CollectDoorChanges(std::vector<coop::ItemChange>& p_Out);
    void ApplyPeerDoor(const coop::ItemChange& p_Change);
    void ForEachSceneEntity(const std::function<void(uint64_t, const ZEntityRef&)>& p_Do,
        SdkWorld* p_Index = nullptr) const;

    // Bodies (NPCs down), where each was last agreed to lie: moved in our game since (dragged,
    // dumped, put away), the partner is told once it rests. Moved by the partner, ours is moved
    // there (see MovedBody); put away by them, ours is hidden. A ragdoll set somewhere goes back to
    // where it lay (its matrix set once, every frame, or with the ragdoll off and on again in the
    // same frame: Paris, 3.280.0), so it is moved with its ragdoll off.
    struct Body : coop::BodyDisguise {
        coop::BodyRig swapRig;
        coop::Vec3 agreed;
        coop::Vec3 last;
        double stillSince = 0.0;
        double downAt = 0.0;
        bool hidden = false;
        bool gone = false;
        // What it wears: 47 taking its clothes changes it (the partner is told, see BodyOutfit).
        bool outfitKnown = false;
        const void* kit = nullptr;
        int32_t charset = -1;
        int32_t variation = -1;
        bool unseen = false; // the AI "unseen" switch pointed at it (see ApplyPeerBody)
        bool peerHidden = false; // put away in the partner's game: no drag, no knock-out icon here
        bool handled = false;    // dragged or dumped by our 47 since last told (only that is told)
        bool restTold = false; // where it came to lie, told once (it fell in our game: ours is the one that counts)
    };
    std::unordered_map<uint64_t, Body> m_Bodies;
    struct Deposit {
        coop::MsgVictimPose pose;
        double at = 0;
        bool pinned = false;
    };
    std::unordered_map<uint64_t,Deposit> m_DepositPoses;
    std::unordered_map<uint64_t,uint64_t> m_StorageFor;
    uint64_t m_DumpActor = 0, m_DumpActorAt = 0;
    void StoreDepositPose(const coop::MsgVictimPose& pose) override;
    bool PlaceDeposit(uint64_t id,ZActor* actor);
    void ClearDeposit(uint64_t id,ZActor* actor);
    std::unordered_map<uint64_t, std::pair<coop::ItemChange, double>> m_PendingBodyHides; // (change, deadline)
    // Bodies we put down for the partner (their kill or knock-out, shown here): where theirs
    // lies is where ours should.
    std::unordered_set<uint64_t> m_DownForPartner;

    // A body put where the partner has theirs: dragged on their screen (followed frame by frame),
    // or left lying somewhere else than ours fell. Pulled there by pushes on its ragdoll (nothing
    // else moves a body: see PullBody), then checked: one that won't come is hidden as before if it
    // was being moved out of sight.
    struct MovedBody {
        ZActor* actor = nullptr;
        coop::Transform want;
        double since = 0.0;        // when this stage began
        double lastHeld = -100.0;  // the partner's stream last placed it (a drag)
        enum Stage { Held, Settling, Waiting } stage = Held; // Waiting: a retry after a pull that stalled
        bool hiddenMove = false;   // moved out of sight (no one near): shown once it lies there
        bool drag = false;
        coop::Vec3 prev {}, vel {};
        bool hasPrev = false;
        float startOff = 0.f;
        coop::Vec3 startPos {}; // where it lay when the pull began (how far it really went)
        // The partner's drag: where their body is heading (their stream's speed), so ours follows
        // where it is going instead of trailing behind and being yanked.
        coop::Vec3 wantPrev {}, wantVel {};
        double wantAt = -1.0;
        // Unsticking: the best it got to, when it last got nearer, hops tried.
        float bestOff = 1e9f;
        double progressAt = 0.0, hopUntil = -1.0;
        int hops = 0, tries = 0;
    };
    std::unordered_map<uint64_t, MovedBody> m_MovedBodies;
    // Test: 0 as it should, 2 hidden as before (moved bodies hidden, drags not followed).
    int m_BodyMoveMode = 0;
    bool m_BodiesStuck = false;
    uint32_t m_BodyMovesOk = 0, m_BodyMovesFailed = 0, m_BodyHops = 0, m_BodyRetries = 0;
    double m_LastBodyPull = 0.0;
    double m_NextUnitCheck = 0.0;
    // Where on the body the pushes go (metres above its root) and on how many of its bones: tunable
    // from the test channel ("bodymove lever 0.3", "bodymove bones 12").
    float m_PullLever = 0.15f;
    uint32_t m_PullBoneCount = 12;
    bool CanMoveBodies() const;
    float PullBody(MovedBody& p_Body, float p_Dt);
    void HoldBody(uint64_t p_Id, ZActor* p_Actor, const coop::Transform& p_Xf);
    void LetGoBody(uint64_t p_Id);
    // Unseen to our AI (the switch the stand-in has): a body that lies elsewhere in the partner's
    // game, or is put away there, raises no alarm here.
    void MakeBodyUnseen(uint64_t p_Id, ZActor* p_Actor);
    // The shared id of one of the level's NPCs (0 if it isn't one, or is the stand-in).
    uint64_t NpcIdOf(ZActor* p_Actor) const;
    // A hit (an SHitInfo) dealt by our own 47: its weapon owner, read through the game's type info.
    bool HitByOurPlayer(const void* p_HitInfo) const;
    // Our 47 or the partner's stand-in within p_Range of p_Pos (someone would see a body move).
    bool SomeoneNear(const coop::Vec3& p_Pos, float p_Range) const;
    void MoveBodyTo(uint64_t p_Id, ZActor* p_Actor, const coop::Transform& p_Xf, bool p_Hidden = true);
    void UpdateMovedBodies();
    void ForgetMovedBody(uint64_t p_Id);
    void HideBodyForPartner(uint64_t p_Id, ZActor* p_Actor, bool p_PutAway);
    std::string DescribeMovedBodies() const;
    // Items the partner moved, held where they said for a moment (see ApplyPeerItem).
    struct PinnedItem {
        coop::Transform xf;
        double until = 0.0;
    };
    std::unordered_map<uint64_t, PinnedItem> m_PinnedItems;
    void HoldPinnedItems();
    bool ApplyPeerWorldItem(const coop::ItemChange& p_Change);
    uint64_t m_BodyDragTestId = 0;
    double m_BodyDragTestUntil = 0.0;
    void UpdateBodyDragTest();
    struct BodyProbe {
        bool active = false;
        uint64_t id = 0;
        ZActor* actor = nullptr;
        int method = 0;
        int frame = 0;
        coop::Transform from, to;
    } m_Probe;
    void UpdateBodyProbe();
    std::vector<ZEntityRef> m_BodyUnseen; // the scene's, freed with it
    void RememberBodyOutfit(Body& p_Body, ZActor* p_Actor);
    bool PrepareBodySwap(uint64_t id, Body& body, ZActor* actor);
    void SyncStrippedBody(uint64_t p_Id, Body& p_Body, ZActor* p_Actor);
    void CollectBodyChanges(std::vector<coop::ItemChange>& p_Out);
    bool ApplyPeerBody(const coop::ItemChange& p_Change);
    void AgreeBody(uint64_t p_Id, ZActor* p_Actor);
    std::string BodyTest(const std::string& p_Arg);
    // Team events the world wants sent to the partner (name, text), taken each frame while synced.
    std::vector<std::pair<std::string, std::string>> TakeOutgoingEvents() { return std::exchange(m_OutgoingEvents, {}); }
    // A body's outfit changed in the partner's game (47 took its clothes): "id repositoryId charset
    // variation nude". Kept and tried again for a while when that body isn't down here yet.
    void ApplyPeerBodyOutfit(const std::string& p_Text);
    bool ApplyPeerBodyOutfitNow(const std::string& p_Text);
    std::vector<std::pair<double, std::string>> m_PendingBodyOutfits; // (until, text)
    void RetryPeerBodyOutfits();
    // What the partner's 47 carries on its back (a rifle, a shotgun), on the stand-in's back.
    void SetPartnerBackItem(const std::string& p_RepositoryId) { m_BackSlot.wanted = p_RepositoryId; }
    // An item the partner dropped that our game doesn't have (from their loadout, or one they
    // threw): a copy of it put where theirs lies. "id repositoryId x y z qx qy qz qw".
    void ApplyPeerItemSpawn(const std::string& p_Text);
    std::string ItemSyncTest() const;
    // The game set an actor's outfit (ZActor_SetOutfit, hooked): a body's, told to the partner.
    void OnActorOutfitSet(ZActor* p_Actor, ZGlobalOutfitKit* p_Kit, int32_t p_Charset, int32_t p_Variation, bool p_Nude);
    // What the partner's 47 has in hand, in the stand-in's: a copy of it made here (by repository id)
    // and given to the stand-in the way the game gives NPCs their items, in its right hand.
    void RefreshHandVisual();
    bool ConfirmLocalFinish(const std::string& json);
    // What our own 47 has in hand: its repository id, empty if nothing.
    std::string LocalHeldItem() const;
    std::string HeldItemsTest() const;
    std::string StandInItemTest(const std::string& p_Arg);
    // An item made for the stand-in to carry: in its right hand, or on its back.
    struct StandInSlot {
        uint64_t visit=0,owner=0,dynamic=0;
        std::string wanted;
        std::string shown; // what it carries, or was asked for (ticket pending)
        TEntityRef<IItem> item;
        uint32_t ticket = 0;
        double askedAt = -1.0;
        double failedAt = -100.0;
        std::string failedFor;
        int attach = 0; // EAttachLocation
        bool weapon = false;
    };
    StandInSlot m_HandSlot;
    StandInSlot m_BackSlot { .attach = 3 }; // eALBack
    // Where each puppet was last put (see SetNpcTransform), for the pose hook's world pins.
    struct NpcPin {
        void* animator = nullptr;
        coop::Transform xf;
        double at = -100.0;
        coop::NpcPlacement placement;
    };
    std::unordered_map<uint64_t, NpcPin> m_NpcPins;
    std::unordered_map<uint64_t,void*> m_NpcPoseBindings;
    void ReleaseNpcBinding(uint64_t id);
    bool CanShareNpcPose(uint64_t id,ZActor* actor) const;
    std::vector<PoseHook::Pin> m_PinScratch;
    float m_PinTestYaw = 0.f; // test: puppets are put down turned by this many degrees
    // The script sync (WorldScript.h): the level's interactions by their place in the scene.
    std::unordered_map<uint64_t, ZEntityRef> m_ScriptRefs;
    std::vector<WorldScript::Fired> m_ScriptFired;
    struct PendingPin {
        uint64_t key;
        uint32_t pin;
        double at;
        int kind = 0;
        uint32_t bits = 0;
    };
    std::vector<PendingPin> m_PendingPins;
    void UpdateScriptSync();
    void ObserveVariationInput(void* source,const ZObjectRef& data,bool actorInput);
    void OnUseReceipt(const coop::MsgSceneDevice& state) override;
    bool SuppressSecondDebit(void* helper);
    void ObserveDevicePin(void* object, uint32_t pin, bool input, bool payload=false);
    void ObserveNpcAction(void* object, uint32_t pin, const ZObjectRef& data);
    void PeerDecision(uint64_t id, const coop::NpcAction& action) override;
    void ForgetNpcAction(uint64_t id) override { m_NpcActivities.erase(id); m_Speaking.erase(id); }
    void ObserveDeviceEvent(const std::string& name, const std::string& json);
    void SetRouteMode(bool host, bool active, bool synced) override;
    void BeginSceneClear(bool full);
    bool RequestClassProbes(const std::string& names);
    std::string TakeClassReport();
    uint8_t ReadNativeRating() override;
    void DisplayNativeRating(uint8_t local,uint8_t peer) override;
    void CollectDevices(std::vector<coop::MsgSceneDevice>& out) override;
    void CollectAccess(std::vector<coop::MsgSceneDevice>& out);
    coop::access::Book m_Access;
    std::unordered_set<uint64_t> m_AccessPickups;
    double m_NextAccess=0.;
    bool m_ReshareAccess=false;
    void ApplyDevice(const coop::MsgSceneDevice& state) override;
    std::optional<uint64_t> DeviceView() const override;
    std::span<const uint64_t> StagePrerequisites(uint64_t stage) const override;
    uint64_t PrerequisiteFact(uint64_t observation) const override;
    coop::story::State ReadPrerequisite(uint64_t key) const override;
    bool CanApplyBeforeIndex(const coop::MsgSceneDevice& state) const override;
    coop::ProjectionResult ProjectDevice(const coop::MsgSceneDevice& state,bool host) override;
    void ApplyPeerScriptPin(const std::string& p_Text);
    void RetryPeerScriptPins();
    double m_NextNpcTable = 0.0;
    void NoteNpcTable();
    void FlushNpcPins();
    bool m_StandInItemsOff = false; // the game faulted attaching one: none until the next mission
    double m_StandInChangedAt = -100.0; // the stand-in last shown, hidden or given an item (see UpdateRestart)
    int ForgetStandInItem(const ZEntityRef& p_Item);
    void UpdateStandInItem();
    void UpdateStandInSlot(StandInSlot& p_Slot, const char* p_Where);
    void DropStandInItem(StandInSlot& p_Slot);
    coop::PropRequests m_HandModels;
    uint64_t m_HandOwner=0;
    bool m_HandMasked=false;
    std::vector<coop::PropRequests::Completion> m_HandCompletions,m_HandReplies;
    void OnHandCreated(uint32_t ticket,TEntityRef<IItemBase> value);
    void UpdateHandModel();
    bool CurrentHand() const;
    void OnStandInItemCreated(uint32_t p_Ticket, TEntityRef<IItemBase> p_Item);
    int m_StandInAttach = 0; // EAttachLocation (test: other places)
    bool m_StandInWeapon = false;
    mutable double m_HeldCheckAt = 0.0;
    mutable coop::Transform m_LocalProp {};
    struct BlendSpot {
        ZEntityRef zone, action, inUse;
        uint64_t group=0;
        std::vector<uint64_t> props;
        bool masked=false;
    };
    struct BlendProp {
        ZEntityRef mesh,attachment;
        coop::Transform rest{},local{};
        uint64_t group=0;
        double seen=-100;
        bool attached=false,moved=false,visible=false;
    };
    struct BlendBinding { uint64_t spot=0,prop=0; };
    std::unordered_map<uint64_t,BlendSpot> m_BlendSpots;
    std::unordered_map<uint64_t,BlendProp> m_BlendProps;
    std::unordered_map<void*,uint64_t> m_BlendZones,m_BlendHands;
    std::unordered_map<uint64_t,BlendBinding> m_BlendTokens;
    coop::blend::Lease m_BlendPeer{};
    uint64_t m_BlendOwn=0,m_BlendLocked=0;
    mutable size_t m_BlendCursor=0;
    bool m_BlendYield=false;
    double m_BlendPoll=0;
    coop::Vec3 m_BlendStart{};
    void IndexBlend(uint64_t group,uint64_t parent,uint64_t id,const ZEntityRef& ref);
    void BindBlend(std::vector<WorldScript::Watched>& watch);
    bool BlendSignal(void* object,uint32_t pin,bool input);
    bool ReadBlend(coop::MsgAvatarState& state) const;
    void ReceiveBlend(const coop::MsgAvatarState& state);
    void UpdateBlend();
    void ReleaseBlend();
    struct PhoneVisual {
        ZEntityRef mesh;
        coop::Transform rest {};
        bool moved=false;
    };
    std::unordered_map<uint64_t,PhoneVisual> m_Phones;
    std::unordered_map<void*,uint64_t> m_PhoneActions;
    uint64_t m_LocalPhone=0, m_PeerPhone=0;
    double m_PhoneUntil=0;
    void UpdatePhoneVisual();
    coop::Transform m_PeerProp {};
    uint32_t m_PeerPropKey = 0;
    double m_PeerPropAt = -100, m_HandRefreshAt = 0;
    coop::HandContinuity m_HandContinuity;
    void ReadHandVisual(coop::MsgAvatarState& state) const override;
    void ShowHandVisual(const coop::MsgAvatarState& state) override;
    bool RestorePlayer(const coop::Transform& xf) override;
    bool ReadRestorePosition(coop::Transform& out) const override;
    mutable std::string m_HeldItem;
    mutable std::string m_BackItem; // on our 47's back (see LocalHeldItem)
    std::string m_BackItemSent;
    double m_BackItemSentAt = -100.0;
    uint64_t m_ItemTestId = 0;
    coop::Transform m_ItemTestXf;
    // True for an event about an NPC we killed only to mirror the partner's game.
    // p_EvenTargets: also a target's (which still count here, but aren't sent back to the partner).
    bool IsPartnerKillEvent(const std::string& p_EventJson, bool p_EvenTargets = false) const;
    // The NPCs, up and about, that one of the game's own events names (by repository id): our
    // game's AI is doing something with them. At most p_Max.
    std::vector<uint64_t> NpcsNamedIn(const std::string& p_EventJson, size_t p_Max = 6) const;
    // Calm NPCs in earshot of something our 47 threw since the last call.
    std::vector<uint64_t> TakeNoiseClaims();
    // Refresh native perception at a remote interaction without assigning ownership.
    void OnOwnShot();
    PartnerAudio m_PartnerAudio;
    void ObserveLocalAudio(const class ZHM5ItemWeapon* item,bool begin);
    void ObserveAudioInput(ZEntityRef entity,uint32_t pin,const ZObjectRef& data);
    void ObserveAudioOutput(ZEntityRef entity,uint32_t pin);
    void TickPartnerAudio();
    bool EmitPartnerAudio(bool begin);
    void StopPartnerAudio();
    // "3 of 35 NPCs ..." for the diagnostics.
    std::string DescribeNpcIds() const;
    std::string ScriptTest(const std::string& p_Arg);
    std::string PinTest(const std::string& p_Arg);
    std::string GotoTest(const std::string& p_Arg);
    std::string PickupTest(const std::string& p_Arg);
    // The Kill or Pacify event of the partner's victim came: its repository id (which later events
    // name it by) is kept, for an NPC with a name of its own. A crowd's "John Doe" is waited for
    // once only: kept by name, every later John Doe of ours was taken for the partner's.
    void AddPartnerKillKey(const std::string& p_Key, const std::string& p_EventJson);
    void NotePartnerVictim(ZActor* p_Actor);
    bool SharedName(const std::string& p_Name) const;
    std::vector<std::pair<std::string, double>> m_PendingSharedKills; // (name, until)
    // A Pacify (true) or Kill (false) event from our game: that NPC is knocked out, or no longer
    // just knocked out. IsPacified() doesn't say so.
    void NotePacified(const std::string& p_EventJson, bool p_Pacified);
    bool KilledHere(uint64_t p_Id) const override;
    // The game's Kill events of the last seconds, by the victim's name (the event has no id).
    std::unordered_map<std::string, double> m_KillEventsByName;
    // Test channel: every bone of the stand-in gets an identity rotation, to see the override.
    void SetPoseIdentity(bool p_On) { m_PoseIdentity = p_On; m_Mirror = p_On; }
    // Once a frame on the game thread: points the pose hook at the local 47 and the stand-in.
    void UpdatePoses();
    std::string BodyMoveTest(const std::string& p_Arg);
    std::string BodyProbeStart(const std::string& p_Arg);
    void SetBodyMoveMode(int p_Mode) { m_BodyMoveMode = p_Mode; m_BodiesStuck = false; }
    std::string DescribeVictims() const;
    // Test: puts our 47 that far behind the nearest standing NPC, facing the same way (ready to subdue).
    std::string StepBehindNearestNpc(float p_Distance, bool p_Loneliest = false);
    // 2 s of grace: a network gap must not hand the stand-in to its own AI (it walked off, then snapped back).
    bool PartnerPosed() const { return m_Now - m_RemotePoseTime < 2.0; }
    std::string DescribeActorAi() const;
    // Test channel trace: notifications and stand-in lifecycle, so a crash can be placed in time.
    void SetTrace(std::function<void(const std::string&)> p_Trace) { m_Trace = std::move(p_Trace); }
    // Test channel: "partner off" never spawns the stand-in, to tell its effects apart from the rest.
    void SetPartnerEnabled(bool p_Enabled) { m_PartnerEnabled = p_Enabled; }
    // Test channel: our 47's outfit can't be named (as on some players' PCs).
    void SetOutfitUnknownTest(bool p_On) { m_OutfitUnknownTest = p_On; }
    // Test channel: walk the stand-in with the game's AI instead of teleporting it.
    void SetPuppetMode(bool p_On) { m_PuppetMode = p_On; }
    PartnerPuppet& Puppet() { return m_Puppet; }
    // Test channel: log every frame of the stand-in's tracking to a CSV for a while.
    void StartTrackLog(const std::string& p_Path, double p_Seconds) { m_TrackPath = p_Path; m_TrackUntil = m_Now + p_Seconds; m_TrackStart = m_Now; }
    // The active camera's position and axes as JSON, for aiming test screenshots.
    std::string DescribeCamera() const;

    void SetClock(double now);

    static bool IsMissionScene(const std::string& p_Scene);
    static coop::Transform ToTransform(const SMatrix& p_Matrix);
    static SMatrix ToMatrix(const coop::Transform& p_Xf);

private:
    std::vector<std::pair<std::string, std::string>> m_OutgoingEvents;
    // Queued for the partner (at most 256 waiting: the oldest go first while nobody takes them).
    void Tell(const char* p_Name, std::string p_Text);
    bool m_ApplyingBodyOutfit = false; // our own ZActor_SetOutfit call, not told back
    enum class Spawn { Done, Waiting, Failed };

    Spawn SpawnPartner(const coop::Transform& p_Xf);
    static const TEntityRef<ZGlobalOutfitKit>* FindOutfitKit(const std::string& p_RepositoryId);
    coop::OutfitDesc StandInOutfit(const coop::OutfitDesc& p_Wanted);
    ZTemplateEntityFactory* PartnerTemplate(bool& p_Failed);
    void ApplyPartnerOutfit();
    ZActor* FindNpc(uint64_t p_Id) const;
    ZActor* NearestNpc(float* p_Distance) const;
    std::string OutfitKitToRepositoryId(ZGlobalOutfitKit* p_Kit) const;

    bool m_InScene = false;
    bool m_SceneClearing = false;
    bool ItemViewLive(uint64_t generation) const {
        return m_InScene && !m_SceneClearing && m_DeviceEpoch.Capture()==generation;
    }
    bool SetItemVisual(ZHM5Item* item,ZEntityRef ref,bool shown,bool pickup);
    bool SetItemShown(ZHM5Item* item,ZEntityRef ref,bool shown) { return SetItemVisual(item,ref,shown,shown); }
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
    struct Device {
        coop::story::Binding story=coop::story::Binding::None;
        coop::story::Delivery delivery;
        bool teamStage=false, resetSeen=false, handInResult=false, contractReceipt=false;
        void* stageRoot=nullptr;
        double repairAt=0;
        coop::DeviceKind kind = coop::DeviceKind::Count;
        ZEntityRef ref, room, full, nonempty, feedback;
        ZEntityRef fullValue, occupiedValue;
        uint64_t storageStamp=0;
        coop::HandInFeedback transfer;
        uint32_t timerAttempt=0;
        uint64_t timerDue=0;
        bool timerObserved=false;
        ZEntityRef dumpTrack, enterTrack, leaveTrack, closet;
        ZEntityRef soundInterrupt, soundBroken;
        uint64_t lastPulseAt = 0;
        coop::DeviceKind lastPulse = coop::DeviceKind::Count;
        bool breakSound = false, identifyIcon = false;
        uint8_t capacity = 0;
        bool active = false, occupied = false;
        bool known = false, safe = false, compromised = false, masked = false;
        int32_t faction = 0;
        ZEntityRef linked;
        uint64_t candidate = 0, selected = 0;
        double candidateAt = 0;
        coop::Vec3 candidatePos {};
    };
    coop::ProjectionResult ApplySecurityDevice(Device& device);
    coop::ProjectionResult ProjectStorage(const coop::MsgSceneDevice& state,Device& device);
    // Runtime selections are keyed by this scene's verified interaction graph.
    // The hook can copy a slot for comparison, never dereference it.
    struct UseSource {
        ZEntityRef logic,interactions,mechanics,applied,normal,alternate,consumer;
        uint64_t item=0, token=0, selectedAt=0;
        uint32_t attempted=0, clearing=0;
        uint64_t repairDue=0;
        bool active=false, observed=false;
        uint64_t ticket=0;
        bool kept=false;
    };
    struct HeldUse { uint64_t key, fingerprint; };
    struct UseSelection { void* slot; uint64_t at; uint8_t kind; HeldUse captured{}; uint64_t ticket=0; };
    static uint64_t UseFingerprint(const std::string& repo) {
        uint64_t hash=14695981039346656037ULL;
        for (unsigned char c:repo) {
            if (c>='A' && c<='F') c+='a'-'A';
            hash=(hash^c)*1099511628211ULL;
        }
        return hash<<3;
    }
    // A native item keyword proxy can outlive the pin that set it. Keep
    // scene-owned models until scene disposal, never as loose floor copies.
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
    // Temporary during the scene walk. Never read a previous scene's slot.
    std::unordered_map<uint64_t,void*> m_ConsumeChildren;
    coop::ActionConflicts m_UseConflicts; // guarded by m_DeviceMutex
    uint32_t m_DebitsKept=0;
    std::unordered_map<uint64_t,UseSource> m_Uses;
    std::unordered_map<void*,uint64_t> m_UseSources;
    std::unordered_map<uint64_t,UseSelection> m_UseSelections;
    std::unordered_map<void*,HeldUse> m_UseInventory;
    std::vector<uint64_t> m_TimedKeys;
    coop::ItemUseClaims m_UseHolds;
    void CollectUses(std::vector<coop::MsgSceneDevice>& out);
    coop::ProjectionResult ProjectUse(const coop::MsgSceneDevice& state);
    struct DevicePin { void* object; uint32_t pin; bool input; uint64_t time; bool replayed=false; uint64_t wear=0; };
    struct DeviceEvent { std::string value; uint64_t time; };
    mutable std::mutex m_DeviceMutex;
    coop::story::ContractReceipts m_ContractReceipts;
    std::unordered_map<void*,uint64_t> m_ContractPins;
    void BeginReceiptAuthority(bool host) override;
    std::vector<uint64_t> NativeReceipts() const override;
    void RestoreNativeReceipts(const std::vector<uint64_t>& keys) override;
    coop::ObservationEpoch m_DeviceEpoch, m_MissionEventEpoch;
    std::vector<DevicePin> m_DevicePins;
    std::vector<DeviceEvent> m_DeviceEvents;
    std::unordered_map<uint64_t, Device> m_Devices;
    struct EndStage {
        ZEntityRef intel, gate, unlockInput;
        uint64_t key=0;
        coop::story::Terminal role=coop::story::Terminal::None;
    };
    struct StoryEnding {
        ZEntityRef controller;
        std::vector<EndStage> stages;
        std::array<ZEntityRef,3> terminalBits{};
        coop::story::Terminal observed=coop::story::Terminal::None;
        uint64_t observedKey=0;
        coop::story::TerminalDelivery delivery;
        unsigned ambiguous=0;
    };
    std::vector<uint64_t> m_EndScan;
    size_t m_EndCursor=0;
    double m_NextEndScan=0.;
    std::unordered_map<uint64_t,coop::MsgSceneDevice> m_EndPending;
    std::vector<std::pair<void*,void*>> m_EndStageAliases;
    std::unordered_map<void*,EndStage> m_EndStages;
    std::unordered_map<uint64_t,StoryEnding> m_Endings;
    std::unordered_map<void*,uint64_t> m_EndControllers;
    void IndexStoryEnding(uint64_t parent,uint64_t id,uint64_t key,const ZEntityRef& ref,void* root);
    void BindStoryEndings(std::unordered_set<void*>& excluded);
    void ObserveStoryEnding(uint64_t key,coop::story::Terminal role,std::vector<coop::MsgSceneDevice>& out);
    void PollStoryEnding(std::vector<coop::MsgSceneDevice>& out);
    bool ApplyStoryEnding(const coop::MsgSceneDevice& state);
    std::vector<uint64_t> m_StoryKeys;
    double m_NextStoryPoll=0.;
    void DeliverStory(Device& d);
    struct StoryWriter { uint64_t key; ZEntityRef writer; coop::story::WriteKind kind; uint64_t brick; };
    struct StoryInput { ZEntityRef predicate; void* root; uint64_t dependent=0; bool unlockGetter=false; };
    struct StepOutput {
        ZEntityRef unlock,conditions,completed,permanentPath;
        bool verifiedJoin=false, verifiedOutput=false;
    };
    std::unordered_map<uint64_t,StepOutput> m_StepOutputs;
    struct RevealOutput { uint64_t fact=0; ZEntityRef output,profile; bool verified=false; };
    std::unordered_map<uint64_t,RevealOutput> m_RevealOutputs;
    std::unordered_map<uint64_t,std::vector<uint64_t>> m_StagePrerequisites;
    struct StoryEdge { int target; coop::story::WriteKind kind; };
    struct ContractEdge { int source, target; };
    struct RecipientCandidate {
        uint64_t gate,receipt,reply,brick;
        ZEntityRef received,finished;
        std::vector<ZEntityRef> joins;
        uint64_t conversation=0;
        ZEntityRef proxy{},drama{};
    };
    std::vector<RecipientCandidate> m_RecipientCandidates;
    struct ContractCandidate { uint64_t gate,key,brick; ZEntityRef target; };
    struct CoupledSpec {
        uint64_t marker,source,setter,nextSetter,main,prior,target,root,idle,parent,child,ready,step;
    };
    struct StoryGraph {
        std::vector<CoupledSpec> coupled;
        std::vector<StoryEdge> writers;
        std::vector<ContractEdge> contracts, dialogueChoices, buttonChoices;
        std::vector<coop::story::RecipientPath> recipients;
        std::vector<int> recipientJoins;
        int talkHelper=-1, talkFlag=-1, talkActor=-1;
        std::vector<std::pair<int,uint32_t>> completionOutputs;
        std::vector<ContractEdge> startedSetters;
        int setterTarget=-1;
        struct ProfessionSlots {
            int peer,team,local;
            uint64_t role;
            int observation=-1,poll=-1,stage=-1;
        };
        std::vector<ProfessionSlots> professions;
        std::vector<std::array<int,14>> approaches;
        struct PhaseSlots {
            int mode,done,owner,branch,screen,actor;
            struct Entry { int relay,poll,pending,target; uint64_t stateChild,innerPoll; bool terminal; };
            std::vector<Entry> entries;
            struct Effect { int relay,poll,notice,target; };
            std::vector<Effect> effects;
        };
        std::vector<PhaseSlots> phases;
        struct VariationSlots {
            int mode,actor;
            struct Entry { int target,mark,poll,relay; };
            std::vector<Entry> entries;
        };
        std::vector<VariationSlots> variations;
        struct SwitchSlots {
            int controller, helper;
            uint64_t prior,target;
            std::array<uint64_t,4> members;
            const char* pin;
            const char* inner;
            bool audio;
        };
        std::vector<SwitchSlots> switches;
        struct KeywordSlots { int proxy,actor,role; const char* name; };
        std::vector<KeywordSlots> keywords;
        int handInGate=-1;
    };
    std::vector<ContractCandidate> m_ContractCandidates;
    std::unordered_map<const void*,StoryGraph> m_StoryEdges;
    std::vector<StoryWriter> m_StoryWriters;
    std::vector<uint64_t> m_HandInKeys;
    using ItemGuid=std::pair<uint64_t,uint64_t>;
    struct GiveAction { ZEntityRef permission,source; ItemGuid item; int lastPermit=-1; ZEntityRef consumer{}; };
    using HandInItem=coop::HandInItem;
    struct HandInSource { uint64_t key; ItemGuid item; bool permitted=false; };
    std::map<uint64_t,GiveAction> m_GiveActions;
    std::set<ItemGuid> m_HandInPlacedTypes;
    std::unordered_map<void*,HandInSource> m_GiveSources;
    std::unordered_map<void*,uint64_t> m_GiveConsumers;
    coop::HandInTransfers::Inventory m_HandInInventory;
    coop::HandInTransfers m_HandInSelections;
    struct GiveInventory {
        bool placed=false, mirrored=false, other=false;
        std::vector<uint64_t> held;
    };
    struct HandInScan {
        std::map<ItemGuid,GiveInventory> groups;
        std::unordered_map<void*,HandInItem> physical;
        std::unordered_set<void*> watched;
    };
    std::map<ItemGuid,GiveInventory> m_GiveInventory;
    bool m_NewGiveInventory=false;
    void PrepareGiveInventory(HandInScan& scan);
    void SampleGiveItem(HandInScan& scan,GiveInventory& group,const ZEntityRef& ref,const ZHM5Item& item,bool held) const;
    void PublishGiveInventory(HandInScan scan,uint64_t generation);
    double m_HandInIndexAt=0.;
    bool m_HandInOfflineReset=false, m_HandInSession=false;
    void IndexGiveAction(ZEntityType** instance,ZEntityBlueprintFactoryBase* bp,uint64_t key);
    void ResetHandInAccess();
    std::vector<StoryInput> m_StoryInputs;
    void IndexStoryEdges(ZEntityType** instance,ZEntityBlueprintFactoryBase* blueprint,uint64_t parent,int64_t count);
    void BindStoryInputs(const std::unordered_set<void*>& failed);
    std::unordered_map<uint64_t, uint64_t> m_AlarmHelpers;
    std::unordered_map<void*, uint64_t> m_DeviceByPtr, m_ActionByPtr;
    std::unordered_set<void*> m_OffActions;
    std::unordered_map<void*,uint64_t> m_DeviceWatch;
    bool m_LastFireOff = false;
    coop::SceneActionOwners m_ActionOwners;
    std::unordered_map<uint64_t, uint64_t> m_PendingHiddenIds;
    uint64_t m_LastDumpKey = 0, m_LastDumpAt = 0, m_LastFireAction = 0, m_LastFireAt = 0;
    uint64_t m_FireMetricAt = 0, m_HideMetricAt = 0, m_LastHidden = 0, m_LastHiddenAt = 0;
    const STypeID* m_VipType = nullptr;
    const STypeID* m_ZoneType = nullptr;
    const STypeID* m_ContractEventType = nullptr;
    const STypeID* m_NodeType = nullptr;
    const STypeID* m_CoverType = nullptr;
    const STypeID* m_ActType = nullptr;
    // Only scene-owned dialog lines belonging to a conversation with 47.
    struct DialogLine {
        ZEntityRef ref, character;
        uint64_t group=0;
        double last=-100.;
    };
    struct Conversation {
        std::vector<uint64_t> lines;
        bool hero=false;
        uint64_t recipientGate=0; // positive native transfer, including NPC-only replies
        uint64_t choiceController=0;
        uint32_t startRevision=0;
        double localPlayerLineUntil=0.;
        double remoteUntil=-100.;
    };
    std::unordered_map<uint64_t,DialogLine> m_Lines;
    std::unordered_map<uint64_t,Conversation> m_Conversations;
    std::unordered_map<void*,uint64_t> m_LineByPtr;
    std::unordered_map<void*,uint64_t> m_TalkRoles;
    std::unordered_map<uint64_t,ZEntityRef> m_TalkActors;
    void PlayPeerLine(const std::string& text);
    uint64_t RecipientGate(uint64_t line) const override;
    bool RecipientReady(uint64_t gate) const override;
    struct ActivityPin { void* source; void* linked; uint32_t pin; uint64_t time; };
    std::vector<ActivityPin> m_ActivityPins;
    struct RoleBinding { ZEntityRef direct, drama; void* role = nullptr; };
    std::unordered_map<uint64_t, RoleBinding> m_RoleParts;
    std::unordered_map<void*, RoleBinding> m_Roles;
    std::unordered_map<uint64_t, ZEntityRef> m_Promoters;
    struct ActBinding { uint64_t parent, key; };
    std::unordered_map<void*, ActBinding> m_Acts, m_Screenplays;
    std::unordered_map<void*,ActBinding> m_FollowBehaviors;
    struct DialogueFlag { ZEntityRef flag, script; bool playing = false; };
    std::unordered_map<uint64_t,DialogueFlag> m_DialogueFlags;
    double m_NextDialogueScan = 0;
    mutable std::unordered_map<uint64_t,coop::SpeakingRole> m_Speaking;
    std::unordered_set<uint64_t> m_PeerSpeaking;
    std::vector<coop::DialogueClaim> m_DialogueClaims;
    std::vector<coop::DialogueClaim> TakeDialogueClaims() override { return std::exchange(m_DialogueClaims,{}); }
    double m_NextIntelRead = 0;
    std::vector<uint64_t> m_IntelKeys;
    std::unordered_map<void*, uint64_t> m_CoverKeys, m_Investigable;
    mutable std::unordered_map<uint64_t, coop::NpcActivity> m_NpcActivities;
    uint32_t m_UnlinkedCover = 0;
    double m_NextActivityScan = 0;
    void CollectActivities();
    void BindActivities();
    void BindConversationParticipants();
    std::unordered_set<void*> m_TalkNativeWatch;
    void IndexActivity(uint64_t parent, uint64_t id, uint64_t key, const ZEntityRef& ref);
    struct StateMember {
        uint64_t key=0;
        ZEntityRef script, native;
        bool conditional=false;
    };
    struct SwitchWatch { void* object; uint32_t pin; coop::story::SwitchEdge edge; bool operator==(const SwitchWatch&) const = default; };
    struct SwitchLayout {
        std::vector<uint64_t> members;
        std::vector<SwitchWatch> outputs;
        bool invalid=false;
    };
    struct SwitchSignal { uint64_t controller; uint32_t pin; coop::story::SwitchEdge edge; };
    std::unordered_map<uint64_t,SwitchLayout> m_SwitchLayouts;
    // Access only while holding m_DeviceMutex. No native reads in a callback.
    std::unordered_map<void*,std::vector<SwitchSignal>> m_SwitchSignals;
    std::unordered_map<uint64_t,coop::story::SwitchReceipt> m_SwitchInputs;
    std::atomic<bool> m_SwitchListening{false};
    void IndexSwitches(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,uint64_t parent);
    void BindSwitches(std::unordered_set<uint64_t>& roots);
    struct StateController {
        ZEntityRef native;
        uint64_t parentState=0, parentController=0, published=0;
        uint32_t publishedVisit=0;
        uint64_t finishedDialogue=0;
        uint32_t choiceRevision=0;
        ZEntityRef teamGate,localGate;
        uint64_t profession=0, choiceWear=0;
        double choiceUntil=0.;
        std::vector<uint64_t> members;
        coop::story::BranchDelivery selection;
        bool interactive=false;
    };
    struct ApproachGate {
        ZEntityRef nativeMode,peerValue,yes,no,poll,localGate,result;
        uint64_t controller=0,branch=0,positive=0,negative=0;
        coop::story::ApproachReceipt receipt;
        std::optional<coop::story::State> applied;
    };
    std::unordered_map<uint64_t,ApproachGate> m_Approaches;
    double m_ApproachReadAt=0., m_ApproachModeAt=0.;
    struct VariationGroup {
        struct Entry { uint64_t key; ZEntityRef target, mark, relay, poll; };
        coop::story::VariationSample::Marker marker;
        uint64_t actorKey=0, appliedInstance=0;
        ZEntityRef actor,mode,actorObject;
        std::vector<Entry> entries;
    };
    std::map<uint64_t,VariationGroup> m_Variations;
    struct VariationSlot {
        std::vector<uint64_t> groups;
        std::optional<coop::MsgSceneDevice> wanted;
        std::optional<uint64_t> published;
    };
    struct VariationSource { uint64_t actor, writer; };
    std::map<uint64_t,VariationSlot> m_VariationActors;
    std::unordered_map<void*,ZEntityRef> m_VariationLeaves;
    // Worker indexes and durable, pointer-free observed choices under m_DeviceMutex.
    std::unordered_map<void*,VariationSource> m_VariationMarks,m_VariationNative;
    std::unordered_map<void*,uint64_t> m_VariationTargets;
    std::unordered_map<uint64_t,uint64_t> m_VariationHistory;
    std::unordered_set<uint64_t> m_VariationObserved, m_RetargetedVariationWriters;
    void RecordVariationLocked(uint64_t actor, uint64_t writer);
    std::atomic<bool> m_VariationListening{false};
    void BindVariationActors();
    void BindVariationSignals();
    double m_VariationReadAt=0., m_VariationApplyAt=0.;
    void BindVariations(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,uint64_t parent);
    void CollectVariations(std::vector<coop::MsgSceneDevice>& out);
    void ReconcileVariations();
    struct KeywordCandidate { ZEntityRef wrapper,proxy,role; const char* name; uint64_t brick; };
    std::vector<KeywordCandidate> m_KeywordCandidates;
    void BindKeywordActors();
    struct KeywordBinding { ZEntityRef proxy,role; };
    struct KeywordGroup {
        ZEntityRef wrapper,object;
        ZActor* actor=nullptr; // opaque identity, verified against the live roster before use
        uint64_t actorKey=0,token=0,brick=0;
        const char* label=nullptr;
        std::vector<KeywordBinding> bindings;
        std::optional<bool> published;
        std::optional<coop::MsgSceneDevice> wanted;
        coop::story::KeywordDelivery delivery;
    };
    std::map<uint64_t,KeywordGroup> m_KeywordGroups;
    std::unordered_set<uint64_t> m_KeywordConflicts;
    double m_KeywordReadAt=0.;
    void BindKeywords(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp);
    void ResetKeywords();
    uint64_t KeywordInstance(const KeywordGroup& group) const;
    void CollectKeywords(std::vector<coop::MsgSceneDevice>& out);
    coop::ProjectionResult ProjectKeyword(const coop::MsgSceneDevice& state,bool host);
    void ResetVariations();
    coop::ProjectionResult ProjectVariation(const coop::MsgSceneDevice& state,bool host);
    bool m_ApproachSession=false;
    std::vector<uint64_t> m_LocalConditionBindings,m_HostConditionBindings;
    std::span<const uint64_t> SharedConditionBindings() const override;
    void SetHostConditionBindings(const std::vector<uint64_t>& keys) override;
    struct PhaseGroup {
        struct Entry { uint64_t key; ZEntityRef relay,poll,pending,target; bool terminal; void* emitter=nullptr; };
        uint64_t controller=0,branch=0,screen=0,terminalTarget=0,terminalMember=0;
        ZEntityRef mode,done,running,performer;
        std::vector<Entry> entries;
        coop::story::PhaseReceipt receipt;
        coop::story::PhasePlayback playback;
        struct Effect { uint64_t key; ZEntityRef relay,poll,notice,target; };
        std::vector<Effect> effects;
        coop::story::ScreenplayEffects live;
        uint32_t armedVisit=0, maskedVisit=0, nativeStart=0;
        std::optional<coop::MsgSceneDevice> restore;
    };
    std::unordered_map<uint64_t,PhaseGroup> m_ActPhases;
    std::unordered_map<void*,coop::ScreenplayStart> m_ScreenplayPerformers;
    size_t m_PhaseCandidates=0;
    double m_PhaseReadAt=0., m_PhaseModeAt=0.;
    uint32_t StoryVisit(uint64_t controller,uint64_t member) const;
    bool NativePhaseBranch(const PhaseGroup& group) const;
    bool ActTerminalReached(const PhaseGroup& group) const;
    coop::story::ScreenplaySignals m_PhaseSignals; // guarded by m_DeviceMutex
    bool m_PhaseListening=false;
    std::atomic<bool> m_PhaseHooksEnabled{false};
    void OnHostRouteCommitted(const coop::MsgSceneDevice& state,uint32_t visit) override;
    void BindPhaseSignals();
    void DeliverPhaseEffects(PhaseGroup& group);
    void CollectPhaseSignals(std::vector<coop::MsgSceneDevice>& out,
        std::unordered_set<uint64_t>& changedRoutes,std::unordered_set<uint64_t>& changedPhases);
    void CollectActPhases(std::vector<coop::MsgSceneDevice>& out);
    void ReconcileActPhases();
    coop::ProjectionResult PlayActPhases(PhaseGroup& group,uint32_t visit);
    coop::ProjectionResult ApplyActPhase(PhaseGroup& group,uint32_t visit);
    coop::ProjectionResult ProjectActPhase(const coop::MsgSceneDevice& state,PhaseGroup& group,bool host);
    void CollectApproaches(std::vector<coop::MsgSceneDevice>& out);
    void ReconcileApproaches();
    bool SetApproachMode(ApproachGate& gate,coop::story::State value);
    coop::ProjectionResult ProjectApproach(const coop::MsgSceneDevice& state,ApproachGate& gate,bool host);
    struct RouteChoice { uint64_t conversation,branch,controller=0; void* source; bool button=false, onStart=false; bool operator==(const RouteChoice&) const = default; };
    struct TalkButton {
        ZEntityRef native, helper, flag, actor;
        coop::story::DialoguePress use;
        uint32_t startRevision=0;
    };
    struct TalkSignal { size_t edge; bool native,flag; };
    std::unordered_map<uint64_t,TalkButton> m_TalkButtons;
    std::unordered_map<void*,TalkSignal> m_TalkSignals;
    void IndexTalkButton(uint64_t key,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,int helper,int flag,int glow);
    void ObserveTalkSignal(const DevicePin& pin);
    struct ProfessionGate {
        ZEntityRef peer,team,local;
        uint64_t role,key;
        ZEntityRef observation,poll,stage;
        bool excluded=false;
    };
    std::vector<uint64_t> m_PeerOutfitConditions;
    std::unordered_map<void*,ProfessionGate> m_ProfessionGates;
    std::unordered_map<uint64_t,ZEntityRef> m_RouteSetters;
    std::string m_LocalProfessionKit,m_PeerProfessionKit;
    std::atomic<uint64_t> m_LocalWearSerial{0};
    double m_ProfessionPoll=0.;
    void ReconcileProfessionGates();
    struct CoupledBinding {
        coop::story::CoupledRoute route;
        uint64_t setter,nextSetter;
        coop::story::CoupledReceipt receipt{};
    };
    struct CoupledSignal { void* object; uint32_t pin; uint64_t source; bool entry; bool operator==(const CoupledSignal&) const = default; };
    std::unordered_map<uint64_t,CoupledBinding> m_Coupled;
    std::vector<CoupledSignal> m_CoupledSignals;
    void CollectCoupled(std::vector<coop::MsgSceneDevice>& out);
    void ObserveCoupled(const DevicePin& pin);
    std::optional<coop::story::CoupledRoute> CoupledFor(uint64_t source) const override;
    coop::ProjectionResult AdvanceCoupled(coop::story::CoupledProgress& pair,const coop::MsgSceneDevice& action) override;
    coop::ProjectionResult TryCoupled(const coop::MsgSceneDevice& request,uint64_t previous,coop::MsgSceneDevice& result);
    std::vector<RouteChoice> m_ChoiceEdges;
    struct ChoiceSignal { size_t edge; uint32_t pin; };
    std::unordered_map<uint64_t,std::vector<std::pair<void*,uint32_t>>> m_CompletionOutputs;
    std::unordered_map<void*,ChoiceSignal> m_ChoiceSources;
    coop::ProjectionResult TryStoryChoice(const coop::MsgSceneDevice& request,uint64_t previous,coop::MsgSceneDevice& result) override;
    std::unordered_map<uint64_t,StateMember> m_StateMembers;
    std::unordered_map<uint64_t,StateController> m_StateControllers;
    std::unordered_map<uint64_t,coop::MsgSceneDevice> m_RestoringRoutes;
    double m_StatePollAt=0.;
    void BindStoryRoutes(std::vector<WorldScript::Watched>& watch);
    void CollectStoryRoutes(std::vector<coop::MsgSceneDevice>& out);
    uint64_t CurrentStoryBranch(const StateController& controller) const;
    coop::ProjectionResult ProjectStoryRoute(const coop::MsgSceneDevice& state,bool host);
    void RestoreStoryRoute(const coop::MsgSceneDevice& state) override;
    void ResetStoryRoutes() override;
    bool m_RouteHost = false, m_RouteActive = false;
    double m_NextRouteRead = 0;
    std::unordered_set<void*> m_RouteActors, m_RoutePrincipals;
    mutable std::unordered_set<uint64_t> m_RouteIds;
    struct ActorPath { uint64_t nativeId; uint64_t key; };
    std::unordered_map<void*,ActorPath> m_ActorPaths;
    uint64_t ActorNetworkId(const ZEntityRef& ref) const;
    void BindEvacuation();
    void CollectEvacuation(std::vector<coop::MsgSceneDevice>& out);
    coop::RefugeChoices m_RefugeChoices;
    coop::ProjectionResult ApplyRefuge(const coop::MsgSceneDevice& state);
    coop::ProjectionResult ApplyEvacNode(const coop::MsgSceneDevice& state, Device& node);
    void UpdateRefugeMasks();
    void ClearDevices(bool newScene = true);
    ZEntityRef m_VisitFlag,m_VisitStarted,m_VisitSetter;
    uint64_t m_GraveGuide=0, m_GraveIntro=0;
    uint64_t m_CourierOpen=0, m_CourierDone=0;
    bool m_CourierNativeCondition=false;
    ZEntityRef m_VisitActor;
    uint64_t m_VisitKey=0;
    coop::story::RouteRequest m_Visit;
    void IndexDevice(uint64_t group,uint64_t parent, uint64_t id, uint64_t key, const ZEntityRef& ref,void* root);
    void BindDevices(std::vector<WorldScript::Watched>& watch,bool refreshing);
    bool m_SceneLoading = false;
    coop::SceneDesc m_Scene;

    ZEntityRef m_Partner;
    ZActor* m_PartnerActor = nullptr;
    bool m_PartnerSpawnFailed = false;
    bool m_PartnerHidden = false;
    bool m_PartnerEnabled = true;
    bool m_OutfitUnknownTest = false;
    // Without poses from the partner (an older game build the hook can't attach to), the
    // stand-in walks by the game's AI instead.
    bool m_PuppetMode = true;
    bool m_PuppetFailed = false;
    double m_PuppetRequestStart = -1.0;
    ZEntityRef m_VrAnimator;
    ZActor* m_TakedownVictim = nullptr;
    bool m_Mirror = false;
    bool m_VictimTest = false;
    int m_VictimTestApply = 0;
    bool m_VictimSendOff = false;
    bool m_PoseIdentity = false;
    bool m_PoseHookFailed = false;
    std::vector<PoseHook::Bone> m_PoseScratch;
    std::vector<PoseHook::Bone> m_LocalBones;
    std::vector<PoseHook::Bone> m_RemoteBones;
    // The NPC our 47 is choking, killing or dragging, streamed to the partner.
    void PickLocalVictim();
    ZActor* m_LocalVictim = nullptr;
    uint64_t m_LocalVictimId = 0;
    double m_LocalVictimDownAt = -1.0;
    std::vector<PoseHook::Bone> m_VictimBones;
    // The partner's victim, posed and placed as on their screen.
    ZActor* m_RemoteVictim = nullptr;
    uint64_t m_RemoteVictimId = 0;
    void* m_RemoteVictimAnimator=nullptr;
    uint8_t m_RemoteVictimFlags = 0;
    std::vector<PoseHook::Bone> m_RemoteVictimBones;
    uint64_t m_VictimPosesShown = 0;
    int m_RemoteVictimRig = 0; // 0: not checked yet, 1: its skeleton fits the pose, -1: it doesn't
    int m_RemoteVictimRigDiffer = 0;
    std::unordered_set<ZActor*> m_RigRejected; // test only
    coop::Transform m_PartnerSentXf; // where the partner said they are, before the stand-in follows
    bool m_HasPartnerSentXf = false;

    // Scene items (see coop::ItemChange). Ours: what our 47 holds, and ones it let go of, followed
    // while they move. The partner's: hidden here while they hold them.
    struct TrackedItem {
        bool ours = false;
        double followUntil = 0.0;
        coop::Transform sent;
        coop::Vec3 from {};  // where our 47 let go of it
        coop::Vec3 last {};  // where it was at the last look
        bool landed = false; // thrown, and come down: its noise was told (see TakeNoiseClaims)
    };
    // Where things our 47 threw are flying and landing: NPCs in earshot are ours to run.
    std::vector<coop::Vec3> m_NoiseSpots;
    struct PerceptionProbe { coop::Vec3 point; double until; };
    std::vector<PerceptionProbe> m_PerceptionProbes;
    // Each NPC's repository id (the game's own events name NPCs by it), and back.
    mutable std::unordered_map<std::string, uint64_t> m_NpcByRepo;
    mutable double m_NpcByRepoAt = -100.0;
    mutable size_t m_NpcByRepoFor = 0;
    mutable const char* m_RepoProperty = nullptr;
    void RefreshNpcRepoIds() const;
    std::unordered_map<uint64_t, TrackedItem> m_Items;
    std::unordered_set<uint64_t> m_PeerHeldItems;
    std::unordered_set<uint64_t> m_ContestedItems;
    std::vector<std::pair<bool, std::string>> m_SharedPickups;
    void RecordPickup(bool p_Ours, std::string p_Title);
    std::unordered_map<uint64_t, std::pair<coop::ItemChange, double>> m_PendingPeerItems;
    double m_NextItemScan = 0.0;
    class ZHM5Item* FindItem(uint64_t p_Id, ZEntityRef& p_Ref) const;
    // Every item placed in the scene, by its place in the scene (as doors are, see
    // ForEachSceneEntity): an item's own entity id repeats for each copy of its template (the
    // tools on the table at the start of Freeform Training share theirs), and those weren't synced
    // at all. Rebound with the doors when a scene brick is added or retired.
    std::unordered_map<const void*, coop::PlacedIdentity> m_ItemKeys;
    std::unordered_set<uint64_t> m_SceneItemKeys;
    bool m_ItemKeysReady = false;
    uint64_t ItemKeyOf(const ZEntityRef& p_Ref) const;
    template <class F,class Inspect=std::nullptr_t>
    bool ForEachItem(F&& p_Do,bool p_All=false,Inspect inspect=nullptr) const;
    // Placed items within reach of our 47 at the last scan: one gone from the world since (picked
    // up into a stack, used up) was taken by us.
    std::unordered_map<uint64_t, coop::Vec3> m_NearItems;
    // Our own items that the partner's game doesn't have (our loadout's, thrown ones): told with
    // their repository id when we let go of them, so a copy appears there.
    std::unordered_map<uint64_t, std::string> m_DynamicTold;
    // Copies of the partner's such items, by the partner's id for them.
    struct ItemCopy {
        uint64_t visit=0,owner=0,dynamic=0;
        uint32_t ticket = 0; // the game making it (as the stand-in's own items are made)
        ZEntityRef item;
        coop::Transform xf;
        std::string repo;
        double askedAt = 0.0;
        bool hidden = false;
    };
    std::unordered_map<uint64_t, ItemCopy> m_Copies;
    // Spawns waiting for the stand-in (copies are made through it), with until when.
    std::vector<std::pair<double, std::string>> m_PendingSpawns;
    struct SpawnReply { coop::PropRequests::Completion completion; bool back; };
    std::vector<SpawnReply> m_SpawnReplies,m_SpawnReady;
    void PostSpawn(uint32_t ticket,TEntityRef<IItemBase> item,bool back);
    void PublishSpawn();
    void FinishBack(uint32_t ticket,TEntityRef<IItemBase> item);
    void OnCopyCreated(uint32_t p_Ticket, TEntityRef<IItemBase> p_Item);
    std::unordered_map<const void*, uint64_t> m_CopyByItem;
    void UpdateCopies();
    void RemoveCopy(uint64_t p_Id);
    std::string ItemRepository(const class ZHM5Item* p_Item) const;

    // The stand-in's skeleton against the partner's pose, after each outfit change.
    void CheckPartnerSkeleton();

    // Makes the stand-in deaf, blind and unseen to the AI (see SdkWorld.cpp).
    void GuardPartnerAi(bool p_Unseen);
    bool m_GuardOnSpawn = true; // test: off with "noguards", added later with "guards"
    void SetRailGuard(bool enabled);
    ZEntityRef m_RailGuard;
    bool m_RailActive=false, m_RailAttempted=false;
    double m_RailCheck=0;
    unsigned m_RailReports=0;
    ZEntityRef m_PartnerAi;
    ZEntityRef m_PartnerUnseen;
    // Destroy the template first, then its blueprint. Never assign ZResourcePtr.
    struct QnFactories {
        TResourcePtr<ZTemplateEntityBlueprintFactory> blueprint;
        TResourcePtr<ZTemplateEntityFactory> factory;
    };
    // These are the built-in class templates. No location,
    // character, spawned object, kit or actor handle belongs in this bank.
    struct ModuleFactories {
        coop::ModuleTemplate<QnFactories> ai, unseen, bundle, rail;
    };
    struct ClassProbe {
        std::string name;
        TResourcePtr<ZTemplateEntityFactory> factory;
    };
    struct PackageFactories {
        std::list<ClassProbe> probes;
        coop::SceneRequestSlot<PartnerPuppet::Factories> walking;
        coop::SceneRequestSlot<TResourcePtr<ZTemplateEntityFactory>> vrAnimator, partner;
    };
    struct SceneTemplates {}; // reserved for templates with per-location resources
    coop::SceneResources<PackageFactories,SceneTemplates,ModuleFactories> m_SceneFactories;
    struct Bundle {
        coop::MsgWardrobe drop;
        double since=0, issued=-1.;
        bool fromPeer=false;
        const void* action=nullptr;
        const void* object=nullptr;
    };
    std::unordered_map<uint32_t,Bundle> m_Bundles;
    std::unordered_map<const void*,double> m_BundleFirstSeen;
    double m_CheckBundles=0;
    bool SpawnBundle(const coop::MsgWardrobe&);
    ZEntityRef SpawnQn(const char* json, const char* name, ZEntityRef parent, coop::ModuleTemplate<QnFactories> ModuleFactories::* slot);
    int m_PartnerRig = 0; // 0: skeletons not compared yet, 1: compared (m_BoneMap)
    std::vector<int32_t> m_RigParents; // the stand-in's skeleton
    std::vector<int32_t> m_BoneMap;    // its bone -> the partner's 47 bone (empty: the same)
    double m_PartnerRigCheckAt = 0.0;
    // Hidden until its skeleton is matched and posed: a new body (joining, or a disguise change,
    // which rebuilds it) first shows in its raw arms-out pose, and the old match no longer fits.
    bool m_RigHidden = false;
    // Since when it waits for a match. Never more than a few seconds: a player saw no partner at
    // all, so after that it is shown as it is.
    double m_RigHiddenSince = -1.0;
    double m_PartnerRigReadyAt = 0.0;
    uint32_t m_RigBones=0;
    // The partner's 47's skeleton (its poses are in that layout), as they sent it. Matched against
    // ours only when they haven't: our 47's isn't theirs when they wear another outfit (a
    // disguise's has 231 bones, the suit's 233), and that twisted the stand-in's arms up.
    std::vector<int32_t> m_RemoteParents;
    // Ours, sent to them; found again when our rig changes.
    std::vector<int16_t> m_LocalParents;
    const void* m_LocalParentsRig = nullptr;
    uint32_t m_LocalParentsBones = 0;
    double m_NextParentRetry=0;
    unsigned m_ParentRetries=0;
    void ResetPartnerRig(double p_CheckIn);
    std::unordered_set<std::string> m_PartnerKills; // actor names and repository ids, for this mission
    void KillForPartner(ZActor* p_Actor, EDamageEvent p_Event, EDeathBehavior p_Behavior);
    bool PacifyForPartner(ZActor* p_Actor);
    // Knocks out (alive) or kills the partner's victim here, as it is on their screen.
    void PutDown(ZActor* p_Actor, uint64_t p_Id, uint8_t p_Flags);
    bool m_RemoteVictimDowned = false; // put down here already
    bool m_RemoteVictimDragged = false; // and moved since (a drag), so posed again
    // Its AI held still while the partner has it: standing beside our 47's takedown, it saw that
    // and raised the alarm, though the partner was taking it down at the same moment.
    bool m_RemoteVictimStilled = false;
    coop::Vec3 m_RemoteVictimDownPos;
    // Knocked out by the partner. There is no way to knock an NPC out on command, so here it is
    // killed without a ragdoll and held in the partner's last pose, but still reported as alive.
    std::unordered_set<uint64_t> m_HeldDown, m_LocalFinished;
    double m_RemotePoseTime = -100.0;
    double m_PartnerShownTime = 0.0;
    std::string m_TrackPath;
    double m_TrackUntil = 0.0;
    double m_TrackStart = 0.0;
    coop::Vec3 m_PartnerWanted {};
    double m_PartnerWantedTime = 0.0;
    float m_PartnerSpeed = 0.f;
    coop::Vec3 m_PartnerVelocity {};
    PartnerPuppet m_Puppet;
    // Its reference lives with the current scene's factories.
    bool m_PartnerTemplateRequested = false;
    double m_PartnerTemplateRequestTime = 0.0;
    bool m_HasPartnerOutfit = false;
    double m_PartnerOutfitWaitStart = -1.0;
    // What the stand-in waits for before it can be spawned (logged and told if it takes long), or
    // why it couldn't be; and the outfit it wears.
    Spawn WaitFor(const char* p_What);
    const char* m_SpawnWait = nullptr;
    double m_SpawnWaitSince = -1.0;
    int m_SpawnWaitTold = 0; // 1: logged, 2: told too
    std::string m_SpawnFailure;
    std::string m_StandInWears;
    bool m_StandInShownLogged = false;
    bool m_ToldCivilianStandIn = false;
    bool m_HasCivilianOutfit = false;
    double m_CivilianSearchAt = -100.0;
    coop::OutfitDesc m_CivilianOutfit;
    coop::OutfitDesc m_PartnerOutfit;
    std::string m_PartnerName = "Partner";
    int m_PartnerGlow = -1;
    double m_PartnerGlowAt = -100.0;
    int m_PartnerGlowSet = -1;
    float m_GlowColour[3] { 0.71f, 0.40f, 1.0f };
    int m_GlowColoured = 0;          // render settings recoloured in this scene
    double m_GlowColouredAt = -100.0;
    coop::Vec3 m_VictimPickPrev {};  // our 47 at the last victim pick (its speed)
    double m_VictimPickAt = -100.0;
    mutable std::vector<int32_t> m_SilhouetteParents;
    mutable const void* m_SilhouetteParentsOf = nullptr;
    mutable std::string m_SilhouetteWhy, m_SilhouetteTold; // why the partner's silhouette is or isn't drawn (the log)
    void* m_PartnerGlowOn = nullptr;

    mutable std::unordered_map<uint64_t, ZActor*> m_NpcsById;
    mutable coop::ActorRoster<ZActor> m_ActorRoster;
    mutable bool m_ActorRosterReady=false;
    mutable std::unordered_map<uint64_t,uint64_t> m_ListedInstances;
    void ReadActorRoster() const;
    void RefreshActorBindings();
    // What the NPC list leaves out (told in the log when it changes, at most every 10 s): actors
    // sharing an id (never synced), and disabled ones (not in the mission yet).
    mutable size_t m_ListLogged[3] = { SIZE_MAX, SIZE_MAX, SIZE_MAX };
    mutable double m_NextListLog = 0.0;
    mutable std::unordered_map<ZGlobalOutfitKit*, std::string> m_OutfitIdCache;
    mutable uint64_t m_WornHigh=0,m_WornLow=0;
    mutable std::string m_WornExact;
    mutable std::unordered_set<ZGlobalOutfitKit*> m_OutfitIdTold; // traced once: named another way, or not at all

    // "Viktor Novikov (guard)", or just "a guard" for the crowd's "John Doe".
    static std::string NpcLabel(const ZActor* p_Actor);
    struct MarkState {
        uint64_t id = 0;
        coop::Vec3 pos;
        double time = 0.0;
        bool ours = false;
        std::string label;
        bool danger = false;
        bool target = false;
        bool down = false; // marked already down (a body): not cleared for being down
    };
    bool m_EffectsSound=true;
    coop::sound::FlashQueue m_Flash;
    bool m_Feet = false;
    bool m_PartnerMenuIgnored = false;
    bool m_LocalPauseMenu = false;
    double m_MarkSeconds = 20.0;
    double m_PulseUntil = 0.0;
    double m_PartnerPauseSince = -1.0;
    bool m_PauseCapped = false;
    std::vector<MarkState> m_Marks;
    float m_ViewWidth = 0.f;
    float m_ViewHeight = 0.f;
    bool m_PauseTogether = false;
    bool m_PartnerWantsPause = false;
    std::deque<ChatLine> m_Chat; // under m_ChatMutex

    double m_Now = 0.0;
    std::function<void(const std::string&)> m_Trace;
    mutable std::mutex m_ChatMutex;
};
