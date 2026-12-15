#pragma once
#include "coop/FieldMap.h"
#include <imgui.h>
#include <string>
#include <string_view>
#include <vector>
#include <cfloat>
#include <array>

namespace coop::field {
constexpr ImU32 white=IM_COL32(249,250,250,255), ink=IM_COL32(22,25,30,255),
    slate=IM_COL32(39,44,51,255), mist=IM_COL32(211,216,220,255),
    red=IM_COL32(225,10,35,255), amber=IM_COL32(255,201,60,255);
inline ImU32 Alpha(ImU32 c,float a) {
    return (c & ~IM_COL32_A_MASK) | (ImU32(std::clamp(a,0.f,1.f)*float(c>>IM_COL32_A_SHIFT))<<IM_COL32_A_SHIFT);
}
struct Row { std::string text; ImU32 color=white; };
enum class Rank { Hidden, Clean, Recorded, Lost, Pending };
struct Rating {
    Rank rank=Rank::Hidden;
    std::string_view caption, title, detail;
    ImU32 Tone() const {
        if (rank==Rank::Recorded) return amber;
        if (rank==Rank::Lost) return IM_COL32(255,111,113,255);
        if (rank==Rank::Pending) return mist;
        return IM_COL32(113,225,199,255);
    }
};
struct Score { std::string_view label; unsigned mine, theirs; };
struct Identity {
    std::string name,distance,number,detail,signal;
    ImU32 color=white;
    float vitality=1;
    bool danger=false;
};

struct Canvas {
    ImDrawList* dl;
    ImFont *bold,*body;
    float s;
    Box screen;
    ImVec2 At(float x,float y) const { return {std::round(x),std::round(y)}; }
    void Fill(Box b,ImU32 c) const {
        if (b.w>0 && b.h>0) dl->AddRectFilled(At(b.x,b.y),At(b.Right(),b.Bottom()),c);
    }
    void Rule(float x,float y,float end,float y2,ImU32 c,float w=1) const {
        dl->AddLine(At(x,y),At(end,y2),c,std::max(1.f,w*s));
    }
    float Width(std::string_view t,float px,bool heavy=true) const {
        return t.empty()?0.f:(heavy?bold:body)->CalcTextSizeA(px*s,FLT_MAX,0,t.data(),t.data()+t.size()).x;
    }
    void Text(Box b,std::string_view text,float px,ImU32 c,bool heavy=true,float align=0) const {
        if (text.empty() || b.w<2 || b.h<2) return;
        const auto* start=text.data();
        const auto* last=start+text.size();
        const auto fs=std::min(px*s,b.h);
        auto* f=heavy?bold:body;
        auto width=f->CalcTextSizeA(fs,FLT_MAX,0,start,last).x;
        const bool shorten=width>b.w;
        std::string clipped;
        if (shorten) {
            const auto dots=f->CalcTextSizeA(fs,FLT_MAX,0,"...").x;
            if (dots>b.w) return;
            const char* cut=start;
            f->CalcTextSizeA(fs,b.w-dots,0,start,last,&cut);
            clipped.assign(start,cut);
            clipped+="...";
            start=clipped.data();last=start+clipped.size();
            width=f->CalcTextSizeA(fs,FLT_MAX,0,start,last).x;
        }
        const auto pos=At(b.x+std::max(0.f,b.w-width)*align,b.y+(b.h-fs)*.5f);
        const ImVec4 clip(b.x,b.y,b.Right(),b.Bottom()+1);
        dl->AddText(f,fs,pos,c,start,last,0,&clip);
    }

    // The supplied three-part insignia is drawn in one colour at HUD size.
    // Use fixed subdivision so the thin centre survives at small scales.
    void Emblem(float x,float y,float r,ImU32 c) const {
        auto p=[&](float u,float v) { return ImVec2{x+(u-600)*r/600,y+(v-550)*r/600}; };
        auto curve=[&](float a,float b,float d,float e,float f,float g) {
            dl->PathBezierCubicCurveTo(p(a,b),p(d,e),p(f,g),8);
        };
        auto close=[&]() {
            dl->_Path.pop_back(); // the final cubic ends at the starting vertex
            dl->PathFillConcave(c);
        };
        dl->PathLineTo(p(600,86));
        curve(481,277,669,284,609,520);
        dl->PathLineTo(p(535,555));
        curve(628,315,393,347,600,86);
        close();
        dl->PathLineTo(p(100,500));
        curve(242,416,397,388,515,386);
        curve(231,461,268,564,525,650);
        dl->PathLineTo(p(525,974));
        curve(376,727,5,795,447,1007);
        curve(105,938,-58,798,31,675);
        curve(62,768,364,778,404,713);
        curve(442,652,251,534,100,500);
        close();
        dl->PathLineTo(p(625,300));
        curve(830,312,929,358,1016,420);
        curve(760,524,646,611,765,659);
        curve(933,735,1152,702,1189,595);
        curve(1256,789,897,873,666,913);
        curve(1219,729,675,627,600,875);
        dl->PathLineTo(p(600,625));
        curve(888,453,855,371,625,300);
        close();
    }

    // Only the moving teammate gets tracking brackets.
    void Locator(float x,float y,float r,ImU32 c) const {
        for (auto k:{-1.f,1.f}) {
            const auto end=x+k*r;
            const auto edge=y+k*r;
            Rule(end,edge,x-k*r*.15f,edge,c,2);
            Rule(end,edge,end,y-k*r*.15f,c,2);
        }
        dl->AddCircleFilled({x,y},r*.32f,c,12);
    }

    Box Tag(Placements& positions,ImVec2 head,const Identity& id,float alpha,bool pulse) const {
        const float h=26*s, badge=h+4*s;
        const float dw=Width(id.distance,14,false)+16*s;
        const float minW=std::min(124*s,screen.w*.43f);
        const float w=std::clamp(std::max({badge+Width(id.name,17)+dw+17*s,
            Width(id.detail,13,false)+18*s, Width(id.signal,14)+18*s}),minW,std::min(286*s,screen.w*.43f));
        const float sub=id.detail.empty()?0:20*s;
        const float extra=id.signal.empty()?0:22*s;
        const float height=h+sub+extra+2*s;
        const auto rect=positions.Take({head.x-w*.5f,head.y-height-19*s,w,height},4*s);
        if (!rect.w) return {};
        const float y=rect.y+extra;
        const float x=rect.x;
        const float cx=std::clamp(head.x,x+6*s,rect.Right()-6*s);
        if (rect.Bottom()<head.y-6*s) {
            Rule(cx,rect.Bottom(),head.x,head.y-5*s,Alpha(white,alpha*.8f),1);
            dl->AddCircleFilled(head,3*s,Alpha(ink,alpha),12);
            dl->AddCircleFilled(head,1.8f*s,Alpha(white,alpha),12);
        }
        if (extra>0) {
            Fill({x,rect.y,w,extra},Alpha(red,alpha));
            Text({x+8*s,rect.y,w-16*s,extra},id.signal,14,Alpha(white,alpha));
        }
        Fill({x,y,w,h},Alpha(ink,.91f*alpha));
        Fill({x,y,badge,h},Alpha(id.danger || pulse?red:white,alpha));
        Text({x,y,badge,h},id.number,16,Alpha(id.danger || pulse?white:ink,alpha),true,.5f);
        Text({x+badge+8*s,y,w-badge-dw-8*s,h},id.name,17,Alpha(white,alpha));
        Text({x+w-dw,y,dw-8*s,h},id.distance,14,Alpha(mist,alpha),false,1);
        Fill({x,y+h,w,2*s},Alpha(ink,alpha));
        Fill({x,y+h,w*std::clamp(id.vitality,0.f,1.f),2*s},Alpha(id.color,alpha));
        if (sub>0) {
            Fill({x,y+h+2*s,w,sub},Alpha(slate,alpha*.93f));
            Text({x+8*s,y+h+2*s,w-16*s,sub},id.detail,13,Alpha(mist,alpha),false);
        }
        return rect;
    }

    static constexpr float panelWidth=227.f;
    // Same semantic badge on the live panel, mission page and debrief.
    // The outline and interior mark remain readable in monochrome.
    void RankBadge(float x,float y,float r,Rating grade) const {
        const auto tone=grade.Tone();
        const auto line=[&](float a,float b,float c,float d) {
            Rule(x+r*a,y+r*b,x+r*c,y+r*d,tone,r/s*.14f);
        };
        line(-1,0,0,-1); line(0,-1,1,0); line(1,0,0,1); line(0,1,-1,0);
        if (grade.rank==Rank::Clean) {
            line(-.42f,0,-.12f,.29f); line(-.12f,.29f,.42f,-.3f);
        } else if (grade.rank==Rank::Lost) {
            line(-.31f,-.31f,.31f,.31f); line(-.31f,.31f,.31f,-.31f);
        } else if (grade.rank==Rank::Recorded) {
            dl->AddCircleFilled(At(x,y),r*.33f,tone,16);
        } else line(-.34f,0,.34f,0);
    }
    void RatingStrip(Box b,Rating grade,bool compact=false) const {
        const auto tone=grade.Tone();
        Fill(b,Alpha(ink,.98f));
        const float badge=compact?33*s:68*s;
        Fill({b.x,b.y,badge,b.h},Alpha(tone,.1f));
        Fill({b.x,b.y,2*s,b.h},tone);
        RankBadge(b.x+badge*.52f,b.y+b.h*.5f,compact?9*s:18*s,grade);
        const float x=b.x+badge+(compact?8:16)*s, width=b.Right()-x-8*s;
        if (compact) {
            Text({x,b.y+2*s,width,16*s},grade.caption,11,tone);
            Text({x,b.y+17*s,width,19*s},grade.title,14,white);
        } else {
            const bool extra=!grade.detail.empty();
            Text({x,b.y+(extra?4:10)*s,width,18*s},grade.caption,13,tone);
            Text({x,b.y+(extra?21:28)*s,width,25*s},grade.title,21,white);
            if (extra) Text({x,b.y+46*s,width,20*s},grade.detail,15,mist,false);
        }
    }
    Box Debrief(std::string_view heading,std::string_view clock,Rating grade,
                std::string_view me,std::string_view partner,const std::array<Score,6>& stats,Anchor anchor={}) const {
        const auto w=std::min(552*s,screen.w*.88f);
        const float h=336*s;
        auto pos=anchor.Place(screen,{screen.x+(screen.w-w)*.5f,screen.y+std::min(screen.h*.115f,std::max(0.f,screen.h-h)),w,h});
        const float x=pos.x,y=pos.y;
        const float a=w*.43f,col=(w-a-12*s)/(partner.empty()?1:2);
        Fill({x,y,w,h},Alpha(ink,.97f));
        Fill({x,y,w,46*s},white);
        Fill({x,y,46*s,46*s},red);
        Emblem(x+23*s,y+23*s,19*s,white);
        Text({x+60*s,y,w-154*s,46*s},heading,22,ink);
        Text({x+w-90*s,y,77*s,46*s},clock,18,ink,true,1);
        RatingStrip({x,y+46*s,w,70*s},grade);
        Fill({x,y+116*s,w,34*s},slate);
        Text({x+a,y+116*s,col,34*s},me,16,white,true,.5f);
        if (!partner.empty()) Text({x+a+col,y+116*s,col,34*s},partner,16,white,true,.5f);
        float yy=y+150*s;
        for (const auto& item:stats) {
            Fill({x+15*s,yy,w-30*s,1},Alpha(white,.13f));
            Text({x+16*s,yy,a-19*s,31*s},item.label,16,mist,false);
            Text({x+a,yy,col,31*s},std::to_string(item.mine),17,white,true,.5f);
            if (!partner.empty()) Text({x+a+col,yy,col,31*s},std::to_string(item.theirs),17,white,true,.5f);
            yy+=31*s;
        }
        return {x,y,w,h};
    }

    Box Status(Box space,bool left,bool bottom,const Identity& id,std::string_view info,
               const std::vector<Row>& rows,float opacity,Rating grade={},Anchor anchor={}) const {
        const float width=std::min(panelWidth*s,space.w);
        const float height=(57+21*float(rows.size())+(grade.rank==Rank::Hidden?0:39))*s;
        const auto box=anchor.Place(space,{left?space.x:space.Right()-width,bottom?space.Bottom()-height:space.y,width,height});
        const float x=box.x,y=box.y,tab=36*s;
        const auto shade=std::clamp(opacity,0.f,1.f);
        Fill(box,Alpha(ink,shade));
        Fill({x,y,width,32*s},Alpha(slate,.55f+.45f*shade));
        Fill({x,y,tab,32*s},red);
        if (id.number.empty()) Emblem(x+tab*.5f,y+16*s,13*s,white);
        else Text({x,y,tab,32*s},id.number,18,white,true,.5f);
        const float distance=std::min(width*.35f,Width(id.distance,15,false)+12*s);
        Text({x+tab+10*s,y,width-tab-distance-21*s,32*s},id.name,18,white);
        Text({box.Right()-distance-9*s,y,distance,32*s},id.distance,15,white,false,1);
        Fill({x,y+32*s,width,2*s},Alpha(ink,.7f));
        Fill({x,y+32*s,width*std::clamp(id.vitality,0.f,1.f),2*s},id.color);
        Fill({x,y+34*s,width,23*s},Alpha(ink,.29f));
        Text({x+9*s,y+34*s,width-18*s,23*s},info,14,white,false);
        float yy=y+57*s;
        for (const auto& row:rows) {
            Fill({x,yy,width,21*s},Alpha(ink,.29f));
            Text({x+9*s,yy,width-18*s,21*s},row.text,14,row.color);
            yy+=21*s;
        }
        if (grade.rank!=Rank::Hidden) RatingStrip({x,yy,width,39*s},grade,true);
        return box;
    }

    void Mark(ImVec2 p,int kind,ImU32 tone,float size) const {
        const auto shadow=Alpha(ink,float(tone>>IM_COL32_A_SHIFT)/255);
        const float r=size*s;
        if (kind==2) {
            dl->AddCircleFilled(p,r,shadow,24);
            dl->AddCircle(p,r,tone,24,1.7f*s);
            dl->AddCircleFilled(p,r*.4f,tone,14);
        } else if (kind==1) {
            dl->AddTriangleFilled({p.x,p.y-r},{p.x-r,p.y+r*.8f},{p.x+r,p.y+r*.8f},tone);
            Fill({p.x-s,p.y-r*.42f,2*s,r*.58f},shadow);
            Fill({p.x-s,p.y+r*.36f,2*s,2*s},shadow);
        } else {
            Fill({p.x-r,p.y-r,2*r,2*r},shadow);
            Fill({p.x-r+s*1.6f,p.y-r+s*1.6f,2*r-3.2f*s,2*r-3.2f*s},tone);
        }
    }

    void Edge(Placements& positions,ImVec2 towards,std::string_view label,ImU32 tint) const {
        const auto area=positions.safe;
        const float half=std::min(118*s,.2f*area.w);
        const auto cx=area.x+area.w*.5f,cy=area.y+area.h*.5f;
        const float dx=towards.x-cx,dy=towards.y-cy;
        const float t=std::max(std::abs(dx)/std::max(1.f,area.w*.5f-half),
                               std::abs(dy)/std::max(1.f,area.h*.5f-16*s));
        if (!std::isfinite(t) || t<.001f) return;
        const float w=std::min(half*2,Width(label,14)+37*s);
        const auto b=positions.Take({cx+dx/t-w*.5f,cy+dy/t-12*s,w,24*s},4*s);
        if (!b.w) return;
        Fill(b,Alpha(ink,.86f*float(tint>>24)/255.f));
        const float a=std::atan2(dy,dx);
        const float x=dx>0?b.Right()-12*s:b.x+12*s;
        const float y=b.y+12*s;
        auto ray=[&](float angle){return ImVec2{x+7*s*std::cos(angle),y+7*s*std::sin(angle)};};
        dl->AddTriangleFilled(ray(a),ray(a+2.35f),ray(a-2.35f),tint);
        Text({b.x+(dx>0?7:22)*s,b.y,b.w-29*s,b.h},label,14,Alpha(white,float(tint>>24)/255.f));
    }

    // A copy of the HUD canvas is scaled to the space left by the session panel.
    Box MapFrame(Box safe,float top,bool left,bool bottom,float scale) {
        const float k=s;
        const float available=(bottom?top-safe.y:safe.Bottom()-top)-9*k;
        const float ratio=std::min({scale*panelWidth/183.f,available/(150*k),safe.w*.42f/(183*k)});
        if (!std::isfinite(ratio) || ratio<.42f) return {};
        const float w=183*k*ratio,h=130*k*ratio;
        const float factor=k*std::min(ratio,1.32f);
        const float foot=20*factor;
        const Box frame{left?safe.x:safe.Right()-w,bottom?top-7*k-h-foot:top+7*k,w,h};
        if (frame.y<safe.y || frame.Bottom()+foot>safe.Bottom()) return {};
        s=factor;
        return frame;
    }

    struct Map {
        Box frame;
        Projection proj;
        ImVec2 Center() const { return {frame.x+proj.halfWidth,frame.y+proj.halfHeight}; }
        ImVec2 Pixel(Point p) const { return {Center().x+p.x,Center().y+p.y}; }
    };
    void MapBase(const Map& m,float opacity,std::string_view range) const {
        const auto b=m.frame;
        const auto c=m.Center();
        const float h=m.proj.halfHeight;
        Fill(b,Alpha(ink,opacity));
        const auto grid=Alpha(white,.16f);
        const float step=h*.5f;
        for (int i=-3;i<=3;i++) {
            const float xx=c.x+i*step, yy=c.y+i*step;
            if (std::abs(i*step)<m.proj.halfWidth) Rule(xx,b.y,xx,b.Bottom(),grid);
            if (std::abs(i)<2) Rule(b.x,yy,b.Right(),yy,grid);
        }
        // Camera heading, not an assertion about a player's visibility.
        dl->AddTriangleFilled(c,{c.x-.68f*h,b.y},{c.x+.68f*h,b.y},Alpha(white,.13f));
        Rule(c.x-.68f*h,b.y,c.x,c.y,Alpha(white,.22f));
        Rule(c.x+.68f*h,b.y,c.x,c.y,Alpha(white,.22f));
        const float aim=5*s;
        dl->AddTriangleFilled({c.x-aim,b.y},{c.x+aim,b.y},{c.x,b.y+aim},white);
        const float line=b.Bottom()+10*s;
        const float bar=step;
        Fill({b.x,b.Bottom(),b.w,20*s},Alpha(ink,.55f+opacity*.45f));
        Rule(b.x+7*s,line,b.x+7*s+bar,line,white);
        for (float dx:{0.f,bar*.5f,bar}) Rule(b.x+7*s+dx,line-3*s,b.x+7*s+dx,line+3*s,white);
        Text({b.x+10*s+bar,b.Bottom(),b.w-bar-17*s,20*s},range,13,white,true,1);
        for (float x:{b.x,b.Right()}) for (float y:{b.y,b.Bottom()}) {
            Rule(x,y,x+(x==b.x?7:-7)*s,y,white,1.4f);
            Rule(x,y,x,y+(y==b.y?7:-7)*s,white,1.4f);
        }
    }
    void Path(const Map& m,const Trace& trail,ImU32 tone,double now) const {
        if (trail.count<2) return;
        const auto b=m.frame;
        dl->PushClipRect({b.x,b.y},{b.Right(),b.Bottom()},true);
        for (int i=1;i<trail.count;++i) {
            const auto from=m.proj.Project(trail.At(i-1).at);
            const auto to=m.proj.Project(trail.At(i).at);
            if (!from.Valid() || !to.Valid()) continue;
            const auto a=m.Pixel(from),z=m.Pixel(to);
            const float weight=std::clamp(float(1-(now-trail.At(i).time)/Trace::life),0.f,1.f);
            if (std::abs(a.x-z.x)+std::abs(a.y-z.y)>.05f)
                dl->AddLine(a,z,Alpha(tone,weight*.83f),1.9f*s);
        }
        dl->PopClipRect();
    }
    void Local(const Map& m) const {
        const auto c=m.Center();
        for (float r:{8*s,6*s})
            dl->AddTriangleFilled({c.x,c.y-r},{c.x+r*.78f,c.y+r*.78f},{c.x-r*.78f,c.y+r*.78f},r==8*s?ink:white);
    }
    void Partner(const Map& m,Point world,float height,ImU32 color) const {
        const auto pos=m.proj.Project(world);
        if (!pos.Valid()) return;
        const auto pin=m.proj.Pin(pos,13*s);
        const auto p=m.Pixel(pin);
        const bool outside=pin.x!=pos.x || pin.y!=pos.y;
        const bool shared=std::hypot(pin.x,pin.y)<10*s;
        const auto r=(shared?9.f:outside?5.f:6.f)*s;
        if (outside) {
            const auto a=std::atan2(pos.y,pos.x);
            const auto tip=[&](float t){return ImVec2{p.x+10*s*std::cos(t),p.y+10*s*std::sin(t)};};
            dl->AddTriangleFilled(tip(a),tip(a+.46f),tip(a-.46f),color);
        }
        Fill({p.x-r-s,p.y-r-s,2*r+2*s,2*r+2*s},ink);
        Locator(p.x,p.y,r,color);
        if (std::abs(height)>2.5f) {
            const auto dy=height>0?-s:s;
            Rule(p.x-3*s,p.y+9*dy,p.x,p.y+12*dy,white,1.6f);
            Rule(p.x+3*s,p.y+9*dy,p.x,p.y+12*dy,white,1.6f);
        }
    }

    ImVec2 AidSize(std::string_view title,std::string_view detail) const {
        return {std::min(screen.w*.82f,std::max(Width(title,17),Width(detail,14,false))+75*s),51*s};
    }
    void Aid(Box b,std::string_view title,std::string_view detail,std::string_view key,float held,float left) const {
        const float tab=48*s,mid=b.y+24*s,x=b.x+tab/2;
        Fill(b,Alpha(ink,.94f));
        Fill({b.x,b.y,tab,tab},red);
        if (!key.empty()) Text({b.x,b.y,tab,tab},key,25,white,true,.5f);
        else {
            Fill({x-10*s,mid-2.5f*s,20*s,5*s},white);
            Fill({x-2.5f*s,mid-10*s,5*s,20*s},white);
        }
        Text({b.x+tab+10*s,b.y+3*s,b.w-tab-18*s,23*s},title,17,white);
        Text({b.x+tab+10*s,b.y+25*s,b.w-tab-18*s,20*s},detail,14,mist,false);
        Fill({b.x,b.Bottom()-3*s,b.w,3*s},slate);
        Fill({b.x,b.Bottom()-3*s,b.w*std::clamp(held>0?held:left,0.f,1.f),3*s},held>0?white:red);
    }

    void Banner(Box rect,std::string_view caption,std::string_view text,ImU32 accent,float alpha) const {
        Fill(rect,Alpha(ink,.91f*alpha));
        const auto w=std::min(rect.w*.46f,Width(caption,14)+22*s);
        Fill({rect.x,rect.y,w,rect.h},Alpha(accent,alpha));
        Text({rect.x+7*s,rect.y,w-14*s,rect.h},caption,14,Alpha(accent==red?white:ink,alpha),true,.5f);
        Text({rect.x+w+10*s,rect.y,rect.w-w-18*s,rect.h},text,16,Alpha(white,alpha));
    }
};
}
