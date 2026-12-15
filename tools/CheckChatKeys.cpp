// Standalone Windows test. Exercise the same binding parser as the DLL.
#include "../plugin/Src/Hotkeys.cpp"
#include <cstdio>
#include <string_view>

int main() {
    using namespace Hotkeys;
    for (bool english:{false,true}) {
        Woc::english.store(english);
        ResetAll();
        const auto info=Describe(Action::OpenChat);
        if (std::string_view(info.key)!="chat" || std::string_view(info.fallback)!="F5") return 1;
        if (Get(Action::OpenChat).vk!=VK_F5 || Get(Action::OpenChat).mods) return 2;
        for (int i=0;i<c_Count;++i) {
            const auto action=static_cast<Action>(i);
            if (std::string_view(Describe(action).key)=="open_window") return 3;
            const auto bind=Get(action);
            if (action==Action::TeamLink && bind!=Bind{VK_F6,0}) return 15;
            if (bind.vk==VK_MBUTTON || (bind.vk>=VK_NUMPAD0 && bind.vk<=VK_DIVIDE)) return 16;
            if (bind.vk==VK_F2 || (action!=Action::OpenChat && bind.vk==VK_F5 && !bind.mods)) return 4;
        }
        Bind changed;
        if (!Parse("ctrl+y",changed)) return 5;
        Set(Action::OpenChat,changed);
        if (Name(Get(Action::OpenChat))!="CTRL+Y") return 6;
        Set(Action::OpenChat,{});
        if (Get(Action::OpenChat).vk) return 7;
        ResetAll();
        if (Name(Get(Action::OpenChat))!="F5") return 8;
        if (Configured(Action::OpenChat,{'T',0},false).vk!=VK_F5) return 9;
        if (Configured(Action::OpenChat,{'T',0},true).vk!='T') return 10;
        if (Configured(Action::OpenChat,{},false).vk) return 11;
        if (Configured(Action::OpenChat,changed,false)!=changed) return 12;
        if (Configured(Action::OpenChat,{'T',Mod_Ctrl},false).vk!='T') return 13;
        if (Configured(Action::TeamLink,{'T',0},false).vk!='T') return 14;
    }
    std::puts("PASS team chat binding, both languages, F5, F6, no mouse or keypad defaults, legacy T migration, no default key conflict, custom binding, off and reset");
    return 0;
}