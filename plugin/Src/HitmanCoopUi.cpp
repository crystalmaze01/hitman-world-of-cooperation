// Everything HITMAN: World of Cooperation draws: the overlay over the game (name tag, marks, radar, compass, HUD,
// team link, countdown, mission summary) and native menu details. Render thread; what it shows of
// the game thread's state is copied under m_StatusMutex.
#include "HitmanCoop.h"
#include "Briefing.h"
#include "TeamLinkHud.h"
#include "coop/MenuLayout.h"
#include "BlackBox.h"
#include "CrashTrace.h"
#include "CrashGuards.h"
#include "GameTweaks.h"
#include "PoseHook.h"
#include "WorldScript.h"
#include "CoopText.h"
#include "CrashGuards.h"
#include "GamePause.h"
#include "Log.h"

#include <Windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

#include "IconsMaterialDesign.h"
#include "OnlineWatch.h"
#include "SteamLink.h"
#include "UiKit.h"
#include "FieldHud.h"

namespace {
    const char* RatingDetail(const std::string& reason) {
        if (reason=="mission rating lost") return Woc::Panel("Условия нарушены","Conditions not met","Conditions non remplies","Ziele verfehlt","Requisiti mancanti","Requisitos sin cumplir");
        if (reason=="caught on camera (destroy the footage)") return Woc::Text("осталась запись с камеры","recording still present");
        if (reason=="a non-target was killed") return Woc::Panel("Убит посторонний","Non-target killed","Victime collatérale","Nichtziel getötet","Vittima non bersaglio","Víctima no objetivo");
        if (reason=="a body was found") return Woc::Panel("Обнаружено тело","Body found","Corps découvert","Leiche gefunden","Corpo trovato","Cuerpo hallado");
        if (reason=="one of you was spotted") return Woc::Panel("Вас заметили","Spotted","Repéré","Entdeckt","Scoperto","Descubierto");
        return reason.c_str();
    }
    const ImVec4 c_Red(0.86f, 0.08f, 0.14f, 1.f);
    const ImVec4 c_Gold(1.f, 0.78f, 0.25f, 1.f);
    const ImVec4 c_Chat(0.98f, 0.98f, 0.98f, 1.f);
    const ImVec4 c_White(1.f, 1.f, 1.f, 1.f);

    // Good and bad news: green and red, or blue and orange for colour-blind players.
    struct Palette {
        ImVec4 good, bad;
        ImU32 danger;
    };

    Palette Colours(bool p_ColourBlind) {
        if (p_ColourBlind)
            return { ImVec4(0.35f, 0.65f, 1.f, 1.f), ImVec4(1.f, 0.55f, 0.1f, 1.f), IM_COL32(255, 140, 20, 255) };

        return { ImVec4(0.35f, 0.85f, 0.45f, 1.f), c_Red, IM_COL32(255, 70, 60, 255) };
    }

    ImU32 WithAlpha(ImU32 p_Colour, int p_Alpha) { return (p_Colour & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(p_Alpha, 0, 255)) << IM_COL32_A_SHIFT); }

    ImU32 FromRgb(uint32_t p_Rgb, int p_Alpha) { return IM_COL32((p_Rgb >> 16) & 0xFF, (p_Rgb >> 8) & 0xFF, p_Rgb & 0xFF, std::clamp(p_Alpha, 0, 255)); }

    // Where a world point is on screen. Off screen (or behind the camera, found by the point
    // mirrored through the camera, which projects the opposite way) it still gives the direction.
    bool PlaceOnScreen(const coop::Vec3& p_At, const coop::Vec3& p_Camera, ImVec2& p_Out, bool& p_OnScreen) {
        const ImGuiViewport* s_View = ImGui::GetMainViewport();
        const ImVec2 s_Centre(s_View->Pos.x + s_View->Size.x * 0.5f, s_View->Pos.y + s_View->Size.y * 0.5f);
        SVector2 s_Screen;

        if (SDK()->WorldToScreen(SVector3(p_At.x, p_At.y, p_At.z), s_Screen)) {
            p_Out = ImVec2(s_View->Pos.x + s_Screen.x, s_View->Pos.y + s_Screen.y);
            p_OnScreen = p_Out.x > s_View->Pos.x + 24.f && p_Out.x < s_View->Pos.x + s_View->Size.x - 24.f &&
                p_Out.y > s_View->Pos.y + 24.f && p_Out.y < s_View->Pos.y + s_View->Size.y - 24.f;
            return true;
        }

        const coop::Vec3 s_Mirror = p_Camera + (p_Camera - p_At);

        if (!SDK()->WorldToScreen(SVector3(s_Mirror.x, s_Mirror.y, s_Mirror.z), s_Screen))
            return false;

        p_Out = ImVec2(s_Centre.x - (s_View->Pos.x + s_Screen.x - s_Centre.x), s_Centre.y - (s_View->Pos.y + s_Screen.y - s_Centre.y));
        p_OnScreen = false;
        return true;
    }

    // The partner's silhouette while our Instinct is held: every limb of their stand-in in soft
    // ice-blue light, over everything (through walls, as a target shows in Instinct), sized by how
    // far it is and never thinner than a couple of pixels, so it shows from across the map too.
    void DrawSilhouette(ImDrawList* p_List, const SdkWorld::Overlay& p_Overlay, float p_Alpha) {
        const auto& s_Bones = p_Overlay.partnerBones;
        const auto& s_Parents = p_Overlay.partnerParents;
        const ImVec2 s_Origin = ImGui::GetMainViewport()->Pos;
        std::vector<ImVec2> s_Screen(s_Bones.size());
        std::vector<char> s_Ok(s_Bones.size(), 0);

        for (size_t i = 0; i < s_Bones.size(); ++i) {
            SVector2 s_P;
            if (SDK()->WorldToScreen(SVector3(s_Bones[i].x, s_Bones[i].y, s_Bones[i].z), s_P)) {
                s_Screen[i] = ImVec2(s_Origin.x + s_P.x, s_Origin.y + s_P.y);
                s_Ok[i] = 1;
            }
        }

        // Pixels per metre at the partner's distance: half a metre straight up from their pelvis.
        const coop::Vec3 s_Mid = s_Bones[std::min<size_t>(1, s_Bones.size() - 1)];
        const coop::Vec3 s_Up { s_Mid.x, s_Mid.y, s_Mid.z + 0.5f };
        SVector2 s_A, s_B;
        float s_Ppm = 40.f;

        if (SDK()->WorldToScreen(SVector3(s_Mid.x, s_Mid.y, s_Mid.z), s_A) && SDK()->WorldToScreen(SVector3(s_Up.x, s_Up.y, s_Up.z), s_B))
            s_Ppm = std::sqrt((s_B.x - s_A.x) * (s_B.x - s_A.x) + (s_B.y - s_A.y) * (s_B.y - s_A.y)) * 2.f;

        // Only the body: the rig's helper bones (an aim point 1.4 m off, say) and the line from the
        // ground origin up to the pelvis aren't drawn.
        const coop::Vec3 s_Feet = p_Overlay.partnerFeet;
        std::vector<char> s_Body(s_Bones.size(), 0);

        for (size_t i = 0; i < s_Bones.size(); ++i) {
            const float s_Dx = s_Bones[i].x - s_Mid.x, s_Dy = s_Bones[i].y - s_Mid.y, s_Dz = s_Bones[i].z - s_Feet.z;
            s_Body[i] = s_Dx * s_Dx + s_Dy * s_Dy < 0.9f * 0.9f && s_Dz > -0.2f && s_Dz < 2.1f;
        }

        const float s_Core = std::clamp(0.036f * s_Ppm, 1.5f, 12.f);
        struct Pass {
            float radius;
            ImVec4 colour;
        };
        const Pass s_Passes[] = {
            { std::max(s_Core * 2.2f, 4.f), ImVec4(0.35f, 0.73f, 0.83f, 0.12f) },
            { std::max(s_Core * 1.45f, 2.5f), ImVec4(0.52f, 0.84f, 0.90f, 0.30f) },
            { s_Core, ImVec4(0.73f, 0.94f, 0.98f, 0.85f) },
        };

        for (const Pass& s_Pass : s_Passes) {
            const ImU32 s_Col = Kit::Col(s_Pass.colour, p_Alpha);

            for (size_t i = 0; i < s_Bones.size() && i < s_Parents.size(); ++i) {
                const int32_t s_P = s_Parents[i];

                if (s_P <= 0 || !s_Ok[i] || !s_Ok[s_P] || !s_Body[i] || !s_Body[s_P])
                    continue;

                const float s_Len = coop::Distance(s_Bones[i], s_Bones[s_P]);

                if (s_Len < 0.03f || s_Len > 0.65f)
                    continue;

                p_List->AddLine(s_Screen[s_P], s_Screen[i], s_Col, s_Pass.radius * 2.f);
                p_List->AddCircleFilled(s_Screen[i], s_Pass.radius, s_Col, 12);
            }

        }
    }

    // A figure from the partner's head to their feet in the silhouette's light, for when their
    // skeleton can't be read: a head, and a body tapering to the feet.
    void DrawFigure(ImDrawList* p_List, const SdkWorld::Overlay& p_Overlay, float p_Alpha) {
        const ImVec2 s_Origin = ImGui::GetMainViewport()->Pos;
        const coop::Vec3 s_Neck { p_Overlay.partnerHead.x, p_Overlay.partnerHead.y, p_Overlay.partnerHead.z - 0.18f };
        const coop::Vec3 s_Hips { p_Overlay.partnerFeet.x, p_Overlay.partnerFeet.y, p_Overlay.partnerFeet.z + 0.95f };
        SVector2 s_H, s_N, s_P, s_F;

        if (!SDK()->WorldToScreen(SVector3(p_Overlay.partnerHead.x, p_Overlay.partnerHead.y, p_Overlay.partnerHead.z), s_H) ||
            !SDK()->WorldToScreen(SVector3(s_Neck.x, s_Neck.y, s_Neck.z), s_N) || !SDK()->WorldToScreen(SVector3(s_Hips.x, s_Hips.y, s_Hips.z), s_P) ||
            !SDK()->WorldToScreen(SVector3(p_Overlay.partnerFeet.x, p_Overlay.partnerFeet.y, p_Overlay.partnerFeet.z), s_F))
            return;

        const float s_Ppm = std::max(1.f, std::fabs(s_F.y - s_H.y) / std::max(0.5f, p_Overlay.partnerHead.z - p_Overlay.partnerFeet.z));
        const ImVec2 h(s_Origin.x + s_H.x, s_Origin.y + s_H.y), n(s_Origin.x + s_N.x, s_Origin.y + s_N.y), pl(s_Origin.x + s_P.x, s_Origin.y + s_P.y),
            f(s_Origin.x + s_F.x, s_Origin.y + s_F.y);
        const float s_Core = std::clamp(0.07f * s_Ppm, 1.5f, 16.f);
        const ImVec4 s_Cols[] = { ImVec4(0.35f, 0.73f, 0.83f, 0.12f), ImVec4(0.52f, 0.84f, 0.90f, 0.30f), ImVec4(0.73f, 0.94f, 0.98f, 0.85f) };
        const float s_Grow[] = { 2.2f, 1.45f, 1.f };

        for (int i = 0; i < 3; ++i) {
            const ImU32 c = Kit::Col(s_Cols[i], p_Alpha);
            const float r = s_Core * s_Grow[i];
            p_List->AddLine(n, pl, c, r * 2.6f);
            p_List->AddLine(pl, f, c, r * 1.8f);
            p_List->AddCircleFilled(h, std::max(r * 1.5f, 0.11f * s_Ppm * s_Grow[i]), c, 24);
        }
    }

    // The partner's colour: their selected colour (or ice blue) while calm, orange when NPCs are wary of them, red when it's serious.
    ImU32 PartnerColour(const coop::SessionStatus& p_Status, int p_Alpha) {
        const int s_Threat = p_Status.peerStateKnown ? p_Status.peerState.threat : 0;

        if (s_Threat >= coop::Threat_Hunted)
            return IM_COL32(255, 80, 70, p_Alpha);

        if (s_Threat >= coop::Threat_AlertedLow)
            return IM_COL32(255, 150, 50, p_Alpha);

        const uint32_t s_Picked = p_Status.peerStateKnown ? p_Status.peerState.colour : 0;
        return s_Picked ? FromRgb(s_Picked, p_Alpha) : IM_COL32(169, 236, 244, p_Alpha);
    }

    namespace field=coop::field;
    field::Rating TeamGrade(const std::string& reason,bool native,bool both,bool compact=false) {
        using R=field::Rank;
        const auto caption=native?Woc::Panel("ОБЩИЙ РЕЙТИНГ","TEAM RATING","NOTE D'ÉQUIPE","GRUPPENWERTUNG","VALUTAZIONE","VALORACIÓN"):
            Woc::Panel("ОЦЕНКА КОМАНДЫ","TEAM ESTIMATE","ESTIMATION","SCHÄTZUNG","STIMA SQUADRA","ESTIMACIÓN");
        if (!both && !native)
            return {R::Pending,caption,Woc::Panel("Нет данных напарника","Partner data unavailable","Données manquantes","Partnerdaten fehlen","Dati mancanti","Faltan datos"),{}};
        if (reason.empty())
            return {R::Clean,caption,Woc::Panel("Бесшумный убийца","Silent Assassin","Assassin silencieux","Lautloser Killer","Assassino silenzioso","Asesino silencioso"),{}};
        if (reason=="caught on camera (destroy the footage)")
            return {R::Recorded,caption,Woc::Panel("Есть запись с камеры","Evidence recorded","Preuve vidéo","Videoaufnahme","Prova video","Grabación"),
                Woc::Panel("Удалите запись, чтобы восстановить рейтинг.","Erase the recording to restore the rating.","Effacez la vidéo pour rétablir la note.","Lösche die Aufnahme, um die Wertung zu retten.","Cancella la registrazione per recuperare il grado.","Borra la grabación para recuperar la valoración.")};
        return {R::Lost,caption,compact?RatingDetail(reason):Woc::Panel("Рейтинг потерян","Silent Assassin lost","Rang perdu","Rang verloren","Grado perso","Rango perdido"),
                compact?std::string_view{}:std::string_view{RatingDetail(reason)}};
    }

    field::Canvas Field(ImDrawList* dl,float scale) {
        const auto* v=ImGui::GetMainViewport();
        const float k=std::min(v->Size.x/1440.f,v->Size.y/900.f);
        return {dl,Kit::Font(Kit::Weight::Bold),Kit::Font(Kit::Weight::Regular),
            std::clamp(k,.75f,2.4f)*scale,{v->Pos.x,v->Pos.y,v->Size.x,v->Size.y}};
    }

    field::Box HudArea(const field::Canvas& c) {
        const auto b=c.screen;
        const float pad=std::min(b.w*.023f,31*c.s);
        return {b.x+pad,b.y+b.h*.07f,b.w-pad*2,b.h*.82f};
    }

    field::Point Flat(const coop::Vec3& v) {
        const float length=std::hypot(v.x,v.y);
        return length>.001f?field::Point{v.x/length,v.y/length}:field::Point{};
    }

    std::string FieldDistance(float metres,bool feet,bool exact=false) {
        if (!std::isfinite(metres) || metres<0) return {};
        const auto value=metres*(feet?3.28084f:1.f);
        char out[32];
        std::snprintf(out,sizeof(out),exact && std::abs(value-std::round(value))>.05f?"%.1f":"%.0f",value);
        if (!Woc::English()) std::replace(out,out+std::strlen(out),'.',',');
        return std::string(out)+(feet?Woc::Text(" фт"," ft"):Woc::Text(" м"," m"));
    }

    std::string OutfitTitle(const std::string& raw) {
        if (raw.empty() || raw=="their suit" || raw=="свой костюм") return {};
        if (raw.find('_')==std::string::npos) return raw;
        // An internal outfit key is not a localized display name.
        return Woc::Text("В маскировке","Disguised");
    }

    field::Identity Identify(const coop::SessionStatus& status) {
        field::Identity id;
        id.number=status.role==coop::SessionRole::Host?"02":"01";
        id.name=status.peerName.empty()?Woc::Panel("Напарник","Partner","Partenaire","Partner","Compagno","Compañero"):status.peerName;
        for (auto& ch:id.name) if (static_cast<unsigned char>(ch)<32) ch=' ';
        id.vitality=status.peerDown?0:status.peerStateKnown?status.peerState.health*.01f:1.f;
        id.danger=status.peerDown || (status.peerStateKnown && status.peerState.threat>=coop::Threat_Hunted);
        id.color=PartnerColour(status,255);
        return id;
    }

    // The game menu named by a player's status (EGameUIMenu + 1), or "".
    const char* MenuName(int p_Menu) {
        return p_Menu > 0 && p_Menu <= static_cast<int>(std::size(c_MenuNamesForUi())) ? c_MenuNamesForUi()[p_Menu - 1] : "";
    }

    // A big button the width of its column.
    bool WideButton(const char* p_Label, float p_Height = 0.f) {
        return ImGui::Button(p_Label, ImVec2(ImGui::GetContentRegionAvail().x, p_Height));
    }

    void HelpMarker(const char* p_Text) {
        ImGui::SameLine();
        ImGui::TextDisabled(ICON_MD_HELP_OUTLINE);

        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", p_Text);
    }

    // Shared heading for configuration and session details.
    void SectionTitle(const char* p_Text) { Kit::Heading(p_Text); }
}

std::string HitmanCoop::Hide(const std::string& p_Secret) const {
    return m_Streamer && !p_Secret.empty() ? std::string(Woc::Text("(скрыто)", "(hidden)")) : p_Secret;
}

// ---- Over the game ------------------------------------------------------------------------------

void HitmanCoop::DrawOverlay(const SdkWorld::Overlay& p_Overlay, const coop::SessionStatus& p_Status) {
    if (m_HideOverlay || !p_Overlay.inMission || p_Overlay.hidden || !p_Status.synced)
        return;

    ImDrawList* s_List = ImGui::GetBackgroundDrawList();
    const Palette s_Palette = Colours(m_ColourBlind);
    const auto Dist = [&](float metres) { return FieldDistance(metres,m_Feet); };

    // Their silhouette while our Instinct is on, fading in over a quarter second and breathing:
    // their whole skeleton, or (until it is known) a figure from their head to their feet.
    // Not drawn when the game's own Instinct glow shows them (it outlines their real body).
    if (p_Overlay.instinct && p_Overlay.partnerShown && m_ShowSilhouette && !p_Overlay.gameGlow) {
        if (m_InstinctSince < 0.0)
            m_InstinctSince = Now();

        const float s_In = static_cast<float>(std::clamp((Now() - m_InstinctSince) / 0.25, 0.0, 1.0));
        const float s_Alpha = s_In * (0.9f + 0.1f * std::sin(static_cast<float>(Now()) * 3.f));

        if (p_Overlay.partnerBones.size() > 2)
            DrawSilhouette(s_List, p_Overlay, s_Alpha);
        else
            DrawFigure(s_List, p_Overlay, s_Alpha);
    }
    else
        m_InstinctSince = -1.0;

    // Reserve room for screen-space UI before projecting world markers.
    const auto canvas=Field(s_List,m_OverlayScale);
    const auto k=canvas.s;
    const auto edge=canvas.screen;
    const auto danger=WithAlpha(s_Palette.danger,255);
    const auto partner=PartnerColour(p_Status,255);
    if ((m_ShowNameTag || p_Overlay.pulse) && p_Overlay.partnerShown && !p_Status.peerDown) {
        ImVec2 at;
        bool visible=false;
        if (PlaceOnScreen(p_Overlay.partnerHead,p_Overlay.camera,at,visible)) {
            auto id=Identify(p_Status);
            id.distance=Dist(p_Overlay.partnerDistance);
            if (std::abs(p_Overlay.partnerHeight)>2.5f)
                id.detail=(p_Overlay.partnerHeight>0?"+":"-")+Dist(std::abs(p_Overlay.partnerHeight));
            auto append=[&](std::string value) {
                if (value.empty()) return;
                if (!id.detail.empty()) id.detail+="   /   ";
                id.detail+=value;
            };
            if (p_Status.peerStateKnown) {
                const auto& state=p_Status.peerState;
                if (state.flags & coop::PlayerFlag_Away) append(Woc::Text("Отошёл","Away"));
                if (state.flags & coop::PlayerFlag_Trespassing) append(Woc::Text("Чужая территория","Trespassing"));
                if (state.health<100) append(std::to_string(state.health)+"%");
            }
            if (p_Overlay.partnerDistance>2.5f && id.detail.empty()) append(OutfitTitle(p_Overlay.partnerDisguise));
            if (coop::team::Active(p_Overlay.signal,p_Overlay.signalAge))
                id.signal=TeamWord(p_Overlay.signal);
            const std::string side=(id.signal.empty()?id.name:id.signal)+"   "+id.distance;
            if (visible && at.y>edge.y+74*k)
                canvas.Tag(m_LabelSpace,at,id,p_Overlay.partnerDistance<2.5f && !p_Overlay.pulse?.74f:1.f,p_Overlay.pulse);
            else canvas.Edge(m_LabelSpace,at,side,partner);
        }
    }

    if (!m_ShowMarks) return;
    for (const auto& m:p_Overlay.marks) {
        ImVec2 at;
        bool visible=false;
        if (!PlaceOnScreen(m.pos,p_Overlay.camera,at,visible)) continue;
        const float alpha=std::clamp((p_Overlay.markSeconds-m.age)/2.f,0.f,1.f);
        if (!alpha) continue;
        const auto tone=m.danger?danger:m.target?field::red:m.ours?FromRgb(m_ColourSetting.load(),255):partner;
        auto label=m.danger?std::string(Woc::Text("ОПАСНО","DANGER")):
            m.target?std::string(Woc::Text("ЦЕЛЬ","TARGET")):m.label;
        if (!label.empty()) label+="   ";
        label+=Dist(m.distance);
        if (!visible) { canvas.Edge(m_LabelSpace,at,label,field::Alpha(tone,alpha)); continue; }
        const bool alert=m.danger || m.target;
        const std::string badge=m.danger?Woc::Text("ОПАСНОСТЬ","DANGER"):
            m.target?Woc::Text("ЦЕЛЬ","TARGET"):Dist(m.distance);
        const auto detail=m.label.empty()?(alert?Dist(m.distance):std::string{}):m.label;
        const float w=detail.empty()?canvas.Width(label,14)+18*k:
            std::clamp(canvas.Width(badge,14)+canvas.Width(detail,16)+42*k,155*k,245*k);
        const auto slot=m_LabelSpace.Take({at.x-w*.5f,at.y-45*k,w,28*k},4*k);
        if (slot.w) {
            const float stem=std::clamp(at.x,slot.x,slot.Right());
            if (std::abs(at.y-slot.y)>42*k)
                canvas.Rule(stem,at.y>slot.y?slot.Bottom():slot.y,at.x,at.y,field::Alpha(field::white,alpha*.65f));
            if (detail.empty()) {
                canvas.Fill(slot,field::Alpha(field::ink,.88f*alpha));
                canvas.Text({slot.x+6*k,slot.y,slot.w-12*k,slot.h},label,14,field::Alpha(field::white,alpha),true,.5f);
            } else canvas.Banner(slot,badge,detail,alert?field::red:field::white,alpha);
        }
        canvas.Mark(at,m.danger?1:m.target?2:0,field::Alpha(tone,alpha),m.danger?9:7);
    }
}

void HitmanCoop::DrawRadar(const SdkWorld::Overlay& o,const coop::SessionStatus& status,float top) {
    if (!m_ShowRadar || m_HideOverlay || !o.inMission || o.hidden || !status.synced) {
        for (auto& trace:m_MapTrails) trace.Reset();
        return;
    }
    const auto forward=Flat(o.cameraForward),right=Flat(o.cameraRight);
    if (!forward.Valid() || !right.Valid() || (forward.x==0 && forward.y==0) || (right.x==0 && right.y==0)) return;
    auto c=Field(ImGui::GetBackgroundDrawList(),m_HudScale);
    const auto safe=HudArea(c);
    const bool left=m_HudCorner==1 || m_HudCorner==3,bottom=m_HudCorner>=2;
    const auto pin=m_FieldLayout.panel[field::Radar];
    const bool independent=pin.Set() || m_FieldLayout.panel[field::Team].Set();
    auto frame=c.MapFrame(safe,independent?(bottom?safe.Bottom():safe.y):top,left,bottom,m_RadarSize);
    if (pin.Set()) {
        const auto at=pin.Place(safe,{frame.x,frame.y,frame.w,frame.h+20*c.s});
        frame.x=at.x;frame.y=at.y;
    }
    if (!frame.w) return;
    const auto w=frame.w,h=frame.h,foot=20*c.s;
    const float range=std::array{25.f,50.f,100.f}[std::clamp(m_RadarRange,0,2)];
    const field::Canvas::Map map{frame,{{o.local.x,o.local.y},forward,right,w/2,h/2,range}};
    if (!map.proj.Valid()) return;
    m_LabelSpace.Reserve({frame.x,frame.y,w,h+foot});
    const double now=Now();
    c.MapBase(map,m_HudOpacity,FieldDistance(range*.5f,m_Feet,true));
    auto track=[&](int i,const coop::Vec3& p,ImU32 color) {
        auto& trace=m_MapTrails[i];
        trace.Update((uint64_t(status.epoch)<<2)|uint64_t(status.role),{p.x,p.y},p.z,now);
        c.Path(map,trace,color,now);
    };
    const auto peer=PartnerColour(status,255);
    track(0,o.local,field::white);
    if (o.partnerShown) track(1,o.partnerFeet,peer);
    else m_MapTrails[1].Reset();
    auto mark=[&](const coop::Vec3& p,int kind,ImU32 col) {
        const auto projected=map.proj.Project({p.x,p.y});
        if (projected.Valid()) c.Mark(map.Pixel(map.proj.Pin(projected,7*c.s)),kind,col,kind==1?6:5);
    };
    if (m_TargetAssist) for (const auto& p:o.targets) mark(p,2,IM_COL32(255,66,79,255));
    if (m_ShowMarks) for (const auto& m:o.marks) {
        if (m.age>=o.markSeconds) continue;
        mark(m.ground,m.danger?1:m.target?2:0,m.danger?Colours(m_ColourBlind).danger:
            m.ours?FromRgb(m_ColourSetting.load(),255):peer);
    }
    if (o.partnerShown) c.Partner(map,{o.partnerFeet.x,o.partnerFeet.y},o.partnerHeight,peer);
    c.Local(map);
}

void HitmanCoop::DrawCompass(const SdkWorld::Overlay& o,const coop::SessionStatus& status) {
    if (!m_ShowCompass || m_HideOverlay || !o.inMission || o.hidden || !status.synced) return;
    const auto f=Flat(o.cameraForward),r=Flat(o.cameraRight);
    if (!f.Valid() || !r.Valid()) return;
    auto c=Field(ImGui::GetBackgroundDrawList(),m_HudScale);
    const float k=c.s;
    const float w=std::min(360*k,c.screen.w*.32f),mid=c.screen.x+c.screen.w*.5f,y=c.screen.y+24*k;
    m_LabelSpace.Reserve({mid-w/2-48*k,y-10*k,w+96*k,44*k});
    c.Fill({mid-w/2,y-9*k,w,18*k},field::Alpha(field::ink,m_HudOpacity));
    for (int i=-12;i<=12;++i) {
        const float x=mid+w*i/25.f;
        c.Rule(x,y+5*k,x,y-(i%3?0:5)*k,i?field::mist:field::white,i?1:2);
    }
    const auto bearing=[&](const coop::Vec3& p) {
        const auto dx=p.x-o.local.x,dy=p.y-o.local.y;
        const auto a=std::atan2(dx*r.x+dy*r.y,dx*f.x+dy*f.y);
        return mid+w*.47f*std::clamp(a/1.5707963f,-1.f,1.f);
    };
    if (m_ShowMarks) for (const auto& m:o.marks) {
        const float x=bearing(m.ground);
        if (std::isfinite(x)) c.Mark({x,y},m.danger?1:m.target?2:0,m.danger?Colours(m_ColourBlind).danger:
            m.ours?FromRgb(m_ColourSetting.load(),255):PartnerColour(status,255),5);
    }
    if (o.partnerShown) {
        const auto x=bearing(o.partnerFeet);
        if (!std::isfinite(x)) return;
        c.Fill({x-8*k,y-8*k,16*k,16*k},field::ink);
        c.Locator(x,y,5*k,PartnerColour(status,255));
        const auto name=Identify(status).name;
        const auto len=std::min(c.Width(name,13)+12*k,102*k);
        const field::Box slot{x-len/2,y+11*k,len,19*k};
        c.Fill(slot,field::Alpha(field::ink,.82f));
        c.Text(slot,name,13,field::white,true,.5f);
    }
}

// The 3-2-1 countdown, big in the middle of the screen, then GO.
void HitmanCoop::DrawCountdown() {
    double s_End;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_End = m_OverlayCountdownEnd;
    }

    const double s_Left = s_End - Now();

    if (s_End < 0.0 || s_Left < -1.2 || s_Left > 10.0)
        return;

    const ImGuiViewport* s_View = ImGui::GetMainViewport();
    const bool s_Go = s_Left <= 0.0;
    const std::string s_Text = s_Go ? Woc::Text("ВПЕРЁД!", "GO!") : std::to_string(static_cast<int>(std::ceil(s_Left)));
    const float s_Phase = static_cast<float>(s_Go ? -s_Left : std::ceil(s_Left) - s_Left); // 0 as each number appears
    const int s_Alpha = static_cast<int>(255.f * std::clamp(s_Go ? 1.2f - s_Phase : 1.f, 0.f, 1.f));
    const auto c=Field(ImGui::GetForegroundDrawList(),m_HudScale);
    const auto k=c.s;
    const auto badge=m_FieldLayout.panel[field::Timer].Place(c.screen,{s_View->Pos.x+s_View->Size.x*.5f-72*k,s_View->Pos.y+s_View->Size.y*.36f,144*k,74*k});
    const auto alpha=s_Alpha/255.f;
    c.Fill(badge,field::Alpha(s_Go?field::red:field::ink,alpha*.94f));
    c.Text(badge,s_Text,s_Go?27:51,field::Alpha(field::white,alpha),true,.5f);
    if (!s_Go) c.Fill({badge.x,badge.Bottom()-4*k,badge.w*(1-s_Phase),4*k},field::red);
}

void HitmanCoop::DrawPauseScreen(const coop::SessionStatus& p_Status) {
    bool s_Held, s_Waiting, s_OwnMenu;
    double s_For, s_Left, s_WaitLeft;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Held = m_OverlayPartnerHold;
        s_Waiting = m_OverlayWaiting;
        s_OwnMenu = m_OverlayOwnMenu;
        s_For = m_OverlayPauseFor;
        s_Left = m_OverlayPauseLeft;
        s_WaitLeft = m_OverlayWaitLeft;
    }

    const double s_Now = Now();
    const bool s_Preview = s_Now < m_PausePreviewUntil;

    if (s_Preview) {
        s_Held = true;
        s_Waiting = false;
        s_OwnMenu = false;
        s_For = s_Now - (m_PausePreviewUntil - 6.0);
        s_Left = 120.0 - s_For;
    }

    // Our own pause menu is on screen over it: the game's own then.
    const bool s_Want = (s_Held || s_Waiting) && !s_OwnMenu && (s_Preview || p_Status.state == coop::SessionState::Connected);
    const float s_Dt = std::clamp(ImGui::GetIO().DeltaTime, 0.f, 0.1f);

    // What it says, kept while it fades out.
    if (s_Want) {
        const int s_Menu = p_Status.peerStateKnown ? p_Status.peerState.menu : 0;
        const std::string s_Name = Kit::Upper(s_Preview || p_Status.peerName.empty() ? std::string(Woc::Text("напарник", "your partner")) : p_Status.peerName);
        m_PauseWaiting = !s_Held && s_Waiting;

        if (m_PauseWaiting) {
            m_PauseTitle = Woc::Text("ОЖИДАНИЕ НАПАРНИКА", "MISSION ON HOLD");
            m_PauseLine = Woc::Text("ЗАГРУЗКА   /   ", "WAITING FOR ") + s_Name + " ";
            m_PauseFoot = Woc::Text("До начала без напарника ", "Starting without them in ") + Clock(std::max(0.0, s_WaitLeft));
        }
        else {
            m_PauseTitle = Woc::Text("ПАУЗА", "GAME PAUSED");
            m_PauseLine = s_Name + "   /   " + Kit::Upper(s_Menu > 0 ? MenuName(s_Menu) : Woc::Text("меню паузы", "the pause menu"));
            m_PauseFoot = Woc::Text("На паузе ", "Paused ") + Clock(std::max(0.0, s_For)) + Woc::Text("   /   Игра продолжится, когда напарник закроет меню", "   |   Your game resumes when they close it") +
                (s_Left < 60.0 ? Woc::Text(" или через ", ", or in ") + Clock(std::max(0.0, s_Left)) : std::string());
        }
    }

    // In over a third of a second, out over a quarter.
    m_PauseFx = std::clamp(m_PauseFx + (s_Want ? s_Dt / 0.35f : -s_Dt / 0.25f), 0.f, 1.f);

    if (m_PauseFx <= 0.f)
        return;

    const float fade=m_PauseFx*(2-m_PauseFx);
    auto c=Field(ImGui::GetForegroundDrawList(),1.f);
    const auto k=c.s;
    const auto b=c.screen;
    const float x=b.x+b.w*.085f,y=b.y+b.h*.4f;
    const float w=std::min(b.w*.82f,790*k);
    c.Fill(b,field::Alpha(field::ink,.38f*fade));
    c.Fill({x,y,w,161*k},field::Alpha(field::ink,.92f*fade));
    c.Fill({x,y-33*k,246*k,33*k},field::Alpha(field::red,fade));
    c.Emblem(x+17*k,y-16*k,13*k,field::Alpha(field::white,fade));
    c.Text({x+34*k,y-33*k,206*k,33*k},"WORLD OF COOPERATION",15,field::Alpha(field::white,fade));
    c.Text({x+21*k,y+10*k,w-42*k,59*k},m_PauseTitle,47,field::Alpha(field::white,fade));
    c.Text({x+23*k,y+69*k,w-46*k,32*k},m_PauseLine,21,field::Alpha(field::mist,fade));
    c.Fill({x+23*k,y+108*k,w-46*k,1},field::Alpha(field::white,.25f*fade));
    c.Text({x+23*k,y+110*k,w-46*k,47*k},m_PauseFoot,16,field::Alpha(field::white,fade),false);
}

// The mission's end: both players side by side, for half a minute.
void HitmanCoop::DrawSummary() {
    Summary s_Summary;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Summary = m_Summary;
    }

    if (Now() - s_Summary.at > 30.0 || m_HideOverlay)
        return;

    if (m_HideNicknames) s_Summary.partner.clear();
    const auto c=Field(ImGui::GetForegroundDrawList(),std::min(m_HudScale,1.55f));
    const auto row=[&](const char* title,uint16_t coop::PlayerStats::*stat) {
        return field::Score{title,s_Summary.ours.stats.*stat,s_Summary.theirs.stats.*stat};
    };
    c.Debrief(Woc::Panel("ЗАДАНИЕ ВЫПОЛНЕНО","MISSION COMPLETE","MISSION TERMINÉE","MISSION BEENDET","MISSIONE COMPLETATA","MISIÓN CUMPLIDA"),Clock(s_Summary.seconds),
        TeamGrade(s_Summary.silentAssassin,s_Summary.nativeRating,s_Summary.theirsKnown),
        Woc::Panel("Вы","You","Vous","Du","Tu","Tú"),s_Summary.theirsKnown ?
            (s_Summary.partner.empty()?Woc::Panel("Напарник","Partner","Partenaire","Partner","Compagno","Compañero"):s_Summary.partner.c_str()):"",
        {{row(Woc::Panel("Цели","Targets","Cibles","Ziele","Bersagli","Objetivos"),&coop::PlayerStats::targets),
          row(Woc::Panel("Посторонние","Non-targets","Hors cible","Nichtziele","Non bersagli","No objetivos"),&coop::PlayerStats::nonTargetKills),
          row(Woc::Panel("Оглушения","Knockouts","Neutralisations","Betäubungen","Stordimenti","Inconscientes"),&coop::PlayerStats::knockouts),
          row(Woc::Panel("Вас заметили","Spotted","Repéré","Entdeckt","Scoperto","Descubierto"),&coop::PlayerStats::spotted),
          row(Woc::Panel("Найдено тел","Bodies found","Corps découverts","Leichen gefunden","Corpi trovati","Cuerpos hallados"),&coop::PlayerStats::bodiesFound),
          row(Woc::Panel("Испытания","Challenges","Défis","Herausforderungen","Sfide","Desafíos"),&coop::PlayerStats::challenges)}},m_FieldLayout.panel[field::Result]);
}

namespace {
using wocui::LinkTitle;
using wocui::LinkHint;
std::string LinkKey() {
    return Hotkeys::Name(Hotkeys::Get(Hotkeys::Action::TeamLink));
}
}

void HitmanCoop::DrawHud(const coop::SessionStatus& p_Status, bool p_InMission, const SdkWorld::Overlay& p_Overlay, bool p_Reconnecting) {
    const ImGuiViewport* s_View = ImGui::GetMainViewport();
    const bool s_Left = m_HudCorner == 1 || m_HudCorner == 3;
    const bool s_Bottom = m_HudCorner >= 2;
    // Below the corner (where arrows to marks off the top of the screen go), or above the bottom one.
    const auto bounds=HudArea(Field(ImGui::GetBackgroundDrawList(),m_HudScale));
    m_HudBottom=s_Bottom?bounds.Bottom():bounds.y;

    if (!m_ShowHud || m_HideOverlay || (p_Overlay.hidden && !p_Status.spectating && !p_Status.down) || (p_Status.role == coop::SessionRole::None && !p_Reconnecting))
        return;

    coop::MsgPlayerState s_Ours;
    bool s_Waiting;
    double s_WaitLeft, s_Together, s_Still;
    int s_Ready;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Ours = m_OverlayOurs;
        s_Waiting = m_OverlayWaiting;
        s_WaitLeft = m_OverlayWaitLeft;
        s_Together = m_OverlayTogether;
        s_Ready = m_OverlayReady;
        s_Still = m_OverlayPartnerStill;
    }

    const auto c=Field(ImGui::GetBackgroundDrawList(),m_HudScale);
    const auto k=c.s;
    const auto safe=HudArea(c);
    const bool live=p_Status.state==coop::SessionState::Connected;
    const auto bad=Colours(m_ColourBlind).danger;
    auto id=Identify(p_Status);
    std::string info;
    std::vector<field::Row> rows;
    std::string ratingReason;
    field::Rating grade;
    auto add=[&](std::string v,ImU32 colour=field::mist) { if (!v.empty()) rows.push_back({std::move(v),colour}); };
    if (!live) {
        id.name=Woc::Text("Совместная игра","Cooperative play");
        id.number.clear();
        id.color=field::white;
        info=p_Reconnecting?Woc::Text("Восстановление связи...","Reconnecting..."):
            p_Status.state==coop::SessionState::Listening?Woc::Text("Ожидание напарника","Waiting for partner"):
            coop::SessionStateName(p_Status.state);
    } else {
        const auto& peer=p_Status.peerState;
        if (p_Status.synced && p_Overlay.partnerShown) id.distance=FieldDistance(p_Overlay.partnerDistance,m_Feet);
        const auto ping=p_Status.stats.pingMs,loss=p_Status.stats.lossPercent;
        if (s_Together>=0) info=Clock(s_Together)+"     /     ";
        if (p_Status.localTestPartner) info+=Woc::Text("Локальный тест","Local test");
        else info+=(ping>0?std::to_string(int(ping+.5)):std::string("..."))+Woc::Text(" мс"," ms");
        if (loss>=2) info+="    "+std::to_string(int(loss+.5))+Woc::Text("% потерь","% lost");
        if (p_Status.congested) add(Woc::Text("Нестабильная связь","Unstable connection"),bad);
        const auto received=m_World.PartnerChatCount();
        if (received>m_ChatSeen) {
            const auto shortcut=m_Hotkeys?Hotkeys::Name(Hotkeys::Get(Hotkeys::Action::OpenChat)):std::string{};
            add(shortcut+Woc::Text("   Чат   /   +","   Chat   /   +")+std::to_string(received-m_ChatSeen),field::white);
        }
        if (coop::team::Active(p_Overlay.signal,p_Overlay.signalAge))
            add(TeamWord(p_Overlay.signal),p_Overlay.signal==int(coop::team::Status::Assist)?bad:field::white);
        if (s_Ready==2) {
            const auto shortcut=LinkKey();
            add((m_Hotkeys && !shortcut.empty()?shortcut+" + >   ":std::string{})+
                Woc::Text("Подтвердить готовность","Confirm ready"),field::amber);
        }
        if (s_Ready==1) add(Woc::Text("Ждём подтверждения","Waiting for ready check"),field::amber);
        const int menu=p_Status.peerStateKnown?peer.menu:0;
        if (p_Status.peerSilence>2.5 && !p_Status.peerBusy)
            add(Woc::Text("Нет ответа   /   ","No response   /   ")+std::to_string(int(p_Status.peerSilence))+Woc::Text(" с"," s"),bad);
        else if (s_Waiting) add(Woc::Text("Загрузка   /   ","Loading   /   ")+Clock(s_WaitLeft),field::amber);
        else if (p_Status.peerBusy) add(coop::LoadStageName(p_Status.peerBusyStage),field::amber);
        else if (p_Status.peerPaused || menu) add(std::string(menu?MenuName(menu):Woc::Text("Пауза","Paused"))+
            (p_Status.peerPaused && !m_PauseTogether?Woc::Text("   /   Игра идёт","   /   Game continues"):""),field::amber);
        else if (p_Status.peerStateKnown && (peer.flags&coop::PlayerFlag_Away)) add(Woc::Text("Отошёл","Away"),field::amber);
        else if (p_Status.synced && s_Still>120.) add(Woc::Text("Без движения   /   ","Idle   /   ")+Clock(s_Still));
        else if (!p_Status.synced) add(p_InMission?Woc::Text("Разные задания","Different missions"):Woc::Text("В меню","In menu"));
        if (p_Status.synced && p_Status.peerStateKnown) {
            const auto level=std::min<int>(peer.threat,coop::Threat_Count-1);
            const bool trespass=(peer.flags&coop::PlayerFlag_Trespassing)!=0;
            if (level || trespass) {
                std::string line=level?c_ThreatNamesForUi()[level]:"";
                if (level && trespass) line+="   /   ";
                if (trespass) line+=Woc::Text("Чужая территория","Trespassing");
                add(line,id.danger?bad:field::amber);
            }
            add(OutfitTitle(p_Overlay.partnerDisguise));
            ratingReason=coop::GameEvents::SilentAssassinBroken(s_Ours,peer,p_Status.teamRating);
            grade=TeamGrade(ratingReason,p_Status.teamRating!=0,true,true);
        }
    }
    const auto rect=c.Status(safe,s_Left,s_Bottom,id,info,rows,m_HudOpacity,grade,m_FieldLayout.panel[field::Team]);
    m_LabelSpace.Reserve(rect);
    m_HudBottom=s_Bottom?rect.y:rect.Bottom();
    const auto alerts=Field(ImGui::GetForegroundDrawList(),m_HudScale);
    if (p_Status.synced && p_InMission && p_Status.spectating) {
        const std::string hint=SpecOverlayHidden()?Woc::Text("F8   Меню","F8   Menu"):Woc::Text("F8   Камера","F8   Camera");
        const auto width=std::min(safe.w,std::max(240*k,alerts.Width(hint,14)+std::min(285*k,alerts.Width(id.name,16))+50*k));
        const auto slot=m_LabelSpace.Take({safe.x+(safe.w-width)*.5f,safe.y,width,30*k},6*k);
        if (slot.w) alerts.Banner(slot,hint,id.name,field::white,1);
    }
    if (p_Status.synced && p_InMission && !p_Status.spectating && (p_Status.down || p_Status.peerDown)) {
        const bool me=p_Status.down;
        const float hold=std::clamp(p_Status.rescueProgress*.01f,0.f,1.f);
        const float remaining=std::clamp(float(p_Status.rescueSeconds)/coop::kRescueSeconds,0.f,1.f);
        const std::string title=me ? (hold>0?Woc::Panel("ВАМ ПОМОГАЮТ", "BEING REVIVED","SECOURS EN COURS","HILFE KOMMT","IN RIANIMAZIONE","RECIBIENDO AYUDA"):Woc::Panel("ВЫ РАНЕНЫ", "YOU ARE DOWN","VOUS ÊTES À TERRE","DU BIST VERLETZT","SEI A TERRA","ESTÁS HERIDO")) :
            p_Status.canHelp ? (hold>0?Woc::Panel("ОКАЗАНИЕ ПОМОЩИ", "REVIVING","RÉANIMATION","WIEDERBELEBUNG","RIANIMAZIONE","REANIMANDO"):Woc::Panel("ПОМОЧЬ НАПАРНИКУ", "REVIVE PARTNER","RÉANIMER","PARTNER RETTEN","RIANIMA COMPAGNO","REANIMAR")) : Woc::Panel("НАПАРНИК РАНЕН", "PARTNER DOWN","PARTENAIRE À TERRE","PARTNER VERLETZT","COMPAGNO A TERRA","COMPAÑERO HERIDO");
        const auto binding=Hotkeys::Name(Hotkeys::Get(Hotkeys::Action::Revive));
        char clock[16],distance[48];
        std::snprintf(clock,sizeof(clock),"%d:%02d",p_Status.rescueSeconds/60,p_Status.rescueSeconds%60);
        std::string detail;
        if (me) detail=Woc::Panel("Осталось времени", "Time left","Temps restant","Verbleibend","Tempo rimasto","Tiempo restante");
        else if (p_Status.canHelp) detail=binding.empty() ? Woc::Text("Назначьте клавишу", "Set a key in Controls") :
            Woc::Panel("Удерживайте  ", "Hold  ","Maintenir  ","Halten  ","Tieni premuto  ","Mantén  ")+binding;
        else if (p_Status.rescueDistance>coop::kRescueReach) detail=Woc::Panel("Подойдите ближе", "Move closer","Approchez-vous","Näher herangehen","Avvicinati","Acércate");
        else detail=Woc::Panel("Напарник ранен", "Partner down","Partenaire à terre","Partner verletzt","Compagno a terra","Compañero herido");
        if (!me && p_Status.rescueDistance>=0.f) {
            std::snprintf(distance,sizeof(distance),m_Feet ? Woc::Text("%.1f фт","%.1f ft") : Woc::Text("%.1f м","%.1f m"),
                          p_Status.rescueDistance*(m_Feet?3.28084f:1.f));
            if (!Woc::English()) std::replace(distance,distance+std::strlen(distance),'.',',');
            detail+="  /  "; detail+=distance;
        }
        detail+="  /  "; detail+=clock;

        const auto size=alerts.AidSize(title,detail);
        float x=s_View->Pos.x+(s_View->Size.x-size.x)*.5f,y=s_View->Pos.y+s_View->Size.y*.76f;
        SVector2 screen;
        const auto pos=p_Overlay.partnerFeet;
        if (!me && p_Overlay.partnerShown && SDK()->WorldToScreen(SVector3(pos.x,pos.y,pos.z+.52f),screen)) {
            x=s_View->Pos.x+screen.x-size.x*.5f;
            y=s_View->Pos.y+screen.y-size.y;
        }
        auto slot=m_LabelSpace.Take(m_FieldLayout.panel[field::AidPrompt].Place(safe,{x,y,size.x,size.y}),6*k);
        // Keep the revive timer accessible even if the requested corner is full.
        if (!slot.w) slot=field::Box{safe.x+(safe.w-size.x)/2,safe.y+safe.h*.72f,size.x,size.y}.Inside(safe);
        alerts.Aid(slot,title,detail,(!me && p_Status.canHelp && binding.size()==1)?binding:"",hold,remaining);
    }

    if (p_Status.synced && p_InMission && !p_Status.suitTitle.empty() && !p_Status.down &&
        !p_Status.spectating && p_Status.suitDistance>2.f) {
        const auto& pos=p_Status.suitAt;
        SVector2 screen;
        if (SDK()->WorldToScreen(SVector3(pos.x,pos.y,pos.z+.32f),screen)) {
            auto text=OutfitTitle(p_Status.suitTitle);
            if (text.empty() || p_Status.suitTitle.find('_')!=std::string::npos) text=Woc::Text("Костюм","Outfit");
            const auto distance=FieldDistance(p_Status.suitDistance,m_Feet);
            const auto width=std::clamp(alerts.Width(text,16)+alerts.Width(distance,14)+49*k,143*k,300*k);
            const auto slot=m_LabelSpace.Take({s_View->Pos.x+screen.x-width*.5f,s_View->Pos.y+screen.y,width,26*k},5*k);
            if (slot.w) alerts.Banner(slot,distance,text,field::white,1);
        }
    }
}

void HitmanCoop::DrawTeamLink() {
    const auto choice=m_LinkView.load();
    if (choice==coop::team::Choice::Closed || m_HideOverlay) return;
    bool ready;
    { std::lock_guard lock(m_StatusMutex); ready=m_OverlayReady==2; }
    const auto c=Field(ImGui::GetForegroundDrawList(),m_HudScale);
    const auto safe=HudArea(c);
    const auto box=wocui::TabletBox(safe,c.s,m_FieldLayout.panel[field::LinkPanel]);
    wocui::LinkPanel(c,box,choice,ready,LinkKey());
}

void HitmanCoop::StatusLine(const coop::SessionStatus& p_Status, bool p_InMission, ImVec4& p_Colour, std::string& p_Text) const {
    const Palette s_Palette = Colours(m_ColourBlind);
    p_Colour = Kit::c_Faint;
    p_Text = Woc::Text("Нет сеанса", "Not in a session");

    if (p_Status.state == coop::SessionState::Listening) {
        p_Colour = Kit::c_Gold;
        p_Text = Woc::Text("Ожидание напарника", "Hosting: waiting for your partner");
    }
    else if (p_Status.state == coop::SessionState::Connecting) {
        p_Colour = Kit::c_Gold;
        p_Text = Woc::Text("Подключение...", "Connecting...");
    }
    else if (p_Status.state == coop::SessionState::Failed) {
        p_Colour = s_Palette.bad;
        p_Text = p_Status.message.empty() ? std::string(Woc::Text("Связь прервана", "Disconnected")) : p_Status.message;
    }
    else if (p_Status.state == coop::SessionState::Connected) {
        p_Colour = p_Status.synced ? s_Palette.good : Kit::c_Gold;
        p_Text = std::string(p_Status.role == coop::SessionRole::Host ? Woc::Text("Хост / ", "Hosting ") : Woc::Text("Напарник / ", "With ")) + p_Status.peerName + " - " +
            (p_Status.synced ? Woc::Text("вместе на задании", "in the mission together") : p_InMission ? Woc::Text("вы в разных заданиях", "not in the same mission yet") : Woc::Text("в меню", "in the menus"));
    }
}

// Warnings that belong at the top of every page: a version mismatch, co-op being off.
void HitmanCoop::DrawHeader(const coop::SessionStatus& p_Status, bool p_InMission) {
    (void) p_InMission;

    if (!m_Unsupported.empty()) {
        Kit::BeginCard("##HitmanCoopOff", Kit::c_Red);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.75f, 0.75f, 1.f));

        if (!m_WrongGame.empty())
            ImGui::TextWrapped("%s", m_WrongGame.c_str());
        else
            ImGui::TextWrapped(Woc::Text("Версия игры %s несовместима с HITMAN: World of Cooperation %s. Загрузчик не нашёл %s. "
                "Кооператив отключён. Проверьте совместимость версий игры и мода.", "This game version (%s) isn't compatible with HITMAN: World of Cooperation %s: the mod loader couldn't find %s in it. "
                "Co-op stays off so nothing can break. Update the game, then get the HITMAN: World of Cooperation build made for it."),
                m_GameVersion.c_str(), c_ModVersion, m_Unsupported.c_str());

        ImGui::PopStyleColor();
        Kit::EndCard();
        Kit::Gap(6.f);
    }

    if (p_Status.state == coop::SessionState::Connected && !p_Status.peerModVersion.empty() && p_Status.peerModVersion != c_ModVersion) {
        Kit::BeginCard("##HitmanCoopVersions", Kit::c_Warn);
        ImGui::TextWrapped(Woc::Text(ICON_MD_INFO " У %s версия мода %s, у вас %s. Установите одинаковую версию.", ICON_MD_INFO " %s has HITMAN: World of Cooperation %s, you have %s. Both of you need the same version."), p_Status.peerName.c_str(),
            p_Status.peerModVersion.c_str(), c_ModVersion);
        Kit::EndCard();
        Kit::Gap(6.f);
    }

    if (p_Status.state == coop::SessionState::Connected && !p_Status.peerGameVersion.empty() && p_Status.peerGameVersion != m_GameVersion) {
        Kit::BeginCard("##HitmanCoopGames", Kit::c_Warn);
        ImGui::TextWrapped(Woc::Text(ICON_MD_INFO " Версии игры отличаются (%s и %s). Для синхронизации нужны одинаковые версии.", ICON_MD_INFO " Different game versions (%s here, %s there): update both games so every NPC stays in step."),
            m_GameVersion.c_str(), p_Status.peerGameVersion.c_str());
        Kit::EndCard();
        Kit::Gap(6.f);
    }
}

void HitmanCoop::DrawSteamFriends(bool p_Hosting) {
    if (!SteamLink::Available()) {
        Kit::Caption(Woc::Text(ICON_MD_INFO " Для приглашений войдите в Steam и запустите игру из Steam (%s).", ICON_MD_INFO " Steam invites need the Steam version of HITMAN, signed in to Steam (%s)."), SteamLink::Describe().c_str());
        return;
    }

    const std::vector<SteamLink::Friend> s_Friends = SteamLink::Friends();

    if (s_Friends.empty()) {
        Kit::Caption(Woc::Text("Сейчас никто из друзей Steam не в сети.", "None of your Steam friends are online right now."));
        return;
    }

    const float s_RowH = std::ceil(ImGui::GetFontSize()*1.9f+Kit::S(14));
    const int s_Shown = static_cast<int>(std::min<size_t>(s_Friends.size(), 40));
    const float s_ListH = std::min(static_cast<float>(s_Shown) * (s_RowH + Kit::S(2.f)), Kit::S(230.f));
    ImGui::BeginChild("##HitmanCoopFriends", ImVec2(0.f, s_ListH), ImGuiChildFlags_None);

    for (int i = 0; i < s_Shown; ++i) {
        const SteamLink::Friend& s_Friend = s_Friends[i];
        ImGui::PushID(static_cast<int>(s_Friend.id & 0x7FFFFFFF));
        const ImVec2 s_Row = ImGui::GetCursorScreenPos();
        const float s_W = ImGui::GetContentRegionAvail().x;
        ImDrawList* s_List = ImGui::GetWindowDrawList();
        s_List->AddRectFilled(s_Row, ImVec2(s_Row.x + s_W, s_Row.y + s_RowH), Kit::Col(ImVec4(1.f, 1.f, 1.f, i % 2 ? 0.02f : 0.04f)));
        const ImVec4 s_DotCol = s_Friend.hosting ? Kit::c_Red : s_Friend.inHitman ? Kit::c_Good : Kit::c_Faint;
        s_List->AddCircleFilled(ImVec2(s_Row.x + Kit::S(14.f), s_Row.y + s_RowH * 0.5f), Kit::S(4.f), Kit::Col(s_DotCol));
        const auto btnLabel=s_Friend.hosting && !p_Hosting ? Woc::Text(ICON_MD_LOGIN " Войти", ICON_MD_LOGIN " Join") : Woc::Text(ICON_MD_SEND " Пригласить", ICON_MD_SEND " Invite");
        const float s_BtnW=std::min(Kit::ButtonWidth(btnLabel),s_W*.58f);
        s_List->PushClipRect({s_Row.x,s_Row.y},{s_Row.x+s_W-s_BtnW-Kit::S(12),s_Row.y+s_RowH},true);
        Kit::PushFont(Kit::Weight::Medium, 1.f);
        s_List->AddText(ImVec2(s_Row.x + Kit::S(28.f), s_Row.y + Kit::S(5.f)), Kit::Col(Kit::c_Paper), s_Friend.name.c_str());
        Kit::PopFont();
        const char* s_What = s_Friend.hosting ? Woc::Text("Принимает игроков / Подключиться", "Hosting co-op: join them") : s_Friend.inHitman ? (s_Friend.played ? Woc::Text("В HITMAN / Уже играли вместе", "Playing HITMAN  -  played together") : Woc::Text("В HITMAN", "Playing HITMAN")) :
            s_Friend.played ? Woc::Text("В сети / Уже играли вместе", "Online  -  played together") : Woc::Text("В сети", "Online");
        Kit::PushFont(Kit::Weight::Regular, 0.8f);
        s_List->AddText(ImVec2(s_Row.x + Kit::S(28.f), s_Row.y + Kit::S(8.f)+Kit::Em()), Kit::Col(s_Friend.hosting ? Kit::c_Red : Kit::c_Muted), s_What);
        Kit::PopFont();

        s_List->PopClipRect();
        ImGui::SetCursorScreenPos(ImVec2(s_Row.x + s_W - s_BtnW - Kit::S(6.f), s_Row.y + Kit::S(5.f)));

        if (s_Friend.hosting && !p_Hosting) {
            if (Kit::Button(Woc::Text(ICON_MD_LOGIN " Войти", ICON_MD_LOGIN " Join"), Kit::Style::Primary, s_BtnW, s_RowH - Kit::S(10.f))) {
                SaveSettings();
                PushCommand({ Command::Kind::Join, SteamLink::Address(s_Friend.id), 0, m_NameBuffer, m_RelayBuffer });
            }
        }
        else if (Kit::Button(Woc::Text(ICON_MD_SEND " Пригласить", ICON_MD_SEND " Invite"), s_Friend.inHitman ? Kit::Style::Primary : Kit::Style::Secondary, s_BtnW, s_RowH - Kit::S(10.f))) {
            if (p_Hosting)
                SteamLink::Invite(s_Friend.id);
            else {
                // Host first; the invite goes out once hosting (see DrawPlayTab).
                m_PendingInvite = s_Friend.id;
                SaveSettings();
                PushCommand({ Command::Kind::Host, {}, static_cast<uint16_t>(m_Port), m_NameBuffer, m_RelayBuffer });
            }
        }

        ImGui::SetCursorScreenPos(ImVec2(s_Row.x, s_Row.y + s_RowH + Kit::S(2.f)-ImGui::GetStyle().ItemSpacing.y));
        ImGui::Dummy(ImVec2(0.f, 0.f));
        ImGui::PopID();
    }

    ImGui::EndChild();

    if (SteamLink::OverlayEnabled()) {
        if (Kit::Button(Woc::Text(ICON_MD_GROUP_ADD " Пригласить через Steam", ICON_MD_GROUP_ADD " Steam's invite window"), Kit::Style::Ghost)) {
            if (p_Hosting)
                SteamLink::OpenInviteWindow();
            else {
                m_PendingOverlayInvite = true;
                SaveSettings();
                PushCommand({ Command::Kind::Host, {}, static_cast<uint16_t>(m_Port), m_NameBuffer, m_RelayBuffer });
            }
        }
    }
}

void HitmanCoop::DrawJoinBox() {
    const auto joinLabel=Woc::Text(ICON_MD_LOGIN " Подключиться",ICON_MD_LOGIN " Join session");
    const auto pasteLabel=Woc::Text("Вставить","Paste");
    const float full=ImGui::GetContentRegionAvail().x;
    const auto pasteWidth=std::min(full*.40f,Kit::ButtonWidth(pasteLabel));
    ImGui::SetNextItemWidth(std::max(1.f,full-pasteWidth-ImGui::GetStyle().ItemSpacing.x));

    if (m_FocusJoin) {
        ImGui::SetKeyboardFocusHere();
        m_FocusJoin = false;
    }

    const bool s_Enter = ImGui::InputTextWithHint("##HitmanCoopAddress", Woc::Text("Код сеанса или IP-адрес", "Join code (like K7P2QX) or address"), m_AddressBuffer, sizeof(m_AddressBuffer),
        ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll | (m_Streamer ? ImGuiInputTextFlags_Password : 0));
    ImGui::SameLine();

    if (Kit::Button(pasteLabel, Kit::Style::Secondary, pasteWidth, ImGui::GetFrameHeight())) {
        // The code from a chat message, without its spaces.
        if (const char* s_Clip = ImGui::GetClipboardText()) {
            std::string s_Clean;

            for (const char* c = s_Clip; *c && s_Clean.size() + 1 < sizeof(m_AddressBuffer); ++c)
                if (static_cast<unsigned char>(*c) > 0x20)
                    s_Clean += *c;

            strncpy_s(m_AddressBuffer, s_Clean.c_str(), _TRUNCATE);
        }
    }

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Woc::Text("Вставить", "Paste"));

    const bool ready=m_Unsupported.empty() && Now()>=m_HubBusyUntil;
    if ((Kit::Button(joinLabel,Kit::Style::Primary,-1.f,Kit::S(51),ready) || s_Enter) && ready) {
        if (!m_AddressBuffer[0]) {
            m_FocusJoin=true;
            m_ConnectError=ConnectError::Destination;
            return;
        }
        m_ConnectError=ConnectError::None;
        m_HubBusyUntil=Now()+1.;
        m_PageStart=true;
        RememberJoin(m_AddressBuffer);
        SaveSettings();
        PushCommand({Command::Kind::Join,m_AddressBuffer,0,m_NameBuffer,m_RelayBuffer,0,
                     m_HubPage>=0?m_DisplayedHubScope:0});
    }

    if (!m_RecentJoins.empty() && ImGui::CollapsingHeader(Woc::Text("Недавние подключения","Recent sessions"))) {
        Kit::PushFont(Kit::Weight::Regular, 0.85f);

        for (size_t i = 0; i < m_RecentJoins.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            const std::string s_Label = m_Streamer ? "#" + std::to_string(i + 1) : SteamLink::ParseAddress(m_RecentJoins[i], m_ScratchId) ?
                ICON_MD_PERSON " " + SteamLink::NameOf(m_ScratchId) : m_RecentJoins[i];

            if (ImGui::SmallButton(s_Label.c_str()))
                strncpy_s(m_AddressBuffer, m_RecentJoins[i].c_str(), _TRUNCATE);

            ImGui::PopID();
        }

        Kit::PopFont();
    }
}

void HitmanCoop::DrawInviteAddress() {
    std::string vpn;
    { std::lock_guard lock(m_StatusMutex); vpn=m_TailscaleAddress; }
    const auto share=[&](const std::string& ip,const char* label) {
        if (ip.empty()) return;
        const auto address=coop::hub::InviteAddress(ip,m_Port,coop::kDefaultPort);
        if (address.empty()) return;
        ImGui::PushID(label);
        Kit::Gap(6.f);
        Kit::PushFont(Kit::Weight::Bold,1.12f);
        ImGui::TextUnformatted(Hide(address).c_str());
        Kit::PopFont();
        if (ImGui::GetContentRegionAvail().x>ImGui::GetItemRectSize().x+Kit::ButtonWidth(label)+Kit::S(30))
            ImGui::SameLine(0.f,Kit::S(20));
        if (Kit::Button(label,Kit::Style::Primary)) {
            ImGui::SetClipboardText(address.c_str());
            m_HubMessage=Woc::Text("Адрес скопирован","Address copied");
            m_HubMessageUntil=Now()+2.;
        }
        ImGui::PopID();
    };
    if (!m_LanAddress.empty() || !vpn.empty()) {
        ImGui::TextWrapped("%s",Woc::Text("Передайте адрес напарнику. В меню «Кооператив» он сможет выбрать «Подключиться» и ввести его.",
                                           "Share your address with your partner. They can enter it under Co-op, Join session."));
        Kit::Gap(9.f);
        share(m_LanAddress,Woc::Text(ICON_MD_CONTENT_COPY " Копировать IP",ICON_MD_CONTENT_COPY " Copy IP"));
        share(vpn,Woc::Text(ICON_MD_CONTENT_COPY " Копировать Tailscale",ICON_MD_CONTENT_COPY " Copy Tailscale IP"));
    } else {
        Kit::Caption(Woc::Text("Локальный IP не найден. Проверьте подключение к сети.",
                               "No LAN address found. Check your network connection."));
    }
}

void HitmanCoop::DrawPlayTab(const coop::SessionStatus& p_Status, bool p_InMission, const std::optional<coop::RelayState>& p_Relay) {
    const bool s_Active = p_Status.role != coop::SessionRole::None;
    const Palette s_Palette = Colours(m_ColourBlind);
    const bool s_Hosting = !p_Status.localTestPartner && p_Status.role == coop::SessionRole::Host;
    if (p_Status.localTestPartner) {
        m_PendingInvite=0;
        m_PendingOverlayInvite=false;
    }

    // An invite asked for before hosting: sent now that we host.
    if (s_Hosting && SteamLink::Available()) {
        if (m_PendingInvite) {
            SteamLink::Invite(m_PendingInvite);
            m_PendingInvite = 0;
        }

        if (m_PendingOverlayInvite) {
            SteamLink::OpenInviteWindow();
            m_PendingOverlayInvite = false;
        }
    }

    if (!s_Active) {
        if (p_Status.state == coop::SessionState::Failed && !p_Status.message.empty()) {
            Kit::BeginCard("##HitmanCoopFailed", s_Palette.bad);
            Kit::PushFont(Kit::Weight::Bold, 0.85f);
            ImGui::TextColored(s_Palette.bad, Woc::Text("НЕТ СОЕДИНЕНИЯ", "CONNECTION LOST"));
            Kit::PopFont();
            ImGui::TextWrapped("%s", p_Status.message.c_str());
            bool s_CanReconnect;
            {
                std::lock_guard s_Lock(m_StatusMutex);
                s_CanReconnect = m_OverlayCanReconnect;
            }

            if (s_CanReconnect && Kit::Button(Woc::Text(ICON_MD_REFRESH " Подключиться снова", ICON_MD_REFRESH " Reconnect now"), Kit::Style::Primary))
                PushCommand({ Command::Kind::Reconnect });

            Kit::EndCard();
            Kit::Gap(8.f);
        }

        if (!m_Unsupported.empty()) return;
        const auto error=m_ConnectError.load();
        if (error!=ConnectError::None) {
            Kit::BeginCard("##ConnectionNotice",s_Palette.bad);
            ImGui::TextWrapped("%s",error==ConnectError::Port ?
                Woc::Text("Не удалось открыть порт. Проверьте порт в настройках подключения.",
                          "Could not open the port. Check the port in connection settings.") :
                error==ConnectError::Server ?
                Woc::Text("Сервер кодов недоступен. В одной сети используйте IP хоста.",
                          "Room codes are unavailable. On the same network, enter the host IP.") :
                Woc::Text("Укажите код или IP хоста и попробуйте ещё раз.",
                          "Enter the host's code or IP address and try again."));
            Kit::EndCard();
        }
        if (!m_JoinOnly) {
            if (Kit::Button(Woc::Text(ICON_MD_GROUP_ADD " Создать сеанс", ICON_MD_GROUP_ADD " Create session"),
                            Kit::Style::Primary,-1.f,Kit::S(52.f),Now()>=m_HubBusyUntil)) {
                SaveSettings();
                m_PageStart=true;
                m_HubBusyUntil=Now()+1.;
                m_ConnectError=ConnectError::None;
                PushCommand({Command::Kind::Host,{},static_cast<uint16_t>(m_Port),m_NameBuffer,m_RelayBuffer,0,
                             m_HubPage>=0?m_DisplayedHubScope:0});
            }
            Kit::Caption(Woc::Text("После создания отправьте напарнику код или свой IP.",
                                   "Share the code or your IP address once the session opens."));
            Kit::Heading(Woc::Text(ICON_MD_KEY "  Подключиться", ICON_MD_KEY "  Join a session"));
        }
        ImGui::TextWrapped("%s",Woc::Text("Введите код сеанса или IP-адрес хоста.",
                                          "Enter your partner's session code or IP address."));
        DrawJoinBox();
        Kit::Gap(10.f);
        if (SteamLink::Available() && ImGui::CollapsingHeader(Woc::Text("Друзья Steam","Steam friends")))
            DrawSteamFriends(false);
        if (!ImGui::CollapsingHeader(Woc::Text("Имя и адреса","Name and addresses"))) return;

        ImGui::SetNextItemWidth(std::min(Kit::S(260.f),ImGui::GetContentRegionAvail().x*.49f));

        if (ImGui::InputText(Woc::Text("Имя игрока", "Your name"), m_NameBuffer, sizeof(m_NameBuffer)))
            SaveSettings();

        std::string s_Tailscale;
        {
            std::lock_guard s_Lock(m_StatusMutex);
            s_Tailscale = m_TailscaleAddress;
        }

        if (!m_LanAddress.empty() || !s_Tailscale.empty()) {
            Kit::PushFont(Kit::Weight::Regular, 0.85f);

            if (!m_LanAddress.empty())
                ImGui::TextDisabled(Woc::Text("Ваш адрес в локальной сети — %s", "This PC on your network: %s"), Hide(m_LanAddress).c_str());

            if (!s_Tailscale.empty()) {
                ImGui::TextDisabled("Tailscale: %s", Hide(s_Tailscale).c_str());
                ImGui::SameLine();

                if (ImGui::SmallButton(ICON_MD_CONTENT_COPY "##HitmanCoopCopyTailscale")) {
                    ImGui::SetClipboardText(s_Tailscale.c_str());
                    m_TailscaleCopied = true;
                }
            }

            Kit::PopFont();
        }

        Kit::Gap(4.f);
        Kit::Caption(Woc::Text("Вам обоим нужны HITMAN: World of Cooperation %s и одна локация. Войти можно из меню или во время игры. "
            "Гость попадёт в задание хоста.", "Both of you need HITMAN: World of Cooperation %s and the same location. Host or join from the menus or in a mission: the joiner is taken "
            "into the host's mission."), c_ModVersion);
        return;
    }

    // Hosting, nobody in yet: the ways for the partner to come in.
    if (s_Hosting && p_Status.state != coop::SessionState::Connected) {
        DrawInviteAddress();

        if (p_Relay) {
            Kit::Gap(6.f);

            if (p_Relay->phase == coop::RelayState::Phase::Ready) {
                if (m_AutoCopyCode && m_CopiedCode != p_Relay->code) {
                    m_CopiedCode = p_Relay->code;
                    ImGui::SetClipboardText(p_Relay->code.c_str());
                    m_CodeCopied = true;
                }

                Kit::PushFont(Kit::Weight::Bold, 0.75f);
                ImGui::TextDisabled(Woc::Text("КОД СЕАНСА", "JOIN CODE"));
                Kit::PopFont();
                const std::string s_Code = m_Streamer ? "------" : p_Relay->code;
                ImFont* s_Font = Kit::Font(Kit::Weight::Black);
                const float s_Size = Kit::Em() * 2.6f;
                const ImVec2 s_At = ImGui::GetCursorScreenPos();
                Kit::SpacedText(ImGui::GetWindowDrawList(), s_Font, s_Size, s_At, Kit::Col(Kit::c_Gold), s_Code, Kit::S(8.f));
                ImGui::Dummy(ImVec2(Kit::SpacedWidth(s_Font, s_Size, s_Code, Kit::S(8.f)), s_Size));
                const auto copyLabel=Woc::Text(ICON_MD_CONTENT_COPY " Копировать", ICON_MD_CONTENT_COPY " Copy");
                const auto inviteLabel=Woc::Text(ICON_MD_SHARE " Приглашение", ICON_MD_SHARE " Copy an invite");
                const float buttons=Kit::ButtonWidth(copyLabel)+Kit::ButtonWidth(inviteLabel)+ImGui::GetStyle().ItemSpacing.x;
                const float space=ImGui::GetContentRegionAvail().x;
                if (space>=ImGui::GetItemRectSize().x+Kit::S(26)+buttons) ImGui::SameLine(0.f,Kit::S(24));
                if (Kit::Button(copyLabel,Kit::Style::Secondary))
                    ImGui::SetClipboardText(p_Relay->code.c_str());

                if (space>=buttons+2) ImGui::SameLine();
                if (Kit::Button(inviteLabel,Kit::Style::Ghost)) {
                    const std::string s_Invite = Woc::Text("Присоединяйся к HITMAN: World of Cooperation ", "Join me in HITMAN: World of Cooperation ") + std::string(c_ModVersion) +
                        Woc::Text(". Открой меню мода и введи код ", ". Open the mod menu and enter code ") + p_Relay->code + ".";
                    ImGui::SetClipboardText(s_Invite.c_str());
                }
            }
            else if (p_Relay->phase == coop::RelayState::Phase::Connecting)
                Kit::Caption(Woc::Text("Получение кода сеанса...", "Getting a join code from the co-op server..."));
            else
                Kit::Caption(Woc::Text("Код недоступен. Можно подключиться по IP.",
                                       "No code available. Your partner can still join by IP."));
        }

        Kit::Gap(9.f);
        if (SteamLink::Available() && ImGui::CollapsingHeader(Woc::Text("Пригласить через Steam","Invite via Steam")))
            DrawSteamFriends(true);
        Kit::Gap(10.f);

        if (Kit::Button(Woc::Text(ICON_MD_CLOSE " Закрыть сеанс", ICON_MD_CLOSE " Stop hosting"), Kit::Style::Secondary))
            PushCommand({ Command::Kind::Leave });

        return;
    }

    if (p_Status.state == coop::SessionState::Connecting) {
        Kit::BeginCard("##HitmanCoopConnecting", Kit::c_Gold);
        const int s_Dots = static_cast<int>(ImGui::GetTime() * 2.0) % 4;
        Kit::PushFont(Kit::Weight::Black, 1.25f);
        ImGui::Text(Woc::Text("ПОДКЛЮЧЕНИЕ%.*s", "CONNECTING%.*s"), s_Dots, "...");
        Kit::PopFont();
        uint64_t s_Friend = 0;

        if (m_LastJoin && SteamLink::ParseAddress(m_LastJoin->address, s_Friend))
            Kit::Caption(Woc::Text("К %s через Steam.", "To %s, through Steam."), SteamLink::NameOf(s_Friend).c_str());
        else
            Kit::Caption(Woc::Text("К %s.", "To %s."), m_Streamer ? Woc::Text("напарник", "your partner") : (m_LastJoin ? m_LastJoin->address.c_str() : Woc::Text("напарник", "your partner")));

        Kit::EndCard();
        Kit::Gap(10.f);

        if (Kit::Button(Woc::Text(ICON_MD_CLOSE " Отмена", ICON_MD_CLOSE " Cancel"), Kit::Style::Secondary))
            PushCommand({ Command::Kind::Leave });

        return;
    }

    // Together.
    if (p_Status.state == coop::SessionState::Connected) {
        const std::string& s_Address = p_Status.peerAddress;
        const char* s_Via = s_Address.rfind("steam:", 0) == 0 ? "Steam" : s_Address.rfind("relay", 0) == 0 ? Woc::Text("сервер кооператива", "co-op server") : Woc::Text("напрямую", "direct");
        field::Briefing cards{Field(ImGui::GetWindowDrawList(),1.f)};
        const auto at=ImGui::GetCursorScreenPos();
        const float width=ImGui::GetContentRegionAvail().x;
        const float k=cards.s=std::min(Kit::S(1),width/650.f);
        const float half=(width-8*k)/2.f;
        const bool guest=p_Status.role==coop::SessionRole::Client;
        const auto* host=Woc::Text("Хост","Host");
        const auto* visitor=Woc::Text("Гость","Guest");
        const auto* partner=m_HideNicknames || p_Status.peerName.empty()?Woc::Text("Напарник","Partner"):p_Status.peerName.c_str();
        cards.Agent({at.x,at.y,half,69*k},guest?"02":"01",
            m_HideNicknames || !*m_NameBuffer?Woc::Text("Вы","You"):m_NameBuffer,guest?visitor:host,true);
        cards.Agent({at.x+half+8*k,at.y,half,69*k},guest?"01":"02",partner,
            p_Status.localTestPartner?Woc::Text("Локальный тест","Local test"):guest?host:visitor,false);
        const float cell=(width+4*k)/4;
        const auto info=[&](int i,const char* label,const char* value,ImU32 tone=field::white) {
            cards.Info({at.x+cell*i,at.y+75*k,cell-4*k,61*k},label,value,tone);
        };
        info(0,Woc::Text("Сеанс","Team"),p_Status.synced?Woc::Text("На задании","In mission"):
            p_Status.peerBusy?Woc::Text("Загрузка","Loading"):p_InMission?Woc::Text("Ожидание","Waiting"):Woc::Text("В меню","In the menus"));
        if (p_Status.localTestPartner) {
            info(1,Woc::Text("Подключение","Connection"),Woc::Text("Локальный тест","Local test"),field::Briefing::aqua);
            info(2,Woc::Text("Игра","Game"),p_Status.peerGameVersion.c_str());
            info(3,Woc::Text("Чат","Chat"),Hotkeys::Name(Hotkeys::Get(Hotkeys::Action::OpenChat)).c_str());
        } else {
            const auto& link=p_Status.stats;
            char ping[32],loss[32],jitter[32];
            std::snprintf(ping,sizeof(ping),"%.0f ms",link.pingMs);
            std::snprintf(loss,sizeof(loss),"%.1f%%",link.lossPercent);
            std::snprintf(jitter,sizeof(jitter),"%.0f ms",link.jitterMs);
            info(1,Woc::Text("Пинг","Ping"),ping,link.pingMs>=160?field::amber:field::Briefing::aqua);
            info(2,Woc::Text("Потери","Packet loss"),loss,link.lossPercent>3?field::amber:field::white);
            info(3,Woc::Text("Колебания","Jitter"),jitter);
        }
        ImGui::Dummy({width,136*k});
        if (p_Status.role == coop::SessionRole::Client && !p_Status.hostScene.Empty() && !p_Status.synced)
            Kit::Body("%s / %s. %s", partner, coop::LocationDisplayName(p_Status.hostScene.Location()).c_str(),
                m_FollowHost ? Woc::Text("Ожидайте запуска. Если игра осталась в меню, выберите то же задание.", "Wait for launch. If the menu stays open, select the same mission.") : Woc::Text("Выберите то же задание.", "Start the same mission to join them."));

        if (p_Status.role == coop::SessionRole::Host && !p_Status.peerScene.Empty() && !p_Status.synced)
            Kit::Body(Woc::Text("%s / %s. Выберите доступную обоим локацию.", "%s is in %s. Play a location you both own."), partner, coop::LocationDisplayName(p_Status.peerScene.Location()).c_str());

        // How in step the two games are, from the last check (every 10 s, see Session::FinishNpcCheck).
        if (p_Status.synced && p_Status.npcCheck.at > 0.0 && p_Status.npcCheck.compared > 0) {
            const auto& c = p_Status.npcCheck;
            const float s_Share = static_cast<float>(c.same + c.fewMetres) / static_cast<float>(c.compared);
            const ImVec4 s_Colour = c.outOfPlace == 0 ? s_Palette.good : s_Share > 0.9f ? Kit::c_Gold : s_Palette.bad;
            ImGui::TextColored(s_Colour, Woc::Text(ICON_MD_SYNC " Синхронизация NPC — %.0f%% (%zu из %zu)", ICON_MD_SYNC " NPCs in step: %.0f%% (%zu of %zu)"), s_Share * 100.f, c.same + c.fewMetres, c.compared);

            if (ImGui::IsItemHovered() && !c.worst.empty())
                ImGui::SetTooltip(Woc::Text("Наибольшее расхождение — %s", "Furthest apart: %s"), c.worst.c_str());
        }



        bool s_Waiting;
        int s_Ready;
        {
            std::lock_guard s_Lock(m_StatusMutex);
            s_Waiting = m_OverlayWaiting;
            s_Ready = m_OverlayReady;
        }

        if (s_Waiting) {
            Kit::Gap(6.f);

            if (Kit::Button(Woc::Text(ICON_MD_PLAY_ARROW " Начать без напарника", ICON_MD_PLAY_ARROW " Start without waiting for them"), Kit::Style::Primary))
                m_SkipWait = true;
        }

        // A test partner never traverses a real network. Never report
        // its frame scheduling delay as internet latency.
        ImGui::PushID("##teamActions");
        if (cards.Action(0,s_Ready==2?Woc::Text("Готов!","Ready"):Woc::Text("Готовность","Ready check"),
                         half,52*k,false,false,ICON_MD_HOW_TO_REG,true))
            PushCommand({Command::Kind::ReadyCheck});
        ImGui::SameLine(0,8*k);
        if (cards.Action(1,Woc::Text("Обратный отсчёт","Countdown"),half,52*k,false,false,ICON_MD_TIMER))
            PushCommand({Command::Kind::Countdown});
        if (p_Status.synced) {
            const auto action=[&](int index,const char* icon,const char* text,Command value) {
                if (index%3) ImGui::SameLine(0,4*k);
                if (cards.Action(2+index,text,(width-8*k)/3,40*k,false,false,icon)) PushCommand(value);
            };
            action(0,ICON_MD_NEAR_ME,Woc::Text("К напарнику","Regroup"),{Command::Kind::Regroup});
            action(1,ICON_MD_MY_LOCATION,Woc::Text("Где ты?","Where are you?"),{Command::Kind::Ping});
            action(2,ICON_MD_CALL_RECEIVED,Woc::Text("Ко мне","Come to me"),{Command::Kind::ComeHere});
            for (int i=0;i<3;++i) {
                Command message{Command::Kind::Signal};
                message.value=i;
                const char* icons[]={ICON_MD_HOW_TO_REG,ICON_MD_PAN_TOOL,ICON_MD_SOS};
                action(3+i,icons[i],TeamWord(i),message);
            }
        } else {
            Kit::Caption("%s",Woc::Text("Другие действия станут доступны на задании.","In a mission, more team actions become available."));
        }
        ImGui::PopID();
        Kit::Gap(4.f);

        if (!p_Status.localTestPartner && ImGui::CollapsingHeader(Woc::Text("Подробности соединения", "Connection details"))) {
            ImGui::TextWrapped("%s   /   %s   /   %s",s_Via,p_Status.peerModVersion.c_str(),p_Status.peerGameVersion.c_str());
            ImGui::Text(Woc::Text("Адрес напарника — %s", "Partner address: %s"), Hide(p_Status.peerAddress).c_str());
            ImGui::Text(Woc::Text("Сцена %u / NPC %zu / копий %zu / у гостя %zu", "Scene epoch %u, NPCs tracked %zu, puppets %zu, run by the client %zu"), p_Status.epoch, p_Status.npcsTracked,
                p_Status.npcsPuppeted, p_Status.npcsOwnedByClient);
            ImGui::Text(Woc::Text("Отправлено %llu (%.1f КБ), получено %llu (%.1f КБ), повторов %llu", "Sent %llu packets (%.1f KB), received %llu (%.1f KB), resends %llu"), p_Status.stats.packetsSent,
                p_Status.stats.bytesSent / 1024.0, p_Status.stats.packetsReceived, p_Status.stats.bytesReceived / 1024.0, p_Status.stats.resends);
            ImGui::Text(Woc::Text("Передача %.0f кбит/с / задержка %.0f мс / мод %.2f мс/кадр%s", "Sending %.0f kbit/s, playback delay %.0f ms, mod cost %.2f ms a frame%s"), p_Status.sendKbps, p_Status.playbackDelayMs,
                static_cast<double>(m_ModCostMs.load()), m_SlowMode ? Woc::Text(" (снижена нагрузка NPC)", " (slow frames: less NPC work)") : "");

            if (!m_PingHistory.empty()) {
                std::vector<float> s_Values(m_PingHistory.begin(), m_PingHistory.end());
                ImGui::PlotLines("##HitmanCoopPing", s_Values.data(), static_cast<int>(s_Values.size()), 0, Woc::Text("Задержка за минуту", "ping, last minute"), 0.f,
                    std::max(100.f, *std::max_element(s_Values.begin(), s_Values.end()) * 1.2f), ImVec2(-FLT_MIN, Kit::S(60.f)));
            }
        }
    }

    Kit::Gap(10.f);

    if (!p_Status.localTestPartner && p_Status.role == coop::SessionRole::Host && p_Status.state == coop::SessionState::Connected) {
        if (Kit::Button(Woc::Text(ICON_MD_PERSON_REMOVE " Исключить", ICON_MD_PERSON_REMOVE " Remove partner"), Kit::Style::Danger))
            ImGui::OpenPopup("##HitmanCoopKick");

        if (ImGui::BeginPopup("##HitmanCoopKick")) {
            ImGui::Text(Woc::Text("Исключить %s из сеанса?", "Send %s out of your session?"), p_Status.peerName.c_str());

            if (Kit::Button(Woc::Text("Исключить", "Yes, remove them"), Kit::Style::Danger)) {
                PushCommand({ Command::Kind::Kick });
                ImGui::CloseCurrentPopup();
            }

            ImGui::SameLine();

            if (Kit::Button(Woc::Text("Отмена", "Cancel"), Kit::Style::Secondary))
                ImGui::CloseCurrentPopup();

            ImGui::EndPopup();
        }

        ImGui::SameLine();
    }

    if (Kit::Button(p_Status.localTestPartner?Woc::Text("Убрать бота","Remove test bot"):s_Hosting?Woc::Text("Закрыть сеанс","End session"):Woc::Text("Покинуть сеанс","Leave session"), Kit::Style::Secondary))
        PushCommand({ Command::Kind::Leave });
}

void HitmanCoop::DrawChatTab(const coop::SessionStatus& p_Status) {
    const auto s_Lines = m_World.CopyChat();
    m_ChatSeen = m_World.PartnerChatCount(); // read now
    const double s_Now = Now();
    const float s_InputHeight = ImGui::GetFrameHeightWithSpacing() * 1.65f;
    const bool s_Connected = p_Status.state == coop::SessionState::Connected;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(1.f, 1.f, 1.f, 0.03f));

    if (ImGui::BeginChild("##HitmanCoopChatLog", ImVec2(0.f, -s_InputHeight), ImGuiChildFlags_AlwaysUseWindowPadding)) {
        if (s_Lines.empty())
            Kit::Caption("%s",Woc::Text("Здесь видна только переписка группы.","Messages stay in team chat."));

        for (const auto& s_Line : s_Lines) {
            Kit::PushFont(Kit::Weight::Regular, 0.78f);
            ImGui::TextDisabled("%s", Clock(s_Now - s_Line.time).c_str());
            Kit::PopFont();
            ImGui::SameLine();
            Kit::PushFont(Kit::Weight::Bold, 0.9f);
            ImGui::TextColored(s_Line.ours ? c_Chat : Kit::c_Partner, "%s", s_Line.ours ? Woc::Panel("Вы", "You","Vous","Du","Tu","Tú") : p_Status.peerName.c_str());
            Kit::PopFont();
            ImGui::SameLine();

            ImGui::TextWrapped("%s", s_Line.text.c_str());
        }

        // A new line (by when it was written: the log keeps its last lines only, so its length
        // stops changing once full and new messages didn't scroll into view).
        const double s_Last = s_Lines.empty() ? 0.0 : s_Lines.back().time;

        if (s_Last != m_ChatLastShown)
            ImGui::SetScrollHereY(1.f);

        m_ChatLastShown = s_Last;
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
    Kit::Gap(4.f);

    ImGui::BeginDisabled(!s_Connected);
    const char* sendText=Woc::Text(ICON_MD_SEND " Отправить",ICON_MD_SEND " Send");
    const float sendWidth=Kit::ButtonWidth(sendText);
    const float chatSpace=ImGui::GetContentRegionAvail().x-sendWidth-Kit::S(40)-2*ImGui::GetStyle().ItemSpacing.x;
    const bool wrapSend=chatSpace<Kit::S(150);
    ImGui::SetNextItemWidth(wrapSend?-1.f:chatSpace);

    if (ImGui::InputTextWithHint("##HitmanCoopChat", s_Connected ? Woc::Text("Сообщение / Enter для отправки", "Type a message, Enter to send") : Woc::Text("Чат доступен после подключения напарника", "Chat opens when your partner is connected"), m_ChatBuffer,
            sizeof(m_ChatBuffer), ImGuiInputTextFlags_EnterReturnsTrue) && m_ChatBuffer[0]) {
        PushCommand({ Command::Kind::Chat, m_ChatBuffer });
        m_ChatBuffer[0] = '\0';
        ImGui::SetKeyboardFocusHere(-1);
    }

    if (!wrapSend) ImGui::SameLine();

    if (Kit::Button(sendText, Kit::Style::Primary, sendWidth, ImGui::GetFrameHeight(), s_Connected && m_ChatBuffer[0]) && m_ChatBuffer[0]) {
        PushCommand({ Command::Kind::Chat, m_ChatBuffer });
        m_ChatBuffer[0] = '\0';
    }

    ImGui::EndDisabled();
    ImGui::SameLine();

    if (Kit::Button(ICON_MD_DELETE_SWEEP "##clearchat", Kit::Style::Ghost, Kit::S(40.f), ImGui::GetFrameHeight()))
        m_World.ClearChat();

    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(Woc::Text("Очистить чат", "Clear the chat log"));


}

void HitmanCoop::DrawMissionTab(const coop::SessionStatus& status,bool inMission) {
    using namespace coop;
    field::Briefing c{Field(ImGui::GetWindowDrawList(),1.f)};
    const float w=ImGui::GetContentRegionAvail().x;
    c.s=std::min(Kit::S(1),w/650.f);
    const auto k=c.s;
    const char* tabs[]={Woc::Text("Задание","This mission"),Woc::Text("Находки","Team pickups"),
                        Woc::Text("Статистика","Record")};
    const int columns=int(std::size(tabs));
    for (int i=0;i<columns;i++) {
        if (i%columns) ImGui::SameLine(0,3*k);
        if (c.Action(i,tabs[i],(w-(columns-1)*3*k)/columns,42*k,i==m_ProgressPage)) m_ProgressPage=i;
    }
    ImGui::Dummy({0,2*k});
    MsgPlayerState me;
    Record record;
    std::vector<std::pair<bool,std::string>> items;
    {
        std::lock_guard lock(m_StatusMutex);
        me=m_OverlayOurs;
        record=m_Record;
        if (m_ProgressPage==1) items=m_Overlay.pickups;
    }
    const auto pos=ImGui::GetCursorScreenPos();
    const auto* mine=Woc::Text("Вы","You");
    const auto* peer=m_HideNicknames || status.peerName.empty()?Woc::Text("Напарник","Partner"):status.peerName.c_str();
    if (m_ProgressPage==0) {
        const bool synced=inMission && status.synced;
        const bool known=synced && status.peerStateKnown;
        const bool guest=status.role==SessionRole::Client;
        const auto* host=Woc::Text("Хост","Host");
        const auto* visitor=Woc::Text("Гость","Guest");
        const auto* other=status.localTestPartner?Woc::Text("Локальный тест","Local test"):guest?host:visitor;
        const auto& remote=status.peerState;
        const auto reason=GameEvents::SilentAssassinBroken(me,known?remote:MsgPlayerState{},status.teamRating);
        auto grade=TeamGrade(reason,status.teamRating!=0,known);
        if (!synced) grade={field::Rank::Pending,Woc::Text("ПРОГРЕСС","Progress"),
            inMission?Woc::Text("Ожидание напарника","Waiting"):Woc::Text("Нет активного задания","No active mission"),
            inMission?"":Woc::Text("Статистика появится после начала задания.","Mission stats appear when play begins.")};
        const auto stat=[&](const char* label,uint16_t PlayerStats::*field) {
            return field::Score{label,me.stats.*field,remote.stats.*field};
        };
        const auto h=c.Progress(pos.x,pos.y,w,grade,
            {guest?"02":"01",mine,guest?visitor:host,synced,(me.flags&PlayerFlag_EvidenceGone)!=0},
            {guest?"01":"02",peer,other,known,(remote.flags&PlayerFlag_EvidenceGone)!=0},
            {stat(Woc::Text("Цели","Targets"),&PlayerStats::targets),
             stat(Woc::Text("Другие убийства","Other kills"),&PlayerStats::nonTargetKills),
             stat(Woc::Text("Оглушения","Knocked out"),&PlayerStats::knockouts),
             stat(Woc::Text("Вас заметили","Spotted"),&PlayerStats::spotted),
             stat(Woc::Text("Обнаружено тел","Bodies found"),&PlayerStats::bodiesFound),
             stat(Woc::Text("Запись на камере","Caught on camera"),&PlayerStats::recorded),
             stat(Woc::Text("Испытания","Challenges"),&PlayerStats::challenges)});
        ImGui::Dummy({w,h});
    } else if (m_ProgressPage==1) {
        if (items.empty()) ImGui::TextDisabled("%s",Woc::Text("Вы ещё ничего не подобрали.","No pickups recorded yet."));
        for (auto it=items.rbegin();it!=items.rend();++it) {
            auto p=ImGui::GetCursorScreenPos();
            c.Value({p.x,p.y,w,40*k},it->second,it->first?mine:peer);
            ImGui::Dummy({w,40*k});
        }
    } else if (m_ProgressPage==2) {
        const char* labels[]={Woc::Text("Задания","Missions"),Woc::Text("Бесшумный убийца","Silent Assassin"),
            Woc::Text("Время в игре","Time played"),Woc::Text("Убийства","Kills"),
            Woc::Text("Цели","Targets"),Woc::Text("Оглушения","Knocked out")};
        const std::string values[]={std::to_string(record.missions),std::to_string(record.silentAssassins),
            Clock(record.seconds),std::to_string(record.kills),std::to_string(record.targets),std::to_string(record.knockouts)};
        for (int i=0;i<6;i++) c.Info({pos.x+(i%3)*(w+6*k)/3,pos.y+(i/3)*86*k,(w-12*k)/3,80*k},labels[i],values[i]);
        ImGui::Dummy({w,166*k});
    }
}

bool HitmanCoop::EditLayout() {
    coop::field::Briefing menu{Field(ImGui::GetWindowDrawList(),1.f)};
    menu.s=std::min(Kit::S(1),ImGui::GetContentRegionAvail().x/448.f);
    bool changed=menu.Toggle(Woc::Panel("Скрыть ники","Hide player names","Masquer les noms","Namen ausblenden","Nascondi i nomi","Ocultar nombres"),&m_HideNicknames);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x*.44f);
    changed|=ImGui::SliderFloat(Woc::Panel("Масштаб интерфейса","HUD scale","Échelle de l'ATH","HUD-Größe","Scala HUD","Escala del HUD"),&m_HudScale,.75f,1.75f,"%.2fx");
    if (!ImGui::CollapsingHeader(Woc::Panel("Расположение элементов","Arrange HUD","Placer les éléments","HUD anordnen","Disponi HUD","Organizar HUD"))) {
        m_DragPanel=-1;
        return changed;
    }
    Kit::Caption("%s",Woc::Panel("Перетащите блоки на схеме экрана.","Drag panels on the screen preview.","Déplacez les éléments sur l'aperçu.","Ziehe die Elemente in der Vorschau.","Trascina gli elementi sull'anteprima.","Arrastra los elementos en la vista previa."));
    const auto origin=ImGui::GetCursorScreenPos();
    const float width=ImGui::GetContentRegionAvail().x;
    const auto* vp=ImGui::GetMainViewport();
    const field::Box board{origin.x,origin.y,width,width*std::clamp(vp->Size.y/vp->Size.x,.34f,.78f)};
    auto canvas=Field(ImGui::GetWindowDrawList(),1);
    canvas.s=std::clamp(width/590.f,.70f,1.5f);
    ImGui::InvisibleButton("##HudPreview",{board.w,board.h});
    canvas.Fill(board,field::ink);
    for (int i=1;i<6;++i) {
        const auto x=board.x+board.w*i/6, y=board.y+board.h*i/6;
        canvas.Rule(x,board.y,x,board.Bottom(),field::Alpha(field::white,.085f));
        canvas.Rule(board.x,y,board.Right(),y,field::Alpha(field::white,.085f));
    }
    const bool left=m_HudCorner%2!=0,low=m_HudCorner>=2;
    const char* names[]={Woc::Panel("Группа","Team","Équipe","Team","Squadra","Equipo"),Woc::Panel("Радар","Radar","Radar","Radar","Radar","Radar"),LinkTitle(),
        Woc::Panel("Помощь","Revive","Secours","Hilfe","Aiuto","Ayuda"),Woc::Panel("Отсчёт","Timer","Décompte","Timer","Timer","Cuenta"),Woc::Panel("Итоги","Results","Résultats","Ergebnis","Risultati","Resultados"),Woc::Panel("Чат","Chat","Chat","Chat","Chat","Chat")};
    const field::Anchor initial[]={{left?0.f:1.f,low?1.f:0.f},{left?0.f:1.f,low?.65f:.35f},
        {.5f,.74f},{.5f,.69f},{.5f,.35f},{.5f,.04f},{.5f,.94f}};
    const float weights[]={.18f,.18f,.21f,.19f,.14f,.22f,.28f};
    const auto mouse=ImGui::GetMousePos();
    int hover=-1;
    for (int i=0;i<field::Count;++i) {
        auto& anchor=m_FieldLayout.panel[i];
        const float w=std::min(board.w*.43f,std::max(weights[i]*board.w*m_HudScale,canvas.Width(names[i],14)+18*canvas.s));
        const float h=i==field::LinkPanel?w*wocui::LinkRatio:std::max(22.f*canvas.s,board.h*(i==field::Radar?.16f:.09f)*m_HudScale);
        auto box=(anchor.Set()?anchor:initial[i]).Place(board,{0,0,w,h});
        const bool over=ImGui::IsItemHovered() && mouse.x>=box.x && mouse.y>=box.y && mouse.x<=box.Right() && mouse.y<=box.Bottom();
        if (over) hover=i;
        if (over && ImGui::IsItemActivated()) {
            m_DragPanel=i;
            m_DragOffset={mouse.x-box.x,mouse.y-box.y};
        }
        const bool drag=m_DragPanel==i && ImGui::IsItemActive();
        if (drag && ImGui::IsMouseDragging(0)) {
            anchor.Move(board,{mouse.x-m_DragOffset.x,mouse.y-m_DragOffset.y,w,h});
            box=anchor.Place(board,box);
        }
        canvas.Fill(box,drag?field::red:over?field::white:field::slate);
        canvas.Fill({box.x,box.y,3*canvas.s,h},field::red);
        canvas.Text(box,names[i],14,over && !drag?field::ink:field::white,true,.5f);
    }
    if (hover>=0 || m_DragPanel>=0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (m_DragPanel>=0 && !ImGui::IsItemActive()) { changed=true; m_DragPanel=-1; }
    if (ImGui::Button(Woc::Panel("Сбросить расположение","Reset positions","Rétablir les positions","Positionen zurücksetzen","Ripristina posizioni","Restaurar posiciones"))) {
        m_FieldLayout={}; m_DragPanel=-1; changed=true;
    }
    return changed;
}

void HitmanCoop::DrawSettingsTab() {
    bool s_Changed=false;
    const char* sections[]={
        Woc::Text("Интерфейс","Interface"), Woc::Text("Совместная игра","Playing together"),
        Woc::Text("Индикация","HUD and overlay"), LinkTitle(),
        Woc::Text("Соединение","Connection"), Woc::Text("Диагностика","Diagnostics")
    };
    const float width=ImGui::GetContentRegionAvail().x;
    const float k=std::min(Kit::S(1),width/700.f);
    const float rail=width*.309f;
    if (ImGui::BeginChild("##categories",{rail,0})) {
        coop::field::Briefing nav{Field(ImGui::GetWindowDrawList(),1.f)};
        nav.s=k;
        for (int i=0;i<static_cast<int>(std::size(sections));++i) {
            if (nav.Action(i,sections[i],ImGui::GetContentRegionAvail().x,45*k,i==m_OptionsPage,true)) {
                m_OptionsPage=i;
                m_DragPanel=-1;
            }
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0,14*k);
    ImGui::PushID(m_OptionsPage);
    if (ImGui::BeginChild("##options",{0,0})) {
        coop::field::Briefing menu{Field(ImGui::GetWindowDrawList(),1.f)};
        menu.s=k;
        Kit::Heading(sections[m_OptionsPage]);
        const float s_Field=std::min(247.f*k,ImGui::GetContentRegionAvail().x*.47f);
        if (m_OptionsPage==0) {
            int language=static_cast<int>(m_LanguageChoice);
            const char* languages[]={Woc::Text("Как в игре","Match game"),"Русский","English","Français",
                "Deutsch","Italiano","Español","Japanese","Chinese (Simplified)","Chinese (Traditional)"};
            ImGui::TextUnformatted(Woc::Text("Язык","Language"));
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##WocLanguage",&language,languages,static_cast<int>(std::size(languages)))) {
                m_LanguageChoice=static_cast<Woc::Language>(language);
                RefreshLanguage();
                s_Changed=true;
            }
            if (m_FontFallback) ImGui::TextWrapped("Language font unavailable. Using English.");
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::SliderFloat(Woc::Text("Размер текста","Text size"), &m_WindowScale, 0.8f, 1.6f, "%.2fx");
            s_Changed |= EditLayout();
        }
        else if (m_OptionsPage==1) {
            s_Changed |= menu.Toggle(Woc::Text("Автозапуск задания хоста из меню", "Follow the host"), &m_FollowHost);
            Kit::Caption("%s",Woc::Text("В совместной игре время идёт, пока открыто меню, карта или инвентарь.",
                "Mission continues while menus are open."));
            s_Changed |= menu.Toggle(Woc::Text("Ждать загрузки напарника до 90 секунд", "Wait for partner"), &m_WaitForPartner);
            s_Changed |= menu.Toggle(Woc::Text("Автоматически восстанавливать соединение", "Auto reconnect"), &m_AutoReconnect);
            s_Changed |= menu.Toggle(Woc::Text("Выстрелы напарника", "Partner gunfire"), &m_PartnerEffectsSound);
        }
        else if (m_OptionsPage==2) {
            s_Changed |= menu.Toggle(Woc::Text("Показывать панель кооператива", "Co-op HUD"), &m_ShowHud);
            const char* c_Corners[] = { Woc::Text("Справа вверху", "Top right"), Woc::Text("Слева вверху", "Top left"), Woc::Text("Справа внизу", "Bottom right"), Woc::Text("Слева внизу", "Bottom left") };
            ImGui::SetNextItemWidth(s_Field);
            if (ImGui::Combo(Woc::Text("Положение панели", "HUD position"), &m_HudCorner, c_Corners, 4)) {
                m_FieldLayout.panel[field::Team]={}; m_FieldLayout.panel[field::Radar]={};
                s_Changed=true;
            }
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::SliderFloat(Woc::Text("Фон панели", "HUD background"), &m_HudOpacity, 0.f, 1.f, "%.2f");
            s_Changed |= menu.Toggle(Woc::Text("Имя над напарником", "Partner name tag"), &m_ShowNameTag);
            s_Changed |= menu.Toggle(Woc::Text("Выделять напарника в режиме «Инстинкт»", "Partner in Instinct"), &m_ShowSilhouette);
            s_Changed |= menu.Toggle(Woc::Text("«Инстинкт» включается нажатием клавиши", "Toggle Instinct"), &m_World.m_InstinctToggle);
            s_Changed |= menu.Toggle(Woc::Text("Показывать метки", "Show marks"), &m_ShowMarks);
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::SliderFloat(Woc::Text("Размер имён и меток", "Name tag and mark size"), &m_OverlayScale, 0.75f, 2.f, "%.2fx");
            s_Changed |= menu.Toggle(Woc::Text("Мини-карта группы", "Team map"), &m_ShowRadar);
            if (m_ShowRadar) {
                const auto r0=FieldDistance(25,m_Feet),r1=FieldDistance(50,m_Feet),r2=FieldDistance(100,m_Feet);
                const char* ranges[]={r0.c_str(),r1.c_str(),r2.c_str()};
                ImGui::SetNextItemWidth(s_Field);
                s_Changed |= ImGui::Combo(Woc::Text("Дальность вперёд","Forward range"),&m_RadarRange,ranges,3);
                ImGui::SetNextItemWidth(s_Field);
                s_Changed |= ImGui::SliderFloat(Woc::Text("Размер карты","Map size"),&m_RadarSize,.6f,2.f,"%.1fx");
            }
            s_Changed |= menu.Toggle(Woc::Text("Показывать компас вверху экрана", "Compass"), &m_ShowCompass);
            s_Changed |= menu.Toggle(Woc::Text("Выделять цели задания на мини-карте", "Show targets on map"), &m_TargetAssist);
            HelpMarker(Woc::Text("Красные кольца показывают местонахождение целей. По умолчанию выключено.", "An easier game: red rings on the team map where the targets are. Off by default."));
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::ColorEdit3(Woc::Text("Мой цвет", "My colour"), m_Colour, ImGuiColorEditFlags_NoInputs);
            HelpMarker(Woc::Text("Цвет вашей полоски здоровья, меток и значка на карте у напарника.", "Your partner sees this colour on your health bar, marks and map symbol."));
            s_Changed |= menu.Toggle(Woc::Text("Цвета для дальтоников (синий и оранжевый)", "Colour-blind mode"), &m_ColourBlind);
            s_Changed |= menu.Toggle(Woc::Text("Расстояние в футах", "Distances in feet"), &m_Feet);
            if (m_ShowNameTag || m_ShowRadar) {
                // Same drawing code as in the mission, with local sample coordinates only.
                SectionTitle(Woc::Text("Предпросмотр","Preview"));
                auto sample=Field(ImGui::GetWindowDrawList(),1.f);
                const auto pos=ImGui::GetCursorScreenPos();
                const auto width=ImGui::GetContentRegionAvail().x;
                const float k=std::min(sample.s,width/530.f);
                const float h=184*k;
                if (k>.3f) {
                    const field::Box area{pos.x,pos.y,width,h};
                    sample.Fill(area,IM_COL32(67,74,84,255));
                    const auto tint=ImGui::ColorConvertFloat4ToU32({m_Colour[0],m_Colour[1],m_Colour[2],1});
                    float right=area.Right();
                    if (m_ShowRadar) {
                        auto mini=sample;
                        mini.s=k*.85f;
                        auto frame=mini.MapFrame(area,area.y,false,false,m_RadarSize*m_HudScale);
                        if (frame.w) {
                            frame.x-=9*k;
                            right=frame.x-6*k;
                            const float range=std::array{25.f,50.f,100.f}[std::clamp(m_RadarRange,0,2)];
                            const field::Canvas::Map map{frame,{{0,0},{0,1},{1,0},frame.w/2,frame.h/2,range}};
                            mini.MapBase(map,m_HudOpacity,FieldDistance(range*.5f,m_Feet,true));
                            if (m_TargetAssist) mini.Mark(map.Pixel(map.proj.Project({-.68f*range,.48f*range})),2,field::red,5);
                            mini.Partner(map,{14,11},4,tint);
                            mini.Local(map);
                        }
                    }
                    if (m_ShowNameTag) {
                        sample.s=k*m_OverlayScale;
                        sample.screen=area;
                        field::Placements room{{pos.x+5*k,pos.y+3*k,right-pos.x-10*k,h-6*k}};
                        const field::Identity id{*m_NameBuffer?m_NameBuffer:"Agent",FieldDistance(18,m_Feet),
                            "02","+"+FieldDistance(4,m_Feet)+"   /   84%","",tint,.84f};
                        sample.Tag(room,{(pos.x+right)*.5f,pos.y+h*.87f},id,1,false);
                    }
                    ImGui::Dummy({width,h});
                }
            }
        }
        else if (m_OptionsPage==3) {
            const auto point=ImGui::GetCursorScreenPos();
            const auto span=std::min(wocui::LinkWidth*k,ImGui::GetContentRegionAvail().x);
            wocui::LinkPanel(Field(ImGui::GetWindowDrawList(),1.f),{point.x,point.y,span,span*wocui::LinkRatio},coop::team::Choice::Selecting,false,LinkKey());
            ImGui::Dummy({span,span*wocui::LinkRatio});
            ImGui::TextWrapped("%s",LinkHint());
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::SliderInt(Woc::Text("Время метки, с","Mark duration (s)"), &m_MarkSeconds, 10, 120);
        }
        else if (m_OptionsPage==4) {
            ImGui::SetNextItemWidth(std::min(s_Field*1.5f,ImGui::GetContentRegionAvail().x*.48f));
            s_Changed |= ImGui::InputText(Woc::Text("Сервер кооператива", "Co-op server"), m_RelayBuffer, sizeof(m_RelayBuffer), m_Streamer ? ImGuiInputTextFlags_Password : 0);
            HelpMarker(Woc::Text("Адрес сервера кодов (хост и порт). Оставьте пустым для подключения только по IP.", "The relay server that hands out join codes (host[:port]). Empty: direct IP connections only."));
            ImGui::SetNextItemWidth(s_Field);
            s_Changed |= ImGui::InputInt(Woc::Text("Порт UDP", "Direct UDP port"), &m_Port);
            m_Port = std::clamp(m_Port, 1024, 65535);
            const char* c_Quality[] = { Woc::Text("Низкая", "Low (slow connections)"), Woc::Text("Обычная", "Normal"), Woc::Text("Высокая (LAN)", "High (fast connections, LAN)") };
            ImGui::SetNextItemWidth(std::min(s_Field*1.5f,ImGui::GetContentRegionAvail().x*.48f));
            s_Changed |= ImGui::Combo(Woc::Text("Синхронизация NPC", "NPC sync detail"), &m_SyncQuality, c_Quality, 3);
            HelpMarker(Woc::Text("Частота обновлений и число передаваемых анимаций NPC.", "How often NPCs, and how many NPCs' animations, go to your partner."));
            s_Changed |= menu.Toggle(Woc::Text("Скрывать коды сеанса и IP-адреса", "Streamer mode"), &m_Streamer);
            s_Changed |= menu.Toggle(Woc::Text("Автоматически копировать код сеанса", "Copy join code"), &m_AutoCopyCode);
        }
        else if (m_OptionsPage==5) {
            const char* c_Levels[] = { Woc::Text("Только ошибки", "Errors only"), Woc::Text("Предупреждения", "Warnings"), Woc::Text("Обычная", "Normal"), Woc::Text("Подробный", "Detailed"), Woc::Text("Все события", "Everything") };
            ImGui::SetNextItemWidth(std::min(s_Field*1.5f,ImGui::GetContentRegionAvail().x*.48f));

            if (ImGui::Combo(Woc::Text("Уровень записи", "Log detail"), &m_LogLevel, c_Levels, 5)) {
                CoopLog::SetLevel(static_cast<coop::LogLevel>(m_LogLevel));
                CoopLog::Fmt(coop::LogLevel::Info, "log", Woc::Text("текущий уровень — %s", "log level now %s"), coop::LogLevelName(static_cast<coop::LogLevel>(m_LogLevel)));
                s_Changed = true;
            }

            HelpMarker(Woc::Text("Обычный журнал хранит события и статистику связи. Подробный добавляет сведения о синхронизации NPC. "
                "Все события стоит записывать только для поиска ошибок.", "Normal: what happened, plus a health line every 10 s while you play together. Verbose adds why (who runs which "
                "NPC, every NPC handed over). Everything adds each NPC on its own: only for chasing one bug."));

            if (menu.Toggle(Woc::Text("Записывать IP-адреса", "Show IP addresses in the log"), &m_LogAddresses)) {
                CoopLog::SetShowAddresses(m_LogAddresses);
                s_Changed = true;
            }

            HelpMarker(Woc::Text("По умолчанию адреса скрыты, например 203.0.x.x.", "By default addresses are masked. Review the log before sharing."));
            ImGui::TextWrapped("%s",Woc::Text("mods\\HitmanWoC.log (предыдущий сеанс — HitmanWoC-previous.log)", "mods\\HitmanWoC.log (the previous session's: HitmanWoC-previous.log)"));
        }
    }
    ImGui::EndChild();
    ImGui::PopID();

    if (s_Changed) {
        ApplySettings();
        SaveSettings();
    }
}

void HitmanCoop::DrawHotkeysTab() {
    bool s_Changed = ImGui::Checkbox(Woc::Text("Горячие клавиши", "Hotkeys on"), &m_Hotkeys);
    ImGui::TextWrapped("%s",LinkHint());

    // Waiting for a key for one of them.
    if (m_Capturing >= 0) {
        Hotkeys::Bind s_Bind;
        bool s_Cancelled = false;

        if (Hotkeys::Capture(s_Bind, s_Cancelled)) {
            if (!s_Cancelled)
                Hotkeys::Set(static_cast<Hotkeys::Action>(m_Capturing), s_Bind);

            m_Capturing = -1;
            s_Changed = true;
        }
    }

    // The same key for two actions: both are shown in red.
    std::array<bool, Hotkeys::c_Count> s_Clash {};

    for (int i = 0; i < Hotkeys::c_Count; ++i)
        for (int j = i + 1; j < Hotkeys::c_Count; ++j)
            if (const auto s_A = Hotkeys::Get(static_cast<Hotkeys::Action>(i)); s_A.vk != 0 && s_A == Hotkeys::Get(static_cast<Hotkeys::Action>(j)))
                s_Clash[i] = s_Clash[j] = true;

    // The page already scrolls. Each action has its own full-width label and binding.
    {
        const float unit=ImGui::GetFontSize();
        const char* s_Group = "";

        for (int i = 0; i < Hotkeys::c_Count; ++i) {
            const auto s_Action = static_cast<Hotkeys::Action>(i);
            const auto& s_Info = Hotkeys::Describe(s_Action);

            if (std::strcmp(s_Group, s_Info.group) != 0) {
                s_Group = s_Info.group;
                Kit::Heading(s_Group);
            }

            ImGui::PushID(i);
            ImGui::BeginGroup();
            ImGui::PushTextWrapPos(0.f);
            ImGui::TextUnformatted(s_Action==Hotkeys::Action::TeamLink?LinkTitle():s_Info.name);

            const std::string s_Name = Hotkeys::Name(Hotkeys::Get(s_Action));

            if (m_Capturing == i)
                ImGui::TextColored(c_Gold, Woc::Text("Нажмите клавишу... Esc — отмена", "Press a key... (Esc: cancel)"));
            else if (s_Name.empty())
                ImGui::TextDisabled(Woc::Text("нет", "no"));
            else if (s_Clash[i])
                ImGui::TextColored(c_Red, Woc::Text("%s (дважды)", "%s (twice!)"), s_Name.c_str());
            else
                ImGui::TextUnformatted(s_Name.c_str());

            ImGui::PopTextWrapPos();
            ImGui::EndGroup();
            const auto change=m_Capturing == i ? Woc::Text("Ожидание", "Waiting") : Woc::Text("Изменить", "Change");
            const auto clear=Woc::Text("Очистить", "Clear");
            const auto reset=Woc::Text("Сбросить", "Default");
            const auto buttonWidth=[](const char* label) {
                return ImGui::CalcTextSize(label).x + 2*ImGui::GetStyle().FramePadding.x;
            };
            const float gap=ImGui::GetStyle().ItemSpacing.x;
            const float row=buttonWidth(change)+buttonWidth(clear)+buttonWidth(reset)+gap*2;
            const float available=ImGui::GetContentRegionAvail().x;
            if (available > ImGui::GetItemRectSize().x+row+gap+unit)
                ImGui::SameLine(ImGui::GetCursorPosX()+available-row-2.f);
            if (ImGui::SmallButton(change)) {
                m_Capturing = i;
                Hotkeys::BeginCapture();
            }

            if (available>=row+2) ImGui::SameLine();
            if (ImGui::SmallButton(clear)) {
                Hotkeys::Set(s_Action, {});
                s_Changed = true;
            }

            if (available>=row+2) ImGui::SameLine();
            if (ImGui::SmallButton(reset)) {
                Hotkeys::Bind s_Bind;
                Hotkeys::Parse(s_Info.fallback, s_Bind);
                Hotkeys::Set(s_Action, s_Bind);
                s_Changed = true;
            }

            ImGui::PopID();
            Kit::Rule();
        }
    }

    if (ImGui::Button(Woc::Text(ICON_MD_RESTART_ALT " Сбросить все назначения", ICON_MD_RESTART_ALT " Reset all to defaults"))) {
        Hotkeys::ResetAll();
        m_Capturing = -1;
        s_Changed = true;
    }

    Kit::Caption(Woc::Text("Для сочетания удерживайте Ctrl, Shift или Alt.", "Hold Ctrl, Shift or Alt while pressing to bind a combination."));

    if (s_Changed) {
        ApplySettings();
        SaveSettings();
    }
}

void HitmanCoop::DrawAboutTab(const coop::SessionStatus& p_Status) {
    Kit::PushFont(Kit::Weight::Black,1.18f);
    ImGui::TextWrapped("%s  /  %s", c_Product, c_ModVersion);
    Kit::PopFont();
    ImGui::PushStyleColor(ImGuiCol_Text,Kit::c_Paper);
    ImGui::TextWrapped("%s",Woc::Text("Разработка World of Cooperation — Crystal Maze","World of Cooperation by Crystal Maze"));
    ImGui::PopStyleColor();
    if (ImGui::CollapsingHeader(Woc::Text("Лицензия и исходный код","License and source credits"))) {
        ImGui::TextWrapped("%s",Woc::Text("Код HITMAN Co-op © 2026 Jordan Rodrigues. Изменения World of Cooperation — Crystal Maze.",
            "HITMAN Co-op code © 2026 Jordan Rodrigues. World of Cooperation changes by Crystal Maze."));
        ImGui::TextWrapped("%s",Woc::Text("Разрешено распространение по GPL v3 или более поздней версии. Без гарантий. См. LICENSE и NOTICE.txt.",
            "Redistribution permitted under GPL v3 or later. No warranty. See LICENSE and NOTICE.txt."));
    }
    Kit::Caption("HITMAN %s   /   SDK %s",m_GameVersion.c_str(), c_SdkName);
    ImGui::Spacing();
    ImGui::TextWrapped(Woc::Text("Неофициальный мод для двух игроков в HITMAN World of Assassination. "
                       "IO Interactive не участвует в разработке и поддержке мода.", "A fan-made two-player co-op mod for HITMAN World of Assassination. It isn't made, endorsed or supported by "
                       "IO Interactive. Use it at your own risk."));

    SectionTitle(Woc::Text(ICON_MD_HELP " Как играть", ICON_MD_HELP " How to play"));
    ImGui::TextWrapped(Woc::Text("1. Запустите доступную обоим локацию.", "1. Both players start a mission at the same location (one you both own)."));
    ImGui::TextWrapped("%s",Woc::Text("2. В разделе «Кооператив» выберите «Создать сеанс». В миссии откройте раздел «Кооператив» в паузе.","2. Choose Create session under Co-op. During a mission, open Co-op in Pause."));
    ImGui::TextWrapped(Woc::Text("3. Напарник выбирает «Подключиться», вводит код или IP и нажимает Enter.", "3. Your partner chooses Join session, enters the code or IP and presses Enter."));
    const auto chatKey=m_Hotkeys?Hotkeys::Name(Hotkeys::Get(Hotkeys::Action::OpenChat)):std::string{};
    if (!chatKey.empty())
        ImGui::TextWrapped(Woc::Text("4. Чат в задании — %s. Enter отправляет сообщение, Esc отменяет ввод.",
                                    "4. Press %s in a mission to chat. Enter sends and Esc cancels."),chatKey.c_str());
    else ImGui::TextWrapped("%s",Woc::Text("4. Вкладка «Чат» доступна в разделе «Мой сеанс».","4. Open My session to read and send messages in Chat."));

    Kit::Caption("%s",Woc::Text("Мод обновляется вручную. Установите одну сборку на обоих ПК.","World of Cooperation is updated manually. Install the same build on both PCs."));

    SectionTitle(Woc::Text(ICON_MD_BUILD " Поддержка", ICON_MD_BUILD " Support"));

    if (ImGui::Button(Woc::Text(ICON_MD_BUG_REPORT " Копировать диагностику", ICON_MD_BUG_REPORT " Copy diagnostics")))
        ImGui::SetClipboardText(Diagnostics(p_Status).c_str());

    HelpMarker(Woc::Text("Версии и параметры подключения.","Build and connection details."));

    if (ImGui::Button(Woc::Text(ICON_MD_ARCHIVE " Сохранить отчёт", ICON_MD_ARCHIVE " Save bug report")))
        SaveBugReport(Diagnostics(p_Status));

    HelpMarker(Woc::Text("Журналы и диагностика сохраняются в Retail\\mods\\HitmanWoC-reports. Проверьте архив перед отправкой.",
        "Logs and diagnostics go to Retail\\mods\\HitmanWoC-reports. Check the archive for private information before sharing."));

    if (const std::string s_Report = BugReportResult(); !s_Report.empty())
        ImGui::TextWrapped("%s", s_Report.c_str());
    ImGui::TextDisabled(Woc::Text("Исправления игры — %s", "Game patches: %s"), CrashGuards::Report().c_str());
}

// Everything a bug report needs, for the clipboard (no addresses: it may be posted publicly).
std::string HitmanCoop::Diagnostics(const coop::SessionStatus& p_Status) {
    std::ostringstream s_Out;
    s_Out << "HITMAN: World of Cooperation " << c_ModVersion << Woc::Text(" (протокол ", " (protocol ") << coop::kProtocolVersion << Woc::Text("), игра ", "), game ") << m_GameVersion << Woc::Text(", сборка для ", ", build for game ") << c_GameTarget << ".x\n";
    s_Out << Woc::Text("Исправления игры — ", "Game patches: ") << CrashGuards::Report() << "\n";
    s_Out << Woc::Text("Управление паузой — ", "Pause control: ") << (GamePause::Available() ? Woc::Text("найдено", "found") : Woc::Text("нет", "no")) << "\n";
    s_Out << Woc::Text("Сеть — ", "Online: ") << OnlineWatch::Describe() << "\n";
    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Out << "Tailscale: " << (m_TailscaleAddress.empty() ? Woc::Text("нет связи", "not connected") : Woc::Text("подключено", "connected")) << "\n";
    }
    s_Out << Woc::Text("Сеанс — ", "Session: ") << coop::SessionStateName(p_Status.state) << (p_Status.role == coop::SessionRole::Host ? Woc::Text(" (хост)", " (host)") :
        p_Status.role == coop::SessionRole::Client ? Woc::Text(" (гость)", " (client)") : "") << Woc::Text(", синхронизация ", ", synced ") << (p_Status.synced ? Woc::Text("да", "yes") : Woc::Text("нет", "no")) << "\n";
    s_Out << Woc::Text("Напарник / мод ", "Partner: mod ") << p_Status.peerModVersion << Woc::Text(", игра ", ", game ") << p_Status.peerGameVersion << "\n";

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Out << Woc::Text("Персонаж напарника — ", "Partner's 47: ") << (m_StandInText.empty() ? "-" : m_StandInText) << "\n";
        s_Out << Woc::Text("Предметы — ", "Items: ") << (m_ItemText.empty() ? "-" : m_ItemText) << "\n";
    }

    char s_Line[256];
    std::snprintf(s_Line, sizeof(s_Line), Woc::Text("Связь / задержка %.0f мс, колебания %.0f мс, потери %.1f%%, отправка %.0f кбит/с, буфер %.0f мс, повторов %llu%s\n", "Link: ping %.0f ms, jitter %.0f ms, loss %.1f%%, sending %.0f kbit/s, playback delay %.0f ms, resends %llu%s\n"),
        p_Status.stats.rttMs, p_Status.stats.jitterMs, p_Status.stats.lossPercent, p_Status.sendKbps, p_Status.playbackDelayMs,
        static_cast<unsigned long long>(p_Status.stats.resends), p_Status.congested ? Woc::Text(", перегрузка", ", congested") : "");
    s_Out << s_Line;
    std::snprintf(s_Line, sizeof(s_Line), Woc::Text("NPC / всего %zu, копий %zu, у гостя %zu, мод %.2f мс/кадр%s\n", "NPCs: %zu tracked, %zu puppets, %zu run by the client; mod cost %.2f ms a frame%s\n"), p_Status.npcsTracked,
        p_Status.npcsPuppeted, p_Status.npcsOwnedByClient, static_cast<double>(m_ModCostMs.load()), m_SlowMode ? Woc::Text(" (снижена нагрузка NPC)", " (slow frames: less NPC work)") : "");
    s_Out << s_Line;

    if (p_Status.npcCheck.at > 0.0) {
        const auto& c = p_Status.npcCheck;
        const auto ours=c.complete ? std::to_string(c.onlyOurs) : Woc::Text("неизвестно", "unknown");
        std::snprintf(s_Line, sizeof(s_Line), Woc::Text("Сверка / общих NPC %zu, совпало %zu, 1–5 м %zu, свыше 5 м %zu, только у напарника %zu, только здесь %s, расхождений состояния %zu\n", "Sync check: %zu NPCs in both games, %zu same place, %zu 1-5 m, %zu over 5 m, %zu only theirs, %s only ours, %zu alive/down differ\n"),
            c.compared, c.same, c.fewMetres, c.outOfPlace, c.onlyTheirs, ours.c_str(), c.lifeDiffers);
        s_Out << s_Line;

        if (!c.worst.empty())
            s_Out << Woc::Text("  максимум — ", "  worst: ") << c.worst << "\n";
    }

    {
        // The newer machinery, each in a line: what it found in this mission and what it did.
        const PoseHook::PinStats s_Pins = PoseHook::TakePinStats();
        char s_Line[320];
        std::snprintf(s_Line, sizeof(s_Line), Woc::Text("Позы / %s, NPC %u, матрица %s, исправлений %u (до %.0f град.), ошибок %u\n", "Pose pins: %s, %u NPCs pinned, world matrix %s, %u poses put right since the last look (up to %.0f deg), %u unusable\n"),
            PoseHook::PinsOn() ? Woc::Text("вкл.", "on") : Woc::Text("выкл.", "off"), s_Pins.pinned, s_Pins.layout == 1 ? "4x4" : s_Pins.layout == 2 ? "4x3" : Woc::Text("нет данных", "not seen yet"), s_Pins.corrected,
            s_Pins.maxAngle, s_Pins.unusable);
        s_Out << s_Line;
        s_Out << Woc::Text("Сценарии — ", "Script sync: ") << WorldScript::Describe() << "\n";
        s_Out << Woc::Text("Коды NPC — ", "NPC ids: ") << m_World.DescribeNpcIds() << "\n";
        s_Out << Woc::Text("Файлы игры — ", "Game files: ") << GameTweaks::State() << "\n";
        std::snprintf(s_Line, sizeof(s_Line), Woc::Text("Диагностика / %zu записей за %.0f с, функций %zu, перехвачено ошибок %d, защита рестарта %u\n", "Flight recorder: %zu entries over %.0f s; crash reports name %zu of the mod's functions, %d faults caught, restart guard 4 stepped in %u times\n"),
            BlackBox::Count(), BlackBox::Span(), CrashTrace::SymbolCount(), CrashTrace::CaughtFaults(), CrashGuards::EmptySlots());
        s_Out << s_Line;
    }

    s_Out << Woc::Text("Уровень журнала — ", "Log level: ") << coop::LogLevelName(CoopLog::Level()) << "\n";
    return s_Out.str();
}

// Keep one destination per game tile. Chat and About are subordinate
// pages of My session. There is no second window manager or tab strip.
void HitmanCoop::DrawSection(int page,const coop::SessionStatus& status,bool inMission,
                             const std::optional<coop::RelayState>& relay) {
    if (m_PageStart) {
        ImGui::SetScrollY(0.f);
        if (page==2) m_ProgressPage=0;
        if (page==3) m_OptionsPage=0;
        m_PageStart=false;
    }
    DrawHeader(status,inMission);
    if (Now()<m_HubMessageUntil) {
        ImGui::PushStyleColor(ImGuiCol_Text,IM_COL32(255,255,255,255));
        ImGui::TextWrapped("%s",m_HubMessage.c_str());
        ImGui::PopStyleColor();
    } else if (page==0 && status.state==coop::SessionState::Connected && !status.message.empty() && status.lostConnection) {
        ImVec4 colour;
        std::string connection;
        StatusLine(status,inMission,colour,connection);
        ImGui::TextWrapped("%s",connection.c_str());
    }
    switch (page) {
        case 1: DrawChatTab(status); break;
        case 2: DrawMissionTab(status,inMission); break;
        case 3: DrawSettingsTab(); break;
        case 4: DrawHotkeysTab(); break;
        case 5: DrawAboutTab(status); break;
        default: DrawPlayTab(status,inMission,relay); break;
    }
}

namespace {
    // Use real glyph advances for Cyrillic, including the fallback font.
    // Avoid letter-by-letter shaping and never draw outside the slot.
    void MenuLabel(ImDrawList* dl,ImVec2 a,ImVec2 b,const char* text,float size,ImU32 colour) {
        if (b.x<=a.x || b.y<=a.y) return;
        auto font=Kit::Font(Kit::Weight::Bold);
        const float width=font->CalcTextSizeA(size,FLT_MAX,0,text).x;
        size*=std::min(1.f,(b.x-a.x)/std::max(1.f,width));
        dl->PushClipRect(a,b,true);
        dl->AddText(font,size,{a.x,a.y+(b.y-a.y-size)*.5f},colour,text);
        dl->PopClipRect();
    }

    bool MenuFooter(const char* id,const char* label,float width,float height,bool back,bool highlight) {
        const auto clicked=ImGui::InvisibleButton(id,{width,height});
        const bool hovered=ImGui::IsItemHovered();
        if (hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        auto dl=ImGui::GetWindowDrawList();
        const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
        const auto active=hovered || (highlight && !ImGui::IsAnyItemHovered());
        const auto fill=ImGui::IsItemActive()?IM_COL32(188,0,9,255):
            active?IM_COL32(236,0,12,255):IM_COL32(49,52,61,255);
        dl->AddRectFilled(a,b,fill);
        const float inset=Kit::S(16);
        float x=a.x+inset;
        if (back) {
            const float r=height*.24f, d=r*.41f;
            const ImVec2 c{x+r,(a.y+b.y)*.5f};
            dl->AddCircleFilled(c,r,IM_COL32(255,255,255,255),32);
            const auto ink=IM_COL32(27,30,37,255);
            dl->AddLine({c.x-d,c.y-d},{c.x+d,c.y+d},ink,r*.24f);
            dl->AddLine({c.x-d,c.y+d},{c.x+d,c.y-d},ink,r*.24f);
            x+=r*2+Kit::S(10);
        }
        MenuLabel(dl,{x,a.y},{b.x-inset,b.y},label,Kit::S(25),IM_COL32(255,255,255,255));
        return clicked;
    }
}

void HitmanCoop::DrawHubPanel(const coop::SessionStatus& status,bool inMission,const std::optional<coop::RelayState>& relay) {
    using coop::hub::Panel;
    auto* viewport=ImGui::GetMainViewport();
    const auto origin=viewport->Pos, extent=viewport->Size;
    const bool waiting=status.role==coop::SessionRole::Host &&
        status.state!=coop::SessionState::Connected && status.state!=coop::SessionState::Failed;
    const bool join=m_JoinOnly && status.role==coop::SessionRole::None;
    const Panel mode=m_HubPage!=0 ? Panel::Section : waiting ? Panel::Waiting :
                     join ? Panel::Join : Panel::Session;
    const auto layout=coop::hub::Layout(extent.x,extent.y,m_WindowScale,mode,relay.has_value());
    if (!layout.valid()) { m_HubPage=-1; m_Capturing=-1; return; }
    const char* titles[]={Woc::Text("МОЙ СЕАНС","MY SESSION"),Woc::Text("ЧАТ","CHAT"),
        Woc::Text("ЗАДАНИЕ","MISSION"),Woc::Text("НАСТРОЙКИ","SETTINGS"),
        Woc::Text("УПРАВЛЕНИЕ","CONTROLS"),Woc::Text("О МОДЕ","ABOUT")};
    const char* title=mode==Panel::Join?Woc::Text("ПОДКЛЮЧИТЬСЯ","JOIN SESSION"):
        mode==Panel::Waiting?Woc::Text("ОЖИДАНИЕ НАПАРНИКА","WAITING FOR PARTNER"):
        titles[std::clamp(m_HubPage,0,5)];

    Kit::SetScale(layout.scale);
    Kit::PushTheme();
    Kit::PushFont(Kit::Weight::Regular,1.f);
    auto& style=ImGui::GetStyle();
    style.WindowPadding={0,0};
    style.Colors[ImGuiCol_WindowBg]={0,0,0,0};
    style.Colors[ImGuiCol_ChildBg]={0,0,0,0};
    style.Colors[ImGuiCol_Header]={.21f,.225f,.26f,1.f};
    style.Colors[ImGuiCol_HeaderHovered]={.89f,.01f,.05f,1.f};
    style.Colors[ImGuiCol_HeaderActive]={.74f,.01f,.03f,1.f};
    style.Colors[ImGuiCol_TextDisabled]={.78f,.79f,.82f,1.f};
    style.Colors[ImGuiCol_FrameBg]={.065f,.07f,.09f,.95f};
    style.ScrollbarSize=Kit::S(5);
    const ImVec2 pos{origin.x+(extent.x-layout.width)*.5f,origin.y+(extent.y-layout.height)*.5f};
    ImGui::GetBackgroundDrawList()->AddRectFilled(origin,{origin.x+extent.x,origin.y+extent.y},IM_COL32(0,0,0,142));
    ImGui::SetNextWindowPos(pos,ImGuiCond_Always);
    ImGui::SetNextWindowSize({layout.width,layout.height});
    if (m_PageStart) ImGui::SetNextWindowFocus();
    const bool open=ImGui::Begin("##WocHubDetails",nullptr,ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse);
    if (open) {
        const bool keys=m_Capturing<0 && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId|ImGuiPopupFlags_AnyPopupLevel);
        int next=m_HubPage;
        if (keys && ImGui::IsKeyPressed(ImGuiKey_PageDown,false)) next=(next+1)%6;
        if (keys && ImGui::IsKeyPressed(ImGuiKey_PageUp,false)) next=(next+5)%6;
        auto dl=ImGui::GetWindowDrawList();
        const auto p=ImGui::GetWindowPos();
        const float right=p.x+layout.width;
        const float bottom=p.y+layout.heading+layout.body;
        dl->AddRectFilled(p,{right,bottom},IM_COL32(38,40,48,255));
        const auto header=Field(dl,1);
        const auto unit=layout.heading*.22f;
        const auto center=ImVec2{right-layout.padding-unit,p.y+layout.heading*.55f};
        header.Fill({center.x-unit,center.y-unit,unit*2.f,unit*2.f},field::red);
        header.Emblem(center.x,center.y,unit*.84f,field::white);
        MenuLabel(dl,{p.x+layout.padding,p.y+Kit::S(6)},
                  {center.x-1.6f*unit,p.y+layout.heading},title,Kit::S(44),IM_COL32(255,255,255,255));
        ImGui::SetCursorPos({layout.padding,layout.heading});
        const float content=layout.width-2.f*layout.padding;
        ImGui::PushID(m_HubPage);
        style.WindowPadding={Kit::S(12),Kit::S(10)};
        if (ImGui::BeginChild("##HubSection",{content,layout.body-Kit::S(15)},ImGuiChildFlags_None))
            DrawSection(m_HubPage,status,inMission,relay);
        ImGui::EndChild();
        ImGui::PopID();
        style.WindowPadding={0,0};
        ImGui::SetCursorPos({0,layout.heading+layout.body+layout.gap});
        const bool links=m_HubPage==0 && !join;
        const bool back=MenuFooter("##Back",Woc::Text("НАЗАД","BACK"),layout.BackWidth(links),
            layout.footer,true,true);
        if (links) {
            ImGui::SameLine(0,layout.gap);
            if (MenuFooter("##Chat",Woc::Text("ЧАТ","CHAT"),layout.LinkWidth(),layout.footer,false,false)) next=1;
            ImGui::SameLine(0,layout.gap);
            if (MenuFooter("##About",Woc::Text("О МОДЕ","ABOUT"),layout.LinkWidth(),layout.footer,false,false)) next=5;
        }
        if (back || (keys && ImGui::IsKeyPressed(ImGuiKey_Escape,false)))
            next=(m_HubPage==1 || m_HubPage==5)?0:-1;
        if (next!=m_HubPage) {
            m_HubPage=next; m_PageStart=true; m_Capturing=-1; m_JoinOnly=m_FocusJoin=false;
            m_HubMessageUntil=0;
        }
    }
    ImGui::End();
    Kit::PopFont();
    Kit::PopTheme();
    Kit::SetScale(m_WindowScale);
}

void HitmanCoop::CloseTeamChat() {
    m_Composer={};
    m_TeamDraft={};
    m_ChatReady=false;
    m_World.chatInput.Finish(GetTickCount64());
}

void HitmanCoop::DrawTeamChat(const coop::SessionStatus& status,bool focused) {
    const auto* vp=ImGui::GetMainViewport();
    const float scale=std::clamp(std::min(vp->Size.x/1440.f,vp->Size.y/900.f),.75f,1.5f);
    Kit::SetScale(scale);
    Kit::PushTheme();
    Kit::PushFont(Kit::Weight::Regular,1.f);
    const float width=std::min(vp->Size.x*.9f,Kit::S(600));
    auto pos=ImVec2(vp->Pos.x+vp->Size.x*.5f,vp->Pos.y+vp->Size.y*.84f);
    if (const auto chat=m_FieldLayout.panel[field::Chat];chat.Set()) {
        const auto room=field::Box{vp->Pos.x,vp->Pos.y,vp->Size.x,vp->Size.y};
        const auto placed=chat.Place(room,{0,0,width,Kit::S(238)});
        pos={placed.x+width*.5f,placed.Bottom()};
    }
    ImGui::SetNextWindowPos(pos,ImGuiCond_Always,{.5f,1.f});
    ImGui::SetNextWindowSize({width,0});
    ImGui::SetNextWindowBgAlpha(.94f);
    if (focused && m_Composer.focusInput) ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{Kit::S(17),Kit::S(12)});
    const bool open=ImGui::Begin("##WocTeamChat",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
        ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PopStyleVar();
    if (open) {
        const auto p=ImGui::GetWindowPos();
        auto channel=Field(ImGui::GetWindowDrawList(),1.f);
        const auto height=Kit::S(34);
        const auto w=ImGui::GetWindowWidth();
        channel.Fill({p.x,p.y,w,height},field::slate);
        channel.Fill({p.x,p.y,height,height},field::red);
        channel.Emblem(p.x+height*.5f,p.y+height*.5f,height*.41f,field::white);
        channel.Text({p.x+height+Kit::S(12),p.y,w-height-Kit::S(20),height},
            Woc::Text("СВЯЗЬ С НАПАРНИКОМ","TEAM CHANNEL"),16,field::white);
        ImGui::Dummy({1,height-Kit::S(7)});
        const auto lines=m_World.CopyChat();
        m_ChatSeen=m_World.PartnerChatCount();
        const auto n=lines.size();
        if (n) {
            if (ImGui::BeginChild("##Recent",{0,ImGui::GetTextLineHeightWithSpacing()*3.2f},
                    ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar)) {
                for (auto i=n>3?n-3:0;i<n;++i) {
                    const auto& line=lines[i];
                    ImGui::TextColored(line.ours?c_White:Kit::c_Partner,"%s",line.ours?Woc::Panel("Вы","You","Vous","Du","Tu","Tú"):status.peerName.c_str());
                    if (ImGui::GetContentRegionAvail().x>Kit::S(180) && ImGui::GetItemRectSize().x<Kit::S(155)) ImGui::SameLine();
                    ImGui::TextWrapped("%s",line.text.c_str());
                }
                ImGui::SetScrollHereY(1.f);
            }
            ImGui::EndChild();
        }
        if (!m_ChatReady) {
            CoopLog::Write(coop::LogLevel::Info,"hub","team chat focused");
            m_ChatReady=true;
        }
        if (focused) m_Composer.focusInput=false;
        using Result=decltype(m_TeamDraft)::Result;
        // Preserve the draft on-screen during the brief SDK focus handover.
        // Never take text from another UI while our window lacks focus.
        const auto result=focused ? m_TeamDraft.Poll() : Result::Editing;
        m_TeamDraft.Draw(Woc::Text("Написать напарнику","Message your partner"));
        ImGui::TextDisabled("%s",Woc::Text("ENTER   Отправить      ESC   Отмена","ENTER   Send      ESC   Cancel"));
        if (result!=Result::Editing) {
            const bool send=result==Result::Send && m_NativeHub.Token()==m_Composer.visit &&
                coop::hub::ChatComposer::Sendable(m_TeamDraft.Text());
            if (send) PushCommand({Command::Kind::Chat,std::string(m_TeamDraft.Text()),0,{},{},0,m_Composer.visit});
            CoopLog::Write(coop::LogLevel::Info,"hub",send?"team chat submitted":"team chat dismissed");
            // Keep the terminating key inside the UI until key-up, with a bounded fallback.
            m_ChatReleaseBy=Now()+.55;
            CloseTeamChat();
        }
    }
    ImGui::End();
    Kit::PopFont();
    Kit::PopTheme();
    Kit::SetScale(m_WindowScale);
}

void HitmanCoop::RefreshLanguage() {
    const bool useEnglish=Woc::UseEnglish(m_LanguageChoice,m_GameText.load(std::memory_order_relaxed),m_InitialEnglish);
    auto panel=Woc::ActivePanel(m_LanguageChoice,m_GamePanel.load(std::memory_order_relaxed));
    m_FontFallback=false;
    if (panel>=Woc::PanelLocale::Japanese) {
        const int index=int(panel)-int(Woc::PanelLocale::Japanese);
        if (!m_FontCheck[index]) m_FontCheck[index]=Kit::EnsureEastAsian(index)?1:-1;
        if (m_FontCheck[index]<0) { panel=Woc::PanelLocale::Default; m_FontFallback=true; }
    }
    Woc::panelLocale.store(panel,std::memory_order_relaxed);
    if (Woc::English()==useEnglish) return;
    Woc::english.store(useEnglish,std::memory_order_relaxed);
}

void HitmanCoop::OnDrawUI(bool p_HasFocus) {
    if (const auto* error=m_StartError.load()) {
        if (p_HasFocus) {
            ImGui::SetNextWindowSize({470,0},ImGuiCond_Always);
            if (ImGui::Begin("World of Cooperation",nullptr,ImGuiWindowFlags_AlwaysAutoResize))
                ImGui::TextWrapped("%s",error);
            ImGui::End();
        }
        return;
    }
    struct UiTiming {
        std::atomic_uint32_t& peak;
        double start;
        ~UiTiming() {
            const auto us=uint32_t(std::clamp((HitmanCoop::Now()-start)*1e6,0.,4e9));
            auto old=peak.load(std::memory_order_relaxed);
            while (us>old && !peak.compare_exchange_weak(old,us,std::memory_order_relaxed)) {}
        }
    } timer{m_UiMaxUs,Now()};
    RefreshLanguage();
    if (!m_UiTraced) {
        m_UiTraced = true;
        m_Test.Trace("first UI frame");
        Kit::EnsureCyrillic();
    }

    m_ViewWidth = ImGui::GetMainViewport()->Size.x;
    m_ViewHeight = ImGui::GetMainViewport()->Size.y;
    m_WantText = ImGui::GetIO().WantTextInput;
    m_OverlayOpen = p_HasFocus;
    // A native failure page may request a system cursor even if Scaleform
    // drawing is skipped. Never adjust the process-wide ShowCursor counter.
    if (coop::RescueShield::HidePointer(SpecOverlayHidden(),p_HasFocus || m_HubPage>=0,
        m_WantText || m_World.chatInput.Blocks(GetTickCount64()),m_WindowActive.load())) {
        DWORD process=0;
        const HWND foreground=GetForegroundWindow();
        GetWindowThreadProcessId(foreground,&process);
        POINT point{};
        if (process==GetCurrentProcessId() && GetCursorPos(&point) &&
            GetAncestor(WindowFromPoint(point),GA_ROOT)==foreground) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_None);
            SetCursor(nullptr);
        }
    }

    // The game thread's asks: display toggles from hotkeys, and a save of the co-op record.
    if (m_ToggleHudAsked.exchange(false)) {
        m_ShowHud = !m_ShowHud;
        SaveSettings();
    }

    if (m_ToggleRadarAsked.exchange(false)) {
        m_ShowRadar = !m_ShowRadar;
        SaveSettings();
    }

    if (m_SaveRequested.exchange(false))
        SaveSettings();

    if (m_HubPage>=0 && !p_HasFocus && Now()>m_HubFocusUntil) {
        m_HubPage=-1;
        m_JoinOnly=m_FocusJoin=false;
        m_WindowTookFocus=false;
    }
    if (!p_HasFocus || m_HubPage<0) m_Capturing=-1;

    coop::SessionStatus s_Status;
    bool s_InMission, localMenu;
    field::HudFrame frame;
    std::optional<coop::RelayState> s_Relay;
    SdkWorld::Overlay s_Overlay;
    bool s_Reconnecting, canRetry;
    uint64_t scope;

    {
        std::lock_guard s_Lock(m_StatusMutex);
        s_Status = m_Status;
        s_InMission = m_InMission;
        localMenu = m_OverlayOwnMenu;
        frame=m_HudFrame;
        s_Relay = m_RelayStatus;
        s_Overlay = m_Overlay;
        s_Reconnecting = m_OverlayReconnecting;
        canRetry = m_OverlayCanReconnect;
        scope = m_NativeHub.Token();
    }

    if (m_HideNicknames && !s_Status.peerName.empty())
        s_Status.peerName=Woc::Panel("Напарник","Partner","Partenaire","Partner","Compagno","Compañero");
    // Native hub buttons are delivered to the same queue as the existing
    // controls. The menu hook cannot run sessions or write UI state directly.
    using HA=coop::hub::Action;
    const auto hubNow=Now();
    const bool surfaceReady=coop::hub::Page(scope)==(s_InMission?coop::hub::Surface::Pause:coop::hub::Surface::Hub);
    if (m_DisplayedHubScope!=scope) {
        for (auto& trail:m_MapTrails) trail.Reset();
        m_DisplayedHubScope=scope;
        m_HubMessageUntil=m_HubBusyUntil=0;
        if (m_HubPage>=0) { m_HubPage=-1; m_Capturing=-1; m_JoinOnly=m_FocusJoin=false; }
    }
    const bool connected=s_Status.state==coop::SessionState::Connected;
    const auto chatRequest=m_ChatRequested.exchange(0);
    const bool foreground=m_WindowActive.load() && !ImGui::GetIO().AppFocusLost;
    if (m_Composer.visit) {
        if (!foreground || !m_World.chatInput.Blocks(GetTickCount64()) ||
            !m_Composer.Active(scope,connected,s_InMission,p_HasFocus,hubNow)) {
            CoopLog::Write(coop::LogLevel::Info,"hub",!foreground?"team chat window inactive":
                !connected?"team chat disconnected":scope!=m_Composer.visit || !s_InMission?
                "team chat scene changed":"team chat focus timeout");
            CloseTeamChat();
        } else {
            m_World.chatInput.Hold(GetTickCount64());
            if (!p_HasFocus && m_Composer.retryFocus) {
                m_Composer.retryFocus=false;
                m_Composer.focusInput=true;
                SDK()->RequestUIFocus();
            }
        }
    }
    if (chatRequest && !p_HasFocus && foreground && m_HubPage<0 && m_ChatReleaseBy==0 &&
        m_World.chatInput.Blocks(GetTickCount64()) &&
        m_Composer.Begin(chatRequest,scope,connected,s_InMission,hubNow)) {
        m_World.chatInput.Hold(GetTickCount64());
        SDK()->RequestUIFocus();
        m_WindowTookFocus=true;
    } else if (chatRequest && !m_Composer.visit) m_World.chatInput.Finish(GetTickCount64());
    if (auto req=m_NativeHub.Take(scope); req && surfaceReady) {
        CoopLog::Fmt(coop::LogLevel::Info,"hub","accepted menu action=%u page=%u",
                     unsigned(req->action),unsigned(coop::hub::Page(scope)));
        auto feedback=[&](const char* text) { m_HubMessage=text; m_HubMessageUntil=hubNow+4.; };
        auto panel=[&](int page) {
            m_HubPage=page; m_Capturing=-1;
            m_JoinOnly=m_FocusJoin=false; m_PageStart=true;
            m_HubFocusUntil=hubNow+.5; m_HubMessageUntil=0;
            if (!p_HasFocus) { SDK()->RequestUIFocus();m_WindowTookFocus=true; }
        };
        auto submit=[&](Command command) {
            command.menuToken=scope;
            PushCommand(command);
        };
        const bool active=s_Status.role!=coop::SessionRole::None;
        const bool host=s_Status.role==coop::SessionRole::Host;
        using coop::hub::Permit;
        const auto permit=coop::hub::Allowed(req->action,{active,s_Status.state==coop::SessionState::Connected,
            host,s_Reconnecting,canRetry,hubNow<m_HubBusyUntil,s_Status.synced,s_Status.localTestPartner});
        if (permit!=Permit::Yes) {
            if (req->action==HA::Host || req->action==HA::Join) panel(0);
            switch (permit) {
            case Permit::LocalOnly: feedback(Woc::Text("Сначала отключите ECHO и создайте сетевой сеанс.",
                                                       "Remove ECHO and host a network session first."));break;
            case Permit::Sync: feedback(Woc::Text("Дождитесь синхронизации задания","Wait for both players to enter the mission")); break;
            case Permit::HostOnly: feedback(Woc::Text("Доступно хосту сеанса","Session host only")); break;
            case Permit::Connect: feedback(Woc::Text("Дождитесь напарника","Wait for your partner to connect")); break;
            case Permit::LeaveFirst: feedback(Woc::Text("Сначала выйдите из сеанса","Leave the current session first")); break;
            case Permit::Wait: feedback(Woc::Text("Подождите...","Please wait...")); break;
            default: feedback(Woc::Text("Нет сеанса для восстановления","No session to reconnect to")); break;
            }
        } else switch (req->action) {
        case HA::Address:
            feedback(Woc::Text("Адрес принят. Нажмите «Войти».","Destination ready. Select Join.")); break;
        case HA::Invalid:
            feedback(Woc::Text("Введите код или адрес IPv4.","Enter a room code or IPv4 address.")); break;
        case HA::OpenJoin:
            panel(0);
            if (!active && !s_Reconnecting && m_Unsupported.empty()) {
                m_ConnectError=ConnectError::None;
                m_JoinOnly=m_FocusJoin=true;
            } else if (active || s_Reconnecting)
                feedback(Woc::Text("Для нового подключения выйдите из сеанса.","Leave the current session to join another."));
            break;
        case HA::AddBot:
            if (!m_Unsupported.empty()) {feedback(UnsupportedText().c_str());break;}
            submit({Command::Kind::AddBot,{},0,m_NameBuffer,{}});
            feedback(Woc::Text("Локальная проверка   /   ECHO","Local test   /   ECHO"));
            m_HubBusyUntil=hubNow+1.;
            break;
        case HA::RemoveBot:
            submit({Command::Kind::RemoveBot});
            break;
        case HA::Host:
        case HA::Join: {
            panel(0);
            m_ConnectError=ConnectError::None;
            if (!m_Unsupported.empty()) break;
            if (req->action==HA::Join) {
                std::string code;
                if (req->address.empty() || (req->address.find('.')==std::string::npos &&
                    !coop::RelaySocket::NormalizeCode(req->address,code))) {
                    m_FocusJoin=m_JoinOnly=true; break;
                }
                submit({Command::Kind::Join,req->address,0,m_NameBuffer,m_RelayBuffer});
                feedback(Woc::Text("Подключение...","Joining..."));
            } else {
                submit({Command::Kind::Host,{},static_cast<uint16_t>(m_Port),m_NameBuffer,m_RelayBuffer});
                m_HubMessageUntil=0;
            }
            m_HubBusyUntil=hubNow+1.;
            break;
        }
        case HA::Leave:
            if (active || s_Reconnecting) {
                submit({Command::Kind::Leave});
                feedback(Woc::Panel("Отключение...","Leaving session...","Déconnexion...","Verlasse Sitzung...","Disconnessione...","Saliendo..."));
            } else feedback(Woc::Panel("Нет сеанса","No active session","Aucune session","Keine Sitzung","Nessuna sessione","Sin sesión activa"));
            break;
        case HA::CopyLan: {
            const auto address=coop::hub::InviteAddress(m_LanAddress,m_Port,coop::kDefaultPort);
            if (address.empty()) feedback(Woc::Text("Локальный IP недоступен","LAN address unavailable"));
            else {
                ImGui::SetClipboardText(address.c_str());
                feedback(Woc::Text("Локальный IP скопирован","LAN address copied"));
            }
            break;
        }
        case HA::Copy:
            if (host && s_Relay && s_Relay->phase==coop::RelayState::Phase::Ready && !s_Relay->code.empty()) {
                ImGui::SetClipboardText(s_Relay->code.c_str());
                feedback(Woc::Text("Код скопирован","Code copied"));
            } else feedback(Woc::Text("Код недоступен. Для локальной игры используйте IP.","No code available. Use the host IP on LAN."));
            break;
        case HA::Status:
            if (s_Status.state==coop::SessionState::Connected) {
                char report[192]{};
                const char* state=s_Status.synced ? Woc::Text("Задание синхронизировано","Mission synchronized") :
                    Woc::Text("Напарник подключён","Partner connected");
                std::snprintf(report,sizeof(report),Woc::Text("%s  /  %.0f мс  /  потери %.1f%%","%s  /  %.0f ms  /  %.1f%% loss"),
                    state,s_Status.stats.pingMs,s_Status.stats.lossPercent);
                feedback(report);
            } else feedback(s_Status.state==coop::SessionState::Connecting ? Woc::Text("Подключение...","Connecting...") :
                host ? Woc::Text("Ожидание напарника","Waiting for a partner") : Woc::Panel("Нет сеанса","No active session","Aucune session","Keine Sitzung","Nessuna sessione","Sin sesión activa"));
            break;
        case HA::Play: panel(0); break;
        case HA::Chat: panel(1); break;
        case HA::Mission: panel(2); break;
        case HA::Settings: panel(3); break;
        case HA::Controls: panel(4); break;
        case HA::About: panel(5); break;
        case HA::Invite:
            if (SteamLink::Available()) SteamLink::OpenInviteWindow();
            else feedback(Woc::Text("Steam недоступен. Используйте код или IP.","Steam unavailable. Use a code or IP."));
            break;
        case HA::Reconnect:
            submit({Command::Kind::Reconnect}); m_HubBusyUntil=hubNow+1.;
            feedback(Woc::Text("Возвращение в сеанс...","Reconnecting...")); break;
        case HA::Ping: submit({Command::Kind::Ping}); break;
        case HA::ComeHere: submit({Command::Kind::ComeHere}); break;
        case HA::Regroup: submit({Command::Kind::Regroup}); break;
        case HA::Kick: submit({Command::Kind::Kick}); break;
        case HA::Ready: submit({Command::Kind::ReadyCheck}); break;
        case HA::Countdown: submit({Command::Kind::Countdown}); break;
        case HA::Option: {
            using S=coop::hub::Setting;
            const bool enabled=req->value!=0;
            switch (req->setting) {
            case S::Follow: m_FollowHost=enabled;break;
            case S::Wait: m_WaitForPartner=enabled;break;
            case S::Pause: m_PauseTogether=false;break;
            case S::Hud: m_ShowHud=enabled;break;
            case S::Radar: m_ShowRadar=enabled;break;
            case S::Stream: m_Streamer=enabled;break;
            case S::Auto: m_AutoReconnect=enabled;break;
            case S::Quality: m_SyncQuality=req->value;break;
            default: break;
            }
            ApplySettings(); SaveSettings();
            CoopLog::Fmt(coop::LogLevel::Info,"hub","saved option=%u value=%d page=%u",
                unsigned(req->setting),req->value,unsigned(coop::hub::Page(scope)));
            const char* label=nullptr;
            switch (req->setting) {
            case S::Follow: label=Woc::Text("Загрузка за хостом","Follow the host"); break;
            case S::Wait: label=Woc::Text("Ожидание напарника","Wait for partner"); break;
            case S::Auto: label=Woc::Text("Переподключение","Auto reconnect"); break;
            case S::Hud: label=Woc::Text("Панель кооператива","Co-op HUD"); break;
            case S::Radar: label=Woc::Text("Карта группы","Team map"); break;
            case S::Stream: label=Woc::Text("Режим стримера","Streamer mode"); break;
            default: break;
            }
            if (label) {
                std::string message=label;
                message+=enabled?Woc::Text("  /  ВКЛ.","  /  ON"):Woc::Text("  /  ВЫКЛ.","  /  OFF");
                feedback(message.c_str());
            } else feedback(Woc::Text("Настройки сохранены","Settings saved"));
            break;
        }
        }
    }
    if (surfaceReady && m_HubPage<0 && hubNow<m_HubMessageUntil) {
        const auto vp=ImGui::GetMainViewport();
        ImGui::SetNextWindowPos({vp->Pos.x+vp->Size.x*.5f,vp->Pos.y+vp->Size.y*.86f},ImGuiCond_Always,{.5f,.5f});
        ImGui::SetNextWindowBgAlpha(.96f);
        if (ImGui::Begin("##WocHubFeedback",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoInputs|
            ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing|ImGuiWindowFlags_AlwaysAutoResize))
            ImGui::TextUnformatted(m_HubMessage.c_str());
        ImGui::End();
    }
    if (frame.Visible(scope,m_MenuRequest.load(),s_InMission,localMenu,
                      coop::hub::Page(scope)==coop::hub::Surface::Closed,m_HubPage>=0,m_Composer.visit!=0) &&
        m_NativeHub.Token()==scope) {
        const auto ui=Field(ImGui::GetBackgroundDrawList(),m_HudScale);
        m_LabelSpace={HudArea(ui)};
        DrawHud(s_Status, s_InMission, s_Overlay, s_Reconnecting);
        if (!s_Status.spectating) {
            DrawRadar(s_Overlay,s_Status,m_HudBottom);
            DrawCompass(s_Overlay,s_Status);
        } else for (auto& trail:m_MapTrails) trail.Reset();
        if (!s_Status.spectating && !s_Status.down && s_Status.synced) DrawTeamLink();
        if (!s_Status.spectating) DrawOverlay(s_Overlay,s_Status);
        DrawCountdown();
        DrawSummary();
        if (!s_Status.spectating) DrawPauseScreen(s_Status);
    } else for (auto& trail:m_MapTrails) trail.Reset();

    // The ping, twice a second, for the graph in Connection details.
    if (const double s_Now = Now(); s_Status.state == coop::SessionState::Connected && s_Now - m_PingSampleAt > 0.5) {
        m_PingSampleAt = s_Now;
        m_PingHistory.push_back(static_cast<float>(s_Status.stats.pingMs));

        if (m_PingHistory.size() > 120)
            m_PingHistory.pop_front();
    }

    if (p_HasFocus && m_HubPage>=0 && surfaceReady && m_NativeHub.Token()==scope)
        DrawHubPanel(s_Status,s_InMission,s_Relay);
    else if ((p_HasFocus || m_ChatReady) && m_Composer.visit && m_NativeHub.Token()==m_Composer.visit)
        DrawTeamChat(s_Status,p_HasFocus);
    if (m_ChatReleaseBy!=0) {
        const bool wait=foreground && p_HasFocus && connected && s_InMission && m_HubPage<0 &&
            coop::hub::Page(scope)==coop::hub::Surface::Closed && hubNow<m_ChatReleaseBy &&
            ((GetAsyncKeyState(VK_RETURN)|GetAsyncKeyState(VK_ESCAPE))&0x8000)!=0;
        if (wait) m_World.chatInput.Hold(GetTickCount64());
        else { m_ChatReleaseBy=0; m_World.chatInput.Finish(GetTickCount64()); }
    }
    if (m_WindowTookFocus && m_HubPage<0 && !m_Composer.visit && m_ChatReleaseBy==0) {
        if (p_HasFocus) SDK()->ReleaseUIFocus();
        m_WindowTookFocus=false;
    }
}
