// Native clothbundle actions change the local outfit. Only the state of the
// world bundle travels over the network. No peer command equips the player.
void Session::ReceiveWardrobe(const MsgWardrobe& m) {
    if (!IsSynced() || m.epoch!=m_Epoch || !m.id) return;
    const bool host=m_Role==SessionRole::Host;
    const bool close=m_HaveRemoteAvatar && m_TickNow-m_LastPeerFrame<1.5;
    if (m.op==MsgWardrobe::Drop) {
        if (m_Suits.size()>=128 || m_Suits.contains(m.id)) return;
        if (host && (!(m.id&0x80000000u) || !close || !(Distance(m.xf.pos,m_RemoteAvatarLast.pos)<=6.f))) return;
        if (host && !m_Conn->SendReliable(MsgType::Wardrobe,Encode(m))) return;
        m_Suits[m.id]=m;
        m_World.TrackBundle(m,true);
        if (!host && (m.id&0x80000000u)) m_NextSuit=std::max(m_NextSuit,m.id&0x7fffffffu);
    } else if (m.op==MsgWardrobe::Consume) {
        const auto it=m_Suits.find(m.id);
        if (it==m_Suits.end()) return;
        if (host && (!close || !(Distance(it->second.xf.pos,m_RemoteAvatarLast.pos)<=4.f) ||
            !m_Conn->SendReliable(MsgType::Wardrobe,Encode(m)))) return;
        m_World.ForgetBundle(m.id,true);
        m_Suits.erase(it);
    }
}

void Session::UpdateWardrobe(const OutfitDesc& current,bool changed) {
    m_World.TickBundles();
    m_NearSuit=0;
    Transform here;
    if (m_LocalUnavailable || !m_World.GetLocalAvatar(here)) return;
    const bool host=m_Role==SessionRole::Host;
    if (changed && m_TickNow>=m_SuitReady && current.repositoryId!=m_LastSentOutfit.repositoryId) {
        // The native action can select a different character variant of the same kit.
        // Prefer an exact variant, then the nearest bundle of that repository.
        uint32_t nearest=0;
        float best=10.f;
        for (const auto& [id,p] : m_Suits) {
            const float d=Distance(here.pos,p.xf.pos);
            if (p.outfit.repositoryId!=current.repositoryId || !(d<=2.7f)) continue;
            const float score=d+(p.outfit==current?0.f:3.f);
            if (score<best) { nearest=id; best=score; }
        }
        if (nearest && m_Conn->SendReliable(MsgType::Wardrobe,Encode(MsgWardrobe{m_Epoch,nearest,MsgWardrobe::Consume}))) {
            m_World.ForgetBundle(nearest,false);
            m_Suits.erase(nearest);
        }
        if (!m_LastSentOutfit.repositoryId.empty() && m_Suits.size()<128) {
            MsgWardrobe pile;
            pile.epoch=m_Epoch;
            pile.id=(++m_NextSuit&0x7fffffffu) | (host?0u:0x80000000u);
            pile.xf=here;
            pile.outfit=m_LastSentOutfit;
            if (m_Conn->SendReliable(MsgType::Wardrobe,Encode(pile))) {
                m_Suits[pile.id]=pile;
                m_World.TrackBundle(pile,false);
            }
        }
    }
    m_SuitDistance=12.f;
    for (const auto& [id,p] : m_Suits) {
        const float d=Distance(here.pos,p.xf.pos);
        if (p.outfit.repositoryId!=current.repositoryId && (d<m_SuitDistance || (d==m_SuitDistance && id>m_NearSuit)) &&
            m_World.BundleReady(id)) {
            m_NearSuit=id; m_SuitDistance=d;
        }
    }
    if (m_NearSuit) m_SuitTitle=m_World.SuitTitle(m_Suits.at(m_NearSuit).outfit);
}
