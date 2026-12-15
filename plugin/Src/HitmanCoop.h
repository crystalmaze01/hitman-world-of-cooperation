#pragma once

#include <array>
#include <atomic>
#include <deque>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <map>
#include <set>
#include <string>

#include "IPluginInterface.h"
#include "Glacier/ZResource.h"

class ZGameLoopManager;
class ZTemplateEntityFactory;

#include "Hotkeys.h"
#include "coop/TeamLink.h"
#include "TeamChat.h"
#include "coop/Rescue.h"
#include "coop/NativeHub.h"
#include "coop/LobbyFollow.h"
#include "coop/FieldMap.h"
#include "coop/Language.h"
class ZRenderContext;
class ZRenderTargetView;
class ZRenderDepthStencilView;
#include "SdkWorld.h"
#include "TestChannel.h"
#include "Updater.h"
#include "coop/GameEvents.h"
#include "coop/RelaySocket.h"
#include "coop/Session.h"
#include "coop/TestPartner.h"

enum class ESceneLoadingStage;
class ZAchievementManagerSimple;
class ZDynamicObject;
class ZDynamicPageController;
class IBaseCharacter;
class ZKnowledge;
class ZApplicationEngineWin32;
struct SHitInfo;

// Two-player co-op for HITMAN World of Assassination. One player hosts from the in-game SDK
// menu and gets a join code from the co-op relay server (server/relay.py); the other joins with
// the code, or directly by address. No IOI, Peacock or store servers are involved.
class HitmanCoop : public IPluginInterface {
public:
    HitmanCoop();
    ~HitmanCoop() override;

    void Init() override;
    void OnEngineInitialized() override;
    void OnDrawUI(bool p_HasFocus) override;

private:
    static std::string ModsFolder();
    // A "category: text" line at info level (see Log.h).
    void AppendLog(const std::string& p_Line);
    std::string m_LogPath;
    int m_LogLevel = static_cast<int>(coop::LogLevel::Info); // [log] level (the UI changes it, the game thread reads it)
    bool m_LogAddresses = false;
    bool m_LogGuardDetection = false;
    void WriteLogHeader(int p_Patches);
    static std::string FileVersionOf(const std::string& p_Path);
    // The 10-second performance line (frame time, what the mod costs, the AI it skips).
    void LogPerf(double p_Now, double p_FrameGap, double p_ModMs);
    struct PerfWindow {
        double since = -1.0;
        uint32_t frames = 0;
        double frameSum = 0.0, frameMax = 0.0;
        double modSum = 0.0, modMax = 0.0;
        uint32_t gaps=0, over50=0, over100=0, inactive=0, slowUpdates=0, pageFaults=0;
        bool haveFaults=false;
        double maxGap=0, tickPeak=0, echoPeak=0, lockPeak=0;
        uint32_t skippedThinks = 0;
        uint32_t emptySlots = 0, clothRefs = 0, maskRefs = 0, nullHandles = 0, interiorRecords = 0, invalidTypes = 0;
    } m_Perf;
    std::atomic_uint32_t m_UiMaxUs{0};
    // The bug report (CO-OP > About): logs, crash reports, settings and diagnostics in one zip.
    void SaveBugReport(const std::string& p_Diagnostics);
    std::string BugReportResult() const;
    // Shared with the thread zipping it, which may outlive us (the game closing meanwhile).
    struct BugReportState {
        std::mutex mutex;
        std::string text;
    };
    std::shared_ptr<BugReportState> m_BugReport = std::make_shared<BugReportState>();

    void OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent);
    void OnLateCamera(const SGameUpdateEvent&);
    void ProcessCommands(double p_Now);
    void PublishStatus();
    void LoadSettings();
    void SaveSettings();
    static double Now();
    static std::string DetectGameVersion();
    // The engine parts this mod can't work without that the SDK couldn't find in this game build
    // (empty: all there). Co-op stays off with a message instead of crashing the game.
    static std::string MissingEngineParts();
    std::string m_Unsupported;
    // Set when this build is for another game version than the one running (see c_GameTarget):
    // co-op stays off then, instead of crashing on fields that moved.
    std::string m_WrongGame;
    std::atomic<const char*> m_StartError{nullptr};
    bool m_AnyGameVersion = false; // [general] any_game_version=1 skips that check
    std::string UnsupportedText() const;

    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnLoadScene, ZEntitySceneContext*, SSceneInitParameters&);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnLoadingStage, ZEntitySceneContext*, ESceneLoadingStage);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnClearScene, ZEntitySceneContext*, bool p_FullyUnloadScene);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnSignalOutputPin, ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnDeviceInput, ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data);
    // Our mission restarted (or a save of it loaded): the partner's restarts too.
    void OnMissionRestarted(const std::string& p_Scene);
    std::string m_ClearedMission; // the mission a full clear left, until the next scene
    std::string m_RequestedRestart; // decide only after the load type is known
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnActorHit, IBaseCharacter* th, const SHitInfo& p_HitInfo);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnFireProjectiles, ZHM5ItemWeapon* th, bool p_MayStartSound);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnActorSetOutfit, ZActor* th, TEntityRef<ZGlobalOutfitKit> p_Outfit, int32_t p_Charset,
        int32_t p_Variation, bool p_Nude);
    // The stand-in's alert level (its own, per NPC) is held at ambient: it never gets agitated,
    // searches, flees or fights, whatever it might still notice.
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnSetGameTension, ZKnowledge* th, EGameTension p_Tension);
    DECLARE_PLUGIN_DETOUR(
        HitmanCoop, void, OnEventSent, ZAchievementManagerSimple* th, uint32_t p_EventIndex, const ZDynamicObject& p_Event
    );
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnMenuAction, ZDynamicPageController*, ZDynamicObject&, void*);
    coop::ObserverMenu m_ObserverMenu;
    std::atomic<uint64_t> m_HideNativeUntil{0};
    bool SpecOverlayHidden() const;
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnDrawGameUi, ZRenderContext* ctx, ZRenderTargetView** views, uint32_t count, ZRenderDepthStencilView** depth, uint32_t flags, bool capture);
    double m_LastCueSent=-100;
    std::atomic<bool> m_GuestLocked{false}, m_GuestDenied{false};
    bool m_TestInput=false;
    // Digital actions also include guest quickload. Only the test channel injects input.
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnInputDigital, ZInputAction* th, int32_t p_ControllerId);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, float, OnInputAnalog, ZInputAction* th, int32_t p_ControllerId);
    // The level's own state as the game moves it (loading, preparing, activating, playing): what a
    // loading partner is told, and the moment the mission is playable.
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnSetGameState, ZLevelManager* th, ZLevelManager::EGameState p_State);
    // The game menus our player opens (the map, the notebook...): the partner sees which.
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnReleaseMenu, ZGameLoopManager*, const ZString&);
    DECLARE_PLUGIN_DETOUR(HitmanCoop, bool, OnTryOpenMenu, ZGameUIManagerEntity* th, EGameUIMenu p_Menu, bool p_Force);
    std::atomic<uint64_t> m_LoadedSave {0};
    double m_UnhostedSaveUntil=-1.;
    std::map<std::string,std::string> m_SaveStamps;
    std::map<std::string,uint64_t> m_SaveAccess;
    uint64_t m_LoadFileTime=0;
    double m_SaveLookupStarted=0;
    std::map<std::string,std::vector<uint8_t>> m_PendingSaves;
    std::vector<uint8_t> m_LastCoopFrame;
    bool m_SlotsScanned = false;
    double m_NextSlotScan = 0, m_LastCoopFrameAt = -100, m_SaveLoadArmed = -1000;
    void UpdateCoopSaves(double now, bool entered, const std::string& manual = {});
    std::atomic<int> m_LevelState { -1 };
    int m_LevelStateTold = -1;
    std::atomic<int> m_LastMenu { -1 };
    void UpdateLoadStage(double p_Now);
    // Our game's window in front or not (the game's own notice): the partner sees us as away.
    DECLARE_PLUGIN_DETOUR(HitmanCoop, void, OnWindowActivated, ZApplicationEngineWin32* th, bool p_Activated);
    std::atomic<bool> m_WindowActive { true };
    // Shots that hit the partner's stand-in since the last frame (no harm: their game decides).
    // Steam account check sent to the partner this connection (see OnlineWatch).
    bool m_AccountSent = false;
    // [online] hide_partner_kills_from_game: the old way, dropping the game's own online events for
    // NPCs killed only to match the partner's game. Off: never touch the game's online events
    // (dropping them is the first suspect for "signed in on another computer").
    std::atomic<bool> m_HidePartnerKills { false };
    bool m_CrashDump = true;
    double m_NextTailscaleCheck = 0.0;
    std::atomic<bool> m_TailscaleCopied { false };

    // Teamwork: ready checks, the 3-2-1 countdown, signals and "come to me" (as mission events).
    bool OnTeamEvent(const std::string& p_Name, const std::string& p_Json);
    void ReadyCheck(double p_Now);
    void StartCountdown(double p_Now);
    void SendSignal(double p_Now, int p_Signal);
    double m_ReadyAskedAt = -100.0;        // we asked
    double m_PartnerAskedReadyAt = -100.0; // they asked, not answered yet
    double m_CountdownEnd = -1.0;          // Now() clock; the UI draws it
    double m_LastCountdown = -100.0;
    double m_LastSignal = -100.0;
    double m_LastComeHere = -100.0;
    // The partner standing still: how long (they may have stepped away).
    coop::Vec3 m_PartnerLastPos {};
    double m_PartnerMovedAt = 0.0;

    // Co-op record, kept across sessions (under m_StatusMutex; saved by the UI thread).
    struct Record {
        int missions = 0;
        int silentAssassins = 0;
        int kills = 0;
        int targets = 0;
        int knockouts = 0;
        double seconds = 0.0;
    } m_Record;
    std::atomic<bool> m_SaveRequested { false };
    double m_RecordSavedAt = 0.0;

    // The end-of-mission summary, shown for a while (under m_StatusMutex).
    struct Summary {
        double at = -100.0;
        double seconds = 0.0;
        coop::MsgPlayerState ours, theirs;
        bool theirsKnown = false, nativeRating = false;
        std::string partner, silentAssassin;
    } m_Summary;

    // The session's status, taken once a frame (it walks every NPC's owner).
    coop::SessionStatus m_FrameStatus;

    // Our mission so far (from our game's events), shared with the partner along with what we are up to.
    coop::GameEvents::Tally m_Tally;
    double m_MissionStart = 0.0;
    double m_SyncedSince = -1.0;
    void UpdatePlayerState();
    void ShowDebrief();

    // Start together: our mission held paused while the partner's game loads into it.
    void UpdateWaitForPartner(double p_Now, const coop::SessionStatus& p_Status);
    double m_WaitEligibleUntil = 0.0;
    bool m_Waiting = false;
    double m_WaitStart = 0.0;
    double m_PeerBusySeenAt = -100.0;
    std::atomic<bool> m_SkipWait { false };
    static constexpr double c_WaitMax = 90.0;

    // Hotkeys (see Hotkeys.h, bound in the Hotkeys tab).
    void UpdateHotkeys(double p_Now);
    std::array<coop::hub::KeyEdge, Hotkeys::c_Count> m_BindDown {};
    void PollChatShortcut();
    double m_LastPing = -100.0;
    coop::team::Link m_Link;
    std::atomic<bool> m_LinkCancelled{false};
    uint64_t m_LinkVisit=0;
    uint32_t m_LinkEpoch=0;
    std::atomic<coop::team::Choice> m_LinkView{coop::team::Choice::Closed};
    void DrawTeamLink();
    void UpdateTeamLink(bool allowed,bool down,double now);

    // The mod's own cost, and the game's frame rate: on a slow PC the mod scans NPCs less often.
    double m_FrameEma = 1.0 / 60.0;
    double m_SlowSince = -1.0;
    bool m_SlowMode = false;
    std::atomic<float> m_ModCostMs { 0.f };

    // Our previous session's crash report and log, kept for a bug report.
    std::string m_PreviousCrash;

    // Game thread state. Hooks may run on other threads, so session access is serialized.
    std::recursive_mutex m_SessionMutex;
    SdkWorld m_World;
    std::unique_ptr<coop::Session> m_Session;
    std::unique_ptr<coop::TestPartner> m_TestPartner;
    std::string m_GameVersion;
    std::string m_LanAddress;
    std::string m_TailscaleAddress;
    bool m_FrameUpdateRegistered = false;
    std::shared_ptr<const coop::RelayState> m_Relay; // the current session's relay, if any
    bool m_RelayCodeShown = false;
    bool m_WelcomeShown = false;
    bool m_UiTraced = false;
    double m_NextHeartbeat = 0.0;

    double m_ClassReportAt = 0.0;

    std::mutex m_InputMutex;
    double m_InputLogUntil = 0.0;
    std::set<std::string> m_InputSeen;
    std::string m_PressAction;
    bool m_PressPending = false;
    int64_t m_PressFrame = -1;
    int64_t m_InputFrame = 0;
    double m_PressExpires = 0.0;
    std::set<std::string> m_AnalogSeen;
    std::map<std::string, std::pair<float, double>> m_AnalogHolds; // action -> value, until
    bool m_RelayFailShown = false;

    void WatchRelay(double p_Now);
    void RunTestChannel(double p_Now);

    // Co-op extras on the game thread: marks, reconnecting, telling the partner when a load is over.
    void MarkAimed(bool danger);
    bool KeyAllowed() const;      // our hotkeys count: the game has the focus, nobody types, no menu is open
    void UpdateReconnect(double p_Now);
    void UpdateBusy(double p_Now, double p_FrameGap);
    bool m_BusyTold = false;
    double m_BusyToldAt = 0.0;
    double m_LastFrame = 0.0;
    double m_SmoothSince = 0.0;
    double m_LastRegroup = -100.0;
    // The last join, retried when the connection is lost (not when refused or left).
    struct JoinMemory {
        std::string address, name, relay;
    };
    std::optional<JoinMemory> m_LastJoin;
    bool m_JoinedOnce = false; // connected with m_LastJoin at least once: its failures are worth retrying
    int m_ReconnectAttempt = 0;
    double m_ReconnectAt = 0.0;
    bool m_Reconnecting = false;

    // Render thread: the HUD, the partner's name tag and marks drawn over the game.
    void DrawHud(const coop::SessionStatus& p_Status, bool p_InMission, const SdkWorld::Overlay& p_Overlay, bool p_Reconnecting);
    void DrawOverlay(const SdkWorld::Overlay& p_Overlay, const coop::SessionStatus& p_Status);
    void DrawRadar(const SdkWorld::Overlay& p_Overlay, const coop::SessionStatus& p_Status, float p_Top);
    void DrawCompass(const SdkWorld::Overlay& p_Overlay, const coop::SessionStatus& p_Status);
    void DrawCountdown();
    void DrawPauseScreen(const coop::SessionStatus& p_Status);
    void DrawSummary();
    int m_HubPage=-1;
    int m_OptionsPage=0,m_ProgressPage=0;
    int m_FontCheck[3]{};
    bool m_FontFallback=false;
    double m_HubFocusUntil=0;
    void DrawHubPanel(const coop::SessionStatus&,bool,const std::optional<coop::RelayState>&);
    void DrawSection(int,const coop::SessionStatus&,bool,const std::optional<coop::RelayState>&);
    void DrawTeamChat(const coop::SessionStatus& status,bool focused);
    void CloseTeamChat();
    void DrawHeader(const coop::SessionStatus& p_Status, bool p_InMission);
    void StatusLine(const coop::SessionStatus& p_Status, bool p_InMission, ImVec4& p_Colour, std::string& p_Text) const;
    void DrawSteamFriends(bool p_Hosting);
    void DrawJoinBox();
    void DrawPlayTab(const coop::SessionStatus& p_Status, bool p_InMission, const std::optional<coop::RelayState>& p_Relay);
    void DrawChatTab(const coop::SessionStatus& p_Status);
    void DrawMissionTab(const coop::SessionStatus& p_Status,bool inMission);
    void DrawSettingsTab();
    void DrawHotkeysTab();
    void DrawAboutTab(const coop::SessionStatus& p_Status);
    std::string Diagnostics(const coop::SessionStatus& p_Status);
    std::string Hide(const std::string& p_Secret) const; // "••••••" in streamer mode
    void ApplySettings();                                // UI values to the game thread's copies
    size_t m_ChatSeen = 0;      // render thread: chat lines read (the Chat tab was open)
    int m_Capturing = -1;       // render thread: the action whose key is being bound
    std::string m_CopiedCode;   // render thread: the join code put on the clipboard
    std::atomic<bool> m_CodeCopied { false };
    SdkWorld::Overlay m_Overlay; // under m_StatusMutex
    bool m_OverlayReconnecting = false;
    // Also under m_StatusMutex, for the HUD: our mission stats, the start-together wait, the timer.
    coop::MsgPlayerState m_OverlayOurs;
    bool m_OverlayWaiting = false;
    double m_OverlayWaitLeft = 0.0;
    double m_OverlayTogether = -1.0; // seconds in the mission together, -1: not together
    double m_OverlayCountdownEnd = -1.0;
    int m_OverlayReady = 0;             // 1: we asked, waiting; 2: the partner asked us
    double m_OverlayPartnerStill = 0.0; // seconds the partner hasn't moved
    bool m_OverlayCanReconnect = false;
    // The partner's menu holds our game: since how long, and how long until it goes on anyway.
    bool m_OverlayPartnerHold = false;
    std::atomic<uint64_t> m_MenuRequest {0};
    coop::field::HudFrame m_HudFrame; // under m_StatusMutex with the overlay
    bool m_OverlayOwnMenu = false; // our own pause menu is open (the game's screen then)
    double m_OverlayPauseFor = 0.0;
    double m_OverlayPauseLeft = 0.0;
    // Render thread: the pause screen fading in and out, and what it said (kept while it fades).
    float m_PauseFx = 0.f;
    bool m_PauseWaiting = false;
    std::string m_PauseTitle, m_PauseLine, m_PauseFoot;
    std::atomic<double> m_PausePreviewUntil { -1.0 }; // Settings' preview button, the test channel's "pausescreen"
    std::string m_StandInText;          // for diagnostics: the partner's stand-in, and why it isn't shown
    double m_StandInTextAt = -1.0;
    std::string m_ItemText;             // for diagnostics: what of the items is shared (see SdkWorld::ItemSyncTest)
    coop::field::Placements m_LabelSpace;
    std::array<coop::field::Trace,2> m_MapTrails{};
    float m_HudBottom = 0.f;          // render thread: where the HUD ended this frame
    std::deque<float> m_PingHistory;  // render thread
    double m_PingSampleAt = 0.0;
    // Co-op through Steam (SteamLink): when it was last tried (until Steam is signed in).
    double m_SteamTriedAt = -100.0;
    bool m_SteamTold = false;
    // The CO-OP window: the page shown (Play, Chat, Mission, Settings, Controls, About), a Steam
    // invite waiting for hosting to start, and the join box to focus.
    uint64_t m_PendingInvite = 0;
    bool m_PendingOverlayInvite = false;
    bool m_FocusJoin = false;
    bool m_JoinOnly=false,m_PageStart=false;
    enum class ConnectError { None, Port, Server, Destination };
    std::atomic<ConnectError> m_ConnectError{ConnectError::None};
    void DrawInviteAddress();
    uint64_t m_ScratchId = 0;
    std::atomic<float> m_ViewWidth { 0.f };
    std::atomic<float> m_ViewHeight { 0.f };
    std::atomic<bool> m_WantText { false };
    std::atomic<bool> m_OverlayOpen { false }; // the mod menu is open (its clicks aren't marks)
    char m_ChatBuffer[coop::kMaxChatLen] = "";

    TestChannel m_Test;

    static std::string GameFolder();

    // Requests from the UI (render thread), handled on the game thread.
    struct Command {
        enum class Kind { Host, Join, Leave, Chat, Regroup, Ping, ComeHere, ReadyCheck, Countdown, Signal, Kick, Reconnect, AddBot, RemoveBot } kind;
        std::string address;   // join: code or address
        uint16_t port = 0;
        std::string name;
        std::string relay;     // co-op server, empty for none
        int value = 0;         // signal: which
        uint64_t menuToken=0;  // retires a native command before the next scene can apply it
    };

    std::mutex m_CommandMutex;
    std::vector<Command> m_Commands;
    void PushCommand(const Command& p_Command);

    // Status for the UI, written on the game thread.
    std::mutex m_StatusMutex;
    coop::SessionStatus m_Status;
    bool m_InMission = false;
    std::optional<coop::RelayState> m_RelayStatus;

    // UI state (render thread).
    char m_NameBuffer[64] = "Agent";
    char m_AddressBuffer[128] = "";
    char m_RelayBuffer[128] = "";
    int m_Port = coop::kDefaultPort;
    bool m_FollowHost = true;
    bool m_CorrectNpcs = true;
    float m_LocalBubble = 8.f;
    bool m_ShowHud = true;
    bool m_ShowNameTag = true;
    bool m_HideNicknames = false;
    coop::field::Layout m_FieldLayout{};
    int m_DragPanel=-1;
    coop::field::Point m_DragOffset{};
    bool EditLayout();
    bool m_ShowMarks = true;
    bool m_PauseTogether = false;
    bool m_AutoReconnect = true;
    bool m_ShowRadar = true;
    bool m_ShowCompass = false;
    bool m_TargetAssist = false;
    bool m_Streamer = false;
    bool m_AutoCopyCode = true;
    bool m_Feet = false;
    bool m_ColourBlind = false;
    bool m_MapNoPause = false;
    float m_OverlayScale = 1.f;
    float m_WindowScale = 1.f;
    int m_RadarRange = 0;     // 25, 50 or 100 m
    float m_RadarSize = 1.f;
    int m_MarkSeconds = 20;
    int m_SyncQuality = 1;    // low, normal, high
    float m_Colour[3] = { 0.43f, 0.78f, 1.f };
    void SampleGameLanguage(double now);  // game thread, owns all SDK strings
    void RefreshLanguage();             // UI thread, owns the combo and edit buffers
    std::atomic<Woc::PanelLocale> m_GamePanel{Woc::PanelLocale::Default};
    std::atomic<Woc::Language> m_GameText{Woc::Language::Game};
    Woc::Language m_LanguageChoice=Woc::Language::Game;
    bool m_InitialEnglish=Woc::defaultEnglish;
    double m_NextTextSample=0;
    bool m_PartnerEffectsSound = true;
    std::atomic<bool> m_PartnerEffectsSetting { true };
    bool m_Hotkeys = true;
    bool m_WaitForPartner = true;
    int m_HudCorner = 0;      // 0 top right, 1 top left, 2 bottom right, 3 bottom left
    float m_HudScale = 1.f;
    float m_HudOpacity = 0.68f;
    std::vector<std::string> m_RecentJoins; // the last few codes or addresses joined, newest first
    void RememberJoin(const std::string& p_Address);

    // Settings shared with the game thread.
    std::atomic<bool> m_PauseTogetherSetting { false };
    std::atomic<bool> m_StreamerSetting { false };
    std::atomic<bool> m_MapNoPauseSetting { false };
    std::atomic<bool> m_TargetAssistSetting { false };
    std::atomic<bool> m_FeetSetting { false };
    std::atomic<int> m_SyncQualitySetting { 1 };
    std::atomic<int> m_MarkSecondsSetting { 20 };
    std::atomic<uint32_t> m_ColourSetting { 0 };
    // Display toggles asked for by hotkeys (the UI owns those settings).
    std::atomic<bool> m_ToggleHudAsked { false };
    std::atomic<bool> m_ToggleRadarAsked { false };
    std::atomic<uint64_t> m_ChatRequested{0};
    coop::hub::ChatComposer m_Composer;
    Woc::TeamField<coop::kMaxChatLen> m_TeamDraft;
    double m_ChatReleaseBy=0;
    bool m_ChatReady=false;
    uint64_t m_DisplayedHubScope=0; // render thread
    coop::hub::Mailbox m_NativeHub;
    coop::LobbyFollow m_LobbyFollow;
    bool HandlePageSignal(uint32_t pin);
    std::atomic<unsigned> m_MenuEventCount{0};
    std::atomic<unsigned> m_UnhandledModals{0};
    double m_HubMessageUntil=0, m_HubBusyUntil=0;
    std::string m_HubMessage;
    bool m_WindowTookFocus = false;
    // The partner's silhouette in Instinct ([partner] instinct_silhouette), and when Instinct came on.
    bool m_ShowSilhouette = true;
    double m_ChatLastShown = -1.0;
    std::vector<uint64_t> m_PlayedWith; // Steam friends played co-op with, most recent first // the last chat line scrolled to (by its time)
    double m_InstinctSince = -1.0;
    std::atomic<bool> m_HideOverlay { false };
    std::atomic<bool> m_HotkeysSetting { true };
    std::atomic<bool> m_WaitForPartnerSetting { true };
    std::atomic<bool> m_AutoReconnectSetting { true };
    std::atomic<bool> m_FollowHostSetting { true };
    std::atomic<bool> m_CorrectNpcsSetting { true };
    std::atomic<float> m_LocalBubbleSetting { 8.f };
};

DECLARE_ZHM_PLUGIN(HitmanCoop)
