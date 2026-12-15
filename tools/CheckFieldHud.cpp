// Standalone Windows check linked against the SDK's own ImGui build.
// Optional argument: write the actual draw geometry as a 32-bit test bitmap.
#include <Windows.h>
#include "../plugin/Src/Briefing.h"
#include "../plugin/Src/TeamLinkHud.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <string_view>
using namespace coop::field;

static void Require(bool good,const char* why) {
    if (!good) { std::fprintf(stderr,"FAIL %s\n",why); std::exit(1); }
}
static void CheckMap() {
    // Includes a connected ECHO/real peer in the frontend and a non-hub
    // stock menu while the mission simulation keeps running.
    constexpr HudFrame gameplay{9,7};
    for (unsigned state=0; state<128; ++state)
        Require(gameplay.Visible(state&32?13:9,state&64?8:7,state&1,state&2,state&4,state&8,state&16)
                ==(state==5),"only current gameplay owns the HUD");
    Require(!HudFrame{}.Visible(0,0,true,false,true,false,false),"no initial frame");
    Require(!gameplay.Visible(13,7,true,false,true,false,false),"old scene with same surface");
    Require(!gameplay.Visible(9,8,true,false,true,false,false),"menu before pause notification");
    Require(HudFrame{9,8}.Visible(9,8,true,false,true,false,false),"rejected menu returns to gameplay");
    Require(HudFrame{13,8}.Visible(13,8,true,false,true,false,false),"new mission after menu");
    Trace trace;
    for (int i=0;i<2400;++i) trace.Update(1,{i*.02f,0},0,i/60.);
    Require(trace.count>29 && trace.count<=Trace::limit,"bounded rolling trace");
    Require(trace.At(trace.count-1).time-trace.At(0).time<=Trace::life,"trail expiry");
    trace.Update(2,{48,0},0,40);
    Require(trace.count==1,"new visit");
    trace.Update(2,{48,1},0,40.5);
    trace.Update(2,{48,2},3,40.7);
    Require(trace.count==1,"floor switch");
    trace.Update(2,{48,3},3,41.);
    trace.Update(2,{48,32},3,41.5);
    Require(trace.count==1,"warp");
    trace.Update(2,{48,33},3,41.8);
    trace.Update(2,{48,34},3,48);
    Require(trace.count==1,"missing feed");
    trace.Update(2,{NAN,0},0,49);
    Require(trace.count==0,"invalid coordinate");
    Projection map{{2,3},{1,0},{0,-1},100,60,30};
    auto p=map.Project({5,1});
    Require(p.x==4 && p.y==-6,"rotated map");
    p=map.Pin({-300,300},10);
    Require(std::abs(p.x+50)<.001f && std::abs(p.y-50)<.001f,"corner bearing");
    Placements slots{{0,0,500,500}};
    slots.Reserve({0,0,500,500});
    Require(!slots.Take({50,60,120,21},3).w,"fully occupied");
    std::puts("PASS rolling history, expiry, visit, floor, warp, feed, invalid position, rotation, bearing, occupied screen");
}

static void CheckLayout(ImFont* bold,ImFont* body) {
    int count=0;
    for (const ImVec2 size:{ImVec2{1280,720},ImVec2{1920,1080},ImVec2{2560,1440},ImVec2{3440,1440},ImVec2{3840,2160}})
    for (float scale:{.75f,1.f,1.75f}) for (int corner=0;corner<4;corner++) for (bool ru:{false,true}) {
        auto& io=ImGui::GetIO();
        io.DisplaySize=size;
        ImGui::NewFrame();
        const float k=std::clamp(std::min(size.x/1440,size.y/900),.75f,2.4f)*scale;
        Canvas c{ImGui::GetBackgroundDrawList(),bold,body,k,{0,0,size.x,size.y}};
        const float pad=std::min(size.x*.023f,31*k);
        const Box safe{pad,size.y*.07f,size.x-2*pad,size.y*.82f};
        const bool bottom=corner>=2,left=corner%2;
        Placements boxes{safe};
        Identity id{ru?"Невероятно длинный псевдоним напарника":"A very long partner name which must be clipped",
                    ru?"155 м":"500 ft","02",ru?"Выше на 4 м  /  Чужая территория":"Trespassing",ru?"ВНИМАНИЕ":"DANGER",amber,.71f,true};
        auto panel=c.Status(safe,left,bottom,id,"01:21   /   22 ms",{{id.detail},{id.signal}},.5f,
            {Rank::Recorded,"TEAM RATING",ru?"Есть запись с камеры":"Evidence recorded",{}});
        const auto report=c.Debrief("MISSION COMPLETE","01:21",{Rank::Lost,"TEAM RATING","Silent Assassin lost","Body found"},
            "You",corner==0?"":id.name,{});
        Require(report.Bottom()<=size.y && report.Right()<=size.x,"debrief bounds");
        boxes.Reserve(panel);
        for (int i=0;i<Count;++i) {
            Anchor anchor;
            Require(!anchor.Set(),"default layout");
            anchor.Move(safe,{safe.x+(i-1)*safe.w*.3f,safe.y+(4-i)*safe.h*.3f,panel.w,panel.h});
            const auto placed=anchor.Place(safe,panel);
            Require(anchor.Set() && placed.x>=safe.x && placed.y>=safe.y &&
                placed.Right()<=safe.Right()+.1f && placed.Bottom()<=safe.Bottom()+.1f,"custom HUD anchor");
        }
        for (auto ratio:{.6f,1.f,2.f}) {
            auto mini=c;
            auto map=mini.MapFrame(safe,bottom?panel.y:panel.Bottom(),left,bottom,ratio);
            Require(map.w>0 && map.h>0,"visible frame");
            if (ratio==1.f && scale==1.f)
                Require(std::abs(panel.w-map.w)<.25f && std::abs(panel.x-map.x)<.25f,"default radar follows team panel");
            map.h+=20*mini.s;
            Require(!map.Overlaps(panel) && map.y>=safe.y-.1f && map.Bottom()<=safe.Bottom()+.1f,"map separation");
            if (ratio==1.f) boxes.Reserve(map);
        }
        const ImVec2 center{size.x*.5f,size.y*.56f};
        auto tag=c.Tag(boxes,center,id,1,false);
        Require(tag.w>0 && tag.w<=size.x*.43f+.1f,"tag width");
        auto pin=boxes.Take(tag,4*k);
        Require(pin.w>0 && !pin.Overlaps(tag),"colliding label");
        for (auto t:{ImVec2{-size.x,0},ImVec2{size.x*2,size.y*2}}) c.Edge(boxes,t,id.name,white);
        Require(boxes.count==6,"edge placement");
        for (int i=0;i<boxes.count;i++) {
            auto b=boxes.used[i];
            Require(b.x>=safe.x-.1f && b.y>=safe.y-.1f && b.Right()<=safe.Right()+.1f && b.Bottom()<=safe.Bottom()+.1f,"bounds");
            for(int j=0;j<i;j++) Require(!b.Overlaps(boxes.used[j]),"reserved overlap");
        }
        ImGui::Render();
        Require(ImGui::GetDrawData()->TotalVtxCount>100,"missing geometry");
        ++count;
    }
    std::printf("PASS %d layouts, 5 viewports, 3 HUD scales, 4 corners, EN/RU, 3 map sizes each, bounds and collisions\n",count);
}

// Minimal software renderer for the single alpha atlas used by the test. No game,
// device, screen capture, session, network or third-party bitmap is needed.
static void Bitmap(const char* dest,const unsigned char* atlas,int aw,int ah) {
    auto* data=ImGui::GetDrawData();
    const int w=int(data->DisplaySize.x),h=int(data->DisplaySize.y);
    std::vector<uint32_t> px(w*h,0xff141922);
    const auto cross=[](ImVec2 a,ImVec2 b,ImVec2 p){return (b.x-a.x)*(p.y-a.y)-(b.y-a.y)*(p.x-a.x);};
    for (auto* l:data->CmdLists) for (auto& draw:l->CmdBuffer) {
        const auto clip=draw.ClipRect;
        const auto at=[&](unsigned j){return l->VtxBuffer[draw.VtxOffset+l->IdxBuffer[draw.IdxOffset+j]];};
        for (unsigned j=0;j+2<draw.ElemCount;j+=3) {
            const auto a=at(j),b=at(j+1),c=at(j+2);
            const auto area=cross(a.pos,b.pos,c.pos);
            if(std::abs(area)<1.e-6f) continue;
            const int x0=std::max({0,int(clip.x),int(std::min({a.pos.x,b.pos.x,c.pos.x}))});
            const int y0=std::max({0,int(clip.y),int(std::min({a.pos.y,b.pos.y,c.pos.y}))});
            const int x1=std::min({w,int(clip.z),int(std::ceil(std::max({a.pos.x,b.pos.x,c.pos.x})))});
            const int y1=std::min({h,int(clip.w),int(std::ceil(std::max({a.pos.y,b.pos.y,c.pos.y})))});
            for(int y=y0;y<y1;++y) for(int x=x0;x<x1;++x) {
                const ImVec2 p{x+.5f,y+.5f};
                const float i=cross(b.pos,c.pos,p)/area,k=cross(c.pos,a.pos,p)/area,t=cross(a.pos,b.pos,p)/area;
                if(i<0 || k<0 || t<0) continue;
                auto channel=[&](int bit){return i*((a.col>>bit)&255)+k*((b.col>>bit)&255)+t*((c.col>>bit)&255);};
                const float u=aw*(i*a.uv.x+k*b.uv.x+t*c.uv.x)-.5f;
                const float v=ah*(i*a.uv.y+k*b.uv.y+t*c.uv.y)-.5f;
                const int x0a=int(std::floor(u)),y0a=int(std::floor(v));
                auto mask=[&](int xx,int yy) {
                    return float(atlas[4*(std::clamp(yy,0,ah-1)*aw+std::clamp(xx,0,aw-1))+3]);
                };
                auto row=[&](int yy){return std::lerp(mask(x0a,yy),mask(x0a+1,yy),u-x0a);};
                const auto weight=std::lerp(row(y0a),row(y0a+1),v-y0a);
                const float alpha=std::clamp(channel(24)*weight/65025.f,0.f,1.f);
                auto& d=px[y*w+x];
                for(int bit:{0,8,16}) {
                    const auto value=unsigned(.5f+channel(16-bit)*alpha+((d>>bit)&255)*(1-alpha));
                    d=(d&~(255u<<bit))|(value<<bit);
                }
            }
        }
    }
    BITMAPINFOHEADER info{};
    info.biSize=sizeof(info);info.biWidth=w;info.biHeight=-h;
    info.biPlanes=1;info.biBitCount=32;
    BITMAPFILEHEADER file{};
    file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(info);file.bfSize=file.bfOffBits+w*h*4;
    std::ofstream out(dest,std::ios::binary);
    out.write(reinterpret_cast<char*>(&file),sizeof(file));
    out.write(reinterpret_cast<char*>(&info),sizeof(info));
    out.write(reinterpret_cast<char*>(px.data()),w*h*4);
    Require(bool(out),"preview output");
}

static void Preview(ImFont* bold,ImFont* body) {
    auto& io=ImGui::GetIO();
    io.DisplaySize={1240,670};
    ImGui::NewFrame();
    Canvas c{ImGui::GetBackgroundDrawList(),bold,body,1.30f,{0,0,1240,670}};
    const auto a=IM_COL32(23,28,34,255), b=IM_COL32(55,65,75,255);
    c.dl->AddRectFilledMultiColor({0,0},{1240,670},a,b,b,a);
    c.Fill({0,0,1240,87},ink);
    c.Fill({44,21,45,45},red);
    c.Emblem(66,43,19,white);
    c.Text({104,18,650,47},"WORLD OF COOPERATION",23,white);
    c.Text({855,19,341,47},"BUILD 29    /    REV 88",15,mist,true,1);
    c.Rule(44,349,812,349,Alpha(white,.16f));
    c.Rule(855,133,855,574,Alpha(white,.16f));
    auto section=[&](float x,float y,const char* label) {
        c.Fill({x,y+12,17,4},red);
        c.Text({x+29,y,305,28},label,13,mist);
    };
    section(44,128,"НАПАРНИК");
    section(445,128,"ЗА КРАЕМ ЭКРАНА");
    section(44,387,"ПОМОЩЬ");
    section(445,375,"СИГНАЛЫ");
    section(901,128,"ГРУППА");
    const auto team=IM_COL32(110,199,255,255);
    Identity id{"SilverFox","18 м","02","+4 м   /   84%","",team,.84f};
    Placements slots{{42,180,359,165}};
    c.Tag(slots,{204,299},id,1,false);
    Placements edge{{426,160,397,185}};
    c.Edge(edge,{1830,252},"SilverFox   18 м",team);
    auto help=c.AidSize("ПОМОЧЬ НАПАРНИКУ","Удерживайте H   /   1,3 м   /   1:42");
    c.Aid({44,462,help.x,help.y},"ПОМОЧЬ НАПАРНИКУ","Удерживайте H   /   1,3 м   /   1:42","H",.48f,.85f);
    Woc::english=false;
    wocui::LinkPanel(c,{445,413,368,189},coop::team::Choice::Hold,false,"F6");
    Woc::english=true;
    const Box right{901,190,295,390};
    const auto panel=c.Status(right,true,false,id,"08:41     /     23 мс",{{"В маскировке",mist}},.68f,
        {Rank::Clean,"ОБЩИЙ РЕЙТИНГ","Бесшумный убийца",{}});
    auto mapCanvas=c;
    const auto frame=mapCanvas.MapFrame({901,190,750,390},panel.Bottom(),true,false,1.f);
    Canvas::Map map{frame,{{0,0},{0,1},{1,0},frame.w/2,frame.h/2,25}};
    mapCanvas.MapBase(map,.64f,"12,5 м");
    Trace local,peer;
    for (int i=0;i<30;++i) {
        float t=1-i/29.f;
        local.Update(7,{-std::max(0.f,t-.25f)*22,-17*t},0,i*.20);
        peer.Update(7,{13-26*t,12+5*std::sin(5*t)},4,i*.20);
    }
    mapCanvas.Path(map,local,white,5.8);
    mapCanvas.Path(map,peer,team,5.8);
    mapCanvas.Mark(map.Pixel(map.proj.Project({-21,8})),2,IM_COL32(255,66,79,255),5);
    mapCanvas.Mark(map.Pixel(map.proj.Project({19,-12})),1,amber,6);
    mapCanvas.Partner(map,{13,12},4,team);
    mapCanvas.Local(map);
    c.Rule(44,604,1196,604,Alpha(white,.2f));
    c.Text({44,618,900,31},"Предпросмотр интерфейса   /   Пример данных",13,mist,false);
    ImGui::Render();
}

static void Results(ImFont* bold,ImFont* body) {
    auto& io=ImGui::GetIO();
    io.DisplaySize={1080,554};
    ImGui::NewFrame();
    Canvas c{ImGui::GetBackgroundDrawList(),bold,body,1.14f,{0,52,674,485}};
    const auto a=IM_COL32(23,28,34,255), b=IM_COL32(55,65,75,255);
    c.dl->AddRectFilledMultiColor({0,0},{1080,554},a,b,b,a);
    c.Fill({0,0,1080,64},ink);
    c.Fill({28,13,38,38},red);
    c.Emblem(47,32,16,white);
    c.Text({84,10,616,43},"WORLD OF COOPERATION",21,white);
    c.Text({765,10,282,43},"BUILD 29   /   REV 88",15,mist,true,1);
    c.Debrief("ЗАДАНИЕ ВЫПОЛНЕНО","08:41",{Rank::Clean,"ОБЩИЙ РЕЙТИНГ","Бесшумный убийца",{}},
        "Вы","SilverFox",{{{"Цели",1,1},{"Посторонние",0,0},{"Оглушения",2,3},{"Вас заметили",0,0},{"Найдено тел",0,0},{"Испытания",3,1}}});
    c.Fill({701,116,18,4},red);
    c.Text({731,103,325,30},"РЕЙТИНГ ВО ВРЕМЯ ЗАДАНИЯ",14,mist);
    c.s=1.36f;
    float y=162;
    for (auto grade:{Rating{Rank::Clean,"ОБЩИЙ РЕЙТИНГ","Бесшумный убийца",{}},
                    Rating{Rank::Recorded,"ОБЩИЙ РЕЙТИНГ","Есть запись с камеры",{}},
                    Rating{Rank::Lost,"ОБЩИЙ РЕЙТИНГ","Убит посторонний",{}},
                    Rating{Rank::Pending,"ОЦЕНКА КОМАНДЫ","Нет данных напарника",{}}}) {
        c.RatingStrip({701,y,342,39*c.s},grade,true);
        y+=75;
    }
    c.s=1.f;
    c.Text({23,509,900,29},"Предпросмотр интерфейса   /   Пример данных",15,mist,false);
    ImGui::Render();
}

static void CheckBriefing(ImFont* bold,ImFont* body,float width,bool active) {
    auto& io=ImGui::GetIO();
    io.DisplaySize={width,665};
    ImGui::NewFrame();
    Briefing c{Canvas{ImGui::GetBackgroundDrawList(),bold,body,1.f,{0,0,width,665}}};
    const auto w=width-64;
    c.s=std::min(1.f,w/650);
    c.Fill({0,0,width,665},IM_COL32(23,26,32,255));
    c.Fill({32,22,44,44},red);
    c.Emblem(54,44,19,white);
    c.Text({90,22,w-190,44},"WORLD OF COOPERATION",22,white);
    c.Text({width-265,22,233,44},"BUILD 29   /   REV 88",15,mist,true,1);
    auto grade=active?Rating{Rank::Clean,"TEAM ESTIMATE","Silent Assassin",{}}:
        Rating{Rank::Pending,"TEAM ESTIMATE","No active mission",{}};
    const auto extent=c.Progress(32,85,w,grade,{"01","You","HOST",active,false},
        {"02",active?"SilverFox":"Partner","GUEST",active,true},
        {{{"Targets",1,1},{"Other kills",0,0},{"Knocked out",2,3},{"Spotted",0,0},
          {"Bodies found",0,0},{"Caught on camera",0,1},{"Challenges",2,1}}});
    Require(extent<=435 && extent>250,"progress height");
    c.Info({32,526,w*.24f,59},"Connection","Direct");
    c.Info({32+w*.25f,526,w*.24f,59},"Ping","23 ms",Briefing::aqua);
    c.Info({32+w*.5f,526,w*.24f,59},"Packet loss","0.0%");
    c.Info({32+w*.75f,526,w*.25f,59},"Jitter","2 ms");
    c.Text({32,598,w,46},"INTERFACE PREVIEW    /    SAMPLE DATA",15,mist);
    if (!active) {
        ImGui::SetNextWindowPos({0,0});
        ImGui::SetNextWindowSize({width,320});
        ImGui::Begin("##briefing-test");
        c.dl=ImGui::GetWindowDrawList();
        bool v=true;
        c.Action(0,"Interface",200,42,true,true);
        c.Toggle("Hide player names",&v);
        c.Action(1,"Ready",200,42);
        ImGui::End();
    }
    ImGui::Render();
    Require(ImGui::GetDrawData()->TotalVtxCount>500,"briefing geometry");
}

int main(int argc,char** argv) {
    CheckMap();
    ImGui::CreateContext();
    auto& io=ImGui::GetIO();
    io.IniFilename=nullptr;
    auto* body=io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf",20,nullptr,io.Fonts->GetGlyphRangesCyrillic());
    auto* bold=io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeuib.ttf",22,nullptr,io.Fonts->GetGlyphRangesCyrillic());
    Require(bold && body,"test fonts");
    unsigned char* pixels=nullptr;
    int w=0,h=0;
    io.Fonts->GetTexDataAsRGBA32(&pixels,&w,&h);
    CheckLayout(bold,body);
    Preview(bold,body);
    if (argc>1) Bitmap(argv[1],pixels,w,h);
    if (argc>2) { Results(bold,body); Bitmap(argv[2],pixels,w,h); }
    CheckBriefing(bold,body,554,false);
    CheckBriefing(bold,body,900,true);
    if (argc>3) Bitmap(argv[3],pixels,w,h);
    for (float scale:{.75f,1.f,1.75f}) for (float height:{540.f,720.f,1080.f,1440.f})
        for(float x:{0.f,.5f,1.f}) for(float y:{0.f,.5f,1.f}) {
            const Box safe{25,25,height*1.6f,height};
            auto box=wocui::TabletBox(safe,scale,{x,y});
            Require(box.x>=safe.x && box.y>=safe.y && box.Right()<=safe.Right()+.1f &&
                box.Bottom()<=safe.Bottom()+.1f && std::abs(box.h/box.w-wocui::LinkRatio)<.001f,"tablet bounds");
        }
    using coop::team::Choice;
    int index=0;
    for (auto selection:{Choice::Hold,Choice::Danger,Choice::Assist,Choice::Confirm,Choice::Selecting}) {
        Woc::english=argc>9 && std::string_view(argv[9])=="en";
        io.DisplaySize={1080,586};
        ImGui::NewFrame();
        Canvas c{ImGui::GetBackgroundDrawList(),bold,body,1.f,{0,0,1080,586}};
        const auto a=IM_COL32(38,51,63,255),d=IM_COL32(18,23,29,255);
        c.dl->AddRectFilledMultiColor({0,0},{1080,586},a,d,d,a);
        wocui::LinkPanel(c,{20,27,1040,532},selection,selection==Choice::Confirm,index==4?"Ctrl + F6":"F6");
        ImGui::Render();
        Require(ImGui::GetDrawData()->TotalVtxCount>200,"tablet rendered");
        if (argc>4+index) Bitmap(argv[4+index],pixels,w,h);
        ++index;
    }
    std::puts("PASS 108 tablet placements and all 5 visible states");
    std::puts("PASS SDK draw list, mock partner, map, edge, aid, settings, progress, session and hold-to-signal selector");
    ImGui::DestroyContext();
}
