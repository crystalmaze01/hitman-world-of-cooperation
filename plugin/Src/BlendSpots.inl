// Static HIPS (Hide In Plain Sight) instances only. Parent paths include the
// scene brick, so benches sharing a blueprint still have independent owners.
namespace {
struct BlendLink { uint64_t hand,accessory,mesh; };
constexpr BlendLink kBlendLinks[]={
    {0x01D22476554DCBFAull,0x74B83E1203437E33ull,0xCA8D86362A95AEB0ull}, // mop_a
    {0xE97D6E2FA5C4B3DFull,0xD34DEC079283F0DAull,0xCA8D86362A95AEB0ull}, // mop_a
    {0x24A2EDED1C59C59Dull,0x538CC5904285B614ull,0x5EB395B1ECFAFF2Dull}, // kitchen_spoon_a
    {0x22EE4FD78012919Cull,0x78972F2E47B5E5C9ull,0xF16880E13A5F0727ull}, // leaf_rake_a
    {0xAF84D0A31EC04FEAull,0x950E85E639842ABBull,0x9E346EE5EF8EBDB0ull}, // rake_a
    {0x3E99BBEC2E439032ull,0x85B4DC51F798433Bull,0x66130179BEDC2879ull}, // binoculars_a
    {0x2E403D0BC8CC2D66ull,0x1E32F25228D899D1ull,0xF90A3F6EFDD99A5Bull}, // clipboard_raccoon
    {0x50BBD89A1E61C64Aull,0x3ABE5D2C73D5D343ull,0x9B8A1B012D51C664ull}, // pencil_a
    {0x26758ECF2A484BAFull,0xE0D004564C6C00F9ull,0xCA8D86362A95AEB0ull}, // gamescontrollers_a
    {0xEBFB3DDE27B4DD8Cull,0x2A1FD2788C8D21B9ull,0xBA47FEE71C7AE1C3ull}, // sponge_b_00
    {0x7BFE49EAE5B0774Eull,0x6C032D584FF71B65ull,0x6AFAEBE309625A53ull}, // newspaper
    {0x4265101C3278816Eull,0xAC1999C734EF4D8Bull,0xDFABFE3EEDB38B96ull}, // magazine_b_right
    {0xA62E81BB1D3DE455ull,0x629119151AC9131Aull,0x2ACE09C1A2113B24ull}, // magazine_b_left
    {0xAFCD9FCA6485EB6Bull,0x4B9B059B36C28DF9ull,0x7E1118EF2807CC43ull}, // tablet_iago
    {0x772A7C7E4DF9DE05ull,0x825F6D037E31E9F6ull,0x7E1118EF2807CC43ull}, // tablet_iago
    {0x6B931C38B5653805ull,0x27E26452C1A53369ull,0x9B8A1B012D51C664ull}, // pencil_a
    {0xC12AD18FE26F94D3ull,0xEC3C696792810B25ull,0xBC0FF2B1DB62D334ull}, // clipboard_a
    {0x6EE210DA52318C24ull,0x8AFF02B698F4B5D5ull,0x2953188D211CC20Bull}, // clothwipe_a
    {0x8A7BA82AB067A198ull,0x5FA9782E36ECECE2ull,0x2953188D211CC20Bull}, // clothwipe_a
    {0xE9F58B8728A37DB6ull,0x517F8B4F1922AA88ull,0x2953188D211CC20Bull}, // clothwipe_a
    {0x5D8746DD5C2C20DFull,0x2E90D4FAE7041DCBull,0xF6DECA32180029ECull}, // clipboard_safetyprotocol
    {0xCCDBED1232CEF689ull,0x8EBBEC57952CF977ull,0x9B8A1B012D51C664ull}, // pencil_a
    {0x93A861584CB1EFA6ull,0xCAE87B9DC9123E8Full,0x1C48466A91A96DA3ull}, // paintroller
    {0xA7B65FC0E56040AAull,0x0149C9BC2CE6E819ull,0x66130179BEDC2879ull}, // camera_a
    {0xEAC4B7718C16228Full,0xFA044F1A79BFBB93ull,0x7689B6265AF38529ull}, // kitchen_spoon_b
};
}
void SdkWorld::IndexBlend(uint64_t group,uint64_t parent,uint64_t id,const ZEntityRef& ref) {
    switch (id) {
    case 0xA8D95F469E13B9E5ull: // AccessoryItemCore.Attached, for a join during the activity
        Indexed(m_BlendProps,group).attachment=ref;
        return;
    case 0x4D8F495A6EA4AAEFull: { // HM5DisguiseSafeZone
        auto& s=Indexed(m_BlendSpots,parent);
        s.zone=ref; s.group=group;
        return;
    }
    case 0x570FFF9340DB3EE3ull: Indexed(m_BlendSpots,parent).inUse=ref; return;
    case 0x4A5C3904985BE106ull: // PB_Action in this helper only
        if (parent==DeviceChild(group,0x30DBB6392184D397ull)) Indexed(m_BlendSpots,group).action=ref;
        return;
    case 0xCA8D86362A95AEB0ull:
    case 0x5EB395B1ECFAFF2Dull:
    case 0xF16880E13A5F0727ull:
    case 0x9E346EE5EF8EBDB0ull:
    case 0x66130179BEDC2879ull:
    case 0xF90A3F6EFDD99A5Bull:
    case 0x9B8A1B012D51C664ull:
    case 0xBA47FEE71C7AE1C3ull:
    case 0x6AFAEBE309625A53ull:
    case 0xDFABFE3EEDB38B96ull:
    case 0x2ACE09C1A2113B24ull:
    case 0x7E1118EF2807CC43ull:
    case 0xBC0FF2B1DB62D334ull:
    case 0x2953188D211CC20Bull:
    case 0xF6DECA32180029ECull:
    case 0x1C48466A91A96DA3ull:
    case 0x7689B6265AF38529ull:
        // The hand action may occur before or after its accessory in a brick.
        // Match both parent and child, never the first nearby visible mesh.
        for (auto link:kBlendLinks) if (link.mesh==id && DeviceChild(group,link.accessory)==parent) {
            Indexed(m_BlendProps,parent).mesh=ref;
            return;
        }
        return;
    default: break;
    }
    // Fast reject unrelated entities during the large scene walk.
    switch (id) {
    case 0x01D22476554DCBFAull:
    case 0xE97D6E2FA5C4B3DFull:
    case 0x24A2EDED1C59C59Dull:
    case 0x22EE4FD78012919Cull:
    case 0xAF84D0A31EC04FEAull:
    case 0x3E99BBEC2E439032ull:
    case 0x2E403D0BC8CC2D66ull:
    case 0x50BBD89A1E61C64Aull:
    case 0x26758ECF2A484BAFull:
    case 0xEBFB3DDE27B4DD8Cull:
    case 0x7BFE49EAE5B0774Eull:
    case 0x4265101C3278816Eull:
    case 0xA62E81BB1D3DE455ull:
    case 0xAFCD9FCA6485EB6Bull:
    case 0x772A7C7E4DF9DE05ull:
    case 0x6B931C38B5653805ull:
    case 0xC12AD18FE26F94D3ull:
    case 0x6EE210DA52318C24ull:
    case 0x8A7BA82AB067A198ull:
    case 0xE9F58B8728A37DB6ull:
    case 0x5D8746DD5C2C20DFull:
    case 0xCCDBED1232CEF689ull:
    case 0x93A861584CB1EFA6ull:
    case 0xA7B65FC0E56040AAull:
    case 0xEAC4B7718C16228Full:
        break;
    default: return;
    }
    for (auto link:kBlendLinks) if (link.hand==id) {
        const auto key=DeviceChild(parent,link.accessory);
        auto& prop=Indexed(m_BlendProps,key);
        prop.group=parent;
        m_BlendHands[ref.m_pObj]=key;
        break;
    }
}

void SdkWorld::BindBlend(std::vector<WorldScript::Watched>& watch) {
    std::unordered_set<void*> native;
    std::unordered_map<uint64_t,uint64_t> groups;
    for (auto& [key,s]:m_BlendSpots) if (s.zone && s.action && s.inUse) {
        m_BlendZones[s.zone.m_pObj]=key;
        m_BlendZones[s.inUse.m_pObj]=key;
        native.insert(s.action.m_pObj);
        m_BlendTokens.emplace(coop::blend::Token(key),BlendBinding{key,0});
        if (!groups.emplace(s.group,key).second) groups[s.group]=0;
    }
    size_t bound=0;
    for (auto& [id,p]:m_BlendProps) {
        auto group=groups.find(p.group);
        if (!p.mesh || group==groups.end() || !group->second || !p.mesh.QueryInterface<ZSpatialEntity>()) continue;
        const auto key=group->second;
        if (m_BlendTokens.emplace(coop::blend::Token(key,id),BlendBinding{key,id}).second) {
            m_BlendSpots.at(key).props.push_back(id);
            ++bound;
        }
    }
    // Never replay the remote player's activation on our own 47.
    if (Globals::HM5ActionManager) for (auto* a:Globals::HM5ActionManager->m_Actions) if (a) {
        ZEntityRef ref; a->GetID(ref);
        if (native.contains(ref.m_pObj)) for (const auto& sub:a->m_aSubactions)
            if (sub.m_entityRef) native.insert(sub.m_entityRef.m_pObj);
    }
    for (auto& w:watch) if (native.contains(w.object)) w.shared=false;
    CoopLog::Fmt(coop::LogLevel::Info,"blend","P29.15 spots=%zu props=%zu",m_BlendZones.size()/2,bound);
}

bool SdkWorld::BlendSignal(void* obj,uint32_t pin,bool input) {
    if (auto hand=m_BlendHands.find(obj); hand!=m_BlendHands.end()) {
        auto& p=m_BlendProps.at(hand->second);
        if (input && (pin==Hash::Crc32("AttachRightHand",15) || pin==Hash::Crc32("AttachLeftHand",14))) {
            p.attached=true; p.moved=false; // native attachment has taken over
        } else if (input && (pin==Hash::Crc32("Detach",6) || pin==Hash::Crc32("DetachAndHide",13) || pin==Hash::Crc32("ResetToDetachPoint",18)))
            p.attached=false;
        return true;
    }
    const auto entry=m_BlendZones.find(obj);
    if (entry==m_BlendZones.end()) return false;
    const auto key=entry->second;
    const auto& s=m_BlendSpots.at(key);
    const auto signal=static_cast<ZHMPin>(pin);
    const bool latch=obj==s.inUse.m_pObj;
    const bool enter=latch ? (input?pin==Hash::Crc32("SetTrue",7):signal==ZHMPin::OnTrue) :
        (!input && (signal==ZHMPin::OnEntering || signal==ZHMPin::OnEntered));
    const bool left=latch ? (input?pin==Hash::Crc32("SetFalse",8):signal==ZHMPin::OnFalse) :
        (!input && signal==ZHMPin::OnLeft);
    if (enter && key!=m_BlendOwn) {
        coop::Transform player;
        if (GetLocalAvatar(player)) {
            m_BlendOwn=key; m_BlendStart=player.pos; m_BlendYield=false;
            m_BlendPoll=m_Now+.6;
        }
    } else if (left && key==m_BlendOwn) {
        for (auto id:s.props) m_BlendProps.at(id).attached=false;
        m_BlendOwn=0; m_BlendYield=false;
    }
    return true;
}

bool SdkWorld::ReadBlend(coop::MsgAvatarState& state) const {
    if (!m_InScene || !m_DoorsFound || !WorldScript::Shared() || !m_BlendOwn ||
        state.incapacitated || state.downId || !coop::blend::Near(state.xf.pos,m_BlendStart)) return false;
    const auto& spot=m_BlendSpots.at(m_BlendOwn);
    state.receiver=coop::blend::Token(m_BlendOwn);
    state.heldLocal={};
    // Alternate active accessories (e.g. clipboard and pencil) using the
    // existing P29 optional transform. A bare lease needs no prop.
    for (size_t i=0;i<spot.props.size();++i) {
        const auto id=spot.props[m_BlendCursor++%spot.props.size()];
        const auto& p=m_BlendProps.at(id);
        if (!p.attached || !p.mesh) continue;
        if (auto* mesh=p.mesh.QueryInterface<ZSpatialEntity>()) {
            const auto xf=ToTransform(mesh->GetObjectToWorldMatrix());
            if (!coop::blend::Near(xf.pos,state.xf.pos)) continue;
            state.receiver=coop::blend::Token(m_BlendOwn,id);
            state.heldLocal=Rebase(xf,state.xf,{});
            break;
        }
    }
    return true;
}

void SdkWorld::ReceiveBlend(const coop::MsgAvatarState& state) {
    auto entry=m_BlendTokens.find(state.receiver);
    if (!m_InScene || !m_DoorsFound || !WorldScript::Shared() || state.incapacitated || state.downId ||
        entry==m_BlendTokens.end()) {
        m_BlendPeer={};
        return;
    }
    const auto [key,id]=entry->second;
    m_BlendPeer.Accept(key,m_Now);
    if (id) {
        auto& p=m_BlendProps.at(id);
        p.local=state.heldLocal; p.seen=m_Now;
    } else for (auto k:m_BlendSpots.at(key).props) m_BlendProps.at(k).seen=-100;
}

void SdkWorld::ReleaseBlend() {
    m_BlendPeer={};
    if (!m_BlendLocked) return;
    const auto key=std::exchange(m_BlendLocked,uint64_t{0});
    auto where=m_BlendSpots.find(key);
    if (where==m_BlendSpots.end()) return;
    auto& spot=where->second;
    const bool live=m_InScene && m_DoorsFound;
    for (auto id:spot.props) {
        auto& p=m_BlendProps.at(id);
        p.seen=-100;
        if (std::exchange(p.moved,false) && live && !p.attached && p.mesh) {
            if (auto* mesh=p.mesh.QueryInterface<ZSpatialEntity>()) {
                mesh->SetObjectToWorldMatrixFromEditor(ToMatrix(p.rest));
                if (!p.visible && mesh->m_bVisible) p.mesh.SetProperty("m_bVisible",false);
            }
        }
    }
    // Only undo a Disable issued by this mod during the same live scene.
    if (std::exchange(spot.masked,false) && live && spot.action)
        spot.action.SignalInputPin(ZString("Enable"));
}

void SdkWorld::UpdateBlend() {
    if (!m_InScene || !m_DoorsFound) return;
    // A session or a restored save may start after the native entry signals.
    // Recover only from this game's InUse latch, never from mere proximity.
    if (!m_BlendOwn && WorldScript::Shared() && m_Now>=m_BlendPoll) {
        m_BlendPoll=m_Now+1.;
        for (auto& [k,s]:m_BlendSpots) if (s.zone && s.action && s.inUse &&
            StoryBit(s.inUse)==StoryState::Set) {
            BlendSignal(s.inUse.m_pObj,Hash::Crc32("SetTrue",7),true);
            if (m_BlendOwn==k) for (auto id:s.props) {
                auto& p=m_BlendProps.at(id);
                if (p.attachment && StoryBit(p.attachment)==StoryState::Set) {
                    p.attached=true; p.moved=false;
                }
            }
            break;
        }
    }
    if (m_BlendOwn && m_Now>=m_BlendPoll) {
        m_BlendPoll=m_Now+.25;
        coop::Transform me;
        auto& spot=m_BlendSpots.at(m_BlendOwn);
        if (StoryBit(spot.inUse)==StoryState::Clear ||
            (GetLocalAvatar(me) && !coop::blend::Near(me.pos,m_BlendStart))) {
            for (auto id:spot.props) m_BlendProps.at(id).attached=false;
            m_BlendOwn=0; m_BlendYield=false;
        }
    }
    const auto key=m_BlendPeer.Active(m_Now,WorldScript::Shared());
    if (key!=m_BlendLocked) {
        const auto next=m_BlendPeer;
        ReleaseBlend();
        if (!key) return;
        m_BlendPeer=next;
        m_BlendLocked=key;
    }
    if (!key) return;
    auto& spot=m_BlendSpots.at(key);
    if (key==m_BlendOwn) {
        // Simultaneous entry before either sample arrived: host wins.
        // Leave via the native animation. Never move a locally held mesh.
        if (!m_BlendYield && m_BlendPeer.ShouldLeave(m_BlendOwn,m_RouteHost,m_Now) && spot.zone) {
            m_BlendYield=true;
            spot.zone.SignalInputPin(ZString("ExitSafeZone"));
        }
        return;
    }
    if (!spot.masked && spot.action && Globals::HM5ActionManager) {
        for (auto* a:Globals::HM5ActionManager->m_Actions) if (a) {
            ZEntityRef ref; a->GetID(ref);
            if (ref.m_pObj!=spot.action.m_pObj) continue;
            if (a->m_bVisible) {
                spot.masked=true;
                spot.action.SignalInputPin(ZString("Disable"));
            }
            break;
        }
    }
    auto* player=m_Partner && !m_PartnerHidden ? m_Partner.QueryInterface<ZSpatialEntity>() : nullptr;
    for (auto id:spot.props) {
        auto& p=m_BlendProps.at(id);
        if (!p.mesh || p.attached) continue;
        auto* mesh=p.mesh.QueryInterface<ZSpatialEntity>();
        if (!mesh) continue;
        if (coop::blend::Display(m_Now,p.seen,player!=nullptr,p.attached)) {
            const auto body=ToTransform(player->GetObjectToWorldMatrix());
            if (!p.moved) {
                p.rest=ToTransform(mesh->GetObjectToWorldMatrix());
                p.visible=mesh->m_bVisible;
                p.moved=true;
            }
            mesh->SetObjectToWorldMatrixFromEditor(ToMatrix(Rebase(p.local,{},body)));
            if (!mesh->m_bVisible) p.mesh.SetProperty("m_bVisible",true);
        } else if (p.moved) {
            mesh->SetObjectToWorldMatrixFromEditor(ToMatrix(p.rest));
            if (!p.visible && mesh->m_bVisible) p.mesh.SetProperty("m_bVisible",false);
            p.moved=false;
        }
    }
}
