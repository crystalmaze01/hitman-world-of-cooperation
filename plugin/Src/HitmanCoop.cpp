#include "HitmanCoop.h"
#include "coop/MissionRules.h"
#include "coop/SaveSelection.h"
#include "CoopText.h"
#include "UiKit.h"
#include "SteamLink.h"
#include "CrashTrace.h"
#include "BlackBox.h"
#include "GameTweaks.h"
#include "WorldScript.h"
#include "CrashGuards.h"
#include "GamePause.h"
#include "Log.h"
#include "PoseHook.h"
#include "TypeDump.h"

#include <Windows.h>
#include <psapi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <vector>

#include "Functions.h"
#include "Globals.h"
#include "Hooks.h"
#include "IconsMaterialDesign.h"
#include "Logging.h"

#include <Glacier/SGameUpdateEvent.h>
#include <Glacier/Pins.h>
#include <Glacier/ZInput.h>
#include <Glacier/ZObject.h>
#include <Glacier/ZActor.h>
#include <Glacier/ZApplicationEngineWin32.h>
#include <Glacier/ZGameLoopManager.h>
#include <Glacier/ZModule.h>
#include <Glacier/ZScene.h>

#include "OnlineWatch.h"

#ifndef COOP_DEFAULT_RELAY
#define COOP_DEFAULT_RELAY ""
#endif

// Events from the game's achievement manager passed on as they are (kills and challenges go in a
// compact form of their own, see OnEventSent).
static bool ShouldForwardEvent(const std::string& p_Name, const std::string& /*p_Json*/) {
    return p_Name == "ContractEnd" || p_Name == "ContractFailed";
}

// Pulls "Name" out of the event JSON without needing a JSON library.
static std::string EventName(const std::string& p_Json) {
    const auto s_Key = p_Json.find("\"Name\":\"");

    if (s_Key == std::string::npos)
        return {};

    const auto s_Start = s_Key + 8;
    const auto s_End = p_Json.find('"', s_Start);
    return s_End == std::string::npos ? std::string {} : p_Json.substr(s_Start, s_End - s_Start);
}

static std::string ToLowerCopy(std::string p_Value) {
    for (auto& c : p_Value)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    return p_Value;
}

HitmanCoop::HitmanCoop() = default;

#if defined(WOC_DEVELOPER_CHANNEL)
// Reads through a null pointer, under SEH: true when the fault was caught (the test channel's
// guardtest: the crash handler must report it as one the mod caught, and the game goes on).
static bool FaultForTest() noexcept {
    __try {
        volatile int* s_Null = nullptr;
        return *s_Null == 12345;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}
#endif
std::string HitmanCoop::ModsFolder() {
    char s_Exe[MAX_PATH] {};
    GetModuleFileNameA(nullptr, s_Exe, MAX_PATH);
    std::string s_Dir(s_Exe);
    s_Dir.resize(s_Dir.find_last_of("\\/") + 1);
    return s_Dir + "mods\\";
}

void HitmanCoop::AppendLog(const std::string& p_Line) {
    CoopLog::Tagged(coop::LogLevel::Info, p_Line);
}

// Every 10 s: the game's frame rate and what the mod took of each frame, and whether the patch that
// stops puppets' AI is doing its job (puppets with none of their AI skipped run their own AI against
// the partner's positions: NPCs jitter, slide and walk off).
void HitmanCoop::LogPerf(double p_Now, double p_FrameGap, double p_ModMs) {
    auto& w = m_Perf;

    if (w.since < 0.0) {
        w = {};
        w.since = p_Now;
        w.skippedThinks = CrashGuards::SkippedThinks();
        w.emptySlots = CrashGuards::EmptySlots();
        w.clothRefs = CrashGuards::SkippedClothRefs();
        w.interiorRecords=CrashGuards::SkippedInteriorRecords();
        w.invalidTypes=CrashGuards::SkippedInvalidTypes();
        w.maskRefs = CrashGuards::SkippedMaskRefs();
        w.nullHandles = CrashGuards::NullEntityHandles();
        return;
    }

    // Keep multi-second gaps separate from ordinary frame pacing. Focus loss
    // and a long update are observations, not proof of what stalled a frame.
    w.inactive+=!m_WindowActive.load(std::memory_order_relaxed);
    w.slowUpdates+=p_ModMs>=50.;
    // A load's long frame isn't the game running slowly.
    if (p_FrameGap > 0.0 && p_FrameGap < 2.0) {
        ++w.frames;
        w.over50+=p_FrameGap>=.05;
        w.over100+=p_FrameGap>=.1;
        w.frameSum += p_FrameGap;
        w.frameMax = std::max(w.frameMax, p_FrameGap);
    } else if (p_FrameGap>=2.0) {
        ++w.gaps;
        w.maxGap=std::max(w.maxGap,p_FrameGap);
    }

    w.modSum += p_ModMs;
    w.modMax = std::max(w.modMax, p_ModMs);
    const double s_Span = p_Now - w.since;

    if (s_Span < 10.0)
        return;

    const uint32_t s_Skipped = CrashGuards::SkippedThinks();
    const uint32_t s_SkippedNow = s_Skipped - w.skippedThinks;
    const size_t s_Puppets = CrashGuards::PuppetCount();
    const PoseHook::PinStats s_Pins = PoseHook::TakePinStats();
    char s_PinText[320] = "";

    // The world pins (PoseHook.h): how many puppets' skeletons had to be turned or shifted back
    // to where the partner's game has them, and by how much at most.
    if (s_Pins.pinned || s_Pins.corrected || s_Pins.unusable)
        std::snprintf(s_PinText, sizeof(s_PinText), " | pins: %u NPCs, %u poses put right (up to %.0f deg; by angle <10:%u 10-45:%u 45-80:%u 80-100:%u 100+:%u), %u already right, %u unusable, %u distant verified by local root%s",
            s_Pins.pinned, s_Pins.corrected, s_Pins.maxAngle, s_Pins.angles[0], s_Pins.angles[1], s_Pins.angles[2], s_Pins.angles[3], s_Pins.angles[4],
            s_Pins.aligned, s_Pins.unusable, s_Pins.distant,
            s_Pins.layout == 0 ? ", world matrix not recognised yet" : PoseHook::PinsOn() ? "" : ", switched off");

    if (CoopLog::On(coop::LogLevel::Info) && w.frames > 0)
        CoopLog::Fmt(coop::LogLevel::Info, "perf",
            "%.0f fps (frames %.1f ms on average, the slowest %.0f ms), the mod %.2f ms a frame (the slowest %.1f ms)%s | in a mission: %s, "
            "%zu puppets, their AI skipped %u times%s%s",
            w.frames / std::max(.001,w.frameSum), w.frameSum / w.frames * 1000.0, w.frameMax * 1000.0, w.modSum / (w.frames+w.gaps), w.modMax,
            m_SlowMode ? ", slow-PC mode" : "", m_World.IsInScene() ? "yes" : "no", s_Puppets, s_SkippedNow,
            s_Puppets > 0 && s_SkippedNow == 0 ? " (PUPPETS' AI ISN'T BEING SKIPPED: they run their own AI against the partner's positions)" : "",
            s_PinText);

    const auto ui=m_UiMaxUs.exchange(0,std::memory_order_relaxed);
    PROCESS_MEMORY_COUNTERS counters{sizeof(PROCESS_MEMORY_COUNTERS)};
    const bool memoryOk=K32GetProcessMemoryInfo(GetCurrentProcess(),&counters,sizeof(counters))!=FALSE;
    if (CoopLog::On(coop::LogLevel::Info)) {
        MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
        const auto freeMB=GlobalMemoryStatusEx(&memory)?memory.ullAvailPhys>>20:0ull;
        const auto workingMB=memoryOk?
            static_cast<unsigned long long>(counters.WorkingSetSize>>20):0ull;
        CoopLog::Fmt(coop::LogLevel::Info,"budget",
            "mode=%s updatePeak=%.2fms echoPeak=%.2fms uiCpuPeak=%.2fms lockPeak=%.2fms gapsOver2s=%u maxGap=%.2fs residentMiB=%llu availableMiB=%llu "
            "frames=%u ge50ms=%u ge100ms=%u updatesGe50ms=%u inactive=%u faultsDelta=%lld",
            m_TestPartner?"echo":m_Session?"network":"solo",w.tickPeak,w.echoPeak,ui*.001,w.lockPeak,
            w.gaps,w.maxGap,workingMB,freeMB,w.frames,w.over50,w.over100,w.slowUpdates,w.inactive,
            memoryOk && w.haveFaults ? static_cast<long long>(uint32_t(counters.PageFaultCount-w.pageFaults)) : -1LL);
    }
    const auto nulls=CrashGuards::NullEntityHandles();
    if (nulls!=w.nullHandles)
        CoopLog::Fmt(coop::LogLevel::Warn,"guard","resolved %u null queued entity handles as empty",nulls-w.nullHandles);
    const auto masks=CrashGuards::SkippedMaskRefs();
    if (masks!=w.maskRefs)
        CoopLog::Fmt(coop::LogLevel::Warn,"guard","ignored %u invalid mask entries",masks-w.maskRefs);
    const auto interior=CrashGuards::SkippedInteriorRecords();
    if (interior!=w.interiorRecords)
        CoopLog::Fmt(coop::LogLevel::Warn,"guard","ignored %u interior record handles",interior-w.interiorRecords);
    const auto cloth=CrashGuards::SkippedClothRefs();
    if (cloth!=w.clothRefs)
        CoopLog::Fmt(coop::LogLevel::Warn,"guard","ignored %u stale cloth references",cloth-w.clothRefs);
    const uint32_t s_Empty = CrashGuards::EmptySlots();

    if (s_Empty != w.emptySlots)
        CoopLog::Fmt(coop::LogLevel::Warn, "guard", "restart guard 4 stepped in %u times: the game asked for an actor a restart had taken out (it would have crashed)",
            s_Empty - w.emptySlots);

    const auto invalid=CrashGuards::SkippedInvalidTypes();
    if (invalid!=w.invalidTypes)
        CoopLog::Fmt(coop::LogLevel::Warn,"guard","ignored %u impossible entity type addresses",invalid-w.invalidTypes);
    w = {};
    w.since = p_Now;
    w.haveFaults=memoryOk;
    w.pageFaults=counters.PageFaultCount;
    w.skippedThinks = s_Skipped;
    w.emptySlots = s_Empty;
    w.clothRefs = cloth;
    w.interiorRecords=interior;
    w.invalidTypes=invalid;
    w.maskRefs=masks;
    w.nullHandles=nulls;
}

std::string HitmanCoop::BugReportResult() const {
    std::lock_guard s_Lock(m_BugReport->mutex);
    return m_BugReport->text;
}

// Everything a bug report needs in one zip on the player's desktop... next to the logs, rather (no
// paths under the user's folder): the logs of this and the last session, crash reports, the
// settings (addresses masked) and the diagnostics text. Zipped by Windows' own tar (Windows 10+);
// a folder if that isn't there.
void HitmanCoop::SaveBugReport(const std::string& p_Diagnostics) {
    namespace fs = std::filesystem;
    SYSTEMTIME s_Time;
    GetLocalTime(&s_Time);
    char s_Stamp[32];
    std::snprintf(s_Stamp, sizeof(s_Stamp), "%04u%02u%02u-%02u%02u%02u", s_Time.wYear, s_Time.wMonth, s_Time.wDay, s_Time.wHour, s_Time.wMinute,
        s_Time.wSecond);

    const std::string s_Mods = ModsFolder();
    const fs::path s_Root = fs::path(s_Mods) / "HitmanWoC-reports";
    const fs::path s_Folder = s_Root / ("report-" + std::string(s_Stamp));
    std::error_code s_Error;
    fs::create_directories(s_Folder, s_Error);

    if (s_Error) {
        std::lock_guard s_Lock(m_BugReport->mutex);
        m_BugReport->text = "Couldn't make the report folder: " + s_Error.message();
        return;
    }

    CoopLog::Info("report", std::string("bug report saved: ") + s_Stamp);

    for (const char* s_Name : { "HitmanWoC.log", "HitmanWoC-previous.log", "HitmanWoC-crash.txt", "HitmanWoC-crash-previous.txt", "HitmanWoC-crash-caught.txt",
             "HitmanWoC-blackbox-crash.txt", "HitmanWoC-blackbox-crash-previous.txt" }) {
        if (fs::exists(s_Mods + s_Name, s_Error))
            fs::copy_file(s_Mods + s_Name, s_Folder / s_Name, fs::copy_options::overwrite_existing, s_Error);
    }

    // The flight recorder as it is now: the detail of the last minutes, whatever the log level.
    BlackBox::Save((s_Folder / "HitmanWoC-blackbox.txt").string());

    // The mod loader's own log (Retail\ZHMModLoader.log): what loaded, and what it complained about.
    if (std::ifstream s_In(fs::path(s_Mods).parent_path() / "ZHMModLoader.log"); s_In) {
        std::ofstream s_Out(s_Folder / "ZHMModLoader.log");
        std::string s_Line;
        size_t s_Lines = 0;

        while (std::getline(s_In, s_Line) && ++s_Lines < 20000)
            s_Out << CoopLog::MaskAddresses(s_Line) << '\n';
    }

    // Never bundle the settings file, join history or a different mod's installer log.
    std::ofstream(s_Folder / "diagnostics.txt") << CoopLog::MaskAddresses(p_Diagnostics);

    // Zipped in the background (a few MB of logs take a moment), then shown in Explorer.
    const std::string s_Zip = (s_Root / ("HitmanWoC-report-" + std::string(s_Stamp) + ".zip")).string();
    {
        std::lock_guard s_Lock(m_BugReport->mutex);
        m_BugReport->text = "Saving the bug report...";
    }

    std::thread([s_State = m_BugReport, s_Folder, s_Zip] {
        std::wstring s_Command = L"\"" + (fs::path(std::getenv("SystemRoot") ? std::getenv("SystemRoot") : "C:\\Windows") / "System32\\tar.exe").wstring() +
            L"\" -a -c -f \"" + fs::path(s_Zip).wstring() + L"\" -C \"" + s_Folder.wstring() + L"\" .";
        STARTUPINFOW s_Startup { sizeof(s_Startup) };
        PROCESS_INFORMATION s_Process {};
        bool s_Zipped = false;

        if (CreateProcessW(nullptr, s_Command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s_Startup, &s_Process)) {
            DWORD s_Exit = 1;

            if (WaitForSingleObject(s_Process.hProcess, 60000) == WAIT_OBJECT_0 && GetExitCodeProcess(s_Process.hProcess, &s_Exit))
                s_Zipped = s_Exit == 0;

            CloseHandle(s_Process.hProcess);
            CloseHandle(s_Process.hThread);
        }

        std::error_code s_Ignored;
        const std::wstring s_Show = s_Zipped ? fs::path(s_Zip).wstring() : s_Folder.wstring();

        if (s_Zipped)
            fs::remove_all(s_Folder, s_Ignored);

        std::wstring s_Explorer = L"explorer.exe /select,\"" + s_Show + L"\"";
        STARTUPINFOW s_Startup2 { sizeof(s_Startup2) };
        PROCESS_INFORMATION s_Process2 {};

        if (CreateProcessW(nullptr, s_Explorer.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s_Startup2, &s_Process2)) {
            CloseHandle(s_Process2.hProcess);
            CloseHandle(s_Process2.hThread);
        }

        std::lock_guard s_Lock(s_State->mutex);
        s_State->text = s_Zipped ? "Saved " + fs::path(s_Zip).filename().string() + " (in Retail\\mods\\HitmanWoC-reports): send it with your bug report."
                                     : "Saved the folder " + s_Folder.filename().string() + " (in Retail\\mods\\HitmanWoC-reports): zip it and send it.";
    }).detach();
}

HitmanCoop::~HitmanCoop() {
    if (m_StartError.load()) return;
    Kit::ReleaseArt();
    PoseHook::Uninstall();
    CrashGuards::Uninstall();

    if (m_FrameUpdateRegistered && Globals::GameLoopManager) {
        const ZMemberDelegate<HitmanCoop, void(const SGameUpdateEvent&)> s_Delegate(this, &HitmanCoop::OnFrameUpdate);
        Globals::GameLoopManager->UnregisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdateAlways);
        const ZMemberDelegate<HitmanCoop, void(const SGameUpdateEvent&)> late(this,&HitmanCoop::OnLateCamera);
        Globals::GameLoopManager->UnregisterFrameUpdate(late,204,EUpdateMode::eUpdateAlways);
    }

    std::lock_guard s_Lock(m_SessionMutex);

    if (m_Session && m_Session->Active())
        m_Session->Leave("Game closed", Now());
}

void HitmanCoop::Init() {
    // The loader identifies plugins by filename. Check the directory as
    // well as the loaded module so a reversed load order is safe too.
    std::error_code ec;
    bool conflict=GetModuleHandleW(L"HitmanCoop.dll")!=nullptr;
    wchar_t exe[32768]{};
    const DWORD len=GetModuleFileNameW(nullptr,exe,DWORD(std::size(exe)));
    if (len && len<std::size(exe))
        conflict=conflict || std::filesystem::exists(std::filesystem::path(exe).parent_path()/L"mods"/L"HitmanCoop.dll",ec);
    if (conflict || ec || !len || len>=std::size(exe)) {
        const auto* error=conflict ?
            "Move HitmanCoop.dll out of Retail/mods. Enable only HitmanWoC and restart HITMAN." :
            "Cannot check Retail/mods for another co-op installation. Check folder access and restart HITMAN.";
        m_StartError.store(error);
        Logger::Error("[HitmanWoC] {}",error);
        return;
    }
    m_GameVersion = DetectGameVersion();
    m_LanAddress = coop::LocalLanAddress();
    m_TailscaleAddress = coop::LocalTailscaleAddress();
    LoadSettings();
    if (m_GameVersion!="unknown" && !m_AnyGameVersion && !GameSupported(m_GameVersion)) {
        const auto* error="This version of HITMAN is unsupported. Check the game and SDK versions before starting co-op.";
        m_StartError.store(error);
        Logger::Error("[HitmanWoC] {} Game {}",error,m_GameVersion);
        return;
    }
    const int s_Patches = CrashGuards::Install(m_GameVersion=="3.300.0");
    Logger::Info("[HitmanCoop] Game patches applied: {} of {} ({}).", s_Patches, CrashGuards::Count(), CrashGuards::Report());

    Hooks::ZEntitySceneContext_LoadScene->AddDetour(this, &HitmanCoop::OnLoadScene);
    if (Hooks::ZEntitySceneContext_SetLoadingStage)
        Hooks::ZEntitySceneContext_SetLoadingStage->AddDetour(this, &HitmanCoop::OnLoadingStage);
    Hooks::ZEntitySceneContext_ClearScene->AddDetour(this, &HitmanCoop::OnClearScene);
    Hooks::ZActor_YouGotHit->AddDetour(this, &HitmanCoop::OnActorHit);
    Hooks::ZHM5ItemWeapon_FireProjectiles->AddDetour(this, &HitmanCoop::OnFireProjectiles);
    Hooks::ZActor_SetOutfit->AddDetour(this, &HitmanCoop::OnActorSetOutfit);
    Hooks::ZKnowledge_SetGameTension->AddDetour(this, &HitmanCoop::OnSetGameTension);
    Hooks::ZAchievementManagerSimple_OnEventSent->AddDetour(this, &HitmanCoop::OnEventSent);
    Hooks::ZLevelManager_SetGameState->AddDetour(this, &HitmanCoop::OnSetGameState);
    if (Hooks::DrawScaleform) Hooks::DrawScaleform->AddDetour(this, &HitmanCoop::OnDrawGameUi);
    if (Hooks::ZGameLoopManager_ReleasePause)
        Hooks::ZGameLoopManager_ReleasePause->AddDetour(this,&HitmanCoop::OnReleaseMenu);
    Hooks::ZGameUIManagerEntity_TryOpenMenu->AddDetour(this, &HitmanCoop::OnTryOpenMenu);
    Hooks::ZApplicationEngineWin32_OnMainWindowActivated->AddDetour(this, &HitmanCoop::OnWindowActivated);
    // The script sync (WorldScript.h). [sync] scripted_actions = false: watched, never shared.
    WorldScript::SetShared(GetSettingBool("sync", "scripted_actions", true));
    m_LogGuardDetection = GetSettingBool("log", "guard_detection", false);
    Hooks::SignalOutputPin->AddDetour(this, &HitmanCoop::OnSignalOutputPin);
    if (Hooks::SignalInputPin)
        Hooks::SignalInputPin->AddDetour(this, &HitmanCoop::OnDeviceInput);
    m_World.m_EventHook = [this](const std::string& p_Name, const std::string& p_Json) { return OnTeamEvent(p_Name, p_Json); };

    m_TestInput=m_Test.Enabled();
    // The SDK exposes a typed action independently of its optional text converter.
    if (Hooks::ZDynamicPageController_HandleActionObject2)
        Hooks::ZDynamicPageController_HandleActionObject2->AddDetour(this,&HitmanCoop::OnMenuAction);
    if (Hooks::ZInputAction_Digital) Hooks::ZInputAction_Digital->AddDetour(this, &HitmanCoop::OnInputDigital);
    if (Hooks::ZInputAction_Analog) Hooks::ZInputAction_Analog->AddDetour(this, &HitmanCoop::OnInputAnalog);

    Logger::Info("[HitmanCoop] HITMAN: World of Cooperation {} by {} loaded (protocol {}), game version {}.", c_ModVersion, c_Author,
        coop::kProtocolVersion, m_GameVersion);

    // The log (see Log.h), for players and tests alike: what the mod did, and why, next to the
    // game's mods folder for a bug report. The last session's log, and its crash report if it had
    // one, are kept. A report older than that session's last log line is from an earlier session:
    // kept, not told.
    const std::string s_Dir = ModsFolder();
    m_LogPath = s_Dir + "HitmanWoC.log";
    std::error_code s_Error;
    const std::string s_Crash = s_Dir + "HitmanWoC-crash.txt";

    if (std::filesystem::exists(s_Crash, s_Error)) {
        const auto s_CrashTime = std::filesystem::last_write_time(s_Crash, s_Error);
        const auto s_LogTime = std::filesystem::last_write_time(m_LogPath, s_Error);
        const bool s_Recent = s_Error || s_CrashTime + std::chrono::seconds(2) >= s_LogTime;
        std::filesystem::rename(s_Crash, s_Dir + "HitmanWoC-crash-previous.txt", s_Error);

        if (!s_Error && s_Recent)
            m_PreviousCrash = "mods\\HitmanWoC-crash-previous.txt";
    }

    // The flight recorder a crash left behind is kept beside its report, as the report is.
    std::filesystem::rename(s_Dir + "HitmanWoC-blackbox-crash.txt", s_Dir + "HitmanWoC-blackbox-crash-previous.txt", s_Error);
    std::filesystem::rename(s_Dir + "HitmanWoC-crash.dmp", s_Dir + "HitmanWoC-crash-previous.dmp", s_Error);
    s_Error.clear();

    CoopLog::SetGameClock(&HitmanCoop::Now);
    BlackBox::SetClock(&HitmanCoop::Now);
    CoopLog::Open(m_LogPath, s_Dir + "HitmanWoC-previous.log");

    // Testing: the trace file gets every log line too (and the heartbeat, see OnFrameUpdate).
    if (m_Test.Enabled())
        CoopLog::SetMirror([this](const std::string& p_Line) { m_Test.Raw(p_Line); });

    m_World.SetTrace([](const std::string& p_Line) { CoopLog::Tagged(coop::LogLevel::Info, p_Line); });
    const std::string s_CrashHeader =  "HITMAN: World of Cooperation " + std::string(c_ModVersion) + " (" + c_BuildMark + "), game " + m_GameVersion;
    // [log] crash_dump = false: no minidump beside the crash report (it holds the game's memory).
    m_CrashDump = GetSettingBool("log", "crash_dump", false);
    CrashTrace::Install(m_Test.Enabled() ? m_Test.Path() + ".crash" : s_Crash, s_CrashHeader,
        m_Test.Enabled() ? m_Test.Path() + ".blackbox" : s_Dir + "HitmanWoC-blackbox-crash.txt", s_Dir + "HitmanWoC-crash.dmp", m_CrashDump);
    WriteLogHeader(s_Patches);
    CoopLog::Fmt(Hooks::ZDynamicPageController_HandleActionObject2 ? coop::LogLevel::Info : coop::LogLevel::Warn,
        "hub","controller registered=%d text converter=%d",
        int(Hooks::ZDynamicPageController_HandleActionObject2!=nullptr),
        int(Functions::ZDynamicObject_ToString && Functions::ZDynamicObject_ToString->Exists()));
    CoopLog::Fmt(coop::LogLevel::Info,"start","p27 native cloth bundles, recovery animation and spectator camera");
}

// The first lines of every log: everything about this PC and install a bug report needs, so nobody
// has to ask. Nothing that identifies the player (no paths under their user folder, no addresses).
void HitmanCoop::WriteLogHeader(int p_Patches) {
    using coop::LogLevel;
    CoopLog::Fmt(LogLevel::Info, "start", "HITMAN: World of Cooperation %s by %s, %s (ZHMModSDK %s), protocol %u, log level %s", c_ModVersion, c_Author,
        c_BuildMark, c_SdkName, coop::kProtocolVersion, ToLowerCopy(coop::LogLevelName(CoopLog::Level())).c_str());

    const std::string s_Game = GameFolder();
    std::error_code s_Error;
    const std::string s_Lower = ToLowerCopy(s_Game);
    const char* s_Store = s_Lower.find("steamapps") != std::string::npos ? "Steam" :
        std::filesystem::exists(s_Game + "..\\.egstore", s_Error) ? "Epic Games" :
        s_Lower.find("heroic") != std::string::npos ? "Epic Games (Heroic)" : "store not recognised";
    CoopLog::Fmt(LogLevel::Info, "start", "game %s, %s, running %s", m_GameVersion.c_str(), s_Store,
        GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") ? "under Wine/Proton" : "on Windows");

    // Windows itself (GetVersionEx lies to programs without a manifest).
    OSVERSIONINFOW s_Os { sizeof(s_Os) };
    using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    if (auto s_Rtl = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion")))
        s_Rtl(&s_Os);

    SYSTEM_INFO s_System;
    GetNativeSystemInfo(&s_System);
    MEMORYSTATUSEX s_Memory { sizeof(s_Memory) };
    GlobalMemoryStatusEx(&s_Memory);
    wchar_t s_LocaleW[LOCALE_NAME_MAX_LENGTH] {};
    GetUserDefaultLocaleName(s_LocaleW, LOCALE_NAME_MAX_LENGTH);
    char s_Locale[LOCALE_NAME_MAX_LENGTH * 2] {};
    WideCharToMultiByte(CP_UTF8, 0, s_LocaleW, -1, s_Locale, sizeof(s_Locale), nullptr, nullptr);
    CoopLog::Fmt(LogLevel::Info, "start", "Windows %lu.%lu build %lu, %lu CPU threads, %.1f GB memory (%.1f GB free), locale %s, %s", s_Os.dwMajorVersion,
        s_Os.dwMinorVersion, s_Os.dwBuildNumber, s_System.dwNumberOfProcessors, s_Memory.ullTotalPhys / 1073741824.0,
        s_Memory.ullAvailPhys / 1073741824.0, s_Locale, m_TailscaleAddress.empty() ? "no Tailscale" : "Tailscale on");

    // The mod loader, and the other mods it loads (a conflict shows here).
    CoopLog::Fmt(LogLevel::Info, "start", "mod loader ZHMModSDK.dll %s, dinput8.dll %s", FileVersionOf(s_Game + "ZHMModSDK.dll").c_str(),
        FileVersionOf(s_Game + "dinput8.dll").c_str());
    {
        std::ifstream s_Ini(s_Game + "mods.ini");
        std::string s_Line, s_Mods;

        while (std::getline(s_Ini, s_Line)) {
            const auto s_Open = s_Line.find('[');
            const auto s_Close = s_Line.find(']');

            if (s_Open != std::string::npos && s_Close != std::string::npos && s_Close > s_Open)
                s_Mods += (s_Mods.empty() ? "" : ", ") + s_Line.substr(s_Open + 1, s_Close - s_Open - 1);
        }

        CoopLog::Fmt(LogLevel::Info, "start", "mods.ini turns on: %s", s_Mods.empty() ? "(no mods.ini)" : s_Mods.c_str());
    }

    CoopLog::Fmt(LogLevel::Info, "start", "game patches: %d of %d (%s)", p_Patches, CrashGuards::Count(), CrashGuards::Report().c_str());
    // The game's own settings file, as the setup tuned it (made again here after a game update).
    CoopLog::Fmt(LogLevel::Info, "start", "game files: %s", GameTweaks::CheckAndHeal(s_Game).c_str());
    CoopLog::Fmt(LogLevel::Info, "start", "crash reports: %zu of the mod's functions can be named%s, a crash dump is %s", CrashTrace::SymbolCount(),
        CrashTrace::SymbolCount() ? "" : " (HitmanWoC.sym is missing: addresses only)", m_CrashDump ? "kept beside the report" : "off");

    if (!m_PreviousCrash.empty())
        CoopLog::Fmt(LogLevel::Warn, "start", "the last session ended in a crash: %s", m_PreviousCrash.c_str());
}

std::string HitmanCoop::FileVersionOf(const std::string& p_Path) {
    DWORD s_Handle = 0;
    const DWORD s_Size = GetFileVersionInfoSizeA(p_Path.c_str(), &s_Handle);

    if (s_Size == 0)
        return std::filesystem::exists(p_Path) ? "(no version)" : "(missing)";

    std::vector<uint8_t> s_Data(s_Size);
    VS_FIXEDFILEINFO* s_Info = nullptr;
    UINT s_InfoLen = 0;

    if (!GetFileVersionInfoA(p_Path.c_str(), 0, s_Size, s_Data.data()) ||
        !VerQueryValueA(s_Data.data(), "\\", reinterpret_cast<void**>(&s_Info), &s_InfoLen) || !s_Info)
        return "(no version)";

    char s_Version[64];
    std::snprintf(s_Version, sizeof(s_Version), "v%u.%u.%u.%u", HIWORD(s_Info->dwFileVersionMS), LOWORD(s_Info->dwFileVersionMS),
        HIWORD(s_Info->dwFileVersionLS), LOWORD(s_Info->dwFileVersionLS));
    return s_Version;
}

std::string HitmanCoop::GameFolder() {
    std::string s_Mods = ModsFolder();
    return s_Mods.substr(0, s_Mods.size() - std::string("mods\\").size());
}

void HitmanCoop::OnEngineInitialized() {
    if (m_StartError.load()) return;
    // Checked once the engine is up: some of these (the type registry) only exist from then on.
    m_Unsupported = MissingEngineParts();

    if (!m_Unsupported.empty()) {
        Logger::Error("[HitmanCoop] Co-op stays off: {}", UnsupportedText());
        m_World.Notify(UnsupportedText());
        m_Test.Trace("engine check: MISSING " + m_Unsupported);
    }
    else
        m_Test.Trace("engine check: everything co-op needs is there");

    if (!Globals::GameLoopManager)
        return;

    // eUpdateAlways keeps the connection alive while the game is paused or in menus.
    const ZMemberDelegate<HitmanCoop, void(const SGameUpdateEvent&)> s_Delegate(this, &HitmanCoop::OnFrameUpdate);
    Globals::GameLoopManager->RegisterFrameUpdate(s_Delegate, 1, EUpdateMode::eUpdateAlways);
    const ZMemberDelegate<HitmanCoop, void(const SGameUpdateEvent&)> late(this,&HitmanCoop::OnLateCamera);
    Globals::GameLoopManager->RegisterFrameUpdate(late,204,EUpdateMode::eUpdateAlways);
    m_FrameUpdateRegistered = true;
    m_Test.Trace("engine initialized, frame update registered");
}

double HitmanCoop::Now() {
    static const auto s_Frequency = [] {
        LARGE_INTEGER s_Value;
        QueryPerformanceFrequency(&s_Value);
        return static_cast<double>(s_Value.QuadPart);
    }();

    LARGE_INTEGER s_Counter;
    QueryPerformanceCounter(&s_Counter);
    return static_cast<double>(s_Counter.QuadPart) / s_Frequency;
}

std::string HitmanCoop::UnsupportedText() const {
    if (!m_WrongGame.empty())
        return m_WrongGame;

    return "HITMAN Co-op can't run on this game version (" + m_GameVersion + "): it lacks " + m_Unsupported +
        ". Update the game and the mod.";
}

std::string HitmanCoop::MissingEngineParts() {
    std::string s_Missing;
    const auto Need = [&](bool p_Found, const char* p_Name) {
        if (!p_Found)
            s_Missing += std::string(s_Missing.empty() ? "" : ", ") + p_Name;
    };

    Need(Globals::GameLoopManager != nullptr, "game loop");
    Need(Globals::TypeRegistry && *Globals::TypeRegistry, "type registry");
    Need(Globals::Hitman5Module != nullptr, "game module");
    Need(Globals::ActorManager != nullptr, "actor manager");
    Need(Globals::EntityManager != nullptr, "entity manager");
    Need(Globals::ResourceManager != nullptr, "resource manager");
    Need(Globals::ResourceContainer && *Globals::ResourceContainer, "resource container");
    Need(Globals::ContentKitManager != nullptr, "content kits");
    Need(Functions::ZEntityManager_NewEntity->Exists(), "entity spawning");
    Need(Functions::ZActor_SetOutfit->Exists(), "outfits");
    Need(Functions::ZActor_KillActor->Exists(), "NPC deaths");
    Need(Functions::ZDynamicObject_ToString->Exists(), "mission events");
    return s_Missing;
}

std::string HitmanCoop::DetectGameVersion() {
    wchar_t s_Path[MAX_PATH] {};

    if (!GetModuleFileNameW(nullptr, s_Path, MAX_PATH))
        return "unknown";

    DWORD s_Handle = 0;
    const DWORD s_Size = GetFileVersionInfoSizeW(s_Path, &s_Handle);

    if (s_Size == 0)
        return "unknown";

    std::vector<uint8_t> s_Data(s_Size);
    VS_FIXEDFILEINFO* s_Info = nullptr;
    UINT s_InfoLen = 0;

    if (!GetFileVersionInfoW(s_Path, 0, s_Size, s_Data.data()) ||
        !VerQueryValueW(s_Data.data(), L"\\", reinterpret_cast<void**>(&s_Info), &s_InfoLen) || !s_Info)
        return "unknown";

    char s_Version[64];
    std::snprintf(s_Version, sizeof(s_Version), "%u.%u.%u", HIWORD(s_Info->dwFileVersionMS),
        LOWORD(s_Info->dwFileVersionMS), HIWORD(s_Info->dwFileVersionLS));
    return s_Version;
}

void HitmanCoop::LoadSettings() {
    const ZString s_Name = GetSetting("general", "player_name", "Agent");
    const ZString s_Address = GetSetting("general", "last_address", "");
    const ZString s_Relay = GetSetting("general", "coop_server", COOP_DEFAULT_RELAY);

    strncpy_s(m_NameBuffer, s_Name.c_str(), _TRUNCATE);
    strncpy_s(m_AddressBuffer, s_Address.c_str(), _TRUNCATE);
    strncpy_s(m_RelayBuffer, s_Relay.c_str(), _TRUNCATE);

    m_Port = static_cast<int>(GetSettingInt("general", "port", coop::kDefaultPort));
    m_FollowHost = GetSettingBool("general", "follow_host_mission", true);
    m_CorrectNpcs = GetSettingBool("npcs", "correct_drift", true);
    m_LocalBubble = static_cast<float>(GetSettingDouble("npcs", "local_bubble_metres", 25.0));

    // 8 m (the old default) let you watch NPCs 10-20 m away slide through walls towards the
    // host's copies: saved 8s move up to the new default.
    if (m_LocalBubble > 7.99f && m_LocalBubble < 8.01f)
        m_LocalBubble = 25.f;

    // Older builds stored the effective language on every settings save.
    // Treat that bit as a startup hint, never a permanent override of auto.
    m_InitialEnglish=GetSettingBool("general","english_ui",Woc::defaultEnglish);
    m_LanguageChoice=Woc::Preference(GetSetting("general","ui_language","auto").c_str());
    Woc::english.store(Woc::UseEnglish(m_LanguageChoice,Woc::Language::Game,m_InitialEnglish));
    m_AnyGameVersion = GetSettingBool("general", "any_game_version", false);

    // How much the log says (Log.h): info, or debug/trace ("verbose") for chasing a bug.
    if (coop::LogLevel s_Level; coop::ParseLogLevel(GetSetting("log", "level", "info").c_str(), s_Level))
        m_LogLevel = static_cast<int>(s_Level);

    m_LogAddresses = GetSettingBool("log", "show_addresses", false);
    CoopLog::SetLevel(static_cast<coop::LogLevel>(m_LogLevel));
    CoopLog::SetShowAddresses(m_LogAddresses);
    m_ShowHud = GetSettingBool("general", "show_hud", true);
    m_HideNicknames=GetSettingBool("general","hide_nicknames",false);
    for (size_t i=0;i<m_FieldLayout.panel.size();++i) {
        const auto key=std::string(m_FieldLayout.keys[i]);
        auto& point=m_FieldLayout.panel[i];
        point.x=static_cast<float>(GetSettingDouble("hud_positions",ZString(key+"_x"),-1));
        point.y=static_cast<float>(GetSettingDouble("hud_positions",ZString(key+"_y"),-1));
        if (!point.Set()) point={};
    }
    m_ShowNameTag = GetSettingBool("general", "show_name_tag", true);
    m_ShowMarks = GetSettingBool("general", "show_marks", true);
    m_PauseTogether = false; // old profiles may still request a shared pause
    m_AutoReconnect = GetSettingBool("general", "auto_reconnect", true);
    m_HidePartnerKills = GetSettingBool("online", "hide_partner_kills_from_game", false);
    m_ShowRadar = GetSettingBool("general", "show_radar", true);
    m_PartnerEffectsSound=GetSettingBool("general","partner_effects_sound",true);
    m_Hotkeys = GetSettingBool("general", "hotkeys", true);
    m_WaitForPartner = GetSettingBool("general", "start_together", true);
    m_HudCorner = std::clamp(static_cast<int>(GetSettingInt("general", "hud_corner", 0)), 0, 3);
    // The partner's silhouette in Instinct (a glow type of the game's; 0 off).
    m_World.SetPartnerGlow(std::clamp(static_cast<int>(GetSettingInt("partner", "instinct_glow", -1)), -1, 29));
    m_ShowSilhouette = GetSettingBool("partner", "instinct_silhouette", true);
    {
        // Steam friends played with, most recent first ("id,id,...").
        m_PlayedWith.clear();
        const std::string s_List = GetSetting("steam", "played_with", "").c_str();
        size_t i = 0;

        while (i < s_List.size()) {
            const size_t s_End = std::min(s_List.find(',', i), s_List.size());
            if (const uint64_t s_Id = std::strtoull(s_List.substr(i, s_End - i).c_str(), nullptr, 10))
                m_PlayedWith.push_back(s_Id);
            i = s_End + 1;
        }

        SteamLink::SetPlayedWith(m_PlayedWith);
    }
    m_World.SetInstinctToggle(GetSettingBool("partner", "instinct_toggle", false));
    m_HudScale = std::clamp(static_cast<float>(GetSettingDouble("general", "hud_scale", 1.0)), 0.75f, 1.75f);
    m_HudOpacity = std::clamp(static_cast<float>(GetSettingDouble("general", "hud_opacity", 0.68)), 0.f, 1.f);
    m_ShowCompass = GetSettingBool("general", "show_compass", false);
    m_TargetAssist = GetSettingBool("general", "target_assist", false);
    m_Streamer = GetSettingBool("general", "streamer_mode", false);
    m_AutoCopyCode = GetSettingBool("general", "copy_join_code", true);
    m_Feet = GetSettingBool("general", "feet", false);
    m_ColourBlind = GetSettingBool("general", "colour_blind", false);
    m_MapNoPause = GetSettingBool("general", "partner_map_no_pause", false);
    m_OverlayScale = std::clamp(static_cast<float>(GetSettingDouble("general", "overlay_scale", 1.0)), 0.75f, 2.f);
    m_WindowScale = std::clamp(static_cast<float>(GetSettingDouble("general", "window_scale", 1.0)), 0.8f, 1.6f);
    m_RadarRange = std::clamp(static_cast<int>(GetSettingInt("general", "radar_range", 0)), 0, 2);
    // Migrate the original stock pair together. Preserve individually tuned layouts.
    if (GetSettingInt("general","field_layout",0)<75 && m_HudOpacity==.45f && m_RadarRange==1) {
        m_HudOpacity=.68f;
        m_RadarRange=0;
    }
    m_RadarSize = std::clamp(static_cast<float>(GetSettingDouble("general", "radar_size", 1.0)), 0.6f, 2.f);
    m_MarkSeconds = std::clamp(static_cast<int>(GetSettingInt("marks", "seconds", 20)), 10, 120);
    m_SyncQuality = std::clamp(static_cast<int>(GetSettingInt("npcs", "sync_quality", 1)), 0, 2);

    const uint32_t s_Colour = static_cast<uint32_t>(GetSettingInt("general", "colour", 0x6EC8FF)) & 0xFFFFFF;
    m_Colour[0] = ((s_Colour >> 16) & 0xFF) / 255.f;
    m_Colour[1] = ((s_Colour >> 8) & 0xFF) / 255.f;
    m_Colour[2] = (s_Colour & 0xFF) / 255.f;

    const bool currentChatKey=GetSettingInt("hotkeys","chat_binding_version",0)>=1;

    for (int i = 0; i < Hotkeys::c_Count; ++i) {
        const auto s_Action = static_cast<Hotkeys::Action>(i);
        const auto& s_Info = Hotkeys::Describe(s_Action);
        std::string s_Fallback = s_Info.fallback;

        const ZString s_Text = GetSetting("hotkeys", ZString(std::string(std::string("key_") + s_Info.key)), ZString(std::string(s_Fallback)));
        Hotkeys::Bind s_Bind;
        Hotkeys::Parse(std::string(s_Text.c_str(), s_Text.size()), s_Bind);
        Hotkeys::Set(s_Action, Hotkeys::Configured(s_Action,s_Bind,currentChatKey));
    }

    {
        const ZString s_Recent = GetSetting("general", "recent_joins", "");
        std::istringstream s_List(std::string(s_Recent.c_str(), s_Recent.size()));

        for (std::string s_Item; std::getline(s_List, s_Item, ';') && m_RecentJoins.size() < 5;)
            if (!s_Item.empty())
                m_RecentJoins.push_back(s_Item);
    }

    m_Record.missions = static_cast<int>(GetSettingInt("record", "missions", 0));
    m_Record.silentAssassins = static_cast<int>(GetSettingInt("record", "silent_assassins", 0));
    m_Record.kills = static_cast<int>(GetSettingInt("record", "kills", 0));
    m_Record.targets = static_cast<int>(GetSettingInt("record", "targets", 0));
    m_Record.knockouts = static_cast<int>(GetSettingInt("record", "knockouts", 0));
    m_Record.seconds = GetSettingDouble("record", "seconds_together", 0.0);

    ApplySettings();

#if defined(WOC_DEVELOPER_CHANNEL)
    const ZString s_TestControl = GetSetting("general", "test_control", "");
    m_Test.SetPath(std::string(s_TestControl.c_str(), s_TestControl.size()));

    if (m_Test.Enabled())
        Logger::Info("[HitmanCoop] Test channel on: {}", s_TestControl.c_str());
#endif
}

void HitmanCoop::ApplySettings() {
    m_PauseTogetherSetting = m_PauseTogether;
    m_AutoReconnectSetting = m_AutoReconnect;
    m_FollowHostSetting = m_FollowHost;
    m_CorrectNpcsSetting = m_CorrectNpcs;
    m_LocalBubbleSetting = m_LocalBubble;
    m_PartnerEffectsSetting=m_PartnerEffectsSound;
    m_HotkeysSetting = m_Hotkeys;
    m_WaitForPartnerSetting = m_WaitForPartner;
    m_StreamerSetting = m_Streamer;
    m_MapNoPauseSetting = m_MapNoPause;
    m_TargetAssistSetting = m_TargetAssist;
    m_FeetSetting = m_Feet;
    m_SyncQualitySetting = m_SyncQuality;
    m_MarkSecondsSetting = m_MarkSeconds;

    const auto Byte = [](float p_Value) { return static_cast<uint32_t>(std::clamp(p_Value, 0.f, 1.f) * 255.f + 0.5f); };
    m_ColourSetting = (Byte(m_Colour[0]) << 16) | (Byte(m_Colour[1]) << 8) | Byte(m_Colour[2]);

}

// UI thread only (it reads the UI's own values).
void HitmanCoop::SaveSettings() {
    SetSetting("general", "player_name", m_NameBuffer);
    SetSetting("general", "last_address", m_AddressBuffer);
    SetSetting("general", "coop_server", m_RelayBuffer);
    SetSettingInt("general", "port", m_Port);
    SetSettingBool("general", "follow_host_mission", m_FollowHost);
    SetSettingBool("npcs", "correct_drift", m_CorrectNpcs);
    SetSettingDouble("npcs", "local_bubble_metres", m_LocalBubble);
    SetSettingBool("general", "show_hud", m_ShowHud);
    SetSettingBool("general","hide_nicknames",m_HideNicknames);
    for (size_t i=0;i<m_FieldLayout.panel.size();++i) {
        const auto key=std::string(m_FieldLayout.keys[i]);
        const auto point=m_FieldLayout.panel[i];
        SetSettingDouble("hud_positions",ZString(key+"_x"),point.x);
        SetSettingDouble("hud_positions",ZString(key+"_y"),point.y);
    }
    SetSettingBool("general", "show_name_tag", m_ShowNameTag);
    SetSettingBool("partner", "instinct_silhouette", m_ShowSilhouette);
    {
        std::string s_List;

        for (const uint64_t s_Id : m_PlayedWith)
            s_List += (s_List.empty() ? "" : ",") + std::to_string(s_Id);

        SetSetting("steam", "played_with", s_List);
    }
    SetSettingBool("partner", "instinct_toggle", m_World.m_InstinctToggle);
    SetSetting("general","ui_language",ZString(std::string(Woc::Code(m_LanguageChoice))));
    SetSettingBool("general","english_ui",Woc::English());
    {
        char s_Level[16];
        strncpy_s(s_Level, ToLowerCopy(coop::LogLevelName(static_cast<coop::LogLevel>(m_LogLevel))).c_str(), _TRUNCATE);
        SetSetting("log", "level", s_Level);
    }
    SetSettingBool("log", "show_addresses", m_LogAddresses);
    SetSettingBool("general", "show_marks", m_ShowMarks);
    SetSettingBool("general", "pause_together", m_PauseTogether);
    SetSettingBool("general", "auto_reconnect", m_AutoReconnect);
    SetSettingBool("general", "show_radar", m_ShowRadar);
    SetSettingBool("general","partner_effects_sound",m_PartnerEffectsSound);
    SetSettingBool("general", "hotkeys", m_Hotkeys);
    SetSettingBool("general", "start_together", m_WaitForPartner);
    SetSettingInt("general", "hud_corner", m_HudCorner);
    SetSettingDouble("general", "hud_scale", m_HudScale);
    SetSettingInt("general", "field_layout", 75);
    SetSettingDouble("general", "hud_opacity", m_HudOpacity);
    SetSettingBool("general", "show_compass", m_ShowCompass);
    SetSettingBool("general", "target_assist", m_TargetAssist);
    SetSettingBool("general", "streamer_mode", m_Streamer);
    SetSettingBool("general", "copy_join_code", m_AutoCopyCode);
    SetSettingBool("general", "feet", m_Feet);
    SetSettingBool("general", "colour_blind", m_ColourBlind);
    SetSettingBool("general", "partner_map_no_pause", m_MapNoPause);
    SetSettingDouble("general", "overlay_scale", m_OverlayScale);
    SetSettingDouble("general", "window_scale", m_WindowScale);
    SetSettingInt("general", "radar_range", m_RadarRange);
    SetSettingDouble("general", "radar_size", m_RadarSize);
    SetSettingInt("marks", "seconds", m_MarkSeconds);
    SetSettingInt("npcs", "sync_quality", m_SyncQuality);
    SetSettingInt("general", "colour", static_cast<int64_t>(m_ColourSetting.load()));

    for (int i = 0; i < Hotkeys::c_Count; ++i) {
        const auto s_Action = static_cast<Hotkeys::Action>(i);
        const std::string s_Name = Hotkeys::Name(Hotkeys::Get(s_Action));
        SetSetting("hotkeys", ZString(std::string(std::string("key_") + Hotkeys::Describe(s_Action).key)), ZString(std::string(s_Name.empty() ? std::string("OFF") : s_Name)));
    }

    SetSettingInt("hotkeys","chat_binding_version",1);
    std::string s_Recent;

    for (const auto& s_Item : m_RecentJoins)
        s_Recent += (s_Recent.empty() ? "" : ";") + s_Item;

    SetSetting("general", "recent_joins", ZString(std::string(s_Recent)));

    Record s_Record;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Record = m_Record;
    }

    SetSettingInt("record", "missions", s_Record.missions);
    SetSettingInt("record", "silent_assassins", s_Record.silentAssassins);
    SetSettingInt("record", "kills", s_Record.kills);
    SetSettingInt("record", "targets", s_Record.targets);
    SetSettingInt("record", "knockouts", s_Record.knockouts);
    SetSettingDouble("record", "seconds_together", s_Record.seconds);
}

void HitmanCoop::RememberJoin(const std::string& p_Address) {
    std::string s_Clean;

    for (const char c : p_Address)
        if (static_cast<unsigned char>(c) > 0x20 && c != ';')
            s_Clean += c;

    if (s_Clean.empty())
        return;

    std::erase(m_RecentJoins, s_Clean);
    m_RecentJoins.insert(m_RecentJoins.begin(), s_Clean);

    if (m_RecentJoins.size() > 5)
        m_RecentJoins.resize(5);
}

bool HitmanCoop::KeyAllowed() const {
    // Only while the game has the focus, nobody is typing (a letter key in the chat box), and no
    // game menu is open (a click in the pause menu isn't a mark).
    DWORD s_Process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &s_Process);
    return s_Process == GetCurrentProcessId() && m_WindowActive && !m_World.chatInput.Blocks(GetTickCount64()) &&
        !m_WantText && !m_OverlayOpen && !GamePause::MenuOpen();
}

void HitmanCoop::PushCommand(const Command& p_Command) {
    std::lock_guard s_Lock(m_CommandMutex);
    m_Commands.push_back(p_Command);
}

// Claim the key before ticking assistance, spectator controls or team shortcuts.
void HitmanCoop::PollChatShortcut() {
    using Hotkeys::Action;
    const auto key=Hotkeys::Get(Action::OpenChat);
    const bool down=m_WindowActive && Hotkeys::Down(key);
    auto& edge=m_BindDown[static_cast<int>(Action::OpenChat)];
    if (!edge.Press(down,down && m_HotkeysSetting && KeyAllowed())) return;
    if (m_FrameStatus.state!=coop::SessionState::Connected || !m_World.IsInScene()) return;
    const auto scope=m_NativeHub.Token();
    if (coop::hub::Page(scope)!=coop::hub::Surface::Closed) return;
    if (!key.mods) for (int i=0;i<Hotkeys::c_Count;++i) {
        const auto other=Hotkeys::Get(static_cast<Action>(i));
        if (other.vk==key.vk && other.mods && Hotkeys::Down(other)) return;
    }
    m_World.chatInput.Hold(GetTickCount64());
    m_ChatRequested=scope;
}

void HitmanCoop::UpdateHotkeys(double p_Now) {
    using Hotkeys::Action;
    const bool s_Allowed = m_HotkeysSetting && KeyAllowed();
    std::array<Hotkeys::Bind, Hotkeys::c_Count> s_Binds;
    std::array<bool, Hotkeys::c_Count> s_Down {};

    for (int i = 0; i < Hotkeys::c_Count; ++i) {
        s_Binds[i] = Hotkeys::Get(static_cast<Action>(i));
        s_Down[i] = m_WindowActive && Hotkeys::Down(s_Binds[i]);
    }

    const int link=static_cast<int>(Action::TeamLink);
    bool available=s_Allowed && !m_HideOverlay && m_FrameStatus.synced && !m_FrameStatus.down &&
        !m_FrameStatus.spectating && m_World.IsInScene() && coop::hub::Page(m_NativeHub.Token())==coop::hub::Surface::Closed;
    for (int j=0;j<Hotkeys::c_Count;++j)
        if (j!=link && s_Down[j] && s_Binds[j].vk==s_Binds[link].vk && s_Binds[j].mods>=s_Binds[link].mods)
            available=false;
    UpdateTeamLink(available,s_Down[link] || (!m_WindowActive && Hotkeys::Down(s_Binds[link])),p_Now);
    for (int i = 0; i < Hotkeys::c_Count; ++i) {
        if (i==link || i==static_cast<int>(Action::OpenChat) || !m_BindDown[i].Press(s_Down[i],s_Allowed))
            continue;

        // A key also bound with a modifier: with that modifier held, only that binding counts.
        bool s_Shadowed = false;

        for (int j = 0; j < Hotkeys::c_Count && s_Binds[i].mods == 0; ++j)
            s_Shadowed |= j != i && s_Binds[j].vk == s_Binds[i].vk && s_Binds[j].mods != 0 && s_Down[j];

        if (s_Shadowed)
            continue;

        const auto s_Action = static_cast<Action>(i);

        // Showing and hiding works any time; the rest needs a partner.
        if (s_Action == Action::ToggleHud)
            m_ToggleHudAsked = true;
        else if (s_Action == Action::ToggleRadar)
            m_ToggleRadarAsked = true;
        else if (s_Action == Action::HideOverlay) {
            m_HideOverlay = !m_HideOverlay;
        }
    }
}

void HitmanCoop::UpdateTeamLink(bool allowed,bool down,double now) {
    using namespace coop::team;
    if (m_FrameStatus.state!=coop::SessionState::Connected)
        m_ReadyAskedAt=m_PartnerAskedReadyAt=m_CountdownEnd=-100.;
    if (!m_FrameStatus.synced) m_World.ResetTeamLink();
    const auto visit=m_NativeHub.Token();
    const bool cancelled=m_LinkCancelled.exchange(false) || visit!=m_LinkVisit || m_FrameStatus.epoch!=m_LinkEpoch;
    m_LinkVisit=visit;
    m_LinkEpoch=m_FrameStatus.epoch;
    const auto key=[](int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;};
    const auto arrows=(key(VK_UP)?Link::Up:0u)|(key(VK_DOWN)?Link::Down:0u)|
                      (key(VK_LEFT)?Link::Left:0u)|(key(VK_RIGHT)?Link::Right:0u);
    const auto choice=m_Link.Step(GetTickCount64(),allowed,down,arrows,cancelled || key(VK_ESCAPE));
    m_LinkView.store(m_Link.visible);
    switch(choice) {
    case Choice::Focus: MarkAimed(false); break;
    case Choice::Danger: MarkAimed(true); break;
    case Choice::Hold: SendSignal(now,int(Status::Hold)); break;
    case Choice::Assist: SendSignal(now,int(Status::Assist)); break;
    case Choice::Confirm:
        if (now-m_PartnerAskedReadyAt<60.) ReadyCheck(now);
        else SendSignal(now,int(Status::Confirm));
        break;
    default: break;
    }
}

void HitmanCoop::MarkAimed(bool danger) {
    if (!m_Session || !m_Session->Synced() || !m_World.IsInScene()) return;
    uint64_t id=0;
    coop::Vec3 point;
    std::string label;
    if (!m_World.PickAimed(id,point,label)) return;
    if (!danger && m_World.HasFocus(id,point)) {
        m_World.RemoveMark(true,id,point);
        m_Session->SendMark(id,point,coop::MarkKind_Remove);
        return;
    }
    m_World.AddMark(id,point,true,id?label:std::string{},danger);
    m_Session->SendMark(id,point,danger?coop::MarkKind_Danger:coop::MarkKind_Normal);
}

// The partner's teamwork events (see the Coop_* names below); false for any other event.
bool HitmanCoop::OnTeamEvent(const std::string& p_Name, const std::string& p_Json) {
    const double s_Now = Now();
    const std::string& s_Partner = m_FrameStatus.peerName.empty() ? std::string("Your partner") : m_FrameStatus.peerName;
    if (p_Name=="Coop_ReadyCheck") {
        m_PartnerAskedReadyAt=s_Now;
        return true;
    }
    if (p_Name=="Coop_Ready") {
        m_ReadyAskedAt=-100.;
        m_World.m_PartnerSignal=int(coop::team::Status::Confirm);
        m_World.m_PartnerSignalAt=s_Now;
        return true;
    }

    if (p_Name == "Coop_Countdown") {
        // Started when they sent it: half a round trip ago, so both reach zero together.
        const double s_Seconds = std::clamp(std::atof(p_Json.c_str()), 1.0, 10.0);
        m_CountdownEnd = s_Now + s_Seconds - std::clamp(m_FrameStatus.stats.rttMs / 2000.0, 0.0, 0.5);
        return true;
    }

    if (p_Name=="WoC_Link") {
        const auto state=coop::team::Read(p_Json);
        if (state>=0) {
            m_World.m_PartnerSignal=state;
            m_World.m_PartnerSignalAt=s_Now;
        }
        return true;
    }

    if (p_Name == "Coop_Account") {
        if (const std::string s_Warning = OnlineWatch::CheckPartnerAccount(p_Json, s_Partner); !s_Warning.empty()) {
            AppendLog("online: " + s_Warning);
            m_World.Notify(s_Warning);
        }

        return true;
    }

    return false;
}

void HitmanCoop::ReadyCheck(double p_Now) {
    if (!m_Session || m_FrameStatus.state != coop::SessionState::Connected)
        return;

    // Answering theirs, or asking (once every few seconds).
    if (p_Now - m_PartnerAskedReadyAt < 60.0) {
        m_PartnerAskedReadyAt = -100.0;
        m_Session->SendMissionEvent("Coop_Ready", "");
        return;
    }

    if (p_Now - m_ReadyAskedAt < 5.0)
        return;

    m_ReadyAskedAt = p_Now;
    m_Session->SendMissionEvent("Coop_ReadyCheck", "");
}

void HitmanCoop::StartCountdown(double p_Now) {
    if (!m_Session || m_FrameStatus.state != coop::SessionState::Connected || p_Now - m_LastCountdown < 5.0)
        return;

    m_LastCountdown = p_Now;
    m_CountdownEnd = p_Now + 3.0;
    m_Session->SendMissionEvent("Coop_Countdown", "3");
}

void HitmanCoop::SendSignal(double p_Now, int p_Signal) {
    if (!m_Session || !m_Session->Synced() || p_Signal<0 || p_Signal>=int(coop::team::Status::Count) ||
        p_Now-m_LastSignal<.4) return;
    m_LastSignal=p_Now;
    m_Session->SendMissionEvent("WoC_Link",std::string(coop::team::Tokens[p_Signal]));
}

void HitmanCoop::UpdateReconnect(double p_Now) {
    if (!m_Session)
        return;

    const auto s_Status = m_Session->Status();

    if (s_Status.state == coop::SessionState::Connected) {
        if (m_Reconnecting)
            m_World.Notify("Reconnected.");

        m_Reconnecting = false;
        m_ReconnectAttempt = 0;
        m_ReconnectAt = 0.0;
        m_JoinedOnce = m_LastJoin.has_value();
        return;
    }

    if (s_Status.state != coop::SessionState::Failed)
        return; // still connecting: wait for how it ends

    // A dropped connection to a host we were playing with (not a refusal, not leaving) comes back
    // by itself: up to 6 tries in about a minute.
    constexpr double c_Waits[] = { 2.0, 4.0, 6.0, 10.0, 15.0, 20.0 };
    constexpr int c_Tries = static_cast<int>(sizeof(c_Waits) / sizeof(c_Waits[0]));

    if (!s_Status.lostConnection || !m_LastJoin || !m_JoinedOnce || !m_AutoReconnectSetting || m_ReconnectAttempt >= c_Tries) {
        m_Reconnecting = false;
        return;
    }

    if (m_ReconnectAt <= 0.0) {
        m_Reconnecting = true;
        m_ReconnectAt = p_Now + c_Waits[m_ReconnectAttempt];
        m_World.Notify("Connection lost. Reconnecting in " +
            std::to_string(static_cast<int>(c_Waits[m_ReconnectAttempt])) + " s (try " + std::to_string(m_ReconnectAttempt + 1) +
            " of " + std::to_string(c_Tries) + ")...");
        return;
    }

    if (p_Now >= m_ReconnectAt) {
        ++m_ReconnectAttempt;
        m_ReconnectAt = 0.0;
        PushCommand({ Command::Kind::Join, m_LastJoin->address, 0, m_LastJoin->name, m_LastJoin->relay });
    }
}

void HitmanCoop::UpdateBusy(double p_Now, double p_FrameGap) {
    if (p_FrameGap > 0.5)
        m_SmoothSince = p_Now;

    // A load we told the partner about is over once frames have come smoothly for 2 s in a loaded scene.
    if (m_BusyTold && p_Now - m_BusyToldAt > 2.0 && p_Now - m_SmoothSince > 2.0 && *Globals::ApplicationEngineWin32 &&
        (*Globals::ApplicationEngineWin32)->m_bSceneLoaded) {
        m_BusyTold = false;

        if (m_Session)
            m_Session->NotifyBusy(p_Now, 0);
    }
}

#include "CoopSlots.inl"

void HitmanCoop::UpdateLoadStage(double p_Now) {
    const int s_State = m_LevelState;

    if (s_State == m_LevelStateTold)
        return;

    m_LevelStateTold = s_State;
    using State = ZLevelManager::EGameState;
    uint8_t s_Stage = coop::LoadStage_None;

    switch (static_cast<State>(s_State)) {
        case State::EGS_PreloadAssets:
        case State::EGS_WaitingForLoadVideo:
        case State::EGS_Precaching:
        case State::EGS_WaitingForPrecache: s_Stage = coop::LoadStage_Loading; break;
        case State::EGS_Preparing:
        case State::EGS_LoadSaveGame: s_Stage = coop::LoadStage_Preparing; break;
        case State::EGS_Activating:
        case State::EGS_ActivatedStart:
        case State::EGS_Activated: s_Stage = coop::LoadStage_Activating; break;
        case State::EGS_Playing: s_Stage = coop::LoadStage_None; break;
        case State::EGS_Deactivating: s_Stage = coop::LoadStage_Clearing; break;
        default: return;
    }

    m_Test.Trace("level: state " + std::to_string(s_State));

    if (!m_Session)
        return;

    // Playing: the load is over, the partner stops waiting at once (not 2 s of smooth frames later).
    if (s_Stage == coop::LoadStage_None) {
        if (m_BusyTold) {
            m_BusyTold = false;
            m_Session->NotifyBusy(p_Now, 0);
        }

        return;
    }

    // Still loading: the partner keeps waiting, and sees how far along it is.
    m_Session->NotifyBusy(p_Now, 120, s_Stage, m_World.CurrentScene().scene);
    m_BusyTold = true;
    m_BusyToldAt = p_Now;
}

void HitmanCoop::UpdatePlayerState() {
    coop::MsgPlayerState s_State = m_Tally.State();
    const int s_Menu = m_LastMenu;
    m_World.SetLocalPauseMenu(s_Menu == static_cast<int>(EGameUIMenu::eUIMenu_PauseMenu));

    // A menu that pauses the game (the map, the notebook, the pause menu): which one it is.
    if (m_World.IsInScene() && GamePause::MenuOpen()) {
        s_State.menu = static_cast<uint8_t>(s_Menu >= 0 && s_Menu < static_cast<int>(std::size(c_MenuNamesForUi())) ? s_Menu + 1 :
            0);
    }

    // Tabbed out: the game's own notice, or another window in front.
    DWORD s_Process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &s_Process);

    if (!m_WindowActive || s_Process != GetCurrentProcessId())
        s_State.flags |= coop::PlayerFlag_Away;

    s_State.colour = m_ColourSetting;
    if (m_Session->Synced() && !m_Session->ObserverOnly()) s_State.heldItem = m_World.LocalHeldItem();
    s_State.health = m_World.LocalHealth();
    m_Session->SetLocalPlayerState(s_State);
}

void HitmanCoop::ShowDebrief() {
    const auto& s_Ours = m_Tally.State().stats;
    const auto& s_Status = m_FrameStatus;

    // The summary panel, and the co-op record when it was a mission together.
    {
        const std::string s_Broken = coop::GameEvents::SilentAssassinBroken(m_Tally.State(), s_Status.peerStateKnown ? s_Status.peerState : coop::MsgPlayerState {},s_Status.teamRating);
        std::lock_guard s_Lock(m_StatusMutex);
        m_Summary.at = Now();
        m_Summary.seconds = Now() - m_MissionStart;
        m_Summary.ours = m_Tally.State();
        m_Summary.theirs = s_Status.peerState;
        m_Summary.theirsKnown = s_Status.peerStateKnown;
        m_Summary.nativeRating = s_Status.teamRating!=0;
        m_Summary.partner = s_Status.peerName;
        m_Summary.silentAssassin = s_Broken;

        if (s_Status.synced && !m_TestPartner) {
            ++m_Record.missions;
            m_Record.silentAssassins += s_Broken.empty() ? 1 : 0;
            m_Record.kills += s_Ours.kills;
            m_Record.targets += s_Ours.targets;
            m_Record.knockouts += s_Ours.knockouts;
            m_SaveRequested = true;
        }
    }

    char s_Line[320];
    std::snprintf(s_Line, sizeof(s_Line), "Mission complete in %s. You: %u kills (%u targets), %u knocked out, spotted %u times.",
        Clock(Now() - m_MissionStart).c_str(), s_Ours.kills, s_Ours.targets, s_Ours.knockouts, s_Ours.spotted);
    m_World.Notify(s_Line);

    if (s_Status.peerStateKnown) {
        const auto& s_Theirs = s_Status.peerState.stats;
        std::snprintf(s_Line, sizeof(s_Line), "%s: %u kills (%u targets), %u knocked out, spotted %u times.", s_Status.peerName.c_str(),
            s_Theirs.kills, s_Theirs.targets, s_Theirs.knockouts, s_Theirs.spotted);
        m_World.Notify(s_Line);

        const std::string s_Broken = coop::GameEvents::SilentAssassinBroken(m_Tally.State(), s_Status.peerState,s_Status.teamRating);
        m_World.Notify(s_Broken.empty() ? "Team Silent Assassin: kept, as far as co-op can tell." :
            "Team Silent Assassin: lost (" + s_Broken + ").");
    }
}

void HitmanCoop::UpdateWaitForPartner(double p_Now, const coop::SessionStatus& p_Status) {
    const bool s_Connected = p_Status.state == coop::SessionState::Connected;

    if (p_Status.peerBusy)
        m_PeerBusySeenAt = p_Now;

    // The partner's game is loading this same location (they are coming), as our mission begins.
    const coop::SceneDesc s_Theirs { p_Status.peerBusyScene, {}, {} };
    const bool s_Coming = s_Connected && p_Status.peerBusy && p_Status.peerBusyStage != coop::LoadStage_Clearing &&
        s_Theirs.SameLocationAs(m_World.CurrentScene());

    if (!m_Waiting && m_WaitForPartnerSetting && m_World.IsInScene() && !p_Status.synced && p_Now < m_WaitEligibleUntil && s_Coming) {
        m_Waiting = true;
        m_WaitStart = p_Now;
        m_SkipWait = false;
        m_World.Notify(Woc::Text("Ожидание игрока ", "Waiting for ") + p_Status.peerName +
            Woc::Text(". Для старта откройте сведения о сеансе.", ". Open Session details to start."));
    }

    if (m_Waiting) {
        std::string s_Why;

        if (p_Status.synced)
            s_Why = p_Status.peerName + Woc::Text(" в игре. Начинаем.", " is in. Go!");
        else if (!s_Connected || !m_World.IsInScene())
            s_Why = " ";
        else if (m_SkipWait || !m_WaitForPartnerSetting.load())
            s_Why = Woc::Text("Ожидание отключено. Начинаем.", "Starting without waiting.");
        else if (p_Now - m_WaitStart > c_WaitMax)
            s_Why = Woc::Text("Время ожидания истекло. Начинаем.", "Wait timed out. Starting now.");
        else if (p_Now - m_PeerBusySeenAt > 8.0)
            s_Why = Woc::Text("Напарник загрузил другую локацию. Начинаем.", "Partner loaded another location. Starting now.");

        if (!s_Why.empty()) {
            m_Waiting = false;
            m_WaitEligibleUntil = 0.0;

            if (s_Why != " ")
                m_World.Notify(s_Why);
        }
    }

    GamePause::SetWaitPause(m_Waiting);
}

void HitmanCoop::ProcessCommands(double p_Now) {
    std::vector<Command> s_Commands;

    {
        std::lock_guard s_Lock(m_CommandMutex);
        s_Commands.swap(m_Commands);
    }

    for (const auto& s_Command : s_Commands) {
        if (s_Command.kind==Command::Kind::Chat && s_Command.menuToken) {
            if (s_Command.menuToken!=m_NativeHub.Token() ||
                coop::hub::Page(s_Command.menuToken)!=coop::hub::Surface::Closed ||
                !m_World.IsInScene()) continue;
        } else if (!m_NativeHub.Valid(s_Command.menuToken)) continue;
        if (s_Command.kind == Command::Kind::Chat) {
            if (!m_TestPartner && m_Session && (s_Command.address.starts_with("/coopload ") || s_Command.address == "/coopsaves")) {
                UpdateCoopSaves(Now(),false,s_Command.address == "/coopsaves" ? "?" : s_Command.address.substr(10));
                continue;
            }
            if (m_Session && m_Session->Status().state == coop::SessionState::Connected) {
                m_Session->SendChat(s_Command.address, false);
                m_World.AddChat(s_Command.address, true, false);
            }
            else
                m_World.Notify(Woc::Text("Нет соединения. Сообщение не отправлено.", "Offline. Message not sent."));

            continue;
        }

        if (s_Command.kind == Command::Kind::Ping) {
            if (!m_Session || !m_Session->Synced())
                m_World.Notify(Woc::Text("Напарник ещё не вошёл в миссию.", "Your partner has not entered the mission yet."));
            else if (p_Now - m_LastPing > 5.0) {
                m_LastPing = p_Now;
                m_Session->SendMissionEvent("Coop_Ping", "");
                m_World.Pulse();
                m_World.Notify(Woc::Text("Вы попросили игрока ", "You asked ") + m_Session->Status().peerName + Woc::Text(" показать своё местоположение. Следуйте за стрелкой.", " to show their position. Follow the arrow."));
            }

            continue;
        }

        if (s_Command.kind == Command::Kind::Regroup) {
            std::string s_Why;

            if (!m_Session || !m_Session->Synced())
                m_World.Notify("Regroup works once your partner is in the mission with you.");
            else if (p_Now - m_LastRegroup < 10.0)
                m_World.Notify("Regroup again in a few seconds.");
            else if (!m_World.RegroupToPartner(s_Why))
                m_World.Notify("Can't regroup: " + s_Why + ".");
            else {
                m_LastRegroup = p_Now;
                m_World.Notify("You regrouped with " + m_Session->Status().peerName + ".");
            }

            continue;
        }

        if (s_Command.kind == Command::Kind::ComeHere) {
            if (!m_Session || !m_Session->Synced())
                m_World.Notify(Woc::Text("Напарник ещё не вошёл в миссию.", "Your partner has not entered the mission yet."));
            else if (p_Now - m_LastComeHere > 5.0) {
                m_LastComeHere = p_Now;
                SendSignal(p_Now,int(coop::team::Status::Approach));
                m_World.Notify(Woc::Text("Вы попросили игрока ", "You asked ") + m_FrameStatus.peerName + Woc::Text(" подойти к вам.", " to come to you."));
            }

            continue;
        }

        if (s_Command.kind == Command::Kind::ReadyCheck) {
            ReadyCheck(p_Now);
            continue;
        }

        if (s_Command.kind == Command::Kind::Countdown) {
            StartCountdown(p_Now);
            continue;
        }

        if (s_Command.kind == Command::Kind::Signal) {
            SendSignal(p_Now, s_Command.value);
            continue;
        }

        if (s_Command.kind==Command::Kind::RemoveBot ||
            (m_TestPartner && s_Command.kind==Command::Kind::Kick)) {
            // Validate on the game thread too. A delayed request cannot evict a real peer.
            if (m_TestPartner) {
                if (m_Session) m_Session->Leave("Local test ended",p_Now);
                m_TestPartner.reset();
                m_Session.reset();
                m_World.Notify(Woc::Text("Бот отключён","Test partner removed"));
            } else m_World.Notify(Woc::Text("Бот не подключён","No test partner connected"));
            continue;
        }

        if (s_Command.kind == Command::Kind::Kick) {
            if (m_Session)
                m_Session->KickPeer("the host ended your session", p_Now);

            continue;
        }

        if (s_Command.kind == Command::Kind::Reconnect) {
            // Now, instead of waiting out the next try.
            if (m_LastJoin && (!m_Session || m_Session->Status().state == coop::SessionState::Failed)) {
                m_ReconnectAttempt = 0;
                m_ReconnectAt = 0.0;
                m_Reconnecting = true;
                PushCommand({ Command::Kind::Join, m_LastJoin->address, 0, m_LastJoin->name, m_LastJoin->relay });
            }

            continue;
        }

        if (!m_Unsupported.empty() && s_Command.kind != Command::Kind::Leave) {
            m_World.Notify(Woc::Text("Кооператив отключён. ", "Cooperation is off. ") + UnsupportedText());
            continue;
        }

        if (s_Command.kind==Command::Kind::AddBot &&
            ((m_Session && m_Session->Active()) || m_Reconnecting)) {
            m_World.Notify(Woc::Text("Сначала выйдите из сеанса","Leave the current session first"));
            continue;
        }
        if (m_Session && m_Session->Active())
            m_Session->Leave(s_Command.kind == Command::Kind::Leave ? "Left the session" : "Starting a new session", p_Now);

        m_TestPartner.reset();
        m_ConnectError=ConnectError::None;
        if (s_Command.kind == Command::Kind::Leave) {
            m_World.Notify(Woc::Panel("Вы покинули сеанс.", "You left the session.","Vous avez quitté la session.","Sitzung verlassen.","Hai lasciato la sessione.","Has salido de la sesión."));
            m_LastJoin.reset();
            m_Reconnecting = false;
            m_ReconnectAt = 0.0;
            continue;
        }

        if (s_Command.kind == Command::Kind::Join) {
            // A join of our own starts its retries afresh; a retry keeps counting.
            if (!m_Reconnecting) {
                m_ReconnectAttempt = 0;
                m_JoinedOnce = false;
            }

            m_LastJoin = JoinMemory { s_Command.address, s_Command.name, s_Command.relay };
        }
        else {
            m_LastJoin.reset();
            m_Reconnecting = false;
            m_ReconnectAt = 0.0;
        }

        coop::SessionConfig s_Config;
        s_Config.playerName = s_Command.name.empty() ? "Agent" : s_Command.name;
        s_Config.modVersion = c_ModVersion;
        s_Config.gameVersion = m_GameVersion;

        m_Session = std::make_unique<coop::Session>(m_World, s_Config);
        m_Relay.reset();
        m_RelayCodeShown = m_RelayFailShown = false;
        std::string s_Error;

        if (s_Command.kind==Command::Kind::AddBot) {
            m_TestPartner=std::make_unique<coop::TestPartner>(s_Config);
            m_TestPartner->Connect(*m_Session,p_Now);
            m_World.Notify(Woc::Text("Бот ECHO   /   Чат F5   /   /stay   /follow   /mark   /down",
                                     "ECHO bot   /   F5 chat   /   /stay   /follow   /mark   /down"));
            continue;
        }
        // The co-op server, if one is set and resolves.
        coop::Endpoint s_Server;
        std::string s_ServerError;
        const bool s_HaveServer = !s_Command.relay.empty() &&
            coop::ResolveEndpoint(s_Command.relay, coop::kDefaultRelayPort, s_Server, s_ServerError);

        if (s_Command.kind == Command::Kind::Host) {
            // Direct connections on the UDP port, and a join code from the co-op server.
            auto s_Udp = coop::UdpSocket::Open(s_Command.port, s_Error);

            if (!s_Udp) {
                m_ConnectError=ConnectError::Port;
                m_World.Notify(Woc::Text("Не удалось создать сеанс — ", "Could not host: ") + s_Error);
                m_Session.reset();
                continue;
            }

            std::unique_ptr<coop::RelaySocket> s_Relay;

            if (s_HaveServer)
                s_Relay = coop::RelaySocket::Host(s_Server, s_ServerError);

            if (s_Relay) {
                m_Relay = s_Relay->State();
                m_World.Notify(Woc::Text("Сеанс создан. Получаем код подключения…", "Hosting. Requesting a join code…"));
            }
            else {
                m_World.Notify(s_Command.relay.empty() ? Woc::Text("Сеанс создан. Сервер не указан, подключение по IP.", "Hosting. Join by IP address.") :
                    "Hosting, but the co-op server isn't available (" + s_ServerError + "). Friends can still join by IP address.");
            }

            // And Steam friends, through Steam (invites, Join Game), on a Steam copy.
            const bool recover=m_World.IsInScene() && p_Now<=m_UnhostedSaveUntil;
            m_UnhostedSaveUntil=-1.;
            m_Session->Host(std::make_unique<coop::MultiSocket>(std::move(s_Udp), std::move(s_Relay), SteamLink::OpenSocket()),recover);
            UpdateCoopSaves(p_Now,true);
        }
        else {
            std::string s_Code;
            std::unique_ptr<coop::IDatagramSocket> s_Socket;
            coop::Endpoint s_Host;

            if (coop::RelaySocket::NormalizeCode(s_Command.address, s_Code)) {
                if (!s_HaveServer) {
                    m_ConnectError=ConnectError::Server;
                    m_World.Notify(s_Command.relay.empty() ? "Can't use a join code: no co-op server is set (Settings)." :
                        "Can't reach the co-op server: " + s_ServerError);
                    m_Session.reset();
                    continue;
                }

                auto s_Relay = coop::RelaySocket::Join(s_Server, s_Code, s_Error);

                if (s_Relay) {
                    m_Relay = s_Relay->State();
                    s_Host = coop::Endpoint::Relay(coop::kRelayHostPeer);
                    s_Socket = std::move(s_Relay);
                    m_World.Notify(Woc::Text("Подключение по коду ", "Joining with code ") + s_Code + "...");
                }
            }
            else if (uint64_t s_Friend = 0; SteamLink::ParseAddress(s_Command.address, s_Friend)) {
                // A Steam friend's game: through Steam.
                s_Socket = SteamLink::OpenSocket();

                if (s_Socket) {
                    SteamLink::ExpectPeer(s_Friend);
                    s_Host = coop::Endpoint::Steam(s_Friend);
                }
                else {
                    s_Error = "Steam isn't available here (" + SteamLink::Describe() + "). Join with a code or an address instead.";
                }
            }
            else if (coop::ResolveEndpoint(s_Command.address, coop::kDefaultPort, s_Host, s_Error)) {
                s_Socket = coop::UdpSocket::Open(0, s_Error);

                // A Tailscale address (100.64.0.0/10) with Tailscale off here: it can only time out.
                // Said now, instead of a "no answer" ten seconds later.
                if (s_Socket && (s_Host.ip & 0xFFC00000u) == 0x64400000u && coop::LocalTailscaleAddress().empty())
                    m_World.Notify("That's a Tailscale address, but Tailscale isn't connected on this PC. Start Tailscale "
                        "(or run the HITMAN Co-op setup, \"Set up Tailscale only\"), then join again.");
            }

            if (!s_Socket) {
                m_ConnectError=ConnectError::Destination;
                m_World.Notify(Woc::Text("Не удалось подключиться — ", "Could not join: ") + s_Error);
                m_Session.reset();
                continue;
            }

            m_UnhostedSaveUntil=-1.;
            m_Session->Join(std::move(s_Socket), s_Host, p_Now);
        }
    }
}

void HitmanCoop::OnLateCamera(const SGameUpdateEvent&) {
    // A loader may hold the session lock while waiting for the frame. Skip
    // this presentation update rather than crossing clear or blocking it.
    std::unique_lock lock(m_SessionMutex,std::try_to_lock);
    if (lock.owns_lock() && m_LevelState.load()==static_cast<int>(ZLevelManager::EGameState::EGS_Playing))
        m_World.LateSpectate();
}

void HitmanCoop::SampleGameLanguage(double now) {
    if (now<m_NextTextSample || !m_Unsupported.empty()) return;
    m_NextTextSample=now+1.0;
    using State=ZLevelManager::EGameState;
    const auto phase=m_LevelState.load();
    if (phase>static_cast<int>(State::EGS_Disabled) && phase!=static_cast<int>(State::EGS_Playing))
        return; // no native lookups during load, activation or clear
    auto* text=Globals::UIText;
    auto* lookup=Hooks::ZUIText_TryGetTextFromNameHash;
    if (!text || !lookup) return;
    const auto read=[&](int32_t key) {
        ZString label;
        int32_t markup=0;
        if (!lookup->Call(text,key,label,markup) || !label.c_str()) return Woc::Language::Game;
        if (key==0x167643D4) m_GamePanel.store(Woc::PanelCode({label.c_str(),label.size()}),std::memory_order_relaxed);
        return Woc::LabelLanguage({label.c_str(),label.size()});
    };
    // CRC32 of the stock UI_MENU_PAGE_SETTINGS_LANGUAGE and UI_DIALOG_CANCEL.
    const auto choice=Woc::Agree(read(0x167643D4),read(0x30D12728));
    if (choice!=Woc::Language::Game) m_GameText.store(choice,std::memory_order_relaxed);
}

void HitmanCoop::OnFrameUpdate(const SGameUpdateEvent& p_UpdateEvent) {
    const double s_Now = Now();
    SampleGameLanguage(s_Now);
    const double lockStart=Now();
    std::lock_guard s_Lock(m_SessionMutex);
    m_Perf.lockPeak=std::max(m_Perf.lockPeak,1000.*(Now()-lockStart));
    const double s_FrameGap = m_LastFrame > 0.0 ? s_Now - m_LastFrame : 0.0;
    m_LastFrame = s_Now;
    m_World.FinishSceneClear();
    m_World.SetClock(s_Now);
    m_World.SetViewSize(m_ViewWidth, m_ViewHeight);
    m_World.SetPauseTogether(false);
    m_World.SetEffectsSound(m_PartnerEffectsSetting);
    m_World.SetFeet(m_FeetSetting);
    m_World.SetMarkLifetime(m_MarkSecondsSetting.load());
    m_World.m_ListTargets = m_TargetAssistSetting;

    if (!m_WelcomeShown) {
        m_WelcomeShown = true;
        m_Test.Trace("first frame update");

        if (!m_PreviousCrash.empty())
            m_World.Notify("The game closed with an error last time. If co-op was running, "
                "please send " + m_PreviousCrash + " to the mod's author.");

        // Steam and IOI's servers, watched from here on (the game has both up by now).
        OnlineWatch::Start();

        // P29 is a separate product. The upstream updater would overwrite this DLL.
    }

    // Co-op through Steam: started once Steam is signed in (tried every 5 s until then), our
    // "hosting" presence kept for friends, and a friend's game we were asked to join (an invite we
    // took, Join Game, or the game started for one) joined.
    if (!SteamLink::Available() && s_Now - m_SteamTriedAt > 5.0) {
        m_SteamTriedAt = s_Now;

        if (SteamLink::Start() || !m_SteamTold) {
            m_SteamTold = true;
            CoopLog::Info("steam", "co-op through Steam: " + SteamLink::Describe());
        }
    }

    if (SteamLink::Available()) {
        const bool s_Hosting = !m_TestPartner && m_Session && m_Session->Status().role == coop::SessionRole::Host;
        SteamLink::SetHosting(s_Hosting);
        SteamLink::Update(s_Now);

        // A friend started hosting: said once, while we aren't in a session.
        if (const std::optional<std::string> s_Host = SteamLink::TakeHostingNews(); s_Host && (!m_Session || !m_Session->Active()))
            m_World.Notify(*s_Host + Woc::Text(" открыл сеанс. Выберите «Кооператив» в меню.", " is hosting. Select Co-op in the menu."));

        // Remember a Steam friend we're playing with (listed first next time).
        if (!m_TestPartner && m_Session && m_Session->Status().state == coop::SessionState::Connected) {
            uint64_t s_With = 0;

            if (SteamLink::ParseAddress(m_Session->Status().peerAddress, s_With) &&
                std::find(m_PlayedWith.begin(), m_PlayedWith.end(), s_With) == m_PlayedWith.end()) {
                m_PlayedWith.insert(m_PlayedWith.begin(), s_With);

                if (m_PlayedWith.size() > 12)
                    m_PlayedWith.resize(12);

                SteamLink::SetPlayedWith(m_PlayedWith);
                m_SaveRequested = true;
            }
        }

        if (const std::optional<uint64_t> s_Friend = SteamLink::TakeJoinRequest()) {
            const std::string s_Name = SteamLink::NameOf(*s_Friend);
            m_World.Notify("Joining " + s_Name + " through Steam...");
            PushCommand({ Command::Kind::Join, SteamLink::Address(*s_Friend), 0, m_NameBuffer, m_RelayBuffer });
        }
    }

    PollChatShortcut();
    ProcessCommands(s_Now);

    const int phase=m_LevelState.load();
    if (const auto when=m_LoadedSave.exchange(0)) {
        m_SaveLoadArmed=s_Now;
        m_LoadFileTime=when;
    }
    if (const auto skipped=CrashTrace::TakeLoadSkips())
        CoopLog::Fmt(coop::LogLevel::Info,"load","skipped %u missing records during scene preparation",skipped);
    const bool s_JustEntered = m_World.UpdateSceneState(phase<0 || phase==static_cast<int>(ZLevelManager::EGameState::EGS_Playing));

    // A new mission (or the same one again): its stats start afresh, and we may wait for the partner.
    if (s_JustEntered) {
        m_Tally.Reset();
        m_MissionStart = s_Now;
        m_WaitEligibleUntil = s_Now + 20.0;

        // The Freelancer safehouse ("snug") has no NPCs and nothing to share: said once, so a session
        // there isn't taken for co-op not working (players pressed teamwork keys 60 times in one).
        std::string s_Scene = m_World.CurrentScene().scene;
        std::transform(s_Scene.begin(), s_Scene.end(), s_Scene.begin(), [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });

        if (s_Scene.find("/snug/") != std::string::npos && m_Session && m_Session->Active())
            m_World.Notify("The Freelancer safehouse has no co-op: start a mission (story, bonus, contract or Elusive Target) and you play it together.");
    }

    UpdateLoadStage(s_Now);

    // Back in the mission that was cleared, without it being loaded again: rebuilt in place, a
    // restart (if the clear before it didn't already say so).
    const bool nativeSave=s_JustEntered && s_Now-m_SaveLoadArmed<120.;
    if (s_JustEntered) {
        m_SaveLoadArmed=-1000.;
        m_UnhostedSaveUntil=nativeSave && (!m_Session || !m_Session->Active()) ? s_Now+90. : -1.;
        const auto& scene=m_World.CurrentScene().scene;
        const bool same=(!m_RequestedRestart.empty() && m_RequestedRestart==scene) ||
                        (!m_ClearedMission.empty() && m_ClearedMission==scene);
        if (coop::RebuiltMission(same,false,nativeSave)) OnMissionRestarted(scene);
        else m_World.TakeRestartForPartner();
        m_ClearedMission.clear();
        m_RequestedRestart.clear();
    }

    bool observedSound=false;
    const auto cue=m_World.m_PartnerAudio.Take(&observedSound);
    if (m_Session) {
        if (s_JustEntered)
            m_Session->OnLocalSceneLoaded(nativeSave);

        auto& s_Policy = m_Session->Config().npcPolicy;
        s_Policy.localBubble = m_LocalBubbleSetting;
        s_Policy.minDrift = m_CorrectNpcsSetting ? 0.75f : 1e9f;
        s_Policy.snapDrift = m_CorrectNpcsSetting ? 6.f : 1e9f;

        // On a slow frame rate, walking the level's NPCs (the mod's costliest work) runs half as often.
        auto& s_Config = m_Session->Config();
        s_Config.npcScanRate = m_SlowMode ? 15.0 : 30.0;

        // How much NPC detail goes to the partner (Settings): less for a slow connection, more for a LAN.
        // (These overrode Session's own defaults every frame: 0.13.94's "32 NPCs within 50 m" against
        // moonwalking never reached a game, which kept posing 10 within 35 m. Normal is that now; the
        // most is what PoseHook has room for, 40.)
        static constexpr struct {
            double npc, pose;
            size_t poses;
            float range;
        } c_Quality[] = { { 1.0 / 10.0, 1.0 / 8.0, 16, 35.f }, { 1.0 / 15.0, 1.0 / 12.0, 32, 50.f }, { 1.0 / 20.0, 1.0 / 15.0, 40, 60.f } };
        const auto& s_Quality = c_Quality[std::clamp(m_SyncQualitySetting.load(), 0, 2)];
        s_Config.npcInterval = s_Quality.npc;
        s_Config.npcPoseInterval = s_Quality.pose;
        s_Config.npcPoseMax = s_Quality.poses;
        s_Config.npcPoseRange = s_Quality.range;
        UpdatePlayerState();

        const float s_Dt = static_cast<float>(std::min(p_UpdateEvent.m_RealTimeDelta.ToSeconds(), 0.25));

        // Perception is driven by the local game event even with audio muted,
        // no matching hand model or a missing item key. Do this on the game thread.
        if (observedSound && m_Session->Synced() && !s_JustEntered) {
            m_World.OnOwnShot();
            m_Session->ObserveLocalSound(cue.profile,s_Now);
        }
        // Legacy claims are only for thrown props.
        for (const uint64_t s_Id : m_World.TakeNoiseClaims())
            m_Session->ClaimNpc(s_Id, s_Now, 30.0, "heard something our 47 threw");

        // Whatever goes wrong in the session (out of memory, a bug), the game goes on without it.
        try {
            const BlackBox::Scope s_Section("the session's tick");
            const double started=Now();
            m_Session->Tick(s_Now, s_Dt);
            const double updated=Now();
            m_Perf.tickPeak=std::max(m_Perf.tickPeak,(updated-started)*1000.);
            if (m_TestPartner) {
                m_TestPartner->Tick(m_World,s_Now,s_Dt);
                m_Perf.echoPeak=std::max(m_Perf.echoPeak,(Now()-updated)*1000.);
            }
            else UpdateCoopSaves(s_Now,s_JustEntered);
        }
        catch (const std::exception& s_Error) {
            Logger::Error("[HitmanCoop] Session error: {}", s_Error.what());
            AppendLog(std::string("session error: ") + s_Error.what());
            // Leaving puts the partner's NPCs back in our game's hands and takes the stand-in away.
            try {
                m_Session->Leave("Co-op stopped after an error", s_Now);
            }
            catch (...) {
            }

            m_TestPartner.reset();
            m_Session.reset();
            m_World.Notify("Co-op hit an internal error and stopped (your game is fine). Host or join again.");
        }

        if (m_Session) {
            m_FrameStatus = m_Session->Status();
            m_World.SetPartnerName(m_FrameStatus.peerName.empty() ? "Partner" : m_FrameStatus.peerName);
            WatchRelay(s_Now);
        }

        if (s_JustEntered)
            m_BusyTold = false; // the session told the partner already
    }

    if (!m_Session)
        m_FrameStatus = {};

    // If the update loop stops, the native UI becomes visible again.
    const bool watching=m_FrameStatus.synced && m_FrameStatus.spectating && m_World.IsInScene() &&
        m_LevelState.load()==static_cast<int>(ZLevelManager::EGameState::EGS_Playing) && m_WindowActive.load() && Hooks::DrawScaleform;
    const bool spectatorKeys=m_WindowActive && !m_World.chatInput.Blocks(GetTickCount64());
    const bool hide=m_ObserverMenu.Update(watching,spectatorKeys && (GetAsyncKeyState(VK_F8)&0x8000)!=0,
        spectatorKeys && (GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0);
    m_HideNativeUntil.store(hide ? GetTickCount64()+350 : 0);
    m_GuestLocked.store(m_FrameStatus.role==coop::SessionRole::Client &&
        m_FrameStatus.state==coop::SessionState::Connected &&
        (m_FrameStatus.synced || SdkWorld::IsMissionScene(m_World.CurrentScene().scene) ||
         SdkWorld::IsMissionScene(m_FrameStatus.hostScene.scene)));
    if (m_GuestDenied.exchange(false) && m_GuestLocked.load()) {
        m_World.Notify(Woc::Text("Перезапуск и загрузка сохранений доступны только хосту. Для одиночной игры отключитесь.", "Only the host can restart or load a save. Disconnect to play separately."));
        CoopLog::Fmt(coop::LogLevel::Info,"guest","blocked local mission change before scene clear");
    }
    UpdateBusy(s_Now, s_FrameGap);
    UpdateHotkeys(s_Now);
    UpdateReconnect(s_Now);
    m_World.UpdateMarks();
    m_World.UpdatePartnerGlow(m_ShowSilhouette);
    m_World.UpdatePeerAlerts();

    // Connection diagnostics stay in the local log.
    const bool s_Connected = m_FrameStatus.state == coop::SessionState::Connected;
    OnlineWatch::Update(s_Now, s_Connected, [this](const std::string& p_Line) { AppendLog(p_Line); },
        [this](const std::string& p_Text) { m_World.Notify(p_Text); });

    // Existing session diagnostics compare salted account identifiers once per connection.
    if (!s_Connected)
        m_AccountSent = false;
    else if (!m_AccountSent && m_Session) {
        if (const std::string s_Account = OnlineWatch::AccountMessage(); !s_Account.empty()) {
            m_Session->SendMissionEvent("Coop_Account", s_Account);
            m_AccountSent = true;
        }
    }

    // Tailscale started (or stopped) after the game: its address in the CO-OP menu follows.
    if ((!m_Session || !m_Session->Active()) && s_Now >= m_NextTailscaleCheck) {
        m_NextTailscaleCheck = s_Now + 15.0;
        const std::string s_Tailscale = coop::LocalTailscaleAddress();
        std::lock_guard s_StatusLock(m_StatusMutex);
        m_TailscaleAddress = s_Tailscale;
    }

    if (m_World.IsInScene() && m_LevelState.load()==static_cast<int>(ZLevelManager::EGameState::EGS_Playing)) {
        const auto menu=static_cast<EGameUIMenu>(m_LastMenu.load());
        const bool browsing=menu==EGameUIMenu::eUIMenu_PauseMenu || menu==EGameUIMenu::eUIMenu_PhoneMenu ||
            menu==EGameUIMenu::eUIMenu_MapMenu || menu==EGameUIMenu::eUIMenu_ModalDialogMenu ||
            (menu>=EGameUIMenu::eUIMenu_InventorySelectorMenu && menu<=EGameUIMenu::eUIMenu_LogbookMenu);
        GamePause::RealTime(m_FrameStatus.synced,browsing,m_FrameStatus.spectating);
    }
    UpdateWaitForPartner(s_Now, m_FrameStatus);
    m_World.UpdateRestart(m_LevelState == static_cast<int>(ZLevelManager::EGameState::EGS_Playing));

    if (cue.key && m_FrameStatus.synced && m_Session &&
        (cue.phase=='E' || s_Now-m_LastCueSent>=.025)) {
        if (cue.phase!='E') m_LastCueSent=s_Now;
        m_Session->SendMissionEvent("Coop_ShotAudio",cue.Text());
    }

    // What the world tells the partner itself (a body's clothes taken, an item dropped). Kept while
    // not synced (the partner loading in): taken then, a stripped body stayed dressed for them.
    if (m_FrameStatus.synced && m_Session)
        for (auto& [s_Name, s_Text] : m_World.TakeOutgoingEvents())
            m_Session->SendMissionEvent(s_Name, s_Text);

    // Time together, for the co-op record (saved every couple of minutes, and at each mission's end).
    if (m_FrameStatus.synced && !m_TestPartner) {
        std::lock_guard s_StatusLock(m_StatusMutex);
        m_Record.seconds += std::min(s_FrameGap, 0.25);

        if (s_Now - m_RecordSavedAt > 120.0) {
            m_RecordSavedAt = s_Now;
            m_SaveRequested = true;
        }
    }

    if (m_CodeCopied.exchange(false))
        m_World.Notify(Woc::Text("Код скопирован. Отправьте его напарнику.", "Code copied. Send it to your partner."));

    if (m_TailscaleCopied.exchange(false))
        m_World.Notify(Woc::Text("Адрес Tailscale скопирован. Отправьте его напарнику для подключения.", "Tailscale address copied. Send it to your partner."));

    m_World.UpdatePoses();
    PublishStatus();
#if defined(WOC_DEVELOPER_CHANNEL)
    RunTestChannel(s_Now);
#endif


    // The frame rate in a mission (a slow PC, or a heavy scene): below about 28 fps for 3 s the mod
    // does less; back above 40 fps it does it all again.
    if (m_World.IsInScene()) {
        m_FrameEma = m_FrameEma * 0.95 + std::min(s_FrameGap, 0.25) * 0.05;

        if (m_FrameEma > 1.0 / 28.0) {
            if (m_SlowSince < 0.0)
                m_SlowSince = s_Now;

            if (!m_SlowMode && s_Now - m_SlowSince > 3.0) {
                m_SlowMode = true;
                m_Test.Trace("load: slow frames, scanning NPCs less often");
            }
        }
        else if (m_FrameEma < 1.0 / 40.0) {
            m_SlowSince = -1.0;
            m_SlowMode = false;
        }
    }

    const double s_ModMs = (Now() - s_Now) * 1000.0;
    m_ModCostMs = static_cast<float>(m_ModCostMs * 0.95 + s_ModMs * 0.05);
    LogPerf(s_Now, s_FrameGap, s_ModMs);

    // A heartbeat in the trace (not the log), so the last line before a crash says when it happened.
    if (m_Test.Enabled() && s_Now >= m_NextHeartbeat) {
        m_NextHeartbeat = s_Now + 1.0;
        const auto s_State = m_Session ? coop::SessionStateName(m_Session->Status().state) : "Idle";
        m_Test.Raw("beat " + std::to_string(static_cast<long long>(s_Now)) + " " + s_State + " partner " +
            m_World.DescribePartner());
    }
}

#if defined(WOC_DEVELOPER_CHANNEL)
void HitmanCoop::RunTestChannel(double p_Now) {
    if (!m_Test.Enabled())
        return;

    {
        std::lock_guard s_InputLock(m_InputMutex);
        ++m_InputFrame;

        // A press nobody asked about for 2 s is dropped.
        if (m_PressPending && p_Now > m_PressExpires)
            m_PressPending = false;
    }

    const std::string s_Command = m_Test.Poll(p_Now);

    if (!s_Command.empty()) {
        Logger::Info("[HitmanCoop] Test command: {}", s_Command);
        const auto s_Space = s_Command.find(' ');
        const std::string s_Verb = s_Command.substr(0, s_Space);
        const std::string s_Arg = s_Space == std::string::npos ? "" : s_Command.substr(s_Space + 1);
        std::lock_guard s_Lock(m_CommandMutex);

        if (s_Verb == "host")
            m_Commands.push_back({ Command::Kind::Host, {}, static_cast<uint16_t>(m_Port), "Test host", m_RelayBuffer });
        else if (s_Verb == "join")
            m_Commands.push_back({ Command::Kind::Join, s_Arg, 0, "Test client", m_RelayBuffer });
        else if (s_Verb == "leave")
            m_Commands.push_back({ Command::Kind::Leave });
        else if (s_Verb == "relay")
            strncpy_s(m_RelayBuffer, s_Arg.c_str(), _TRUNCATE);
        else if (s_Verb == "mark" || s_Verb=="dangermark")
            MarkAimed(s_Verb=="dangermark");
        else if (s_Verb == "chat")
            m_Commands.push_back({ Command::Kind::Chat, s_Arg });
        else if (s_Verb == "regroup")
            m_Commands.push_back({ Command::Kind::Regroup });
        else if (s_Verb == "ping")
            m_Commands.push_back({ Command::Kind::Ping });
        else if (s_Verb == "skipwait")
            m_SkipWait = true;
        else if (s_Verb == "readycheck")
            m_Commands.push_back({ Command::Kind::ReadyCheck });
        else if (s_Verb == "countdown")
            m_Commands.push_back({ Command::Kind::Countdown });
        else if (s_Verb == "comehere")
            m_Commands.push_back({ Command::Kind::ComeHere });
        else if (s_Verb == "signal") {
            Command s_Signal { Command::Kind::Signal };
            s_Signal.value = std::atoi(s_Arg.c_str());
            m_Commands.push_back(s_Signal);
        }
        else if (s_Verb == "summary")
            ShowDebrief();
        else if (s_Verb == "hideoverlay")
            m_HideOverlay = s_Arg != "off";
        else if (s_Verb == "standindump") {
            std::ofstream s_File(m_Test.Path() + ".standin", std::ios::app);
            s_File << "standin pose: " << m_World.DumpStandInPose() << "\n";
        }
        else if (s_Verb == "shotnoise") {
            m_World.OnOwnShot();
            if (m_Session) m_Session->ObserveLocalSound({},p_Now);
            m_Test.Trace("observing native NPC reactions");
        }
        else if (s_Verb == "glowsettings")
            m_Test.Trace("glow settings: " + m_World.DescribeGlowSettings());
        else if (s_Verb == "glowapply")
            m_Test.Trace("glow apply: " + std::to_string(m_World.ApplyPartnerGlowColour()));
        else if (s_Verb == "glowprops")
            m_Test.Trace("glow properties:\n" + m_World.DescribeGlowProperties());
        else if (s_Verb == "glow") {
            m_World.SetPartnerGlow(std::clamp(std::atoi(s_Arg.c_str()), -1, 29));
            m_Test.Trace("partner glow " + std::to_string(m_World.PartnerGlow()));
        }
        else if (s_Verb == "diag")
            m_Test.Trace("diag: " + Diagnostics(m_Session ? m_Session->Status() : coop::SessionStatus {}));
        else if (s_Verb == "restart" && m_GuestLocked.load()) m_GuestDenied=true;
        else if (s_Verb == "restart")
            m_Test.Trace(GamePause::Restart() ? "test: restarted as the pause menu does" : "test: RestartLevel not found");
        else if (s_Verb == "npcs")
            m_Test.Trace(m_World.DescribeNotAliveNpcs());
        else if (s_Verb == "classes" && m_World.RequestClassProbes(s_Arg))
            m_ClassReportAt = p_Now + 2.0;
        else if (s_Verb == "animators") {
            std::ofstream s_File(m_Test.Path() + ".bones", std::ios::app);
            s_File << m_World.DumpAnimators();
        }
        else if (s_Verb == "bones") {
            std::ofstream s_File(m_Test.Path() + ".bones", std::ios::app);
            s_File << "##### t=" << p_Now << "\n" << m_World.DumpBones(s_Arg.empty() ? 0x200 : std::stoul(s_Arg, nullptr, 0));
        }
        else if (s_Verb == "types")
            TypeDump::Write(s_Arg, m_Test.Path() + ".types");
        else if (s_Verb == "actorai")
            m_Test.Trace(m_World.DescribeActorAi());
        else if (s_Verb == "partner")
            m_World.SetPartnerEnabled(s_Arg != "off");
        else if (s_Verb == "outfitunknown")
            m_World.SetOutfitUnknownTest(s_Arg != "off");
        else if (s_Verb == "myoutfit") {
            coop::OutfitDesc s_Outfit;
            const bool s_Ok = m_World.GetLocalOutfit(s_Outfit);
            m_Test.Trace("myoutfit: " + std::string(s_Ok ? "" : "can't be read ") + s_Outfit.repositoryId + " charset " + std::to_string(s_Outfit.charset) +
                " variation " + std::to_string(s_Outfit.variation));
        }
        else if (s_Verb == "mirror")
            m_World.SetMirror(s_Arg == "on");
        else if (s_Verb == "victimtest")
        {
            m_World.SetVictimTest(s_Arg != "off");
            m_World.SetVictimTestApply(s_Arg == "pose" ? 1 : s_Arg == "move" ? 2 : 0);
        }
        else if (s_Verb == "rigdump") {
            // The stand-in's own pose next to what it is given, first 40 bones.
            std::vector<PoseHook::Bone> s_Native;
            PoseHook::TargetNativePose(s_Native);
            std::ofstream s_File(m_Test.Path() + ".bones", std::ios::app);
            s_File << "##### rigdump t=" << p_Now << " native " << s_Native.size() << "\n";

            for (size_t i = 0; i < s_Native.size() && i < 40; ++i) {
                char s_Line[160];
                std::snprintf(s_Line, sizeof(s_Line), "native %2zu %7.3f %7.3f %7.3f %7.3f  pos %7.3f %7.3f %7.3f\n", i, s_Native[i].rot[0],
                    s_Native[i].rot[1], s_Native[i].rot[2], s_Native[i].rot[3], s_Native[i].pos[0], s_Native[i].pos[1], s_Native[i].pos[2]);
                s_File << s_Line;
            }

            s_File << m_World.DumpRemoteBones(40);
        }
        else if (s_Verb == "posedump") {
            std::vector<PoseHook::Bone> s_Bones;
            std::ofstream s_File(m_Test.Path() + ".bones", std::ios::app);

            if (!PoseHook::TakeSourcePose(s_Bones))
                s_File << "posedump: no fresh source pose\n";

            for (size_t i = 0; i < s_Bones.size() && i < 12; ++i) {
                char s_Line[200];
                std::snprintf(s_Line, sizeof(s_Line), "bone %2zu rot %7.3f %7.3f %7.3f %7.3f  pos %7.3f %7.3f %7.3f %7.3f\n", i,
                    s_Bones[i].rot[0], s_Bones[i].rot[1], s_Bones[i].rot[2], s_Bones[i].rot[3], s_Bones[i].pos[0],
                    s_Bones[i].pos[1], s_Bones[i].pos[2], s_Bones[i].pos[3]);
                s_File << s_Line;
            }
        }
        else if (s_Verb == "takedown") {
            int s_Event = 2, s_Behavior = 1;
            std::sscanf(s_Arg.c_str(), "%d %d", &s_Event, &s_Behavior);
            m_Test.Trace(m_World.TakedownTest(s_Event, s_Behavior));
        }
        else if (s_Verb == "knockout") {
            unsigned s_Type = 8, s_Context = 1;
            std::sscanf(s_Arg.c_str(), "%u %u", &s_Type, &s_Context);
            m_Test.Trace(m_World.KnockOutTest(s_Type, s_Context));
        }
        else if (s_Verb == "victim")
            m_Test.Trace("victim: " + m_World.DescribeVictim());
        else if (s_Verb == "guards")
            m_World.AddPartnerGuards();
        else if (s_Verb == "herosuit")
            m_World.SetHeroSuitStandIn(s_Arg != "off");
        else if (s_Verb == "noguards")
            m_World.SetGuardOnSpawn(false);
        else if (s_Verb == "rigscan")
            m_Test.Trace(m_World.RigScanTest());
        else if (s_Verb == "doors")
            m_Test.Trace(m_World.DoorTest());
        else if (s_Verb == "doortoggle")
            m_Test.Trace(m_World.DoorToggleTest());
        else if (s_Verb == "gotodoor")
            m_Test.Trace(m_World.GoToDoorTest());
        else if (s_Verb == "doorstate")
            m_Test.Trace(m_World.DoorState());
        else if (s_Verb == "itemtake" || s_Verb == "itemback")
            m_Test.Trace(m_World.ItemTest(s_Verb == "itemtake"));
        else if (s_Verb == "itemdump")
            m_Test.Trace(m_World.ItemOwnersTest());
        else if (s_Verb == "helditems")
            m_Test.Trace(m_World.HeldItemsTest());
        else if (s_Verb == "standinitem")
            m_Test.Trace(m_World.StandInItemTest(s_Arg));
        else if (s_Verb == "script")
            m_Test.Trace(m_World.ScriptTest(s_Arg));
        else if (s_Verb == "pins")
            m_Test.Trace(m_World.PinTest(s_Arg));
        else if (s_Verb == "pickup")
            m_Test.Trace(m_World.PickupTest(s_Arg));
        else if (s_Verb == "goto")
            m_Test.Trace(m_World.GotoTest(s_Arg));
        // blackbox: the flight recorder written beside the trace file, and how much it holds.
        else if (s_Verb == "blackbox") {
            const bool s_Saved = BlackBox::Save(m_Test.Path() + ".blackbox.txt");
            char s_Text[160];
            std::snprintf(s_Text, sizeof(s_Text), "blackbox: %zu entries over %.0f s, %s; crash report names %zu functions", BlackBox::Count(),
                BlackBox::Span(), s_Saved ? "saved" : "NOT saved", CrashTrace::SymbolCount());
            m_Test.Trace(s_Text);
        }
        // guardtest: a fault inside a guarded call, as the game faulting under the mod would be.
        else if (s_Verb == "guardtest") {
            const int s_Before = CrashTrace::CaughtFaults();
            bool s_Caught = false;
            {
                const BlackBox::Guarded s_Guard("the test channel's guardtest");
                s_Caught = FaultForTest();
            }
            m_Test.Trace(std::string("guardtest: ") + (s_Caught && CrashTrace::CaughtFaults() == s_Before + 1 ? "caught and reported" : "NOT caught"));
        }
        else if (s_Verb == "body")
            m_Test.Trace(m_World.BodyTest(s_Arg));
        else if (s_Verb == "bodymove")
            m_Test.Trace(m_World.BodyMoveTest(s_Arg));
        else if (s_Verb == "bodyprobe")
            m_Test.Trace(m_World.BodyProbeStart(s_Arg));
        // pausescreen: the partner's pause screen for 6 s, as it looks (no pause).
        else if (s_Verb == "verifysig") {
            // Test: "verifysig <file>": is <file>.sig its signature by the update key?
            std::ifstream s_File(s_Arg, std::ios::binary), s_Sig(s_Arg + ".sig", std::ios::binary);
            const std::string s_Text((std::istreambuf_iterator<char>(s_File)), {}), s_SigText((std::istreambuf_iterator<char>(s_Sig)), {});
            m_Test.Trace(std::string("verifysig: ") + (Updater::VerifySignature(s_Text, s_SigText) ? "signed" : "NOT signed"));
        }
        else if (s_Verb == "online")
            m_Test.Trace("online: " + OnlineWatch::Describe() + " | account " + (OnlineWatch::AccountMessage().empty() ? "unknown" : "known"));
        else if (s_Verb == "pausescreen") {
            m_PausePreviewUntil = Now() + 6.0;
            m_Test.Trace("pausescreen: shown for 6 s");
        }
        else if (s_Verb == "victimsend")
            m_World.SetVictimSend(s_Arg != "off");
        else if (s_Verb == "behind")
            m_Test.Trace("behind: " + m_World.StepBehindNearestNpc(s_Arg.empty() ? 0.7f : std::stof(s_Arg)));
        else if (s_Verb == "itemsync")
            m_Test.Trace(m_World.ItemSyncTest());
        else if (s_Verb == "calmedfrom")
            m_Test.Trace("calmed from: " + CrashGuards::CalmedFrom());
        else if (s_Verb == "brainless")
            m_World.SetBrainless(std::atoi(s_Arg.c_str()));
        else if (s_Verb == "standin")
            m_Test.Trace(m_World.StandInTest(s_Arg));
        else if (s_Verb == "lonely")
            m_Test.Trace("lonely: " + m_World.StepBehindNearestNpc(s_Arg.empty() ? 0.7f : std::stof(s_Arg), true));
        else if (s_Verb == "nearest")
            m_Test.Trace("nearest: " + m_World.DescribeNearestNpc());
        else if (s_Verb == "poseidentity")
            m_World.SetPoseIdentity(s_Arg == "on");
        else if (s_Verb == "puppet")
            m_World.SetPuppetMode(s_Arg == "on");
        else if (s_Verb == "tracklog") {
            std::remove((m_Test.Path() + ".track.csv").c_str());
            m_World.StartTrackLog(m_Test.Path() + ".track.csv", s_Arg.empty() ? 10.0 : std::atof(s_Arg.c_str()));
        }
        else if (s_Verb == "repromote")
            m_World.Puppet().SetRepromoteEvery(std::atof(s_Arg.c_str()));
        else if (s_Verb == "hold") {
            // hold <analog action> <value> <seconds>: the action reads as that value meanwhile.
            std::istringstream s_Args(s_Arg);
            std::string s_Action;
            float s_Value = 0.f, s_Seconds = 1.f;
            s_Args >> s_Action >> s_Value >> s_Seconds;
            std::lock_guard s_InputLock(m_InputMutex);
            m_AnalogHolds[s_Action] = { s_Value, p_Now + s_Seconds };
        }
        else if (s_Verb == "inputlog") {
            std::lock_guard s_InputLock(m_InputMutex);
            m_InputSeen.clear();
            m_AnalogSeen.clear();
            m_InputLogUntil = p_Now + 3.0;
        }
        else if (s_Verb == "press") {
            // Menus act on every frame an action reads as pressed, so a press is down for exactly
            // one frame: the first frame the game asks about that action.
            std::lock_guard s_InputLock(m_InputMutex);
            m_PressAction = s_Arg;
            m_PressPending = true;
            m_PressFrame = -1;
            m_PressExpires = p_Now + 2.0;
        }
    }

    {
        std::lock_guard s_InputLock(m_InputMutex);

        if (m_InputLogUntil > 0.0 && p_Now >= m_InputLogUntil) {
            std::string s_Names;

            for (const auto& s_Name : m_InputSeen)
                s_Names += s_Name + " ";

            m_Test.Trace("input actions: " + s_Names);
            s_Names.clear();

            for (const auto& s_Name : m_AnalogSeen)
                s_Names += s_Name + " ";

            m_Test.Trace("analog actions: " + s_Names);
            m_InputLogUntil = 0.0;
        }
    }

    if (m_ClassReportAt > 0.0 && p_Now >= m_ClassReportAt) {
        m_ClassReportAt = 0.0;
        const auto report=m_World.TakeClassReport();
        if (!report.empty()) m_Test.Trace(report);
    }

    if (!m_Test.StatusDue(p_Now))
        return;

    const auto s_Status = m_Session ? m_Session->Status() : coop::SessionStatus {};
    const auto s_Scene = m_World.CurrentScene();
    coop::Transform s_Local;
    const bool s_HaveLocal = m_World.GetLocalAvatar(s_Local);

    std::ostringstream s_Json;
    s_Json << "{\"time\":" << p_Now
           << ",\"version\":\"" << c_ModVersion << "\""
           << ",\"game\":\"" << TestChannel::Escape(m_GameVersion) << "\""
           << ",\"role\":" << static_cast<int>(s_Status.role)
           << ",\"state\":\"" << coop::SessionStateName(s_Status.state) << "\""
           << ",\"message\":\"" << TestChannel::Escape(s_Status.message) << "\""
           << ",\"synced\":" << (s_Status.synced ? "true" : "false")
           << ",\"peer\":\"" << TestChannel::Escape(s_Status.peerName) << "\""
           << ",\"pingMs\":" << s_Status.stats.pingMs << ",\"rttMs\":" << s_Status.stats.rttMs
           << ",\"npcsTracked\":" << s_Status.npcsTracked
           << ",\"inScene\":" << (m_World.IsInScene() ? "true" : "false")
           << ",\"scene\":\"" << TestChannel::Escape(s_Scene.scene) << "\""
           << ",\"location\":\"" << TestChannel::Escape(s_Scene.Location()) << "\""
           << ",\"bricks\":" << s_Scene.bricks.size()
           << ",\"npcsListed\":" << m_World.LastNpcCount()
           << ",\"partnerSpawned\":" << (m_World.HasPartner() ? "true" : "false")
           << ",\"partnerSpawnFailed\":" << (m_World.PartnerSpawnFailed() ? "true" : "false");

    if (s_HaveLocal)
        s_Json << ",\"local\":[" << s_Local.pos.x << "," << s_Local.pos.y << "," << s_Local.pos.z << "]";

    if (coop::Vec3 s_Partner; m_World.GetPartnerPosition(s_Partner))
        s_Json << ",\"partner\":[" << s_Partner.x << "," << s_Partner.y << "," << s_Partner.z << "]";

    {
        const coop::Vec3 s_Wanted = m_World.PartnerWanted();
        s_Json << ",\"partnerWanted\":[" << s_Wanted.x << "," << s_Wanted.y << "," << s_Wanted.z << "]";
    }

    s_Json << ",\"partnerActor\":\"" << TestChannel::Escape(m_World.DescribePartner()) << "\"";
    s_Json << ",\"shared\":\"puppets " << s_Status.npcsPuppeted << ", client owns " << s_Status.npcsOwnedByClient << ", " <<
        TestChannel::Escape(s_Status.ownerCheck) << "\"";
    // The same as numbers, and the last sync check, for test scripts.
    s_Json << ",\"npc\":{\"puppets\":" << s_Status.npcsPuppeted << ",\"clientOwns\":" << s_Status.npcsOwnedByClient
           << ",\"guardPuppets\":" << CrashGuards::PuppetCount() << ",\"skippedThinks\":" << CrashGuards::SkippedThinks()
           << ",\"check\":{\"at\":" << s_Status.npcCheck.at << ",\"compared\":" << s_Status.npcCheck.compared << ",\"same\":" << s_Status.npcCheck.same
           << ",\"fewMetres\":" << s_Status.npcCheck.fewMetres << ",\"outOfPlace\":" << s_Status.npcCheck.outOfPlace << ",\"onlyTheirs\":"
           << s_Status.npcCheck.onlyTheirs << ",\"onlyOurs\":" << s_Status.npcCheck.onlyOurs << ",\"worst\":\""
           << TestChannel::Escape(s_Status.npcCheck.worst) << "\"}}";
    s_Json << ",\"log\":{\"level\":\"" << coop::LogLevelName(CoopLog::Level()) << "\",\"path\":\"" << TestChannel::Escape(CoopLog::Path()) << "\"}";
    s_Json << ",\"pose\":{\"hooked\":" << (PoseHook::Installed() ? "true" : "false") << ",\"calls\":" << PoseHook::Calls()
           << ",\"sourceBones\":" << PoseHook::SourceBoneCount() << ",\"targetBones\":" << PoseHook::TargetBoneCount() << ",\"received\":" << s_Status.posesReceived
           << ",\"partnerPosed\":" << (m_World.PartnerPosed() ? "true" : "false") << "}";
    s_Json << ",\"victims\":\"" << TestChannel::Escape(m_World.DescribeVictims()) << "\"";
    s_Json << ",\"bodies\":\"" << TestChannel::Escape(m_World.DescribeMovedBodies()) << "\"";
    s_Json << ",\"v10\":{\"peerKnown\":" << (s_Status.peerStateKnown ? "true" : "false") << ",\"peerThreat\":" << int(s_Status.peerState.threat)
           << ",\"peerFlags\":" << int(s_Status.peerState.flags) << ",\"peerMenu\":" << int(s_Status.peerState.menu)
           << ",\"peerKills\":" << s_Status.peerState.stats.kills << ",\"ourKills\":" << m_Tally.State().stats.kills
           << ",\"ourChallenges\":" << m_Tally.State().stats.challenges << ",\"ourThreat\":" << int(m_Tally.State().threat)
           << ",\"waiting\":" << (m_Waiting ? "true" : "false") << ",\"level\":" << m_LevelState.load() << ",\"lastMenu\":" << m_LastMenu.load()
           << ",\"loss\":" << s_Status.stats.lossPercent << ",\"jitter\":" << s_Status.stats.jitterMs << ",\"silence\":" << s_Status.peerSilence
           << ",\"slow\":" << (m_SlowMode ? "true" : "false") << ",\"modCostMs\":" << m_ModCostMs.load()
           << ",\"disguise\":\"" << TestChannel::Escape(m_World.PartnerDisguise()) << "\"}";
    s_Json << ",\"v11\":{\"peerColour\":" << s_Status.peerState.colour << ",\"peerAway\":" << ((s_Status.peerState.flags & coop::PlayerFlag_Away) ? "true" : "false")
           << ",\"peerMod\":\"" << TestChannel::Escape(s_Status.peerModVersion) << "\",\"countdownLeft\":" << (m_CountdownEnd - p_Now)
           << ",\"partnerSignal\":" << m_World.m_PartnerSignal << ",\"missions\":" << m_Record.missions
           << ",\"hidden\":" << (m_HideOverlay ? "true" : "false") << ",\"partnerStill\":" << (p_Now - m_PartnerMovedAt) << "}";

    if (m_World.IsInScene())
        s_Json << ",\"camera\":" << m_World.DescribeCamera();

    if (m_Relay)
        s_Json << ",\"relay\":{\"phase\":" << static_cast<int>(m_Relay->phase) << ",\"code\":\"" << m_Relay->code
               << "\",\"error\":\"" << TestChannel::Escape(m_Relay->error) << "\"}";

    s_Json << "}";
    m_Test.WriteStatus(s_Json.str());
}
#endif
void HitmanCoop::WatchRelay(double p_Now) {
    if (!m_Relay || !m_Session)
        return;

    const auto& s_Status = m_FrameStatus;

    if (m_Relay->phase == coop::RelayState::Phase::Ready && s_Status.role == coop::SessionRole::Host && !m_RelayCodeShown) {
        m_RelayCodeShown = true;

        // On stream, the code isn't shown: it's in the session details (hidden too) and the clipboard.
        if (m_StreamerSetting)
            m_World.Notify(Woc::Text("Код скрыт в режиме стримера. Скопируйте его в меню кооператива.", "Code hidden in streamer mode. Copy it from the mod menu."));
        else
            m_World.Notify(Woc::Text("Код подключения — ", "Join code: ") + m_Relay->code + Woc::Text(". Напарник вводит его в меню кооператива.", ". Enter it in the cooperation menu."));
    }

    if (m_Relay->phase == coop::RelayState::Phase::Failed && !m_RelayFailShown) {
        m_RelayFailShown = true;

        if (s_Status.role == coop::SessionRole::Client) {
            // Without the relay a client that joined by code can't reach the host.
            m_World.Notify(Woc::Text("Сервер кооператива — ", "Co-op server: ") + m_Relay->error);
            m_Session->Leave("Co-op server unavailable", p_Now);
        }
        else {
            m_World.Notify(Woc::Text("Сервер кооператива — ", "Co-op server: ") + m_Relay->error + Woc::Text(" Можно подключиться по IP.", " Joining by IP is still available."));
        }
    }
}

void HitmanCoop::PublishStatus() {
    const auto request=m_MenuRequest.load();
    coop::SessionStatus s_Status = m_FrameStatus;
    SdkWorld::Overlay s_Overlay = m_World.BuildOverlay();

    // Not over a game menu, nor in a cutscene (the camera far from our 47): names and marks would
    // float over the scene's own pictures.
    if (s_Overlay.inMission && (GamePause::MenuOpen() || coop::Distance(s_Overlay.camera, s_Overlay.local) > 10.f)) {
        s_Overlay.hidden = true;
        s_Overlay.partnerShown = false;
        s_Overlay.marks.clear();
    }

    const double s_Now = Now();

    if (!s_Status.synced)
        m_SyncedSince = -1.0;
    else if (m_SyncedSince < 0.0)
        m_SyncedSince = s_Now;

    // The partner standing still: they may have stepped away from their PC.
    if (!s_Status.synced || !s_Overlay.partnerShown || coop::Distance(s_Overlay.partnerFeet, m_PartnerLastPos) > 0.3f) {
        m_PartnerLastPos = s_Overlay.partnerFeet;
        m_PartnerMovedAt = s_Now;
    }

    // Our hotkey's "hide everything": the overlay draws nothing.
    if (m_HideOverlay)
        s_Overlay.hidden = true;

    std::lock_guard s_Lock(m_StatusMutex);
    m_Status = std::move(s_Status);
    m_Overlay = std::move(s_Overlay);
    m_OverlayReconnecting = m_Reconnecting;
    m_OverlayOurs = m_Tally.State();
    m_OverlayWaiting = m_Waiting;
    m_OverlayWaitLeft = c_WaitMax - (s_Now - m_WaitStart);
    m_OverlayTogether = m_SyncedSince < 0.0 ? -1.0 : s_Now - m_SyncedSince;
    m_OverlayCountdownEnd = m_CountdownEnd;
    m_OverlayReady = s_Now - m_PartnerAskedReadyAt < 60.0 ? 2 : s_Now - m_ReadyAskedAt < 30.0 ? 1 : 0;
    m_OverlayPartnerStill = s_Now - m_PartnerMovedAt;
    m_OverlayCanReconnect = m_LastJoin.has_value() && s_Status.state == coop::SessionState::Failed;
    m_OverlayPartnerHold = m_World.IsInScene() && m_World.WantPartnerHold() && GamePause::Available();
    m_OverlayOwnMenu = m_World.IsInScene() && GamePause::MenuOpen();
    m_OverlayPauseFor = m_World.PartnerPausedFor();
    m_OverlayPauseLeft = SdkWorld::c_PauseHoldMax - m_OverlayPauseFor;
    m_InMission = m_World.IsInScene();
    const auto menu=static_cast<EGameUIMenu>(m_LastMenu.load());
    const auto surface=coop::hub::Current(m_InMission,m_OverlayOwnMenu,
        menu==EGameUIMenu::eUIMenu_PauseMenu,menu==EGameUIMenu::eUIMenu_ModalDialogMenu,
        coop::hub::Page(m_NativeHub.Token()));
    m_NativeHub.Enter(surface);
    m_HudFrame={m_NativeHub.Token(),request};
    const auto& remote=m_FrameStatus.hostScene;
    const auto follow=m_LobbyFollow.Update(s_Now,
        m_FrameStatus.role==coop::SessionRole::Client && m_FrameStatus.state==coop::SessionState::Connected &&
            SdkWorld::IsMissionScene(remote.scene),
        m_FollowHostSetting.load(),surface==coop::hub::Surface::Hub && !m_World.IsInScene() &&
            !SdkWorld::IsMissionScene(m_World.CurrentScene().scene),
        m_NativeHub.Token(),m_FrameStatus.epoch,remote);
    if (follow==coop::LobbyFollow::Notice::Armed) {
        CoopLog::Fmt(coop::LogLevel::Info,"follow","waiting for live menu, epoch=%u",m_FrameStatus.epoch);
        m_World.Notify(Woc::Text("Хост выбрал задание. Ожидание запуска в меню.", "Host selected a mission. Waiting for the game menu."));
    } else if (follow==coop::LobbyFollow::Notice::Manual) {
        CoopLog::Fmt(coop::LogLevel::Info,"follow","no mission load observed, epoch=%u",m_FrameStatus.epoch);
        m_World.Notify(Woc::Text("Автозапуск недоступен. Выберите то же задание, что и хост.", "Auto-start unavailable. Select the host's mission."));
    }

    if (s_Now - m_StandInTextAt > 0.5) {
        m_StandInTextAt = s_Now;
        m_StandInText = m_World.DescribeStandIn();
        m_ItemText = m_World.IsInScene() ? m_World.ItemSyncTest() : std::string();
    }
    m_RelayStatus.reset();

    if (m_Relay && m_Session && m_Session->Active())
        m_RelayStatus = *m_Relay;
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnLoadScene, ZEntitySceneContext* th, SSceneInitParameters& p_Parameters) {
    std::lock_guard s_Lock(m_SessionMutex);

    m_LobbyFollow.Retire();
    m_World.RetireCamera();
    // A direct load can follow ClearScene without an intermediate frame.
    m_World.FinishSceneClear();
    coop::SceneDesc s_Scene;
    s_Scene.scene.assign(p_Parameters.m_SceneResource.c_str(), p_Parameters.m_SceneResource.size());
    s_Scene.codename.assign(p_Parameters.m_CodeNameHint.c_str(), p_Parameters.m_CodeNameHint.size());

    for (const auto& s_Brick : p_Parameters.m_aAdditionalBrickResources)
        s_Scene.bricks.emplace_back(s_Brick.c_str(), s_Brick.size());

    // A client starting any mission at the host's location is taken to the host's exact mission
    // there. Never to another location: the client only plays locations it started itself.
    coop::SceneDesc s_HostScene;

    if (m_Session && m_FollowHostSetting && SdkWorld::IsMissionScene(s_Scene.scene) &&
        m_Session->RedirectFor(s_Scene, s_HostScene)) {
        // The mission's own packages (e.g. a different mission's bricks at this location) may not be
        // mounted yet; mount them as the Outfits mod does.
        const auto s_SceneRid = ZRuntimeResourceID::FromString("[" + ToLowerCopy(s_HostScene.scene) + "].pc_entitytype");
        const auto& s_Chunks = SDK()->GetChunkIndicesForRuntimeResourceId(s_SceneRid);

        if (s_Chunks.size() == 0) {
            m_World.Notify("Can't find the host's mission (" + s_HostScene.codename +
                ") in your game files, so you stay in the mission you picked.");
        }
        else {
            for (const uint32_t s_Chunk : s_Chunks) {
                if (!SDK()->IsChunkMounted(s_Chunk))
                    SDK()->MountChunk(s_Chunk);
            }

            // The host's mission bricks, and our own PC's simulation quality ones: the host's are
            // for their CPU.
            std::vector<std::string> s_Bricks;

            for (const auto& s_Brick : s_HostScene.bricks)
                if (!coop::SceneDesc::IsMachineBrick(s_Brick))
                    s_Bricks.push_back(s_Brick);

            for (const auto& s_Brick : s_Scene.bricks)
                if (coop::SceneDesc::IsMachineBrick(s_Brick))
                    s_Bricks.push_back(s_Brick);

            s_HostScene.bricks = s_Bricks;
            p_Parameters.m_SceneResource = ZString(s_HostScene.scene);
            p_Parameters.m_aAdditionalBrickResources.clear();

            for (const auto& s_Brick : s_HostScene.bricks)
                p_Parameters.m_aAdditionalBrickResources.push_back(ZString(s_Brick));

            p_Parameters.m_CodeNameHint = ZString(s_HostScene.codename);
            s_Scene = s_HostScene;

            m_World.Notify(Woc::Text("Загрузка миссии игрока ", "Joining the mission of ") + m_Session->Status().peerName + ".");
            Logger::Info("[HitmanCoop] Redirected scene load to {}", s_HostScene.scene);
        }
    }

    if (m_RequestedRestart!=s_Scene.scene) m_RequestedRestart.clear();
    // A native load can select the same scene long before EGS_LoadSaveGame
    // reaches us. A full scene load never implies an explicit restart.
    m_ClearedMission.clear();

    // The load may stall our game for a while: the partner waits instead of timing us out.
    if (m_Session) {
        m_Session->NotifyBusy(Now(), 120, coop::LoadStage_Loading, s_Scene.scene);
        m_BusyTold = true;
        m_BusyToldAt = Now();
    }

    // The bricks too: two games are in the same mission only with the same ones (see SceneDesc).
    std::string s_BrickList;

    for (const auto& s_Brick : s_Scene.bricks)
        s_BrickList += (s_BrickList.empty() ? "" : ", ") + s_Brick;

    Logger::Info("[HitmanCoop] Loading {} with bricks: {}", s_Scene.scene, s_BrickList.empty() ? "none" : s_BrickList);
    m_Test.Trace("scene: loading " + s_Scene.scene + " bricks [" + s_BrickList + "]");
    m_HideNativeUntil=0;
    m_ObserverMenu={};
    GamePause::RetireMenu(); m_LastMenu=-1;
    m_LastCueSent=-100;
    m_ChatRequested=0;
    m_World.chatInput.Clear();
    m_NativeHub.Enter(coop::hub::Surface::Closed,true);
    m_World.OnSceneLoading(s_Scene);
    return HookResult<bool>(HookAction::Continue());
}

void HitmanCoop::OnMissionRestarted(const std::string& p_Scene) {
    // The partner's mission restarts too, unless this restart is the one we made for them.
    if (m_World.TakeRestartForPartner()) {
        m_Test.Trace("restart: the one made for the partner");
        return;
    }

    if (m_Session) {
        m_Session->OnLocalRestart(p_Scene);
        m_Test.Trace("restart: ours, told to the partner");
    }
}

static_assert([] {
    for (const auto& entry:coop::hub::Signals)
        if (Hash::Crc32(entry.name.data(),entry.name.size())!=coop::hub::PageId(entry.name)) return false;
    return true;
}());

// The main menu can signal before the gameplay level enters Playing.
// Never dereference the page or run network operations from this hook.
bool HitmanCoop::HandlePageSignal(uint32_t pin) {
    const auto* signal=coop::hub::Signal(pin);
    if (!signal) return false;
    const auto scope=m_NativeHub.Token();
    const auto current=coop::hub::Page(scope);
    const bool match=current==signal->page && !SpecOverlayHidden();
    CoopLog::Fmt(coop::LogLevel::Info,"hub","page signal action=%u page=%u match=%d",
        unsigned(signal->action),unsigned(current),int(match));
    if (match) m_NativeHub.Post(signal->Make(),Now(),scope);
    return true;
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnDeviceInput, ZEntityRef entity, uint32_t pin, const ZObjectRef& data) {
    if (HandlePageSignal(pin)) return HookResult<bool>(HookAction::Return(),true);
    if (m_LevelState.load()!=static_cast<int>(ZLevelManager::EGameState::EGS_Playing)) return HookResult<bool>(HookAction::Continue());
    static const auto debit=Hash::Crc32("ConsumeFromInventory",sizeof("ConsumeFromInventory")-1);
    if (pin==debit && data.IsEmpty()) {
        if (m_World.SuppressSecondDebit(entity.m_pObj)) return HookResult<bool>(HookAction::Return(),true);
        m_World.ObserveGiveInput(entity.m_pObj,nullptr);
    } else if (pin==Hash::Crc32("SetItem",7)) {
        m_World.ObserveGiveInput(entity.m_pObj,&data);
    }
    m_World.ObserveAudioInput(entity,pin,data);
    static const auto set=Hash::Crc32("Set",3),setActor=Hash::Crc32("SetIActor",9);
    if ((pin==set && data.IsEmpty()) || pin==setActor)
        m_World.ObserveVariationInput(entity.m_pObj,data,pin==setActor);
    static const uint32_t evacuation = Hash::Crc32("StartLockdownEvacuation", sizeof("StartLockdownEvacuation") - 1);
    if ((pin == evacuation && data.IsEmpty()) || pin==static_cast<uint32_t>(ZHMPin::Trigger) ||
        pin==Hash::Crc32("SetTrue",7) || pin==Hash::Crc32("Unlock",6) ||
        (pin==static_cast<uint32_t>(ZHMPin::Start) && data.IsEmpty()) ||
        pin==Hash::Crc32("AttachLeftHand",14) || pin==Hash::Crc32("AttachRightHand",15) ||
        pin==Hash::Crc32("Detach",6) || pin==Hash::Crc32("DetachAndHide",13) || pin==Hash::Crc32("SetFalse",8) ||
        pin==Hash::Crc32("ResetToDetachPoint",18))
        m_World.ObserveDevicePin(entity.m_pObj, pin, true, !data.IsEmpty());
    if (pin == static_cast<uint32_t>(ZHMPin::EnterCover) || pin == static_cast<uint32_t>(ZHMPin::ExitCover))
        m_World.ObserveNpcAction(entity.m_pObj, pin, data);
    return HookResult<bool>(HookAction::Continue());
}

// Every output pin any entity signals, on whatever thread: all but the level's interactions are
// turned away at once (WorldScript.h).
DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnSignalOutputPin, ZEntityRef p_Entity, uint32_t p_PinId, const ZObjectRef& p_Data) {
    if (HandlePageSignal(p_PinId)) return HookResult<bool>(HookAction::Return(),true);
    if (m_LevelState.load()!=static_cast<int>(ZLevelManager::EGameState::EGS_Playing)) return HookResult<bool>(HookAction::Continue());
    static const uint32_t beginSound=Hash::Crc32("ShotBegin",9);
    static const uint32_t endSound=Hash::Crc32("ShotEnd",7);
    if (p_PinId==beginSound || p_PinId==endSound)
        m_World.m_PartnerAudio.ObserveSoundPin(p_Entity.m_pObj,p_PinId==beginSound);
    if (p_PinId==Hash::Crc32("ItemUsed",8))
        m_World.ObserveHandInSelection(p_Entity.m_pObj,p_Data);
    m_World.ObserveAudioOutput(p_Entity,p_PinId);
    m_World.ObserveDevicePin(p_Entity.m_pObj, p_PinId, false, !p_Data.IsEmpty());
    m_World.ObserveNpcAction(p_Entity.m_pObj, p_PinId, p_Data);
    const bool s_HasData = !p_Data.IsEmpty();
    const char* s_Type = s_HasData && p_Data.GetTypeID() && p_Data.GetTypeID()->GetTypeInfo() ? p_Data.GetTypeID()->GetTypeInfo()->pszTypeName : nullptr;
    const WorldScript::ValueKind s_Kind = s_HasData ? WorldScript::KindOf(s_Type) : WorldScript::Value_None;
    uint32_t s_Bits = 0;

    if (s_Kind == WorldScript::Value_Bool && p_Data.GetData())
        s_Bits = *static_cast<const uint8_t*>(p_Data.GetData()) ? 1 : 0;
    else if (s_Kind != WorldScript::Value_None && s_Kind != WorldScript::Value_Other && p_Data.GetData())
        std::memcpy(&s_Bits, p_Data.GetData(), sizeof(s_Bits));

    // These are notifications, not commands. Compare them between peers without
    // firing an arbitrary scene output or invoking a cutscene twice.
    const char* worldEvent = nullptr;
    switch (static_cast<ZHMPin>(p_PinId)) {
        case ZHMPin::OnAlarm: worldEvent = "OnAlarm"; break;
        case ZHMPin::OnEvacuationStarted: worldEvent = "OnEvacuationStarted"; break;
        case ZHMPin::OnEvacuationStandDown: worldEvent = "OnEvacuationStandDown"; break;
        case ZHMPin::OnLockdownEnd: worldEvent = "OnLockdownEnd"; break;
        case ZHMPin::OnBodyHidden: worldEvent = "OnBodyHidden"; break;
        case ZHMPin::OnBodyDumped: worldEvent = "OnBodyDumped"; break;
        case ZHMPin::DisguiseTaken: worldEvent = "DisguiseTaken"; break;
        case ZHMPin::OnCameraDestroyed: worldEvent = "OnCameraDestroyed"; break;
        case ZHMPin::OnHandleBreakRecorder: worldEvent = "OnHandleBreakRecorder"; break;
        case ZHMPin::OnAccidentStarted: worldEvent = "OnAccidentStarted"; break;
        case ZHMPin::OnAccidentDeath: worldEvent = "OnAccidentDeath"; break;
        case ZHMPin::OnTargetDead: worldEvent = "OnTargetDead"; break;
        case ZHMPin::OnTargetUnconscious: worldEvent = "OnTargetUnconscious"; break;
        case ZHMPin::OnNonTargetObjectiveCompleted: worldEvent = "OnNonTargetObjectiveCompleted"; break;
        case ZHMPin::FriskSuccess: worldEvent = "FriskSuccess"; break;
        case ZHMPin::FriskFailed: worldEvent = "FriskFailed"; break;
        case ZHMPin::OnLocked: worldEvent = "OnLocked"; break;
        case ZHMPin::OnUnlocked: worldEvent = "OnUnlocked"; break;
        default: break;
    }
    if (worldEvent) {
        const auto* entity = p_Entity.GetEntity();
        const auto* type = entity ? entity->GetType() : nullptr;
        const auto id = type ? type->m_nEntityID : 0;
        BlackBox::Note("world", "%s %016llx kind=%d", worldEvent, static_cast<unsigned long long>(id), static_cast<int>(s_Kind));
        // Bound repetitive script output independently on each engine thread.
        static thread_local uint64_t nextLog[32] {};
        auto& next = nextLog[p_PinId % 32];
        const auto now = GetTickCount64();
        if (now >= next) {
            next = now + 500;
            CoopLog::Fmt(coop::LogLevel::Info, "world", "observed %s %016llx", worldEvent, static_cast<unsigned long long>(id));
        }
    }
    if (m_LogGuardDetection) {
        const char* s_Event = nullptr;
        switch (static_cast<ZHMPin>(p_PinId)) {
            case ZHMPin::HitmanSeenEnter: s_Event = "HitmanSeenEnter"; break;
            case ZHMPin::HitmanSeenLeave: s_Event = "HitmanSeenLeave"; break;
            case ZHMPin::HitmanSpotted: s_Event = "HitmanSpotted"; break;
            case ZHMPin::HitmanTrespassingSpotted: s_Event = "HitmanTrespassingSpotted"; break;
            case ZHMPin::CombatHitmanSpotted: s_Event = "CombatHitmanSpotted"; break;
            default: break;
        }
        if (s_Event) {
            const auto* s_Entity = p_Entity.GetEntity();
            const auto* s_EntityType = s_Entity ? s_Entity->GetType() : nullptr;
            const auto s_Id = s_EntityType ? s_EntityType->m_nEntityID : 0;
            BlackBox::Note("guard", "%s from %016llx, payload %s", s_Event,
                static_cast<unsigned long long>(s_Id), s_Type ? s_Type : "none");
        }
    }

    WorldScript::OnOutputPin(p_Entity.m_pObj, p_PinId, s_Kind, s_Bits, s_Type);
    return HookResult<bool>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnLoadingStage, ZEntitySceneContext* th, ESceneLoadingStage stage) {
    if (stage == ESceneLoadingStage::eLoading_SceneDeleted && th) {
        std::lock_guard lock(m_SessionMutex);
        m_World.FinishSceneClear(th);
    }
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnClearScene, ZEntitySceneContext* th, bool p_FullyUnloadScene) {
    std::lock_guard s_Lock(m_SessionMutex);

    const auto* primary=Globals::Hitman5Module ? Globals::Hitman5Module->m_pEntitySceneContext : nullptr;
    if (!m_World.AcceptsSceneClear(th,primary)) return HookResult<void>(HookAction::Continue());
    m_ChatRequested=0;
    m_World.chatInput.Clear();
    m_NativeHub.Enter(coop::hub::Surface::Closed,true);
    m_HideNativeUntil=0;
    m_ObserverMenu={};
    GamePause::RetireMenu(); m_LastMenu=-1;
    // Only the engine's in-place rebuild can imply a restart. Explicit
    // OnRestartLevel remains the source of truth for full restarts.
    const bool s_InMission=m_World.IsInScene() && SdkWorld::IsMissionScene(m_World.CurrentScene().scene);
    const bool rebuild=coop::RebuiltMission(s_InMission,p_FullyUnloadScene,false);
    m_ClearedMission=rebuild ? m_World.CurrentScene().scene : std::string();
    m_UnhostedSaveUntil=-1.;
    m_Test.Trace(std::string("scene: clearing (") + (p_FullyUnloadScene ? "full" : "for a rebuild") + ")");
    BlackBox::Note("scene", "clearing %s (%s), in mission %d", m_World.CurrentScene().scene.c_str(), p_FullyUnloadScene ? "full" : "rebuild",
        s_InMission ? 1 : 0);

    m_World.BeginSceneClear(p_FullyUnloadScene);
    if (m_TestPartner) m_TestPartner->RetireScene();
    if (m_Session && m_World.IsInScene())
        m_Session->OnLocalSceneUnloaded();

    if (m_Session) {
        m_Session->NotifyBusy(Now(), 90, coop::LoadStage_Clearing, m_World.CurrentScene().scene);
        m_BusyTold = true;
        m_BusyToldAt = Now();
    }

    m_LastCueSent=-100;
    m_ClassReportAt = 0.0;
    m_World.OnSceneCleared(p_FullyUnloadScene);
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnActorHit, IBaseCharacter* th, const SHitInfo& p_HitInfo) {
    // The partner's stand-in can't be hurt; your partner's own game decides what happens to them.
    if (m_World.IsPartnerActor(static_cast<ZActor*>(th))) {
        return HookResult<bool>(HookAction::Return(), false);
    }

    // Our 47's hit (a shot, a thrown item, a blow) on an NPC the partner's game runs: here it was a
    // puppet with its AI off, and a knock-out did nothing (seen in tests: an NPC that ignored both a
    // knock-out and a kill). Ours to run from this moment, before the game decides the reaction.
    if (m_World.HitByOurPlayer(&p_HitInfo)) {
        std::lock_guard s_Lock(m_SessionMutex);

        if (m_Session && m_FrameStatus.synced)
            if (const uint64_t s_Id = m_World.NpcIdOf(static_cast<ZActor*>(th)); s_Id != 0)
                m_Session->ClaimNpc(s_Id, Now());
    }

    return HookResult<bool>(HookAction::Continue());
}

// Capture the local sound selector. NPC arbitration runs on the next game update.
DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnFireProjectiles, ZHM5ItemWeapon* th, bool p_MayStartSound) {
    if (th) m_World.ObserveLocalAudio(th,p_MayStartSound);

    return HookResult<bool>(HookAction::Continue());
}

// A body stripped (or dressed) in our game: the partner's game does the same (see SdkWorld).
DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnActorSetOutfit, ZActor* th, TEntityRef<ZGlobalOutfitKit> p_Outfit, int32_t p_Charset,
    int32_t p_Variation, bool p_Nude) {
    m_World.OnActorOutfitSet(th, p_Outfit.m_pInterfaceRef, p_Charset, p_Variation, p_Nude);
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnSetGameTension, ZKnowledge* th, EGameTension p_Tension) {
    // Runs on AI threads: only compares with the stand-in's knowledge, kept apart for this.
    if (CrashGuards::IsStandInKnowledge(th) && p_Tension != EGameTension::EGT_Ambient && p_Tension != EGameTension::EGT_Undefined) {
        CrashGuards::NoteCalmed(static_cast<int32_t>(p_Tension));

        if (m_Test.Enabled()) {
            void* s_Frames[24];
            CrashGuards::NoteCalmedFrom(s_Frames, RtlCaptureStackBackTrace(0, 24, s_Frames, nullptr));
        }

        p_Hook->CallOriginal(th, EGameTension::EGT_Ambient);
        return HookResult<void>(HookAction::Return());
    }

    // Only the survivor owns pursuit during the fall, the hold and spectating.
    // The callback also runs on AI workers, so never access Session here.
    if (m_World.LocalPursuitOff() && p_Tension>=EGameTension::EGT_Hunting && p_Tension<=EGameTension::EGT_Combat) {
        p_Hook->CallOriginal(th,EGameTension::EGT_Ambient);
        return HookResult<void>(HookAction::Return());
    }

    // An NPC alert in the partner's game: ours doesn't calm down below that meanwhile.
    if (p_Tension != EGameTension::EGT_Undefined) {
        if (const int32_t s_Floor = CrashGuards::AlertFloor(th); s_Floor > static_cast<int32_t>(p_Tension)) {
            p_Hook->CallOriginal(th, static_cast<EGameTension>(s_Floor));
            return HookResult<void>(HookAction::Return());
        }
    }

    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(
    HitmanCoop, void, OnEventSent, ZAchievementManagerSimple* th, uint32_t p_EventIndex, const ZDynamicObject& p_Event
) {
    std::lock_guard s_Lock(m_SessionMutex);

    // Read in any session (our mission's stats count from the start, even before the partner is in).
    if (m_Session && m_Session->Active()) {
        const bool s_Connected = m_Session->Status().state == coop::SessionState::Connected;
        ZString s_Data;
        Functions::ZDynamicObject_ToString->Call(const_cast<ZDynamicObject*>(&p_Event), s_Data);

        const std::string s_Json(s_Data.c_str(), s_Data.size());
        const std::string s_Name = EventName(s_Json);
        m_World.ObserveContract(s_Name,s_Json);
        if (s_Name=="HeroDeath" || s_Name=="Hero_Death" || s_Name=="PlayerDeath" ||
            (s_Name=="ContractFailed" && (s_Json.find("OnHeroDeath")!=std::string::npos ||
             s_Json.find("OnPlayerDeath")!=std::string::npos))) m_World.NoteHeroDeath();
        if (s_Name == "setpieces" || s_Name == "BodyHidden" || s_Name == "ItemPickedUp")
            m_World.ObserveDeviceEvent(s_Name, s_Json);

        // An NPC we killed only to match the partner's game: theirs scores it, ours must not.
        // Its kill, and witnesses or finds of its body: those were the partner's, in their game.
        // Not counted in our tally or told to the partner, but the game itself gets the event: it
        // numbers its online events (p_EventIndex) and syncs them with IOI's servers, and events
        // held back from it are the first suspect for the "signed in on another computer" errors
        // players got since 0.13. [online] hide_partner_kills_from_game = true is the old way.
        static const std::unordered_set<std::string> c_PartnerKillEvents = {
            "Kill", "NoticedKill", "MurderedBodySeen", "DeadBodySeen", "BodyFound", "AccidentBodyFound", "Witnesses", "Pacify",
            "Noticed_Pacified"
        };

        const bool localFinish = s_Name == "Kill" && m_World.ConfirmLocalFinish(s_Json);
        if (!localFinish && c_PartnerKillEvents.contains(s_Name) && m_World.IsPartnerKillEvent(s_Json)) {
            // Later events (NoticedKill) name the NPC only by its repository id, given here.
            if (s_Name == "Kill" || s_Name == "Pacify") {
                const size_t s_At = s_Json.find("\"RepositoryId\":\"");
                const size_t s_Start = s_At + 16;
                m_World.AddPartnerKillKey(s_At == std::string::npos ? std::string() : s_Json.substr(s_Start, s_Json.find('"', s_Start) - s_Start), s_Json);
            }

            if (m_HidePartnerKills) {
                m_Test.Trace("event: " + s_Name + " of a partner's victim, dropped");
                return HookResult<void>(HookAction::Return());
            }

            m_Test.Trace("event: " + s_Name + " of a partner's victim, not counted (the game still gets it)");
            return HookResult<void>(HookAction::Continue());
        }

        if (s_Name == "Pacify" || s_Name == "Kill")
            m_World.NotePacified(s_Json, s_Name == "Pacify");

        // Every event of our own game, in the flight recorder (the start of it: who, what).
        {
            const size_t s_Value = s_Json.find("\"Value\"");
            BlackBox::Note("event", "%s %.150s", s_Name.c_str(), s_Value == std::string::npos ? "" : s_Json.c_str() + s_Value);
        }

        // Our game's AI started something with an NPC (it comes to look at a noise, it spotted
        // our 47, it turned sick): that goes on in our game only, so ours runs the NPC for the
        // length of it. Run by the partner's game it stood where it was, a "?" over its head.
        if (s_Connected && m_Session->Synced() && !c_PartnerKillEvents.contains(s_Name) && s_Name != "Kill" && s_Name != "Pacify") {
            const auto s_Named = m_World.NpcsNamedIn(s_Json);
            if (s_Name == "Spotted" || s_Name == "47_FoundTrespassing") {
                // Only one unambiguous live actor can be associated with this observation.
                if (s_Named.size() == 1)
                    m_Session->ReportSighting(s_Named.front(), Now());
                else
                    BlackBox::Note("focus", "%s: %zu possible NPCs, no target assigned", s_Name.c_str(), s_Named.size());
            }
            for (const uint64_t s_Id : s_Named) {
                const std::string s_Why = "is in our game's " + s_Name;
                m_Session->ClaimNpc(s_Id, Now(), 40.0, s_Why.c_str());
            }
        }

        // Ours to count and tell: not a kill made only to mirror the partner's game, nor one of the
        // game's hidden bookkeeping challenges.
        const bool s_Mirror = (s_Name == "Kill" || s_Name == "Pacify") && m_World.IsPartnerKillEvent(s_Json, true);
        const bool s_HiddenChallenge = s_Name == "ChallengeCompleted" && s_Json.find("hideinhud") != std::string::npos;

        if (!s_Mirror && !s_HiddenChallenge && !(s_Name == "ContractFailed" && s_Json.find("OnRestartLevel") != std::string::npos))
            m_Tally.Add(s_Name, s_Json);

        if (s_Name == "ContractEnd")
            ShowDebrief();

        // This event can precede the engine's load classification. Never
        // send a restart while a native save may still supersede it.
        if (s_Name == "ContractFailed" && s_Json.find("OnRestartLevel") != std::string::npos) {
            m_Test.Trace("event: ContractFailed (Restart Mission)");

            if (m_World.IsInScene() && SdkWorld::IsMissionScene(m_World.CurrentScene().scene)) {
                m_RequestedRestart=m_World.CurrentScene().scene;
            }

            return HookResult<void>(HookAction::Continue());
        }

        if (s_Name.find("Kill") != std::string::npos || s_Name.find("Pacif") != std::string::npos)
            m_Test.Trace("event: " + s_Name + (s_Name == "Pacify" ? " " + s_Json.substr(0, std::min<size_t>(s_Json.size(), 200)) : std::string()));
        else
            m_Test.Trace("event: " + s_Name + " " + s_Json.substr(0, std::min<size_t>(s_Json.size(), 1500)));

        if (s_Connected && ShouldForwardEvent(s_Name, s_Json))
            m_Session->SendMissionEvent(s_Name, s_Json);


    }

    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnSetGameState, ZLevelManager* th, ZLevelManager::EGameState p_State) {
    // May run on a loading thread: only noted here, acted on in the next frame.
    if (p_State == ZLevelManager::EGameState::EGS_LoadSaveGame) {
        FILETIME when{};
        GetSystemTimeAsFileTime(&when);
        m_LoadedSave.store((uint64_t(when.dwHighDateTime)<<32) | when.dwLowDateTime);
    }
    m_World.m_CameraAccess.Phase(p_State==ZLevelManager::EGameState::EGS_Playing);
    CrashTrace::SetLoadPhase(static_cast<int>(p_State));
    m_LevelState = static_cast<int>(p_State);
    return HookResult<void>(HookAction::Continue());
}

bool HitmanCoop::SpecOverlayHidden() const {
    return GetTickCount64()<m_HideNativeUntil.load() && m_WindowActive.load();
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnDrawGameUi, ZRenderContext* ctx, ZRenderTargetView** views, uint32_t count,
                     ZRenderDepthStencilView** depth, uint32_t flags, bool capture) {
    // Suppress only presentation. Keep the game's navigation stack intact.
    if (SpecOverlayHidden()) return HookResult<void>(HookAction::Return());
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnReleaseMenu, ZGameLoopManager* th, const ZString& request) {
    if (request.size()==8 && request.c_str() && request.ToStringView()=="UI_Menus")
        GamePause::MenuReleased();
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnTryOpenMenu, ZGameUIManagerEntity* th, EGameUIMenu p_Menu, bool p_Force) {
    if (p_Menu==EGameUIMenu::eUIMenu_GameplayMenu) GamePause::MenuReleased();
    else ++m_MenuRequest; // a rejected request expires at the next fresh gameplay sample
    m_LastMenu = static_cast<int>(p_Menu);
    return HookResult<bool>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnWindowActivated, ZApplicationEngineWin32* th, bool p_Activated) {
    m_WindowActive = p_Activated;
    if (!p_Activated) { m_ChatRequested=0; m_LinkCancelled=true; m_World.chatInput.Clear(); }
    return HookResult<void>(HookAction::Continue());
}

DEFINE_ZHM_PLUGIN(HitmanCoop);

namespace {
#include "PageActionView.h"
}
DEFINE_PLUGIN_DETOUR(HitmanCoop, void, OnMenuAction, ZDynamicPageController* th, ZDynamicObject& action, void* node) {
    if (SpecOverlayHidden()) return HookResult<void>(HookAction::Return());
    const auto scope=m_NativeHub.Token();
    const auto page=coop::hub::Page(scope);
    const auto direct=PageActionView{&action}.Single();
    const auto event=m_MenuEventCount.fetch_add(1)+1;
    if (event<=4 || (event&(event-1))==0) {
        const auto* type=action.GetTypeID();
        const auto* info=type ? type->GetTypeInfo():nullptr;
        CoopLog::Fmt(coop::LogLevel::Info,"hub","controller event=%u page=%u fields=%zu type=%.64s",
            unsigned(event),unsigned(page),direct.Count(),info && info->pszTypeName?info->pszTypeName:"none");
    }
    // Only the controller's empty action or an explicit co-op Play may
    // service a queued launch. Never replace settings, modal or exit actions.
    const auto play=coop::hub::ReadTile(PageActionView{&action},page);
    const auto* actionType=action.GetTypeID();
    const auto* info=actionType ? actionType->GetTypeInfo():nullptr;
    const bool idle=info && info->pszTypeName && std::string_view(info->pszTypeName)=="void";
    if (th && node && page==coop::hub::Surface::Hub && m_WindowActive.load() && m_FollowHostSetting.load() &&
        (idle || (play && play->action==coop::hub::Action::Play)) &&
        Functions::ZJsonDeserializer_Deserialize && Functions::ZJsonDeserializer_Deserialize->Exists()) {
        const auto contract=m_LobbyFollow.Take(scope,Now());
        if (coop::SceneDesc::ValidId(contract)) {
            const std::string payload=R"({"start-contract":{"contractid":")"+contract+R"(","difficulty":"normal"}})";
            ZDynamicObject request;
            Functions::ZJsonDeserializer_Deserialize->Call(request,reinterpret_cast<const uint8_t*>(payload.data()),payload.size());
            const auto body=PageActionView{&request}.Field("start-contract");
            if (body.Field("contractid").Text()==contract && body.Field("difficulty").Text()=="normal" &&
                    scope==m_NativeHub.Token() && m_FollowHostSetting.load()) {
                CoopLog::Fmt(coop::LogLevel::Info,"follow","submitting local start-contract action");
                p_Hook->CallOriginal(th,request,node);
                return HookResult<void>(HookAction::Return());
            }
        }
    }
    const auto post=[&](coop::hub::Request req,const char* path) {
        CoopLog::Fmt(coop::LogLevel::Info,"hub","received %s action=%u page=%u",path,unsigned(req.action),unsigned(page));
        m_NativeHub.Post(std::move(req),Now(),scope);
        return HookResult<void>(HookAction::Return());
    };
    if (play) return post(*play,"typed");
    if (m_GuestLocked.load() || page!=coop::hub::Surface::Closed) {
        ZString data;
        auto json=direct.Text();
        if (auto request=coop::hub::NamedSignal(json,page))
            return post(std::move(*request),"pin");
        if (json.empty() && Functions::ZDynamicObject_ToString && Functions::ZDynamicObject_ToString->Exists()) {
            Functions::ZDynamicObject_ToString->Call(&action,data);
            if (data.c_str()) json=data.ToStringView();
        }
        if (auto request=coop::hub::Parse(json,page))
            return post(std::move(*request),"text");
        // Only record bounded structural counters. Never copy a page, address,
        // participant name, join code or the player's typed text to the log.
        const auto modal=direct.Field("show-modal");
        const auto config=modal.Present()?modal.Field("config"):direct.Field("config");
        const bool marker=json.size()<=16384 && json.find("WocP29")!=json.npos;
        if ((marker || modal.Present() || config.Present()) && m_UnhandledModals.fetch_add(1)<12)
            CoopLog::Fmt(coop::LogLevel::Info,"hub",
                "unmatched page=%u root=%zu modal=%zu config=%zu marker=%d accept=%d",
                unsigned(page),direct.Count(),modal.Count(),config.Count(),int(marker),int(direct.Field("accept").Present()));
        if (m_GuestLocked.load() && coop::HostOnlyAction(json)) {
            m_GuestDenied=true;
            return HookResult<void>(HookAction::Return());
        }
    }
    return HookResult<void>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, bool, OnInputDigital, ZInputAction* th, int32_t p_ControllerId) {
    if (m_World.chatInput.Blocks(GetTickCount64()))
        return HookResult<bool>(HookAction::Return(),false);
    if (!th || !th->m_szName)
        return HookResult<bool>(HookAction::Continue());
    if (m_GuestLocked.load() && coop::GuestLoadInput(th->m_szName))
        return HookResult<bool>(HookAction::Return(),false);
    if (!m_TestInput) return HookResult<bool>(HookAction::Continue());

    std::lock_guard s_Lock(m_InputMutex);
    const double s_Now = Now();

    if (s_Now < m_InputLogUntil)
        m_InputSeen.insert(th->m_szName);

    if (m_PressAction == th->m_szName) {
        if (m_PressPending) {
            m_PressPending = false;
            m_PressFrame = m_InputFrame;
        }

        if (m_PressFrame == m_InputFrame)
            return HookResult<bool>(HookAction::Return(), true);
    }

    return HookResult<bool>(HookAction::Continue());
}

DEFINE_PLUGIN_DETOUR(HitmanCoop, float, OnInputAnalog, ZInputAction* th, int32_t p_ControllerId) {
    if (m_World.chatInput.Blocks(GetTickCount64()))
        return HookResult<float>(HookAction::Return(),0.f);
    if (!m_TestInput || !th || !th->m_szName)
        return HookResult<float>(HookAction::Continue());

    std::lock_guard s_Lock(m_InputMutex);
    const double s_Now = Now();

    if (s_Now < m_InputLogUntil)
        m_AnalogSeen.insert(th->m_szName);

    const auto s_Hold = m_AnalogHolds.find(th->m_szName);

    if (s_Hold != m_AnalogHolds.end() && s_Now < s_Hold->second.second)
        return HookResult<float>(HookAction::Return(), s_Hold->second.first);

    return HookResult<float>(HookAction::Continue());
}
