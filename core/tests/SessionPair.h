#pragma once
#include <functional>
#include "FakeWorld.h"
#include "SimNetwork.h"

namespace coop {
static const Endpoint c_HostEp { 0x0A000001, kDefaultPort };
static const Endpoint c_ClientEp { 0x0A000002, 50000 };

// Two players on a simulated network, stepped at 60 Hz.
struct Duo {
    explicit Duo(uint32_t p_Seed, SessionConfig p_HostCfg = {}, SessionConfig p_ClientCfg = {}) :
        net(SimNetwork::Create(p_Seed)),
        hostWorld("host"),
        clientWorld("client"),
        host(hostWorld, WithName(p_HostCfg, "Host")),
        client(clientWorld, WithName(p_ClientCfg, "Client")) {}

    static SessionConfig WithName(SessionConfig c, const char* n) {
        if (c.playerName == "Agent")
            c.playerName = n;

        return c;
    }

    void Start() {
        host.Host(net->Open(c_HostEp));
        client.Join(net->Open(c_ClientEp), c_HostEp, t);
    }

    void Step(double p_Seconds, bool p_MoveNpcs = true) {
        const double s_End = t + p_Seconds;

        while (t < s_End) {
            t += dt;
            net->SetTime(t);

            if (p_MoveNpcs) {
                hostWorld.StepNpcs(static_cast<float>(dt));
                clientWorld.StepNpcs(static_cast<float>(dt));
            }

            if (onStep) onStep(t);

            host.Tick(t, static_cast<float>(dt));
            client.Tick(t, static_cast<float>(dt));
        }
    }

    // Runs until both sides report sync, up to p_Max seconds.
    bool StepUntilSynced(double p_Max) {
        const double s_End = t + p_Max;

        while (t < s_End) {
            Step(dt);

            if (host.Synced() && client.Synced())
                return true;
        }

        return false;
    }

    void HostLoads(const SceneDesc& s, int npcs) {
        hostWorld.LoadScene(s, npcs, 0.f);
        host.OnLocalSceneLoaded();
    }

    void ClientLoads(const SceneDesc& s, int npcs, float phase) {
        clientWorld.LoadScene(s, npcs, phase);
        client.OnLocalSceneLoaded();
    }

    std::shared_ptr<SimNetwork> net;
    FakeWorld hostWorld, clientWorld;
    Session host, client;
    double t = 0.0;
    double dt = 1.0 / 60.0;
    std::function<void(double)> onStep;
};

} // namespace coop
