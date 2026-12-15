#pragma once
#include <atomic>
#include "coop/PanelStrings.h"
#include <string_view>
namespace Woc {
    // Display only. Never translate wire identifiers, configuration keys or player chat.
    enum class Language { Game, Russian, English, French, German, Italian, Spanish, Japanese, Chinese, Traditional };
    constexpr Language Preference(std::string_view code) noexcept {
        if (code=="ru") return Language::Russian;
        if (code=="en") return Language::English;
        if (code=="fr") return Language::French;
        if (code=="de") return Language::German;
        if (code=="it") return Language::Italian;
        if (code=="es") return Language::Spanish;
        if (code=="jp" || code=="ja") return Language::Japanese;
        if (code=="cn" || code=="zh-CN") return Language::Chinese;
        if (code=="tc" || code=="zh-TW") return Language::Traditional;
        return Language::Game;
    }
    constexpr const char* Code(Language preference) noexcept {
        constexpr const char* codes[]={"auto","ru","en","fr","de","it","es","jp","cn","tc"};
        const auto i=static_cast<unsigned>(preference);
        return codes[i<10 ? i : 0];
    }
    constexpr bool UseEnglish(Language preference, Language detected, bool fallback=true) noexcept {
        const auto active=preference==Language::Game ? detected : preference;
        return active==Language::Game ? fallback : active!=Language::Russian;
    }
    // Probe only fixed stock labels ("Language" and "Cancel"). No chat,
    // voice settings, system locale or other player data enter this decision.
    // In the supported game text tables only Russian uses Cyrillic here.
    constexpr Language LabelLanguage(std::string_view label) noexcept {
        if (label.empty() || label.size()>96 || label.find("UI_")!=label.npos ||
            label.front()=='$' || label.front()=='<' || label.front()=='[') return Language::Game;
        bool translated=false;
        for (size_t i=0;i<label.size();++i) {
            unsigned char c=label[i];
            if ((c==0xd0 || c==0xd1) && i+1<label.size() &&
                (static_cast<unsigned char>(label[i+1])&0xc0)==0x80) return Language::Russian;
            if ((c>='a' && c<='z') || (c>='A' && c<='Z') || c>=0xe0) translated=true;
        }
        return translated ? Language::English : Language::Game;
    }
    constexpr Language Agree(Language a, Language b) noexcept {
        // The text resources can be replaced at different times during a language change.
        if (a==Language::Game) return b;
        return b==Language::Game || a==b ? a : Language::Game;
    }
    // Additional Latin HUD labels use the same local game tables as the
    // native menu. Other scripts stay on the SDK's available font atlas.
    enum class PanelLocale { Default, French, German, Italian, Spanish, Japanese, Chinese, Traditional };
    constexpr PanelLocale ActivePanel(Language setting,PanelLocale game) {
        if (setting==Language::Game) return game;
        return setting<Language::French ? PanelLocale::Default : PanelLocale(int(setting)-2);
    }
    constexpr PanelLocale PanelCode(std::string_view title) {
        if (title=="Langue") return PanelLocale::French;
        if (title=="Sprache") return PanelLocale::German;
        if (title=="Lingua") return PanelLocale::Italian;
        if (title=="Idioma") return PanelLocale::Spanish;
        if (title=="言語") return PanelLocale::Japanese;
        if (title=="语言") return PanelLocale::Chinese;
        if (title=="語言") return PanelLocale::Traditional;
        return PanelLocale::Default;
    }
    inline std::atomic<PanelLocale> panelLocale{PanelLocale::Default};
    inline constexpr bool defaultEnglish = true;
    inline std::atomic_bool english{defaultEnglish};
    inline bool English() noexcept { return english.load(std::memory_order_relaxed); }
    inline const char* Local(const char* ru,const char* en) noexcept {
        if (!English()) return ru;
        return Lookup(en,static_cast<int>(panelLocale.load(std::memory_order_relaxed)));
    }
    inline const char* Panel(const char* ru,const char* en,const char* fr,const char* de,const char* it,const char* es) {
        if (!English()) return ru;
        switch (panelLocale.load(std::memory_order_relaxed)) {
        case PanelLocale::French: return fr;
        case PanelLocale::German: return de;
        case PanelLocale::Italian: return it;
        case PanelLocale::Spanish: return es;
        default: return Local(ru,en);
        }
    }
    inline const char* Text(const char* ru, const char* en) noexcept { return Local(ru,en); }
}
