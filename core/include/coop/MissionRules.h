#pragma once
#include <string>
#include <string_view>
#include <cctype>
namespace coop {
inline bool HostOnlyAction(std::string_view json) {
    // Inspect keys, including confirmation callbacks. Ignore captions and save metadata.
    for (size_t i=0;i<json.size();++i) {
        if (json[i]!='"') continue;
        const auto start=++i;
        while (i<json.size() && json[i]!='"') {
            if (json[i]=='\\' && i+1<json.size()) ++i;
            ++i;
        }
        if (i==json.size()) break;
        auto key=json.substr(start,i-start);
        auto next=json.find_first_not_of(" \t\r\n",i+1);
        if (next==json.npos || json[next]!=':') continue;
        if (key=="restart-level" || key=="replan-level" || key=="savegame-load" ||
            key=="load-game" || key=="quick-load" || key=="quick-load-game" ||
            key=="restart-mission" || key=="retry-level" || key=="load-last-save" ||
            key=="menu-quick-load-game" || key=="savegame-quickload") return true;
        if (key=="action" || key=="command") {
            next=json.find_first_not_of(" \t\r\n",next+1);
            if (next!=json.npos) {
                const auto v=json.substr(next);
                if (v.starts_with("\"restart-level\"") || v.starts_with("\"replan-level\"") ||
                    v.starts_with("\"savegame-load\"") || v.starts_with("\"load-game\"")) return true;
            }
        }
        if (key=="page" || key=="saveorload") {
            next=json.find_first_not_of(" \t\r\n",next+1);
            if (next!=json.npos && json.substr(next).starts_with(key=="page"?"\"loadpage\"":"\"load\"")) return true;
        }
    }
    return false;
}
inline bool GuestLoadInput(std::string_view name) {
    char normalized[64]={};
    size_t j=0;
    for (unsigned char ch:name) {
        if (j>=sizeof(normalized)-1) return false;
        if (std::isalnum(ch)) normalized[j++]=static_cast<char>(std::tolower(ch));
    }
    const std::string_view s(normalized,j);
    return s.find("quickload")!=s.npos || s.find("restartlevel")!=s.npos ||
        s.find("restartmission")!=s.npos || s.find("loadlastsave")!=s.npos ||
        s=="loadgame" || s=="loadsavegame";
}
inline bool InvestigationEvent(std::string_view name) {
    if (name.empty() || name.size()>100) return false;
    std::string s;
    for (unsigned char c:name) if (std::isalnum(c)) s+=static_cast<char>(std::tolower(c));
    return s.starts_with("identify") || s.ends_with("identified") ||
           s.starts_with("targetrevealed") || s.starts_with("revealtarget") ||
           s.starts_with("cluefound") || s.starts_with("foundclue") ||
           s.ends_with("cluefound") || s.ends_with("cluesfound") ||
           s=="allcluescollected" || s=="allcluesfoundoptional" ||
           s.starts_with("discoverclue") || s.starts_with("evidencefound") ||
           s.starts_with("intelfound") || s.starts_with("unlockintel");
}
}
