#pragma once
#include "RelaySocket.h"
#include "ChatCapture.h"
#include <algorithm>
#include <array>
#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <optional>
#include <mutex>
#include <atomic>

namespace coop::hub {
// The page only submits a literal action or a staged address. It has no
// access to the debug console, filesystem, clipboard contents or relay settings.
enum class Surface : uint8_t { Hub,Closed,Pause };
inline Surface Page(uint64_t stamp) { return static_cast<Surface>(stamp&3u); }
inline Surface Current(bool inMission,bool menuOpen,bool pause,bool modal,Surface previous) {
    if (!inMission) return Surface::Hub;
    return menuOpen && (pause || (modal && previous==Surface::Pause)) ? Surface::Pause : Surface::Closed;
}
// Team chat is a gameplay action. A draft can never cross a level/menu transition.
struct ChatComposer {
    uint64_t visit=0;
    double focusDeadline=0;
    bool focusInput=false, retryFocus=false;
    bool Begin(uint64_t request,uint64_t scope,bool connected,bool inMission,double now) {
        if (!request || request!=scope || Page(scope)!=Surface::Closed || !connected || !inMission || visit) return false;
        visit=scope; focusDeadline=now+.65; focusInput=true;
        return true;
    }
    bool Active(uint64_t scope,bool connected,bool inMission,bool focused,double now) {
        if (!visit || visit!=scope || !connected || !inMission) return false;
        // Restart the grace period on each good frame, not on each retry.
        if (focused) { focusDeadline=now+.45;retryFocus=true; }
        return focused || now<focusDeadline;
    }
    static bool Sendable(std::string_view text) {
        return !text.empty() && text.find_first_not_of(" \t\r\n")!=text.npos;
    }
};
enum class Action {
    Host,Join,Address,Leave,Copy,Status,Play,Chat,Mission,Settings,Controls,About,
    Ready,Countdown,Invite,Kick,Reconnect,Option,Invalid,Regroup,Ping,ComeHere,OpenJoin,CopyLan,AddBot,RemoveBot
};
enum class Setting { None,Follow,Wait,Pause,Hud,Radar,Stream,Auto,Quality };
struct Request {
    Action action;
    std::string address{};
    Setting setting=Setting::None;
    int value=0;
};
struct Context {
    bool active=false, connected=false, host=false, reconnecting=false, retry=false, busy=false, synced=false, localTestPartner=false;
};
enum class Permit { Yes,LeaveFirst,Connect,HostOnly,NoRetry,Wait,Sync,LocalOnly };
inline Permit Allowed(Action action,const Context& state) {
    if (state.localTestPartner && (action==Action::CopyLan || action==Action::Copy || action==Action::Invite))
        return Permit::LocalOnly;
    switch (action) {
        case Action::AddBot: case Action::Host: case Action::Join:
            if (state.busy) return Permit::Wait;
            return state.active || state.reconnecting ? Permit::LeaveFirst : Permit::Yes;
        case Action::Regroup: case Action::Ping: case Action::ComeHere:
            return state.connected && state.synced ? Permit::Yes : Permit::Sync;
        case Action::CopyLan: case Action::Invite: return state.host ? Permit::Yes : Permit::HostOnly;
        case Action::Kick:
            if (!state.host) return Permit::HostOnly;
            [[fallthrough]];
        case Action::Ready: case Action::Countdown: return state.connected ? Permit::Yes : Permit::Connect;
        case Action::Reconnect:
            if (state.busy || state.reconnecting) return Permit::Wait;
            return state.retry && !state.active ? Permit::Yes : Permit::NoRetry;
        default: return Permit::Yes;
    }
}
// Keep literal menu commands separate from user text and the game command processor.
inline std::optional<Request> Command(std::string_view key) {
    struct Entry { std::string_view id; Action action; };
    static constexpr Entry direct[]={
        {"host",Action::Host},{"join",Action::Join},{"copy",Action::Copy},{"status",Action::Status},
        {"play",Action::Play},{"chat",Action::Chat},{"mission",Action::Mission},{"settings",Action::Settings},
        {"controls",Action::Controls},{"about",Action::About},{"ready",Action::Ready},
        {"countdown",Action::Countdown},{"invite",Action::Invite},{"kick",Action::Kick},
        {"leave",Action::Leave},{"reconnect",Action::Reconnect},{"addbot",Action::AddBot},{"removebot",Action::RemoveBot}
    };
    for (auto e:direct) if (key==e.id) return Request{e.action};
    const auto dot=key.find('.');
    if (dot==key.npos) return {};
    auto id=key.substr(0,dot), value=key.substr(dot+1);
    if (id=="quality") {
        int quality=value=="low"?0:value=="normal"?1:value=="high"?2:-1;
        if (quality>=0) return Request{Action::Option,{},Setting::Quality,quality};
        return {};
    }
    if (value!="on" && value!="off") return {};
    struct Flag { std::string_view id; Setting setting; };
    static constexpr Flag flags[]={
        {"hud",Setting::Hud},{"radar",Setting::Radar},{"stream",Setting::Stream},
        {"follow",Setting::Follow},{"wait",Setting::Wait},{"pause",Setting::Pause},{"auto",Setting::Auto}
    };
    for (auto e:flags) if (id==e.id) return Request{Action::Option,{},e.setting,value=="on"?1:0};
    return {};
}
inline bool Address(std::string_view text) {
    // Decimal dotted quad with optional port, or one relay room token.
    if (text.empty() || text.size()>32) return false;
    if (text.find('.')==text.npos) {
        std::string canonical;
        return RelaySocket::NormalizeCode(std::string(text),canonical);
    }
    Endpoint out{};
    return NumericEndpoint(text,1,out) && out.ip!=0;
}
inline std::string InviteAddress(std::string_view ip,int port,int defaultPort) {
    if (ip.empty() || ip.find(':')!=ip.npos || ip.find('.')==ip.npos ||
        !Address(ip) || port<1 || port>65535) return {};
    return std::string(ip)+(port==defaultPort?std::string{}:":"+std::to_string(port));
}
inline std::optional<Request> PauseCommand(std::string_view key) {
    if (key=="regroup") return Request{Action::Regroup};
    if (key=="ping") return Request{Action::Ping};
    if (key=="come") return Request{Action::ComeHere};
    auto req=Command(key);
    if (!req) return {};
    switch (req->action) {
        case Action::Play: case Action::Chat: case Action::Mission: case Action::Settings:
        case Action::Controls: case Action::About: case Action::Ready: case Action::Countdown:
        case Action::Status: return req;
        default: return {};
    }
}
// A stock modal with a dedicated id is the whole action. Never inspect a
// button list or an enclosing page for nested callbacks. Join opens an editor
// and cannot use a previously staged destination.
inline std::optional<Request> Tile(std::string_view id,Surface page) {
    if (page!=Surface::Hub && page!=Surface::Pause) return {};
    const std::string_view prefix=page==Surface::Pause?"WocP29Pause.":"WocP29Hub.";
    if (!id.starts_with(prefix)) return {};
    id.remove_prefix(prefix.size());
    if (id=="host") return Request{Action::Host};
    if (id=="join") return Request{Action::OpenJoin};
    if (id=="play") return Request{Action::Play};
    if (id=="addbot") return Request{Action::AddBot};
    if (id=="removebot") return Request{Action::RemoveBot};
    if (id=="mission") return Request{Action::Mission};
    if (id=="settings") return Request{Action::Settings};
    if (id=="controls") return Request{Action::Controls};
    return {};
}

// Only explicit leaf actions on the current page can issue a request.
// Both controller and page-pin delivery must retain the setting and value.
struct PageSignal {
    std::string_view name;
    Surface page;
    Action action;
    Setting setting=Setting::None;
    int value=0;
    Request Make() const { return {action,{},setting,value}; }
};
inline constexpr PageSignal Signals[]={
    {"WocP29Hub_host",Surface::Hub,Action::Host},
    {"WocP29Hub_join",Surface::Hub,Action::OpenJoin},
    {"WocP29Hub_addbot",Surface::Hub,Action::AddBot},
    {"WocP29Hub_removebot",Surface::Hub,Action::RemoveBot},
    {"WocP29Hub_play",Surface::Hub,Action::Play},
    {"WocP29Hub_mission",Surface::Hub,Action::Mission},
    {"WocP29Hub_settings",Surface::Hub,Action::Settings},
    {"WocP29Hub_controls",Surface::Hub,Action::Controls},
    {"WocP29Hub_status",Surface::Hub,Action::Status},
    {"WocP29Hub_ready",Surface::Hub,Action::Ready},
    {"WocP29Hub_leave",Surface::Hub,Action::Leave},
    {"WocP29Hub_countdown",Surface::Hub,Action::Countdown},
    {"WocP29Hub_copy",Surface::Hub,Action::Copy},
    {"WocP29Hub_lan",Surface::Hub,Action::CopyLan},
    {"WocP29Hub_invite",Surface::Hub,Action::Invite},
    {"WocP29Hub_follow_on",Surface::Hub,Action::Option,Setting::Follow,1},
    {"WocP29Hub_follow_off",Surface::Hub,Action::Option,Setting::Follow,0},
    {"WocP29Hub_wait_on",Surface::Hub,Action::Option,Setting::Wait,1},
    {"WocP29Hub_wait_off",Surface::Hub,Action::Option,Setting::Wait,0},
    {"WocP29Hub_auto_on",Surface::Hub,Action::Option,Setting::Auto,1},
    {"WocP29Hub_auto_off",Surface::Hub,Action::Option,Setting::Auto,0},
    {"WocP29Hub_hud_on",Surface::Hub,Action::Option,Setting::Hud,1},
    {"WocP29Hub_hud_off",Surface::Hub,Action::Option,Setting::Hud,0},
    {"WocP29Hub_radar_on",Surface::Hub,Action::Option,Setting::Radar,1},
    {"WocP29Hub_radar_off",Surface::Hub,Action::Option,Setting::Radar,0},
    {"WocP29Hub_stream_on",Surface::Hub,Action::Option,Setting::Stream,1},
    {"WocP29Hub_stream_off",Surface::Hub,Action::Option,Setting::Stream,0},
    {"WocP29Pause_host",Surface::Pause,Action::Host},
    {"WocP29Pause_join",Surface::Pause,Action::OpenJoin},
    {"WocP29Pause_addbot",Surface::Pause,Action::AddBot},
    {"WocP29Pause_removebot",Surface::Pause,Action::RemoveBot},
    {"WocP29Pause_play",Surface::Pause,Action::Play},
    {"WocP29Pause_mission",Surface::Pause,Action::Mission},
    {"WocP29Pause_settings",Surface::Pause,Action::Settings},
    {"WocP29Pause_controls",Surface::Pause,Action::Controls},
    {"WocP29Pause_status",Surface::Pause,Action::Status},
    {"WocP29Pause_ready",Surface::Pause,Action::Ready},
    {"WocP29Pause_leave",Surface::Pause,Action::Leave},
    {"WocP29Pause_countdown",Surface::Pause,Action::Countdown},
    {"WocP29Pause_copy",Surface::Pause,Action::Copy},
    {"WocP29Pause_lan",Surface::Pause,Action::CopyLan},
    {"WocP29Pause_invite",Surface::Pause,Action::Invite},
    {"WocP29Pause_follow_on",Surface::Pause,Action::Option,Setting::Follow,1},
    {"WocP29Pause_follow_off",Surface::Pause,Action::Option,Setting::Follow,0},
    {"WocP29Pause_wait_on",Surface::Pause,Action::Option,Setting::Wait,1},
    {"WocP29Pause_wait_off",Surface::Pause,Action::Option,Setting::Wait,0},
    {"WocP29Pause_auto_on",Surface::Pause,Action::Option,Setting::Auto,1},
    {"WocP29Pause_auto_off",Surface::Pause,Action::Option,Setting::Auto,0},
    {"WocP29Pause_hud_on",Surface::Pause,Action::Option,Setting::Hud,1},
    {"WocP29Pause_hud_off",Surface::Pause,Action::Option,Setting::Hud,0},
    {"WocP29Pause_radar_on",Surface::Pause,Action::Option,Setting::Radar,1},
    {"WocP29Pause_radar_off",Surface::Pause,Action::Option,Setting::Radar,0},
    {"WocP29Pause_stream_on",Surface::Pause,Action::Option,Setting::Stream,1},
    {"WocP29Pause_stream_off",Surface::Pause,Action::Option,Setting::Stream,0},
};
constexpr uint32_t PageId(std::string_view name) {
    uint32_t h=0xffffffffu;
    for (unsigned char c:name) {
        h^=c;
        for (int i=0;i<8;++i) h=(h>>1)^((h&1u)?0xedb88320u:0u);
    }
    return ~h;
}
// Nearly all game signals are unrelated to the co-op menu. Search a
// sorted, fixed-size table without constructing a command or taking a lock.
inline constexpr auto SignalIds=[] {
    std::array<std::pair<uint32_t,size_t>,std::size(Signals)> ids{};
    for (size_t i=0;i<ids.size();++i) ids[i]={PageId(Signals[i].name),i};
    std::sort(ids.begin(),ids.end());
    return ids;
}();
static_assert([] {
    for (size_t i=1;i<SignalIds.size();++i)
        if (SignalIds[i-1].first==SignalIds[i].first) return false;
    return true;
}());
inline const PageSignal* Signal(uint32_t pin) {
    auto entry=std::lower_bound(SignalIds.begin(),SignalIds.end(),pin,
        [](auto pair,uint32_t key) {return pair.first<key;});
    if (entry==SignalIds.end() || entry->first!=pin) return nullptr;
    return &Signals[entry->second];
}
inline std::optional<Request> NamedSignal(std::string_view name,Surface page) {
    if (!name.starts_with("WocP29") || name.size()>24) return {};
    const auto* signal=Signal(PageId(name));
    if (signal && signal->page==page && signal->name==name) return signal->Make();
    return {};
}

// A typed view borrows the SDK action only for the duration of this call.
template<class View>
std::optional<Request> ReadTile(View node,Surface page) {
    if (page==Surface::Closed) return {};
    // The controller can pass the complete action, the show-modal value,
    // or the resolved generic modal. Only unwrap these named singletons.
    // In particular a page, a tile's actions or a button list is inert.
    auto config=node.Single();
    if (config.Count()==1) {
        const auto fire=config.Field("fire-page-pin");
        if (fire.Present()) return fire.Count()==1 ? NamedSignal(fire.Field("name").Text(),page) : std::nullopt;
        if (auto request=NamedSignal(config.Field("name").Text(),page)) return request;
    }
    if (config.Count()==1) {
        const auto modal=config.Field("show-modal");
        if (modal.Count()) config=modal;
    }
    if (config.Count()==1) config=config.Field("config");
    if (config.Count()!=2 && (config.Count()!=4 || !config.Field("data").Present() ||
                              !config.Field("buttons").Present())) return {};
    if (config.Field("view").Text()!="menu3.modal.ModalDialogGeneric") return {};
    return Tile(config.Field("id").Text(),page);
}

// Text fallback when the native action is delivered as serialized JSON.
// Only accept the generated one-modal shape, with bounded nesting and size.
class ModalReader {
    std::string_view s;
    void Space() {s.remove_prefix(std::min(s.size(),s.find_first_not_of(" \t\r\n")));}
    bool Eat(char c) {
        Space();
        if (!s.starts_with(c)) return false;
        s.remove_prefix(1);
        return true;
    }
    bool ReadString(std::string_view& out) {
        if (!Eat('"')) return false;
        for (size_t i=0;i<s.size();++i) {
            if (s[i]=='\\') {++i;continue;}
            if (s[i]=='"') {out=s.substr(0,i);s.remove_prefix(i+1);return true;}
            if (static_cast<unsigned char>(s[i])<32) return false;
        }
        return false;
    }
    bool Labels(unsigned depth) {
        if (depth>10) return false;
        std::string_view text;
        if (ReadString(text)) return true;
        const bool dict=Eat('{');
        if (!dict && !Eat('[')) return false;
        do {
            if (dict && (!ReadString(text) || !Eat(':'))) return false;
            if (!Labels(depth+1)) return false;
        } while (Eat(','));
        return Eat(dict?'}':']');
    }
public:
    explicit ModalReader(std::string_view input):s(input) {}
    std::optional<Request> Read(Surface page) {
        std::string_view key,id,view;
        if (!Eat('{')) return {};
        int depth=0;
        for (auto wrapper:{"show-modal","config"}) {
            auto prior=s;
            if (!ReadString(key)) return {};
            if (key!=wrapper) { s=prior; continue; }
            if (!Eat(':') || !Eat('{')) return {};
            ++depth;
        }
        unsigned seen=0;
        for (int i=0;i<4;++i) {
            if (i && !Eat(',')) break;
            if (!ReadString(key) || !Eat(':')) return {};
            const unsigned bit=key=="view"?1:key=="id"?2:key=="data"?4:key=="buttons"?8:0;
            if (!bit || (seen&bit)) return {};
            if (bit<=2 ? !ReadString(bit==1 ? view : id) : !Labels(0)) return {};
            seen|=bit;
        }
        if ((seen!=15 && seen!=3) || view!="menu3.modal.ModalDialogGeneric" || !Eat('}')) return {};
        while (depth-->0) if (!Eat('}')) return {};
        Space();
        return s.empty()?Tile(id,page):std::nullopt;
    }
};

inline std::optional<Request> Parse(std::string_view s,Surface page=Surface::Hub) {
    if (page==Surface::Closed) return {};
    if (s.size()>4096 || s.find("WocP29")==s.npos) return {};
    if (s.ends_with('\0')) s.remove_suffix(1);
    const auto first=s.find_first_not_of(" \r\n\t");
    if (first==s.npos) return {};
    s=s.substr(first,s.find_last_not_of(" \r\n\t")-first+1);
    if (s.starts_with('[') && s.ends_with(']')) s=s.substr(1,s.size()-2);
    if (s.find("WocP29Hub_")!=s.npos || s.find("WocP29Pause_")!=s.npos) {
        if (s.size()>192) return {};
        const auto begin=s.find_first_not_of(" \t\n\r");
        if (begin==s.npos) return {};
        s=s.substr(begin,s.find_last_not_of(" \t\n\r")-begin+1);
        if (s.size()>=2 && s.front()=='"' && s.back()=='"') return NamedSignal(s.substr(1,s.size()-2),page);
        if (!s.starts_with('{')) return NamedSignal(s,page);
        auto eat=[&](std::string_view token) {
            s.remove_prefix(std::min(s.size(),s.find_first_not_of(" \t\n\r")));
            if (!s.starts_with(token)) return false;
            s.remove_prefix(token.size());return true;
        };
        if (!eat("{")) return {};
        const bool full=eat(R"("fire-page-pin")");
        if (full && (!eat(":") || !eat("{"))) return {};
        if (!eat(R"("name")") || !eat(":") || !eat(R"(")")) return {};
        const auto end=s.find('"');
        if (end==s.npos) return {};
        const auto name=s.substr(0,end);
        s.remove_prefix(end+1);
        if (!eat("}") || (full && !eat("}")) || !eat("") || !s.empty()) return {};
        return NamedSignal(name,page);
    }
    if (s.find("WocP29Hub.")!=s.npos || s.find("WocP29Pause.")!=s.npos) return ModalReader(s).Read(page);
    if (s.size()>320) return {};
    auto ws=[&](){s.remove_prefix(std::min(s.size(),s.find_first_not_of(" \r\n\t")));};
    auto token=[&](char c){
        ws(); if (!s.starts_with(c)) return false;
        s.remove_prefix(1);return true;
    };
    auto word=[&]() -> std::string_view {
        if (!token('"')) return {};
        const auto end=s.find('"');
        if (end==s.npos) return {};
        auto result=s.substr(0,end);
        s.remove_prefix(end+1);
        return result;
    };
    // Never dispatch embedded callbacks while a modal is being constructed.
    if (!token('{') || word()!="set-value" || !token(':') || !token('{')) return {};
    std::string_view target,value;
    for (int i=0;i<2;++i) {
        if (i && !token(',')) return {};
        const auto name=word();
        if (!token(':')) return {};
        if (name=="target") target=word();
        else if (name=="value") value=word();
        else return {};
    }
    if (!token('}') || !token('}')) return {};
    ws(); if (!s.empty()) return {};
    if (page==Surface::Pause) {
        if (target!="$.@global.WocP29Pause") return {};
        return PauseCommand(value);
    }
    if (target=="$.@global.WocP29Address")
        return Address(value) ? Request{Action::Address,std::string(value)} : Request{Action::Invalid};
    if (target!="$.@global.WocP29Command") return {};
    return Command(value);
}

// Never move engine-owned data to the UI thread. A replacement input
// invalidates the previous destination even if the new value is invalid.
class Mailbox {
    std::mutex mutex;
    std::optional<Request> pending;
    std::string draft;
    double expires=0;
    std::atomic<uint64_t> stamp{4}; // zero is reserved for non-menu commands
    void Reset(Surface target) {
        pending.reset(); draft.clear(); expires=0;
        stamp.store((stamp.load()&~uint64_t(3))+4+static_cast<uint8_t>(target));
    }
public:
    uint64_t Token() const { return stamp.load(); }
    bool Valid(uint64_t scope) const { return !scope || (scope==Token() && Page(scope)!=Surface::Closed); }
    void Clear() {
        std::lock_guard lock(mutex);
        Reset(Page(stamp.load()));
    }
    void Enter(Surface target,bool retire=false) {
        if (!retire && Page(stamp.load())==target) return;
        std::lock_guard lock(mutex);
        if (retire || Page(stamp.load())!=target) Reset(target);
    }
    void Post(Request req,double now) { Post(std::move(req),now,Token()); }
    void Post(Request req,double now,uint64_t scope) {
        std::lock_guard lock(mutex);
        if (scope!=stamp.load() || Page(scope)==Surface::Closed) return;
        if (pending && pending->action!=Action::Address && pending->action!=Action::Invalid) return;
        if (req.action==Action::Invalid || req.action==Action::Address) {
            draft=req.address;
            expires=now+90;
        } else if (req.action==Action::Join) {
            if (now<expires) req.address=std::move(draft);
            draft.clear();expires=0;
        } else if (req.action==Action::Leave || req.action==Action::Host || req.action==Action::OpenJoin || req.action==Action::Reconnect) {
            draft.clear();expires=0;
        }
        pending=std::move(req);
    }
    std::optional<Request> Take() { return Take(Token()); }
    std::optional<Request> Take(uint64_t scope) {
        std::lock_guard lock(mutex);
        if (scope!=stamp.load() || Page(scope)==Surface::Closed) return {};
        return std::exchange(pending,std::nullopt);
    }
};
}
