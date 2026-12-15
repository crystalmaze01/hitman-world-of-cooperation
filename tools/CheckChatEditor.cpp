// Standalone Windows regression against the SDK's own ImGui build, without a game process.
#include <imgui.h>
#include <cstdio>
#include <string_view>
#include <array>
#ifdef BASELINE
struct Field {
    char text[161]{};
    bool first=true;
    std::string_view Text() const { return text; }
    int Poll() {
        if (first) { ImGui::SetKeyboardFocusHere();first=false; }
        return ImGui::InputTextWithHint("##TeamDraft","Message",text,sizeof(text),ImGuiInputTextFlags_EnterReturnsTrue)?1:0;
    }
};
#else
#include "../plugin/Src/TeamChat.h"
using Field = Woc::TeamField<160>;
#endif

int main() {
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.DisplaySize={1280,720};
    io.IniFilename=nullptr;
    io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard;
    unsigned char* pixels=nullptr;
    int width=0,height=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&width,&height);
    Field field;
    auto frame=[&](const char* chars="",bool appear=false) {
        io.AddInputCharactersUTF8(chars);
        ImGui::NewFrame();
        if (appear) ImGui::SetNextWindowFocus();
        ImGui::Begin("##WocTeamChat",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
            ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize);
        int result=int(field.Poll());
#ifndef BASELINE
        field.Draw("Message");
#endif
        ImGui::End();
        ImGui::Render();
        return result;
    };
    frame("A",true);
    frame();frame();frame();
    frame("Б");frame();
    if (field.Text()!="AБ") {std::puts("FAIL first frame glyph was lost");return 1;}
#ifndef BASELINE
    auto key=[&](ImGuiKey button) {
        io.AddKeyEvent(button,true);int result=frame();
        io.AddKeyEvent(button,false);frame();
        return result;
    };
    frame("вг");frame();
    key(ImGuiKey_Backspace);
    key(ImGuiKey_LeftArrow);
    frame("x");frame();
    if (field.Text()!="AБxв") return 2;
    key(ImGuiKey_Delete);
    if (field.Text()!="AБx" || key(ImGuiKey_Enter)!=1) return 3;
    field={};
    frame("Привет");frame();
    if(field.Text()!="Привет" || key(ImGuiKey_Escape)!=2) return 4;
    field={};
    for(int i=0;i<79;i++) frame("я");
    frame("aя");frame();
    if(field.Text().size()!=159 || field.Text().back()!='a') return 5;
    key(ImGuiKey_Home); key(ImGuiKey_Delete); key(ImGuiKey_End);frame("x");frame();
    if(field.Text().size()!=158 || field.Text().back()!='x') return 6;
    if(key(ImGuiKey_KeypadEnter)!=1) return 7;
    field={};
    field.Paste("AЯ🤣\r\n/next");
    if (field.Text()!="AЯ🤣") return 8;
    key(ImGuiKey_Backspace);
    if (field.Text()!="AЯ") return 9;
    field.Paste("\xF0\x80");
    field.Paste("\xC0\x82");
    if (field.Text()!="AЯ") return 10;
    io.AddKeyEvent(ImGuiMod_Ctrl,true);frame();
    key(ImGuiKey_A);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);frame();
    frame("вместе");frame();
    if (field.Text()!="вместе") return 11;
    for (int i=0;i<100;i++) frame();
    if (field.Text()!="вместе") return 12;
    std::puts("PASS SDK editor first-frame Latin, Cyrillic, drawing, paste, selection, navigation, deletion, UTF-8 limit, Enter, keypad and Escape");
#endif
    ImGui::DestroyContext();
    return 0;
}
