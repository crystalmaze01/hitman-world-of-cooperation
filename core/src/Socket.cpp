#include "coop/Socket.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <vector>

#pragma comment(lib,"iphlpapi.lib")

namespace coop {
namespace {
using Text=std::string_view;

template<typename T> bool decimal(Text s,T& value) {
    if (s.empty()) return false;
    auto end=s.data()+s.size();
    auto [p,e]=std::from_chars(s.data(),end,value);
    return p==end && e==std::errc{};
}
Text trim(Text s) {
    constexpr Text whitespace=" \r\n\t";
    auto first=s.find_first_not_of(whitespace);
    return first==Text::npos ? Text{} : s.substr(first,s.find_last_not_of(whitespace)-first+1);
}
bool split(Text& name,uint16_t& port) {
    if (auto pos=name.find(':');pos!=Text::npos) {
        auto number=name.substr(pos+1);
        if ((number.size()>1 && number.front()=='0') || !decimal(number,port)) return false;
        name=name.substr(0,pos);
    }
    return port && !name.empty();
}
std::string dotted(uint32_t address) {
    char text[16];
    std::snprintf(text,sizeof(text),"%u.%u.%u.%u",address>>24,(address>>16)&255u,
                  (address>>8)&255u,address&255u);
    return text;
}
struct Runtime {
    WSADATA data{};
    int error=WSAStartup(MAKEWORD(2,2),&data);
    Runtime()=default;
    Runtime(const Runtime&)=delete;
    ~Runtime() { if (!error) WSACleanup(); }
};
sockaddr_in ipv4(const Endpoint& peer) {
    sockaddr_in native{};
    native.sin_addr.s_addr=htonl(peer.ip);
    native.sin_port=htons(peer.port);
    native.sin_family=AF_INET;
    return native;
}
int route(const Endpoint& address) {
    if (!address.IsRelay() && !address.IsSteam()) return 0;
    if (address.port || address.ip || (address.IsRelay() && address.IsSteam())) return -1;
    return address.IsSteam()?2:1;
}
}

// Parse exactly four decimal octets. Never hand a malformed numeric address
// to the OS, which also accepts short, hexadecimal and octal forms.
bool NumericEndpoint(Text text,uint16_t fallback,Endpoint& result) {
    if (!split(text,fallback)) return false;
    uint32_t ip=0;
    for (int i=0;i<4;i++) {
        const auto dot=text.find('.');
        if ((dot==Text::npos)!=(i==3)) return false;
        const Text part=text.substr(0,dot);
        unsigned octet{};
        if (!decimal(part,octet) || octet>255 || (part.size()>1 && part.front()=='0')) return false;
        ip=(ip<<8)|octet;
        if (i<3) text.remove_prefix(dot+1);
    }
    result={ip,fallback};
    return true;
}

bool ResolveEndpoint(const std::string& raw,uint16_t port,Endpoint& out,std::string& error) {
    error.clear();
    auto fail=[&](const char* reason){ error=reason;return false; };
    Text name=trim(raw);
    if (name.starts_with("steam:")) {
        const Text account=name.substr(6);
        uint64_t id{};
        if (account.size()<15 || account.size()>20 || !decimal(account,id) || !id)
            return fail("Invalid Steam account number");
        out=Endpoint::Steam(id);
        return true;
    }
    if (name.find(':')!=name.rfind(':')) return fail("Use an IPv4 address instead of IPv6");
    if (name.empty()) return fail("Enter a host address");
    if (!split(name,port)) return fail("Expected a host and a port from 1 to 65535");
    name=trim(name);
    if (NumericEndpoint(name,port,out)) return true;
    if (name.empty() || name.size()>254 || name.find_first_not_of("0123456789.")==Text::npos ||
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_")!=Text::npos)
        return fail("Invalid IPv4 address or host name");
    Runtime runtime;
    if (runtime.error) return fail("Windows networking unavailable");
    addrinfo hints{};
    hints.ai_family=AF_INET;
    hints.ai_socktype=SOCK_DGRAM;
    addrinfo* first=nullptr;
    auto host=std::string(name);
    hints.ai_flags=AI_NUMERICHOST;
    if (getaddrinfo(host.c_str(),nullptr,&hints,&first)==0) {
        freeaddrinfo(first);
        return fail("Use dotted decimal IPv4");
    }
    hints.ai_flags=0;
    if (getaddrinfo(host.c_str(),nullptr,&hints,&first)!=0) return fail("Host name lookup failed");
    std::unique_ptr<addrinfo,decltype(&freeaddrinfo)> list(first,freeaddrinfo);
    for (auto item=first;item;item=item->ai_next) {
        if (item->ai_family!=AF_INET || !item->ai_addr || item->ai_addrlen<sizeof(sockaddr_in)) continue;
        out={ntohl(reinterpret_cast<sockaddr_in*>(item->ai_addr)->sin_addr.s_addr),port};
        return true;
    }
    return fail("No IPv4 result for this host");
}

std::string Endpoint::ToString() const {
    switch (route(*this)) {
        case 0: return dotted(ip)+":"+std::to_string(port);
        case 1: return "relay peer "+std::to_string(relayPeer);
        case 2: return "steam:"+std::to_string(steamId);
        default: return "invalid destination";
    }
}

bool MultiSocket::SendTo(const Endpoint& to,const uint8_t* bytes,size_t count) {
    const auto index=route(to);
    return index>=0 && routes[index] && routes[index]->SendTo(to,bytes,count);
}

int MultiSocket::RecvFrom(Endpoint& from,uint8_t* data,size_t capacity) {
    for (size_t remaining=routes.size();remaining;--remaining) {
        const auto index=cursor;
        cursor=(cursor+1)%routes.size();
        if (!routes[index]) continue;
        Endpoint candidate{};
        const int n=routes[index]->RecvFrom(candidate,data,capacity);
        if (n<0 || size_t(n)>capacity || route(candidate)!=int(index)) continue;
        from=candidate;
        return n;
    }
    return -1;
}

struct UdpSocket::Channel {
    Runtime runtime;
    SOCKET handle=INVALID_SOCKET;
    uint16_t port{};
    ~Channel() { if (handle!=INVALID_SOCKET) closesocket(handle); }
};
UdpSocket::UdpSocket(std::unique_ptr<Channel> owner):channel(std::move(owner)) {}
UdpSocket::~UdpSocket()=default;
uint16_t UdpSocket::LocalPort() const { return channel->port; }

std::unique_ptr<UdpSocket> UdpSocket::Open(uint16_t port,std::string& error) {
    error.clear();
    auto ch=std::make_unique<Channel>();
    auto failed=[&](std::string step,int code=WSAGetLastError()) -> std::unique_ptr<UdpSocket> {
        error=std::move(step)+" (Winsock "+std::to_string(code)+")";
        return {};
    };
    if (ch->runtime.error) return failed("Network startup",ch->runtime.error);
    const auto fd=ch->handle=WSASocketW(AF_INET,SOCK_DGRAM,IPPROTO_UDP,nullptr,0,WSA_FLAG_NO_HANDLE_INHERIT);
    if (fd==INVALID_SOCKET) return failed("Opening UDP");
    u_long poll=1;
    if (ioctlsocket(fd,FIONBIO,&poll)!=0) return failed("Enabling nonblocking networking");
    const int size=1024*1024;
    for (int option:{SO_SNDBUF,SO_RCVBUF})
        setsockopt(fd,SOL_SOCKET,option,reinterpret_cast<const char*>(&size),sizeof(size));
    auto address=ipv4({0,port});
    if (bind(fd,reinterpret_cast<sockaddr*>(&address),sizeof(address))!=0)
        return failed("Unable to listen on UDP "+std::to_string(port));
    int len=sizeof(address);
    if (getsockname(fd,reinterpret_cast<sockaddr*>(&address),&len)!=0) return failed("Reading UDP port");
    ch->port=ntohs(address.sin_port);
    return std::unique_ptr<UdpSocket>(new UdpSocket(std::move(ch)));
}

bool UdpSocket::SendTo(const Endpoint& to,const uint8_t* bytes,size_t count) {
    if (route(to)!=0 || !to.port || !to.ip || count>65507 || (!bytes && count)) return false;
    auto address=ipv4(to);
    return sendto(channel->handle,count?reinterpret_cast<const char*>(bytes):"",int(count),0,
        reinterpret_cast<sockaddr*>(&address),sizeof(address))==int(count);
}

int UdpSocket::RecvFrom(Endpoint& from,uint8_t* bytes,size_t capacity) {
    if (!bytes || !capacity) return -1;
    // Keep an oversized burst or ICMP replies from occupying an entire game tick.
    for (int attempt=0;attempt<8;++attempt) {
        sockaddr_in remote{};
        int len=sizeof(remote);
        const int n=recvfrom(channel->handle,reinterpret_cast<char*>(bytes),
            int(std::min<size_t>(capacity,65535)),0,reinterpret_cast<sockaddr*>(&remote),&len);
        if (n!=SOCKET_ERROR) {
            from={ntohl(remote.sin_addr.s_addr),ntohs(remote.sin_port)};
            return n;
        }
        const int error=WSAGetLastError();
        if (error!=WSAEMSGSIZE && error!=WSAECONNRESET) break;
    }
    return -1;
}

namespace {
// Rank addresses locally. Prefer the default route among private LAN addresses
// and a named Tailscale adapter among interfaces in the shared address block.
std::string localAddress(bool overlay) {
    DWORD preferred=0;
    if (GetBestInterface(htonl(0xc0000201u),&preferred)!=NO_ERROR) preferred=0;
    ULONG needed=0;
    constexpr ULONG flags=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
    std::vector<unsigned char> storage;
    for (int pass=0;pass<4;++pass) {
        auto first=storage.empty()?nullptr:reinterpret_cast<IP_ADAPTER_ADDRESSES*>(storage.data());
        ULONG rc=GetAdaptersAddresses(AF_INET,flags,nullptr,first,&needed);
        if (rc==ERROR_BUFFER_OVERFLOW && needed && needed<=8*1024*1024) { storage.resize(needed); continue; }
        if (rc!=NO_ERROR) break;
        unsigned rank=0;
        uint32_t best=0;
        for (auto dev=first;dev;dev=dev->Next) {
            if (dev->OperStatus!=IfOperStatusUp || dev->IfType==IF_TYPE_SOFTWARE_LOOPBACK) continue;
            const auto name=std::wstring_view(dev->FriendlyName?dev->FriendlyName:L"");
            for (auto entry=dev->FirstUnicastAddress;entry;entry=entry->Next) {
                const auto& addr=entry->Address;
                if (!addr.lpSockaddr || addr.lpSockaddr->sa_family!=AF_INET ||
                    addr.iSockaddrLength<int(sizeof(sockaddr_in))) continue;
                auto ip=ntohl(reinterpret_cast<const sockaddr_in*>(addr.lpSockaddr)->sin_addr.s_addr);
                if (!ip || (ip>>24)==127 || (ip>>16)==0xa9fe || ((ip>>22)==0x191)!=overlay) continue;
                bool lan=(ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8;
                unsigned score=1+(dev->IfIndex==preferred?2:0)+
                    ((overlay?name.find(L"Tailscale")!=name.npos:lan)?4:0);
                if (score>rank) {rank=score;best=ip;}
            }
        }
        return best?dotted(best):std::string{};
    }
    return {};
}
}
std::string LocalLanAddress() { return localAddress(false); }
std::string LocalTailscaleAddress() { return localAddress(true); }
}
