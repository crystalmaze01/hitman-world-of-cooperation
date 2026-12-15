// Private mod sidecar. The original save is read by the game only.
// Validate all sections before any change to the world, epoch or player.
namespace {
uint32_t SaveChecksum(const std::vector<uint8_t>& bytes, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ bytes[i]) * 16777619u;
    return h;
}
}

std::vector<uint8_t> Session::CaptureSave() const {
    Transform local;
    if (m_Role != SessionRole::Host || !IsSynced() || !m_HaveRemoteAvatar ||
        m_TickNow - m_LastPeerFrame > 2.0 || !m_World.GetLocalAvatar(local)) return {};
    ByteWriter w;
    w.U32(0x31534348); w.U32(kProtocolVersion);
    MsgSceneInfo{1,m_World.CurrentScene()}.Write(w);
    WriteTransform(w,local); WriteTransform(w,m_RemoteAvatarLast);
    w.U32(m_WorldRevision);
    for (const auto& domain : m_Committed) {
        w.U32(static_cast<uint32_t>(domain.size()));
        for (const auto& [key,e] : domain) e.Write(w);
    }
    w.U32(static_cast<uint32_t>(m_Suits.size()));
    for (const auto& [id,pile] : m_Suits) pile.Write(w);
    w.U32(static_cast<uint32_t>(m_Devices.size()));
    for (const auto& [key,d] : m_Devices) d.Write(w);
    w.U32(static_cast<uint32_t>(m_BodyStates.size()));
    for (const auto& [id,type] : m_BodyStates) { w.U64(id); w.U8(type == MsgType::NpcDied ? 1 : 0); }
    w.U32(static_cast<uint32_t>(m_Deposits.size()));
    for (const auto& [id,pose] : m_Deposits) pose.Write(w);
    auto receipts=m_World.NativeReceipts();
    std::erase_if(receipts,[&](uint64_t key) {
        const auto it=m_Devices.find(key);
        return it==m_Devices.end() || it->second.kind!=DeviceKind::Investigation || !it->second.active;
    });
    if (!receipts.empty()) {
        std::sort(receipts.begin(),receipts.end());
        w.U32(0x31504352); // RCP1, optional local native receipts
        w.U32(static_cast<uint32_t>(receipts.size()));
        for (auto key:receipts) w.U64(key);
    }
    w.U32(SaveChecksum(w.Data(),w.Size()));
    return w.Data();
}

bool Session::LoadSave(const std::vector<uint8_t>& data, bool apply, bool explicitSlot) {
    if (m_Role != SessionRole::Host || !m_LocalInScene || !m_World.IsInScene() ||
        data.size() < 64 || data.size() > 1024 * 1024) return false;
    ByteReader r(data);
    uint32_t magic = 0, version = 0, rev = 0, count = 0, hash = 0;
    MsgSceneInfo level;
    Transform local, host, peer;
    if (!r.U32(magic) || magic != 0x31534348 || !r.U32(version) || (version < 25 || version > kProtocolVersion) ||
        !level.Read(r,version<30) || !level.scene.SameAs(m_World.CurrentScene()) ||
        !ReadTransform(r,host) || !ReadTransform(r,peer) || !r.U32(rev) ||
        !m_World.ReadRestorePosition(local) || (!explicitSlot && !(Distance(host.pos,local.pos) <= 1.25f))) return false;
    decltype(m_Committed) world;
    decltype(m_Devices) devices;
    decltype(m_BodyStates) bodies;
    for (size_t domain = 0; domain < 3; ++domain) {
        if (!r.U32(count) || count > 4096) return false;
        for (uint32_t i = 0; i < count; ++i) {
            MsgItem e;
            if (!e.Read(r,version==25) || (version<48 && e.change.Transferred()) || !e.revision || e.revision > rev || Domain(e.change) != domain ||
                !world[domain].emplace(e.change.id,e).second) return false;
        }
    }
    decltype(m_Suits) suits;
    if (version != 25) {
        if (!r.U32(count) || count > 128) return false;
        for (uint32_t i=0;i<count;++i) {
            MsgWardrobe pile;
            if (!pile.Read(r) || pile.op != MsgWardrobe::Drop || !suits.emplace(pile.id,pile).second) return false;
        }
    }
    if (!r.U32(count) || count > 2048) return false;
    for (uint32_t i = 0; i < count; ++i) {
        MsgSceneDevice d;
        if (!d.Read(r) || (d.kind==DeviceKind::HandIn && d.first &&
                (version<48 || d.second>=d.revision || !world[0].contains(d.first) ||
                 world[0].at(d.first).revision<=d.second)) ||
            d.kind==DeviceKind::StoryChoice || (version<40 && d.kind==DeviceKind::ActorKeyword) || (version<39 && d.kind==DeviceKind::ActorVariation) || (version<35 && d.kind==DeviceKind::StoryRoute) || (version<34 && d.kind==DeviceKind::HandIn) || !d.revision || d.revision > rev || d.flush || d.Pulse() ||
            !devices.emplace(d.key,d).second) return false;
    }
    if (!r.U32(count) || count > 4096) return false;
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t id;
        uint8_t dead;
        if (!r.U64(id) || !id || !r.U8(dead) || dead > 1 ||
            !bodies.emplace(id,dead ? MsgType::NpcDied : MsgType::NpcKnockedOut).second) return false;
    }
    decltype(m_Deposits) poses;
    if (!r.U32(count) || count > 512) return false;
    for (uint32_t i = 0; i < count; ++i) {
        MsgVictimPose p;
        if (!p.Read(r) || !p.id || !(p.flags & MsgVictimPose::Dumping) || p.body.pose.rotations.empty() ||
            !poses.emplace(p.id,p).second) return false;
    }
    std::vector<uint64_t> receipts;
    if (r.Remaining()>sizeof(uint32_t)) {
        uint32_t tag;
        if (version<34 || !r.U32(tag) || tag!=0x31504352 || !r.U32(count) || count>devices.size()) return false;
        for (uint32_t i=0;i<count;++i) {
            uint64_t key;
            if (!r.U64(key) || !key || (!receipts.empty() && key<=receipts.back())) return false;
            const auto it=devices.find(key);
            if (it==devices.end() || it->second.kind!=DeviceKind::Investigation || !it->second.active) return false;
            receipts.push_back(key);
        }
    }
    if (!r.U32(hash) || r.Remaining() || hash != SaveChecksum(data,data.size()-4)) return false;
    if (!apply) return true;

    // A native callback may clear the scene inside either reset. Retire
    // synchronization once and do not resurrect that scene on return.
    const auto oldEpoch=m_Epoch;
    ResetSceneState();
    const auto visit=m_PresentationVisit;
    const auto live=[&] { return m_Role==SessionRole::Host && m_Epoch==oldEpoch &&
        m_PresentationVisit==visit && m_LocalInScene && m_World.IsInScene(); };
    if (!live()) return false;
    ClearJournal();
    if (!live()) return false;
    if (!++m_Epoch) ++m_Epoch;
    m_PeerReadyEpoch = 0;
    m_WorldRevision = rev;
    m_Suits.swap(suits);
    for (const auto& [id,pile] : m_Suits) m_NextSuit=std::max(m_NextSuit,id & 0x7fffffffu);
    for (size_t i = 0; i < 3; ++i) {
        m_Committed[i].swap(world[i]);
        for (auto& [id,e] : m_Committed[i]) e.epoch = m_Epoch;
    }
    const auto restoredEpoch=m_Epoch;
    const auto current=[&]{return m_Role==SessionRole::Host && m_LocalInScene &&
        m_Epoch==restoredEpoch && m_PresentationVisit==visit && m_World.IsInScene();};
    m_Devices.swap(devices);
    // The local native save already contains these dispatches. A peer entering
    // fresh still receives the full authoritative journal. No native pointers are persisted.
    m_World.RestoreNativeReceipts(receipts);
    if (!current()) return false;
    m_BodyStates.swap(bodies);
    m_Deposits.swap(poses);
    for (auto& [id,pose] : m_Deposits) {
        pose.body.epoch = m_Epoch;
        if (BodyHidden(id)) {
            const auto stable=pose;
            m_World.StoreDepositPose(stable);
            if (!current()) return false;
        }
    }
    // Match reconnect ordering on the host as well. A script result can
    // unlock the next objective synchronously. Hash order is not story order.
    std::vector<MsgSceneDevice> restoreDevices;
    restoreDevices.reserve(m_Devices.size());
    for (auto& [key,d] : m_Devices) {
        d.epoch=m_Epoch;
        restoreDevices.push_back(d);
    }
    std::sort(restoreDevices.begin(),restoreDevices.end(),[](const auto& a,const auto& b) {
        if (a.RestoreOrder()!=b.RestoreOrder()) return a.RestoreOrder()<b.RestoreOrder();
        return a.revision<b.revision;
    });
    for (const auto& d:restoreDevices) {
        if (d.kind==DeviceKind::StoryRoute) m_World.RestoreStoryRoute(d);
        if (!current()) return false;
        TrackEvacuation(d);
        ApplyCommittedDevice(d);
        if (!current()) return false;
    }
    ProjectDeviceFacts(m_TickNow);
    if (!current()) return false;
    for (const auto& [id,type] : m_BodyStates) {
        m_RestoreDown.push_back({m_Epoch,id});
        if (type == MsgType::NpcDied) m_HostNpcAlive[id] = false;
        else m_KnownDown.insert(id);
    }
    m_ResumeSelf = host;
    m_ResumePeer = peer;
    m_HaveResume=true;
    ArmPlacement();
    WatchPlacedJournal();
    RestorePlacedObjects();
    if (!current()) return false;
    Log(LogLevel::Info,"save","loaded coop snapshot revision=%u devices=%zu bodies=%zu",rev,m_Devices.size(),m_BodyStates.size());
    return true;
}

void Session::ArmPlacement() {
    m_MoveSelf=true;
    m_ConfirmMove=false;
    m_ResumeUntil=m_NextMoveCheck=0;
}

void Session::RestorePositions(double now) {
    if (m_WaitingLoad) return;
    if (m_MoveSelf && m_LocalInScene && m_World.IsInScene() && now>=m_NextMoveCheck) {
        if (m_Role==SessionRole::Client && (m_State!=SessionState::Connected ||
            m_HostScene.Empty() || !m_World.CurrentScene().SameAs(m_HostScene))) {
            m_ResumeUntil=0;
            return;
        }
        if (!m_ResumeUntil) m_ResumeUntil=now+(m_Role==SessionRole::Client && m_World.RescueHealth()==0 ? 75. : 30.);
        const auto visit=m_PresentationVisit;
        const auto target=m_ResumeSelf;
        if (now>m_ResumeUntil) {
            m_MoveSelf=false;
            if (m_Role==SessionRole::Client) {
                Fail("Save position unavailable. Enter the host mission and reconnect.");
                return;
            }
            // Native load already put the host at the original game position.
            m_World.Notify("Using native host save position.");
            SendSceneInfo();
        } else if (m_Role==SessionRole::Client && (m_DeathReload || m_World.RescueHealth()==0)) {
            // Moving a dead body cannot clear a native failed-contract menu.
            // Only a verified host checkpoint in this location can request it.
            m_NextMoveCheck=now+.25;
            if (!m_DeathReload && m_DeathEpoch!=m_Epoch) {
                m_DeathReload=true;
                m_DeathEpoch=m_Epoch;
                m_ConfirmMove=false;
                Log(LogLevel::Info,"save","guest recovery needs a fresh scene epoch=%u",m_Epoch);
                m_World.RestartMission();
                return;
            }
        } else if (!m_ConfirmMove) {
            const bool placed=m_World.RestorePlayer(target);
            if (visit!=m_PresentationVisit || !m_MoveSelf) return;
            m_ConfirmMove=placed;
            m_NextMoveCheck=now+(placed ? .05 : .15);
        } else {
            // A successful setter during an intro is not evidence that the
            // engine kept the transform. Reacquire on a subsequent tick.
            Transform observed;
            const bool arrived=m_World.ReadRestorePosition(observed) && Distance(observed.pos,target.pos)<.65f;
            if (visit!=m_PresentationVisit || !m_MoveSelf) return;
            m_ConfirmMove=false;
            m_NextMoveCheck=now+.15;
            if (arrived) {
                m_MoveSelf=false;
                Log(LogLevel::Info,"save","confirmed %s position epoch=%u",m_Role==SessionRole::Host?"host":"guest",m_Epoch);
                if (m_Role==SessionRole::Host) SendSceneInfo();
                m_World.Notify(Woc::Text("Позиция из сохранения восстановлена.","Co-op save position restored."));
            }
        }
    }
    if (m_Role != SessionRole::Host || !IsSynced()) return;
    for (int i = 0; i < 24 && !m_RestoreDown.empty() && m_Conn->Stats().reliablePending < 96; ++i) {
        const auto& d = m_RestoreDown.back();
        if (!m_Conn->SendReliable(m_BodyStates.at(d.id),Encode(d))) break;
        m_RestoreDown.pop_back();
    }
}
