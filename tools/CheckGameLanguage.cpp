// Feed local LOCR text without storing player data or redistributing the tables.
// Input per line: game code, tab, settings-language label, tab, cancel label.
#include "coop/Language.h"
#include <iostream>
#include <string>

int main() {
    unsigned tested=0;
    bool ru=false,en=false;
    for (std::string line;std::getline(std::cin,line);) {
        const auto first=line.find('\t'),last=line.rfind('\t');
        if (first==line.npos || first==last) return 1;
        const std::string_view input=line;
        const auto code=input.substr(0,first);
        const auto title=Woc::LabelLanguage(input.substr(first+1,last-first-1));
        const auto cancel=Woc::LabelLanguage(input.substr(last+1));
        using P=Woc::PanelLocale;
        const auto language=Woc::PanelCode(input.substr(first+1,last-first-1));
        if (language!=(code=="fr"?P::French:code=="de"?P::German:code=="it"?P::Italian:
                       code=="es"?P::Spanish:code=="cn"?P::Chinese:code=="tc"?P::Traditional:code=="jp"?P::Japanese:P::Default)) return 3;
        const auto expected=code=="ru" ? Woc::Language::Russian : Woc::Language::English;
        if (title!=expected || cancel!=expected || Woc::Agree(title,cancel)!=expected) return 2;
        ru|=code=="ru";
        en|=code=="en";
        if (code!="xx" && (Woc::Code(Woc::Preference(code))!=code ||
            Woc::ActivePanel(Woc::Preference(code),P::Spanish)!=language)) return 4;
        Woc::panelLocale.store(language);
        Woc::english.store(code!="ru");
        if (Woc::Text("Язык","Language")!=input.substr(first+1,last-first-1)) return 5;
        if (Woc::ActivePanel(Woc::Language::Game,language)!=language) return 6;
        for (const auto& row:Woc::labels)
            if (std::string_view(Woc::Lookup(row.key,int(language)))!=
                    (language==P::Default ? row.key : row.value[int(language)-1])) return 7;
        if (language!=P::Default)
            for (auto key:{"Team link","Release to send","Choose with arrows","Confirmed","Hold position","Danger","Need help","Ready"}) {
                const auto* value=Woc::Text("",key);
                bool found=false;
                for (const auto& row:Woc::labels)
                    if (std::string_view(key)==row.key) {
                        found=true;
                        if (!*value || std::string_view(value)!=row.value[int(language)-1]) return 8;
                    }
                if (!found) return 9;
            }
        ++tested;
    }
    if (!ru || !en) return 3;
    std::cout<<"PASS "<<tested<<" local game text pairs, both stock labels, nine languages, stored preferences, translated labels and English fallback\n";
}
