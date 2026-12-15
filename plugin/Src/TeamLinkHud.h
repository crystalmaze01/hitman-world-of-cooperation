#pragma once
#include "FieldHud.h"
#include "CoopText.h"
#include "coop/TeamLink.h"

namespace wocui {
inline const char* LinkTitle() {
    return Woc::Panel("Связь с напарником","Team link","Liaison","Teamfunk","Comunicazioni","Enlace");
}
inline const char* LinkHint() {
    return Woc::Panel(
        "Нажмите, чтобы отметить точку или снять свою метку. Удерживайте и выберите стрелкой. Отпустите для отправки. Без выбора сигнал отменяется.",
        "Tap to mark or clear the same spot. Hold and choose with an arrow. Release to send. Release without choosing to cancel.",
        "Appuyez pour marquer ou effacer. Maintenez et choisissez avec une flèche. Relâchez pour envoyer ou sans choisir pour annuler.",
        "Tippen zum Markieren oder Entfernen. Halten und per Pfeiltaste wählen. Loslassen zum Senden, ohne Auswahl zum Abbrechen.",
        "Premi per segnare o rimuovere. Tieni premuto e scegli con le frecce. Rilascia per inviare o senza scegliere per annullare.",
        "Pulsa para marcar o quitar. Mantén y elige con una flecha. Suelta para enviar o sin elegir para cancelar.");
}
inline constexpr float LinkWidth=520, LinkHeight=266;
inline constexpr float LinkRatio=LinkHeight/LinkWidth;
inline coop::field::Box TabletBox(coop::field::Box safe, float scale,coop::field::Anchor anchor) {
    const float w=std::min({safe.w*.90f,safe.h*.54f/LinkRatio,LinkWidth*scale});
    const float h=w*LinkRatio;
    return anchor.Place(safe,{safe.x+(safe.w-w)*.5f,safe.y+(safe.h-h)*.74f,w,h});
}

inline void LinkPanel(const coop::field::Canvas& c,coop::field::Box area,coop::team::Choice choice,bool ready,std::string_view key) {
    using namespace coop;
    using team::Choice;
    if (choice==Choice::Closed || area.w<1 || area.h<1) return;
    auto ui=c;
    const auto k=ui.s=std::min(area.w/LinkWidth,area.h/LinkHeight);
    const auto ox=area.x+(area.w-LinkWidth*k)*.5f,oy=area.y+(area.h-LinkHeight*k)*.5f;
    const auto p=[&](float x,float y){return ImVec2{ox+x*k,oy+y*k};};
    const auto b=[&](float x,float y,float w,float h){return field::Box{ox+x*k,oy+y*k,w*k,h*k};};
    auto* dl=ui.dl;
    const auto line=[&](float x,float y,float u,float v,ImU32 col,float w=1) {
        dl->AddLine(p(x,y),p(u,v),col,std::max(1.f,k*w));
    };
    const auto ring=[&](float x,float y,float r,ImU32 col,float w=1) {
        dl->AddCircle(p(x,y),r*k,col,40,std::max(1.f,k*w));
    };
    constexpr auto steel=IM_COL32(133,159,179,255), blue=IM_COL32(134,219,251,255);
    constexpr auto glass=IM_COL32(16,24,32,255), edge=IM_COL32(8,11,15,255);
    const bool sending=choice!=Choice::Selecting;
    dl->PushClipRect(p(0,0),p(LinkWidth,LinkHeight),true);
    // Milled rim, inset screen, speaker slots and indicator lens.
    dl->AddRectFilled(p(0,0),p(520,266),edge,18*k);
    dl->AddRect(p(1,1),p(519,265),IM_COL32(108,123,136,255),17*k,0,1.3f*k);
    dl->AddRect(p(3,3),p(517,263),IM_COL32(41,49,56,255),15*k);
    dl->AddRectFilled(p(12,10),p(508,256),glass,8*k);
    dl->AddRect(p(12,10),p(508,256),field::Alpha(steel,.32f),8*k);
    for(int i=-3;i<=3;++i) dl->AddCircleFilled(p(6.5f,133+i*5.f),1.1f*k,field::Alpha(steel,.48f),8);
    dl->AddCircleFilled(p(513.5f,133),1.65f*k,blue,12);
    // Instrument grid under the directional keys.
    dl->AddRectFilledMultiColor(p(13,54),p(507,245),IM_COL32(31,45,57,255),glass,glass,glass);
    for(int i=-10;i<=10;++i) line(260+23.f*i,55,260+23.f*i,251,field::Alpha(steel,.085f));
    for(int i=-4;i<=4;++i) line(13,153+23.f*i,507,153+23.f*i,field::Alpha(steel,.085f));
    for(float r:{37.f,69.f,94.f}) ring(260,153,r,field::Alpha(steel,.16f));
    line(21,53,499,53,field::Alpha(steel,.38f));
    ui.Fill(b(24,21,24,23),field::red);
    ui.Emblem(p(36,32).x,p(36,32).y,10*k,field::white);
    ui.Text(b(57,15,207,34),LinkTitle(),18,field::white);
    const auto* hint=sending ? Woc::Text("Отпустите для отправки","Release to send") :
        Woc::Text("Выберите стрелкой","Choose with arrows");
    const auto keyW=std::clamp(ui.Width(key,14)/k+16.f,36.f,111.f);
    const auto divider=std::clamp(69+ui.Width(LinkTitle(),18)/k,171.f,265.f);
    const auto hintW=487-keyW-divider;
    const auto hintSize=std::clamp((hintW-2)*k*14/std::max(1.f,ui.Width(hint,14,false)),11.f,14.f);
    ui.Text(b(divider,15,hintW,34),hint,hintSize,sending?field::white:field::mist,false,1);
    dl->AddRectFilled(p(496-keyW,20),p(496,44),sending?field::white:field::slate,4*k);
    dl->AddRect(p(496-keyW,20),p(496,44),field::Alpha(steel,.68f),4*k);
    ui.Text(b(499-keyW,19,keyW-6,26),key,14,sending?field::ink:field::white,true,.5f);

    const Choice states[]={Choice::Hold,Choice::Danger,Choice::Assist,Choice::Confirm};
    const char* labels[]={TeamWord(1),Woc::Panel("Опасность","Danger","Danger","Gefahr","Pericolo","Peligro"),
        TeamWord(2),ready?Woc::Text("Готов","Ready"):TeamWord(0)};
    const float dx[]={-1,0,0,1},dy[]={0,-1,1,0};
    dl->AddCircleFilled(p(260,153),31*k,edge,40);
    ring(260,153,31,field::Alpha(steel,.65f));
    dl->AddCircleFilled(p(260,153),3.5f*k,sending?field::red:blue,12);
    for (int i=0;i<4;i++) {
        const float x=161+dx[i]*138,y=126+dy[i]*64;
        const bool selected=choice==states[i];
        const auto tone=selected?field::white:blue;
        // These chevrons track the actual held direction. They have no mouse hit area.
        const float ax=260+dx[i]*23,ay=153+dy[i]*23;
        for(float side:{-1.f,1.f})
            line(ax,ay,ax-6*dx[i]+side*6*dy[i],ay-6*dy[i]-side*6*dx[i],
                selected?field::red:field::mist,selected?4.f:2.f);
        dl->AddRectFilled(p(x,y),p(x+198,y+54),selected?field::red:IM_COL32(39,53,66,255),5*k);
        dl->AddRect(p(x,y),p(x+198,y+54),selected?field::white:field::Alpha(steel,.43f),5*k,0,(selected?1.6f:1.f)*k);
        line(x+51,y+11,x+51,y+43,field::Alpha(field::white,selected?.5f:.16f));
        const float u=x+26,v=y+27;
        switch(states[i]) {
        case Choice::Hold:
            ring(u,v,13,tone,2);
            for(float q:{-5.f,1.f}) ui.Fill(b(u+q,v-6,4,12),tone);
            break;
        case Choice::Danger:
            dl->AddTriangle(p(u,v-14),p(u-14,v+11),p(u+14,v+11),tone,2.4f*k);
            line(u,v-5,u,v+2,tone,3);
            dl->AddCircleFilled(p(u,v+6),1.65f*k,tone,12);
            break;
        case Choice::Assist:
            ui.Fill(b(u-12,v-3.5f,24,7),tone);
            ui.Fill(b(u-3.5f,v-12,7,24),tone);
            break;
        case Choice::Confirm:
            ring(u,v,13,tone,2);
            line(u-7,v,u-2,v+5,tone,2.6f);
            line(u-2,v+5,u+7,v-5,tone,2.6f);
            break;
        default: break;
        }
        const float size=std::clamp(130.f*k/std::max(1.f,ui.Width(labels[i],18))*18.f,14.f,18.f);
        ui.Text(b(x+62,y,131,54),labels[i],size,field::white);
    }
    dl->PopClipRect();
}
}
