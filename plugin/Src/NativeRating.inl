// Read each game's own SilentAssassinOptionController. Only its HUD view
// receives the union. Neither controller is modified, and no achievement or
// network events are manufactured. All callbacks run on the game thread.
namespace {
bool RatingRead(uintptr_t address,void* out,size_t bytes) {
    SIZE_T read=0;
    return address>=65536 && ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(address),out,bytes,&read) && read==bytes;
}
template<class T> bool RatingRead(uintptr_t address,T& out) {
    return RatingRead(address,&out,sizeof(out));
}
uintptr_t RatingLayout() {
    // Local 3.300.0 layout. Check both the controller's decisions and its
    // display entry point. Do not call into a different game's UI layout.
    static const auto checked=[]() -> uintptr_t {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        IMAGE_DOS_HEADER dos{}; IMAGE_NT_HEADERS64 nt{};
        if (!RatingRead(base,dos) || dos.e_magic!=IMAGE_DOS_SIGNATURE || dos.e_lfanew<0 ||
            !RatingRead(base+dos.e_lfanew,nt) || nt.Signature!=IMAGE_NT_SIGNATURE ||
            nt.FileHeader.TimeDateStamp!=0x6af7385e || nt.OptionalHeader.SizeOfImage!=0x4a44000) return 0;
        constexpr uint8_t call[]={0x80,0x7b,0x42,0,0x75,0x0a,0x80,0x7b,0x41,0,0x74,4,0x32,0xc0,0xeb,2,
            0xb0,1,0x48,0x8b,0x4b,0x28,0x4c,0x8d,0x4b,0x40,0x4c,0x8d,0x44,0x24,0x40,0x88,0x44,
            0x24,0x40,0x48,0x8b,0x89,0x18,2,0,0,0xe8,0x20,7,0,0};
        constexpr uint8_t ready[]={0x0f,0xb6,0x81,0xf0,1,0,0,0xd0,0xe8,0x24,1,0xc3};
        constexpr uint8_t render[]={0x41,0x0f,0xb6,0,0x48,0x8d,0x15,0xd4,0x0a,0x34,1};
        uint8_t entry[sizeof(render)]{};
        if (!RatingRead(base+0xb7e431,entry) || std::memcmp(entry,render,sizeof(entry))) return 0;
        constexpr char method[]="onSAStatusChanged";
        uint8_t a[sizeof(call)]{},c[sizeof(ready)]{}; char text[sizeof(method)]{};
        uintptr_t fn=0;
        if (!RatingRead(base+0xb7dcc1,a) || std::memcmp(a,call,sizeof(a)) ||
            !RatingRead(base+0x1f97258+40,fn) || fn!=base+0x14320b0 ||
            !RatingRead(fn,c) || std::memcmp(c,ready,sizeof(c)) ||
            !RatingRead(base+0x1ebef10,text) || std::memcmp(text,method,sizeof(text))) return 0;
        return base;
    }();
    return checked;
}
struct RatingSample {
    uintptr_t view=0;
    uint8_t bits=0;
};
RatingSample SampleRating(uintptr_t controller) {
    const auto base=RatingLayout();
    if (!base || !controller) return {};
    struct Controller {
        uintptr_t vtable; uint8_t pad[32]; uintptr_t control;
        uint8_t pad2[16]; uint8_t recorded,matched,failed;
    } c{};
    static_assert(offsetof(Controller,recorded)==0x40 && offsetof(Controller,control)==0x28);
    if (!RatingRead(controller,c) || c.vtable!=base+0x1ebef88 ||
        c.recorded>1 || c.matched>1 || c.failed>1) return {};
    RatingSample s;
    s.bits=uint8_t(coop::RatingKnown | ((c.failed || !c.matched) ? coop::RatingLost : 0) |
                   (c.recorded ? coop::RatingRecorded : 0));
    // With the HUD turned off, the rules are still valid but there may be no view.
    uintptr_t vt=0,iface=0,view=0,dispatch=0,object=0; uint8_t ready=0;
    if (c.control && RatingRead(c.control,vt) && vt==base+0x1f96dc8 &&
        RatingRead(c.control+0x60,iface) && iface==base+0x1f97258 &&
        RatingRead(c.control+0x250,ready) && (ready&2) &&
        RatingRead(c.control+0x218,view) && view && RatingRead(view+0x10,dispatch) && dispatch &&
        RatingRead(view+0x20,object) && object)
        s.view=view;
    return s;
}

}

uint8_t SdkWorld::ReadNativeRating() {
    if (!m_InScene || !m_DoorsFound || !Globals::ApplicationEngineWin32 ||
        !*Globals::ApplicationEngineWin32 || !(*Globals::ApplicationEngineWin32)->m_bSceneLoaded) return 0;
    const auto sample=SampleRating(m_RatingController);
    if (!m_RatingLogged && (sample.bits || m_Now-m_SceneReadyAt>6.)) {
        CoopLog::Fmt(coop::LogLevel::Info,"rating","native SA: layout=%d controller=%d view=%d",
            RatingLayout()!=0,sample.bits!=0,sample.view!=0);
        m_RatingLogged=true;
    }
    return sample.bits;
}

void SdkWorld::DisplayNativeRating(uint8_t /*local*/,uint8_t peer) {
    if (!m_RatingController || !m_InScene || !m_DoorsFound || !Globals::ApplicationEngineWin32 ||
        !*Globals::ApplicationEngineWin32 || !(*Globals::ApplicationEngineWin32)->m_bSceneLoaded) return;
    const auto sample=SampleRating(m_RatingController);
    if (!sample.bits) return;
    const auto team=coop::TeamRating(sample.bits,peer);
    if (!sample.view) { m_RatingView=0; return; }
    const auto wanted=team ? team : sample.bits;
    const bool overrideNeeded=wanted!=sample.bits;
    const bool restore=m_DrawnRating!=0 && !overrideNeeded;
    if (!overrideNeeded && !restore) return;
    if (!restore && m_RatingView==sample.view && m_LastOwnRating==sample.bits &&
        m_DrawnRating==wanted && m_Now<m_RatingRefresh) return;
    // Use the same two booleans as the game's normal refresh. Do not hold
    // a view reference across frames or write to the local challenge state.
    bool lost=(wanted&coop::RatingLost)!=0, recorded=(wanted&coop::RatingRecorded)!=0;
    using Render=bool(*)(void*,const void*,const bool*,const bool*);
    auto render=reinterpret_cast<Render>(RatingLayout()+0xb7e410);
    if (render(reinterpret_cast<void*>(sample.view),nullptr,&lost,&recorded)) {
        m_DrawnRating=overrideNeeded ? wanted : 0;
        m_LastOwnRating=sample.bits;
        m_RatingView=sample.view;
    }
    m_RatingRefresh=m_Now+.45;
}
