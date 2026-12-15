#pragma once
#include "Socket.h"

namespace coop {
inline constexpr uint16_t kDefaultRelayPort=47100;
inline constexpr uint32_t kRelayHostPeer=UINT32_MAX;

struct RelayState {
    enum class Phase { Connecting, Ready, Failed };
    Phase phase{Phase::Connecting};
    std::string code{},error{};
    double rttMs{};
};

// HCR1 session transport. Poll on the session thread and copy State() on that
// same thread before publishing to UI. The last result survives a closed link.
class RelaySocket final : public IDatagramSocket {
    struct Link;
    std::unique_ptr<Link> link;
    explicit RelaySocket(std::unique_ptr<Link>);
    static std::unique_ptr<RelaySocket> Connect(Endpoint,std::string,std::string&);
public:
    ~RelaySocket() override;
    static std::unique_ptr<RelaySocket> Host(const Endpoint&,std::string&);
    static std::unique_ptr<RelaySocket> Join(const Endpoint&,const std::string&,std::string&);
    static bool NormalizeCode(const std::string&,std::string&);
    std::shared_ptr<const RelayState> State() const;
    bool SendTo(const Endpoint&,const uint8_t*,size_t) override;
    int RecvFrom(Endpoint&,uint8_t*,size_t) override;
};
}
