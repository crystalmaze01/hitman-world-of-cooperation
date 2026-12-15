#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace coop {
// Values use host byte order. A nonzero relay or Steam identity is exclusive.
struct Endpoint {
    uint32_t ip{};
    uint16_t port{};
    uint32_t relayPeer{};
    uint64_t steamId{};

    constexpr bool operator==(const Endpoint&) const = default;
    constexpr bool IsRelay() const { return relayPeer!=0; }
    constexpr bool IsSteam() const { return steamId!=0; }
    static constexpr Endpoint Steam(uint64_t id) { return {.steamId=id}; }
    static constexpr Endpoint Relay(uint32_t id) { return {.relayPeer=id}; }
    std::string ToString() const;
};

struct IDatagramSocket {
    virtual ~IDatagramSocket() = default;
    virtual bool SendTo(const Endpoint&,const uint8_t*,size_t) = 0;
    // Poll once. A negative result leaves the source untouched.
    virtual int RecvFrom(Endpoint&,uint8_t*,size_t) = 0;
};

class MultiSocket final : public IDatagramSocket {
    using Path=std::unique_ptr<IDatagramSocket>;
    std::array<Path,3> routes;
    size_t cursor{};
public:
    MultiSocket(Path direct,Path codes,Path friends={}):
        routes{std::move(direct),std::move(codes),std::move(friends)} {}
    bool SendTo(const Endpoint&,const uint8_t*,size_t) override;
    int RecvFrom(Endpoint&,uint8_t*,size_t) override;
    bool HasSteam() const { return bool(routes[2]); }
};

class UdpSocket final : public IDatagramSocket {
    struct Channel;
    std::unique_ptr<Channel> channel;
    explicit UdpSocket(std::unique_ptr<Channel>);
public:
    static std::unique_ptr<UdpSocket> Open(uint16_t,std::string&);
    ~UdpSocket() override;
    uint16_t LocalPort() const;
    bool SendTo(const Endpoint&,const uint8_t*,size_t) override;
    int RecvFrom(Endpoint&,uint8_t*,size_t) override;
};

// The native hub only accepts literal IPv4. The advanced panel also permits DNS.
bool NumericEndpoint(std::string_view text,uint16_t fallback,Endpoint& result);
bool ResolveEndpoint(const std::string&,uint16_t,Endpoint&,std::string&);
std::string LocalLanAddress();
std::string LocalTailscaleAddress();
}
