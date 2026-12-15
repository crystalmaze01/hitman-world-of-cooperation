#include "coop/TeamLink.h"
#include "coop/Language.h"
#include "coop/Session.h"
#include "coop/Rescue.h"
#include <charconv>
#include <atomic>
#include <chrono>
#include <random>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <limits>
#include <utility>

namespace coop {

namespace {
// Hunting, arresting or fighting (EGameTension 6 and up): after a 47, not just looking around.
constexpr uint8_t c_ChasingTension = 6;

// IDs distinguish successive joins even when both use the same UDP or relay endpoint.
uint64_t NextAssociation() {
    static std::atomic<uint64_t> next{[]() -> uint64_t {
        uint64_t seed = static_cast<uint64_t>(std::chrono::system_clock::now().time_since_epoch().count());
        try {
            std::random_device random;
            seed ^= static_cast<uint64_t>(random()) << 32;
            seed ^= random();
        } catch (const std::exception&) {
            // Entropy service unavailable. The clock still seeds a process-wide monotonic sequence.
        }
        return seed;
    }()};
    uint64_t id = next.fetch_add(1, std::memory_order_relaxed) & kMaxAssociation;
    while (!id) id = next.fetch_add(1, std::memory_order_relaxed) & kMaxAssociation;
    return id;
}

bool RequiresMission(std::string_view event) {
    return event=="Coop_Pin" || event=="Coop_Pickup" || event=="Coop_BackItem" ||
           event=="Coop_BodyOutfit" || event=="Coop_StoryVisit" || event=="Coop_DialogLine" ||
           event=="WoC_Link" || event=="Coop_FriendlyFire" || event=="Coop_ShotAudio";
}
}


// NPCs that haven't moved are still resent this often, so a lost snapshot can't leave one stale forever.
static constexpr double c_NpcRefreshInterval = 2.0;
static constexpr float c_NpcMoveThreshold = 0.05f;
static constexpr float c_NpcTurnThreshold = 0.035f; // about 2 degrees
static constexpr double c_HandshakeTimeout = 5.0;
// A newcomer may take the place of a partner silent this long (they are likely the same player
// reconnecting, whose old address the host still holds).
static constexpr double c_ReplaceSilence = 2.5;
// A frame gap this long is our own stall: the partner isn't timed out for what we didn't read.
static constexpr double c_StallGap = 1.5;
// A still skeleton may be renewed at 450 ms plus a far actor's
// three-tick sampling period (250 ms at 12 Hz). Leave one jitter margin.
static constexpr int c_MovingPoseMs = 800;
static constexpr double c_PoseHold = 1.5; // a puppet keeps its last pose this long without a new one

// Tools (the connection test, the bot) send no game version, so they never trigger the warning.
static bool VersionsDiffer(const std::string& p_A, const std::string& p_B) {
    return !p_A.empty() && !p_B.empty() && p_A != p_B;
}

const char* SessionStateName(SessionState p_State) {
    switch (p_State) {
        case SessionState::Idle: return "Idle";
        case SessionState::Listening: return "Hosting, waiting for a friend";
        case SessionState::Connecting: return "Connecting";
        case SessionState::Connected: return "Connected";
        case SessionState::Failed: return "Failed";
        default: return "Unknown";
    }
}

Session::Session(IGameWorld& p_World, SessionConfig p_Config) :
    m_World(p_World),
    m_Config(std::move(p_Config)),
    m_RemoteAvatar(m_Config.interpolationDelay),
    m_RemotePose(m_Config.interpolationDelay, 16),
    m_VictimXf(m_Config.interpolationDelay),
    m_VictimPose(m_Config.interpolationDelay, 16) {}

void Session::ResetVictim() {
    if (m_VictimShown)
        m_World.ReleaseRemoteVictim();

    m_VictimShown = false;
    m_VictimId = 0;
    m_VictimXf.Clear();
    m_VictimPose.Clear();
}

Session::~Session() = default;

void Session::RetireConnection() {
    m_DeathReload=false; m_DeathEpoch=0;
    m_NextLoadTicket=m_WaitingLoad=m_ReplyLoad=0;
    m_PeerWearSerial=m_PeerWearSample=0;
    m_PeerWearBound=false;
    if (m_Role == SessionRole::Host && m_Conn && m_Conn->Association()) {
        m_RetiredAssociations.push_back(m_Conn->Association());
        if (m_RetiredAssociations.size() > 32) m_RetiredAssociations.pop_front();
    }
    m_Conn.reset();
}

void Session::Host(std::unique_ptr<IDatagramSocket> p_Socket,bool resolvingSave) {
    ClearJournal();
    m_HaveResume=false;
    m_World.BeginReceiptAuthority(true);
    m_Socket = std::move(p_Socket);
    RetireConnection();
    m_Role = SessionRole::Host;
    m_State = SessionState::Listening;
    m_Message = "Hosting. Waiting for a friend to join.";
    m_PeerHandshaken = false;
    m_PeerReadyEpoch = 0;

    // The host may already be in a mission when it starts hosting.
    m_LocalInScene = m_World.IsInScene();

    m_ResolvingSave=m_LocalInScene && resolvingSave;
    if (m_LocalInScene && ++m_Epoch == 0)
        ++m_Epoch;

    Log(LogLevel::Info, "net", "hosting (mod %s, protocol %u, game %s, %s)", m_Config.modVersion.c_str(), kProtocolVersion,
        m_Config.gameVersion.c_str(), m_LocalInScene ? "already in a mission" : "not in a mission yet");
}

void Session::Join(std::unique_ptr<IDatagramSocket> p_Socket, const Endpoint& p_Host, double p_Now) {
    ClearJournal();
    m_HaveResume=false;
    m_World.BeginReceiptAuthority(false);
    m_Socket = std::move(p_Socket);
    RetireConnection();
    m_Conn = std::make_unique<Connection>(p_Host, uint16_t{}, uint16_t{}, NextAssociation());
    m_Role = SessionRole::Client;
    m_State = SessionState::Connecting;
    m_Message = "Connecting to " + p_Host.ToString() + "...";
    m_ConnectStart = p_Now;
    m_LostConnection = false;
    m_PeerStateAt = -1.0;
    m_PeerBusyUntil = 0.0;
    m_Epoch = 0;
    m_HostScene = {};
    m_LocalReadyEpoch = 0;
    m_LocalInScene = m_World.IsInScene();

    Log(LogLevel::Info, "net", "joining %s %s (mod %s, protocol %u, game %s)", p_Host.IsSteam() ? "through Steam," : p_Host.IsRelay() ? "through the co-op server," : "directly,",
        p_Host.ToString().c_str(), m_Config.modVersion.c_str(), kProtocolVersion, m_Config.gameVersion.c_str());

    MsgHello s_Hello;
    s_Hello.modVersion = m_Config.modVersion;
    s_Hello.gameVersion = m_Config.gameVersion;
    s_Hello.playerName = m_Config.playerName;
    m_Conn->SendReliable(MsgType::Hello, Encode(s_Hello));

    FlushTo(p_Now);
}

void Session::Leave(const std::string& p_Reason, double p_Now) {
    Log(LogLevel::Info, "net", "leaving: %s%s", p_Reason.c_str(), LinkSummary().c_str());

    if (m_Conn) {
        MsgReject s_Bye { p_Reason };
        m_Conn->SendReliable(MsgType::Disconnect, Encode(s_Bye));
        FlushTo(p_Now);
    }

    ResetSceneState();
    RetireConnection();
    m_Socket.reset();
    m_Role = SessionRole::None;
    m_State = SessionState::Idle;
    m_Message = p_Reason;
    m_LostConnection = false;
    m_PeerStateAt = -1.0;
    m_PeerName.clear();
    m_PeerGameVersion.clear();
    m_PeerHandshaken = false;
    m_Epoch = 0;
    m_HostScene = {};
    m_PeerReadyEpoch = 0;
    m_LocalReadyEpoch = 0;
    m_HasRemoteOutfit = false;
}

void Session::KickPeer(const std::string& p_Reason, double p_Now) {
    if (m_Role != SessionRole::Host || !m_Conn || !m_PeerHandshaken)
        return;

    const std::string s_Name = m_PeerName;
    m_Conn->SendReliable(MsgType::Disconnect, Encode(MsgReject { p_Reason }));
    FlushTo(p_Now);
    DropPeer(Woc::Text("Вы отключили игрока ", "You removed ") + s_Name + ".");
}

void Session::Fail(const std::string& p_Reason) {
    Log(LogLevel::Warn, "net", "session ended: %s%s", p_Reason.c_str(), LinkSummary().c_str());
    ResetSceneState();
    RetireConnection();
    m_Socket.reset();
    m_Role = SessionRole::None;
    m_State = SessionState::Failed;
    m_Message = p_Reason;
    m_PeerStateAt = -1.0;
    m_PeerHandshaken = false;
    m_HasRemoteOutfit = false;
    m_World.Notify(p_Reason);
}

void Session::DropPeer(const std::string& p_Reason) {
    Log(LogLevel::Info, "net", "partner gone: %s%s", p_Reason.c_str(), LinkSummary().c_str());
    ResetSceneState();
    m_PeerScene = {};
    RetireConnection();
    m_State = SessionState::Listening;
    m_Message = p_Reason + " Waiting for a friend to join.";
    m_PeerStateAt = -1.0;
    m_PeerBusyUntil = 0.0;
    m_PeerName.clear();
    m_PeerGameVersion.clear();
    m_PeerHandshaken = false;
    m_PeerReadyEpoch = 0;
    m_HasRemoteOutfit = false;
    m_World.Notify(p_Reason);
}

void Session::ResetSceneState(bool hostTransition) {
    m_RouteChoices.clear();
    ++m_PresentationVisit;
    m_Replies.clear(); m_HeardReplies.clear(); m_RecipientVisits.clear();
    if (std::exchange(m_WasSynced,false))
        OnSyncChanged(false,hostTransition);

    // A real epoch transition may arrive while this endpoint is already unready.
    if (m_Role==SessionRole::Client) m_Devices.clear();
    m_DeviceView={};
    m_NpcOwner.clear();
    m_DecisionGeneration.clear();
    m_OwnerChangedAt.clear();
    m_StoryCast.clear(); m_ScreenplayCast.clear();
    m_NextScriptWake=0.;
    m_RouteAvailability.streams.clear(); m_RouteInbox.Clear(); m_EarlyPoses.Clear(); m_ContinuingRoutes.clear();
    m_SpeakerRequests.clear(); m_OutgoingSpeakers.clear(); m_ParticipantRoutes.clear();
    m_CheckDone.reset();
    m_CheckIn={};
    m_LastCheck={};
    m_OwnerRepair.clear();
    m_RemoteAvatar.Clear();
    m_RemotePose.Clear();
    const bool hadRig=!m_PeerSkeleton.empty();
    m_PeerSkeleton.clear();
    m_PeerLayout=m_SentLayout=0; m_SentRigVisit=0;
    m_HasLocalSkeletonSent=false; m_LastSentSkeleton.clear();
    if (hadRig) m_World.SetRemoteSkeleton({});
    ResetVictim();
    m_HostNpcAlive.clear();
    m_DeadSince.clear();
    m_HostNpcs.clear();
    m_HostDead.clear();
    m_ClientNpcAlive.clear();
    m_KillRequested.clear();
    m_KillApplied.clear();
    m_NpcSent.clear();
    m_KnownDown.clear();
    m_PoseSent.clear();
    m_NpcCacheValid = false;
    m_ToldAboutMismatch = false;
}

void Session::FinishSaveLookup() {
    if (!std::exchange(m_ResolvingSave,false)) return;
    if (m_Role==SessionRole::Host && m_LocalInScene) SendSceneInfo();
}

void Session::OnLocalSceneLoaded(bool resolvingSave) {
    m_HasRemoteOutfit=false;
    ClearJournal();
    ResetSceneState();
    m_LocalInScene = true;
    m_DeathReload=false;
    m_ResolvingSave=resolvingSave && m_Role==SessionRole::Host;

    if (m_Role == SessionRole::Host) {
        m_PeerReadyEpoch=0;
        ++m_Epoch;

        if (m_Epoch == 0)
            ++m_Epoch;

        SendSceneInfo();

        if (!m_PeerScene.Empty() && !m_PeerScene.SameLocationAs(m_World.CurrentScene())) {
            m_World.Notify(m_PeerName + Woc::Text(" — локация ", " is in ") + LocationDisplayName(m_PeerScene.Location()) +
                Woc::Text(", другая локация. Выберите локацию, доступную обоим.", ", a different location. Pick a location you both own."));
        }
    }
    else if (m_Role == SessionRole::Client) {
        m_LocalReadyEpoch = 0;
        m_WaitingLoad=0;
        if (m_Conn && m_State==SessionState::Connected && m_Epoch && !m_HostScene.Empty()) {
            // A fresh local scene may still have the prior host descriptor.
            // Retire that association before accepting any old world data.
            if (!++m_NextLoadTicket) ++m_NextLoadTicket;
            m_WaitingLoad=m_NextLoadTicket;
            m_Conn->SendReliable(MsgType::SceneReady,Encode(MsgSceneReady{0,m_WaitingLoad}));
        } else if (m_HaveResume) ArmPlacement();
    }

    // Our load is done: the partner stops waiting.
    if (m_Conn && m_State == SessionState::Connected)
        m_Conn->SendReliable(MsgType::Busy, Encode(MsgBusy { 0 }));
}

void Session::OnLocalSceneUnloaded() {
    // Cleanup can synchronously signal another native callback. Retire our
    // ability to originate mission events before invoking any adapter code.
    if (!std::exchange(m_LocalInScene,false)) return;
    m_WaitingLoad=0;
    m_HasRemoteOutfit=false;
    ClearJournal();
    ResetSceneState();

    if (m_Role == SessionRole::Host) {
        SendSceneInfo();
    }
    else if (m_Role == SessionRole::Client) {
        if (m_LocalReadyEpoch != 0) {
            SendSceneReady(0);
            m_LocalReadyEpoch = 0;
        }

        SendClientScene(); // back in the menus
    }
}

void Session::TrackRecipientVisit(const MsgSceneDevice& d) {
    if (d.kind!=DeviceKind::HandIn) return;
    if (!d.active) {
        m_RecipientVisits.erase(d.key);
        std::erase_if(m_Replies,[&](const auto& e) {
            // A reordered future packet can still belong to the next visit.
            return e.cue.gate==d.key && (!e.incoming || e.cue.revision<=d.revision);
        });
    } else {
        // The animation and subsequent physical debit share one activation.
        m_RecipientVisits.try_emplace(d.key,d.revision);
    }
}

void Session::QueueReply(story::ReplyCue cue,bool incoming) {
    const auto view=m_World.DeviceView().value_or(0);
    if (!view || !cue.line || !cue.gate || !IsSynced() || m_Replies.size()>=48) return;
    for (const auto& e:m_Replies)
        if (e.cue.line==cue.line && e.incoming==incoming && e.cue.gate==cue.gate &&
            e.cue.revision==cue.revision && e.view==view) return;
    m_Replies.push_back({cue,view,m_TickNow+1.5,incoming});
}

void Session::FlushReplies() {
    if (m_Replies.empty()) return;
    if (!IsSynced() || !m_Conn) { m_Replies.clear(); return; }
    const auto visit=m_PresentationVisit;
    const auto view=m_World.DeviceView().value_or(0);
    const auto epoch=m_Epoch;
    // Rotate waiting lines without blocking an unrelated conversation. Remove
    // the entry before invoking native playback, which can re-enter teardown.
    for (size_t budget=m_Replies.size();budget && !m_Replies.empty();--budget) {
        auto e=m_Replies.front();
        m_Replies.pop_front();
        const auto gate=e.cue.gate;
        if (m_TickNow>=e.until || e.view!=view || m_World.RecipientGate(e.cue.line)!=gate ||
            (e.incoming ? (m_PeerUnavailable || m_PeerIncapacitated || !m_HaveRemoteAvatar ||
                           m_TickNow-m_LastPeerFrame>1.) : m_LocalUnavailable)) continue;
        const auto it=m_Devices.find(gate);
        if (it==m_Devices.end() || (e.incoming && it->second.revision<e.cue.revision)) {
            m_Replies.push_back(e);
            continue;
        }
        const auto& d=it->second;
        if (d.kind!=DeviceKind::HandIn || d.epoch!=epoch) continue;
        if (!d.active) {
            if (!e.incoming && !e.cue.revision) m_Replies.push_back(e);
            continue;
        }
        const auto start=m_RecipientVisits.find(gate);
        const auto anchor=start!=m_RecipientVisits.end()?start->second:d.revision;
        if (e.cue.revision && e.cue.revision!=anchor && e.cue.revision!=d.revision) continue;
        if (m_Role==SessionRole::Host && e.incoming!=m_ClientDevices.contains(gate)) continue;
        const auto token=std::tuple{gate,anchor,e.cue.line,e.incoming};
        if (std::find(m_HeardReplies.begin(),m_HeardReplies.end(),token)!=m_HeardReplies.end()) continue;
        e.cue.revision=d.revision;
        if (!m_World.RecipientReady(gate)) { m_Replies.push_back(e); continue; }
        if (m_HeardReplies.size()>=256) m_HeardReplies.pop_front();
        m_HeardReplies.push_back(token);
        if (e.incoming) {
            m_World.OnPeerMissionEvent("Coop_DialogLine",std::to_string(e.cue.line));
            if (visit!=m_PresentationVisit || epoch!=m_Epoch || !m_Conn || !IsSynced() ||
                m_World.DeviceView().value_or(0)!=view) return;
        } else {
            const MsgMissionEvent line{"Coop_DialogLine",e.cue.Text(),epoch};
            m_Conn->SendReliable(MsgType::MissionEvent,Encode(line));
        }
    }
}

void Session::SendMissionEvent(const std::string& p_Name, const std::string& p_Json) {
    if (m_State != SessionState::Connected || !m_Conn)
        return;

    MsgMissionEvent s_Event { p_Name, p_Json.size() > kMaxEventJson ? p_Json.substr(0, kMaxEventJson) : p_Json, SyncedEpoch() };
    if (RequiresMission(p_Name) && !s_Event.epoch) return;
    if (p_Name=="WoC_Link" && (m_LocalUnavailable || team::Read(p_Json)<0)) return;
    if (p_Name=="Coop_DialogLine") {
        if (m_LocalUnavailable) return;
        auto cue=story::ReplyCue::Parse(p_Json);
        if (!cue.line || cue.gate) return;
        cue.gate=m_World.RecipientGate(cue.line);
        if (cue.gate) { QueueReply(cue,false); return; }
    }
    if (p_Name=="Coop_ShotAudio") {
        // A stale sound must not be retransmitted after a load or block mission events.
        if (s_Event.epoch && !m_LocalUnavailable && sound::Cue::Parse(p_Json).key) {
            s_Event.json=std::to_string(static_cast<uint32_t>(static_cast<uint64_t>(m_TickNow*1000.)))+"/"+p_Json;
            m_Conn->SendUnreliable(MsgType::MissionEvent,Encode(s_Event));
        }
        return;
    }
    m_Conn->SendReliable(MsgType::MissionEvent, Encode(s_Event));
}

void Session::QueueSpeaker(DialogueClaim speaker,double until) {
    if (!speaker.id || m_LocalUnavailable || m_Config.localTestPartner) return;
    if (m_OutgoingSpeakers.size()>=256 && !m_OutgoingSpeakers.contains(speaker.id)) return;
    m_OutgoingSpeakers[speaker.id]={speaker,OwnerGeneration(speaker.id),until};
}

void Session::FlushSpeakers(double now) {
    const auto visit=m_PresentationVisit;
    const auto& actors=Npcs();
    if (visit!=m_PresentationVisit || !m_Conn || !IsSynced()) return;
    std::erase_if(m_OutgoingSpeakers,[&](const auto& pair){
        const auto& [id,request]=pair;
        if (now>=request.until || m_LocalUnavailable || RetiredActor(id) ||
            request.generation!=OwnerGeneration(id) ||
            std::none_of(actors.begin(),actors.end(),[&](const auto& n){ return request.claim.Matches(n); }))
            return true;
        uint32_t observed=0;
        if (OwnerOf(id)==NpcOwner_Host) {
            const auto pose=m_Puppets.find(id);
            if (pose==m_Puppets.end() || !pose->second.hasPosition) return false;
            observed=pose->second.positionTimeMs;
        }
        const auto tenths=static_cast<uint16_t>(std::clamp((request.until-now)*10.,1.,1200.));
        return m_Conn->SendReliable(MsgType::NpcClaim,Encode(MsgNpcClaim{
            m_Epoch,id,tenths,true,request.generation,observed}));
    });
}

void Session::ClaimNpc(uint64_t p_Id, double p_Now, double p_Seconds, const char* p_Why, bool story) {
    if (p_Id == 0 || !IsSynced() || !m_Conn || m_LocalUnavailable)
        return;

    p_Seconds = std::clamp(p_Seconds, 0.5, 120.0);
    if (story && m_Role==SessionRole::Client) {
        const auto visit=m_PresentationVisit;
        const auto& actors=Npcs();
        if (visit!=m_PresentationVisit) return;
        for (const auto& n:actors) if (n.id==p_Id && n.Alive() && !(n.flags & NpcFlag_Pacified)) {
            QueueSpeaker({p_Id,n.localInstance,0},p_Now+p_Seconds);
            break;
        }
        return;
    }
    if (story) m_StoryCast.insert(p_Id);
    const bool s_New = !Claimed(p_Id);
    double& s_Until = m_ClaimedUntil[p_Id];
    s_Until = std::max(s_Until, p_Now + p_Seconds);
    const bool s_Theirs = OwnerOf(p_Id) != MyOwner();

    // Client: the host hears of a new claim, and of one kept going before what it knows runs out.
    if (m_Role == SessionRole::Client) {
        double& s_Told = m_ClaimToldUntil[p_Id];

        if (s_New || s_Told < p_Now + 1.5 || s_Until > s_Told + 5.0) {
            const double s_For = std::clamp(s_Until - p_Now, 0.5, 120.0);
            m_Conn->SendReliable(MsgType::NpcClaim, Encode(MsgNpcClaim { m_Epoch, p_Id, static_cast<uint16_t>(s_For * 10.0),story }));
            s_Told = s_Until;
        }
    }

    if (!s_New)
        return;

    ++m_LogCount.claims;
    Log(LogLevel::Debug, "npc", "%016llx %s%s (ours for %.0f s)", static_cast<unsigned long long>(p_Id), p_Why ? p_Why : "claimed",
        s_Theirs ? ": ours to run from now" : "", p_Seconds);

    // A puppet here: its own AI back at once, before the hit's reaction is decided.
    if (m_Puppeted.count(p_Id))
        ReconcilePuppets();

    // Host: the owners are looked at now, so the client's game hears straight away that this NPC
    // is ours (both games ran it until the next look).
    if (m_Role == SessionRole::Host && s_Theirs)
        m_NextOwnerCheck = std::min(m_NextOwnerCheck, p_Now);

    // Old claims go (a long fight keeps renewing its own).
    std::erase_if(m_ClaimedUntil, [&](const auto& p_Claim) { return p_Claim.second < p_Now - 10.0; });
    std::erase_if(m_ClaimToldUntil, [&](const auto& p_Claim) { return p_Claim.second < p_Now - 10.0; });
}

void Session::SendChat(const std::string& p_Text, bool p_Quick) {
    if (m_State != SessionState::Connected || !m_Conn || p_Text.empty())
        return;

    m_Conn->SendReliable(MsgType::Chat, Encode(MsgChat { static_cast<uint8_t>(p_Quick ? 1 : 0), p_Text.substr(0, kMaxChatLen) }));
}

void Session::SendMark(uint64_t p_Id, const Vec3& p_Pos, uint8_t p_Kind) {
    if (IsSynced())
        m_Conn->SendReliable(MsgType::Mark, Encode(MsgMark { m_Epoch, p_Id, p_Pos, p_Kind }));
}

void Session::NotifyBusy(double p_Now, uint16_t p_Seconds, uint8_t p_Stage, const std::string& p_Scene) {
    if (m_State != SessionState::Connected || !m_Conn)
        return;

    MsgBusy s_Busy { p_Seconds, p_Seconds == 0 ? static_cast<uint8_t>(LoadStage_None) : p_Stage, p_Seconds == 0 ? std::string() : p_Scene.substr(0, 256) };
    m_Conn->SendReliable(MsgType::Busy, Encode(s_Busy));
    FlushTo(p_Now); // now: the stall may come before the next tick
}

bool Session::Admit(RateGate& p_Gate, double p_Now, double p_PerSecond, double p_Burst) {
    if (p_Gate.Take(p_Now, p_PerSecond, p_Burst))
        return true;

    ++m_FloodDropped;

    if (p_Now - m_FloodToldAt > 30.0) {
        m_FloodToldAt = p_Now;
        m_World.Notify(Woc::Text("Слишком много сообщений от ", "Too many messages from ") + (m_PeerName.empty() ? std::string(Woc::Text("напарника", "your partner")) : m_PeerName) +
            Woc::Text(". Часть сообщений пропущена.", ". Some were skipped."));
    }

    return false;
}

void Session::UpdatePlayerState(double p_Now) {
    if (!m_Conn)
        return;

    // Twice a second, and soon after a change (unreliable: a lost one is replaced by the next).
    const bool s_Changed = !(m_LocalState == m_LocalStateSent);
    const bool s_AwayChanged = ((m_LocalState.flags ^ m_LocalStateSent.flags) & PlayerFlag_Away) != 0;

    if (p_Now < m_NextStateSend && !s_AwayChanged && !(s_Changed && p_Now - m_LastStateSend > 0.15))
        return;

    m_Conn->SendUnreliable(MsgType::PlayerState, Encode(m_LocalState));
    m_LocalStateSent = m_LocalState;
    m_LastStateSend = p_Now;
    m_NextStateSend = p_Now + 0.5;
}

bool Session::GetHostScene(SceneDesc& p_Out) const {
    if (m_Role != SessionRole::Client || m_State != SessionState::Connected || m_HostScene.Empty())
        return false;

    p_Out = m_HostScene;
    return true;
}

void Session::GetHostNpcs(std::vector<NpcState>& p_Out) const {
    for (const auto& [s_Id, s_Npc] : m_HostNpcs) {
        NpcState s_State = s_Npc;

        if (m_HostDead.count(s_Id))
            s_State.flags &= ~NpcFlag_Alive;

        p_Out.push_back(s_State);
    }
}

bool Session::RedirectFor(const SceneDesc& p_Loading, SceneDesc& p_Out) const {
    SceneDesc s_Host;

    if (!GetHostScene(s_Host) || s_Host.SameAs(p_Loading) || !s_Host.SameLocationAs(p_Loading))
        return false;

    // A brick redirect cannot change the active contract's objectives.
    if (!s_Host.contract.empty() && s_Host.contract!=p_Loading.contract) return false;
    p_Out = s_Host;
    return true;
}

SessionStatus Session::Status() const {
    SessionStatus s_Status;
    s_Status.role = m_Role;
    s_Status.localTestPartner = m_Config.localTestPartner && m_Role==SessionRole::Host;
    s_Status.state = m_State;
    s_Status.message = m_Message;
    s_Status.peerName = m_PeerName;
    s_Status.peerGameVersion = m_PeerGameVersion;
    s_Status.peerModVersion = m_PeerModVersion;
    s_Status.synced = IsSynced();
    s_Status.down = m_DownId != 0;
    s_Status.spectating = m_Spectating;
    s_Status.peerDown = m_PeerDown && m_TickNow - m_LastPeerFrame < .55;
    s_Status.canHelp = m_CanHelp && s_Status.peerDown;
    s_Status.rescueDistance=s_Status.peerDown ? m_RescueDistance : -1.f;
    if (const auto it=m_Suits.find(m_NearSuit); it!=m_Suits.end() && !m_LocalUnavailable) {
        s_Status.suitAt=it->second.xf.pos;
        s_Status.suitTitle=m_SuitTitle;
        s_Status.suitDistance=m_SuitDistance;
    }
    s_Status.rescueProgress = m_DownId ? m_RescueProgress : m_PeerProgress;
    s_Status.rescueSeconds = m_DownId ? static_cast<int>(std::ceil(std::clamp(m_DownUntil-m_TickNow,0.,double(kRescueSeconds)))) :
        (s_Status.peerDown ? m_PeerRescueSeconds : 0);
    s_Status.epoch = m_Epoch;
    s_Status.hostScene = m_Role == SessionRole::Client ? m_HostScene : SceneDesc {};
    s_Status.peerScene = m_Role == SessionRole::Host ? m_PeerScene : SceneDesc {};
    s_Status.npcsTracked = m_Role == SessionRole::Host ? m_HostNpcAlive.size() : m_HostNpcs.size();
    s_Status.posesReceived = m_PosesReceived;

    if (m_Conn) {
        s_Status.stats = m_Conn->Stats();
        s_Status.peerAddress = m_Conn->Remote().ToString();
    }

    s_Status.npcsPuppeted = m_Puppeted.size();
    s_Status.ownerCheck = m_OwnerCheck;
    s_Status.npcCheck = m_LastCheck;

    for (const auto& [s_Id, s_Owner] : m_NpcOwner)
        s_Status.npcsOwnedByClient += s_Owner == NpcOwner_Client ? 1 : 0;

    s_Status.peerBusy = m_PeerBusyUntil > m_LastTick;
    s_Status.peerPaused = m_PartnerPaused;
    s_Status.congested = m_Congested;
    s_Status.lostConnection = m_LostConnection;
    s_Status.playbackDelayMs = m_RemoteAvatar.Delay() * 1000.0;
    s_Status.sendKbps = m_SendKbps;

    if (s_Status.peerBusy) {
        s_Status.peerBusyStage = m_PeerBusyStage;
        s_Status.peerBusyScene = m_PeerBusyScene;
    }

    if (IsSynced() && m_RatingEpoch==m_Epoch)
        s_Status.teamRating=TeamRating(m_RatingLocal,m_RatingPeer);
    s_Status.peerStateKnown = m_State == SessionState::Connected && m_PeerStateAt >= 0.0 && m_LastTick - m_PeerStateAt < 3.0;

    if (s_Status.peerStateKnown)
        s_Status.peerState = m_PeerState;

    if (m_Conn && m_State == SessionState::Connected && m_Conn->HasReceived())
        s_Status.peerSilence = std::max(0.0, m_LastTick - m_Conn->LastReceiveTime());

    s_Status.floodDropped = m_FloodDropped;
    return s_Status;
}

bool Session::IsSynced() const {
    if (m_WaitingLoad || m_ResolvingSave || m_MoveSelf || m_State != SessionState::Connected || !m_LocalInScene || m_Epoch == 0 || !m_World.IsInScene())
        return false;

    const auto local = m_World.CurrentContract();
    const auto& remote = m_Role==SessionRole::Host ? m_PeerContract : m_HostScene.contract;
    if (!local.empty() && !remote.empty() && local!=remote) return false;
    if (m_Role == SessionRole::Host)
        return m_PeerReadyEpoch == m_Epoch;

    return !m_HostScene.Empty() && m_LocalReadyEpoch == m_Epoch;
}

uint32_t Session::SyncedEpoch() const {
    return IsSynced() ? m_Epoch : 0;
}

void Session::Tick(double p_Now, float p_Dt) {
    if (m_Role == SessionRole::None)
        return;

    m_TickNow = p_Now;
    if (m_Role==SessionRole::Host && m_LocalInScene && m_World.IsInScene() && !IsSynced() && !m_Devices.empty())
        ProjectDeviceFacts(p_Now);

    // A long gap since the last tick is our own stall (a load): what the partner sent meanwhile is
    // only being read now, so their silence isn't counted until it has been.
    if (m_LastTick >= 0.0 && p_Now - m_LastTick > c_StallGap)
        m_StallGraceUntil = p_Now + 3.0;

    m_LastTick = p_Now;
    m_NpcCacheValid = false;
    ReceivePackets(p_Now);

    if (m_Role == SessionRole::None)
        return;

    if (m_Role == SessionRole::Client && m_State == SessionState::Connecting &&
        p_Now - m_ConnectStart > m_Config.connectTimeout) {
        if (m_Conn && m_Conn->Remote().IsSteam())
            Fail("No answer from your friend through Steam. Check that their game is still hosting, and that they have this HITMAN Co-op version too.");
        else if (m_Conn && m_Conn->Remote().IsRelay())
            Fail(Woc::Text("Нет ответа через сервер кооператива. Проверьте код и убедитесь, что сеанс активен.", "No response from the server. Check the code and host session."));
        else
            Fail("No answer from the host. Check the address, and that the host forwarded UDP port " +
                std::to_string(m_Conn ? m_Conn->Remote().port : kDefaultPort) + " or that you share a VPN like Tailscale.");

        m_LostConnection = true; // no answer, not a refusal: worth another try if this host was reachable before
        return;
    }

    if (m_Conn) {
        const bool s_Handshaken = m_Role == SessionRole::Client || m_PeerHandshaken;
        const double s_Silence = p_Now - m_Conn->LastReceiveTime();

        if (m_Role == SessionRole::Host && !m_PeerHandshaken && p_Now - m_PeerAcceptedAt > c_HandshakeTimeout) {
            DropPeer(Woc::Text("Подключение прервано.", "Connection interrupted."));
        }
        else if (m_Conn->Overflowed()) {
            if (m_Role == SessionRole::Host)
                DropPeer(Woc::Text("Канал связи с напарником перегружен.", "Connection to your partner overloaded."));
            else {
                Fail(Woc::Text("Канал связи с хостом перегружен.", "Connection to host overloaded."));
                m_LostConnection = true;
            }

            return;
        }
        else if (s_Handshaken && m_State == SessionState::Connected && m_Conn->HasReceived() &&
            s_Silence > m_Config.timeout && p_Now >= m_StallGraceUntil && p_Now >= m_PeerBusyUntil) {
            if (m_Role == SessionRole::Host)
                DropPeer(m_PeerName + Woc::Text(" не отвечает.", " timed out."));
            else {
                Fail(Woc::Text("Потеряна связь с хостом.", "Lost connection to host."));
                m_LostConnection = true;
            }

            return;
        }
    }

    // Finish the host position even if the guest dropped during the load.
    // RestorePositions may retire the session or the scene synchronously.
    const auto visit=m_PresentationVisit;
    RestorePositions(p_Now);
    if (visit!=m_PresentationVisit) return;
    if (m_LocalInScene && !m_WaitingLoad && !m_ResolvingSave && !m_MoveSelf) RestorePlacedObjects();
    if (visit!=m_PresentationVisit) return;
    if (m_State == SessionState::Connected) {
        LogStats(p_Now);
        UpdateLink(p_Now);
        UpdatePlayerState(p_Now);
        if (visit!=m_PresentationVisit) return;
        UpdateScene();
        if (visit!=m_PresentationVisit) return;
        UpdateRescue(p_Now);
        if (visit!=m_PresentationVisit) return;
        // A spectator has no active inventory or rig to poll. Keep playing
        // the live side's camera, pose and world stream.
        UpdateOutfit();
        if (visit!=m_PresentationVisit) return;
        if (!ObserverOnly()) UpdateSkeleton(p_Now);
        if (visit!=m_PresentationVisit) return;
        UpdateAvatar(p_Now);
        if (visit!=m_PresentationVisit) return;
        if (!ObserverOnly()) UpdateItems();
        if (visit!=m_PresentationVisit) return;
        UpdateDevices();
        if (visit!=m_PresentationVisit) return;
        FlushReplies();
        if (visit!=m_PresentationVisit) return;
        if (m_ProposalOverflow) {
            Leave(Woc::Text("Очередь действий миссии переполнена.", "Mission action queue is full."),p_Now);
            return;
        }
        DrainWorldRestore();
        if (visit!=m_PresentationVisit) return;
        UpdateRating(p_Now);
        if (visit!=m_PresentationVisit) return;
        UpdateAlerts(p_Now);
        if (visit!=m_PresentationVisit) return;
        UpdateDecisions(p_Now);
        if (visit!=m_PresentationVisit) return;
        // The private test client has no second NPC simulation or renderer.
        // Keep real player, rescue, item, death and story events running.
        const bool echoHost=m_Config.localTestPartner && m_Role==SessionRole::Host;
        if (!echoHost) UpdateSharedNpcs(p_Now);
        if (visit!=m_PresentationVisit) return;
        if (!echoHost && m_Role == SessionRole::Host && IsSynced()) SendOwnerRepair();
        ApplyHearing();
        if (visit!=m_PresentationVisit) return;
        if (!echoHost) SendNpcCheck(p_Now);
        if (visit!=m_PresentationVisit) return;
        UpdatePause();
        if (visit!=m_PresentationVisit) return;

        // Walking every actor in the level is the most expensive thing the mod does, so it runs at
        // npcScanRate instead of every frame. The client's blend uses the time since the last scan.
        m_NpcScanDt += p_Dt;

        if (p_Now >= m_NextNpcScan) {
            m_NextNpcScan = std::max(m_NextNpcScan + 1.0 / m_Config.npcScanRate, p_Now);

            if (m_Role == SessionRole::Host)
                UpdateNpcsHost(p_Now);
            else
                UpdateNpcsClient(std::min(m_NpcScanDt, 0.25f));

            m_NpcScanDt = 0.f;
        }
    }

    FlushTo(p_Now);
}

void Session::FlushTo(double p_Now) {
    if (!m_Conn || !m_Socket)
        return;

    m_OutScratch.clear();
    m_Conn->Flush(p_Now, m_OutScratch);

    for (const auto& s_Datagram : m_OutScratch)
        m_Socket->SendTo(m_Conn->Remote(), s_Datagram.data(), s_Datagram.size());
}

void Session::ReceivePackets(double p_Now) {
    uint8_t s_Buffer[2048];
    Endpoint s_From;

    for (int s_Guard = 0; s_Guard < 512 && m_Socket; ++s_Guard) {
        const int s_Size = m_Socket->RecvFrom(s_From, s_Buffer, sizeof(s_Buffer));

        if (s_Size < 0)
            break;

        const auto association = Connection::PacketAssociation(s_Buffer, static_cast<size_t>(s_Size));
        if (!association) continue;
        const bool current = m_Conn && s_From == m_Conn->Remote() && *association == m_Conn->Association();
        if (!current) {
            if (m_Role != SessionRole::Host ||
                std::find(m_RetiredAssociations.begin(), m_RetiredAssociations.end(), *association) != m_RetiredAssociations.end())
                continue;
            // Delayed data cannot open a slot. Only a first reliable Hello can establish a link.
            Connection probe(s_From, 0, 0, *association);
            Message first;
            MsgHello hello;
            if (!probe.Receive(s_Buffer, static_cast<size_t>(s_Size), p_Now) || !probe.PopMessage(first) ||
                first.type != MsgType::Hello || !Decode(first.payload, hello))
                continue;
            if (!*association || hello.protocol != kProtocolVersion) {
                RejectStranger(s_From, *association, "Incompatible co-op protocol. Both players need the same build.");
                continue;
            }
            if (m_Conn) {
                if (p_Now - m_Conn->LastReceiveTime() <= c_ReplaceSilence || p_Now < m_PeerBusyUntil) {
                    if (s_From != m_Conn->Remote())
                        RejectStranger(s_From, *association, "This session already has two players.");
                    continue;
                }
                DropPeer((m_PeerName.empty() ? std::string(Woc::Text("Напарник", "Partner")) : m_PeerName) + Woc::Text(" потерял связь.", " lost connection."));
            }
            m_Conn = std::make_unique<Connection>(s_From, uint16_t{}, uint16_t{}, *association);
            m_PeerAcceptedAt = p_Now;
            m_PeerHandshaken = false;
        }

        if (!m_Conn->Receive(s_Buffer, static_cast<size_t>(s_Size), p_Now))
            continue;

        Message s_Msg;

        while (m_Conn && m_Conn->PopMessage(s_Msg))
            HandleMessage(s_Msg, p_Now);
    }
}

void Session::RejectStranger(const Endpoint& p_From, uint64_t association, const std::string& p_Reason) {
    Connection s_Temp(p_From, 0, 0, association);
    s_Temp.SendReliable(MsgType::Reject, Encode(MsgReject { p_Reason }));

    std::vector<std::vector<uint8_t>> s_Out;
    s_Temp.Flush(0.0, s_Out);

    for (const auto& s_Datagram : s_Out)
        m_Socket->SendTo(p_From, s_Datagram.data(), s_Datagram.size());
}

void Session::HandleMessage(const Message& p_Msg, double p_Now) {
    // Until the handshake is done, only handshake messages count.
    if (m_Role == SessionRole::Host && !m_PeerHandshaken && p_Msg.type != MsgType::Hello)
        return;

    if (m_Role == SessionRole::Client && m_State == SessionState::Connecting && p_Msg.type != MsgType::Welcome &&
        p_Msg.type != MsgType::Reject)
        return;

    // Overtaken on the way: only streams that carry their own time (each value is placed on the
    // sender's timeline, older ones than held are dropped there) take it. A player's state or the
    // alerts would go back to what they were.
    if (p_Msg.late && p_Msg.type != MsgType::NpcSnapshot && p_Msg.type != MsgType::NpcPose && p_Msg.type != MsgType::Pose &&
        p_Msg.type != MsgType::AvatarState && p_Msg.type != MsgType::VictimPose && p_Msg.type != MsgType::NpcCheck &&
        p_Msg.type != MsgType::Alerts && p_Msg.type != MsgType::MissionEvent &&
        p_Msg.type != MsgType::RouteAvailability && p_Msg.type != MsgType::NpcResample)
        return;

    switch (p_Msg.type) {
        case MsgType::Hello: {
            MsgHello s_Hello;

            if (m_Role == SessionRole::Host && Decode(p_Msg.payload, s_Hello))
                HandleHello(s_Hello, p_Now);

            break;
        }

        case MsgType::Welcome: {
            MsgWelcome s_Welcome;

            if (m_Role != SessionRole::Client || m_State != SessionState::Connecting || !Decode(p_Msg.payload, s_Welcome))
                break;

            m_State = SessionState::Connected;
            m_PeerName = s_Welcome.hostName;
            m_PeerGameVersion = s_Welcome.gameVersion;
            m_PeerModVersion = s_Welcome.modVersion;
            m_ConnectedAt = p_Now;
            m_NextStatsLog = p_Now + 10.0;
            m_LogCount = {};
            Log(LogLevel::Info, "net", "connected to host '%s' in %.1f s: mod %s, game %s (ours %s)", m_PeerName.c_str(),
                p_Now - m_ConnectStart, s_Welcome.modVersion.c_str(), s_Welcome.gameVersion.c_str(), m_Config.gameVersion.c_str());
            m_Message = Woc::Text("Подключение установлено с игроком ", "Connected to ") + m_PeerName + ".";
            m_World.Notify(Woc::Text("Подключение установлено с игроком ", "Connected to ") + m_PeerName + ".");

            if (VersionsDiffer(s_Welcome.gameVersion, m_Config.gameVersion)) {
                m_World.Notify(Woc::Text("Версии игры отличаются (у хоста ", "Game versions differ (host ") + s_Welcome.gameVersion + Woc::Text(", у вас ", ", you ") + m_Config.gameVersion +
                    Woc::Text("). Возможны расхождения в поведении персонажей.", "). NPCs may be out of sync."));
            }

            break;
        }

        case MsgType::Reject: {
            MsgReject s_Reject;

            if (m_Role == SessionRole::Client && Decode(p_Msg.payload, s_Reject))
                Fail(Woc::Text("Хост отклонил подключение — ", "The host declined the connection: ") + s_Reject.reason);

            break;
        }

        case MsgType::Disconnect: {
            MsgReject s_Bye;
            Decode(p_Msg.payload, s_Bye);

            if (m_Role == SessionRole::Host)
                DropPeer(m_PeerName + Woc::Text(" покинул сеанс (", " left (") + s_Bye.reason + ").");
            else
                Fail(Woc::Text("Хост завершил сеанс (", "The host ended the session (") + s_Bye.reason + ").");

            break;
        }

        case MsgType::ResumeScene:
        case MsgType::SceneInfo: {
            MsgSceneInfo s_Info;
            const bool resume=p_Msg.type==MsgType::ResumeScene;
            MsgResumeScene checkpoint;
            if (resume) {
                if (m_Role!=SessionRole::Client || !Decode(p_Msg.payload,checkpoint)) break;
                s_Info=std::move(checkpoint.info);
            } else if (!Decode(p_Msg.payload,s_Info)) break;

            if (m_Role == SessionRole::Host) {
                // The client is somewhere other than our mission.
                const bool s_Changed = !s_Info.scene.SameAs(m_PeerScene);
                m_PeerScene = s_Info.scene;
                if (s_Info.epoch==m_Epoch && !s_Info.scene.contract.empty())
                    m_PeerContract=s_Info.scene.contract;

                if (s_Changed && !m_PeerScene.Empty() && m_LocalInScene) {
                    const SceneDesc s_Mine = m_World.CurrentScene();

                    if (!m_PeerScene.SameLocationAs(s_Mine)) {
                        m_World.Notify(m_PeerName + Woc::Text(" — локация ", " is in ") + LocationDisplayName(m_PeerScene.Location()) + Woc::Text(", вы — ", ", you are in ") +
                            LocationDisplayName(s_Mine.Location()) + Woc::Text(". Выберите локацию, доступную обоим.", ". Choose a location you both own."));
                    }
                    else if (m_PeerScene.DiffersInDifficulty(s_Mine)) {
                        m_World.Notify(m_PeerName + Woc::Text(" выбрал другой уровень сложности. Попросите напарника выбрать ваш уровень и перезапустить миссию.", " chose another difficulty. Ask them to restart on yours."));
                    }
                }

                break;
            }

            if (m_Role != SessionRole::Client)
                break;

            if (s_Info.epoch==m_Epoch && m_HostScene.contract.empty() && !s_Info.scene.contract.empty()) {
                m_HostScene.contract=s_Info.scene.contract;
                m_ToldAboutMismatch=false;
            }
            if (s_Info.epoch != m_Epoch || !s_Info.scene.SameAs(m_HostScene)) {
                ResetSceneState(true);
                if (m_Epoch) m_World.BeginReceiptAuthority(false);
                m_Proposals.clear();
                m_Outstanding = {};
                m_ProposalOverflow = false;
                m_HasRemoteOutfit=false;
                m_Epoch = s_Info.epoch;
                m_HostScene = s_Info.scene;
                m_HaveResume=resume;
                m_DeathReload=false;
                m_MoveSelf=false;
                if (resume) {
                    m_World.CancelPendingRestart();
                    m_ResumeSelf=checkpoint.destination;
                    if (m_LocalInScene && !m_WaitingLoad) ArmPlacement();
                }

                if (m_LocalReadyEpoch != 0) {
                    SendSceneReady(0);
                    m_LocalReadyEpoch = 0;
                }

                if (resume && m_LocalInScene && m_World.CurrentScene().SameAs(m_HostScene)) {
                    m_World.Notify(Woc::Text("Хост загрузил сохранение. Восстанавливаем позицию.",
                                             "Host loaded a save. Restoring your position."));
                }
                else if (m_HostScene.Empty()) {
                    m_World.Notify(m_PeerName + Woc::Text(" в меню.", " is in the menus."));
                }
                else {
                    const std::string s_Where = LocationDisplayName(m_HostScene.Location());
                    const auto caption=m_PeerName + Woc::Text(" начинает миссию в локации ", " started a mission in ") + s_Where;
                    if (m_HostScene.contract.empty())
                        m_World.Notify(caption + Woc::Text(". Запустите любую миссию в локации ", ". Start any mission in ") +
                            s_Where + Woc::Text(", чтобы присоединиться.", " to join."));
                    else m_World.Notify(caption + ".");
                }
            }

            break;
        }

        case MsgType::SceneReady: {
            MsgSceneReady s_Ready;

            if (!Decode(p_Msg.payload,s_Ready)) break;
            if (s_Ready.loadTicket) {
                if (m_Role==SessionRole::Host && !s_Ready.epoch) {
                    m_PeerReadyEpoch=0;
                    m_ReplyLoad=s_Ready.loadTicket;
                } else if (m_Role==SessionRole::Client && s_Ready.loadTicket==m_WaitingLoad &&
                           m_LocalInScene && s_Ready.epoch==m_Epoch) {
                    m_WaitingLoad=0;
                    if (m_HaveResume && !m_HostScene.Empty()) ArmPlacement();
                }
                break;
            }
            if (m_Role == SessionRole::Host && !m_ReplyLoad) {
                // Not while ours is reloading too (a restart takes both out of the mission a moment).
                if (s_Ready.epoch == 0 && m_PeerReadyEpoch != 0 && m_PeerReadyEpoch == m_Epoch && m_LocalInScene && m_World.IsInScene())
                    m_World.Notify(m_PeerName + Woc::Text(" покидает миссию.", " left the mission."));

                if (s_Ready.epoch && (s_Ready.epoch!=m_Epoch || m_ResolvingSave || m_MoveSelf || !m_LocalInScene)) break;
                m_PeerReadyEpoch = s_Ready.epoch;

                if (s_Ready.epoch != 0)
                    m_PeerScene = {};
            }

            break;
        }

        case MsgType::AvatarState: {
            MsgAvatarState s_State;

            if (Decode(p_Msg.payload, s_State) && IsSynced() && s_State.epoch == m_Epoch) {
                // Late refers to the datagram, not to this player. A later
                // NPC or pose packet cannot supersede a fresh avatar. Use
                // the same per-visit sender clock for movement and status.
                if (m_HaveRemoteAvatar && static_cast<int32_t>(s_State.timeMs-m_PeerClockMs)<=0)
                    break;
                m_RemoteAvatar.Push(p_Now, s_State.timeMs, s_State.xf);

                m_PeerClockMs=s_State.timeMs;
                if (m_PeerDown!=s_State.downId) {
                    m_Helping=m_CanHelp=false;
                    m_PeerProgress=0;
                    m_RescueDistance=-1.f;
                }
                m_PeerDown = s_State.downId;
                m_PeerRescueSeconds=m_PeerDown?s_State.secondsLeft:0;
                m_PeerIncapacitated = s_State.incapacitated != 0;
                if (s_State.hasCamera) {
                    if (p_Now-m_LastCamera>.45 || Distance(s_State.xf.pos,m_RemoteAvatarLast.pos)>6.f)
                        m_RemoteCamera.Clear();
                    m_RemoteCamera.Push(p_Now,s_State.timeMs,s_State.camera);
                    m_ViewOffset=s_State.camera;
                    m_ViewOffset.pos=m_ViewOffset.pos-s_State.xf.pos;
                    m_HaveViewOffset=true;
                    m_LastCamera=p_Now;
                } else { m_RemoteCamera.Clear(); m_LastCamera=-100.; }
                m_PeerAssist = s_State.assistId;
                m_PeerProgress = m_PeerDown?s_State.rescueProgress:0;
                const auto visit=m_PresentationVisit;
                m_World.ShowHandVisual(s_State);
                if (visit!=m_PresentationVisit) return;
                m_RemoteAvatarLast = s_State.xf;
                m_HaveRemoteAvatar = true;
                m_LastPeerFrame = p_Now;
            }

            break;
        }

        case MsgType::Pose: {
            MsgHeroPose s_Pose;

            if (Decode(p_Msg.payload, s_Pose) && IsSynced() && s_Pose.epoch == m_Epoch &&
                s_Pose.Matches(m_PeerLayout,m_PeerSkeleton.size())) {
                m_RemotePose.Push(p_Now, s_Pose.timeMs, s_Pose.pose);
                ++m_PosesReceived;
            }

            break;
        }

        case MsgType::VictimEnd: {
            MsgVictimEnd s_End;
            if (Decode(p_Msg.payload, s_End) && IsSynced() && s_End.epoch == m_Epoch) {
                m_VictimEndTime = s_End.timeMs;
                m_EndedVictim = true;
                if (m_VictimId == s_End.id && static_cast<int32_t>(s_End.timeMs - m_VictimTime) >= 0)
                    ResetVictim();
            }
            break;
        }
        case MsgType::DepositPose: {
            MsgVictimPose pose;
            if (IsSynced() && Decode(p_Msg.payload,pose) && pose.body.epoch == m_Epoch && pose.id &&
                (pose.flags & MsgVictimPose::Dumping) && !pose.body.pose.rotations.empty() &&
                (m_Deposits.size() < 512 || m_Deposits.contains(pose.id))) {
                m_Deposits[pose.id] = pose;
                m_World.StoreDepositPose(pose);
            }
            break;
        }
        case MsgType::VictimPose: {
            if (m_PeerUnavailable) break;
            MsgVictimPose s_Victim;

            if (Decode(p_Msg.payload, s_Victim) && IsSynced() && s_Victim.body.epoch == m_Epoch && (!p_Msg.late || s_Victim.id == m_VictimId)) {
                if (BodyHidden(s_Victim.id) || (m_EndedVictim && static_cast<int32_t>(s_Victim.body.timeMs - m_VictimEndTime) <= 0))
                    break;
                if (!p_Msg.late)
                    m_VictimTime = s_Victim.body.timeMs;
                // A different NPC: start its playback afresh rather than blending between two.
                if (s_Victim.id != m_VictimId) {
                    ResetVictim();
                    m_EarlyPoses.Forget(s_Victim.id);
                    m_VictimId = s_Victim.id;
                }

                m_VictimXf.Push(p_Now, s_Victim.body.timeMs, s_Victim.xf);
                m_VictimPose.Push(p_Now, s_Victim.body.timeMs, s_Victim.body.pose);

                if (!p_Msg.late)
                    m_VictimFlags = s_Victim.flags;
                m_VictimLastReceive = p_Now;

                // The client's 47 on a standing NPC: the client's game runs it (unless our 47 is
                // on it too: then ours does, see UpdateSharedNpcs).
                if (m_Role == SessionRole::Host && (s_Victim.flags & NpcFlag_Alive) && !(s_Victim.flags & NpcFlag_Pacified))
                    m_ClientChasedUntil[s_Victim.id] = p_Now + 1.5;
            }

            break;
        }

        case MsgType::Skeleton: {
            SceneAppearance<MsgSkeleton> skeleton;
            if (IsSynced() && Decode(p_Msg.payload,skeleton) && skeleton.epoch==m_Epoch &&
                skeleton.data.Newer(m_PeerLayout)) {
                // Even when two suits have the same number of bones the old
                // rotation samples cannot be blended onto the new hierarchy.
                m_PeerLayout=skeleton.data.layout;
                m_RemotePose.Clear();
                m_PoseScratch={};
                const bool changed=skeleton.data.parents!=m_PeerSkeleton;
                m_PeerSkeleton=std::move(skeleton.data.parents);
                if (changed) m_World.SetRemoteSkeleton(m_PeerSkeleton);
            }

            break;
        }

        case MsgType::Wardrobe: {
            MsgWardrobe pile;
            if (Decode(p_Msg.payload,pile)) ReceiveWardrobe(pile);
            break;
        }
        case MsgType::Outfit: {
            MsgWornOutfit worn;
            if (!IsSynced() || !Decode(p_Msg.payload,worn) || worn.epoch!=m_Epoch ||
                worn.revision<m_PeerWearSerial || worn.sample<m_PeerWearSample ||
                (worn.sample==m_PeerWearSample && m_PeerWearBound)) break;
            m_PeerWearSample=worn.sample;
            m_PeerWearBound=true;
            m_PeerWearSerial=worn.revision;
            auto& outfit=worn.appearance.outfit;
            m_World.SetPeerProfessionOutfit(worn.professionKit);
            m_World.SetPeerOutfitConditions(worn.conditions);
            if (!outfit.repositoryId.empty() && (!m_HasRemoteOutfit || m_RemoteOutfit!=outfit)) {
                m_RemoteOutfit=std::move(outfit);
                m_HasRemoteOutfit=true;
                m_World.SetRemoteOutfit(m_RemoteOutfit);
            }

            break;
        }

        case MsgType::NpcResample: {
            MsgNpcResample request;
            if (IsSynced() && !m_PeerUnavailable && Decode(p_Msg.payload,request) && request.epoch==m_Epoch) {
                // A late request for the exact current basis remains useful.
                // A late positional correction could restart the motion segment.
                if (p_Msg.late) std::erase_if(request.entries,[](const auto& e){ return !e.poseOnly; });
                ReceiveResample(request,p_Now);
            }
            break;
        }

        case MsgType::NpcSnapshot: {
            MsgNpcSnapshot s_Snapshot;

            if (!Decode(p_Msg.payload, s_Snapshot) || s_Snapshot.epoch != m_Epoch || !IsSynced())
                break;

            if (m_PeerUnavailable) break;
            ++m_LogCount.snapshotsIn;
            m_LogCount.npcsIn += static_cast<uint32_t>(s_Snapshot.npcs.size());

            const auto visit=m_PresentationVisit;
            for (const auto& s_Npc : s_Snapshot.npcs) {
                if (RetiredActor(s_Npc.id)) continue;
                const auto gen=OwnerGeneration(s_Npc.id);
                if (s_Npc.generation!=gen) {
                    if (m_Role==SessionRole::Client && OwnerOf(s_Npc.id)==NpcOwner_Client)
                        m_RouteInbox.Offer(s_Npc,gen,s_Snapshot.timeMs,p_Now,p_Msg.late);
                    continue;
                }
                ReceiveWaypoint(s_Npc,s_Snapshot.timeMs,p_Now,p_Msg.late);
                if (visit!=m_PresentationVisit) return;
            }

            break;
        }

        case MsgType::NpcCheck: {
            MsgNpcCheck s_Check;

            if (Decode(p_Msg.payload, s_Check) && s_Check.epoch == m_Epoch && IsSynced())
                OnNpcCheck(s_Check, p_Now);

            break;
        }

        case MsgType::Restart: {
            MsgRestart s_Restart;

            // Only into the same mission: the partner restarting something else changes nothing here.
            if (m_Role == SessionRole::Client && m_State == SessionState::Connected &&
                Decode(p_Msg.payload, s_Restart) && m_World.IsInScene() && m_World.CurrentScene().scene == s_Restart.scene) {
                m_World.Notify(m_PeerName + Woc::Text(" перезапускает миссию.", " restarted the mission."));
                m_World.RestartMission();
            }

            break;
        }

        case MsgType::Busy: {
            MsgBusy s_Busy;

            if (Decode(p_Msg.payload, s_Busy)) {
                m_PeerBusyUntil = s_Busy.seconds == 0 ? 0.0 : p_Now + std::min<double>(s_Busy.seconds, m_Config.busyGraceMax);
                m_PeerBusyStage = s_Busy.seconds == 0 ? static_cast<uint8_t>(LoadStage_None) : s_Busy.stage;
                m_PeerBusyScene = s_Busy.seconds == 0 ? std::string() : s_Busy.scene;
            }

            break;
        }

        case MsgType::Chat: {
            MsgChat s_Chat;

            // At most 8 at once, then one a second.
            if (Decode(p_Msg.payload, s_Chat) && !s_Chat.text.empty() && Admit(m_ChatGate, p_Now, 1.0, 8.0))
                m_World.OnPeerChat(s_Chat.text, s_Chat.quick != 0);

            break;
        }

        case MsgType::Mark: {
            MsgMark s_Mark;

            if (Decode(p_Msg.payload, s_Mark) && s_Mark.epoch == m_Epoch && IsSynced() &&
                (s_Mark.kind == MarkKind_Remove || Admit(m_MarkGate, p_Now, 1.5, 5.0)))
                m_World.OnPeerMark(s_Mark.id, s_Mark.pos, s_Mark.kind);

            break;
        }

        case MsgType::NpcKnockedOut: {
            MsgNpcDied s_Down;

            if (!Decode(p_Msg.payload, s_Down) || s_Down.epoch != m_Epoch || !IsSynced() || !m_KnownDown.insert(s_Down.id).second)
                break;

            if (m_Role == SessionRole::Host && m_BodyStates.size() < 4096)
                m_BodyStates.try_emplace(s_Down.id, MsgType::NpcKnockedOut);
            // A body isn't a puppet: it lies where it fell here (a drag comes as the partner's victim).
            m_EarlyPoses.Forget(s_Down.id);
            if (m_Puppeted.erase(s_Down.id)) {
                const auto visit=m_PresentationVisit;
                m_Puppets.erase(s_Down.id);
                m_World.ClearNpcPose(s_Down.id);
                if (visit!=m_PresentationVisit) return;
                m_World.SetNpcPuppet(s_Down.id, false);
                if (visit!=m_PresentationVisit) return;
            }

            m_World.KnockOutNpc(s_Down.id);
            break;
        }

        case MsgType::NativeRating: {
            MsgNativeRating rating;
            if (IsSynced() && Decode(p_Msg.payload,rating) && rating.epoch==m_Epoch) {
                m_RatingPeer=rating.bits;
                m_RatingEpoch=m_Epoch;
                m_RatingNext=0;
            }
            break;
        }
        case MsgType::PlayerState: {
            MsgPlayerState s_State;

            if (Decode(p_Msg.payload, s_State)) {
                m_PeerState = s_State;
                m_PeerStateAt = p_Now;
            }

            break;
        }

        case MsgType::Pause: {
            MsgPause s_Pause;

            if (Decode(p_Msg.payload, s_Pause) && IsSynced() && (s_Pause.paused != 0) != m_PartnerPaused) {
                m_PartnerPaused = s_Pause.paused != 0;
                m_World.SetPartnerPaused(m_PartnerPaused);
                m_World.Notify(m_PartnerPaused ? m_PeerName + Woc::Text(" ставит игру на паузу.", " paused the game.") : m_PeerName + Woc::Text(" возвращается в игру.", " is back."));
            }

            break;
        }

        case MsgType::Hearing: {
            MsgHearing msg;
            if (IsSynced() && Decode(p_Msg.payload,msg) && msg.epoch==m_Epoch) ReceiveHearing(msg,p_Now);
            break;
        }

        case MsgType::NpcDecisions: {
            MsgNpcDecisions msg;
            if (IsSynced() && Decode(p_Msg.payload, msg) && msg.epoch == m_Epoch)
                ReceiveDecisions(msg, p_Now);
            break;
        }

        case MsgType::RouteAvailability: {
            MsgRouteAvailability report;
            if (m_Role==SessionRole::Host && !m_Config.localTestPartner && IsSynced() &&
                !m_PeerUnavailable && !m_LocalUnavailable && !m_RouteAvailability.streams.empty() &&
                Decode(p_Msg.payload,report) && report.epoch==m_Epoch) {
                m_LogCount.rosterReports+=static_cast<uint32_t>(report.entries.size());
                for (const auto& entry:report.entries)
                    m_RouteAvailability.Offer(entry,p_Now);
            }
            break;
        }

        case MsgType::NpcOwners: {
            MsgNpcOwners s_Owners;

            if (m_Role == SessionRole::Client && Decode(p_Msg.payload, s_Owners) && s_Owners.epoch == m_Epoch && IsSynced())
                SetOwners(s_Owners.owners,s_Owners.repair);

            break;
        }

        case MsgType::NpcPose: {
            MsgNpcPose s_Pose;

            if (m_PeerUnavailable || !Decode(p_Msg.payload, s_Pose) || s_Pose.epoch != m_Epoch || !IsSynced())
                break;

            if (RetiredActor(s_Pose.id)) break;
            const auto generation=OwnerGeneration(s_Pose.id);
            const bool local=OwnerOf(s_Pose.id)==MyOwner();
            // The first host pose and waypoint can independently overtake
            // the reliable grant. Park only the immediate successor. Never
            // write to the current actor or acquire ownership from a pose.
            const bool future=local && m_Role==SessionRole::Client && s_Pose.generation &&
                              s_Pose.generation==generation+1u;
            if (!future && (local || s_Pose.generation!=generation)) break;
            const auto stream=future ? m_Puppets.end() : m_Puppets.find(s_Pose.id);
            const auto* current=stream==m_Puppets.end() ? nullptr : &stream->second;
            if (!current || !current->hasPosition || current->segment!=s_Pose.segment) {
                // Only an initial sample or the immediately following
                // segment can wait. No authority or position comes from a rig.
                if ((!current || !current->hasPosition ||
                    (s_Pose.segment==uint8_t(current->segment+1) &&
                     static_cast<int32_t>(s_Pose.timeMs-current->positionTimeMs)>0)) &&
                    !InContact(s_Pose.id) && s_Pose.id!=m_VictimId &&
                    !m_RouteAvailability.Superseded(s_Pose.id,s_Pose.generation,s_Pose.timeMs) &&
                    (s_Pose.full ? m_EarlyPoses.Offer(std::move(s_Pose),p_Now) :
                        m_EarlyPoses.Follow(std::move(s_Pose),p_Now))) ++m_LogCount.earlyPoses;
                break;
            }
            ReceivePose(stream->second,s_Pose,p_Now);
            break;
        }

        case MsgType::NpcDied: {
            MsgNpcDied s_Died;

            if (m_Role == SessionRole::Client && IsSynced() && Decode(p_Msg.payload, s_Died) &&
                s_Died.epoch == m_Epoch && !m_HostDead.contains(s_Died.id)) {
                m_EarlyPoses.Forget(s_Died.id);
                m_HostDead.insert(s_Died.id);
                Log(LogLevel::Debug, "npc", "host says %016llx is dead", static_cast<unsigned long long>(s_Died.id));
            }

            break;
        }

        case MsgType::Alerts: {
            MsgAlerts s_Alerts;

            if (!Decode(p_Msg.payload, s_Alerts) || s_Alerts.epoch != m_Epoch || !IsSynced())
                break;
            if (m_AlertMask && static_cast<int32_t>(s_Alerts.serial - m_AlertSerial) < 0)
                break;
            if (s_Alerts.serial != m_AlertSerial) {
                m_AlertMask = 0;
                m_AlertSerial = s_Alerts.serial;
            }
            const uint8_t s_Bit = static_cast<uint8_t>(1u << s_Alerts.page);
            if (m_AlertMask & s_Bit)
                break;
            m_AlertMask |= s_Bit;
            const auto s_Pages = s_Alerts.pages;
            m_AlertPages[s_Alerts.page] = std::move(s_Alerts);
            if (m_AlertMask != (1u << s_Pages) - 1)
                break;
            auto& s_All = m_AlertPages[0].alerts;
            if (s_Pages == 2)
                s_All.insert(s_All.end(), m_AlertPages[1].alerts.begin(), m_AlertPages[1].alerts.end());
            m_LastAlerts = p_Now;
            // During mass panic the two fast pages may be full. Restore the
            // remaining actors from their reliable owner decisions. Never add
            // an inferred sighting or a player position.
            if (s_All.size() == kMaxAlerts) {
                std::unordered_set<uint64_t> seen;
                for (const auto& a : s_All) seen.insert(a.id);
                for (const auto& [id,d] : m_Decisions)
                    if (OwnerOf(id) != MyOwner() && d.presentedOn && d.action.tension && !seen.contains(id) && p_Now - d.updated < 3.0)
                        s_All.push_back({id,d.action.tension});
            }
            m_Hearing.fast=s_All;
            m_Hearing.dirty=true;
            if (m_Role == SessionRole::Host)
                NoteReactions(s_All, true, p_Now);
            break;
        }

        case MsgType::SceneDevice: {
            MsgSceneDevice d;
            if (IsSynced() && Decode(p_Msg.payload, d) && d.epoch == m_Epoch)
                ReceiveDevice(d);
            break;
        }

        case MsgType::GuardFocus: {
            MsgGuardFocus s_Focus;
            if (!IsSynced() || !Decode(p_Msg.payload, s_Focus) || s_Focus.epoch != m_Epoch)
                break;
            if ((m_LocalUnavailable || m_PeerUnavailable) && s_Focus.target!=MsgGuardFocus::None) break;
            if (m_Role == SessionRole::Client)
                SetFocus(s_Focus);
            else if (s_Focus.target == NpcOwner_Client && s_Focus.seen && m_Sightings[1].size() < 1024) {
                m_Sightings[1][s_Focus.id] = { s_Focus.lastSeen, p_Now + 3.0 };
                m_NextOwnerCheck = p_Now;
            }

            break;
        }

        case MsgType::Item: {
            MsgItem s_Item;

            if (Decode(p_Msg.payload, s_Item) && s_Item.epoch == m_Epoch && IsSynced())
                ReceiveItem(s_Item);

            break;
        }

        case MsgType::NpcClaim: {
            MsgNpcClaim s_Claim;

            // The client's game has a reason to run this one (its 47 hit it, or it is looking into
            // something only that game knows of): the client's game runs it that long (as for a
            // takedown), unless our own 47 is on it too.
            if (m_Role == SessionRole::Host && Decode(p_Msg.payload, s_Claim) && s_Claim.epoch == m_Epoch && IsSynced()) {
                if (s_Claim.story) {
                    // A request alone cannot turn a pooled actor into a permanent story principal.
                    if (p_Msg.late || m_Config.localTestPartner || m_PeerUnavailable || m_PeerIncapacitated ||
                        RetiredActor(s_Claim.id) || s_Claim.generation!=OwnerGeneration(s_Claim.id)) break;
                    if (m_SpeakerRequests.size()<256 || m_SpeakerRequests.contains(s_Claim.id)) {
                        m_SpeakerRequests[s_Claim.id]={s_Claim.generation,s_Claim.observedMs,
                            p_Now+std::clamp(s_Claim.tenths/10.,.5,120.)};
                        m_NextOwnerCheck=std::min(m_NextOwnerCheck,p_Now);
                    }
                    break;
                }
                m_ClaimsToResolve.insert(s_Claim.id);
                double& s_Until = m_ClientChasedUntil[s_Claim.id];
                s_Until = std::max(s_Until, p_Now + std::clamp(s_Claim.tenths / 10.0, 0.5, 120.0));
                m_NextOwnerCheck = std::min(m_NextOwnerCheck, p_Now);
                Log(LogLevel::Debug, "npc", "%016llx claimed by the client's game for %.1f s", static_cast<unsigned long long>(s_Claim.id),
                    s_Claim.tenths / 10.0);
            }

            break;
        }

        case MsgType::DeviceCommit: {
            MsgDeviceCommit group;
            if (m_Role==SessionRole::Client && IsSynced() && Decode(p_Msg.payload,group))
                InstallDeviceCommit(group);
            break;
        }

        case MsgType::WorldBatch: {
            MsgWorldBatch batch;
            if (m_Role != SessionRole::Host || !IsSynced() || !Decode(p_Msg.payload,batch) ||
                batch.receipt.epoch != m_Epoch) break;
            if (batch.receipt.serial > m_LastDecision.receipt.serial) {
                MsgWorldDecision decision{batch.receipt};
                for (size_t slot=0;slot<batch.actions.size();++slot) {
                    const auto& action=batch.actions[slot];
                    if (!IsSynced() || !m_Conn || batch.receipt.epoch!=m_Epoch) break;
                    if (const auto* item = std::get_if<MsgItem>(&action)) CommitItem(*item,true);
                    else if (const auto* device=std::get_if<MsgSceneDevice>(&action)) {
                        if (device->kind==DeviceKind::StoryChoice) QueueStoryChoice(*device);
                        else CommitDevice(*device,true,&decision.revisions[slot]);
                    }
                    else {
                        const auto id=std::get<MsgNpcDied>(action).id;
                        if (m_ClientDeathClaims.size()<4096 && !m_ClientDeathApplied.contains(id) &&
                            (!m_BodyStates.contains(id) || m_BodyStates.at(id)!=MsgType::NpcDied))
                            m_ClientDeathClaims.insert(id);
                    }
                }
                if (!IsSynced() || !m_Conn || batch.receipt.epoch!=m_Epoch) break;
                m_LastDecision=decision;
            }
            // Only one batch may be in flight. A retry gets the original
            // decision, even if the device has changed again in the meantime.
            if (batch.receipt.serial==m_LastDecision.receipt.serial && m_LastDecision.receipt.epoch==m_Epoch)
                m_Conn->SendReliable(MsgType::WorldReceipt,Encode(m_LastDecision));
            break;
        }
        case MsgType::WorldReceipt: {
            MsgWorldDecision decision;
            if (m_Role==SessionRole::Client && IsSynced() && Decode(p_Msg.payload,decision) &&
                decision.receipt.epoch==m_Epoch && decision.receipt.serial==m_Outstanding.receipt.serial)
                CompleteBatch(decision);
            break;
        }
        case MsgType::SceneBindings: {
            MsgSceneBindings page;
            if (m_Role==SessionRole::Client && IsSynced() && Decode(p_Msg.payload,page) && page.epoch==m_Epoch)
                ReceiveSceneBindings(page);
            break;
        }
        case MsgType::WorldDigest: {
            MsgWorldDigest peer;
            if (m_Role != SessionRole::Host || !IsSynced() || !Decode(p_Msg.payload,peer) ||
                peer.epoch != m_Epoch || p_Now < m_NextRepair) break;
            m_NextRepair = p_Now + 2.;
            const auto local = WorldDigest();
            if (local.sums[5] != peer.sums[5] && m_OwnerRepair.empty()) {
                for (const auto& [id, generation] : m_DecisionGeneration)
                    if (generation) m_OwnerRepair.push_back(id);
            }
            if (!m_Restore.empty() || !m_DeviceRestore.empty() || !m_RestoreDown.empty()) break;
            if (!std::equal(local.sums.begin(), local.sums.begin()+5, peer.sums.begin())) {
                std::array<bool,5> missing{};
                for (size_t i=0; i<missing.size(); ++i) missing[i] = local.sums[i] != peer.sums[i];
                m_RestoreHeld = false;
                QueueRestore(missing);
            }
            break;
        }
        case MsgType::MissionEvent: {
            MsgMissionEvent s_Event;

            if (!Decode(p_Msg.payload,s_Event) || (s_Event.epoch && s_Event.epoch!=SyncedEpoch())) break;
            if (RequiresMission(s_Event.name) && (!s_Event.epoch || !IsSynced())) break;
            if (s_Event.name=="WoC_Link" && (m_PeerUnavailable || team::Read(s_Event.json)<0)) break;
            if (s_Event.name=="Coop_StoryVisit") break; // retired transient event, now journalled
            if (s_Event.name=="Coop_DialogLine") {
                if (!s_Event.epoch || !IsSynced() || m_PeerUnavailable || m_PeerIncapacitated ||
                    !m_HaveRemoteAvatar || p_Now-m_LastPeerFrame>1. || p_Msg.late) break;
                const auto cue=story::ReplyCue::Parse(s_Event.json);
                if (!cue.line || m_World.RecipientGate(cue.line)!=cue.gate) break;
                if (cue.gate) {
                    if (Admit(m_EventGate,p_Now,15.,60.)) QueueReply(cue,true);
                    break;
                }
            }
            if (s_Event.name=="Coop_ShotAudio") {
                if (s_Event.epoch && m_HaveRemoteAvatar && !m_PeerUnavailable && !m_PeerIncapacitated &&
                    p_Now-m_LastPeerFrame<.55) {
                    const auto cue=m_SoundTimeline.Receive(s_Event.json,m_PeerClockMs);
                    if (cue.key && Admit(m_AudioGate,p_Now,45.,8.))
                        m_World.OnPeerMissionEvent(s_Event.name,cue.Text());
                }
            } else if (!p_Msg.late && Admit(m_EventGate,p_Now,15.,60.))
                m_World.OnPeerMissionEvent(s_Event.name,s_Event.json);

            break;
        }

        default:
            break;
    }
}

void Session::HandleHello(const MsgHello& p_Hello, double p_Now) {
    if (m_PeerHandshaken)
        return;

    std::string s_Reason;

    if (p_Hello.protocol != kProtocolVersion) {
        // The player's words first (versions as they see them), the protocol numbers after.
        s_Reason = "Different HITMAN Co-op versions: the host has " + m_Config.modVersion + ", you have " +
            (p_Hello.modVersion.empty() ? std::string("an older one") : p_Hello.modVersion) +
            ". Both players need the same version: get it from the HITMAN Co-op Discord or GitHub page and run its setup (mod protocol " +
            std::to_string(kProtocolVersion) + " vs " + std::to_string(p_Hello.protocol) + ").";
    }
    else if (!m_Config.allowGameVersionMismatch && p_Hello.gameVersion != m_Config.gameVersion) {
        s_Reason = "Game version mismatch (host " + m_Config.gameVersion + Woc::Text(", у вас ", ", you ") + p_Hello.gameVersion + ").";
    }

    if (!s_Reason.empty()) {
        Log(LogLevel::Warn, "net", "refused '%s' (mod %s, protocol %u, game %s): %s", p_Hello.playerName.c_str(),
            p_Hello.modVersion.c_str(), p_Hello.protocol, p_Hello.gameVersion.c_str(), s_Reason.c_str());
        m_Conn->SendReliable(MsgType::Reject, Encode(MsgReject { s_Reason }));
        FlushTo(p_Now);
        DropPeer("Refused " + p_Hello.playerName + ": " + s_Reason);
        return;
    }

    MsgWelcome s_Welcome;
    s_Welcome.hostName = m_Config.playerName;
    s_Welcome.gameVersion = m_Config.gameVersion;
    s_Welcome.modVersion = m_Config.modVersion;
    m_Conn->SendReliable(MsgType::Welcome, Encode(s_Welcome));

    m_LastDecision = {};
    m_PeerContract.clear();
    m_AnnouncedContract.clear();
    m_PeerHandshaken = true;
    m_PeerName = p_Hello.playerName.empty() ? Woc::Text("Напарник", "Partner") : p_Hello.playerName;
    m_PeerGameVersion = p_Hello.gameVersion;
    m_PeerModVersion = p_Hello.modVersion;
    m_PeerReadyEpoch = 0;
    m_State = SessionState::Connected;
    m_Message = m_PeerName + Woc::Text(" в сеансе.", " joined.");
    m_ConnectedAt = p_Now;
    m_NextStatsLog = p_Now + 10.0;
    m_LogCount = {};
    Log(LogLevel::Info, "net", "'%s' joined from %s: mod %s, game %s (ours %s)", m_PeerName.c_str(),
        m_Conn->Remote().ToString().c_str(), p_Hello.modVersion.c_str(), p_Hello.gameVersion.c_str(), m_Config.gameVersion.c_str());
    m_World.Notify(m_PeerName + Woc::Text(" в сеансе.", " joined."));

    if (VersionsDiffer(p_Hello.gameVersion, m_Config.gameVersion)) {
        m_World.Notify(Woc::Text("Версии игры отличаются (у вас ", "Game versions differ (you ") + m_Config.gameVersion + ", " + m_PeerName + " " +
            p_Hello.gameVersion + Woc::Text("). Возможны расхождения в поведении персонажей.", "). NPCs may be out of sync."));
    }

    SendSceneInfo();
}

bool Session::SendSceneInfo() {
    if (m_Role != SessionRole::Host || m_State != SessionState::Connected || !m_Conn || !m_PeerHandshaken)
        return false;

    MsgSceneInfo s_Info;
    s_Info.epoch = m_Epoch;

    // Never advertise a fresh mission between EGS_LoadSaveGame and
    // selection of the matching sidecar. On full clear the empty descriptor
    // has already retired the old epoch on the peer.
    if (m_ResolvingSave || m_MoveSelf) return false;
    if (m_LocalInScene && m_World.IsInScene()) {
        s_Info.scene = m_World.CurrentScene();
        if (m_HaveResume) {
            return m_Conn->SendReliable(MsgType::ResumeScene,Encode(MsgResumeScene{s_Info,m_ResumePeer}));
        }
    }
    return m_Conn->SendReliable(MsgType::SceneInfo, Encode(s_Info));
}

// Client to host: "I'm in this mission, not yours", so the host can see why nobody is syncing.
void Session::SendClientScene() {
    if (m_Role != SessionRole::Client || m_State != SessionState::Connected || !m_Conn)
        return;

    MsgSceneInfo s_Info;
    s_Info.epoch = m_Epoch;

    if (m_LocalInScene && m_World.IsInScene())
        s_Info.scene = m_World.CurrentScene();

    m_Conn->SendReliable(MsgType::SceneInfo, Encode(s_Info));
}

void Session::SendSceneReady(uint32_t p_Epoch) {
    if (m_Conn && m_State == SessionState::Connected)
        m_Conn->SendReliable(MsgType::SceneReady, Encode(MsgSceneReady { p_Epoch }));
}

void Session::UpdateScene() {
    // Both messages share the ordered reliable queue. A ticket arriving
    // during save selection waits for the actual checkpoint and both positions.
    if (m_Role==SessionRole::Host && m_ReplyLoad && m_Conn && m_PeerHandshaken &&
        !m_ResolvingSave && !m_MoveSelf && (!m_LocalInScene || m_World.IsInScene())) {
        // Never confirm a reload when the descriptor could not be queued.
        if (!SendSceneInfo() ||
            !m_Conn->SendReliable(MsgType::SceneReady,Encode(MsgSceneReady{m_Epoch,m_ReplyLoad}))) {
            DropPeer(Woc::Text("Не удалось передать данные загрузки.", "Failed to send the current mission."));
            return;
        }
        m_ReplyLoad=0;
    }
    const auto localContract=m_World.CurrentContract();
    if (m_LocalInScene && !localContract.empty() && localContract!=m_AnnouncedContract) {
        m_AnnouncedContract=localContract;
        m_ToldAboutMismatch=false;
        if (m_Role==SessionRole::Host) SendSceneInfo();
        else SendClientScene();
    }
    if (m_Role == SessionRole::Client && m_LocalInScene && m_World.IsInScene() && !m_HostScene.Empty()) {
        if (m_World.CurrentScene().SameAs(m_HostScene)) {
            if (!m_DeathReload && !m_WaitingLoad && !m_MoveSelf && m_LocalReadyEpoch != m_Epoch) {
                m_LocalReadyEpoch = m_Epoch;
                SendSceneReady(m_Epoch);
            }
        }
        else if (!m_ToldAboutMismatch) {
            m_ToldAboutMismatch = true;
            const SceneDesc s_Mine = m_World.CurrentScene();
            const std::string s_There = LocationDisplayName(m_HostScene.Location());

            if (!s_Mine.contract.empty() && !m_HostScene.contract.empty() &&
                s_Mine.contract!=m_HostScene.contract) {
                if (m_LocalReadyEpoch) { m_LocalReadyEpoch=0; SendSceneReady(0); }
                m_World.Notify(Woc::Text("У вас разные контракты. Выберите тот же контракт, что и хост.",
                    "Different contracts. Select the same contract as the host."));
            }
            else if (s_Mine.DiffersInDifficulty(m_HostScene)) {
                m_World.Notify(Woc::Text("У вас и игрока ", "You and ") + m_PeerName + Woc::Text(" разные уровни сложности. Вернитесь в меню и запустите миссию "
                    "на одинаковой сложности.", " chose different difficulties. Start the mission "
                    "at the same difficulty."));
            }
            else if (s_Mine.SameLocationAs(m_HostScene)) {
                m_World.Notify(Woc::Text("У вас другая миссия. Напарник — ", "Different mission. Partner: ") + m_PeerName + Woc::Text(". Вернитесь в меню и запустите любую миссию в локации ", ". Return to the menu and start any mission in ") +
                    s_There + Woc::Text(", чтобы присоединиться.", " to join."));
            }
            else {
                m_World.Notify(Woc::Text("Ваша локация — ", "You are in ") + LocationDisplayName(s_Mine.Location()) + Woc::Text(", у игрока ", ", ") + m_PeerName + Woc::Text(" — локация ", " is in ") + s_There +
                    Woc::Text(". Выберите локацию, доступную обоим.", ". Choose a location you both own."));
            }

            SendClientScene();
        }
    }

    const bool s_Synced = IsSynced();

    if (s_Synced != m_WasSynced) {
        m_WasSynced = s_Synced;
        OnSyncChanged(s_Synced);
    }
}

void Session::OnSyncChanged(bool p_Synced,bool hostTransition) {
    m_RatingSent=255; m_RatingNext=m_RatingHeartbeat=0;
    if (!p_Synced) {
        m_Replies.clear(); m_HeardReplies.clear(); m_RecipientVisits.clear();
        m_RouteChoices.clear();
        m_World.SetHostConditionBindings({});
        m_BindingScanAt=m_BindingRefreshAt=0.;
        m_World.DisplayNativeRating(m_RatingLocal,0);
        m_RatingLocal=m_RatingPeer=0; m_RatingEpoch=0;
    }
    if (p_Synced) {
        WatchPlacedJournal();
        m_NextDigest=m_TickNow+1.;
        m_NextRepair=0.;
        m_HasLocalOutfitSent = false;
        m_WearSent=false;
        m_World.SetItemSide(m_Role == SessionRole::Client);
        m_SuitReady = m_TickNow + .6;
        if (m_Role == SessionRole::Host)
            for (auto& [id,pile] : m_Suits) {
                pile.epoch = m_Epoch;
                m_World.TrackBundle(pile,true);
                m_Conn->SendReliable(MsgType::Wardrobe,Encode(pile));
            }
        // Peer messages are processed before UpdateScene. A reliable
        // layout received in the ready packet already belongs to this epoch.
        m_NextSkeletonCheck=0;
        m_HasLocalSkeletonSent=false;
        if (m_Role == SessionRole::Host) {
            m_RestoreHeld = true;
            QueueRestore({true,true,true,true,true});
        }
        m_NextAvatarSend = 0.0;
        m_NextNpcSend = 0.0;

        if (m_HasRemoteOutfit)
            m_World.SetRemoteOutfit(m_RemoteOutfit);

        Log(LogLevel::Info, "sync", "together in the mission (epoch %u, %s)", m_Epoch, m_World.CurrentScene().scene.c_str());
        m_World.Notify(Woc::Text("Кооператив активен. ", "Co-op active. ") + m_PeerName + Woc::Text(" в миссии вместе с вами.", " is here with you."));
        return;
    }

    Log(LogLevel::Info, "sync", "no longer together in a mission (epoch %u): %zu puppets released", m_Epoch, m_Puppeted.size());

    if (m_RemoteAvatarShown) {
        m_World.HideRemoteAvatar();
        m_RemoteAvatarShown = false;
    }

    m_PeerWearBound=false;
    m_World.SetLocalProfessionOutfit({},0);
    m_World.SetPeerProfessionOutfit({});
    m_World.SetPeerOutfitConditions({});
    ResetRescue(hostTransition);
    m_NearSuit=0;
    if (auto* index=m_World.PlacedIndex()) index->ForgetJournal();
    m_World.ResetItems();
    m_Restore.clear();
    if (m_Role == SessionRole::Client) {
        // A brief not-ready interval can occur without a scene unload.
        // Keep local proposals only until the actual epoch or scene changes.
        auto proposals = std::move(m_Proposals);
        auto batch = std::move(m_Outstanding);
        const bool overflow = m_ProposalOverflow;
        auto facts=std::move(m_Devices);
        if (m_World.DeviceView().has_value())
            std::erase_if(facts,[](const auto& entry){return !entry.second.RecoverableFact() && entry.second.kind!=DeviceKind::StoryRoute && entry.second.kind!=DeviceKind::ActorVariation && entry.second.kind!=DeviceKind::ActorKeyword && !entry.second.OrderedUse();});
        else facts.clear();
        ClearJournal();
        m_Devices=std::move(facts);
        m_Proposals = std::move(proposals);
        m_Outstanding = std::move(batch);
        m_ProposalOverflow = overflow;
    }
    m_World.ApplyPeerAlerts({});
    ReleasePuppets();

    // Never left paused by a partner who is gone; their next pause is told again.
    if (m_PartnerPaused)
        m_World.SetPartnerPaused(false);

    m_PartnerPaused = false;
    m_SentPause = false;

    m_RemoteAvatar.Clear();
    m_RemotePose.Clear();
    ResetVictim();
    m_HostNpcs.clear();
    m_RouteInbox.Clear(); m_EarlyPoses.Clear();
    m_NpcSent.clear();
    if (m_CheckIn.open) m_CheckDone=m_CheckIn.pages.round;
    m_CheckIn = {};
    m_LastCheck = {};
}

#include "Wardrobe.inl"

void Session::UpdateOutfit() {
    if (!IsSynced())
        return;

    OutfitDesc outfit;
    std::string exact;
    const bool known=!ObserverOnly() && m_World.ReadWornOutfit(outfit,exact) && !outfit.repositoryId.empty();
    if (!known || m_DownId || m_FullyDead || m_LocalUnavailable) exact.clear();
    if (known) {
        UpdateWardrobe(outfit,m_HasLocalOutfitSent && outfit!=m_LastSentOutfit);
        m_LastSentOutfit=outfit;
        m_HasLocalOutfitSent=true;
    } else outfit={};

    const bool changed=!m_WearSent || exact!=m_LastProfessionKit || outfit!=m_LastWearAppearance;
    // Give native keyword listeners a game update after an outfit change.
    // Previously known positives must be withdrawn immediately during this gap.
    if (changed || exact.empty()) {
        m_SampledConditions.clear();
        m_NextConditionSample=m_TickNow+.15;
    } else if (m_TickNow>=m_NextConditionSample) {
        m_NextConditionSample=m_TickNow+.15;
        m_SampledConditions.clear();
        const auto epoch=m_Epoch;
        m_World.ReadOutfitConditions(m_SampledConditions);
        if (!IsSynced() || m_Epoch!=epoch) return;
        std::sort(m_SampledConditions.begin(),m_SampledConditions.end());
        m_SampledConditions.erase(std::unique(m_SampledConditions.begin(),m_SampledConditions.end()),m_SampledConditions.end());
        if (m_SampledConditions.size()>MsgWornOutfit::MaxConditions) m_SampledConditions.clear();
    }
    const bool newSample=changed || m_SampledConditions!=m_WearConditions;
    if (!newSample && m_TickNow<m_OutfitRefresh) return;
    const auto revision=m_WearSerial+(changed ? 1 : 0);
    const auto sample=m_WearSample+(newSample ? 1 : 0);
    if (!m_Conn->SendReliable(MsgType::Outfit,Encode(MsgWornOutfit{m_Epoch,revision,exact,{outfit},sample,m_SampledConditions}))) {
        if (changed) {
            m_WearSent=false;
            m_World.SetLocalProfessionOutfit({},0);
        }
        return;
    }
    m_WearSerial=revision;
    m_WearSample=sample;
    m_WearConditions=m_SampledConditions;
    m_World.SetLocalProfessionOutfit(exact,revision);
    m_OutfitRefresh=m_TickNow+5.;
    m_WearSent=true;
    m_LastWearAppearance=outfit;
    m_LastProfessionKit=std::move(exact);
}

void Session::UpdateSkeleton(double p_Now) {
    // A few times a second: an outfit change can bring another skeleton a moment after the outfit.
    if (!IsSynced() || (p_Now<m_NextSkeletonCheck && m_SentRigVisit==m_World.LocalRigVisit())) return;
    m_NextSkeletonCheck=p_Now+.25;
    m_SkeletonScratch.clear();
    if (!m_World.GetLocalSkeleton(m_SkeletonScratch)) m_SkeletonScratch.clear();
    const auto visit=m_World.LocalRigVisit();
    if (!m_HasLocalSkeletonSent && !visit && m_SkeletonScratch.empty()) return;
    if (m_SkeletonScratch.size()>kMaxPoseBones) return;
    const bool changed=!m_HasLocalSkeletonSent || visit!=m_SentRigVisit || m_SkeletonScratch!=m_LastSentSkeleton;
    if (!changed && p_Now<m_SkeletonRefresh) return;
    uint32_t layout=m_SentLayout;
    if (changed && !++layout) ++layout;
    // An empty layout explicitly retires the previous map while a rig streams.
    if (!m_Conn->SendReliable(MsgType::Skeleton,Encode(SceneAppearance<MsgSkeleton>{m_Epoch,{m_SkeletonScratch,layout}}))) return;
    m_SentLayout=layout; m_SentRigVisit=visit;
    // The other peer may still be entering the scene when the first
    // reliable response is acknowledged. Repeat the same revision once.
    m_SkeletonRefresh=p_Now+(changed?.45:5.);
    m_LastSentSkeleton=m_SkeletonScratch;
    m_HasLocalSkeletonSent=true;
}

void Session::UpdateAvatar(double p_Now) {
    if (!IsSynced())
        return;

    if (p_Now >= m_NextAvatarSend) {
        MsgAvatarState s_State;
        s_State.epoch = m_Epoch;
        s_State.timeMs = static_cast<uint32_t>(static_cast<uint64_t>(p_Now * 1000.0));

        const bool haveLocal=m_World.GetLocalAvatar(s_State.xf);
        if (haveLocal) {
            m_LastLiveAvatar=s_State.xf;
            m_LastLiveAt=p_Now;
        } else if (m_LocalUnavailable && p_Now-m_LastLiveAt<.4) {
            // Inform the survivor even if the engine removed the hero before
            // this frame. Never query a pose or victim on a missing actor.
            s_State.xf=m_LastLiveAvatar;
            s_State.incapacitated=1;
            m_Conn->SendUnreliable(MsgType::AvatarState,Encode(s_State));
        }
        if (haveLocal) {
            s_State.downId = m_DownId;
            s_State.incapacitated = m_LocalUnavailable;
            s_State.assistId = m_Helping ? m_PeerDown : 0;
            s_State.rescueProgress = m_RescueProgress;
            if (m_DownId) s_State.secondsLeft=static_cast<uint8_t>(
                std::ceil(std::clamp(m_DownUntil-p_Now,0.,double(kRescueSeconds))));
            if (!m_LocalUnavailable) {
                m_World.ReadHandVisual(s_State);
                if (!m_LocalState.menu && m_World.ReadCamera(s_State.camera) &&
                    Distance(s_State.camera.pos,s_State.xf.pos)<=12.f) s_State.hasCamera=1;
            }
            m_Conn->SendUnreliable(MsgType::AvatarState, Encode(s_State));

            // The pose goes with the same timestamp, so both play back in step.
            MsgHeroPose s_Pose;
            s_Pose.layout=m_SentLayout;
            s_Pose.epoch = m_Epoch;
            s_Pose.timeMs = s_State.timeMs;

            if ((!m_FullyDead || m_BledOut) && m_World.GetLocalPose(s_Pose.pose) &&
                m_World.LocalRigVisit()==m_SentRigVisit && s_Pose.pose.rotations.size()<=kMaxPoseBones &&
                (!m_HasLocalSkeletonSent || m_LastSentSkeleton.empty() ||
                 s_Pose.pose.rotations.size()==m_LastSentSkeleton.size()))
                m_Conn->SendUnreliable(MsgType::Pose, Encode(s_Pose));

            m_VictimSend.body.epoch = m_Epoch;
            m_VictimSend.body.timeMs = s_State.timeMs;

            const bool s_Held = !m_LocalUnavailable && m_World.GetLocalVictim(m_VictimSend.id, m_VictimSend.xf, m_VictimSend.body.pose, m_VictimSend.flags);
            const bool depositing = s_Held && (m_VictimSend.flags & MsgVictimPose::Dumping) &&
                !m_VictimSend.body.pose.rotations.empty();
            if (m_LastDump.id && (!depositing || m_LastDump.id != m_VictimSend.id)) {
                if (p_Now - m_LastDumpTime < 2.0 && !BodyHidden(m_LastDump.id)) {
                    m_Conn->SendReliable(MsgType::DepositPose,Encode(m_LastDump));
                    if (m_Deposits.size() < 512) m_Deposits[m_LastDump.id] = m_LastDump;
                }
                m_LastDump = {};
            }
            if (depositing && !BodyHidden(m_VictimSend.id)) {
                m_LastDump = m_VictimSend;
                m_LastDumpTime = p_Now;
            }
            if (m_SentVictim && (!s_Held || m_SentVictim != m_VictimSend.id))
                m_Conn->SendReliable(MsgType::VictimEnd, Encode(MsgVictimEnd { m_Epoch, m_SentVictim, s_State.timeMs - 1 }));
            m_SentVictim = s_Held && !BodyHidden(m_VictimSend.id) ? m_VictimSend.id : 0;
            if (m_SentVictim) {
                m_Conn->SendUnreliable(MsgType::VictimPose, Encode(m_VictimSend));

                // Standing (not yet down): ours to run while we are on it.
                if ((m_VictimSend.flags & NpcFlag_Alive) && !(m_VictimSend.flags & NpcFlag_Pacified)) {
                    const bool s_New = m_VictimSend.id != m_ContactId || !InContact(m_ContactId);
                    m_EarlyPoses.Forget(m_VictimSend.id);
                    m_ContactId = m_VictimSend.id;
                    m_ContactUntil = p_Now + 1.5;

                    if (s_New && m_Role == SessionRole::Client)
                        ReconcilePuppets();
                }
            }
        }

        m_NextAvatarSend = std::max(m_NextAvatarSend + m_Config.avatarInterval, p_Now);
    }

    PlayPair(m_RemoteAvatar, m_RemotePose);
    Transform s_Xf;

    const bool s_HaveAvatar = m_RemoteAvatar.Sample(p_Now, s_Xf);
    if (s_HaveAvatar) {
        m_World.ShowRemoteAvatar(s_Xf);
        m_RemoteAvatarShown = true;

        // AvatarState and Pose are separate datagrams stamped together.
        // Match the hands to the body even during asymmetric packet jitter.
        if (m_RemotePose.SampleAt(m_RemoteAvatar.PlaybackTime(), m_PoseScratch))
            m_World.ShowRemotePose(m_PoseScratch);
    }

    // Use the same playback timestamp as the partner, including their camera collision response.
    Transform view;
    bool watch=m_FullyDead && !m_DownId && !m_PeerUnavailable && s_HaveAvatar && p_Now-m_LastPeerFrame<.75;
    if (watch && !(p_Now-m_LastCamera<.45 && m_RemoteCamera.SampleAt(m_RemoteAvatar.PlaybackTime(),view)
                   && Distance(view.pos,s_Xf.pos)<=12.f)) {
        if (m_HaveViewOffset) {
            view=m_ViewOffset;
            view.pos=s_Xf.pos+m_ViewOffset.pos;
        } else watch=m_World.FollowView(s_Xf,view);
    }
    if (watch || m_Spectating) m_Spectating=m_World.Spectate(watch ? &view : nullptr);

    // The partner's takedown victim, played back on the same delay as the partner.
    if (m_VictimShown && m_VictimId == m_SentVictim && m_Role == SessionRole::Host) {
        m_World.ReleaseRemoteVictim();
        m_VictimShown = false;
    }
    if (m_VictimId != 0 && p_Now - m_VictimLastReceive > 0.6)
        ResetVictim();
    else if (m_VictimId != 0 && s_HaveAvatar && !(m_SentVictim == m_VictimId && m_Role == SessionRole::Host) &&
             m_VictimXf.SampleAt(m_RemoteAvatar.PlaybackTime(), m_VictimXfScratch) &&
             m_VictimPose.SampleAt(m_RemoteAvatar.PlaybackTime(), m_VictimPoseScratch)) {
        m_World.ShowRemoteVictim(m_VictimId, m_VictimXfScratch, m_VictimPoseScratch, m_VictimFlags);
        m_VictimShown = true;
    }
}

#include "CoopSave.inl"

void Session::ClearJournal() {
    m_RouteChoices.clear();
    m_World.ResetStoryRoutes();
    m_World.SetHostConditionBindings({});
    m_BindingSnapshot.clear(); m_IncomingBindings.clear();
    m_BindingRevision=0; m_BindingPage=m_BindingPages=0;
    m_BindingScanAt=m_BindingRefreshAt=0.;
    if (auto* index=m_World.PlacedIndex()) index->ForgetJournal();
    m_RestoreDown.clear();
    m_ClientDeathClaims.clear();
    m_ClientDeathApplied.clear();
    m_Suits.clear();
    m_NearSuit=0;
    m_Deposits.clear();
    m_LastDump = {};
    m_MoveSelf=m_ResolvingSave=false;
    if (m_Role!=SessionRole::Client) m_HaveResume=false;
    m_LastPeerMotion=m_LastPeerFrame = -100;
    for (auto& domain : m_Committed)
        domain.clear();
    m_Restore.clear();
    m_WorldRevision = 0;
    m_LastStoryCue = 0;
    m_BodyStates.clear();
    m_Devices.clear();
    m_Replies.clear(); m_HeardReplies.clear(); m_RecipientVisits.clear();
    m_DeviceView={};
    m_RatingLocal=m_RatingPeer=0; m_RatingEpoch=0;
    m_RatingSent=255; m_RatingNext=m_RatingHeartbeat=0;
    m_EvacuationSources.clear();
    m_CrowdUntil = 0;
    m_FlushedAt.clear();
    m_ClientDevices.clear();
    m_DeviceRestore.clear();
    m_PeerContract.clear();
    m_AnnouncedContract.clear();
    m_Proposals.clear();
    m_Outstanding = {};
    m_ProposalRetry = 0.;
    m_ProposalOverflow = false;
    m_NextDigest=m_NextRepair=0.;
}

bool Session::RetiredActor(uint64_t id) const {
    // A native body bag can report a fresh, enabled animation instance.
    // The durable outcome outranks both that instance and late motion packets.
    if (m_Role==SessionRole::Client) return m_HostDead.contains(id) || BodyHidden(id);
    const auto it=m_BodyStates.find(id);
    return (it!=m_BodyStates.end() && it->second==MsgType::NpcDied) || BodyHidden(id);
}

bool Session::BodyHidden(uint64_t id) const {
    auto it = m_Committed[2].find(id);
    return it != m_Committed[2].end() && (it->second.change.flags & ItemFlag_BodyHidden);
}

void Session::CommitItem(MsgItem msg, bool fromClient) {
    const auto& c = msg.change;
    // A transfer can only be committed together with the recipient's
    // observed gate and its grant. Never accept a raw retirement proposal.
    if (c.Transferred()) return;
    const size_t kind = Domain(c);
    auto& states = m_Committed[kind];
    const auto it = states.find(c.id);
    if (!c.id || (it == states.end() && states.size() >= 4096))
        return;
    const uint8_t author = fromClient ? NpcOwner_Client : NpcOwner_Host;
    if (it != states.end()) {
        const auto& old = it->second;
        const bool stale = fromClient && old.author != author && msg.revision != old.revision;
        // A drop or final physics sample can come from the losing local copy.
        const bool held = kind == 0 && old.change.Taken() && (c.Taken() || old.author != author);
        const bool hidden = kind == 2 && (old.change.flags & ItemFlag_BodyHidden);
        const bool initialRest = kind == 2 && (c.flags & ItemFlag_Rest) && !(old.change.flags & ItemFlag_Rest);
        const bool busy = kind == 2 && fromClient && m_SentVictim == c.id && !(c.flags & ItemFlag_BodyHidden);
        if (hidden || initialRest || held || busy || (stale && !(c.flags & ItemFlag_BodyHidden))) {
            if (old.author != author) {
                Log(LogLevel::Info, "world", "conflict %016llx domain=%zu retained revision=%u author=%u",
                    static_cast<unsigned long long>(c.id), kind, old.revision, old.author);
                if (fromClient)
                    m_Conn->SendReliable(MsgType::Item, Encode(old));
                else {
                    if (auto* index=m_World.PlacedIndex(); index && kind<2) index->Domain(kind==1).Invalidate(c.id);
                    ApplyItemFact(old,false);
                }
            }
            return;
        }
    }
    msg.epoch = m_Epoch;
    msg.author = author;
    msg.restore = false;
    msg.revision = ++m_WorldRevision;
    states[c.id] = msg;
    if ((c.flags & ItemFlag_BodyHidden) && m_VictimId == c.id)
        ResetVictim();
    ApplyItemFact(msg,!fromClient);
    if (!m_LocalInScene || m_Role!=SessionRole::Host || !m_Conn || m_Epoch!=msg.epoch) return;
    if (!fromClient && (c.flags & ItemFlag_BodyHidden) && m_LastDump.id == c.id && m_TickNow - m_LastDumpTime < 2.0) {
        m_Conn->SendReliable(MsgType::DepositPose,Encode(m_LastDump));
        if (m_Deposits.size() < 512) m_Deposits[c.id] = m_LastDump;
        m_LastDump = {};
    }
    // The acknowledgement advances the client's revision without applying its action twice.
    m_Conn->SendReliable(MsgType::Item, Encode(msg));
}

void Session::ReceiveItem(const MsgItem& msg) {
    if (m_Role == SessionRole::Host) {
        if (!msg.restore)
            CommitItem(msg, true);
        return;
    }
    const auto kind=Domain(msg.change);
    auto& states=m_Committed[kind];
    const auto it=states.find(msg.change.id);
    // A locally used item can still have the same committed revision when
    // the host rejects our proposal. Repair only that outstanding interaction.
    if (kind<2 && !msg.restore && it!=states.end() && msg.revision==it->second.revision &&
        it->second.author!=MyOwner()) {
        auto* index=m_World.PlacedIndex();
        if (index && index->Domain(kind==1).OriginHere(msg.change.id)) {
            const bool outstanding=std::any_of(m_Outstanding.actions.begin(),m_Outstanding.actions.end(),[&](const auto& action) {
                const auto* item=std::get_if<MsgItem>(&action);
                return item && Domain(item->change)==kind && item->change.id==msg.change.id;
            });
            if (outstanding) {
                index->Domain(kind==1).Invalidate(msg.change.id);
                ApplyItemFact(it->second,false);
            }
        }
        return;
    }
    if (!msg.revision || (it == states.end() && states.size() >= 4096) ||
        (it != states.end() && msg.revision <= it->second.revision))
        return;
    states[msg.change.id] = msg;
    if ((msg.change.flags & ItemFlag_BodyHidden) && m_VictimId == msg.change.id)
        ResetVictim();
    ApplyItemFact(msg,!msg.restore && msg.author==MyOwner());
}

void Session::TrackEvacuation(const MsgSceneDevice& d) {
    const bool before = Routing();
    if (d.kind == DeviceKind::Crowd || d.kind == DeviceKind::CrowdGroup) {
        // This map event is a pulse. Do not leave emergency rates enabled forever.
        m_CrowdUntil = m_TickNow + 60.0;
    } else if (d.kind == DeviceKind::Zone || d.kind == DeviceKind::Lockdown || d.kind == DeviceKind::VIP) {
        if (d.active) m_EvacuationSources.insert(d.key);
        else m_EvacuationSources.erase(d.key);
    }
    if (before != Routing()) {
        m_NextOwnerCheck = m_TickNow;
        Log(LogLevel::Info, "route", "evacuation path sampling %s, sources=%zu", Routing() ? "on" : "off", m_EvacuationSources.size());
    }
}

// Only active ancestor visits can enable a nested route. Strictly descending
// revisions also reject cycles in a restored graph. Run on commits and restores.
uint32_t Session::ActiveRouteRevision(uint64_t member) const {
    uint32_t first=0, younger=0;
    while (member) {
        const MsgSceneDevice* owner=nullptr;
        for (const auto& [key,entry]:m_Devices) if (entry.kind==DeviceKind::StoryRoute && entry.first==member) {
            if (owner) return 0;
            owner=&entry;
        }
        if (!owner || !owner->revision || (younger && owner->revision>=younger)) return 0;
        if (!first) first=owner->revision;
        younger=owner->revision;
        member=owner->second;
    }
    return first;
}

bool Session::StoryChoiceCurrent(const MsgSceneDevice& request) const {
    if (request.epoch!=m_Epoch || (request.wearRevision && request.wearRevision<m_PeerWearSerial)) return false;
    const auto known=m_Devices.find(request.key);
    if (known==m_Devices.end()) return !request.revision;
    const auto& route=known->second;
    if (route.kind!=DeviceKind::StoryRoute || route.revision!=request.revision) return false;
    if (!route.second) return true;
    const auto parent=ActiveRouteRevision(route.second);
    return parent && parent<route.revision;
}

bool Session::InstallDeviceCommit(const MsgDeviceCommit& batch) {
    if (!IsSynced() || !batch.Valid() || batch.states.front().epoch!=m_Epoch) return false;
    size_t size=m_Devices.size();
    for (const auto& d:batch.states) {
        const auto it=m_Devices.find(d.key);
        if (it==m_Devices.end()) {
            if (++size>2048) return false;
        } else if (it->second.kind!=d.kind || it->second.capacity!=d.capacity ||
                   it->second.revision>=d.revision) return false;
    }
    const bool host=m_Role==SessionRole::Host;
    if (host && (!m_Conn || !m_Conn->SendReliable(MsgType::DeviceCommit,Encode(batch)))) return false;
    // Once validated, install all facts before any native callback, digest
    // or sidecar capture can observe the first half of a decision.
    for (const auto& d:batch.states) {
        m_Devices[d.key]=d;
        if (host) m_ClientDevices.erase(d.key);
    }
    if (host) m_WorldRevision=batch.states.back().revision;
    const auto visit=m_PresentationVisit;
    for (const auto& d:batch.states) {
        if (!IsSynced() || visit!=m_PresentationVisit || m_Epoch!=d.epoch) return false;
        if (host && d.kind==DeviceKind::StoryRoute && d.second)
            m_World.OnHostRouteCommitted(d,ActiveRouteRevision(d.second));
        if (!IsSynced() || visit!=m_PresentationVisit || m_Epoch!=d.epoch) return false;
        TrackEvacuation(d);
        ApplyCommittedDevice(d);
    }
    return true;
}

bool Session::CoupledCurrent(const PendingChoice& pending) const {
    const auto& q=pending.request;
    if (!pending.pair || !StoryChoiceCurrent(q)) return false;
    const auto& pair=*pending.pair;
    const auto& r=pair.route;
    if (pair.generation!=m_DeviceView.generation || r.main!=q.key || r.source!=q.second ||
        r.target!=q.first || !q.companionRevision || !q.revision ||
        r.main==r.child || r.root==r.main || r.root==r.child) return false;
    const auto match=[&](uint64_t id,uint64_t member,uint64_t parent,uint32_t version) {
        const auto it=m_Devices.find(id);
        return it!=m_Devices.end() && it->second.kind==DeviceKind::StoryRoute &&
            it->second.first==member && it->second.second==parent && it->second.revision==version;
    };
    return pair.parentVisit && pair.parentVisit<q.companionRevision &&
        match(r.root,r.parent,0,pair.parentVisit) && match(r.main,r.prior,0,q.revision) &&
        match(r.child,r.ready,r.parent,q.companionRevision) && ActiveRouteRevision(r.parent)==pair.parentVisit;
}

bool Session::BindCoupledChoice(PendingChoice& pending) {
    const auto route=m_World.CoupledFor(pending.request.second);
    if (!route) return false;
    const auto root=m_Devices.find(route->root);
    if (root==m_Devices.end()) return false;
    for (const auto& other:m_RouteChoices) if (other.pair &&
            (other.pair->Owns(route->main) || other.pair->Owns(route->child) ||
             other.pair->Owns(route->root) || other.pair->route.root==route->main ||
             other.pair->route.root==route->child)) return false;
    pending.pair.emplace(story::CoupledProgress{*route,root->second.revision,m_DeviceView.generation});
    if (CoupledCurrent(pending)) return true;
    pending.pair.reset();
    return false;
}

bool Session::HeldRoute(const MsgSceneDevice& state) const {
    if (state.kind!=DeviceKind::StoryRoute) return false;
    for (const auto& p:m_RouteChoices)
        if (p.pair && p.pair->Holds(state.key,state.first) && CoupledCurrent(p)) return true;
    return false;
}

void Session::CompleteCoupledChoice(const PendingChoice& pending) {
    if (!CoupledCurrent(pending) || m_WorldRevision>0xfffffffdU) return;
    const auto& r=pending.pair->route;
    MsgDeviceCommit commit;
    commit.states={{m_Epoch,m_WorldRevision+1,r.main,DeviceKind::StoryRoute,true,0,r.target},
                   {m_Epoch,m_WorldRevision+2,r.child,DeviceKind::StoryRoute,true,0,r.step,r.parent}};
    if (InstallDeviceCommit(commit))
        Log(LogLevel::Info,"route","confirmed paired journey revisions=%u/%u",commit.states[0].revision,commit.states[1].revision);
}

void Session::QueueStoryChoice(const MsgSceneDevice& request) {
    if (!request.Valid() || m_RouteChoices.size()>=128 || !StoryChoiceCurrent(request)) return;
    if (std::none_of(m_RouteChoices.begin(),m_RouteChoices.end(),[&](const auto& pending) {
            return pending.request==request;
        })) {
        PendingChoice pending{request,0,0.,m_TickNow+5.};
        if (request.companionRevision) BindCoupledChoice(pending);
        m_RouteChoices.push_back(std::move(pending));
    }
}

void Session::UpdateStoryChoices() {
    // All requests share the existing reliable batch. Resolve only on the host
    // and only if the author's observed route revision still owns the slot.
    auto budget=std::min<size_t>(4,m_RouteChoices.size());
    while (budget-- && !m_RouteChoices.empty()) {
        auto pending=m_RouteChoices.front();
        m_RouteChoices.pop_front();
        const auto& request=pending.request;
        // Never apply an old conversation after a long native binding gap.
        if (m_TickNow>=pending.wearDeadline+5.) continue;
        if (pending.pair && (!CoupledCurrent(pending) || m_TickNow>=pending.wearDeadline)) {
            Log(LogLevel::Debug,"route","abandoned paired journey, expired or changed visit");
            continue;
        }
        if (m_TickNow>=pending.due) {
            if (!StoryChoiceCurrent(request)) continue;
            if (request.companionRevision) {
                if (m_TickNow>=pending.wearDeadline) continue;
                if (!pending.pair && !BindCoupledChoice(pending)) {
                    pending.due=m_TickNow+.2;
                    m_RouteChoices.push_back(pending);
                    continue;
                }
                const auto visit=m_PresentationVisit;
                const auto response=m_World.AdvanceCoupled(*pending.pair,request);
                if (visit!=m_PresentationVisit || !IsSynced() || m_Role!=SessionRole::Host || m_Epoch!=request.epoch) return;
                if (!CoupledCurrent(pending)) continue;
                if (response==ProjectionResult::Confirmed) {
                    CompleteCoupledChoice(pending);
                    if (visit!=m_PresentationVisit || !IsSynced() || m_Epoch!=request.epoch) return;
                } else if (response==ProjectionResult::AwaitingFeedback ||
                           response==ProjectionResult::AwaitingBinding || response==ProjectionResult::AwaitingDependency) {
                    pending.due=m_TickNow+.10;
                    m_RouteChoices.push_back(pending);
                }
                continue;
            }
            if (std::any_of(m_RouteChoices.begin(),m_RouteChoices.end(),[&](const auto& p) {
                    return p.pair && p.pair->Owns(request.key);
                })) {
                pending.due=m_TickNow+.1;
                m_RouteChoices.push_back(pending);
                continue;
            }
            if (request.wearRevision && (!m_PeerWearBound || request.wearRevision!=m_PeerWearSerial)) {
                if (m_TickNow<pending.wearDeadline) {
                    pending.due=m_TickNow+.1;
                    m_RouteChoices.push_back(pending);
                }
                continue;
            }
            const auto known=m_Devices.find(request.key);
            MsgSceneDevice result;
            const auto response=m_World.TryStoryChoice(request,known==m_Devices.end()?0:known->second.first,result);
            if (!IsSynced() || m_Epoch!=request.epoch || m_Role!=SessionRole::Host) return;
            if (!StoryChoiceCurrent(request)) continue;
            if (response==ProjectionResult::Confirmed) {
                if (result.kind==DeviceKind::StoryRoute && result.key==request.key && result.first==request.first)
                    CommitDevice(result,false);
                if (!IsSynced() || m_Epoch!=request.epoch) return;
                continue;
            }
            if (response==ProjectionResult::AwaitingFeedback) {
                if (++pending.writes>=3) continue;
            } else if (response!=ProjectionResult::AwaitingBinding && response!=ProjectionResult::AwaitingDependency) continue;
            pending.due=m_TickNow+1.;
        }
        m_RouteChoices.push_back(pending);
    }
}

void Session::CommitDevice(MsgSceneDevice d, bool client,uint32_t* accepted) {
    if (d.kind==DeviceKind::StoryChoice || d.kind==DeviceKind::StoryCue) return;
    // Only the host can change the allowed route graph or select a destination.
    if (client && d.HostOnlyState()) return;
    if (!d.Valid())
        return;
    auto it = m_Devices.find(d.key);
    const bool known = it != m_Devices.end();
    if (!known && m_Devices.size() >= 2048)
        return;
    if (known && (it->second.kind != d.kind || it->second.capacity != d.capacity))
        return;
    // Knowledge is a union for the current mission. A stale poll from the
    // other player must never revoke something either player learned.
    if ((d.kind==DeviceKind::Intel || d.kind==DeviceKind::Investigation) && !d.active) return;

    const auto reply = [&](const MsgSceneDevice& state) {
        m_Conn->SendReliable(MsgType::SceneDevice, Encode(state));
    };
    // Only the host's native interruption can reopen a running timer.
    // A late start or cancel cannot roll back either terminal branch.
    if (d.kind==DeviceKind::TimedAction) {
        if ((!d.active && (client || !known)) ||
            (known && (it->second.first>=2 || it->second.first==d.first ||
                       (client && d.revision!=it->second.revision)))) {
            if (client && known) reply(it->second);
            return;
        }
    }
    if (d.kind==DeviceKind::AppliedItem) {
        // First confirmed use owns a given application until the stock reset.
        // Never allow an older reset to clear a new use by the same guest.
        if ((!known && !d.active) || (known && (d.active==it->second.active ||
            (client && d.revision!=it->second.revision)))) {
            if (client && known) reply(it->second);
            else if (known && d.active && (d.first!=it->second.first || d.second!=it->second.second))
                ApplyCommittedDevice(it->second);
            return;
        }
    }
    // Selection, a changed gate and actual physical custody are separate.
    // Once enriched, an ordinary observation must not erase the receipt.
    if (d.kind==DeviceKind::HandIn && known && d.active && it->second.active &&
        (!d.first || it->second.first || m_ClientDevices.contains(d.key)!=client)) {
        if (client) reply(it->second);
        return;
    }
    if (known && d.kind==DeviceKind::StoryTerminal) {
        if (client) reply(it->second);
        return;
    }
    const auto base = known ? it->second.revision : 0;
    if (client && d.revision != base && (d.OrderedUse() || !m_ClientDevices.contains(d.key) || d.kind == DeviceKind::Container)) {
        // Simultaneous deposits can merge, but a delayed deposit cannot undo a flush.
        const auto flushed = m_FlushedAt.find(d.key);
        if (d.kind != DeviceKind::Container || d.flush || d.revision > base ||
            (flushed != m_FlushedAt.end() && d.revision < flushed->second)) {
            if (known) reply(it->second);
            return;
        }
    }
    const bool flush = d.flush;
    if (d.kind == DeviceKind::Container && !flush) {
        const uint64_t ids[] = { d.first, d.second };
        d.first = known ? it->second.first : 0;
        d.second = known ? it->second.second : 0;
        for (auto id : ids) {
            if (!id || id == d.first || id == d.second)
                continue;
            const bool used = std::any_of(m_Devices.begin(), m_Devices.end(), [=](const auto& entry) {
                return entry.second.kind == DeviceKind::Container && entry.first != d.key &&
                       (entry.second.first == id || entry.second.second == id);
            });
            if (used) continue;
            if (!d.first) d.first = id;
            else if (d.capacity == 2 && !d.second) d.second = id;
            else Log(LogLevel::Warn, "device", "container %016llx already full", static_cast<unsigned long long>(d.key));
        }
        d.active = d.active || (known && it->second.active) || (d.capacity == 1 ? d.first != 0 : d.second != 0);
    }
    d.flush = false;
    d.epoch = m_Epoch;
    d.revision = base;
    const auto visit=d.kind==DeviceKind::StoryRoute && d.second ? ActiveRouteRevision(d.second) : 0;
    if (d.kind==DeviceKind::StoryRoute && d.second && !visit) return;
    if (known && it->second == d && !flush && (!visit || base>visit)) {
        if (client) reply(it->second);
        return;
    }
    std::optional<MsgItem> transfer;
    if (d.kind==DeviceKind::HandIn && d.first) {
        const auto grant=m_Committed[0].find(d.first);
        const auto owner=client ? NpcOwner_Client : NpcOwner_Host;
        if (grant==m_Committed[0].end() || grant->second.author!=owner ||
            grant->second.revision!=d.second || grant->second.change.flags!=ItemFlag_Taken) {
            if (client && known) reply(it->second);
            return;
        }
        // Keep the award issuer on record for a later genuine NPC drop.
        // Reserving both revisions before external calls makes a reconnect
        // or save observe the entire operation. Resetting the gate alone
        // never resurrects the consumed grant.
        auto& outcome=grant->second;
        outcome.change.flags|=ItemFlag_Transferred;
        outcome.revision=++m_WorldRevision;
        outcome.epoch=m_Epoch;
        outcome.restore=false;
        transfer=outcome;
    }
    d.revision = ++m_WorldRevision;
    if (client) m_ClientDevices.insert(d.key);
    else m_ClientDevices.erase(d.key);
    if (!known && d.kind==DeviceKind::StoryRoute && !d.second) {
        // A guest may finish a conversation before the host streams its graph.
        // Adopt the first observed baseline for requests already waiting. Later
        // host changes invalidate those requests through the normal revision check.
        for (auto& pending:m_RouteChoices)
            if (pending.request.key==d.key && !pending.request.revision)
                pending.request.revision=d.revision;
    }
    if (flush) m_FlushedAt[d.key] = d.revision;
    m_Devices[d.key] = d;
    TrackRecipientVisit(d);
    if (accepted && d.OrderedUse()) *accepted=d.revision;
    if (transfer) {
        m_Conn->SendReliable(MsgType::Item,Encode(*transfer));
        ApplyItemFact(*transfer,!client);
        if (!m_LocalInScene || m_Role!=SessionRole::Host || !m_Conn || m_Epoch!=d.epoch) return;
    }
    if (d.kind==DeviceKind::AppliedItem) m_World.OnUseReceipt(d);
    if (visit) m_World.OnHostRouteCommitted(d,visit);
    TrackEvacuation(d);
    ApplyCommittedDevice(d);
    if (!m_Conn || m_Role!=SessionRole::Host || !m_LocalInScene || m_Epoch!=d.epoch) return;
    reply(d);
    if (d.kind==DeviceKind::StoryTerminal) {
        Log(LogLevel::Info,"story","terminal opportunity=%016llx role=%u stage=%016llx revision=%u from=%s",
            static_cast<unsigned long long>(d.key),unsigned(d.first),static_cast<unsigned long long>(d.second),
            d.revision,client?"client":"host");
        return;
    }
    Log(LogLevel::Info, "device", "commit kind=%u key=%016llx rev=%u active=%d slots=%u/%u from=%s",
        static_cast<unsigned>(d.kind), static_cast<unsigned long long>(d.key), d.revision, d.active ? 1 : 0,
        static_cast<unsigned>((d.first != 0) + (d.second != 0)), static_cast<unsigned>(d.capacity), client ? "client" : "host");
}

void Session::ReceiveDevice(const MsgSceneDevice& d) {
    if (d.kind==DeviceKind::StoryChoice) return;
    if (d.kind==DeviceKind::StoryCue) {
        if (m_Role!=SessionRole::Client || d.revision<=m_LastStoryCue) return;
        m_LastStoryCue=d.revision;
        const auto anchor=m_Devices.find(d.key);
        if (anchor==m_Devices.end() || anchor->second.kind!=DeviceKind::StoryRoute ||
            anchor->second.second!=d.second || anchor->second.revision!=d.cueAnchor) return;
        const auto visit=ActiveRouteRevision(d.second);
        if (visit && visit>=d.cueAnchor) return;
        m_World.ApplyDevice(d);
        return;
    }
    // One-shot tracks travel once on the ordered reliable channel. Neither
    // echo them to the initiating game nor put them into a reconnect snapshot.
    if (d.Pulse()) {
        TrackEvacuation(d);
        m_World.ApplyDevice(d);
        return;
    }
    if (m_Role == SessionRole::Host) {
        CommitDevice(d, true);
        return;
    }
    const auto it = m_Devices.find(d.key);
    // A duplicate may be a digest repair, even when local input differs.
    // Only the explicit decision for that input can reject and undo it.
    if (d.flush || !d.revision || (it == m_Devices.end() && m_Devices.size() >= 2048) ||
        (it != m_Devices.end() && (it->second.revision >= d.revision || it->second.kind != d.kind)))
        return;
    // A guest can observe a native reset before the original application
    // returns. Advance only the immediate successor of an accepted transition.
    // Never rebase a stale reset onto another player's result.
    bool ahead=false;
    if (d.OrderedUse() && m_Outstanding.receipt.epoch==m_Epoch && !m_Proposals.empty()) {
        for (const auto& action:m_Outstanding.actions) {
            const auto* sent=std::get_if<MsgSceneDevice>(&action);
            if (!sent || sent->kind!=d.kind || sent->key!=d.key ||
                sent->revision!=(it==m_Devices.end()?0:it->second.revision) ||
                sent->active!=d.active || sent->first!=d.first || sent->second!=d.second) continue;
            // Defer projecting an intermediate echo over a later native
            // action. Only the matching batch decision may rebase it.
            for (const auto& pending:m_Proposals) {
                const auto* next=std::get_if<MsgSceneDevice>(&pending);
                if (!next || next->kind!=d.kind || next->key!=d.key) continue;
                if (next->revision!=sent->revision) break;
                if (next->active!=d.active || (d.kind==DeviceKind::TimedAction && d.first==1 && next->first>1)) {
                    ahead=true;
                    break;
                }
            }
            break;
        }
    }
    m_Devices[d.key] = d;
    TrackRecipientVisit(d);
    if (!ahead && d.kind==DeviceKind::AppliedItem) m_World.OnUseReceipt(d);
    TrackEvacuation(d);
    if (!ahead) ApplyCommittedDevice(d);
}

void Session::ApplyItemFact(MsgItem state,bool localObservation) {
    const auto& change=state.change;
    const auto domain=Domain(change);
    const bool own=state.author==MyOwner();
    // The local inventory lookup can initialize the scene index. Take the
    // binding receipt after that lookup, including on an early restore.
    const bool alreadyHeld=own && !localObservation && change.Taken() && m_World.HasLocalItem(change.id);
    if (!m_LocalInScene || state.epoch!=m_Epoch) return;
    if (auto* index=m_World.PlacedIndex(); index && domain<2) {
        auto& bindings=index->Domain(domain==1);
        bindings.Watch(change.id,state.revision);
        if (bindings.Instance(change.id)) {
            if (bindings.Consume(change.id,state.revision) && !alreadyHeld &&
                !(localObservation && (m_Role==SessionRole::Host || bindings.OriginHere(change.id))))
                m_World.ApplyPlaced(change,own);
            return;
        }
        // Dynamic inventory copies have no authored binding. Preserve their
        // existing spawn/transfer path. Doors always require a scene binding.
        if (domain==1 || bindings.Ambiguous(change.id)) return;
    }
    if (!localObservation && !alreadyHeld) m_World.ApplyPeerItem(change);
}

void Session::WatchPlacedJournal() {
    auto* index=m_World.PlacedIndex();
    if (!index) return;
    for (size_t domain=0; domain<2; ++domain)
        for (const auto& [id,state]:m_Committed[domain])
            index->Domain(domain==1).Watch(id,state.revision);
}

void Session::RestorePlacedObjects() {
    auto* index=m_World.PlacedIndex();
    if (!index) return;
    const auto epoch=m_Epoch;
    for (size_t domain=0; domain<2; ++domain) {
        auto& bindings=index->Domain(domain==1);
        for (unsigned budget=8;budget;--budget) {
            const auto id=bindings.Next();
            if (!id) break;
            const auto it=m_Committed[domain].find(*id);
            if (it==m_Committed[domain].end() || !bindings.Consume(*id,it->second.revision)) continue;
            const auto state=it->second;
            m_World.ApplyPlaced(state.change,state.author==MyOwner());
            if (!m_LocalInScene || m_Epoch!=epoch) return;
        }
    }
}

void Session::UpdateRating(double now) {
    if (!IsSynced() || now<m_RatingNext) return;
    m_RatingNext=now+.08;
    // Never rebroadcast a merged result. A reversible local loss (e.g. footage)
    // can then clear on both machines without a cycle of stale peer updates.
    m_RatingLocal=m_World.ReadNativeRating();
    if (m_RatingEpoch!=m_Epoch) { m_RatingPeer=0; m_RatingEpoch=m_Epoch; }
    if ((m_RatingSent!=m_RatingLocal || now>=m_RatingHeartbeat) &&
        m_Conn->SendReliable(MsgType::NativeRating,Encode(MsgNativeRating{m_Epoch,m_RatingLocal}))) {
        m_RatingSent=m_RatingLocal;
        m_RatingHeartbeat=now+2.;
    }
    m_World.DisplayNativeRating(m_RatingLocal,m_RatingPeer);
}

MsgWorldDigest Session::WorldDigest() const {
    MsgWorldDigest digest;
    digest.epoch = m_Epoch;
    const auto mix = [](uint64_t id, uint32_t revision) {
        uint64_t v = id ^ (uint64_t(revision) * 0x9E3779B97F4A7C15ull);
        v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
        v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
        return v ^ (v >> 31);
    };
    for (size_t i=0; i<3; ++i)
        for (const auto& [id,state] : m_Committed[i]) digest.sums[i] += mix(id,state.revision);
    for (const auto& [key,device] : m_Devices) digest.sums[3] += mix(key,device.revision);
    if (m_Role==SessionRole::Host) {
        for (const auto& [id,state]:m_BodyStates)
            if (state==MsgType::NpcDied) digest.sums[4]+=mix(id,1);
    } else {
        for (const auto id:m_HostDead) digest.sums[4]+=mix(id,1);
    }
    // A generation exists only after a host handoff. Default host ownership is implicit.
    for (const auto& [id,generation] : m_DecisionGeneration)
        if (generation) digest.sums[5] += mix(id ^ (uint64_t(OwnerOf(id)) << 63),generation);
    return digest;
}

void Session::QueueRestore(const std::array<bool,5>& domains) {
    // A save restore already queues all recorded outcomes (including knockouts).
    if (domains[4] && m_RestoreDown.empty())
        for (const auto& [id,state]:m_BodyStates)
            if (state==MsgType::NpcDied) m_RestoreDown.push_back({m_Epoch,id});
    m_Restore.clear();
    m_DeviceRestore.clear();
    for (size_t i=0; i<3; ++i) if (domains[i])
        for (const auto& [id,state] : m_Committed[i]) {
            m_Restore.push_back(state);
            m_Restore.back().restore = true;
        }
    if (domains[3])
        for (const auto& [key,device] : m_Devices) m_DeviceRestore.push_back(device);
    std::sort(m_Restore.begin(),m_Restore.end(),[](const auto& a,const auto& b) {
        return a.revision > b.revision;
    });
    std::sort(m_DeviceRestore.begin(),m_DeviceRestore.end(),[](const auto& a,const auto& b) {
        if (a.RestoreOrder()!=b.RestoreOrder()) return a.RestoreOrder()>b.RestoreOrder();
        return a.revision>b.revision;
    });
}

void Session::QueueAction(WorldAction action) {
    // Keep a finite queue through startup stalls. A full queue is reported to
    // both players by disconnecting rather than continuing with missing changes.
    if (m_Proposals.size() >= 4096) m_ProposalOverflow = true;
    else m_Proposals.push_back(std::move(action));
}

void Session::CompleteBatch(const MsgWorldDecision& decision) {
    if (m_Outstanding.receipt.epoch!=m_Epoch) return;
    for (size_t i=0;i<decision.revisions.size();++i) {
        if (!decision.revisions[i]) continue;
        if (i>=m_Outstanding.actions.size()) return;
        const auto* sent=std::get_if<MsgSceneDevice>(&m_Outstanding.actions[i]);
        if (!sent || !sent->OrderedUse() || decision.revisions[i]<=sent->revision) return;
    }
    auto batch=std::exchange(m_Outstanding,{});
    const auto visit=m_PresentationVisit;
    for (size_t i=0;i<batch.actions.size();++i) {
        const auto* sent=std::get_if<MsgSceneDevice>(&batch.actions[i]);
        if (!sent || !sent->OrderedUse()) continue;
        const auto committed=m_Devices.find(sent->key);
        if (committed==m_Devices.end() || committed->second.kind!=sent->kind) continue;
        const auto state=committed->second;
        const bool same=state.active==sent->active && state.first==sent->first && state.second==sent->second;
        const bool won=same && decision.revisions[i] && decision.revisions[i]==state.revision;
        bool repair=!won && !same && state.revision==sent->revision;
        auto previous=*sent;
        // Walk only successors of this specific base. Other keys and newer
        // locally observed revisions belong to independent chains.
        bool advance=false;
        std::erase_if(m_Proposals,[&](const WorldAction& entry) {
            const auto* next=std::get_if<MsgSceneDevice>(&entry);
            if (!next || next->kind!=sent->kind || next->key!=sent->key ||
                next->revision!=sent->revision) return false;
            if (!won) {
                repair|=same && (next->active!=state.active || next->first!=state.first || next->second!=state.second);
                return true;
            }
            if (next->active==previous.active && next->first==previous.first && next->second==previous.second)
                return true;
            if (next->kind==DeviceKind::TimedAction) {
                if (previous.first!=1 || next->first<2) return true;
            } else if (next->active==previous.active) {
                // Animation can publish the gate a round trip before the
                // physical debit. Only enrich that same winning activation.
                if (next->kind!=DeviceKind::HandIn || !next->active || previous.first || !next->first) return true;
            }
            previous=*next;
            advance=true;
            return false;
        });
        if (advance) for (auto& action:m_Proposals) {
            auto* next=std::get_if<MsgSceneDevice>(&action);
            if (next && next->key==sent->key && next->kind==sent->kind && next->revision==sent->revision)
                next->revision=state.revision;
        }
        if (repair) {
            if (state.kind==DeviceKind::AppliedItem) m_World.OnUseReceipt(state);
            if (visit!=m_PresentationVisit || !IsSynced()) return;
            ApplyCommittedDevice(state);
            if (visit!=m_PresentationVisit || !IsSynced()) return;
        }
    }
}

void Session::SendWorldBatch(double now) {
    if (m_Outstanding.actions.empty()) {
        if (m_Proposals.empty()) return;
        m_Outstanding.receipt = {m_Epoch,++m_NextProposal};
        while (!m_Proposals.empty() && m_Outstanding.actions.size() < MsgWorldBatch::Limit) {
            // Do not put two compare-and-set operations on the same slot
            // in one batch: the second must witness the first receipt.
            const auto* use=std::get_if<MsgSceneDevice>(&m_Proposals.front());
            if (use && use->OrderedUse() && std::any_of(m_Outstanding.actions.begin(),
                m_Outstanding.actions.end(),[&](const auto& action) {
                    const auto* sent=std::get_if<MsgSceneDevice>(&action);
                    return sent && sent->key==use->key && sent->kind==use->kind;
                })) break;
            m_Outstanding.actions.push_back(std::move(m_Proposals.front()));
            m_Proposals.pop_front();
        }
        m_ProposalRetry = 0.;
    }
    if (now >= m_ProposalRetry && m_Conn->Stats().reliablePending < 96 &&
        m_Conn->SendReliable(MsgType::WorldBatch,Encode(m_Outstanding)))
        m_ProposalRetry = now + .75;
}

void Session::UpdateWorldJournal(double now) {
    if (m_Role != SessionRole::Client) return;
    SendWorldBatch(now);
    if (now < m_NextDigest) return;
    m_NextDigest = now + 3.;
    m_Conn->SendUnreliable(MsgType::WorldDigest,Encode(WorldDigest()));
}

void Session::UpdateDeviceView(uint64_t generation) {
    if (generation==m_DeviceView.generation) return;
    if (m_DeviceView.generation) std::erase_if(m_RouteChoices,[](const auto& p){return p.pair.has_value();});
    m_DeviceView={};
    m_DeviceView.generation=generation;
    if (!generation) return;
    for (const auto& [key,state]:m_Devices) {
        if (state.RecoverableFact() || state.EnvironmentState())
            m_DeviceView.pending.emplace(state.RestoreOrder(),state.revision,key);
        if (state.kind==DeviceKind::Refuge && state.active) m_DeviceView.destinations[key]=state.first;
        if ((state.kind==DeviceKind::StoryRoute || state.kind==DeviceKind::ActorKeyword) && m_Role==SessionRole::Host)
            m_World.RestoreStoryRoute(state);
    }
}

void Session::ApplyCommittedDevice(const MsgSceneDevice& state) {
    if (state.RecoverableFact() || state.EnvironmentState()) {
        if (auto view=m_World.DeviceView()) {
            UpdateDeviceView(*view);
            if (*view && state.EnvironmentState()) {
                // A loaded alarm can ring and stop in one tick. Preserve the two
                // live transitions; retry only the latest revision if unbound.
                if (state.kind==DeviceKind::Refuge) {
                    if (state.active) m_DeviceView.destinations[state.key]=state.first;
                    else m_DeviceView.destinations.erase(state.key);
                }
                m_DeviceView.pending.erase({state.RestoreOrder(),state.revision,state.key});
                m_DeviceView.feedbackChecks.erase(state.key);
                if (state.OrderedUse()) {
                    m_DeviceView.retry.erase(state.key);
                    const auto old=m_DeviceView.useWait.find(state.key);
                    if (old!=m_DeviceView.useWait.end() && old->second.revision!=state.revision)
                        m_DeviceView.useWait.erase(old);
                }
                ProjectIndexedDevice(state,m_TickNow);
            }
            else if (*view) m_DeviceView.pending.emplace(state.RestoreOrder(),state.revision,state.key);
            else if (m_World.CanApplyBeforeIndex(state)) m_World.ApplyDevice(state);
            return;
        }
    }
    m_World.ApplyDevice(state);
}

void Session::WakeReadyStages(double now) {
    auto& view=m_DeviceView;
    auto& groups=view.byPrerequisite;
    auto checks=std::min<size_t>(4,groups.size());
    unsigned room=16;
    while (checks-- && room && !groups.empty()) {
        auto group=groups.upper_bound(view.waitCursor);
        if (group==groups.end()) group=groups.begin();
        view.waitCursor=group->first;
        auto& wait=group->second;
        if (now<wait.nextRead) continue;
        // A native default alone cannot prove a positive receipt. The
        // host may still be resolving that input, e.g. during snapshot replay.
        const auto source=m_Devices.find(m_World.PrerequisiteFact(group->first));
        if (source==m_Devices.end() || !source->second.active ||
            m_World.ReadPrerequisite(group->first)!=story::State::Set) {
            wait.nextRead=now+.10;
            continue;
        }
        while (room && !wait.stages.empty()) {
            const auto stage=*wait.stages.begin();
            wait.stages.erase(wait.stages.begin());
            view.blockedBy.erase(stage);
            if (const auto fact=m_Devices.find(stage);fact!=m_Devices.end())
                view.pending.emplace(fact->second.RestoreOrder(),fact->second.revision,stage);
            --room;
        }
        if (wait.stages.empty()) groups.erase(group);
    }
}

void Session::ProjectDeviceFacts(double now) {
    const auto view=m_World.DeviceView();
    if (!view) return;
    UpdateDeviceView(*view);
    if (!*view) return;
    WakeReadyStages(now);
    // A selected model can arrive on the next tick. Do not wait for the
    // two-second missing-entity sweep or poll every device every frame.
    auto& waits=m_DeviceView.useWait;
    for (auto budget=std::min<size_t>(4,waits.size());budget && !waits.empty();--budget) {
        auto slot=waits.upper_bound(m_DeviceView.useCursor);
        if (slot==waits.end()) slot=waits.begin();
        const auto key=m_DeviceView.useCursor=slot->first;
        if (now<slot->second.due) continue;
        const auto fact=m_Devices.find(key);
        if (fact==m_Devices.end() || fact->second.revision!=slot->second.revision ||
            !fact->second.OrderedUse()) { waits.erase(slot);continue; }
        m_DeviceView.pending.emplace(fact->second.RestoreOrder(),fact->second.revision,key);
    }
    if (m_DeviceView.pending.empty() && !m_DeviceView.retry.empty() && now>=m_DeviceView.retryAt) {
        for (auto key:m_DeviceView.retry) if (const auto it=m_Devices.find(key);it!=m_Devices.end())
            m_DeviceView.pending.emplace(it->second.RestoreOrder(),it->second.revision,key);
        m_DeviceView.retryAt=now+2.;
    }
    for (unsigned budget=16; budget && !m_DeviceView.pending.empty(); --budget) {
        const auto [priority,revision,key]=*m_DeviceView.pending.begin();
        m_DeviceView.pending.erase(m_DeviceView.pending.begin());
        const auto it=m_Devices.find(key);
        if (it==m_Devices.end() || it->second.revision!=revision) continue;
        // An optional branch, a personal predicate or a fact the host has
        // never accepted must not delay an independent player's objective.
        if (m_DeviceView.blockedBy.contains(key)) continue;
        uint64_t missing=0;
        const bool reply=it->second.kind==DeviceKind::StoryPrerequisite;
        if (reply || it->second.kind==DeviceKind::StoryStage || it->second.kind==DeviceKind::StoryCompleted) {
            for (const auto prerequisite:m_World.StagePrerequisites(key)) {
                const auto fact=m_Devices.find(m_World.PrerequisiteFact(prerequisite));
                // Recipient continuations require both the authored receipt
                // and local readback. Ordinary stages may have personal inputs.
                if (reply && (fact==m_Devices.end() || !fact->second.active ||
                              fact->second.kind!=DeviceKind::StoryPrerequisite)) {
                    missing=prerequisite;
                    break;
                }
                if (fact==m_Devices.end() || !fact->second.active) continue;
                const auto kind=fact->second.kind;
                if ((kind==DeviceKind::StoryPrerequisite || kind==DeviceKind::StoryCompleted || kind==DeviceKind::Story) &&
                    m_World.ReadPrerequisite(prerequisite)!=story::State::Set) {
                    missing=prerequisite;
                    break;
                }
            }
        }
        if (missing) {
            m_DeviceView.retry.erase(key);
            m_DeviceView.byPrerequisite[missing].stages.insert(key);
            m_DeviceView.blockedBy.emplace(key,missing);
            Log(LogLevel::Debug,"story","stage %016llx waiting for native condition %016llx",
                static_cast<unsigned long long>(key),static_cast<unsigned long long>(missing));
            continue;
        }
        ProjectIndexedDevice(it->second,now);
    }
}

void Session::ProjectIndexedDevice(MsgSceneDevice state,double now) {
    if (state.kind==DeviceKind::StoryRoute && state.second) {
        const auto visit=ActiveRouteRevision(state.second);
        if (!visit || state.revision<=visit) return;
    }
    // A native setter can synchronously initiate teardown. Keep a value copy
    // and validate the session and index before recording its result.
    const auto key=state.key, generation=m_DeviceView.generation;
    const auto resultRole=m_Role;
    auto result=m_World.ProjectDevice(state,m_Role==SessionRole::Host);
    if (!m_LocalInScene || m_Epoch!=state.epoch || m_Role!=resultRole || generation!=m_DeviceView.generation) return;
    const auto currentView=m_World.DeviceView().value_or(0);
    if (currentView!=generation) { UpdateDeviceView(currentView); return; }
    const auto current=m_Devices.find(key);
    if (current==m_Devices.end() || current->second.revision!=state.revision) return;
    if (state.OrderedUse()) {
        auto& waits=m_DeviceView.useWait;
        if (result==ProjectionResult::AwaitingFeedback || result==ProjectionResult::AwaitingEntity) {
            // Preserve a bounded grace period for asynchronous pins. If
            // the actor or item itself is still absent use the slow sweep.
            constexpr double delays[]={.10,.20,.40,.80,1.,1.5,2.,2.};
            auto& w=waits[key];
            if (w.revision!=state.revision) w={state.revision};
            if (w.polls<std::size(delays)) {
                if (now>=w.due) w.due=now+delays[w.polls++];
                m_DeviceView.retry.erase(key);
                if (w.polls==1)
                    Log(LogLevel::Debug,"device","waiting for native action %016llx revision=%u",
                        static_cast<unsigned long long>(key),state.revision);
                return;
            }
            if (result==ProjectionResult::AwaitingEntity) {
                w.due=now+2.;
                return;
            }
            result=ProjectionResult::Unconfirmed;
        }
        waits.erase(key);
    }
    if (result==ProjectionResult::AwaitingFeedback &&
        ++m_DeviceView.feedbackChecks[key]>kDeviceFeedbackRetries)
        result=ProjectionResult::Unconfirmed;
    if (result==ProjectionResult::AwaitingEntity || result==ProjectionResult::AwaitingFeedback) {
        if (!m_DeviceView.retry.insert(key).second) return;
        if (m_DeviceView.retryAt<=now) m_DeviceView.retryAt=now+2.;
    } else {
        m_DeviceView.retry.erase(key);
        m_DeviceView.feedbackChecks.erase(key);
    }
    const char* status=result==ProjectionResult::Confirmed ? "confirmed" :
        result==ProjectionResult::AwaitingEntity ? "awaiting entity" :
        result==ProjectionResult::AwaitingFeedback ? "awaiting feedback" :
        result==ProjectionResult::AwaitingBinding ? "awaiting scene binding" :
        result==ProjectionResult::AwaitingDependency ? "awaiting route dependency" :
        result==ProjectionResult::Unconfirmed ? "unconfirmed" :
        result==ProjectionResult::Unobservable ? "unobservable" :
        result==ProjectionResult::Conflict ? "native conflict" : "dispatched";
    Log(LogLevel::Debug,"device","native projection %016llx revision=%u %s",
        static_cast<unsigned long long>(key),state.revision,status);
    if (m_Role==SessionRole::Client && state.kind==DeviceKind::VIP) {
        const auto destination=RefugeKey(key);
        if (m_DeviceView.destinations.contains(destination)) {
            const auto& fact=m_Devices.at(destination);
            m_DeviceView.pending.emplace(fact.RestoreOrder(),fact.revision,destination);
        }
    }
    if (m_Role==SessionRole::Client && state.kind==DeviceKind::EvacNode &&
        result!=ProjectionResult::AwaitingEntity) {
        for (const auto& [controller,room]:m_DeviceView.destinations) {
            if (room!=key) continue;
            const auto fact=m_Devices.find(controller);
            if (fact!=m_Devices.end())
                m_DeviceView.pending.emplace(fact->second.RestoreOrder(),fact->second.revision,controller);
        }
    }
}

// This inventory describes the currently loaded native graph. It is never
// restored from a sidecar. Ordered pages publish a replacement atomically.
void Session::SendSceneBindings() {
    using M=MsgSceneBindings;
    if (m_TickNow>=m_BindingScanAt) {
        m_BindingScanAt=m_TickNow+.15;
        auto keys=m_World.SharedConditionBindings();
        if (keys.size()>M::PerPage*M::MaxPages) keys={};
        const bool changed=!std::equal(keys.begin(),keys.end(),m_BindingSnapshot.begin(),m_BindingSnapshot.end());
        if (changed || (!keys.empty() && m_TickNow>=m_BindingRefreshAt)) {
            m_BindingSnapshot.assign(keys.begin(),keys.end());
            ++m_BindingRevision;
            m_BindingPage=0;
            m_BindingPages=static_cast<uint8_t>(std::max<size_t>(1,(keys.size()+M::PerPage-1)/M::PerPage));
            m_BindingRefreshAt=m_TickNow+10.;
        }
    }
    if (m_BindingPage>=m_BindingPages || !m_Conn) return;
    const auto first=std::min(m_BindingSnapshot.size(),static_cast<size_t>(m_BindingPage)*M::PerPage);
    const auto last=std::min(m_BindingSnapshot.size(),first+M::PerPage);
    MsgSceneBindings page{m_Epoch,m_BindingRevision,m_BindingPage,m_BindingPages,
        {m_BindingSnapshot.begin()+first,m_BindingSnapshot.begin()+last}};
    if (m_Conn->SendReliable(MsgType::SceneBindings,Encode(page))) ++m_BindingPage;
}

void Session::ReceiveSceneBindings(const MsgSceneBindings& page) {
    if (!page.page) {
        if (page.revision<=m_BindingRevision) return;
        m_BindingRevision=page.revision;
        m_BindingPage=0; m_BindingPages=page.pages;
        m_IncomingBindings.clear();
    }
    if (page.revision!=m_BindingRevision || page.pages!=m_BindingPages || page.page!=m_BindingPage ||
        (!m_IncomingBindings.empty() && !page.keys.empty() && page.keys.front()<=m_IncomingBindings.back())) return;
    m_IncomingBindings.insert(m_IncomingBindings.end(),page.keys.begin(),page.keys.end());
    if (++m_BindingPage==m_BindingPages) m_World.SetHostConditionBindings(m_IncomingBindings);
}

void Session::UpdateDevices() {
    if (!IsSynced()) return;
    const auto epoch=m_Epoch;
    m_World.SetRouteMode(m_Role == SessionRole::Host, Routing(), true);
    // Give a newly streamed host controller its previous selection before
    // sampling a freshly constructed native default as a new decision.
    if (auto view=m_World.DeviceView()) UpdateDeviceView(*view);
    if (m_Role==SessionRole::Host) {
        SendSceneBindings();
        if (!m_RouteChoices.empty()) UpdateStoryChoices();
    }
    if (!IsSynced() || m_Epoch!=epoch) return;
    m_DeviceChanges.clear();
    m_World.CollectDevices(m_DeviceChanges);
    if (!IsSynced() || m_Epoch!=epoch) return;
    // A native host completion and the first changed controller may be
    // collected together. Reserve both visits before polling can publish one.
    if (m_Role==SessionRole::Host) {
        for (auto d:m_DeviceChanges) if (d.kind==DeviceKind::StoryChoice && d.companionRevision) {
            d.epoch=m_Epoch;
            QueueStoryChoice(d);
        }
    }
    ProjectDeviceFacts(m_TickNow);
    if (!IsSynced() || m_Epoch!=epoch) return;
    // A deferred native line may now refer to an absent, replaced or downed actor.
    // Collect only live, unambiguous ids. Recheck the presentation after callbacks.
    const auto speakerVisit=m_PresentationVisit;
    const auto claims=m_World.TakeDialogueClaims();
    if (speakerVisit!=m_PresentationVisit || m_Epoch!=epoch || !IsSynced()) return;
    if (!claims.empty()) {
        const auto& roster=Npcs();
        if (speakerVisit!=m_PresentationVisit || m_Epoch!=epoch || !IsSynced()) return;
        std::unordered_set<uint64_t> accepted;
        for (const auto& claim:claims) {
            if (accepted.contains(claim.id) || RetiredActor(claim.id) ||
                std::none_of(roster.begin(),roster.end(),[&](const auto& n){return claim.Matches(n);})) continue;
            accepted.insert(claim.id);
            if (m_Role==SessionRole::Client) QueueSpeaker(claim,m_TickNow+5.);
            else ClaimNpc(claim.id,m_TickNow,5.0,"speaking to our player",true);
            if (speakerVisit!=m_PresentationVisit || m_Epoch!=epoch || !IsSynced()) return;
        }
    }
    // Playback and a native speaker observation also occur on listeners.
    // Only the explicit player interaction above can request a speaker handoff.
    m_LocalSpeakers.clear();
    for (const auto& npc:Npcs())
        if (npc.Alive() && !RetiredActor(npc.id) && !(npc.flags & NpcFlag_Pacified) && npc.action.task==NpcTask::Dialogue) {
            m_LocalSpeakers.insert(npc.id);
        }
    // A native setter and its consequences can arrive through different observers
    // in the same frame. Give the cause the earlier reliable revision on both roles.
    if (m_DeviceChanges.size()>1 && std::any_of(m_DeviceChanges.begin(),m_DeviceChanges.end(),
            [](const auto& d){return d.kind==DeviceKind::StoryPrerequisite;}))
        std::stable_partition(m_DeviceChanges.begin(),m_DeviceChanges.end(),
            [](const auto& d){return d.kind==DeviceKind::StoryPrerequisite;});
    for (auto d : m_DeviceChanges) {
        if (!d.Valid()) continue;
        if ((d.kind==DeviceKind::Intel || d.kind==DeviceKind::Investigation) && !d.active) continue;
        if (m_Role != SessionRole::Host && d.HostOnlyState()) continue;
        d.epoch = m_Epoch;
        if (d.kind==DeviceKind::StoryCue) {
            if (m_Role!=SessionRole::Host) continue;
            const auto anchor=m_Devices.find(d.key);
            if (anchor==m_Devices.end() || anchor->second.kind!=DeviceKind::StoryRoute ||
                anchor->second.second!=d.second) continue;
            d.cueAnchor=anchor->second.revision;
            if (ActiveRouteRevision(d.second)>=d.cueAnchor) continue;
            // The guest only plays effects while their original phase is live.
            // Leave room for durable route changes during prolonged congestion.
            if (m_Conn->Stats().reliablePending>=Connection::kReliableWindow) continue;
            d.revision=++m_WorldRevision;
            if (!m_Conn->SendReliable(MsgType::SceneDevice,Encode(d)))
                Log(LogLevel::Warn,"screenplay","live effect exceeded reliable transport capacity");
            continue;
        }
        if (d.Pulse()) {
            TrackEvacuation(d);
            m_Conn->SendReliable(MsgType::SceneDevice, Encode(d));
            continue;
        }
        const auto it = m_Devices.find(d.key);
        // A conversation can outlast the host phase in which it began.
        // Its native observer supplies that original revision.
        if (d.kind!=DeviceKind::StoryChoice)
            d.revision = it != m_Devices.end() ? it->second.revision : 0;
        if (m_Role == SessionRole::Host) {
            if (HeldRoute(d)) continue;
            CommitDevice(d, false);
            if (!IsSynced() || m_Epoch!=epoch) return;
        }
        else if (!d.StoryFact() || it == m_Devices.end())
            QueueAction(d);
    }
    UpdateWorldJournal(m_TickNow);

}

void Session::UpdateItems() {
    // Only collected while synced: the first collection then reports what our player already
    // holds, so a partner who joins late still sees those items gone.
    if (!IsSynced())
        return;

    const auto epoch=m_Epoch;
    m_ItemScratch.clear();
    m_World.CollectItemChanges(m_ItemScratch);
    if (!IsSynced() || m_Epoch!=epoch) return;

    for (const auto& change : m_ItemScratch) {
        MsgItem msg { m_Epoch, change };
        if (m_Role == SessionRole::Host) {
            CommitItem(msg, false);
            if (!IsSynced() || m_Epoch!=epoch) return;
        } else {
            if (auto* index=m_World.PlacedIndex(); index && Domain(change)<2)
                index->Domain(Domain(change)==1).ObserveLocal(change.id);
            const auto& states = m_Committed[Domain(change)];
            if (const auto it = states.find(change.id); it != states.end()) {
                if (it->second.change.flags & ItemFlag_BodyHidden)
                    continue;
                msg.revision = it->second.revision;
            }
            msg.author = NpcOwner_Client;
            if ((change.flags & ItemFlag_BodyHidden) && m_LastDump.id == change.id && m_TickNow - m_LastDumpTime < 2.0) {
                m_Conn->SendReliable(MsgType::DepositPose,Encode(m_LastDump));
                m_LastDump = {};
            }
            QueueAction(std::move(msg));
        }
    }
    m_World.UpdateHandInAccess([this,epoch](uint64_t id) -> uint32_t {
        if (!IsSynced() || m_Epoch!=epoch) return 0;
        const auto it=m_Committed[0].find(id);
        if (it==m_Committed[0].end() || it->second.change.flags!=ItemFlag_Taken ||
            it->second.author!=MyOwner()) return 0;
        if (m_Role==SessionRole::Host) return it->second.revision;
        // A drop followed by an immediate retake invalidates the old grant.
        // Commit messages precede the batch receipt on the same ordered channel.
        const auto pending=[id](const WorldAction& action) {
            const auto* item=std::get_if<MsgItem>(&action);
            return item && Domain(item->change)==0 && item->change.id==id;
        };
        return !m_ProposalOverflow && std::none_of(m_Proposals.begin(),m_Proposals.end(),pending) &&
            std::none_of(m_Outstanding.actions.begin(),m_Outstanding.actions.end(),pending) ? it->second.revision : 0;
    });
}

// The two queues are revision-sorted stacks. Drain them together so that
// restoring a mission step cannot overtake the pickup that enabled it.
// Route prerequisites precede destinations, as they do on native save load.
void Session::DrainWorldRestore() {
    if (m_Role != SessionRole::Host || !IsSynced()) return;
    for (unsigned i=0; i<16 && m_Conn->Stats().reliablePending<96; ++i) {
        if (m_DeviceRestore.empty() && m_Restore.empty()) break;
        if (!m_DeviceRestore.empty()) {
            const auto& d = m_DeviceRestore.back();
            if (m_Restore.empty() || d.RestoreOrder()==0 ||
                (d.RestoreOrder()==1 && d.revision < m_Restore.back().revision)) {
                if (m_Devices.at(d.key).revision == d.revision &&
                    !m_Conn->SendReliable(MsgType::SceneDevice,Encode(d))) break;
                m_DeviceRestore.pop_back();
                continue;
            }
        }
        const auto& state = m_Restore.back();
        const auto& states = m_Committed[Domain(state.change)];
        if (states.at(state.change.id).revision == state.revision) {
            if (state.change.flags & ItemFlag_BodyHidden) {
                if (auto pose = m_Deposits.find(state.change.id); pose != m_Deposits.end())
                    m_Conn->SendReliable(MsgType::DepositPose,Encode(pose->second));
                if (auto down = m_BodyStates.find(state.change.id); down != m_BodyStates.end())
                    m_Conn->SendReliable(down->second,Encode(MsgNpcDied{m_Epoch,down->first}));
            }
            if (!m_Conn->SendReliable(MsgType::Item,Encode(state))) break;
            if (m_RestoreHeld && !ObserverOnly() && state.author==NpcOwner_Client && state.change.Taken()) {
                const auto copy=state;
                m_Restore.pop_back();
                ApplyItemFact(copy,false);
                if (!IsSynced() || m_Epoch!=copy.epoch) return;
                continue;
            }
        }
        m_Restore.pop_back();
    }
}


void Session::NoteReactions(const std::vector<NpcAlert>& p_Alerts, bool p_Client, double p_Now) {
    auto& s_Reactions = p_Client ? m_ClientReactions : m_HostReactions;
    std::erase_if(s_Reactions, [p_Now](const auto& p_Entry) { return p_Entry.second.until <= p_Now; });
    for (const auto& s_Alert : p_Alerts) {
        // Agitation alone is common background behaviour. Searching and above can take control.
        if (s_Alert.tension < 3 || s_Alert.tension > 8)
            continue;
        const auto s_It = s_Reactions.find(s_Alert.id);
        if (s_It == s_Reactions.end() || s_It->second.level != s_Alert.tension)
            m_NextOwnerCheck = std::min(m_NextOwnerCheck, p_Now);
        s_Reactions[s_Alert.id] = { s_Alert.tension, p_Now + (s_Alert.tension >= c_ChasingTension ? 2.0 : 0.8) };
    }
}

void Session::ObserveLocalSound(const sound::Profile& profile, double now) {
    if (!IsSynced() || m_LocalUnavailable || m_PeerUnavailable) return;
    // Use the same live selector as playback, even if playback is disabled or its
    // datagram is lost. The game's local perception decides which actors react.
    unsigned value=profile.Get(sound::Head);
    if (!value) value=profile.Get(sound::Tail);
    m_Hearing.mix=value>=3 ? HearingMix::Silenced : value ? HearingMix::Normal : HearingMix::Unknown;
    if (now>m_Hearing.probeUntil) m_Hearing.nextProbe=now;
    m_Hearing.probeUntil=now+1.2;
}

void Session::SampleHearing(double now) {
    auto& h=m_Hearing;
    if (m_LocalUnavailable || m_PeerUnavailable) return;
    const bool probing=now<=h.probeUntil;
    ++h.scan;
    std::unordered_map<uint64_t,uint8_t> levels;
    for (const auto& a:m_AlertSend.alerts)
        if (a.id && a.tension>=2 && a.tension<=8) levels[a.id]=a.tension;

    // Observe the full list before the fast alert pages are truncated. This
    // includes already alert actors changing task without increasing tension.
    for (const auto& n:Npcs()) {
        if (!n.id || !n.Alive() || (n.flags & NpcFlag_Pacified) || RetiredActor(n.id)) continue;
        HearingState::Native curr;
        curr.scan=h.scan;
        if (const auto it=levels.find(n.id); it!=levels.end()) curr.level=it->second;
        if (n.action.task==NpcTask::Investigate || n.action.task==NpcTask::Cover) curr.action=n.action;
        auto& prior=h.previous[n.id];
        const bool onset=probing && prior.scan && prior.scan+1==h.scan &&
            (curr.level>prior.level || (curr.action.Active() && curr.action!=prior.action));
        prior=curr;
        const uint8_t level=curr.level ? curr.level : curr.action.Active() ? 1 : 0;
        if (onset && level) {
            h.local[n.id]={{n.id,level,h.mix},now+6.0};
            m_NextDecisionScan=m_NextOwnerCheck=m_NextNpcSend=m_NextNpcPoseSend=now;
            m_PoseSent.erase(n.id);
        } else if (auto it=h.local.find(n.id); it!=h.local.end()) {
            it->second.event.level=level;
        }
    }
    std::erase_if(h.previous,[&](const auto& e){return e.second.scan!=h.scan;});
    if (std::erase_if(h.peer,[&](const auto& e){return !h.previous.contains(e.first);})) {
        h.dirty=true;
        m_NextOwnerCheck=now;
    }
    if (std::erase_if(h.local,[&](const auto& p) {
        return !p.second.event.level || p.second.until<=now || !h.previous.contains(p.first);
    })) m_NextOwnerCheck=now;

    // Clear edges first. A congested reliable queue retries on the next sample,
    // with the newest state only. Expiry also bounds a missing release.
    std::vector<HeardNpc> changes,refresh;
    for (const auto& [id,s]:h.sent) if (!h.local.contains(id)) changes.push_back({id});
    for (const auto& [id,s]:h.local) {
        const auto prev=h.sent.find(id);
        if (prev==h.sent.end() || prev->second.event!=s.event) changes.push_back(s.event);
        else if (prev->second.until<=now) refresh.push_back(s.event);
    }
    changes.insert(changes.end(),refresh.begin(),refresh.end());
    for (size_t i=0; i<changes.size() && i<4*MsgHearing::Limit && m_Conn->Stats().reliablePending<96; i+=MsgHearing::Limit) {
        MsgHearing msg{m_Epoch,static_cast<uint32_t>(static_cast<uint64_t>(now*1000.0))};
        msg.entries.assign(changes.begin()+i,changes.begin()+std::min(changes.size(),i+MsgHearing::Limit));
        if (!m_Conn->SendReliable(MsgType::Hearing,Encode(msg))) break;
        for (const auto& e:msg.entries) {
            if (e.level) h.sent[e.id]={e,now+.75};
            else h.sent.erase(e.id);
        }
    }
}

void Session::ReceiveHearing(const MsgHearing& msg,double now) {
    if (!m_HaveRemoteAvatar || m_LocalUnavailable || m_PeerUnavailable ||
        now-m_LastPeerFrame>.8 || !Admit(m_HearingGate,now,40.,16.)) return;
    const auto age=static_cast<int32_t>(m_PeerClockMs-msg.timeMs);
    if (age < -600 || age>1500) return;
    auto& h=m_Hearing;
    const auto& actors=Npcs();
    for (const auto& e:msg.entries) {
        if (!e.level) {
            if (h.peer.erase(e.id)) {
                h.dirty=true;
                std::erase_if(h.fast,[&](const auto& a){return a.id==e.id;});
            }
            continue;
        }
        const auto n=std::find_if(actors.begin(),actors.end(),[&](const auto& v){return v.id==e.id;});
        if (n==actors.end() || !n->Alive() || (n->flags&NpcFlag_Pacified)) continue;
        auto& slot=h.peer[e.id];
        if (slot.event!=e) {
            h.dirty=true;
            m_NextDecisionScan=m_NextNpcSend=now;
            Log(LogLevel::Debug,"hearing","peer actor=%016llx level=%u mix=%u",
                static_cast<unsigned long long>(e.id),unsigned(e.level),unsigned(e.mix));
        }
        slot={e,now+2.0};
    }
    if (h.dirty) m_NextOwnerCheck=now;
}

void Session::ApplyHearing() {
    auto& h=m_Hearing;
    if (!h.dirty) return;
    h.dirty=false;
    // Merge only the elected owner's native reaction. A remote observer may
    // still escalate independently. Never report a noise as a sighting.
    auto all=h.fast;
    for (const auto& [id,s]:h.peer) {
        if (OwnerOf(id)==MyOwner() || s.event.level<2) continue;
        const auto existing=std::find_if(all.begin(),all.end(),[&](const auto& a){return a.id==id;});
        if (existing==all.end()) all.push_back({id,s.event.level,true,s.event.mix});
        else if (existing->tension<=s.event.level) *existing={id,s.event.level,true,s.event.mix};
    }
    m_World.ApplyPeerAlerts(all);
}

void Session::UpdateAlerts(double p_Now) {
    if (!IsSynced()) return;
    if (std::erase_if(m_Hearing.peer,[&](const auto& e){return e.second.until<=p_Now;})) {
        m_Hearing.dirty=true;
        m_NextOwnerCheck=p_Now;
    }
    const bool fast=p_Now<=m_Hearing.probeUntil;
    const bool regular=p_Now>=m_NextAlertSend;
    if (!regular && !(fast && p_Now>=m_Hearing.nextProbe)) return;
    m_Hearing.nextProbe=p_Now+.04;
    if (regular) m_NextAlertSend = p_Now + m_Config.alertInterval;
    m_AlertSend.epoch = m_Epoch;
    m_AlertSend.alerts.clear();
    if (!m_LocalUnavailable) m_World.CollectAlerts(m_AlertSend.alerts);
    m_DecisionReactions.clear();
    for (const auto& a : m_AlertSend.alerts)
        if (a.tension >= 3 && a.tension <= 8) m_DecisionReactions[a.id] = a.tension;
    SampleHearing(p_Now);
    if (!regular) return;
    if (m_AlertSend.alerts.size() > kMaxAlerts) {
        auto& a = m_AlertSend.alerts;
        std::partial_sort(a.begin(), a.begin() + kMaxAlerts, a.end(), [](const auto& x, const auto& y) {
            return x.tension != y.tension ? x.tension > y.tension : x.id < y.id;
        });
        a.resize(kMaxAlerts);
    }
    if (m_Role == SessionRole::Host)
        NoteReactions(m_AlertSend.alerts, false, p_Now);
    if (m_LastAlerts >= 0 && p_Now - m_LastAlerts > 2.0) {
        m_Hearing.fast.clear();
        m_Hearing.dirty=true;
        m_LastAlerts = -1.0;
    }
    ++m_AlertSend.serial;
    if (m_AlertSend.alerts.size() <= MsgAlerts::PerPage)
        m_Conn->SendUnreliable(MsgType::Alerts, Encode(m_AlertSend));
    else {
        for (uint8_t i = 0; i < 2; ++i) {
            MsgAlerts s_Page { m_Epoch, {}, m_AlertSend.serial, i, 2 };
            const auto& a = m_AlertSend.alerts;
            s_Page.alerts.assign(a.begin() + i * MsgAlerts::PerPage,
                a.begin() + std::min<size_t>(a.size(), i ? kMaxAlerts : MsgAlerts::PerPage));
            m_Conn->SendUnreliable(MsgType::Alerts, Encode(s_Page));
        }
    }
}

const std::vector<NpcState>& Session::Npcs() {
    if (!m_NpcCacheValid) {
        m_NpcCache.clear();
        const auto visit=m_PresentationVisit;
        m_World.ListNpcs(m_NpcCache);
        if (visit!=m_PresentationVisit) { m_NpcCache.clear(); return m_NpcCache; }
        m_NpcCacheValid = true;
        m_ScreenplayCast.clear();
        for (auto& [id,binding]:m_Puppeted) binding.present=false;
        for (const auto& npc:m_NpcCache) {
            if (npc.storyPrincipal) m_StoryCast.insert(npc.id);
            if (npc.screenplayPerformer) m_ScreenplayCast.insert(npc.id);
            if (npc.localStart.revision && m_Role==SessionRole::Host &&
                (m_ParticipantRoutes.contains(npc.id) || m_ContinuingRoutes.contains(npc.id))) {
                auto decision=m_Decisions.find(npc.id);
                if (decision!=m_Decisions.end()) WakeScreenplay(npc,decision->second);
            }
            if (const auto binding=m_Puppeted.find(npc.id); binding!=m_Puppeted.end())
                binding->second.present=binding->second.instance==npc.localInstance;
        }
        for (auto it=m_Puppeted.begin();it!=m_Puppeted.end();) {
            if (it->second.present) { ++it; continue; }
            const auto id=it->first;
            m_EarlyPoses.Forget(id);
            m_World.RetireNpcPresentation(id);
            if (visit!=m_PresentationVisit) { m_NpcCache.clear(); return m_NpcCache; }
            if (const auto stream=m_Puppets.find(id); stream!=m_Puppets.end()) {
                stream->second.hasPlaced=false;
                auto& puppet=stream->second;
                puppet.posed=false;
                puppet.offPlace=0;
                // Keep the sender's delta baseline. A replacement skeleton starts
                // playback only when a new remote pose is available.
                puppet.pose.Clear();
                puppet.lastPose=-100.;
                puppet.hasPoseAnchor=false;
                puppet.poseObserved=false;
            }
            m_UnfollowingUntil.erase(id);
            m_UnfollowCount.erase(id);
            it=m_Puppeted.erase(it);
            m_ReconcileOnSample=true;
        }
    }

    return m_NpcCache;
}

// Knocked out here by any means (a takedown, a thrown object, a sedative): the partner's copy
// goes down too. Either game announces it; the other only applies it.
static bool KnockedOut(const NpcState& p_Npc) { return p_Npc.Alive() && (p_Npc.flags & NpcFlag_Pacified) != 0; }

bool Session::MayTellDeath(uint64_t p_Id, bool p_FirstSight, double p_Now, uint8_t p_Ours, bool& p_Decided) {
    p_Decided = false;
    const double s_Since = m_DeadSince.try_emplace(p_Id, p_Now).first->second;
    const double s_Confirm = p_FirstSight || m_KnownDown.count(p_Id) ? m_Config.deathConfirmDown : m_Config.deathConfirm;

    if (p_Now - s_Since < s_Confirm)
        return false;

    const bool s_Ours = OwnerOf(p_Id) == p_Ours;

    if (s_Ours || m_World.KilledHere(p_Id) || m_ClientDeathApplied.contains(p_Id)) {
        p_Decided = true;
        m_DeadSince.erase(p_Id);
        return true;
    }

    if (p_Now - s_Since > m_Config.killEvidenceWait) {
        p_Decided = true;
        m_DeadSince.erase(p_Id);
        Log(LogLevel::Info, "npc", "%016llx reads as dead here, but the partner's game runs it and nothing killed it here: not told, their game decides",
            static_cast<unsigned long long>(p_Id));
    }

    return false;
}

void Session::UpdateNpcsHost(double p_Now) {
    if (!IsSynced())
        return;

    for (const auto& s_Npc : Npcs()) {
        const bool s_Alive = s_Npc.Alive();
        // Alive until a death is told (or settled as not ours to tell); one dead at first sight too.
        auto [s_It, s_Inserted] = m_HostNpcAlive.try_emplace(s_Npc.id, true);

        if (m_ClientDeathClaims.erase(s_Npc.id)) {
            m_ClientDeathApplied.insert(s_Npc.id);
            if (s_Alive) m_World.KillNpc(s_Npc.id);
        }
        if (s_Alive) {
            s_It->second = true;
            m_DeadSince.erase(s_Npc.id);
        }
        else if (s_It->second) {
            bool s_Decided = false;

            if (MayTellDeath(s_Npc.id, s_Inserted, p_Now, NpcOwner_Host, s_Decided)) {
                m_BodyStates[s_Npc.id] = MsgType::NpcDied;
                m_Conn->SendReliable(MsgType::NpcDied, Encode(MsgNpcDied { m_Epoch, s_Npc.id }));
            }

            if (s_Decided)
                s_It->second = false;
        }

        if (KnockedOut(s_Npc) && m_KnownDown.insert(s_Npc.id).second) {
            m_EarlyPoses.Forget(s_Npc.id);
            m_BodyStates.try_emplace(s_Npc.id, MsgType::NpcKnockedOut);
            m_Conn->SendReliable(MsgType::NpcKnockedOut, Encode(MsgNpcDied { m_Epoch, s_Npc.id }));
        }
    }
}

void Session::UpdateNpcsClient(float p_Dt) {
    if (!IsSynced())
        return;

    (void)p_Dt;

    for (const auto& s_Npc : Npcs()) {
        const bool s_Alive = s_Npc.Alive();
        const bool s_HostDead = m_HostDead.count(s_Npc.id) != 0;

        if (s_HostDead) {
            if (s_Alive && m_KillApplied.insert(s_Npc.id).second)
                m_World.KillNpc(s_Npc.id);
        }
        else {
            const auto s_Prev = m_ClientNpcAlive.find(s_Npc.id);

            // Killed here: ask the host, who owns NPCs, to make it official (once it is ours to
            // tell: see MayTellDeath).
            if (s_Prev != m_ClientNpcAlive.end() && s_Prev->second && !s_Alive) {
                bool s_Decided = false;

                if (MayTellDeath(s_Npc.id, false, m_TickNow, NpcOwner_Client, s_Decided) && m_KillRequested.insert(s_Npc.id).second)
                    QueueAction(MsgNpcDied{m_Epoch,s_Npc.id});

                if (!s_Decided)
                    continue; // still alive to us until settled
            }
        }

        if (s_Alive)
            m_DeadSince.erase(s_Npc.id);

        m_ClientNpcAlive[s_Npc.id] = s_Alive;

        if (KnockedOut(s_Npc) && m_KnownDown.insert(s_Npc.id).second) {
            m_EarlyPoses.Forget(s_Npc.id);
            m_Conn->SendReliable(MsgType::NpcKnockedOut, Encode(MsgNpcDied { m_Epoch, s_Npc.id }));
        }
    }
}

void Session::UpdateLink(double p_Now) {
    if (!m_Conn || p_Now < m_NextLinkCheck)
        return;

    m_NextLinkCheck = p_Now + 0.5;
    const ConnectionStats s_Stats = m_Conn->Stats();

    if (s_Stats.rttMs > 0.0)
        m_MinRtt = std::min(m_MinRtt, s_Stats.rttMs);

    // Reliable messages piling up, or the round trip well above its best, for 1.5 s on end: the
    // link can't carry what we send (a mission's first moments send a burst, and a hitch delays
    // one ack: neither counts). NPC detail goes at half the rate until it has been fine for 4 s.
    const bool s_Struggling = s_Stats.reliablePending > 48 ||
        (s_Stats.rttMs > 0.0 && m_MinRtt < 1e8 && s_Stats.rttMs > m_MinRtt * 2.0 + 120.0);
    m_StruggleChecks = s_Struggling ? m_StruggleChecks + 1 : 0;

    if (m_StruggleChecks >= 3) {
        m_CongestedSeen = p_Now;

        if (!m_Congested)
            Log(LogLevel::Info, "net", "link struggling, sending less NPC detail:%s", LinkSummary().c_str());

        if (!m_Congested && IsSynced() && p_Now - m_CongestionToldAt > 60.0) {
            m_CongestionToldAt = p_Now;
            m_World.Notify(Woc::Text("Связь нестабильна. Временно снижена детализация синхронизации персонажей.", "Unstable connection. Temporarily reducing NPC detail."));
        }

        m_Congested = true;
    }
    else if (m_Congested && p_Now - m_CongestedSeen > 4.0) {
        m_Congested = false;
        Log(LogLevel::Info, "net", "link recovered:%s", LinkSummary().c_str());
    }

    if (p_Now - m_LinkBytesAt >= 1.0) {
        if (m_LinkBytesAt > 0.0)
            m_SendKbps = static_cast<double>(s_Stats.bytesSent - m_LinkBytes) * 8.0 / 1000.0 / (p_Now - m_LinkBytesAt);

        m_LinkBytes = s_Stats.bytesSent;
        m_LinkBytesAt = p_Now;
    }
}

void Session::OnLocalRestart(const std::string& p_Scene) {
    if (m_Role == SessionRole::Host && m_Conn && m_State == SessionState::Connected)
        m_Conn->SendReliable(MsgType::Restart, Encode(MsgRestart { p_Scene }));
}

void Session::ResetRescue(bool hostTransition) {
    m_World.Spectate(nullptr);
    m_World.ObserverOnly(false);
    m_RemoteCamera.Clear();
    m_LastCamera=-100.;
    // A client stays in the scene during a host save load. Release our
    // owned invulnerability and restore a living actor for the new epoch.
    const bool carry=hostTransition && m_LocalInScene && m_Role==SessionRole::Client &&
        m_State==SessionState::Connected && m_World.IsInScene();
    if (m_BledOut) m_World.EndRescue(carry);
    m_BledOut=m_HaveViewOffset=m_FullyDead=m_Spectating=false;
    m_World.GuardLethalHit(false);
    m_World.RescueMotion(0,0);
    m_Prone=m_Bend=0;
    m_LastRescueTick=0;
    m_LastLiveAt=m_HandoffUntil=-100;
    m_AudioGate={}; m_SoundTimeline={}; m_PeerClockMs=0;
    m_LocalUnavailable=m_PeerUnavailable=m_PeerIncapacitated=false;
    if (m_DownId) m_World.EndRescue(carry);
    m_DownId = m_PeerDown = m_PeerAssist = 0;
    m_CanHelp = m_Helping = false;
    m_RescueArmed = true;
    m_AidSince = -1;
    m_RescueProgress = m_PeerProgress = m_PeerRescueSeconds = 0;
    m_RescueDistance=-1.f;
    m_DownUntil=m_NextRescue=0;
}

void Session::UpdateRescue(double now) {
    if (!IsSynced()) return;
    const bool fresh = m_HaveRemoteAvatar && now - m_LastPeerFrame < .55;
    m_World.GuardLethalHit(fresh && !m_DownId && !m_PeerIncapacitated && !m_PeerDown &&
        m_RescueArmed && now >= m_NextRescue);
    const uint8_t hp = m_World.RescueHealth();
    if (m_BledOut && (!hp || m_PeerIncapacitated || m_PeerDown || !m_World.HoldRescue())) {
        m_World.EndRescue(false);
        m_BledOut=false;
    }
    if (hp<=100) m_FullyDead=m_BledOut || hp==0;
    m_World.ObserverOnly(ObserverOnly());
    Transform local;
    const float distance=fresh && m_World.GetLocalAvatar(local) ? Distance(local.pos,m_RemoteAvatarLast.pos) : -1.f;
    m_RescueDistance=m_PeerDown && std::isfinite(distance) ? distance : -1.f;
    const bool nearPeer=distance>=0 && distance<=kRescueReach;
    if (hp >= 35 && hp <= 100 && !m_DownId && !m_FullyDead && now >= m_NextRescue) m_RescueArmed = true;
    if (!m_DownId && hp > 0 && hp <= 20 && fresh && !m_PeerDown && !m_PeerIncapacitated && m_RescueArmed &&
        now >= m_NextRescue && m_World.BeginRescue()) {
        if (!++m_NextDown) ++m_NextDown;
        // A second fall can interrupt the final frames of the previous rise.
        // Never carry that pose, a held assist or a deadline across attempts.
        m_Prone=m_Bend=0;
        m_World.RescueMotion(0,0);
        m_PeerAssist=m_RescueProgress=0;
        m_DownId = m_NextDown;
        m_DownUntil = now + kRescueSeconds;
        Log(LogLevel::Info,"revive","attempt=%u duration=%u",m_DownId,unsigned(kRescueSeconds));
        m_NextAvatarSend=now;
        m_RescueArmed = false;
        m_AidSince = -1;
        m_World.Notify(Woc::Text("Вы ранены. У напарника две минуты, чтобы помочь.", "You are down. Your partner has two minutes to help."));
    }
    m_CanHelp = !m_DownId && !m_FullyDead && !m_LocalState.menu && m_PeerDown && nearPeer && hp > 0 && hp <= 100;
    m_Helping = m_CanHelp && m_World.Helping();
    const float dt=static_cast<float>(std::clamp(now-m_LastRescueTick,0.,.1));
    m_LastRescueTick=now;
    // A hold can still be interrupted at 99%. Rise only after a confirmed revive.
    const float target=m_DownId ? 1.f : 0.f;
    m_Prone+=std::clamp(target-m_Prone,-dt*.95f,dt*1.14f);
    const float aid=m_Helping ? 1.f : 0.f;
    m_Bend+=std::clamp(aid-m_Bend,-dt*1.3f,dt*1.55f);
    if (m_FullyDead) { m_Prone=m_BledOut?1.f:0.f; m_Bend=0; }
    m_World.RescueMotion(m_Prone,m_Bend);
    // A delayed avatar is not a death notification. If fresh, advancing
    // motion in this epoch still arrives, avoid tearing down all nearby
    // NPCs at once. Never extend rescue, camera or interaction eligibility.
    const bool receivingMotion=now-m_LastPeerMotion<.30 && now-m_LastPeerFrame<1.4;
    const bool peerLost=m_HaveRemoteAvatar && (m_PeerIncapacitated || m_PeerDown ||
        (now-m_LastPeerFrame>.85 && !receivingMotion));
    const bool localLost=m_FullyDead || m_DownId || !m_World.GetLocalAvatar(local);
    if (peerLost!=m_PeerUnavailable || localLost!=m_LocalUnavailable) {
        m_NextOwnerCheck=now;
        // A rescue handoff must not keep the previous owner's eight second
        // distance lock after both simulations become available again.
        m_OwnerChangedAt.clear();
        m_RouteAvailability.streams.clear(); m_RouteInbox.Clear(); m_EarlyPoses.Clear(); m_ContinuingRoutes.clear();
        m_HandoffUntil=now+1.5;
        m_NextNpcSend=m_NextNpcPoseSend=m_NextAvatarSend=now;
        m_PeerUnavailable=peerLost;
        m_LocalUnavailable=localLost;
        m_NpcSent.clear(); m_PoseSent.clear();
        if (localLost) {
            m_OutgoingSpeakers.clear();
            m_LocalSpeakers.clear();
            m_ClaimedUntil.clear(); m_ClaimToldUntil.clear(); m_ContactId=0;
        }
        if (peerLost) {
            ResetVictim();
            m_ClientChasedUntil.clear(); m_ClaimsToResolve.clear(); m_SpeakerRequests.clear(); m_OutgoingSpeakers.clear(); m_ParticipantRoutes.clear();
        }
        if (localLost || peerLost) {
            // Drop the previous controller's pose even for actors no longer
            // listed by this frame's scan, on both ends of the handoff.
            const auto visit=m_PresentationVisit;
            // Do not retain an iterator across calls that can reenter
            // OnLocalSceneUnloaded. Nested cleanup still sees pending IDs.
            std::vector<uint64_t> releasing;
            releasing.reserve(m_Puppeted.size());
            for (const auto& entry:m_Puppeted) releasing.push_back(entry.first);
            for (const auto id:releasing) {
                m_World.ClearNpcPose(id);
                if (visit!=m_PresentationVisit) return;
                m_Puppeted.erase(id);
                m_World.SetNpcPuppet(id,false);
                if (visit!=m_PresentationVisit) return;
                m_Decisions.erase(id);
                m_World.PeerDecision(id,{});
                if (visit!=m_PresentationVisit) return;
                m_World.ForgetNpcAction(id);
                if (visit!=m_PresentationVisit) return;
            }
            m_Puppets.clear();
            releasing.clear();
            std::erase_if(m_Decisions,[&](const auto& entry) {
                if (OwnerOf(entry.first)==MyOwner()) return false;
                if (entry.second.presentedOn) releasing.push_back(entry.first);
                return true;
            });
            for (const auto id:releasing) {
                m_World.PeerDecision(id,{});
                if (visit!=m_PresentationVisit) return;
            }
            m_Hearing={}; m_HearingGate={};
            m_World.ApplyPeerAlerts({});
            if (visit!=m_PresentationVisit) return;
            for (const auto& [id,focus]:std::exchange(m_Focus,{})) {
                m_World.GuardFocus(MsgGuardFocus{m_Epoch,id},false);
                if (visit!=m_PresentationVisit) return;
            }
            m_DecisionReactions.clear();
            m_HostReactions.clear(); m_ClientReactions.clear();
            for (auto& sightings : m_Sightings) sightings.clear();
        }
        Log(LogLevel::Info,"npc","availability changed local=%d peer=%d",!localLost,!peerLost);
    }
    if (!m_DownId) return;
    const bool cancel = now >= m_DownUntil || now - m_LastPeerFrame > 2.0 ||
        m_PeerDown || !hp || hp > 100 || !m_World.HoldRescue();
    if (cancel || !nearPeer || m_PeerAssist != m_DownId) m_AidSince = -1;
    else if (m_AidSince < 0) m_AidSince = now;
    m_RescueProgress = m_AidSince < 0 ? 0 : static_cast<uint8_t>(std::clamp((now-m_AidSince)*50.,0.,100.));
    if (cancel || m_RescueProgress == 100) {
        // The native game-over sequence hides the camera and can unload
        // the level. On bleed-out retain the existing incapacitation anchor.
        m_BledOut=cancel && now>=m_DownUntil && hp>0 && hp<=100 && fresh &&
            !m_PeerDown && !m_PeerIncapacitated && m_World.KeepObserver() && m_World.HoldRescue();
        if (!m_BledOut) m_World.EndRescue(!cancel);
        else m_FullyDead=true;
        m_DownId = 0;
        m_World.ObserverOnly(ObserverOnly());
        m_NextAvatarSend=now;
        m_RescueProgress = 0;
        m_DownUntil=0;
        m_AidSince=-1;
        m_PeerAssist=0;
        m_RescueArmed=!cancel;
        m_NextRescue=cancel ? now+8 : now;
        // Restore the protection on this tick, before the next damage sample.
        if (!cancel) m_World.GuardLethalHit(fresh && !m_PeerIncapacitated && !m_PeerDown);
        Log(LogLevel::Info,"revive","attempt=%u outcome=%s",m_NextDown,
            m_BledOut?"spectate":cancel?"cancelled":"revived");
        m_World.Notify(m_BledOut ? Woc::Text("Время истекло. Наблюдение за напарником.", "Time expired. Spectating your partner.") :
            cancel ? Woc::Text("Помощь прервана.", "Revive interrupted.") : Woc::Text("Напарник помог вам подняться.", "Your partner revived you."));
    }
}

void Session::UpdatePause() {
    if (!IsSynced())
        return;

    if (const bool s_Paused = !m_FullyDead && m_World.IsLocallyPaused(); s_Paused != m_SentPause) {
        m_SentPause = s_Paused;
        m_Conn->SendReliable(MsgType::Pause, Encode(MsgPause { static_cast<uint8_t>(s_Paused ? 1 : 0) }));
    }
}

void Session::ReceivePose(Puppet& s_Puppet,const MsgNpcPose& s_Pose,double p_Now) {
    // Older than one already laid down (packets overtake each other): its changes are stale.
    if (s_Puppet.hasPoseTime && static_cast<int32_t>(s_Pose.timeMs - s_Puppet.poseTimeMs) <= 0) {
        // This frame cannot renew a lease or change the current reference.
        // Its original sender time can still fall ahead of the renderer.
        if (s_Pose.full) s_Puppet.basis.ObserveOvertaken(s_Pose,s_Puppet.poseTimeMs);
        else if (s_Puppet.posed && s_Puppet.poseTimeMs!=s_Pose.timeMs &&
            s_Puppet.poseTimeMs-s_Pose.timeMs<=200 && !s_Puppet.pose.Empty() &&
            s_Puppet.basis.ReadHistoricalDelta(s_Pose,m_NpcPoseScratch) &&
            s_Puppet.pose.FillPoseGap(s_Pose.timeMs,s_Puppet.xf.PlaybackTime(),m_NpcPoseScratch))
            ++m_LogCount.poseGapsFilled;
        return;
    }

    if (!s_Puppet.basis.Read(s_Pose,m_NpcPoseScratch)) {
        ++m_LogCount.posesWaiting;
        if (!s_Pose.full) {
            const auto basis=s_Pose.timeMs-s_Pose.baseAgeMs;
            if (s_Puppet.requestPose && static_cast<int32_t>(basis-s_Puppet.missingBasis)<0) return;
            s_Puppet.requestPose=true;
            s_Puppet.missingBasis=basis;
            s_Puppet.requestPoseUntil=p_Now+.55;
        }
        return;
    }
    PresentPose(s_Puppet,s_Pose,p_Now);
}

void Session::PresentPose(Puppet& s_Puppet,const MsgNpcPose& s_Pose,double p_Now) {
    s_Puppet.requestPose=false;
    s_Puppet.poseTimeMs = s_Pose.timeMs;
    s_Puppet.hasPoseTime = true;
    // Record the reference, but do not reset the anchor or age
    // when the pose is already behind a newer moving transform.
    if (s_Puppet.hasPosition && static_cast<int32_t>(s_Puppet.positionTimeMs-s_Pose.timeMs)>c_MovingPoseMs &&
        (!s_Puppet.hasPoseAnchor || Distance(s_Puppet.poseAnchor,s_Puppet.latest)>.45f)) return;
    s_Puppet.pose.Push(p_Now, s_Pose.timeMs, m_NpcPoseScratch);
    s_Puppet.lastPose = p_Now;
    s_Puppet.poseAnchor = s_Puppet.latest;
    s_Puppet.hasPoseAnchor = s_Puppet.hasPosition;
    ++m_LogCount.posesIn;
}

void Session::ReceiveWaypoint(const NpcState& s_Npc,uint32_t stamp,double p_Now,bool late) {
    // Keep the last accepted route clock even after removing a
    // stale puppet. A late datagram cannot resurrect the old AI.
    if (m_RouteAvailability.Superseded(s_Npc.id,s_Npc.generation,stamp)) return;
    if (m_Role == SessionRole::Client && !late)
        m_HostNpcs[s_Npc.id] = s_Npc;

    // Only NPCs the sender runs are in it; one we took over since is ours to move.
    if (OwnerOf(s_Npc.id) != MyOwner()) {
        auto& s_Puppet = m_Puppets[s_Npc.id];
        if (s_Puppet.hasPosition && static_cast<int32_t>(stamp - s_Puppet.positionTimeMs) <= 0) return;
        if (s_Puppet.hasPosition && s_Puppet.segment != s_Npc.segment) {
            // A confirmed discontinuity starts a new playback buffer.
            // A seated pose from the old location cannot cross it.
            const bool clear=s_Puppet.posed;
            const double nextRequest=s_Puppet.nextRequest;
            s_Puppet = Puppet{};
            s_Puppet.nextRequest=nextRequest;
            if (clear) {
                const auto visit=m_PresentationVisit;
                m_World.ClearNpcPose(s_Npc.id);
                if (visit!=m_PresentationVisit) return;
            }
        }
        if (!s_Puppet.hasPosition || p_Now-s_Puppet.lastData>=m_Config.puppetDataTimeout ||
            s_Puppet.performer!=s_Npc.screenplayPerformer || Unfollowing(s_Npc.id))
            m_ReconcileOnSample=true;
        s_Puppet.performer=s_Npc.screenplayPerformer;
        if (s_Npc.storyPrincipal && m_StoryCast.size()<4096) m_StoryCast.insert(s_Npc.id);
        s_Puppet.segment = s_Npc.segment;
        s_Puppet.positionTimeMs = stamp;
        s_Puppet.latest = s_Npc.xf.pos;
        s_Puppet.poseObserved = s_Npc.poseObserved;
        s_Puppet.hasPosition = true;
        // Push rejects old and equal timestamps, so this only fills a missing sample.
        if (s_Npc.routeGapMs)
            s_Puppet.xf.Push(p_Now, stamp - s_Npc.routeGapMs, s_Npc.routePrevious, true);
        s_Puppet.xf.Push(p_Now, stamp, s_Npc.xf);
        s_Puppet.lastData = p_Now;
        m_RouteAvailability.Sample(s_Npc.id,s_Npc.generation,stamp,p_Now,
            s_Npc.storyPrincipal || s_Npc.screenplayPerformer,s_Npc.xf.pos,s_Npc.segment);
        if (!m_EarlyPoses.Empty()) {
            if (InContact(s_Npc.id) || s_Npc.id==m_VictimId) m_EarlyPoses.Forget(s_Npc.id);
            // The waiting waypoint can be older than a pose received
            // before the grant. Validate at commit time, never retime data.
            else if (auto early=m_EarlyPoses.Take(s_Npc,m_Epoch,stamp,std::max(m_TickNow,p_Now))) {
                ++m_LogCount.pairedPoses;
                if (!early->referenceExpired) {
                    ReceivePose(s_Puppet,early->pose,early->received);
                    if (early->update) ReceivePose(s_Puppet,*early->update,early->updated);
                } else if (early->update && !s_Puppet.hasPoseTime &&
                           early->pose.ApplyTo(m_NpcPoseScratch) && early->update->ApplyTo(m_NpcPoseScratch)) {
                    // A fresh delta may recover the first visible frame. An
                    // expired reference must not become a live stream basis.
                    PresentPose(s_Puppet,*early->update,early->updated);
                }
            }
        }
        if (!late) m_LastPeerMotion=std::max(m_LastPeerMotion,p_Now);
    }
}

// One reliable, ordered journal per direction. Generations are derived from
// the same reliable owner changes on both PCs. Never transplant an old action
// after A -> B -> A, even if B's other packets were delayed.
void Session::ReceiveDecisions(const MsgNpcDecisions& msg, double now) {
    if (m_PeerUnavailable) return;
    const auto visit=m_PresentationVisit;
    const auto& npcs = Npcs();
    if (visit!=m_PresentationVisit) return;
    for (const auto& d : msg.entries) {
        if (OwnerOf(d.id) == MyOwner()) continue;
        const auto gen = m_DecisionGeneration.find(d.id);
        if (d.generation != (gen == m_DecisionGeneration.end() ? 0u : gen->second)) continue;
        const auto prev = m_Decisions.find(d.id);
        if (!d.action.Active() && prev == m_Decisions.end()) continue;
        const auto npc = std::find_if(npcs.begin(), npcs.end(), [&](const auto& n) { return n.id == d.id; });
        if (!d.action.Active() || RetiredActor(d.id) || (npc!=npcs.end() && (!npc->Alive() || KnockedOut(*npc)))) {
            if (prev!=m_Decisions.end()) {
                const bool shown=prev->second.presentedOn.has_value();
                m_Decisions.erase(prev);
                if (shown) m_World.PeerDecision(d.id,{});
                if (visit!=m_PresentationVisit) return;
            }
            continue;
        }

        // A reliable decision can precede local streaming. Keep the latest one
        // for its normal freshness interval. End, handoff and scene clear retire it.
        if (npc==npcs.end() && prev==m_Decisions.end() && m_Decisions.size()>=4096) continue;
        auto& current=m_Decisions[d.id];
        const bool changed=current.action!=d.action;
        if (current.action.task!=d.action.task) current.checkedStart=0;
        current.action=d.action;
        current.updated=now;
        if (npc==npcs.end()) {
            const bool shown=current.presentedOn.has_value();
            current.presentedOn.reset();
            if (shown) m_World.PeerDecision(d.id,{});
            if (visit!=m_PresentationVisit) return;
            continue;
        }
        if (npc->localStart.revision && m_Role==SessionRole::Host &&
            (m_ParticipantRoutes.contains(d.id) || m_ContinuingRoutes.contains(d.id)))
            WakeScreenplay(*npc,current);
        if (changed || current.presentedOn!=npc->localInstance) {
            current.presentedOn=npc->localInstance;
            m_World.PeerDecision(d.id,d.action);
            if (visit!=m_PresentationVisit) return;
        }
        // A reliable action boundary can recover the last lost waypoint. Push
        // ignores older timestamps. Never extend a dead movement stream here.
        auto puppet = m_Puppets.find(d.id);
        if (puppet != m_Puppets.end() && d.action.Active() && Streaming(d.id) && !InContact(d.id) &&
            puppet->second.hasPosition && Distance(puppet->second.latest,d.xf.pos) < 1.0f)
            puppet->second.xf.Push(now, msg.timeMs, d.xf, true);
    }
}

void Session::UpdateDecisions(double now) {
    if (!IsSynced() || now < m_NextDecisionScan) return;
    m_NextDecisionScan = now + 0.08;
    // Only native reactions from CollectAlerts, never raw mirrored tension.
    const auto& reactions = m_DecisionReactions;
    std::unordered_set<uint64_t> present;
    std::vector<NpcDecision> changed, refresh;
    const auto visit=m_PresentationVisit;
    const auto& roster=Npcs();
    if (visit!=m_PresentationVisit) return;
    std::vector<uint64_t> ended;
    for (const auto& n : roster) {
        if (!n.id) continue;
        const bool remote=OwnerOf(n.id)!=MyOwner();
        if (!n.Alive() || KnockedOut(n) || RetiredActor(n.id)) {
            if (remote) {
                if (auto decision=m_Decisions.find(n.id); decision!=m_Decisions.end()) {
                    if (decision->second.presentedOn) ended.push_back(n.id);
                    m_Decisions.erase(decision);
                }
            }
            continue;
        }
        present.insert(n.id);
        if (remote) {
            auto decision=m_Decisions.find(n.id);
            if (decision!=m_Decisions.end() && now-decision->second.updated<=kDecisionLifetime &&
                decision->second.presentedOn!=n.localInstance) {
                const auto action=decision->second.action;
                decision->second.presentedOn=n.localInstance;
                m_World.PeerDecision(n.id,action);
                if (visit!=m_PresentationVisit) return;
            }
            continue;
        }
        NpcAction action = n.action;
        const auto level = reactions.find(n.id);
        action.tension = level == reactions.end() ? 0 : level->second;
        const auto old = m_Decisions.find(n.id);
        if (!action.Active() && old == m_Decisions.end()) continue;
        const bool same = old != m_Decisions.end() && old->second.action == action;
        if (same && now - old->second.updated < 2.0) continue;
        (same ? refresh : changed).push_back({n.id, OwnerGeneration(n.id), action, n.xf});
    }
    for (auto i = m_Decisions.begin(); i != m_Decisions.end();) {
        if (OwnerOf(i->first) != MyOwner()) {
            if (now-i->second.updated>kDecisionLifetime) {
                if (i->second.presentedOn) ended.push_back(i->first);
                i=m_Decisions.erase(i);
                continue;
            }
            if (!present.contains(i->first) && i->second.presentedOn) {
                ended.push_back(i->first);
                i->second.presentedOn.reset();
            }
        } else if (!present.contains(i->first)) {
            changed.push_back({i->first, OwnerGeneration(i->first), {}, {}});
        }
        ++i;
    }
    // A native callback may unload the scene and invalidate the entire map.
    for (auto id:ended) {
        m_World.PeerDecision(id,{});
        if (visit!=m_PresentationVisit) return;
    }
    const auto boundaries=changed.size();
    changed.insert(changed.end(), refresh.begin(), refresh.end());
    for (size_t i = 0; i < changed.size() && i < MsgNpcDecisions::Limit * 4 && m_Conn->Stats().reliablePending < 96;
         i += MsgNpcDecisions::Limit) {
        MsgNpcDecisions msg {m_Epoch, static_cast<uint32_t>(static_cast<uint64_t>(now * 1000.0))};
        msg.entries.assign(changed.begin() + i, changed.begin() + std::min(changed.size(), i + MsgNpcDecisions::Limit));
        bool transition=false;
        for (size_t j=i;j<boundaries && j<i+msg.entries.size();++j) {
            const auto& d=changed[j];
            if (!StoryPerformer(d.id) && !m_LocalSpeakers.contains(d.id)) continue;
            const auto prev=m_Decisions.find(d.id);
            if (prev==m_Decisions.end() || prev->second.action.task!=d.action.task ||
                prev->second.action.object!=d.action.object) { transition=true; break; }
        }
        if (!m_Conn->SendReliable(MsgType::NpcDecisions, Encode(msg),transition)) break;
        for (const auto& d : msg.entries) {
            const auto old = m_Decisions.find(d.id);
            if ((d.action.task == NpcTask::Cover || (old != m_Decisions.end() && old->second.action.task == NpcTask::Cover)) &&
                (old == m_Decisions.end() || old->second.action != d.action))
                m_PoseSent.erase(d.id); // full skeleton at a cover transition
            if (d.action.Active()) m_Decisions[d.id] = {d.action, now, std::nullopt};
            else m_Decisions.erase(d.id);
        }
    }
}

uint32_t Session::OwnerGeneration(uint64_t id) const {
    const auto it=m_DecisionGeneration.find(id);
    return it==m_DecisionGeneration.end() ? 0u : it->second;
}

// Repair uses the current assignment at emission. A newer live handoff can
// overtake a queued key without an older repair page undoing the handoff.
void Session::SendOwnerRepair() {
    if (m_OwnerRepair.empty() || m_Conn->Stats().reliablePending>=96) return;
    const auto count=std::min(m_OwnerRepair.size(),kMaxOwnershipsPerMsg);
    MsgNpcOwners page;
    page.epoch=m_Epoch;
    page.repair=true;
    for (auto it=m_OwnerRepair.end()-count; it!=m_OwnerRepair.end(); ++it)
        page.owners.push_back({*it,OwnerOf(*it),OwnerGeneration(*it),m_StoryCast.contains(*it)});
    if (m_Conn->SendReliable(MsgType::NpcOwners,Encode(page)))
        m_OwnerRepair.resize(m_OwnerRepair.size()-count);
}

void Session::SetOwners(const std::vector<NpcOwnership>& p_Changes, bool repair) {
    const auto visit=m_PresentationVisit;
    m_LogCount.ownerChanges += static_cast<uint32_t>(p_Changes.size());

    if (!p_Changes.empty() && m_World.LogEnabled(LogLevel::Debug)) {
        size_t s_ToClient = 0;
        std::string s_Ids;

        for (const auto& s_Change : p_Changes) {
            s_ToClient += s_Change.owner == NpcOwner_Client ? 1 : 0;

            if (s_Ids.size() < 200) {
                char s_Id[24];
                std::snprintf(s_Id, sizeof(s_Id), " %llx%s", static_cast<unsigned long long>(s_Change.id), s_Change.owner == NpcOwner_Client ? ">c" : ">h");
                s_Ids += s_Id;
            }
        }

        Log(LogLevel::Debug, "npc", "%zu NPCs change hands (%zu to the client, %zu to the host):%s%s", p_Changes.size(), s_ToClient,
            p_Changes.size() - s_ToClient, s_Ids.c_str(), s_Ids.size() >= 200 ? " ..." : "");
    }

    for (const auto& s_Change : p_Changes) {
        const auto generation=OwnerGeneration(s_Change.id);
        if (s_Change.story && s_Change.generation>=generation) m_StoryCast.insert(s_Change.id);
        if (s_Change.generation<generation ||
            (s_Change.generation==generation && (repair || OwnerOf(s_Change.id)!=s_Change.owner))) continue;
        if (s_Change.generation!=generation) {
            if (!m_EarlyPoses.Empty()) {
                const bool fromGuest=m_Role==SessionRole::Client && OwnerOf(s_Change.id)==NpcOwner_Client;
                m_EarlyPoses.OnGrant(s_Change,m_Epoch,m_TickNow,RouteInbox::Lifetime,
                    fromGuest && s_Change.continuing && !repair && !m_PeerUnavailable && !RetiredActor(s_Change.id) &&
                    !InContact(s_Change.id) && s_Change.id!=m_VictimId);
            }
            if (m_Puppets.erase(s_Change.id)) m_World.ClearNpcPose(s_Change.id);
            if (visit!=m_PresentationVisit) return;
            m_HostNpcs.erase(s_Change.id);
            m_DecisionGeneration[s_Change.id]=s_Change.generation;
            m_OwnerChangedAt[s_Change.id]=m_TickNow;
            m_RouteAvailability.streams.erase(s_Change.id);
            if (s_Change.continuing) {
                if (s_Change.owner==MyOwner()) m_NextDecisionScan=m_TickNow;
                ++m_LogCount.routeContinuations;
                Log(LogLevel::Debug,"route","continued actor %016llx, owner %u generation %u",
                    static_cast<unsigned long long>(s_Change.id),unsigned(s_Change.owner),s_Change.generation);
            }
            if (s_Change.continuing && s_Change.owner==NpcOwner_Client && m_Role==SessionRole::Host &&
                !m_ParticipantRoutes.contains(s_Change.id))
                m_ContinuingRoutes[s_Change.id]=m_WorldRevision;
            else m_ContinuingRoutes.erase(s_Change.id);
            if (m_Hearing.peer.contains(s_Change.id) || m_Hearing.local.contains(s_Change.id)) {
                m_Hearing.dirty=true;
                m_NextDecisionScan=m_TickNow;
            }
            m_UnfollowingUntil.erase(s_Change.id);
            m_UnfollowCount.erase(s_Change.id);
            m_NextNpcSend=m_TickNow;
            if (s_Change.owner==NpcOwner_Host) m_ParticipantRoutes.erase(s_Change.id);
            m_NpcSent.erase(s_Change.id); // never join waypoints across owners
            m_PoseSent.erase(s_Change.id);
            if (const auto previous=m_Decisions.find(s_Change.id); previous!=m_Decisions.end()) {
                const bool displayed=previous->second.presentedOn.has_value();
                m_Decisions.erase(previous);
                if (displayed) m_World.PeerDecision(s_Change.id,{});
                if (visit!=m_PresentationVisit) return;
            }
            if (s_Change.owner!=MyOwner() || (!s_Change.continuing && !m_Hearing.local.contains(s_Change.id) && !m_LocalSpeakers.contains(s_Change.id)))
                m_World.ForgetNpcAction(s_Change.id);
            if (visit!=m_PresentationVisit) return;
        }
        m_NpcOwner[s_Change.id] = s_Change.owner;

        // A host decision also resolves two simultaneous local claims. Physical contact
        // is tracked separately and still prevents pinning the local victim.
        if (s_Change.owner != MyOwner()) {
            m_ClaimedUntil.erase(s_Change.id);
            m_ClaimToldUntil.erase(s_Change.id);
        }
        // Ours now: what the partner streamed is stale.
        if (s_Change.owner == MyOwner())
            m_Puppets.erase(s_Change.id);
        if (m_Role==SessionRole::Client && s_Change.generation!=generation) {
            auto early=m_RouteInbox.Take(s_Change,m_TickNow);
            if (early && !repair && !m_PeerUnavailable && !RetiredActor(s_Change.id) &&
                !InContact(s_Change.id) && s_Change.id!=m_VictimId) {
                // Keep the original arrival time. A delayed grant cannot
                // extend a stream's lifetime or make an old contact fresh.
                ++m_LogCount.earlyWaypoints;
                ReceiveWaypoint(early->npc,early->stamp,early->received,early->late);
                if (visit!=m_PresentationVisit) return;
            }
        }
    }

    m_ReconcileOnSample = true;
}

void Session::ReceiveResample(const MsgNpcResample& msg,double now) {
    // Network handling just marks an existing owner record. The next normal
    // sampling pass still checks roster, life, ownership and discontinuities.
    for (const auto& e:msg.entries) {
        const auto it=m_NpcSent.find(e.id);
        if (it==m_NpcSent.end() || OwnerOf(e.id)!=MyOwner() || InContact(e.id) || e.id==m_VictimId) continue;
        auto& sent=it->second;
        if (e.poseOnly) {
            const auto pose=m_PoseSent.find(e.id);
            if (pose==m_PoseSent.end() || e.segment!=sent.segment || e.generation!=OwnerGeneration(e.id) ||
                RetiredActor(e.id) || pose->second.basis.rotations.empty() ||
                pose->second.basis.stamp!=e.observedMs || now-pose->second.time>1.) continue;
            // Do not interrupt movement to repair a skeleton. The regular
            // pose pass validates the live instance and supplies its budget.
            pose->second.Request(now,m_PoseRepairBudget);
            continue;
        }
        if (sent.refresh.Request(e,OwnerGeneration(e.id),sent.segment,sent.time,now,m_RefreshBudget)) {
            m_NextNpcSend=now;
            Log(LogLevel::Debug,"route","new baseline requested for %016llx, generation %u",
                static_cast<unsigned long long>(e.id),e.generation);
        }
    }
}

bool Session::RouteInProgress(uint64_t id) const {
    // Temporary performer status belongs to one owner stream. Never add
    // these actors to the persistent mission principal set.
    if (PriorityNpc(id)) return true;
    const auto peer=m_Puppets.find(id);
    if (peer!=m_Puppets.end() && peer->second.performer) return true;
    const auto action=m_Decisions.find(id);
    return action!=m_Decisions.end() && action->second.action.task!=NpcTask::None;
}

bool Session::Streaming(uint64_t p_Id) const {
    const auto s_It = m_Puppets.find(p_Id);
    if (s_It==m_Puppets.end() || !s_It->second.hasPosition) return false;
    const bool holdRoute=(StoryPerformer(p_Id) || s_It->second.performer) && !m_LocalUnavailable && !m_PeerUnavailable &&
        m_TickNow>=m_HandoffUntil && m_TickNow-m_LastPeerFrame<1.;
    const double grace=holdRoute ? 3.0 : 0.;
    return m_TickNow-s_It->second.lastData < m_Config.puppetDataTimeout+grace;
}

// Every listed NPC that is alive and standing is a puppet exactly when the partner runs it and its
// positions are arriving. A knocked out one lies where it fell in each game. One the partner runs
// but doesn't send (not in their mission yet: pooled NPCs come in at different times) keeps its
// own AI here; made a puppet with no positions it stood frozen or slid on its last orders.
void Session::ReconcilePuppets() {
    const auto visit=m_PresentationVisit;
    for (const auto& s_Npc : Npcs()) {
        const bool eligible=s_Npc.Alive() && !KnockedOut(s_Npc) && !RetiredActor(s_Npc.id) && OwnerOf(s_Npc.id)!=MyOwner() &&
            !InContact(s_Npc.id) && !m_PeerUnavailable;
        const bool live=eligible && Streaming(s_Npc.id);
        bool deferred=Unfollowing(s_Npc.id);
        if (live && deferred) {
            const auto& stream=m_Puppets.at(s_Npc.id);
            if (RouteInProgress(s_Npc.id) || (Routing() && s_Npc.evacuationActor) ||
                (m_TickNow-stream.lastData<.5 && Distance(stream.latest,s_Npc.xf.pos)>kNpcRouteSeparation)) {
                m_UnfollowingUntil.erase(s_Npc.id);
                m_UnfollowCount.erase(s_Npc.id);
                deferred=false;
            }
        }
        const bool s_Want=live && !deferred;
        const bool s_Is = m_Puppeted.count(s_Npc.id) != 0;

        if (s_Want == s_Is)
            continue;

        if (s_Want) {
            m_Puppeted.emplace(s_Npc.id,LocalPuppet{s_Npc.localInstance,true});
            ++m_LogCount.puppetsOn;
        }
        else {
            // A native override and a missing stream require different recovery.
            if (eligible && !live) ++m_LogCount.staleReleased;
            ++m_LogCount.puppetsOff;
            const char* reason=!s_Npc.Alive() ? "dead" : KnockedOut(s_Npc) ? "knocked out" :
                InContact(s_Npc.id) ? "local contact" : m_PeerUnavailable ? "partner unavailable" :
                OwnerOf(s_Npc.id)==MyOwner() ? "ownership changed" : !live ? "owner stream stale" : "native movement override";
            Log(LogLevel::Debug,"npc","%016llx runs its own AI again: %s",static_cast<unsigned long long>(s_Npc.id),reason);
            m_Puppeted.erase(s_Npc.id);
            m_EarlyPoses.Forget(s_Npc.id);
            m_Puppets.erase(s_Npc.id);
            m_World.ClearNpcPose(s_Npc.id);
            if (visit!=m_PresentationVisit) return;
        }

        if (s_Want)
            Log(LogLevel::Debug, "npc", "%016llx is a puppet of the partner's game now", static_cast<unsigned long long>(s_Npc.id));

        m_World.SetNpcPuppet(s_Npc.id, s_Want);
        if (visit!=m_PresentationVisit) return;
    }
}

void Session::ReleasePuppets() {
    // Detach first. A native release may synchronously exit the mission,
    // re-enter this function or repopulate the same ids in a new visit.
    const auto visit=++m_PresentationVisit;
    const auto bindings=std::exchange(m_Puppeted,{});
    const auto decisions=std::exchange(m_Decisions,{});
    const auto focus=std::exchange(m_Focus,{});
    m_Puppets.clear();
    m_UnfollowingUntil.clear();
    m_UnfollowCount.clear();
    m_RefreshBudget={}; m_PoseRequestBudget={}; m_PoseRepairBudget={};
    m_RouteAvailability.streams.clear(); m_RouteInbox.Clear(); m_EarlyPoses.Clear(); m_ContinuingRoutes.clear();
    m_NextDriftSample=0.;
    m_DriftCursor=0;
    m_ReconcileOnSample=false;
    m_Hearing={}; m_HearingGate={};
    m_OwnerRepair.clear();
    m_DecisionReactions.clear();
    m_NextDecisionScan = 0;
    m_ClientChasedUntil.clear();
    m_ClaimsToResolve.clear(); m_SpeakerRequests.clear(); m_OutgoingSpeakers.clear(); m_ParticipantRoutes.clear();
    for (auto& map : m_Sightings)
        map.clear();
    m_AlertMask = 0;
    m_LastAlerts = -1.0;
    m_SentVictim = 0;
    m_EndedVictim = false;
    m_HostReactions.clear();
    m_ClientReactions.clear();
    m_AlertSend.alerts.clear();
    m_LocalSpeakers.clear();
    m_ClaimedUntil.clear();
    m_ClaimToldUntil.clear();
    m_ContactId = 0;
    m_ContactUntil = -1.0;
    m_NpcSent.clear();
    m_PoseSent.clear();
    m_HaveRemoteAvatar = false;
    m_World.SetRouteMode(false, false, false);
    if (visit!=m_PresentationVisit) return;
    for (const auto& [id,binding] : bindings) {
        m_World.ClearNpcPose(id);
        if (visit!=m_PresentationVisit) return;
        m_World.SetNpcPuppet(id, false);
        if (visit!=m_PresentationVisit) return;
    }
    for (const auto& [id,state] : decisions) {
        if (state.presentedOn) m_World.PeerDecision(id, {});
        if (visit!=m_PresentationVisit) return;
        m_World.ForgetNpcAction(id);
        if (visit!=m_PresentationVisit) return;
    }
    for (const auto& [id,state] : focus) {
        m_World.GuardFocus(MsgGuardFocus { m_Epoch, id }, false);
        if (visit!=m_PresentationVisit) return;
    }
    m_World.WatchNpcPoses({});
}

void Session::ReportSighting(uint64_t p_Id, double p_Now) {
    Transform local;
    if (!p_Id || !IsSynced() || !m_Conn || m_LocalUnavailable || m_PeerUnavailable || !m_World.GetLocalAvatar(local))
        return;
    if (m_Role == SessionRole::Host) {
        m_Sightings[0][p_Id] = { local.pos, p_Now + 3.0 };
        m_NextOwnerCheck = p_Now;
    } else {
        m_Conn->SendReliable(MsgType::GuardFocus, Encode(MsgGuardFocus { m_Epoch, p_Id, NpcOwner_Client, true, local.pos }));
    }
}

bool Session::PriorityNpc(uint64_t id) const {
    if (StoryPerformer(id)) return true;
    if (m_Focus.contains(id) || m_Hearing.local.contains(id) || m_Hearing.peer.contains(id)) return true;
    const auto action=m_Decisions.find(id);
    return action!=m_Decisions.end() && (action->second.action.tension>=c_ChasingTension ||
        action->second.action.task==NpcTask::Dialogue);
}

void Session::SetFocus(const MsgGuardFocus& f) {
    const auto prior=m_Focus.find(f.id);
    if (f.target!=MsgGuardFocus::None && (prior==m_Focus.end() || prior->second.target!=f.target)) {
        // A fresh sighting overrides an old scripted-motion timeout. Require
        // fresh position data before taking control of this actor again.
        m_UnfollowingUntil.erase(f.id);
        m_UnfollowCount.erase(f.id);
        if (!m_Puppeted.contains(f.id)) {
            m_EarlyPoses.Forget(f.id);
            auto p=m_Puppets.find(f.id);
            if (p!=m_Puppets.end() && m_TickNow-p->second.lastData>.25) m_Puppets.erase(p);
        }
        m_ReconcileOnSample=true;
        m_NextNpcSend=m_TickNow;
    }
    if (f.target == MsgGuardFocus::None)
        m_Focus.erase(f.id);
    else
        m_Focus[f.id] = f;
    m_World.GuardFocus(f, f.target != MsgGuardFocus::None && f.target != MyOwner());
    Log(LogLevel::Info, "focus", "%016llx target=%s lastSeen=%s", static_cast<unsigned long long>(f.id),
        f.target == MsgGuardFocus::None ? "none" : f.target == NpcOwner_Host ? "host" : "client", f.seen ? "known" : "unknown");
}

void Session::DecideFocus(uint64_t id, uint8_t target, double now) {
    auto old = m_Focus.find(id);
    if (old == m_Focus.end() && target == MsgGuardFocus::None)
        return;
    MsgGuardFocus f { m_Epoch, id, target };
    if (target != MsgGuardFocus::None) {
        const auto& map = m_Sightings[target];
        if (const auto it = map.find(id); it != map.end() && it->second.until > now) {
            f.seen = true;
            f.lastSeen = it->second.pos;
        } else if (old != m_Focus.end() && old->second.target == target)
            return; // keep the last sighting but never track a hidden player
    }
    if (old != m_Focus.end() && old->second.target == target && old->second.seen == f.seen &&
        Distance(old->second.lastSeen, f.lastSeen) < 0.05f)
        return;
    if (m_Conn->SendReliable(MsgType::GuardFocus, Encode(f)))
        SetFocus(f);
}

// An actor may unload on its owner while the scene and both players are
// still live. The observer retains the usual short-gap interpolation lease.
// After that, only a roster disagreement confirmed on BOTH PCs can hand
// the route to the remaining live binding. Packet loss alone is insufficient.
void Session::CheckRouteAvailability(const std::vector<NpcState>& roster,double now,
                                     std::vector<NpcOwnership>& changes) {
    auto& records=m_RouteAvailability.streams;
    if (records.empty() || !m_Conn || !m_HaveRemoteAvatar || m_Config.localTestPartner ||
        m_PeerUnavailable || m_LocalUnavailable || m_PeerIncapacitated ||
        now<m_HandoffUntil || now-m_LastPeerFrame>=.85) return;
    const bool host=m_Role==SessionRole::Host;
    using Binding=RouteAvailability::Binding;
    const double idle=m_Config.puppetDataTimeout+3.;
    bool stale=false;
    for (auto& [id,rec]:records) {
        rec.local=Binding::Missing;
        rec.transferring=false;
        stale|=now-rec.last>=rec.Grace(idle);
    }
    if (!stale) return;
    for (const auto& actor:roster) {
        const auto it=records.find(actor.id);
        if (it==records.end()) continue;
        auto& binding=it->second.local;
        binding=binding==Binding::Missing && actor.Alive() && !KnockedOut(actor) &&
            !(actor.evacuationActor && Routing()) ? Binding::Live : Binding::Blocked;
    }
    std::vector<std::pair<double,uint64_t>> due;
    for (auto it=records.begin();it!=records.end();) {
        const auto id=it->first;
        auto& rec=it->second;
        if (now-rec.last<rec.Grace(idle)) { ++it; continue; }
        if (RetiredActor(id) || rec.generation!=OwnerGeneration(id) ||
            rec.local==Binding::Blocked || now-rec.last>120.) {
            it=records.erase(it);
            continue;
        }
        ++it;
        const bool guestOwns=OwnerOf(id)==NpcOwner_Client;
        if (!RouteAvailability::Agrees(rec,host,guestOwns) || InContact(id) || id==m_VictimId ||
            m_SpeakerRequests.contains(id) || m_ClaimsToResolve.contains(id)) continue;
        if (host) {
            if (rec.offerUntil<=now || rec.guestPresent==guestOwns) continue;
            const auto claim=m_ClientChasedUntil.find(id);
            if (claim!=m_ClientChasedUntil.end() && claim->second>now) continue;
            changes.push_back({id,guestOwns?NpcOwner_Host:NpcOwner_Client,0,false,true});
            rec.transferring=true;
        } else if (now>=rec.nextReport) due.emplace_back(rec.nextReport,id);
    }
    if (due.empty()) return;
    // Oldest deadline first. Two missing rosters can otherwise monopolize
    // the first page indefinitely when many performers stream out at once.
    // Bound a burst to four pages, one under congestion. Entries on
    // different pages carry independent generation and sample evidence.
    const size_t limit=MsgRouteAvailability::Limit*(m_Congested ? 1u : 4u);
    if (due.size()>limit) {
        std::nth_element(due.begin(),due.begin()+limit,due.end());
        due.resize(limit);
    }
    MsgRouteAvailability report;
    report.epoch=m_Epoch;
    report.entries.reserve(std::min(due.size(),MsgRouteAvailability::Limit));
    for (size_t i=0;i<due.size();++i) {
        const auto id=due[i].second;
        auto& rec=records.at(id);
        report.entries.push_back({id,rec.generation,rec.sampleMs,rec.local==Binding::Live});
        rec.nextReport=now+(now-rec.last<rec.Grace(idle)+4. ? .65 : 2.);
        if (report.entries.size()==MsgRouteAvailability::Limit || i+1==due.size()) {
            if (m_Conn->SendUnreliable(MsgType::RouteAvailability,Encode(report)))
                m_LogCount.rosterReports+=static_cast<uint32_t>(report.entries.size());
            report.entries.clear();
        }
    }
}

// The native start and remote decision can arrive in either order. Wake
// the ordinary owner pass once per action boundary. Coalesce simultaneous
// actors and cap this additional work at ten roster scans per second.
void Session::WakeScreenplay(const NpcState& actor,DecisionState& decision) {
    if (actor.localStart.revision==decision.checkedStart ||
        (decision.action.task!=NpcTask::Approach && decision.action.task!=NpcTask::Acting)) return;
    decision.checkedStart=actor.localStart.revision;
    m_NextOwnerCheck=std::min(m_NextOwnerCheck,std::max(m_TickNow,m_NextScriptWake));
}

// Only a live, host-observed action can replace the guest's earlier walk.
// Do not use a selection of animation/style, a generic performer flag, a
// restored device or an old child from a previous visit as a destination.
bool Session::LaterScreenplay(const NpcState& actor,uint32_t admitted) const {
    const auto& start=actor.localStart;
    if (m_Role!=SessionRole::Host || !actor.screenplayPerformer || !start.group || !start.visit ||
        start.revision<=admitted || start.revision<=start.visit || OwnerOf(actor.id)!=NpcOwner_Client) return false;
    const auto phase=m_Devices.find(start.group);
    if (phase==m_Devices.end() || phase->second.epoch!=m_Epoch || phase->second.revision!=start.revision ||
        phase->second.kind!=DeviceKind::StoryRoute || !phase->second.second) return false;
    const auto remote=m_Decisions.find(actor.id);
    // Do not cut off a line or grab control before the new owner has
    // produced its first decision. A real approach or act may run forever.
    if (remote==m_Decisions.end() || m_TickNow-remote->second.updated>kDecisionLifetime ||
        (remote->second.action.task!=NpcTask::Approach && remote->second.action.task!=NpcTask::Acting)) return false;
    return ActiveRouteRevision(phase->second.second)==start.visit;
}

void Session::UpdateSharedNpcs(double p_Now) {
    const auto visit=m_PresentationVisit;
    if (!IsSynced())
        return;

    if (!m_OutgoingSpeakers.empty()) FlushSpeakers(p_Now);
    if (visit!=m_PresentationVisit) return;
    // Host: who runs what. An NPC goes to the client once the client is clearly nearer (some
    // slack, so NPCs don't flip back and forth) and comes back once it is only a little nearer, so
    // players standing together leave everything with the host. An alert NPC stays with the game
    // it is alert in (its search or fight goes on there), and a body with the game it fell in.
    if (p_Now >= m_NextOwnerCheck) {
        m_NextOwnerCheck = p_Now + m_Config.ownerCheckInterval;
        m_NextScriptWake=p_Now+.10;
        Transform s_Local;

        std::vector<NpcOwnership> s_Changes;
        if (m_Role==SessionRole::Client && !m_RouteAvailability.streams.empty()) {
            const auto& roster=Npcs();
            if (visit!=m_PresentationVisit) return;
            CheckRouteAvailability(roster,p_Now,s_Changes);
        }
        if (m_Role == SessionRole::Host && m_HaveRemoteAvatar && (m_World.GetLocalAvatar(s_Local) || m_LocalUnavailable)) {
            if (visit!=m_PresentationVisit) return;
            const auto& s_Npcs = Npcs();
            if (visit!=m_PresentationVisit) return;
            CheckRouteAvailability(s_Npcs,p_Now,s_Changes);
            const auto transfers=s_Changes.size();
            for (auto& map : m_Sightings)
                std::erase_if(map, [&](const auto& p) { return p.second.until <= p_Now; });
            std::unordered_set<uint64_t> s_ActiveFocus;
            std::erase_if(m_SpeakerRequests,[&](const auto& e){
                return e.second.until<=p_Now || RetiredActor(e.first) || e.second.generation!=OwnerGeneration(e.first);
            });
            std::erase_if(m_ParticipantRoutes,[&](const auto& e){
                return e.second.until<=p_Now || RetiredActor(e.first) || m_PeerUnavailable || m_PeerIncapacitated;
            });

            for (const auto& s_Npc : s_Npcs) {
                if (m_Config.localTestPartner) continue;
                if (transfers) {
                    const auto track=m_RouteAvailability.streams.find(s_Npc.id);
                    if (track!=m_RouteAvailability.streams.end() && track->second.transferring) continue;
                }
                const bool liveSpeaker=s_Npc.Alive() && !KnockedOut(s_Npc) && !RetiredActor(s_Npc.id);
                if (!m_SpeakerRequests.empty()) {
                    auto req=m_SpeakerRequests.find(s_Npc.id);
                    if (req!=m_SpeakerRequests.end()) {
                        const auto sent=m_NpcSent.find(s_Npc.id);
                        const bool same=OwnerOf(s_Npc.id)==NpcOwner_Client ||
                            (sent!=m_NpcSent.end() && sent->second.instance==s_Npc.localInstance &&
                             req->second.Matches(OwnerGeneration(s_Npc.id),sent->second.firstInstanceMs,
                                static_cast<uint32_t>(static_cast<uint64_t>(sent->second.time*1000.))));
                        if (same && liveSpeaker && !m_PeerUnavailable && !m_PeerIncapacitated &&
                            !(s_Npc.evacuationActor && Routing())) {
                            if (m_StoryCast.size()<4096) m_StoryCast.insert(s_Npc.id);
                            m_ClaimsToResolve.insert(s_Npc.id);
                            auto& lease=m_ParticipantRoutes[s_Npc.id];
                            if (lease.instance!=s_Npc.localInstance) lease={s_Npc.localInstance,0};
                            lease.until=std::max(lease.until,req->second.until);
                            lease.admittedRevision=m_WorldRevision;
                        } else if (OwnerOf(s_Npc.id)==NpcOwner_Host)
                            s_Changes.push_back({s_Npc.id,NpcOwner_Host});
                        m_SpeakerRequests.erase(req);
                    }
                }
                if (!liveSpeaker) {
                    m_ParticipantRoutes.erase(s_Npc.id);
                    m_ContinuingRoutes.erase(s_Npc.id);
                    continue;
                }
                bool participant=false;
                uint32_t admitted=0;
                if (auto handoff=m_ContinuingRoutes.find(s_Npc.id);handoff!=m_ContinuingRoutes.end()) {
                    admitted=handoff->second;
                    const auto remote=m_Puppets.find(s_Npc.id);
                    const auto decision=m_Decisions.find(s_Npc.id);
                    const auto task=decision==m_Decisions.end()?NpcTask::None:decision->second.action.task;
                    const bool running=task==NpcTask::Dialogue || task==NpcTask::Approach || task==NpcTask::Acting;
                    const auto changed=m_OwnerChangedAt.find(s_Npc.id);
                    const bool starting=changed!=m_OwnerChangedAt.end() && p_Now-changed->second<1.25;
                    participant=!(s_Npc.evacuationActor && Routing()) &&
                        (starting || (Streaming(s_Npc.id) && (running || remote->second.performer)));
                    if (!participant) m_ContinuingRoutes.erase(s_Npc.id);
                }
                if (auto route=m_ParticipantRoutes.find(s_Npc.id); route!=m_ParticipantRoutes.end()) {
                    if (route->second.instance!=s_Npc.localInstance || (s_Npc.evacuationActor && Routing()))
                        m_ParticipantRoutes.erase(route);
                    else {
                        participant=true;
                        admitted=std::max(admitted,route->second.admittedRevision);
                        if (OwnerOf(s_Npc.id)==NpcOwner_Client && Streaming(s_Npc.id)) {
                            const auto d=m_Decisions.find(s_Npc.id);
                            if (d!=m_Decisions.end() && p_Now-d->second.updated<=kDecisionLifetime)
                                route->second.Observe(d->second.action.task,p_Now);
                        }
                    }
                }

                if (m_LocalUnavailable || m_PeerUnavailable) {
                    const uint8_t live=m_PeerUnavailable ? NpcOwner_Host : NpcOwner_Client;
                    if (live!=OwnerOf(s_Npc.id)) s_Changes.push_back({s_Npc.id,live});
                    continue;
                }

                const auto s_Level = [&](const auto& p_Map) -> uint8_t {
                    const auto s_It = p_Map.find(s_Npc.id);
                    return s_It != p_Map.end() && s_It->second.until > p_Now ? s_It->second.level : 0;
                };
                // The host resolves simultaneous reactions once. Keep the current
                // owner on ties. No transfer from proximity to an audio source.
                const auto heard=[&](const auto& evidence)->uint8_t {
                    const auto it=evidence.find(s_Npc.id);
                    return it==evidence.end() ? 0 : it->second.event.level;
                };
                const auto s_Host=std::max(s_Level(m_HostReactions),heard(m_Hearing.local));
                const auto s_Client=std::max(s_Level(m_ClientReactions),heard(m_Hearing.peer));
                const bool sawHost = m_Sightings[0].contains(s_Npc.id);
                const bool sawClient = m_Sightings[1].contains(s_Npc.id);
                const auto s_Claim = m_ClientChasedUntil.find(s_Npc.id);
                const bool advance=participant && LaterScreenplay(s_Npc,admitted);
                const bool s_ClientClaim = (participant && !advance) ||
                    (s_Claim != m_ClientChasedUntil.end() && s_Claim->second > p_Now);
                const bool s_HostContact = s_Npc.id == m_ContactId && m_LastTick < m_ContactUntil;
                const bool s_ClientContact = s_Npc.id == m_VictimId && (m_VictimFlags & NpcFlag_Alive) &&
                    !(m_VictimFlags & NpcFlag_Pacified);
                // Do not restart a running evacuation path because the players
                // moved past each other or the two simulations report different
                // panic levels. Identified pursuits and direct contact still win.
                if ((s_Npc.screenplayPerformer || Routing()) && !s_HostContact && !s_ClientContact && !sawHost && !sawClient &&
                    !Claimed(s_Npc.id) && !s_ClientClaim && !m_ClaimsToResolve.contains(s_Npc.id) &&
                    std::max(s_Host, s_Client) < c_ChasingTension) {
                    // The host drives the placed performer while its native screenplay runs.
                    // An evacuation can independently claim its VIP, entourage and crowd.
                    if ((s_Npc.screenplayPerformer || s_Npc.evacuationActor) && OwnerOf(s_Npc.id) != NpcOwner_Host) {
                        // Keep the host's actual activity through the transfer.
                        // SetOwners retires the old lease only after reliable enqueue.
                        s_Changes.push_back({s_Npc.id, NpcOwner_Host,0,false,advance});
                        if (advance)
                            Log(LogLevel::Debug,"screenplay","resume actor=%016llx admitted=%u visit=%u revision=%u",
                                static_cast<unsigned long long>(s_Npc.id),admitted,s_Npc.localStart.visit,s_Npc.localStart.revision);
                    }
                    continue;
                }
                if (m_StoryCast.contains(s_Npc.id) && !s_HostContact && !s_ClientContact &&
                    !sawHost && !sawClient && !Claimed(s_Npc.id) && !s_ClientClaim &&
                    std::max(s_Host,s_Client)<c_ChasingTension) continue;
                // Physical interactions take priority. For simultaneous reactions retain the
                // current stream on a tie. A stronger reaction can override the distance hold.
                if (s_HostContact || s_ClientContact || sawHost || sawClient || s_Host || s_Client || Claimed(s_Npc.id) || s_ClientClaim) {
                    uint8_t s_Winner = OwnerOf(s_Npc.id);
                    if (s_HostContact || s_ClientContact)
                        s_Winner = s_HostContact ? NpcOwner_Host : NpcOwner_Client;
                    else if (sawHost != sawClient && std::max(s_Host, s_Client) < c_ChasingTension)
                        s_Winner = sawHost ? NpcOwner_Host : NpcOwner_Client;
                    else if (s_Host != s_Client)
                        s_Winner = s_Host > s_Client ? NpcOwner_Host : NpcOwner_Client;
                    else if (!s_Host && Claimed(s_Npc.id) != s_ClientClaim)
                        s_Winner = s_ClientClaim ? NpcOwner_Client : NpcOwner_Host;

                    // A noise, a generic search or a claim does not identify a suspect.
                    if (s_Winner == NpcOwner_Host ? (sawHost || s_Host >= c_ChasingTension) : (sawClient || s_Client >= c_ChasingTension)) {
                        s_ActiveFocus.insert(s_Npc.id);
                        DecideFocus(s_Npc.id, s_Winner, p_Now);
                        if (visit!=m_PresentationVisit) return;
                    }
                    // A refused client claim needs a reliable reply even if the owner didn't change.
                    if (s_Winner != OwnerOf(s_Npc.id) || (s_Winner == NpcOwner_Host && m_ClaimsToResolve.contains(s_Npc.id))) {
                        // A short line may already have turned into a walk by
                        // the time its grant arrives. Keep the participant's
                        // own action on that PC, just as on a roster handoff.
                        const bool keep=s_Winner==NpcOwner_Client && m_ParticipantRoutes.contains(s_Npc.id) &&
                            !s_ClientContact && !sawClient && s_Client<c_ChasingTension;
                        s_Changes.push_back({s_Npc.id,s_Winner,0,false,keep});
                    }
                    if (s_Winner == NpcOwner_Host && s_ClientClaim && !s_ClientContact) {
                        m_ClientChasedUntil.erase(s_Npc.id);
                        m_ParticipantRoutes.erase(s_Npc.id);
                    }
                    continue;
                }

                // A mission principal keeps one simulation through scripted walks.
                // Direct interaction and legitimate dialogue claims above still
                // transfer control. Walking towards the actor cannot steal it.
                if (m_StoryCast.contains(s_Npc.id)) continue;
                // Do not restart an observed action because players crossed paths.
                // Physical interactions, sightings and evacuation still take precedence.
                if (m_Decisions.contains(s_Npc.id) ||
                    (OwnerOf(s_Npc.id)==NpcOwner_Host && s_Npc.action.task==NpcTask::Dialogue) ||
                    s_Npc.tension >= m_Config.ownerBusyTension)
                    continue;

                // Changed hands a moment ago: it stays put a while (see ownerHoldTime).
                if (const auto s_It = m_OwnerChangedAt.find(s_Npc.id);
                    s_It != m_OwnerChangedAt.end() && p_Now - s_It->second < m_Config.ownerHoldTime)
                    continue;

                const uint8_t s_Owner = OwnerOf(s_Npc.id);
                // Only proximity transfers depend on agreement. Direct contact,
                // sightings, active tasks and survivor control take precedence.
                auto root=s_Npc.xf.pos;
                if (s_Owner==NpcOwner_Client) {
                    const auto remote=m_Puppets.find(s_Npc.id);
                    if (remote!=m_Puppets.end() && Streaming(s_Npc.id)) {
                        const auto& stream=remote->second;
                        const auto expected=stream.hasPlaced ? stream.placed.pos : stream.latest;
                        if (Distance(root,expected)>3.f) continue;
                        root=stream.latest;
                    }
                } else {
                    const auto sent=m_NpcSent.find(s_Npc.id);
                    if (sent!=m_NpcSent.end() && sent->second.instance==s_Npc.localInstance &&
                        sent->second.refresh.AwaitingConvergence(p_Now)) continue;
                }
                const float s_ToHost = Distance(s_Local.pos,root);
                const float s_ToClient = Distance(m_RemoteAvatarLast.pos,root);

                // The host leads (see ownerHostKeepRange): the client only runs what is near its own
                // 47 and away from the host's, and nearer the client by a margin.
                const bool s_HostKeeps = s_ToHost <= m_Config.ownerHostKeepRange;

                if (s_Owner == NpcOwner_Host && !s_HostKeeps && s_ToClient <= m_Config.ownerClaimRange &&
                    s_ToClient + m_Config.ownerHysteresis < s_ToHost)
                    s_Changes.push_back({ s_Npc.id, NpcOwner_Client });
                else if (s_Owner == NpcOwner_Client && (s_ToClient > m_Config.ownerReleaseRange || s_ToHost <= m_Config.ownerHostTakeRange))
                    s_Changes.push_back({ s_Npc.id, NpcOwner_Host });
            }

            {
                float s_Nearest = 1e9f;
                size_t s_Alert = 0;
                Vec3 s_Spot {};
                float s_SpotFrom = 1e9f;
                for (const auto& s_Npc : s_Npcs) {
                    s_Nearest = std::min(s_Nearest, Distance(m_RemoteAvatarLast.pos, s_Npc.xf.pos));
                    s_Alert += s_Npc.tension >= 4 ? 1 : 0;

                    // A calm NPC some way from our player, past ownerHostKeepRange (where a partner
                    // standing there would take it and those around it over): for the in-game test.
                    const float s_Want = m_Config.ownerHostKeepRange + 15.f;

                    if (const float s_D = Distance(s_Local.pos, s_Npc.xf.pos); s_Npc.Alive() && !RetiredActor(s_Npc.id) && s_Npc.tension < 4 && s_D > m_Config.ownerHostKeepRange + 5.f &&
                        std::abs(s_D - s_Want) < std::abs(s_SpotFrom - s_Want)) {
                        s_Spot = s_Npc.xf.pos;
                        s_SpotFrom = s_D;
                    }
                }
                char s_Text[220];
                std::snprintf(s_Text, sizeof(s_Text), "%zu npcs, %zu alert, nearest to partner %.1f m, partner at %.1f %.1f %.1f, %zu changes, spot %.1f %.1f %.1f",
                    s_Npcs.size(), s_Alert, s_Nearest, m_RemoteAvatarLast.pos.x, m_RemoteAvatarLast.pos.y, m_RemoteAvatarLast.pos.z,
                    s_Changes.size(), s_Spot.x, s_Spot.y, s_Spot.z);
                m_OwnerCheck = s_Text;
            }

            bool sentAll = true;
            for (size_t i = 0; i < s_Changes.size(); i += kMaxOwnershipsPerMsg) {
                MsgNpcOwners s_Msg;
                s_Msg.epoch = m_Epoch;
                s_Msg.owners.assign(s_Changes.begin() + i, s_Changes.begin() + std::min(s_Changes.size(), i + kMaxOwnershipsPerMsg));
                for (auto& owner : s_Msg.owners) {
                    owner.generation=OwnerGeneration(owner.id)+(OwnerOf(owner.id)!=owner.owner);
                    owner.story=m_StoryCast.contains(owner.id);
                }
                const bool continuing=std::any_of(s_Msg.owners.begin(),s_Msg.owners.end(),
                    [](const auto& change){ return change.continuing; });
                if (m_Conn->Stats().reliablePending>=96 || !m_Conn->SendReliable(MsgType::NpcOwners,Encode(s_Msg),continuing)) {
                    sentAll = false;
                    break;
                }
                SetOwners(s_Msg.owners);
                if (visit!=m_PresentationVisit) return;
                for (const auto& owner : s_Msg.owners) m_ClaimsToResolve.erase(owner.id);
            }

            for (auto it = m_Focus.begin(); it != m_Focus.end();) {
                const uint64_t id = (it++)->first;
                if (!s_ActiveFocus.contains(id))
                    DecideFocus(id, MsgGuardFocus::None, p_Now);
                if (visit!=m_PresentationVisit) return;
            }
            if (sentAll) m_ClaimsToResolve.clear();
        }
        if (visit!=m_PresentationVisit) return;
        m_ReconcileOnSample=true; // NPCs that appeared or died since
    }

    // Ownership packets and the first movement sample can arrive in
    // either order. Bind after packet processing, before rendering this frame.
    if (m_ReconcileOnSample) {
        m_ReconcileOnSample=false;
        ReconcilePuppets();
        if (visit!=m_PresentationVisit) return;
    }

    // The NPCs we run, to the partner: those that moved, and every one now and then. Those far
    // from the partner (who only sees them from afar) a quarter as often.
    if (p_Now >= m_NextNpcSend) {
        m_NextNpcSend = std::max(m_NextNpcSend + m_Config.npcInterval * RateScale(), p_Now);

        MsgNpcSnapshot s_Snapshot;
        s_Snapshot.epoch = m_Epoch;
        s_Snapshot.tick = ++m_NpcTick;
        s_Snapshot.timeMs = static_cast<uint32_t>(static_cast<uint64_t>(p_Now * 1000.0));

        const auto s_SendChunk = [&] {
            if (!s_Snapshot.npcs.empty()) {
                m_Conn->SendUnreliable(MsgType::NpcSnapshot, Encode(s_Snapshot));
                ++m_LogCount.snapshotsOut;
                m_LogCount.npcsOut += static_cast<uint32_t>(s_Snapshot.npcs.size());
            }

            s_Snapshot.npcs.clear();
        };

        const bool watchingUs=m_PeerIncapacitated && !m_PeerDown && !m_LocalUnavailable && p_Now-m_LastLiveAt<.5;
        const auto viewCenter=watchingUs ? m_LastLiveAvatar.pos : m_RemoteAvatarLast.pos;
        const auto& roster=Npcs();
        if (visit!=m_PresentationVisit) return;
        for (const auto& s_Npc : roster) {
            if (!s_Npc.Alive() || KnockedOut(s_Npc) || RetiredActor(s_Npc.id) || OwnerOf(s_Npc.id) != MyOwner())
                continue;

            auto s_Sent = m_NpcSent.find(s_Npc.id);
            const auto change=m_OwnerChangedAt.find(s_Npc.id);
            const bool nearHandoff=(p_Now<m_HandoffUntil || m_PeerUnavailable) &&
                Distance(s_Npc.xf.pos,viewCenter)<35.f;
            const bool handoff=(change!=m_OwnerChangedAt.end() && p_Now-change->second<.65) ||
                (p_Now<m_HandoffUntil && nearHandoff);
            const bool priority=PriorityNpc(s_Npc.id);
            const auto observed=m_PoseSent.find(s_Npc.id);
            const bool animated=observed!=m_PoseSent.end() && p_Now-observed->second.observed<.30;
            // Near a stop or reversal a missed movement packet can leave a
            // fresh skeleton attached to an old position. Send a current
            // transform even at low speed. Never predict a position from bones.
            const bool recoverMotion=animated && !m_Congested && m_Conn->Lossy() &&
                Distance(viewCenter,s_Npc.xf.pos)<m_Config.npcPoseNear;
            const double refresh=handoff ? .12 : priority ? (m_Congested?.30:.16) :
                nearHandoff ? (watchingUs ? .45 : .65) : recoverMotion ? .20 :
                animated && !m_Congested ? .36 : c_NpcRefreshInterval;
            // Do not inherit the previous binding's recovery lease.
            auto recovery=s_Sent==m_NpcSent.end() || s_Sent->second.instance!=s_Npc.localInstance
                ? NpcRefresh{} : s_Sent->second.refresh;
            const bool requested=recovery.Pending(p_Now) && !InContact(s_Npc.id) && s_Npc.id!=m_VictimId;
            const auto script=s_Npc.localStart.revision;
            const bool firstScript=script && (s_Sent==m_NpcSent.end() || s_Sent->second.scriptRevision!=script ||
                s_Sent->second.instance!=s_Npc.localInstance);
            // The grant may have arrived in a backup packet without its
            // original position. Repeat a stationary story actor once at
            // the next sample, only across a recent handoff on a lossy link.
            const bool repeat=handoff && !m_Congested && change!=m_OwnerChangedAt.end() &&
                p_Now-change->second<.18 && s_Sent!=m_NpcSent.end() && s_Sent->second.time==change->second &&
                StoryPerformer(s_Npc.id) && m_Conn->Lossy();
            const bool s_RefreshDue = repeat || firstScript || requested || s_Sent == m_NpcSent.end() || s_Sent->second.priority!=priority ||
                s_Sent->second.performer!=s_Npc.screenplayPerformer ||
                p_Now - s_Sent->second.time >= (p_Now<recovery.boostUntil ? .14 : refresh);

            uint8_t segment = s_Sent == m_NpcSent.end() ? 0 : s_Sent->second.segment;
            bool discontinuity = false;
            if (s_Sent!=m_NpcSent.end() && s_Sent->second.instance!=s_Npc.localInstance) {
                // A re-streamed rig is a discontinuity even when its root
                // and bone count match the previous actor exactly.
                ++segment;
                discontinuity=true;
                m_PoseSent.erase(s_Npc.id);
            } else if (s_Sent != m_NpcSent.end()) {
                auto& prior = s_Sent->second;
                const float dt = static_cast<float>(std::clamp(p_Now - prior.time, .05, .4));
                const auto delta = s_Npc.xf.pos - prior.xf.pos;
                if (Distance(s_Npc.xf.pos,prior.xf.pos) > 1.1f + 11.f*dt || std::fabs(delta.z) > .8f + 4.f*dt) {
                    if (!prior.checking || Distance(prior.candidate,s_Npc.xf.pos) > 1.8f) {
                        prior.checking = true;
                        prior.candidate = s_Npc.xf.pos;
                        continue;
                    }
                    ++segment;
                    discontinuity = true;
                    m_PoseSent.erase(s_Npc.id);
                }
                prior.checking = false;
            }
            if (requested) {
                // Invalidate position and pose together. Old skeleton deltas
                // cannot cross this boundary even if the first packet is lost.
                if (!discontinuity) ++segment;
                discontinuity=true;
                recovery.Sent(p_Now);
                m_PoseSent.erase(s_Npc.id);
            }
            const bool story=m_StoryCast.contains(s_Npc.id);
            const bool route = story || s_Npc.screenplayPerformer || Routing() || m_Decisions.contains(s_Npc.id);
            const bool moved = s_Sent != m_NpcSent.end() &&
                (Distance(s_Sent->second.xf.pos, s_Npc.xf.pos) >= (recoverMotion ? c_NpcMoveThreshold*.5f : c_NpcMoveThreshold) ||
                 AngleBetween(s_Sent->second.xf.rot, s_Npc.xf.rot) >= c_NpcTurnThreshold);
            // Repeat the final waypoint once so the actor stops at the actual destination.
            if (!discontinuity && !s_RefreshDue && !moved && !s_Sent->second.movingOnRoute)
                continue;

            const uint32_t stride = !route || m_Congested ? 4u : 2u;
            if (!priority && !handoff && !discontinuity && !s_RefreshDue && moved && m_HaveRemoteAvatar && Distance(viewCenter, s_Npc.xf.pos) > m_Config.npcFarRange &&
                (m_NpcTick + static_cast<uint32_t>(s_Npc.id)) % stride != 0)
                continue;

            auto& sample = s_Snapshot.npcs.emplace_back(s_Npc);
            sample.storyPrincipal=story;
            sample.generation = OwnerGeneration(s_Npc.id);
            sample.segment = segment;
            sample.poseObserved=animated;
            if (!discontinuity && route && !m_Congested && !s_RefreshDue) {
                const auto gap = s_Snapshot.timeMs - static_cast<uint32_t>(static_cast<uint64_t>(s_Sent->second.time * 1000.0));
                if (gap && gap <= 255) {
                    sample.routeGapMs = static_cast<uint8_t>(gap);
                    sample.routePrevious = s_Sent->second.xf;
                }
            }
            const auto firstInstanceMs=s_Sent==m_NpcSent.end() || s_Sent->second.instance!=s_Npc.localInstance ?
                s_Snapshot.timeMs : s_Sent->second.firstInstanceMs;
            auto& sent=m_NpcSent[s_Npc.id];
            sent = { s_Npc.xf, p_Now, discontinuity || ((route || priority || (animated && !m_Congested)) && moved), segment };
            sent.priority=priority;
            sent.performer=s_Npc.screenplayPerformer;
            sent.instance=s_Npc.localInstance;
            sent.firstInstanceMs=firstInstanceMs;
            sent.scriptRevision=script;
            if (firstScript && m_World.LogEnabled(LogLevel::Debug)) {
                const auto preset=m_Devices.find(ActorVariationKey(s_Npc.id));
                const auto writer=preset!=m_Devices.end() && preset->second.kind==DeviceKind::ActorVariation &&
                    preset->second.active ? preset->second.first : 0;
                Log(LogLevel::Debug,"screenplay","sample actor=%016llx group=%016llx visit=%u revision=%u generation=%u preset=%016llx",
                    static_cast<unsigned long long>(s_Npc.id),static_cast<unsigned long long>(s_Npc.localStart.group),
                    s_Npc.localStart.visit,script,sample.generation,static_cast<unsigned long long>(writer));
            }
            m_RouteAvailability.Sample(s_Npc.id,sample.generation,s_Snapshot.timeMs,p_Now,
                story || sample.screenplayPerformer,sample.xf.pos,sample.segment);
            sent.refresh=recovery;

            if (s_Snapshot.npcs.size() == kMaxNpcsPerSnapshot)
                s_SendChunk();
        }

        s_SendChunk();
    }

    // Skeleton poses of the NPCs we run that are near the partner, so they animate there too.
    // Without one a puppet walks on its own legs (the orders it had when it became a puppet):
    // standing still while placed along a path it slid, walking while held in place it walked on
    // the spot ("moonwalking"). So every NPC near the partner gets them: the nearest few every
    // round, those further every other or third, and only the bones that changed (a whole pose
    // every couple of seconds). One a little past the edge stays in a while, so an NPC there
    // doesn't flick between its pose and its own legs.
    if (m_HaveRemoteAvatar && PoseRoundDue(p_Now,m_Config.npcPoseInterval*RateScale(),m_NextNpcPoseSend)) {
        ++m_PoseRound;
        std::vector<std::pair<float, uint64_t>> s_Near;
        const std::unordered_set<uint64_t> s_Before(m_PoseIds.begin(), m_PoseIds.end());
        // The other screen now follows our camera, not its abandoned avatar.
        Transform viewer;
        const Vec3 viewOrigin=(m_PeerIncapacitated && !m_PeerDown && !m_LocalUnavailable &&
            m_World.GetLocalAvatar(viewer)) ? viewer.pos : m_RemoteAvatarLast.pos;
        if (visit!=m_PresentationVisit) return;

        const auto& roster=Npcs();
        if (visit!=m_PresentationVisit) return;
        for (const auto& s_Npc : roster) {
            if (!s_Npc.Alive() || KnockedOut(s_Npc) || RetiredActor(s_Npc.id) || OwnerOf(s_Npc.id) != MyOwner())
                continue;

            // A replacement rig must first publish its movement segment.
            const auto sent=m_NpcSent.find(s_Npc.id);
            if (sent==m_NpcSent.end() || sent->second.instance!=s_Npc.localInstance || sent->second.checking) continue;
            const bool s_Had = s_Before.count(s_Npc.id) != 0;
            const float s_D = Distance(viewOrigin, s_Npc.xf.pos);

            const auto decision = m_Decisions.find(s_Npc.id);
            const bool speaker=decision!=m_Decisions.end() && decision->second.action.task==NpcTask::Dialogue;
            const bool story=(s_Npc.storyPrincipal || s_Npc.screenplayPerformer) && s_D<115.f;
            if (story || (speaker && s_D<85.f) || s_D < m_Config.npcPoseRange + (s_Had ? 5.f : 0.f)) {
                const bool cover = decision != m_Decisions.end() &&
                    (decision->second.action.task == NpcTask::Cover || decision->second.action.task == NpcTask::Dialogue);
                // Even when a plane gives no actor link, prioritise actual
                // combat posture. Do not invent a cover key in this case.
                const bool combat = decision != m_Decisions.end() && decision->second.action.tension == 8;
                const float score = s_Had ? std::max(0.f, s_D - 3.f) : s_D;
                s_Near.emplace_back(story ? -6.f+score/120.f : speaker ? -4.f + score/100.f : cover ? -2.f + score / (m_Config.npcPoseRange + 5.f) :
                    combat ? score * 0.3f : score, s_Npc.id);
            }
        }

        std::sort(s_Near.begin(), s_Near.end());
        const size_t s_Max = m_Congested ? std::max<size_t>(4, m_Config.npcPoseMax / 3) : m_Config.npcPoseMax;

        if (s_Near.size() > s_Max)
            s_Near.resize(s_Max);

        m_PoseIds.clear();

        for (const auto& [s_D, s_Id] : s_Near)
            m_PoseIds.push_back(s_Id);

        m_World.WatchNpcPoses(m_PoseIds);
        if (visit!=m_PresentationVisit) return;
        m_NpcPoseSend.epoch = m_Epoch;
        m_NpcPoseSend.timeMs = static_cast<uint32_t>(static_cast<uint64_t>(p_Now * 1000.0));
        int s_FullBudget = m_Congested ? 2 : 5;
        // Distance selects members and cadence. Among eligible rigs, give
        // the oldest unserved sample first access to the full-frame slots.
        // Otherwise 5 dense animated rigs can starve the sixth indefinitely.
        // A missing reference prevents decoding every subsequent delta.
        // Service requested repairs before normal slots, oldest first within
        // each class. Both still draw from the same five full-frame slots.
        struct Due { bool supplemental,regular; double last; size_t index; };
        std::vector<Due> due;
        due.reserve(s_Near.size());
        for (size_t i = 0; i < s_Near.size(); ++i) {
            const auto [s_D, s_Id] = s_Near[i];
            uint32_t s_Every = s_D < m_Config.npcPoseNear && i < m_Config.npcPoseFullRate ? 1 : s_D < m_Config.npcPoseMid ? 2 : 3;

            // RateScale already halves the scan on a congested link.
            // Keep the closest two rigs responsive and stagger the rest.
            if (m_Congested && i>=2)
                s_Every *= 2;

            const auto priorPose=m_PoseSent.find(s_Id);
            if (priorPose!=m_PoseSent.end() && priorPose->second.seedReceipt) {
                auto& seed=priorPose->second;
                const auto token=seed.seedReceipt;
                const bool acked=m_Conn->Acknowledged(token);
                const bool gap=!acked && !m_Congested && p_Now>=seed.nextRepair &&
                    m_Conn->MissingAfterProgress(token,p_Now);
                seed.Observe(p_Now,seed.fullAt,acked,gap,m_PoseRepairBudget);
            }
            const bool urgent=priorPose!=m_PoseSent.end() && p_Now<priorPose->second.repairUntil;
            const auto phase=m_PoseRound+static_cast<uint32_t>(s_Id);
            // Give nearby, actively animated rigs a second delta opportunity
            // in three rounds on a lossy link. Do not spend extra slots on
            // initial skeletons, distant actors or a congested connection.
            const bool compensate=s_Every==2 && !m_Congested && s_D<m_Config.npcPoseNear &&
                priorPose!=m_PoseSent.end() && p_Now-priorPose->second.time<.3 && m_Conn->Lossy();
            const bool skipped=!urgent && (compensate ? phase%3==2 : phase%s_Every!=0);
            const double last=priorPose==m_PoseSent.end() ? -100. : priorPose->second.time;
            if (skipped) {
                if (!compensate || priorPose->second.seedReceipt || priorPose->second.dense) continue;
                auto& delivery=priorPose->second.delivery;
                delivery.Observe([&](uint64_t token){ return m_Conn->Acknowledged(token); });
                if (!delivery.Due(p_Now,last)) continue;
                due.push_back({true,true,delivery.nextOffer,i});
            } else due.push_back({false,!urgent,last,i});
        }
        std::sort(due.begin(),due.end(),[](const Due& a,const Due& b) {
            return std::tie(a.supplemental,a.regular,a.last,a.index)<std::tie(b.supplemental,b.regular,b.last,b.index);
        });
        size_t spareReads=0;
        for (const auto& entry:due) {
            if (entry.supplemental && (spareReads++>=Connection::kExtraFrames || !m_Conn->AcceptsFirstPose())) break;
            const auto s_Id=s_Near[entry.index].second;
            const bool sampled=m_World.GetNpcPose(s_Id, m_NpcPoseRead);
            if (visit!=m_PresentationVisit) return;
            if (!sampled || m_NpcPoseRead.rotations.empty() ||
                m_NpcPoseRead.rotations.size() > kMaxPoseBones)
                continue;

            const auto movement=m_NpcSent.find(s_Id);
            if (movement==m_NpcSent.end() || movement->second.checking) continue;
            auto& s_Last=m_PoseSent[s_Id];
            if (!entry.supplemental) s_Last.observed=p_Now;
            if (!entry.supplemental && s_Last.basis.receipt && m_Conn->Acknowledged(s_Last.basis.receipt))
                s_Last.basis.Confirm();
            const auto age=m_NpcPoseSend.timeMs-s_Last.basis.stamp;
            const auto count=m_NpcPoseRead.rotations.size();
            const bool needs=s_Last.basis.rotations.size()!=count || !age || age>65535 ||
                             p_Now-s_Last.time>c_PoseHold*.5;
            const bool repair=p_Now<s_Last.repairUntil;
            if (entry.supplemental && (needs || repair)) continue;
            bool s_Full=!entry.supplemental && (needs || repair || p_Now-s_Last.fullAt>=m_Config.npcPoseFullEvery) && s_FullBudget>0;
            // While several NPCs are entering view, an independently
            // decodable preview may fit in an existing packet. Never use
            // it as a delta base or postpone the regular seed or repairs.
            const bool preview=!s_Full && needs && !repair && !m_Congested &&
                s_Last.basis.rotations.empty() && p_Now>=s_Last.nextPreview && m_Conn->AcceptsFirstPose();
            if ((needs || repair) && !s_Full && !preview) continue;
            m_NpcPoseSend.id=s_Id;
            m_NpcPoseSend.generation=OwnerGeneration(s_Id);
            m_NpcPoseSend.segment=movement->second.segment;
            // Extra updates never promote a new base or displace a pending refresh.
            m_NpcPoseSend.full=s_Full || preview;
            m_NpcPoseSend.rootPos=m_NpcPoseRead.rootPos;
            m_NpcPoseSend.pelvisPos=m_NpcPoseRead.pelvisPos;
            m_NpcPoseSend.visual=m_NpcPoseRead.visual.Valid() ? m_NpcPoseRead.visual : NpcVisual{};
            const bool bonesChanged=s_Last.basis.EncodeBones(m_NpcPoseSend,m_NpcPoseRead,s_Last.pose);
            if (preview) {
                s_Last.nextPreview=p_Now+.15;
                m_Conn->OfferFirstPose(Encode(m_NpcPoseSend));
                continue;
            }
            // Standing still: not again for a while (it holds its last pose there meanwhile).
            const auto& prop=m_NpcPoseSend.visual;
            const auto& prior=s_Last.pose.visual;
            const bool sameProp=prior.key==prop.key && (!prop.key ||
                (Distance(prior.local.pos,prop.local.pos)<.012f &&
                 std::fabs(Dot(prior.local.rot,prop.local.rot))>.9998f && p_Now-s_Last.time<.18));
            // A move after a quiet period can lose its first update. Keep
            // enough room in the moving-pose lifetime for the next sample
            // and its delivery without retaining a seated pose any longer.
            const double idleRefresh=m_Congested ? c_PoseHold*.3 :
                std::clamp(.5*(c_MovingPoseMs/1000.)-m_Config.npcPoseInterval,0.,c_PoseHold*.3);
            if (!s_Full && !s_Last.afterSpare && sameProp && !bonesChanged && Distance(s_Last.pose.rootPos, m_NpcPoseRead.rootPos) < 0.01f &&
                Distance(s_Last.pose.pelvisPos, m_NpcPoseRead.pelvisPos) < 0.01f && p_Now - s_Last.time < idleRefresh)
                continue;

            if (entry.supplemental) {
                s_Last.delivery.Offered(p_Now);
                if (m_NpcPoseSend.ExpandedSize()<=kMaxMessageSize)
                    s_Last.afterSpare |= m_Conn->OfferMotion(Encode(m_NpcPoseSend));
                continue;
            }
            // A dense delta including a visible prop can exceed the
            // datagram limit. A full rig always fits, even with 256 bones.
            const bool periodic=s_Full && !needs && !repair;
            auto bytes=Encode(m_NpcPoseSend);
            if (!s_Full && m_NpcPoseSend.ExpandedSize()>kMaxMessageSize) {
                if (!s_FullBudget) continue;
                m_NpcPoseSend.full=s_Full=true;
                m_NpcPoseSend.rotations=m_NpcPoseRead.rotations;
                bytes=Encode(m_NpcPoseSend);
            }
            uint64_t receipt=0;
            const bool dense=bytes.size()>Connection::kExtraBytes;
            const bool preserve=repair && s_Full && !dense && !m_Congested;
            std::vector<uint8_t> basisBytes;
            if (preserve) basisBytes=bytes;
            if (!m_Conn->SendUnreliable(MsgType::NpcPose,std::move(bytes),&receipt,m_NpcPoseSend.ExpandedSize())) continue;
            if (s_Full) {
                s_Last.repairBasis=std::move(basisBytes);
                s_Last.repairReceipt=preserve ? receipt : 0;
                s_Last.repairStamp=m_NpcPoseSend.timeMs;
            } else if (s_Last.repairReceipt) {
                // A repaired reference can fall into the same outage as
                // the lost original. Pair the exact bytes with one delta
                // after a short wait, without advancing the reference.
                const double elapsed=p_Now-s_Last.fullAt;
                if (elapsed>.35 || m_Conn->Acknowledged(s_Last.repairReceipt) ||
                    m_NpcPoseSend.timeMs-m_NpcPoseSend.baseAgeMs!=s_Last.repairStamp) {
                    s_Last.repairReceipt=0;
                    s_Last.repairBasis.clear();
                } else if (elapsed>=.15 && bonesChanged && !m_Congested &&
                           m_Conn->OfferBasis(receipt,std::move(s_Last.repairBasis))) {
                    s_Last.repairReceipt=0;
                }
            }
            s_Last.delivery.Sent(receipt,p_Now);
            s_Last.dense=dense;
            s_Last.afterSpare=false;
            if (s_Full) {
                --s_FullBudget;
                s_Last.fullAt=p_Now;
                s_Last.basis.Full(m_NpcPoseRead,m_NpcPoseSend.timeMs,periodic ? receipt : 0);
                s_Last.Published(receipt,p_Now,needs);
                if (repair) ++m_LogCount.poseRepairs;
            }
            s_Last.pose=m_NpcPoseRead;
            s_Last.pose.visual=prop;
            s_Last.time=p_Now;
            ++m_LogCount.posesOut;
            m_LogCount.posesFullOut += s_Full ? 1 : 0;
            m_LogCount.poseBonesOut += static_cast<uint32_t>(m_NpcPoseSend.rotations.size());
        }
    }

    UpdatePuppets(p_Now);
}

void Session::PlayPair(SnapshotBuffer& p_Xf, PoseBuffer& p_Pose) {
    if (!m_Config.adaptiveDelay)
        return;

    const double s_Delay = std::max(p_Xf.Wanted(m_Config.interpolationMin, m_Config.interpolationMax),
        p_Pose.Empty() ? 0.0 : p_Pose.Wanted(m_Config.interpolationMin, m_Config.interpolationMax));
    p_Xf.Retarget(s_Delay);
    p_Pose.Retarget(s_Delay);
}

// Every frame: the partner's NPCs where and how they are there (a moment ago, played back smoothly).
void Session::UpdatePuppets(double p_Now) {
    // Drop unmatched samples even if an actor never streams in here.
    m_EarlyPoses.Prune(p_Now);
    const auto visit=m_PresentationVisit;
    Transform s_Local;
    const bool usePeer=ObserverOnly() && m_HaveRemoteAvatar;
    const bool s_HaveLocal = usePeer || m_World.GetLocalAvatar(s_Local);
    if (visit!=m_PresentationVisit) return;
    if (usePeer) s_Local=m_RemoteAvatarLast;
    ++m_PuppetFrame;

    // At a death handoff, never pin an actor to a lone stale sample for
    // the normal five seconds. Wait for a fresh stream before taking it back.
    if (p_Now<m_HandoffUntil || m_LocalUnavailable) {
        for (auto it=m_Puppeted.begin();it!=m_Puppeted.end();) {
            const auto id=it->first;
            auto stream=m_Puppets.find(id);
            if (stream!=m_Puppets.end() && p_Now-stream->second.lastData <
                    ((s_HaveLocal && Distance(stream->second.latest,s_Local.pos)<32.f) ?
                        (p_Now<m_HandoffUntil ? .48 : 1.25) : m_Config.puppetDataTimeout)) { ++it; continue; }
            m_EarlyPoses.Forget(id);
            m_Puppets.erase(id);
            it=m_Puppeted.erase(it);
            m_World.ClearNpcPose(id);
            if (visit!=m_PresentationVisit) return;
            m_World.SetNpcPuppet(id,false);
            if (visit!=m_PresentationVisit) return;
        }
    }

    // Fixed time cadence. At low frame rates a frame counter left actors
    // on divergent scripted paths for several seconds before the first retry.
    if (p_Now>=m_NextDriftSample) {
        m_NextDriftSample=p_Now+kNpcDriftSample;
        MeasurePuppetDrift();
        if (visit!=m_PresentationVisit) return;
    }

    MsgNpcResample missing;
    missing.epoch=m_Epoch;
    for (auto& [s_Id, s_Puppet] : m_Puppets) {
        // The partner's takedown victim is placed by that stream (see UpdateAvatar).
        if (s_Id == m_VictimId || !m_Puppeted.count(s_Id) || RetiredActor(s_Id))
            continue;

        if (s_Puppet.requestPose && p_Now>=s_Puppet.requestPoseUntil) s_Puppet.requestPose=false;
        if (s_Puppet.requestPose && !m_PeerUnavailable && p_Now>=s_Puppet.nextPoseRequest &&
            missing.entries.size()<MsgNpcResample::Limit && m_PoseRequestBudget.Take(p_Now)) {
            missing.entries.push_back({s_Id,OwnerGeneration(s_Id),s_Puppet.missingBasis,s_Puppet.segment,true});
            // The first request can be lost too. Stop on a valid pose
            // or when no matching delta has arrived for half a second.
            s_Puppet.nextPoseRequest=p_Now+.22;
        }
        const bool priority=s_Puppet.performer || PriorityNpc(s_Id);
        if (priority && m_Config.adaptiveDelay && !m_Congested) {
            const double latency=std::clamp(s_Puppet.xf.Wanted(.065,.115),.065,.115);
            s_Puppet.xf.Retarget(latency,true);
            s_Puppet.pose.Retarget(latency,true);
        } else if (m_Config.adaptiveDelay && !m_Congested && !s_Puppet.pose.Empty()) {
            // Bone updates can be intentionally sparse. Do not treat
            // standing still as network delay for a moving root.
            const double move=s_Puppet.xf.Wanted(m_Config.interpolationMin,m_Config.interpolationMax);
            const double bones=s_Puppet.pose.Wanted(m_Config.interpolationMin,m_Config.interpolationMax);
            const double delay=std::max(move,std::min(bones,m_Config.interpolationDelay));
            s_Puppet.xf.Retarget(delay);
            s_Puppet.pose.Retarget(delay);
        } else PlayPair(s_Puppet.xf, s_Puppet.pose);
        Transform s_Xf;

        if (!s_Puppet.xf.Sample(p_Now, s_Xf))
            continue;

        // Every frame within sight: a puppet's legs keep its last orders, so left alone for a frame
        // it walked off its path and was put back the next (placed every other frame, far ones
        // shook). Only those far beyond sight every other frame.
        // A recovered corner may be visible for just one frame. Do not
        // discard that frame for a remote actor on a moving evacuation path.
        const bool s_Near = priority || s_Puppet.offPlace || !s_HaveLocal || Distance(s_Local.pos, s_Xf.pos) < m_Config.puppetNearRange ||
            ((Routing() || m_Decisions.contains(s_Id)) && p_Now - s_Puppet.lastData < 0.35);

        if (s_Near || (m_PuppetFrame + static_cast<uint32_t>(s_Id)) % 2 == 0) {
            m_World.SetNpcTransform(s_Id, s_Xf);
            if (visit!=m_PresentationVisit) return;
            s_Puppet.placed = s_Xf;
            s_Puppet.hasPlaced = true;
        }

        // A missing pose stream must not keep the last seated or leaning pose
        // while the actor walks away from the furniture.
        const bool leftAnchor = s_Puppet.hasPoseAnchor && Distance(s_Puppet.poseAnchor,s_Puppet.latest) > .45f;
        // Visibility at the sender is not proof of receipt. A delayed bone
        // packet must not reattach an old pose to a newer walking position.
        const auto skew=static_cast<int32_t>(s_Puppet.positionTimeMs-s_Puppet.poseTimeMs);
        const double hold=(m_LocalUnavailable || p_Now<m_HandoffUntil) ? .35 : c_PoseHold;
        const double poseLife = leftAnchor ? std::min(hold,s_Puppet.poseObserved ? c_MovingPoseMs*.001 : .20) : hold;
        const bool current=!leftAnchor || skew<=c_MovingPoseMs;
        // The root and skeleton share the same sender clock. A later
        // arrival of one stream must not put its feet on a different tick.
        if (current && p_Now - s_Puppet.lastPose < poseLife &&
            s_Puppet.pose.SampleAt(s_Puppet.xf.PlaybackTime(),m_NpcPoseScratch)) {
            // Visible props are refreshed at least every .18s even on a still rig.
            if (p_Now-s_Puppet.lastPose>.33 || (leftAnchor && skew>330)) m_NpcPoseScratch.visual={};
            m_World.ShowNpcPose(s_Id, m_NpcPoseScratch);
            if (visit!=m_PresentationVisit) return;
            s_Puppet.posed = true;
        }
        else if (s_Puppet.posed) {
            ++m_LogCount.poseExpired;
            s_Puppet.posed = false;
            s_Puppet.pose.Clear();
            m_World.ClearNpcPose(s_Id);
            if (visit!=m_PresentationVisit) return;
        }
    }
    if (!missing.entries.empty() && m_Conn && IsSynced() &&
        m_Conn->SendUnreliable(MsgType::NpcResample,Encode(missing)))
        m_LogCount.poseRequests+=static_cast<uint32_t>(missing.entries.size());
}

// Every 10 s while together (5 s after it starts): where our game has each NPC it lists, so the
// partner's game can measure how far apart the two are (see FinishNpcCheck).
void Session::SendNpcCheck(double p_Now) {
    // The partner's last check, a part of it lost: done with what came (their positions are a
    // second old by now; any later and walking NPCs would look out of place).
    if (m_CheckIn.open && p_Now - m_CheckIn.startedAt > 1.0)
        FinishNpcCheck(p_Now);

    if (!IsSynced()) {
        m_NextNpcCheck = p_Now + 5.0;
        return;
    }

    if (p_Now < m_NextNpcCheck)
        return;

    m_NextNpcCheck = p_Now + 10.0;
    const auto& s_Npcs = Npcs();
    MsgNpcCheck s_Msg;
    s_Msg.epoch = m_Epoch;
    s_Msg.round = ++m_NpcCheckRound;
    s_Msg.total = static_cast<uint16_t>(std::min<size_t>(s_Npcs.size(), 65535));
    s_Msg.parts = static_cast<uint8_t>(std::min<size_t>((s_Npcs.size() + kMaxNpcChecksPerMsg - 1) / kMaxNpcChecksPerMsg, 255));

    if (s_Msg.parts == 0)
        s_Msg.parts = 1;

    for (size_t i = 0; i < s_Msg.parts; ++i) {
        s_Msg.part = static_cast<uint8_t>(i);
        s_Msg.npcs.clear();

        for (size_t j = i * kMaxNpcChecksPerMsg; j < std::min(s_Npcs.size(), (i + 1) * kMaxNpcChecksPerMsg); ++j) {
            const auto& s_Npc = s_Npcs[j];
            NpcCheckEntry s_Entry;
            s_Entry.id = s_Npc.id;
            s_Entry.pos = s_Npc.xf.pos;
            s_Entry.flags = static_cast<uint8_t>((s_Npc.Alive() ? NpcCheck_Alive : 0) | (KnockedOut(s_Npc) ? NpcCheck_Pacified : 0) |
                (OwnerOf(s_Npc.id) == MyOwner() ? NpcCheck_SenderRuns : 0) | (m_Puppeted.count(s_Npc.id) ? NpcCheck_Puppet : 0));
            s_Msg.npcs.push_back(s_Entry);
        }

        m_Conn->SendUnreliable(MsgType::NpcCheck, Encode(s_Msg));
    }
}

void Session::OnNpcCheck(const MsgNpcCheck& p_Msg, double p_Now) {
    if (m_CheckIn.open && p_Msg.round!=m_CheckIn.pages.round) {
        if (!NpcCheckPages::Newer(p_Msg.round,m_CheckIn.pages.round)) return;
        FinishNpcCheck(p_Now);
    }
    if (!m_CheckIn.open) {
        if (m_CheckDone && !NpcCheckPages::Newer(p_Msg.round,*m_CheckDone)) return;
        m_CheckIn={};
        m_CheckIn.open=true;
        m_CheckIn.startedAt=p_Now;
    }
    if (!m_CheckIn.pages.Accept(p_Msg)) return;
    m_CheckIn.npcs.insert(m_CheckIn.npcs.end(),p_Msg.npcs.begin(),p_Msg.npcs.end());
    if (m_CheckIn.pages.AllPages()) FinishNpcCheck(p_Now);
}

// The partner's positions against ours. Played-back puppets lag their owner by the playback delay
// and the trip, so a walking NPC is a few tenths of a metre apart even when all is well: 1 m is
// "the same place". Over 5 m is out of sync, and the worst are logged with what each game does
// with them, which says why.
void Session::FinishNpcCheck(double p_Now) {
    if (!m_CheckIn.open)
        return;

    m_CheckIn.open = false;
    m_CheckDone = m_CheckIn.pages.round;
    NpcSyncReport r;
    r.at = p_Now;

    std::unordered_map<uint64_t, const NpcState*> s_Ours;

    for (const auto& s_Npc : Npcs())
        s_Ours[s_Npc.id] = &s_Npc;

    struct Off {
        float distance;
        uint64_t id;
        std::string why;
    };
    std::vector<Off> s_Worst;
    std::unordered_set<uint64_t> s_Seen;

    for (const auto& s_Theirs : m_CheckIn.npcs) {
        if (!s_Theirs.id || !s_Seen.insert(s_Theirs.id).second) continue;
        const auto s_It = s_Ours.find(s_Theirs.id);

        if (s_It == s_Ours.end()) {
            ++r.onlyTheirs;
            continue;
        }

        const NpcState& s_Mine = *s_It->second;
        const bool s_TheirsUp = (s_Theirs.flags & NpcCheck_Alive) && !(s_Theirs.flags & NpcCheck_Pacified);
        const bool s_MineUp = s_Mine.Alive() && !KnockedOut(s_Mine);

        if (s_TheirsUp != s_MineUp) {
            ++r.lifeDiffers;
            continue;
        }

        ++r.compared;
        const float s_D = Distance(s_Mine.xf.pos, s_Theirs.pos);

        if (s_D < 1.f) {
            ++r.same;
            continue;
        }

        if (s_D <= 5.f)
            ++r.fewMetres;
        else
            ++r.outOfPlace;

        // A long scripted detour can leave two independent simulations
        // tens of metres apart for up to 160 seconds. Request a fresh
        // transform on the next send, never teleport from a diagnostic.
        if (s_TheirsUp && s_D>kNpcRouteSeparation && !InContact(s_Theirs.id)) {
            const bool owner=OwnerOf(s_Theirs.id)==MyOwner();
            if (owner && !(s_Theirs.flags & NpcCheck_SenderRuns)) {
                // A flag only confirms a live binding. A scripted controller
                // may still undo the placement immediately after that frame.
                // Keep the segment and its timestamp monotonic. Erasing this
                // record used to recycle segment zero and admit old pose deltas.
                const auto sent=m_NpcSent.find(s_Theirs.id);
                if (sent!=m_NpcSent.end()) {
                    auto& prior=sent->second;
                    const auto gen=OwnerGeneration(s_Theirs.id);
                    const auto ms=static_cast<uint32_t>(static_cast<uint64_t>(prior.time*1000.));
                    prior.refresh.Request({s_Theirs.id,gen,ms,prior.segment},gen,prior.segment,prior.time,p_Now,m_RefreshBudget);
                }
                m_NextNpcSend=p_Now;
            } else if (!owner && (s_Theirs.flags & NpcCheck_SenderRuns) &&
                       !m_Puppeted.contains(s_Theirs.id) && Unfollowing(s_Theirs.id)) {
                m_UnfollowingUntil.erase(s_Theirs.id);
                m_EarlyPoses.Forget(s_Theirs.id);
                m_Puppets.erase(s_Theirs.id); // wait for a new owner sample
            }
        }

        // Why: who runs it, and what the other game does with it.
        std::string s_Why;

        if (!s_TheirsUp)
            s_Why = "a body";
        else if (s_Theirs.flags & NpcCheck_SenderRuns)
            s_Why = std::string("partner runs it; here ") +
                (m_Puppeted.count(s_Theirs.id) ? "a puppet" : Streaming(s_Theirs.id) ? "positions arriving, not a puppet yet" :
                                                    InContact(s_Theirs.id) ? "our 47 is on it" : "no positions, our AI runs it");
        else
            s_Why = std::string("we run it; there ") + ((s_Theirs.flags & NpcCheck_Puppet) ? "a puppet" : "not a puppet, their AI runs it");

        s_Worst.push_back({ s_D, s_Theirs.id, s_Why });
    }

    r.complete=m_CheckIn.pages.AllPages() && s_Seen.size()==m_CheckIn.pages.total;
    // Unreceived entries may contain actors present on both PCs.
    if (r.complete) r.onlyOurs=s_Ours.size()-(s_Seen.size()-r.onlyTheirs);

    std::sort(s_Worst.begin(), s_Worst.end(), [](const Off& a, const Off& b) { return a.distance > b.distance; });

    for (size_t i = 0; i < std::min<size_t>(s_Worst.size(), 6); ++i) {
        char s_Line[160];
        std::snprintf(s_Line, sizeof(s_Line), "%s%016llx %.1f m (%s)", i ? "; " : "", static_cast<unsigned long long>(s_Worst[i].id),
            s_Worst[i].distance, s_Worst[i].why.c_str());
        r.worst += s_Line;
    }

    m_LastCheck = r;
    const LogLevel s_Level = r.outOfPlace > 0 ? LogLevel::Info : LogLevel::Debug;
    const auto ours=r.complete ? std::to_string(r.onlyOurs) : "unknown";
    Log(s_Level, "check",
        "sync check: %zu NPCs in both games: %zu in the same place, %zu 1-5 m apart, %zu over 5 m; %zu only in the partner's game, "
        "%s only in ours, %zu alive in one and down in the other%s%s%s",
        r.compared, r.same, r.fewMetres, r.outOfPlace, r.onlyTheirs, ours.c_str(), r.lifeDiffers, r.complete ? "" : " (part of the check was lost)",
        r.worst.empty() ? "" : ". Worst: ", r.worst.c_str());

    // The whole list, for chasing one NPC (trace only: a few hundred lines).
    if (m_World.LogEnabled(LogLevel::Trace))
        for (const auto& s_Off : s_Worst)
            Log(LogLevel::Trace, "check", "%016llx %.2f m apart (%s)", static_cast<unsigned long long>(s_Off.id), s_Off.distance, s_Off.why.c_str());
}

// How far each puppet got from where we last put it, in this tick's NPC list (taken before this
// frame's placing). The game keeps a puppet's legs going on its last orders: this says how much.
void Session::MeasurePuppetDrift() {
    MsgNpcResample request;
    request.epoch=m_Epoch;
    const auto& roster=Npcs();
    const auto start=m_DriftCursor<roster.size()?m_DriftCursor:0;
    for (size_t step=0;step<roster.size();++step) {
        const auto i=(start+step)%roster.size();
        const auto& s_Npc=roster[i];
        const auto s_It = m_Puppets.find(s_Npc.id);

        if (s_It == m_Puppets.end() || !s_It->second.hasPlaced || !m_Puppeted.count(s_Npc.id))
            continue;

        const float s_Drift = Distance(s_Npc.xf.pos, s_It->second.placed.pos);
        m_LogCount.driftSum += s_Drift;
        ++m_LogCount.driftCount;
        m_LogCount.driftMax = std::max(m_LogCount.driftMax, s_Drift);

        auto& puppet=s_It->second;
        if (!s_Npc.Alive() || KnockedOut(s_Npc) || s_Npc.id==m_VictimId || InContact(s_Npc.id) ||
            OwnerOf(s_Npc.id)==MyOwner() || m_PeerUnavailable || !Streaming(s_Npc.id)) {
            puppet.offPlace=0;
            continue;
        }
        const bool route=RouteInProgress(s_Npc.id) || (Routing() && s_Npc.evacuationActor);
        const bool severe=s_Drift>kNpcRouteSeparation;
        const float tolerance=route ? std::min(m_Config.unfollowDrift,3.f) : m_Config.unfollowDrift;
        if (!severe && s_Drift<=tolerance) { puppet.offPlace=0; continue; }
        puppet.offPlace=std::min(puppet.offPlace+1,3);
        if (route || severe) {
            // Keep a single simulation during the repair. Ask the owner for
            // a new segment only after confirming the deviation on two checks.
            if (puppet.offPlace>=2 && m_TickNow>=puppet.nextRequest &&
                request.entries.size()<MsgNpcResample::Limit) {
                request.entries.push_back({s_Npc.id,OwnerGeneration(s_Npc.id),puppet.positionTimeMs,puppet.segment});
                // Rotate a saturated batch so stubborn actors cannot starve the rest.
                if (request.entries.size()==MsgNpcResample::Limit) m_DriftCursor=i+1;
                puppet.nextRequest=m_TickNow+1.;
                Log(LogLevel::Debug,"route","%016llx %.1f m drift, retaining owner and requesting fresh movement",
                    static_cast<unsigned long long>(s_Npc.id),s_Drift);
            }
            continue;
        }
        if (s_It->second.offPlace >= 3) {
            const int s_Times = m_UnfollowCount[s_Npc.id]++;
            const double s_For = std::min(m_Config.unfollowTimeMax, m_Config.unfollowTime * static_cast<double>(1u << std::min(s_Times, 8)));
            const double retry=s_For;
            m_UnfollowingUntil[s_Npc.id] = m_TickNow + retry;
            s_It->second.offPlace = 0;
            ++m_LogCount.unfollowing;
            m_ReconcileOnSample=true;
            Log(LogLevel::Info, "npc", "%016llx doesn't stay where it is put (%.1f m off): local movement retry in at most %.2f s",
                static_cast<unsigned long long>(s_Npc.id), s_Drift, retry);
        }
    }
    if (!request.entries.empty() && m_Conn && IsSynced() && request.epoch==m_Epoch)
        m_Conn->SendUnreliable(MsgType::NpcResample,Encode(request));
}

bool Session::Unfollowing(uint64_t p_Id) const {
    const auto s_It = m_UnfollowingUntil.find(p_Id);
    return s_It != m_UnfollowingUntil.end() && m_TickNow < s_It->second;
}

std::string Session::LinkSummary() const {
    if (!m_Conn)
        return {};

    const ConnectionStats s_Stats = m_Conn->Stats();
    char s_Text[256];
    std::snprintf(s_Text, sizeof(s_Text), " (rtt %.0f ms, loss %.1f%%, jitter %.0f ms, %llu packets out, %llu in, %llu resent, %llu transition copies, %zu waiting for an ack%s)",
        s_Stats.rttMs, s_Stats.lossPercent, s_Stats.jitterMs, static_cast<unsigned long long>(s_Stats.packetsSent),
        static_cast<unsigned long long>(s_Stats.packetsReceived), static_cast<unsigned long long>(s_Stats.resends), static_cast<unsigned long long>(s_Stats.transitionCopies), s_Stats.reliablePending,
        m_ConnectedAt >= 0.0 ? (", connected " + std::to_string(static_cast<int>(m_TickNow - m_ConnectedAt)) + " s").c_str() : "");
    return s_Text;
}

// Every 10 s while connected: the link, and how NPC sharing is doing. The first thing to read in
// a bug report about lag, NPCs out of place or sliding.
void Session::LogStats(double p_Now) {
    // Keep a short pre-fault history. Separate the transport estimator from
    // the local stale-frame counter. No per-actor or connection identifiers.
    if (m_Conn && IsSynced() && (p_Now>=m_LinkSampleAt || m_LinkSampleAt>p_Now+2.01)) {
        m_LinkSampleAt=p_Now+2.;
        if (m_World.LogEnabled(LogLevel::Info)) {
            const auto stats=m_Conn->Stats();
            Log(LogLevel::Info,"link","ping=%.0fms loss=%.1f%% jitter=%.0fms pending=%zu localDrops=%llu avatarAge=%.0fms",
                stats.pingMs,stats.lossPercent,stats.jitterMs,stats.reliablePending,
                static_cast<unsigned long long>(stats.unreliableDropped),
                m_HaveRemoteAvatar?std::max(0.,p_Now-m_LastPeerFrame)*1000.:-1.);
        }
    }
    if (p_Now < m_NextStatsLog || !m_Conn)
        return;

    const double s_Span = m_LastStatsAt >= 0.0 ? std::max(0.5, p_Now - m_LastStatsAt) : 10.0;
    m_NextStatsLog = p_Now + 10.0;
    m_LastStatsAt = p_Now;
    const ConnectionStats s_Stats = m_Conn->Stats();
    const double s_InKbps = s_Stats.bytesReceived >= m_StatsBytesIn ? (s_Stats.bytesReceived - m_StatsBytesIn) * 8.0 / 1000.0 / s_Span : 0.0;
    const double s_OutKbps = s_Stats.bytesSent >= m_StatsBytesOut ? (s_Stats.bytesSent - m_StatsBytesOut) * 8.0 / 1000.0 / s_Span : 0.0;
    m_StatsBytesIn = s_Stats.bytesReceived;
    m_StatsBytesOut = s_Stats.bytesSent;
    const LogCounters c = m_LogCount;
    m_LogCount = {};

    if (!m_World.LogEnabled(LogLevel::Info))
        return;

    size_t s_Listed = 0, s_Ours = 0, s_Waiting = 0;

    if (IsSynced()) {
        for (const auto& s_Npc : Npcs()) {
            ++s_Listed;

            if (!s_Npc.Alive() || KnockedOut(s_Npc))
                continue;

            if (OwnerOf(s_Npc.id) == MyOwner())
                ++s_Ours;
            else if (!Streaming(s_Npc.id))
                ++s_Waiting;
        }
    }

    double s_DelaySum = 0.0;
    size_t s_DelayCount = 0;
    size_t s_Posed = 0;

    for (const auto& [s_Id, s_Puppet] : m_Puppets)
        if (m_Puppeted.count(s_Id)) {
            s_DelaySum += s_Puppet.xf.Delay();
            ++s_DelayCount;
            s_Posed += s_Puppet.posed ? 1 : 0;
        }

    Log(LogLevel::Info, "stats",
        "%s | link rtt %.0f ms (best %.0f), ping %.0f ms, loss %.1f%%, jitter %.0f ms, out %.0f kbps, in %.0f kbps, %zu unacked, %llu held a frame, %llu dropped, %llu came late%s"
        " | npcs %zu listed, %zu ours, %zu puppets, %zu theirs without data"
        " | sent %.1f snapshots/s (%.0f npcs/s), %.1f poses/s (%.1f whole, %.0f bones each), %zu posed"
        " | got %.1f snapshots/s (%.0f npcs/s), %.1f poses/s, %u waiting for a whole one, %zu puppets posed"
        " | %u changed hands, puppets +%u -%u (%u for no data, %u didn't stay put, %u hit by our 47) | puppet drift avg %.2f m, max %.2f m"
        " | playback delay npcs %.0f ms, partner %.0f ms | pose requests %u, repairs %u, expired %u | route reports %u, continuations %u, early waypoints %u | early poses %u, paired %u | cumulative spare frames %llu initial, %llu motion | pose gaps filled %u | late samples %llu poses, %llu positions, %llu paired bases",
        IsSynced() ? "together" : "connected, not together", s_Stats.rttMs, m_MinRtt < 1e8 ? m_MinRtt : 0.0, s_Stats.pingMs, s_Stats.lossPercent,
        s_Stats.jitterMs, s_OutKbps, s_InKbps, s_Stats.reliablePending, static_cast<unsigned long long>(s_Stats.unreliableDeferred),
        static_cast<unsigned long long>(s_Stats.unreliableDropped), static_cast<unsigned long long>(s_Stats.unreliableLate),
        m_Congested ? ", struggling" : "",
        s_Listed, s_Ours, m_Puppeted.size(), s_Waiting,
        c.snapshotsOut / s_Span, c.npcsOut / s_Span, c.posesOut / s_Span, c.posesFullOut / s_Span,
        c.posesOut ? static_cast<double>(c.poseBonesOut) / c.posesOut : 0.0, m_PoseIds.size(),
        c.snapshotsIn / s_Span, c.npcsIn / s_Span, c.posesIn / s_Span, c.posesWaiting, s_Posed,
        c.ownerChanges, c.puppetsOn, c.puppetsOff, c.staleReleased, c.unfollowing, c.claims,
        c.driftCount ? c.driftSum / c.driftCount : 0.0, c.driftMax,
        s_DelayCount ? s_DelaySum / s_DelayCount * 1000.0 : 0.0, m_RemoteAvatar.Delay() * 1000.0,c.poseRequests,c.poseRepairs,c.poseExpired,c.rosterReports,c.routeContinuations,c.earlyWaypoints,c.earlyPoses,c.pairedPoses,
        static_cast<unsigned long long>(s_Stats.firstPoseExtras),static_cast<unsigned long long>(s_Stats.motionExtras),c.poseGapsFilled,
        static_cast<unsigned long long>(s_Stats.extendedPoses),static_cast<unsigned long long>(s_Stats.extendedPositions),static_cast<unsigned long long>(s_Stats.poseBases));
}

} // namespace coop
