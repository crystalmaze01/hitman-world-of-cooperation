#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <string_view>

// Words and numbers the game-thread code and the UI share.
#include "coop/Language.h"
inline constexpr const char* c_ModVersion = "Build 29 / Revision 88";
inline constexpr const char* c_Product = "HITMAN: World of Cooperation";

// The game version this build is for (set by plugin/CMakeLists.txt from the SDK it is built
// against): "3.290" normally, "3.280" for the build players who can't update get (the installer
// picks the one for the game it finds).
#ifndef COOP_GAME_TARGET
#define COOP_GAME_TARGET "3.290"
#endif
#ifndef COOP_SDK_VERSION
#define COOP_SDK_VERSION 40201
#endif
inline constexpr const char* c_GameTarget = COOP_GAME_TARGET;
// Game versions this build runs on. The 3.290 build also runs 3.300.x: the 2026-11-30 update kept
// every ZHMModSDK 4.2.1 pattern (tools/check-sdk-patterns.py: all found, the four doubles resolve to
// the right function) and ZActor's fields where the 4.2.1 headers put them (0x10B8, 0x119C).
inline bool GameSupported(const std::string& p_GameVersion) {
    if (p_GameVersion.rfind(std::string(c_GameTarget) + ".", 0) == 0)
        return true;
    return std::string(c_GameTarget) == "3.290" && p_GameVersion.rfind("3.300.", 0) == 0;
}
inline constexpr const char* c_SdkName = COOP_SDK_VERSION == 40201 ? "4.2.1" : COOP_SDK_VERSION == 40101 ? "4.1.1" : "4.0.0-rc.1";
// In the DLL as it is, so tools/package.ps1 can tell the builds apart (and the log names it).
inline constexpr const char* c_BuildMark = "HitmanWoC build for game " COOP_GAME_TARGET;

inline constexpr const char* c_Author = "Crystal Maze";

// The game's menus (EGameUIMenu), as the partner reads "X is in ...".
inline constexpr const char* c_MenuNamesRU[] = {
    "заставка", "меню паузы", "телефон", "карта", "диалог", "меню", "инвентарь", "инвентарь",
    "меню действий", "инвентарь", "сведения", "записная книжка", "журнал", "обучение", "подсказка",
    "меню жестов", "гардероб",
};
inline constexpr const char* c_MenuNamesEN[] = {"the intro", "the pause menu", "their phone", "the map", "a dialog", "a menu", "the inventory", "the inventory", "the action menu", "the inventory", "the intel", "the notebook", "the logbook", "a tutorial", "a hint", "the emote menu", "the wardrobe"};
static_assert(std::size(c_MenuNamesRU)==std::size(c_MenuNamesEN));
inline auto& c_MenuNamesForUi() { return Woc::English()?c_MenuNamesEN:c_MenuNamesRU; }

// What the HUD calls each alert level (coop::Threat_*).
inline constexpr const char* c_ThreatNamesRU[] = { "спокойно", "замечен", "подозрение", "розыск", "задержание", "бой" };
inline constexpr const char* c_ThreatNamesEN[] = {"calm", "noticed", "suspicious", "hunted", "being arrested", "in combat"};
static_assert(std::size(c_ThreatNamesRU)==std::size(c_ThreatNamesEN));
inline auto& c_ThreatNamesForUi() { return Woc::English()?c_ThreatNamesEN:c_ThreatNamesRU; }

inline const char* TeamWord(int i) {
    switch (i) {
    case 0: return Woc::Panel("Принято","Confirmed","Compris","Verstanden","Ricevuto","Recibido");
    case 1: return Woc::Panel("Жди","Hold position","Attends","Warten","Aspetta","Espera");
    case 2: return Woc::Panel("Нужна помощь","Need help","À l’aide","Hilfe","Aiuto","Ayuda");
    case 3: return Woc::Panel("Ко мне","Meet me","Rejoins-moi","Zu mir","Vieni qui","Ven aquí");
    default: return "";
    }
}

inline std::string Clock(double p_Seconds) {
    const int s_Total = static_cast<int>(std::max(0.0, p_Seconds));
    char s_Text[24];

    if (s_Total >= 3600)
        std::snprintf(s_Text, sizeof(s_Text), "%d:%02d:%02d", s_Total / 3600, s_Total / 60 % 60, s_Total % 60);
    else
        std::snprintf(s_Text, sizeof(s_Text), "%d:%02d", s_Total / 60, s_Total % 60);

    return s_Text;
}
