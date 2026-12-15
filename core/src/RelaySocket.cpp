#include "coop/RelaySocket.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <optional>
#include <span>
#include <random>

namespace coop {
namespace {
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
using Time=Clock::time_point;
using Phase=RelayState::Phase;
using Frame=std::span<const uint8_t>;
// Wire constants in server/relay.py. The data limit includes the relay envelope.
constexpr size_t limit=1400, prefix=5, header=9;
constexpr std::string_view alphabet="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
enum class Kind:uint8_t { Register=1,Room=2,Enter=3,Joined=4,Payload=5,Refused=6,Probe=7,Echo=8 };
constexpr uint8_t protocol=1;
constexpr std::array<uint8_t,4> tag{'H','C','R','1'};
void format(uint8_t* out,Kind kind) {
    std::copy(tag.begin(),tag.end(),out);
    out[4]=static_cast<uint8_t>(kind);
}
void encode(uint8_t* dest,uint32_t number) {
    for (int i=3;i>=0;--i,number>>=8) dest[i]=static_cast<uint8_t>(number);
}
uint32_t decode(const uint8_t* data) {
    uint32_t value=0;
    for (int i=0;i<4;i++) value=value*256+data[i];
    return value;
}
}

struct RelaySocket::Link {
    std::unique_ptr<UdpSocket> socket;
    Endpoint server;
    const bool hosting;
    std::shared_ptr<RelayState> ui=std::make_shared<RelayState>();
    std::array<uint8_t,64> handshake{};
    std::array<uint8_t,limit> inbound{},outbound{};
    Time deadline,next;
    std::optional<Time> probe;

    Link(std::unique_ptr<UdpSocket> transport,Endpoint destination,const std::string& code):
        socket(std::move(transport)),server(destination),hosting(code.empty()) {
        format(handshake.data(),hosting?Kind::Register:Kind::Enter);
        handshake[prefix]=protocol;
        auto body=handshake.data()+prefix+1;
        if (hosting) encode(body,std::random_device{}());
        else std::copy(code.begin(),code.end(),body);
        const auto start=Clock::now();
        deadline=start+8s;
        tick(start);
    }
    void close(std::string message) {
        ui->phase=Phase::Failed;
        ui->code.clear();
        ui->error=std::move(message);
        probe.reset();
    }
    void tick(Time now) {
        if (ui->phase==Phase::Failed) return;
        if (now>=deadline) {
            close(ui->phase==Phase::Ready?"The co-op relay stopped responding.":"The co-op relay did not answer.");
            return;
        }
        if (now<next) return;
        if (ui->phase==Phase::Connecting) {
            socket->SendTo(server,handshake.data(),handshake.size());
            next=now+500ms;
        } else {
            format(outbound.data(),Kind::Probe);
            if (socket->SendTo(server,outbound.data(),prefix)) probe=now;
            next=now+2s;
        }
    }

    // Only the expected reply for this role can establish the session.
    // Unknown, malformed and stale control packets do not extend its lifetime.
    bool control(Kind kind,Frame body,Time now) {
        if (kind==Kind::Refused && !body.empty() && body.size()<=101) {
            std::string message;
            for (auto c:body.subspan(1)) message+=c>=32 && c<127?char(c):'?';
            close(message.empty()?"Room request refused.":std::move(message));
            return false;
        }
        if (ui->phase==Phase::Connecting) {
            if (hosting) {
                if (kind!=Kind::Room || body.size()!=10 ||
                    !std::equal(body.begin(),body.begin()+4,handshake.begin()+prefix+1)) return false;
                const std::string code(body.begin()+4,body.end());
                if (code.find_first_not_of(alphabet)!=code.npos) return false;
                ui->code=code;
            } else if (kind!=Kind::Joined || !body.empty()) return false;
            ui->phase=Phase::Ready;
            next=now+2s;
            return true;
        }
        if (kind!=Kind::Echo || !probe || !body.empty()) return false;
        const double ms=std::chrono::duration<double,std::milli>(now-*probe).count();
        ui->rttMs=ui->rttMs>0 ? ui->rttMs+(ms-ui->rttMs)*.2 : ms;
        probe.reset();
        return true;
    }

    int poll(Endpoint& from,uint8_t* output,size_t capacity) {
        if (ui->phase==Phase::Failed) return -1;
        const auto now=Clock::now();
        // Drain queued feedback before deciding a long frame was a timeout.
        // Leave budget for other transports and the scene tick.
        for (int n=0;n<16;n++) {
            Endpoint source;
            const int size=socket->RecvFrom(source,inbound.data(),inbound.size());
            if (size<0) break;
            if (source!=server || size<int(prefix) || !std::equal(tag.begin(),tag.end(),inbound.begin())) continue;
            Kind kind=static_cast<Kind>(inbound[4]);
            auto body=Frame(inbound.data()+prefix,size-prefix);
            if (kind!=Kind::Payload) {
                if (control(kind,body,now)) deadline=now+12s;
                if (ui->phase==Phase::Failed) return -1;
                continue;
            }
            if (ui->phase!=Phase::Ready || body.size()<4 || body.size()-4>capacity || !output) continue;
            const uint32_t id=decode(body.data());
            if (hosting ? (!id || id==kRelayHostPeer) : id!=0) continue;
            from=Endpoint::Relay(hosting?id:kRelayHostPeer);
            std::copy(body.begin()+4,body.end(),output);
            deadline=now+12s;
            tick(now);
            return int(body.size()-4);
        }
        tick(now);
        return -1;
    }
};

RelaySocket::RelaySocket(std::unique_ptr<Link> channel):link(std::move(channel)) {}
RelaySocket::~RelaySocket()=default;
std::shared_ptr<const RelayState> RelaySocket::State() const { return link->ui; }

bool RelaySocket::NormalizeCode(const std::string& input,std::string& out) {
    std::string text;
    for (char c:input) {
        if (c=='-' || c==' ' || c=='\t') continue;
        if (c>='a' && c<='z') c=char(c-'a'+'A');
        if (text.size()==6 || alphabet.find(c)==alphabet.npos) { out.clear();return false; }
        text+=c;
    }
    if (text.size()!=6) { out.clear();return false; }
    out=std::move(text);
    return true;
}

std::unique_ptr<RelaySocket> RelaySocket::Connect(Endpoint server,std::string code,std::string& error) {
    if (!server.ip || !server.port || server.IsRelay() || server.IsSteam()) {
        error="Specify a relay host and port.";
        return {};
    }
    auto udp=UdpSocket::Open(0,error);
    if (!udp) return {};
    return std::unique_ptr<RelaySocket>(new RelaySocket(std::make_unique<Link>(std::move(udp),server,code)));
}
std::unique_ptr<RelaySocket> RelaySocket::Host(const Endpoint& server,std::string& error) {
    return Connect(server,{},error);
}
std::unique_ptr<RelaySocket> RelaySocket::Join(const Endpoint& server,const std::string& room,std::string& error) {
    std::string code;
    if (NormalizeCode(room,code)) return Connect(server,std::move(code),error);
    error="Check your six-character co-op code.";
    return {};
}
int RelaySocket::RecvFrom(Endpoint& peer,uint8_t* output,size_t size) {
    return link->poll(peer,output,size);
}
bool RelaySocket::SendTo(const Endpoint& peer,const uint8_t* input,size_t size) {
    if (link->ui->phase!=Phase::Ready || !peer.IsRelay() || peer.ip || peer.port || peer.IsSteam() ||
        link->hosting==(peer.relayPeer==kRelayHostPeer) || size>limit-header || (!input && size)) return false;
    auto frame=link->outbound.data();
    format(frame,Kind::Payload);
    encode(frame+prefix,link->hosting?peer.relayPeer:0);
    if (size) std::memcpy(frame+header,input,size);
    return link->socket->SendTo(link->server,frame,size+header);
}
}
