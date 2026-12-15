// Same item type, no second pickup. The request names only a known local
// repository entry. Neither resource paths nor engine handles come from a peer.
bool SdkWorld::UseModelSlot(const ZEntityRef& ref) const {
    if (m_UseSlots.empty()) return false;
    const auto it=m_UseSlots.find(ref.m_pObj);
    return it!=m_UseSlots.end() && ref->GetType() && ref->GetType()->m_nEntityID==it->second;
}

coop::ProjectionResult SdkWorld::ResolveUseModel(const coop::MsgSceneDevice& state,ZEntityRef& local) {
    using R=coop::ProjectionResult;
    const auto visit=m_MissionEventEpoch.Capture();
    const auto fingerprint=state.second&~7ULL;
    if (!m_MissionEventEpoch.Accepts(visit) || !m_InScene || m_SceneClearing) return R::AwaitingBinding;
    const auto match=std::find_if(m_UseModels.begin(),m_UseModels.end(),[&](const auto& model) {
        return model.visit==visit && model.source==state.key && model.item==state.first &&
            model.fingerprint==fingerprint;
    });
    if (match!=m_UseModels.end()) {
        // Resolve through a fresh inventory publication, never through an
        // earlier callback's pointer. A reused slot is not the same item.
        if (match->ready) {
            const auto view=WorldItems();
            for (auto it=view.begin;it!=view.end;++it) {
                if (it->m_entityRef.m_pObj!=match->slot || !ItemUsable(*it)) continue;
                const auto ref=it->m_entityRef;
                const auto* item=ref.QueryInterface<ZHM5Item>();
                if (!item || ref->GetType()->m_nEntityID!=match->entity ||
                    UseFingerprint(ItemRepository(item))!=fingerprint || Owner47().Has(item->m_pOwner))
                    return R::Conflict;
                local=ref;
                return R::Confirmed;
            }
        }
        return m_Now-match->asked<10. ? R::AwaitingEntity : R::Unconfirmed;
    }
    static constexpr const char* catalog[]={
#include "UseCatalog.inl"
    };
    const char* selected=nullptr;
    for (const char* id:catalog) {
        if (UseFingerprint(id)!=fingerprint) continue;
        if (selected) return R::Conflict;
        selected=id;
    }
    if (!selected) return R::AwaitingBinding;
    if (m_UseModels.size()>=32) return R::Unconfirmed;
    if (!m_Partner || !m_PartnerActor || !m_PartnerActor->m_pInventoryHandler ||
        !Globals::EntityManager || !Globals::WorldInventory || !Globals::WorldInventory_InvalidTicket)
        return R::AwaitingEntity;
    auto actor=m_PartnerActor->m_pInventoryHandler->m_rActor.m_entityRef;
    if (!actor) return R::AwaitingEntity;
    auto id=Functions::ZEntityManager_GenerateDynamicObjectID->Call(Globals::EntityManager,actor,
        EDynamicEntityType::eDET_CharacterInventoryItem,0);
    if (!id || !m_MissionEventEpoch.Accepts(visit)) return R::AwaitingBinding;
    const ZMemberDelegate<SdkWorld,void(uint32_t,TEntityRef<IItemBase>)> delegate(this,&SdkWorld::OnUseModelCreated);
    const auto ticket=Functions::ZWorldInventory_RequestNewItem->Call(Globals::WorldInventory,
        ZRepositoryID(ZString(std::string_view(selected))),delegate,id,false,{},actor);
    if (!m_MissionEventEpoch.Accepts(visit)) return R::AwaitingBinding;
    if (ticket==*Globals::WorldInventory_InvalidTicket) return R::Unconfirmed;
    m_UseModels.push_back({visit,id,state.key,state.first,fingerprint,ticket,m_Now});
    CoopLog::Fmt(coop::LogLevel::Info,"interaction","local application model requested, count=%zu",m_UseModels.size());
    return R::AwaitingEntity;
}

void SdkWorld::OnUseModelCreated(uint32_t ticket,TEntityRef<IItemBase> value) {
    if (!m_InScene || m_SceneClearing || !ItemUsable(value)) return;
    const auto visit=m_MissionEventEpoch.Capture();
    if (!m_MissionEventEpoch.Accepts(visit)) return;
    const auto ref=value.m_entityRef;
    const auto id=ref->GetType()->m_nEntityID;
    const auto it=std::find_if(m_UseModels.begin(),m_UseModels.end(),[&](const auto& pending) {
        return pending.visit==visit && pending.ticket==ticket && pending.entity==id && !pending.slot;
    });
    if (it==m_UseModels.end()) return;
    auto* item=ref.QueryInterface<ZHM5Item>();
    if (!item || Owner47().Has(item->m_pOwner) || UseFingerprint(ItemRepository(item))!=it->fingerprint) return;
    // Never call ReleaseItem, GiveItem or attach the model to the visible
    // actor. A later scene clear frees it with the world inventory.
    it->slot=ref.m_pObj;
    m_UseSlots[ref.m_pObj]=id;
    const auto index=static_cast<size_t>(it-m_UseModels.begin());
    if (!SetItemVisual(item,ref,false,false) || !m_MissionEventEpoch.Accepts(visit)) return;
    m_UseModels[index].ready=true;
    CoopLog::Fmt(coop::LogLevel::Info,"interaction","local application model ready");
}
