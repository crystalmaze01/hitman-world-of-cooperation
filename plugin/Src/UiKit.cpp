// The HITMAN Co-op look (see UiKit.h).
#include "UiKit.h"

#include <IModSDK.h>
#include <Windows.h>
#include <d3d12.h>
#include <D3DUtils.h>
#include <IRenderer.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace Kit {
namespace {
    float g_Scale = 1.f;
    ScopedD3DRef<ID3D12Resource> art;
    ImGuiTexture atlas{};
    bool attempted = false;

    void LoadArt() {
        if (attempted) return;
        attempted = true;
        HMODULE module = reinterpret_cast<HMODULE>(&__ImageBase);
        auto res = FindResourceW(module, MAKEINTRESOURCEW(301), MAKEINTRESOURCEW(10));
        auto data = res ? LoadResource(module, res) : nullptr;
        auto pixels = data ? LockResource(data) : nullptr;
        if (pixels && !SDK()->CreateWICTextureFromMemory(pixels, SizeofResource(module,res), art, atlas)) {
            art.Reset();
            atlas = {};
        }
    }
    ImGuiStyle g_Saved;
    bool g_Pushed = false;

    // The part of an ImGui label that is shown (before "##").
    std::string Visible(const char* p_Label) {
        const char* s_Hash = std::strstr(p_Label, "##");
        return s_Hash ? std::string(p_Label, s_Hash) : std::string(p_Label);
    }

    // The byte length of the UTF-8 character at p_At.
    int CharLength(unsigned char p_Lead) {
        return p_Lead < 0x80 ? 1 : (p_Lead >> 5) == 0x6 ? 2 : (p_Lead >> 4) == 0xE ? 3 : (p_Lead >> 3) == 0x1E ? 4 : 1;
    }

    ImVec4 White(float p_Alpha) { return ImVec4(1.f, 1.f, 1.f, p_Alpha); }

    // Text drawn into a reserved box at the cursor (the layout moves past it).
    void SpacedLine(Weight p_Weight, float p_Size, const std::string& p_Text, ImU32 p_Colour, float p_Spacing) {
        ImFont* s_Font = Font(p_Weight);
        const float natural = Em() * p_Size;
        const float fit=std::clamp(ImGui::GetContentRegionAvail().x/std::max(1.f,SpacedWidth(s_Font,natural,p_Text,p_Spacing)),.25f,1.f);
        const float s_Size=natural*fit;
        p_Spacing*=fit;
        const ImVec2 s_At = ImGui::GetCursorScreenPos();
        SpacedText(ImGui::GetWindowDrawList(), s_Font, s_Size, s_At, p_Colour, p_Text, p_Spacing);
        ImGui::Dummy(ImVec2(SpacedWidth(s_Font, s_Size, p_Text, p_Spacing), s_Size));
    }
}

ImU32 Col(const ImVec4& p_Colour, float p_Alpha) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4(p_Colour.x, p_Colour.y, p_Colour.z, p_Colour.w * std::clamp(p_Alpha, 0.f, 1.f)));
}

void SetScale(float p_Scale) { g_Scale = std::clamp(p_Scale, 0.5f, 3.f); }
float Scale() { return g_Scale; }
// ImGui 1.92 changes FontSizeBase on every PushFont. Use the size before our theme.
float Em() { return (g_Pushed ? g_Saved.FontSizeBase : ImGui::GetStyle().FontSizeBase) * g_Scale; }
float S(float p_Pixels) { return p_Pixels * g_Scale; }

ImFont* Font(Weight p_Weight) {
    switch (p_Weight) {
        case Weight::Light: return SDK()->GetImGuiLightFont();
        case Weight::Medium: return SDK()->GetImGuiMediumFont();
        case Weight::Bold: return SDK()->GetImGuiBoldFont();
        case Weight::Black: return SDK()->GetImGuiBlackFont();
        default: return SDK()->GetImGuiRegularFont();
    }
}

void EnsureCyrillic() {
    // The SDK owns the atlas. Older renderers cannot grow it during a frame.
    auto& io = ImGui::GetIO();
    if (!io.Fonts || io.Fonts->Locked || !(io.BackendFlags & ImGuiBackendFlags_RendererHasTextures)) return;
    char win[MAX_PATH]{};
    const UINT len = GetWindowsDirectoryA(win, MAX_PATH);
    if (!len || len >= MAX_PATH) return;
    for (const auto weight : {Weight::Regular, Weight::Light, Weight::Medium, Weight::Bold, Weight::Black}) {
        auto* font = Font(weight);
        if (!font || font->OwnerAtlas != io.Fonts || (font->IsGlyphInFont(0x0416) && font->IsGlyphInFont(0x0451))) continue;
        const bool bold = weight == Weight::Black || weight == Weight::Bold;
        const auto file = std::string(win) + (bold ? "\\Fonts\\segoeuib.ttf" : "\\Fonts\\segoeui.ttf");
        if (GetFileAttributesA(file.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.DstFont = font;
        io.Fonts->AddFontFromFileTTF(file.c_str(), std::max(13.f, ImGui::GetStyle().FontSizeBase), &cfg);
    }
}

// ImGui 1.92 loads glyphs on demand. Merge only the two weights used
// by panel text. No external downloads or changes to Windows fonts.
bool EnsureEastAsian(int index) {
    auto& io=ImGui::GetIO();
    if (!io.Fonts || index<0 || index>2) return false;
    constexpr const char* files[]={"msgothic.ttc","msyh.ttc","msjh.ttc"};
    constexpr const char* sample[]={"言語あ","语言设","語言設"};
    const auto covered=[&](ImFont* font) {
        const auto* p=reinterpret_cast<const unsigned char*>(sample[index]);
        for (; *p; p+=3)
            if (!font->IsGlyphInFont(((p[0]&15)<<12)|((p[1]&63)<<6)|(p[2]&63))) return false;
        return true;
    };
    for (const auto weight : {Weight::Regular,Weight::Bold}) {
        auto* f=Font(weight);
        if (!f || f->OwnerAtlas!=io.Fonts) return false;
        if (covered(f)) continue;
        if (io.Fonts->Locked || !(io.BackendFlags&ImGuiBackendFlags_RendererHasTextures)) return false;
        char root[MAX_PATH]{};
        const auto n=GetWindowsDirectoryA(root,MAX_PATH);
        if (!n || n>=MAX_PATH) return false;
        const auto file=std::string(root)+"\\Fonts\\"+files[index];
        if (GetFileAttributesA(file.c_str())==INVALID_FILE_ATTRIBUTES) return false;
        ImFontConfig cfg;
        cfg.MergeMode=true; cfg.DstFont=f;
        if (!io.Fonts->AddFontFromFileTTF(file.c_str(),std::max(13.f,ImGui::GetStyle().FontSizeBase),&cfg) ||
            !covered(f)) return false;
    }
    return true;
}

void PushFont(Weight p_Weight, float p_Size) {
    ImGui::PushFont(Font(p_Weight), Em() * p_Size);
}

void PopFont() { ImGui::PopFont(); }

void PushTheme() {
    // Set on the style itself and put back after (PushStyleVar checks each value's type against a
    // table that this ImGui build's header doesn't match for every entry: one push was refused and
    // the pops then ran past the end).
    ImGuiStyle& s_Style = ImGui::GetStyle();
    g_Saved = s_Style;
    g_Pushed = true;
    s_Style.WindowRounding = s_Style.ChildRounding = s_Style.FrameRounding = s_Style.PopupRounding = 0.f;
    s_Style.ScrollbarRounding = s_Style.GrabRounding = s_Style.TabRounding = 0.f;
    s_Style.WindowBorderSize = s_Style.ChildBorderSize = s_Style.FrameBorderSize = 0.f;
    s_Style.PopupBorderSize = 1.f;
    s_Style.FramePadding = ImVec2(S(10.f), S(7.f));
    s_Style.ItemSpacing = ImVec2(S(10.f), S(8.f));
    s_Style.ItemInnerSpacing = ImVec2(S(8.f), S(6.f));
    s_Style.CellPadding = ImVec2(S(8.f), S(5.f));
    s_Style.ScrollbarSize = S(8.f);
    s_Style.GrabMinSize = S(10.f);

    ImVec4* c = s_Style.Colors;
    c[ImGuiCol_Text] = c_Paper;
    c[ImGuiCol_TextDisabled] = c_Muted;
    c[ImGuiCol_WindowBg] = ImVec4(0.03f, 0.03f, 0.035f, 0.995f);
    c[ImGuiCol_ChildBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    c[ImGuiCol_PopupBg] = ImVec4(0.06f, 0.06f, 0.07f, 0.98f);
    c[ImGuiCol_Border] = White(0.12f);
    c[ImGuiCol_FrameBg] = White(0.06f);
    c[ImGuiCol_FrameBgHovered] = White(0.10f);
    c[ImGuiCol_FrameBgActive] = White(0.14f);
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = c_Ink;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0.f, 0.f, 0.f, 0.f);
    c[ImGuiCol_ScrollbarGrab] = White(0.16f);
    c[ImGuiCol_ScrollbarGrabHovered] = White(0.30f);
    c[ImGuiCol_ScrollbarGrabActive] = White(0.45f);
    c[ImGuiCol_CheckMark] = c_Red;
    c[ImGuiCol_SliderGrab] = c_Red;
    c[ImGuiCol_SliderGrabActive] = c_Paper;
    c[ImGuiCol_Button] = White(0.07f);
    c[ImGuiCol_ButtonHovered] = c_Red;
    c[ImGuiCol_ButtonActive] = c_RedDim;
    c[ImGuiCol_Header] = White(0.06f);
    c[ImGuiCol_HeaderHovered] = White(0.10f);
    c[ImGuiCol_HeaderActive] = White(0.14f);
    c[ImGuiCol_Separator] = White(0.10f);
    c[ImGuiCol_SeparatorHovered] = c[ImGuiCol_SeparatorActive] = c_Red;
    c[ImGuiCol_ResizeGrip] = White(0.08f);
    c[ImGuiCol_ResizeGripHovered] = c[ImGuiCol_ResizeGripActive] = c_Red;
    c[ImGuiCol_Tab] = White(0.04f);
    c[ImGuiCol_TabHovered] = c_Red;
    c[ImGuiCol_TabSelected] = White(0.12f);
    c[ImGuiCol_TabSelectedOverline] = c_Red;
    c[ImGuiCol_TableHeaderBg] = White(0.05f);
    c[ImGuiCol_TableBorderStrong] = White(0.10f);
    c[ImGuiCol_TableBorderLight] = White(0.06f);
    c[ImGuiCol_TableRowBgAlt] = White(0.02f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(c_Red.x, c_Red.y, c_Red.z, 0.35f);
    c[ImGuiCol_PlotLines] = c[ImGuiCol_PlotHistogram] = c_Red;
    c[ImGuiCol_NavCursor] = c_Paper;
}

void PopTheme() {
    if (g_Pushed)
        ImGui::GetStyle() = g_Saved;

    g_Pushed = false;
}

std::string Upper(const std::string& p_Text) {
    std::string s_Out = p_Text;

    for (size_t i=0; i<s_Out.size(); ++i) {
        auto& c=s_Out[i];
        if (c>='a' && c<='z') c=static_cast<char>(c-'a'+'A');
        else if (i+1<s_Out.size()) {
            const auto a=static_cast<unsigned char>(c), b=static_cast<unsigned char>(s_Out[i+1]);
            if (a==0xd0 && b>=0xb0 && b<=0xbf) s_Out[++i]=static_cast<char>(b-32);
            else if (a==0xd1 && b>=0x80 && b<=0x8f) {
                c=static_cast<char>(0xd0); s_Out[++i]=static_cast<char>(b+32);
            } else if (a==0xd1 && b==0x91) { c=static_cast<char>(0xd0); s_Out[++i]=static_cast<char>(0x81); }
        }
    }

    return s_Out;
}

float SpacedWidth(ImFont* p_Font, float p_Size, const std::string& p_Text, float p_Spacing) {
    float s_Width = 0.f;
    int s_Count = 0;

    for (size_t i = 0; i < p_Text.size();) {
        const int s_Len = CharLength(static_cast<unsigned char>(p_Text[i]));
        s_Width += p_Font->CalcTextSizeA(p_Size, FLT_MAX, 0.f, p_Text.c_str() + i, p_Text.c_str() + std::min(p_Text.size(), i + s_Len)).x;
        i += s_Len;
        ++s_Count;
    }

    return s_Width + p_Spacing * std::max(0, s_Count - 1);
}

void SpacedText(ImDrawList* p_List, ImFont* p_Font, float p_Size, ImVec2 p_At, ImU32 p_Colour, const std::string& p_Text, float p_Spacing) {
    float s_X = p_At.x;

    for (size_t i = 0; i < p_Text.size();) {
        const int s_Len = CharLength(static_cast<unsigned char>(p_Text[i]));
        const char* s_Begin = p_Text.c_str() + i;
        const char* s_End = p_Text.c_str() + std::min(p_Text.size(), i + s_Len);
        p_List->AddText(p_Font, p_Size, ImVec2(s_X, p_At.y), p_Colour, s_Begin, s_End);
        s_X += p_Font->CalcTextSizeA(p_Size, FLT_MAX, 0.f, s_Begin, s_End).x + p_Spacing;
        i += s_Len;
    }
}

void Title(const char* p_Text, const char* p_Subtitle) {
    SpacedLine(Weight::Black, 1.6f, Upper(p_Text), Col(c_Paper), S(3.f));
    const ImVec2 s_At = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(s_At.x, s_At.y + S(2.f)), ImVec2(s_At.x + S(38.f), s_At.y + S(5.f)), Col(c_Red));
    ImGui::Dummy(ImVec2(S(38.f), S(8.f)));

    if (p_Subtitle && *p_Subtitle) {
        PushFont(Weight::Light, 1.05f);
        ImGui::PushStyleColor(ImGuiCol_Text, c_Muted);
        ImGui::TextWrapped("%s", p_Subtitle);
        ImGui::PopStyleColor();
        PopFont();
    }

    Gap(6.f);
}

void Heading(const char* p_Text) {
    Gap(7.f);
    const auto pos=ImGui::GetCursorScreenPos();
    const float h=Em()*.91f;
    const auto mid=pos.y+h*.54f;
    auto* dl=ImGui::GetWindowDrawList();
    const auto right=pos.x+ImGui::GetContentRegionAvail().x;
    dl->AddRectFilled({pos.x,mid-S(2)},{pos.x+S(13),mid+S(2)},Col(c_Red));
    ImGui::SetCursorScreenPos({pos.x+S(21),pos.y});
    PushFont(Weight::Bold,.91f);
    ImGui::TextColored(c_Paper,"%s",Upper(p_Text).c_str());
    PopFont();
    const float start=ImGui::GetItemRectMax().x+S(12);
    if (start<right) dl->AddLine({start,mid},{right,mid},Col(White(.17f)));
    Gap(2.f);
}

void Caption(const char* p_Format, ...) {
    char s_Buffer[1024];
    va_list s_Args;
    va_start(s_Args, p_Format);
    vsnprintf(s_Buffer, sizeof(s_Buffer), p_Format, s_Args);
    va_end(s_Args);
    ImGui::PushStyleColor(ImGuiCol_Text, c_Muted);
    ImGui::TextWrapped("%s", s_Buffer);
    ImGui::PopStyleColor();
}

void Body(const char* p_Format, ...) {
    char s_Buffer[1024];
    va_list s_Args;
    va_start(s_Args, p_Format);
    vsnprintf(s_Buffer, sizeof(s_Buffer), p_Format, s_Args);
    va_end(s_Args);
    ImGui::TextWrapped("%s", s_Buffer);
}

void ReleaseArt() {
    if (atlas.id && SDK()) SDK()->DestroyImGuiTexture(art,atlas);
    atlas = {};
    art.Reset();
    attempted = false;
}

float ButtonWidth(const char* label) {
    return SpacedWidth(Font(Weight::Bold),Em()*.9f,Upper(Visible(label)),S(1.2f))+S(32);
}

bool Button(const char* p_Label, Style p_Style, float p_Width, float p_Height, bool p_Enabled) {
    const std::string s_Text = Upper(Visible(p_Label));
    ImFont* s_Font = Font(Weight::Bold);
    const float normal = Em()*.9f;
    const float desired = ButtonWidth(p_Label);
    const float s_H = p_Height > 0.f ? p_Height : std::max(S(36),normal+S(10));
    const float s_W = std::max(1.f,std::min(ImGui::GetContentRegionAvail().x,
        p_Width>0 ? p_Width : p_Width<0 ? ImGui::GetContentRegionAvail().x : desired));
    const float pad=std::min(S(12),s_W*.12f);
    const float ratio = std::clamp((s_W-2*pad)/std::max(1.f,desired-S(32)),.1f,1.f);
    const float s_Size=std::min(normal*ratio,s_H*.8f);
    const float s_Spacing=S(1.2f)*ratio;
    const float s_TextW=SpacedWidth(s_Font,s_Size,s_Text,s_Spacing);

    ImGui::PushID(p_Label);
    const bool s_Clicked = ImGui::InvisibleButton("##kit", ImVec2(s_W, s_H)) && p_Enabled;
    const bool s_Hovered = p_Enabled && ImGui::IsItemHovered();
    const bool s_Held = p_Enabled && ImGui::IsItemActive();
    ImGui::PopID();

    if (s_Hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    const ImVec2 s_Min = ImGui::GetItemRectMin();
    const ImVec2 s_Max = ImGui::GetItemRectMax();
    const float s_Alpha = p_Enabled ? (s_Held ? 0.85f : 1.f) : 0.35f;
    ImDrawList* s_List = ImGui::GetWindowDrawList();
    ImU32 s_TextCol = Col(c_Paper, s_Alpha);

    switch (p_Style) {
        case Style::Primary:
            s_List->AddRectFilled(s_Min, s_Max, Col(s_Hovered ? c_Paper : c_Red, s_Alpha));
            s_TextCol = Col(s_Hovered ? c_Ink : c_Paper, s_Alpha);
            break;
        case Style::Secondary:
            s_List->AddRectFilled(s_Min, s_Max, Col(s_Hovered ? c_Paper : White(0.06f), s_Alpha));
            if (!s_Hovered)
                s_List->AddRect(s_Min, s_Max, Col(White(0.32f), s_Alpha));
            s_TextCol = Col(s_Hovered ? c_Ink : c_Paper, s_Alpha);
            break;
        case Style::Ghost:
            s_TextCol = Col(s_Hovered ? c_Paper : c_Muted, s_Alpha);
            if (s_Hovered)
                s_List->AddLine(ImVec2(s_Min.x + pad, s_Max.y - S(7.f)), ImVec2(s_Max.x - pad, s_Max.y - S(7.f)), Col(c_Red));
            break;
        case Style::Danger:
            s_List->AddRectFilled(s_Min, s_Max, Col(s_Hovered ? c_Red : White(0.03f), s_Alpha));
            s_List->AddRect(s_Min, s_Max, Col(c_Red, s_Alpha));
            break;
    }

    const float s_X = s_Min.x + (s_W - s_TextW) * 0.5f;
    s_List->PushClipRect(s_Min,s_Max,true);
    SpacedText(s_List, s_Font, s_Size, ImVec2(s_X, s_Min.y + (s_H - s_Size) * 0.5f), s_TextCol, s_Text, s_Spacing);
    s_List->PopClipRect();
    return s_Clicked;
}

// Both tiles reserve the taller caption. The symbol stays entirely inside the image band.
static float Band(float w) { return std::clamp(w*.28f,S(70),S(120)); }
float TileHeight(float width, const char* line) {
    const float em=Em();
    const auto caption=Font(Weight::Regular)->CalcTextSizeA(.84f*em, FLT_MAX, std::max(1.f,width-S(32)),line);
    return std::ceil(Band(width)+S(32)+em*1.5f+caption.y);
}

// A shared 24-unit grid. Open a channel (+), or step through it (arrow).
static void SessionMark(ImDrawList* dl, ImVec2 center, float unit, bool host, ImU32 col) {
    auto pt=[&](float x,float y){return ImVec2(center.x+x*unit,center.y+y*unit);};
    auto stroke=[&](float x,float y,float u,float v){dl->AddLine(pt(x,y),pt(u,v),col,unit*1.65f);};
    if (host) {
        dl->AddCircle(center,unit*9.5f,col,40,unit*1.6f);
        stroke(-5,0,5,0); stroke(0,-5,0,5);
    } else {
        const ImVec2 gate[]={pt(-2,-9),pt(9,-9),pt(9,9),pt(-2,9)};
        const ImVec2 arrow[]={pt(-2,-5),pt(3,0),pt(-2,5)};
        dl->AddPolyline(gate,4,col,0,unit*1.6f);
        dl->AddPolyline(arrow,3,col,0,unit*1.6f);
        stroke(-11,0,2,0);
    }
}

bool Tile(const char* id, const char*, const char* title, const char* line, ImVec2 size, bool host, bool enabled) {
    LoadArt();
    ImGui::PushID(id);
    const bool clicked=ImGui::InvisibleButton("##tile",size) && enabled;
    const bool hover=enabled && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
    ImGui::PopID();
    if (hover) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    auto dl=ImGui::GetWindowDrawList();
    const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
    const float band=Band(size.x), split=a.y+band, pad=S(16), em=Em();
    const float alpha=enabled?1.f:.45f;
    dl->PushClipRect(a,b,true);
    dl->AddRectFilled(a,b,Col(host?c_Paper:c_Ink));
    if (atlas.id) {
        // A thin gutter around the seam keeps the opposite panel out of the sampler.
        const float aspect=size.x/band, dx=std::min(.5f,aspect/6.f), dy=std::min(.246f,.75f/aspect);
        const float v=host?.25f:.75f;
        dl->AddImage(atlas.id,a,{b.x,split},{.5f-dx,v-dy},{.5f+dx,v+dy},Col(c_Paper,alpha*.85f));
    }
    const ImU32 mark=Col(host?c_Ink:c_Paper,alpha);
    SessionMark(dl,{a.x+band*.50f,a.y+band*.50f},band/55.f,host,mark);
    const auto number=host?"01":"02";
    dl->AddText(Font(Weight::Bold),.67f*em,{b.x-pad-1.05f*em,a.y+S(10)},mark,number);
    const ImVec4 panel=hover?c_Red:host?c_Paper:ImVec4(.112f,.125f,.143f,1);
    const ImVec4 ink=hover||!host?c_Paper:c_Ink;
    dl->AddRectFilled({a.x,split},b,Col(panel));
    dl->AddRectFilled({a.x,split},{a.x+S(4),b.y},Col(hover?c_Paper:c_Red));
    const float y=split+S(12);
    SpacedText(dl,Font(Weight::Black),em*1.14f,{a.x+pad,y},Col(ink,alpha),Upper(title),S(1.6f));
    dl->AddText(Font(Weight::Regular),em*.84f,{a.x+pad,y+em*1.5f},Col(ink,.83f*alpha),line,nullptr,size.x-2*pad);
    dl->PopClipRect();
    return clicked;
}

bool NavItem(const char* p_Icon, const char* p_Label, bool p_Selected, int p_Badge) {
    const float s_W = ImGui::GetContentRegionAvail().x;
    const float s_H = S(42.f);
    ImGui::PushID(p_Label);
    const bool s_Clicked = ImGui::InvisibleButton("##nav", ImVec2(s_W, s_H));
    const bool s_Hovered = ImGui::IsItemHovered();
    ImGui::PopID();

    if (s_Hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    const ImVec2 s_Min = ImGui::GetItemRectMin();
    const ImVec2 s_Max = ImGui::GetItemRectMax();
    ImDrawList* s_List = ImGui::GetWindowDrawList();

    if (p_Selected) {
        s_List->AddRectFilled(s_Min,s_Max,Col(c_Paper));
        s_List->AddRectFilled(s_Min,{s_Min.x+S(5),s_Max.y},Col(c_Red));
    } else if (s_Hovered) s_List->AddRectFilled(s_Min,s_Max,Col(c_Red));

    const ImU32 s_Ink = Col(p_Selected ? c_Ink : s_Hovered ? c_Paper : c_Muted);
    const float s_Base = Em();
    s_List->AddText(Font(Weight::Regular), s_Base * 1.0f, ImVec2(s_Min.x + S(16.f), s_Min.y + (s_H - s_Base) * 0.5f - S(3.f)), s_Ink, p_Icon);
    const auto caption=Upper(p_Label);
    auto font=Font(Weight::Bold);
    const float space=s_W-S(p_Badge>0 ? 88.f:60.f);
    const float fit=std::clamp(space/std::max(1.f,SpacedWidth(font,s_Base*.8f,caption,S(1.5f))),.25f,1.f);
    SpacedText(s_List,font,s_Base*.8f*fit,{s_Min.x+S(50),s_Min.y+(s_H-s_Base*.8f*fit)*.5f},s_Ink,caption,S(1.5f)*fit);

    if (p_Badge > 0) {
        const std::string s_Count = p_Badge > 99 ? "99+" : std::to_string(p_Badge);
        const float s_R = S(9.f);
        const ImVec2 s_C(s_Max.x - S(16.f), (s_Min.y + s_Max.y) * 0.5f);
        s_List->AddCircleFilled(s_C, s_R, Col(c_Red));
        const ImVec2 s_Ext = Font(Weight::Bold)->CalcTextSizeA(s_Base * 0.72f, FLT_MAX, 0.f, s_Count.c_str());
        s_List->AddText(Font(Weight::Bold), s_Base * 0.72f, ImVec2(s_C.x - s_Ext.x * 0.5f, s_C.y - s_Ext.y * 0.5f), Col(c_Paper), s_Count.c_str());
    }

    return s_Clicked;
}

void Pill(const char* p_Text, const ImVec4& p_Colour) {
    const std::string s_Text = Upper(p_Text);
    ImFont* s_Font = Font(Weight::Bold);
    const float s_Size = Em() * 0.72f;
    const float s_W = SpacedWidth(s_Font, s_Size, s_Text, S(1.f)) + S(14.f);
    const float s_H = s_Size + S(8.f);
    const ImVec2 s_At = ImGui::GetCursorScreenPos();
    const float s_Y = s_At.y + (ImGui::GetTextLineHeight() - s_H) * 0.5f + S(1.f);
    ImDrawList* s_List = ImGui::GetWindowDrawList();
    s_List->AddRectFilled(ImVec2(s_At.x, s_Y), ImVec2(s_At.x + s_W, s_Y + s_H), Col(ImVec4(p_Colour.x, p_Colour.y, p_Colour.z, 0.16f)));
    s_List->AddRectFilled(ImVec2(s_At.x, s_Y), ImVec2(s_At.x + S(2.f), s_Y + s_H), Col(p_Colour));
    SpacedText(s_List, s_Font, s_Size, ImVec2(s_At.x + S(8.f), s_Y + S(4.f)), Col(p_Colour), s_Text, S(1.f));
    ImGui::Dummy(ImVec2(s_W, ImGui::GetTextLineHeight()));
}

void Dot(const ImVec4& p_Colour, float p_Radius) {
    const ImVec2 s_At = ImGui::GetCursorScreenPos();
    const float s_H = ImGui::GetTextLineHeight();
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(s_At.x + S(p_Radius), s_At.y + s_H * 0.5f), S(p_Radius), Col(p_Colour));
    ImGui::Dummy(ImVec2(S(p_Radius * 2.f), s_H));
}

void KeyCap(const char* p_Key) {
    const std::string s_Text = Upper(p_Key);
    ImFont* s_Font = Font(Weight::Medium);
    const float s_Size = Em() * 0.8f;
    const ImVec2 s_Ext = s_Font->CalcTextSizeA(s_Size, FLT_MAX, 0.f, s_Text.c_str());
    const float s_W = std::max(s_Ext.x + S(12.f), S(22.f));
    const float s_H = s_Size + S(8.f);
    const ImVec2 s_At = ImGui::GetCursorScreenPos();
    const float s_Y = s_At.y + (ImGui::GetTextLineHeight() - s_H) * 0.5f + S(1.f);
    ImDrawList* s_List = ImGui::GetWindowDrawList();
    s_List->AddRectFilled(ImVec2(s_At.x, s_Y), ImVec2(s_At.x + s_W, s_Y + s_H), Col(White(0.08f)));
    s_List->AddRect(ImVec2(s_At.x, s_Y), ImVec2(s_At.x + s_W, s_Y + s_H), Col(White(0.35f)));
    s_List->AddLine(ImVec2(s_At.x + S(1.f), s_Y + s_H), ImVec2(s_At.x + s_W - S(1.f), s_Y + s_H), Col(White(0.55f)), S(2.f));
    s_List->AddText(s_Font, s_Size, ImVec2(s_At.x + (s_W - s_Ext.x) * 0.5f, s_Y + S(4.f)), Col(c_Paper), s_Text.c_str());
    ImGui::Dummy(ImVec2(s_W, ImGui::GetTextLineHeight()));
}

void BeginCard(const char* p_Id, const ImVec4& p_Accent, float p_Height) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.155f,.172f,.20f,.93f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(16.f), S(12.f)));
    ImGui::BeginChild(p_Id, ImVec2(0.f, p_Height), (p_Height > 0.f ? ImGuiChildFlags_None : ImGuiChildFlags_AutoResizeY) | ImGuiChildFlags_AlwaysUseWindowPadding,
        ImGuiWindowFlags_NoScrollbar);
    const ImVec2 s_Pos = ImGui::GetWindowPos();
    ImGui::GetWindowDrawList()->AddRectFilled(s_Pos, ImVec2(s_Pos.x+S(36),s_Pos.y+S(3)), Col(p_Accent));
}

void EndCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void Gap(float p_Pixels) { ImGui::Dummy(ImVec2(0.f, S(p_Pixels))); }

void Rule() {
    const ImVec2 s_At = ImGui::GetCursorScreenPos();
    const float s_Width = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(s_At, ImVec2(s_At.x + s_Width, s_At.y), Col(White(0.10f)));
    ImGui::Dummy(ImVec2(s_Width, S(6.f)));
}
}
