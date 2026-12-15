#pragma once
#include "FieldHud.h"
#include "coop/Language.h"

namespace coop::field {
// Geometry and paint are shared between the plugin and the draw-list test.
struct Briefing : Canvas {
    static constexpr ImU32 dark=IM_COL32(29,33,40,255), line=IM_COL32(56,62,70,255);
    static constexpr ImU32 aqua=IM_COL32(123,216,255,255);
    void Nav(Box b,int n,const char* label,bool selected,bool hot) const {
        const auto color=selected?ink:white;
        Fill(b,hot?red:selected?white:ink);
        if (selected) Fill({b.x,b.y,4*s,b.h},red);
        const auto code="0"+std::to_string(n+1);
        Text({b.x+11*s,b.y,28*s,b.h},code,14,hot?white:selected?red:mist,true,.5f);
        Text({b.x+46*s,b.y,b.w-52*s,b.h},label,17,hot?white:color);
    }
    void Agent(Box b,const char* number,std::string_view name,std::string_view status,bool local) const {
        const auto tone=local?white:red;
        Fill(b,ink);
        const float h=b.h;
        Fill({b.x,b.y,h,h},tone);
        Text({b.x,b.y,h,h},number,h/s*.41f,local?ink:white,true,.5f);
        const float x=b.x+h+14*s,w=b.w-h-24*s;
        Text({x,b.y+4*s,w,h*.36f},status,14,local?mist:aqua);
        Text({x,b.y+h*.36f,w,h*.59f},name,23,white);
        Fill({b.x+h,b.Bottom()-2*s,b.w-h,2*s},local?mist:aqua);
    }
    void Info(Box b,std::string_view title,std::string_view value,ImU32 tone=white) const {
        Fill(b,dark);
        Text({b.x+12*s,b.y+4*s,b.w-22*s,b.h*.4f},title,15,mist,false);
        Text({b.x+12*s,b.y+b.h*.39f,b.w-22*s,b.h*.57f},value,21,tone);
    }
    void Value(Box b,std::string_view key,std::string_view value,bool hot=false) const {
        Fill(b,hot?red:dark);
        Text({b.x+15*s,b.y,b.w*.69f-15*s,b.h},key,17,hot?white:mist,false);
        Text({b.x+b.w*.69f,b.y,b.w*.31f-15*s,b.h},value,18,white,true,1);
    }
    struct AgentStats {
        const char* number;
        std::string_view name,role;
        bool active;
        bool cleared;
    };
    float Progress(float x,float y,float width,Rating grade,AgentStats me,AgentStats peer,
                   const std::array<Score,7>& stats) const {
        const auto w=(width-10*s)*.5f;
        RatingStrip({x,y,width,70*s},grade);
        for (int i=0;i<2;++i) {
            const auto& a=i?peer:me;
            const auto left=x+i*(w+10*s);
            Agent({left,y+81*s,w,63*s},a.number,a.name,a.role,i==0);
            float top=y+146*s;
            for (const auto& stat:stats) {
                Value({left,top,w,35*s},stat.label,a.active?std::to_string(i?stat.theirs:stat.mine):"-");
                top+=36*s;
            }
            Value({left,top,w,35*s},Woc::Text("Запись удалена","Evidence erased"),
                  !a.active?"-":a.cleared?Woc::Text("Да","Yes"):Woc::Text("Нет","No"));
        }
        return 433*s;
    }
    // A standard button owns focus, keyboard navigation and clipping. The
    // displayed text never participates in the widget ID.
    bool Action(int index,const char* label,float width,float height,bool selected=false,bool nav=false,
                const char* icon=nullptr,bool primary=false) const {
        ImGui::PushID(index);
        const bool fire=ImGui::Button("##action",{width,height});
        const bool hot=ImGui::IsItemHovered() || ImGui::IsItemFocused();
        const auto pos=ImGui::GetItemRectMin();
        const Box box{pos.x,pos.y,width,height};
        if (nav) Nav(box,index,label,selected,hot);
        else {
            const bool paper=selected && !hot;
            Fill(box,hot||primary?red:paper?white:ink);
            const auto start=icon?47.f:15.f;
            if (icon) Text({pos.x+9*s,pos.y,29*s,height},icon,23,paper?ink:white,true,.5f);
            Text({pos.x+start*s,pos.y,width-(start+8)*s,height},label,18,paper?ink:white);
            if (selected) Fill({pos.x,pos.y+height-3*s,width,3*s},red);
        }
        if (Width(label,18)>width-55*s && ImGui::IsItemHovered()) ImGui::SetTooltip("%s",label);
        ImGui::PopID();
        return fire;
    }
    bool Toggle(const char* label,bool* on) const {
        ImGui::PushID(label);
        const auto width=ImGui::GetContentRegionAvail().x, height=41*s;
        const bool fire=ImGui::Button("##choice",{width,height});
        if (fire) *on=!*on;
        const auto p=ImGui::GetItemRectMin();
        const bool hot=ImGui::IsItemHovered() || ImGui::IsItemFocused();
        Fill({p.x,p.y,width,height},hot?red:dark);
        Text({p.x+12*s,p.y,width-101*s,height},label,17,white);
        Text({p.x+width-95*s,p.y,51*s,height},*on?Woc::Text("Вкл.","On"):Woc::Text("Выкл.","Off"),15,
             hot||*on?white:mist,true,1);
        Fill({p.x+width-35*s,p.y+14*s,24*s,13*s},*on?(hot?white:red):line);
        Fill({p.x+width-(*on?21:33)*s,p.y+16*s,8*s,9*s},hot&&*on?red:white);
        if (ImGui::IsItemHovered() && Width(label,17)>width-101*s) ImGui::SetTooltip("%s",label);
        ImGui::PopID();
        return fire;
    }
};
}
