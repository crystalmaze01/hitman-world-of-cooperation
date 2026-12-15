#pragma once
#include <imgui.h>
#include <array>
#include <cstring>
#include <string_view>

namespace Woc {
// This one-line composer owns text only while the SDK has given our team
// window focus. Read the current frame's text events immediately. A deferred
// navigation request to InputText can lose characters on that first frame.
template<size_t Capacity>
struct TeamField {
    enum class Result { Editing, Send, Cancel };
    std::array<char,Capacity+1> bytes{};
    size_t cursor=0, size=0;
    bool selectAll=false;

    std::string_view Text() const { return {bytes.data(),size}; }
    static bool Continuation(char ch) { return (ch & 0xc0)==0x80; }
    size_t Prev() const {
        size_t i=cursor;
        if (i) do { --i; } while (i && Continuation(bytes[i]));
        return i;
    }
    size_t Next() const {
        size_t i=cursor;
        if (i<size) do { ++i; } while (i<size && Continuation(bytes[i]));
        return i;
    }
    void Erase(size_t a,size_t b) {
        if (selectAll) { *this={};return; }
        std::memmove(bytes.data()+a,bytes.data()+b,size-b+1);
        cursor=a;
        size-=b-a;
    }
    bool Put(unsigned c) {
        if (c<32 || (c>=127 && c<160) || c>0x10ffff || (c>=0xd800 && c<=0xdfff) ||
            c==0x2028 || c==0x2029) return true;
        const size_t n=c<128?1:c<2048?2:c<65536?3:4;
        if (selectAll) *this={};
        if (size+n>Capacity) return false;
        auto* p=bytes.data()+cursor;
        std::memmove(p+n,p,size-cursor+1);
        for (size_t j=n-1;j;j--) { p[j]=char(128|(c&63));c>>=6; }
        p[0]=char(c | (n==1?0:n==2?192:n==3?224:240));
        size+=n; cursor+=n;
        return true;
    }
    void Paste(const char* text) {
        if (!text) return;
        // A bounded single line, including for a large clipboard or bad UTF-8.
        const auto* p=reinterpret_cast<const unsigned char*>(text);
        for (size_t count=0;count<Capacity && *p && *p!=10 && *p!=13;++count) {
            unsigned c=*p++;
            if (c>=128) {
                if (c<194 || c>244) break;
                const int more=c<224?1:c<240?2:3;
                c&=63u>>more;
                for (int j=0;j<more;j++) {
                    if ((*p&0xc0)!=0x80) return;
                    c=(c<<6)|(*p++&63);
                }
                if ((more==2 && c<2048) || (more==3 && c<65536)) break;
            }
            if (!Put(c)) break;
        }
    }
    Result Poll() {
        auto& io=ImGui::GetIO();
        ImGui::SetNextFrameWantCaptureKeyboard(true);
        const auto key=[](ImGuiKey k){return ImGui::IsKeyPressed(k,false);};
        const bool cancelled=key(ImGuiKey_Escape);
        const bool submit=key(ImGuiKey_Enter) || key(ImGuiKey_KeypadEnter);
        const bool ctrl=io.KeyCtrl && !io.KeyAlt;
        if (ctrl && key(ImGuiKey_A)) selectAll=size!=0;
        if (ctrl && key(ImGuiKey_V)) Paste(ImGui::GetClipboardText());
        if (key(ImGuiKey_Home)) { cursor=0;selectAll=false; }
        if (key(ImGuiKey_End)) { cursor=size;selectAll=false; }
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) { cursor=selectAll?0:Prev();selectAll=false; }
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) { cursor=selectAll?size:Next();selectAll=false; }
        if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) Erase(Prev(),cursor);
        if (ImGui::IsKeyPressed(ImGuiKey_Delete)) Erase(cursor,Next());
        if (!ctrl && !cancelled)
            for (auto c:io.InputQueueCharacters) if (!Put(c)) break;
        io.InputQueueCharacters.resize(0);
        return cancelled?Result::Cancel:submit?Result::Send:Result::Editing;
    }

    void Draw(const char* hint) const {
        const auto a=ImGui::GetCursorScreenPos();
        const float h=ImGui::GetTextLineHeight(), pad=h*.55f;
        const float width=ImGui::GetContentRegionAvail().x;
        const ImVec2 b{a.x+width,a.y+h+2*pad};
        ImGui::Dummy({width,b.y-a.y});
        auto* draw=ImGui::GetWindowDrawList();
        draw->AddRectFilled(a,b,IM_COL32(241,241,241,255));
        const auto* start=bytes.data();
        const float lead=ImGui::CalcTextSize(start,start+cursor).x;
        const float offset=lead+2*pad+2>width ? lead+2*pad+2-width : 0;
        const ImVec2 pos{a.x+pad-offset,a.y+pad};
        draw->PushClipRect(a,b,true);
        if (selectAll)
            draw->AddRectFilled(pos,{pos.x+ImGui::CalcTextSize(start).x,pos.y+h},IM_COL32(203,9,24,255));
        draw->AddText(pos,selectAll?IM_COL32_WHITE:size?IM_COL32(23,25,30,255):IM_COL32(99,103,112,255),
                      size?start:hint);
        if (!selectAll && int(ImGui::GetTime()*2)%2==0)
            draw->AddRectFilled({pos.x+lead-2,pos.y},{pos.x+lead,pos.y+h},IM_COL32(212,0,20,255));
        draw->PopClipRect();
    }
};
}
