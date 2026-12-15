// Item creation may finish after a costume swap, an item switch or a
// mission exit. No engine operations, entity reads or UI work on this path.
void SdkWorld::OnHandCreated(uint32_t ticket,TEntityRef<IItemBase> value) {
    const auto visit=m_MissionEventEpoch.Capture();
    auto* slot=value.m_entityRef.m_pObj;
    if (!slot || !m_MissionEventEpoch.Accepts(visit)) return;
    std::lock_guard lock(m_DeviceMutex);
    if (m_MissionEventEpoch.Accepts(visit) && m_HandCompletions.size()<coop::PropRequests::Capacity*2)
        m_HandCompletions.push_back({visit,ticket,slot});
}

namespace {
const TEntityRef<IItemBase>* PublishedProp(ItemList list,void* slot,size_t& index) {
    if (!slot || !list.begin) return nullptr;
    if (index<size_t(list.end-list.begin) && list.begin[index].m_entityRef.m_pObj==slot)
        return ItemUsable(list.begin[index]) ? list.begin+index : nullptr;
    for (auto* p=list.begin;p!=list.end;++p) {
        if (p->m_entityRef.m_pObj!=slot) continue;
        index=size_t(p-list.begin);
        return ItemUsable(*p) ? p : nullptr;
    }
    return nullptr;
}
}

bool SdkWorld::CurrentHand() const {
    if (!m_InScene || m_SceneClearing || !m_HandModels.selected || !m_HandSlot.item.m_entityRef.m_pObj) return false;
    const auto view=WorldItems();
    for (const auto& r:m_HandModels.requests) {
        if (r.id!=m_HandModels.selected || r.retired || r.slot!=m_HandSlot.item.m_entityRef.m_pObj ||
            r.owner!=m_HandOwner || !m_MissionEventEpoch.Accepts(r.visit)) continue;
        size_t index=r.index;
        const auto* entry=PublishedProp(view,r.slot,index);
        return entry && entry->m_entityRef->GetType()->m_nEntityID==r.id;
    }
    return false;
}

void SdkWorld::UpdateHandModel() {
    const auto visit=m_MissionEventEpoch.Capture();
    if (!m_InScene || m_SceneClearing || !m_MissionEventEpoch.Accepts(visit) || !Globals::WorldInventory) {
        m_HandSlot.item={};
        return;
    }
    const auto owner=m_HandOwner;
    const auto live=[&] { return m_MissionEventEpoch.Accepts(visit) && m_HandOwner==owner && !m_SceneClearing; };
    const bool show=m_Partner && m_PartnerActor && !m_PartnerHidden && m_PeerPropKey &&
        m_Now>=m_PeerPropAt && m_Now-m_PeerPropAt<.65 && !m_HandSlot.wanted.empty() &&
        m_PeerPropKey==Hash::Crc32(m_HandSlot.wanted.c_str(),m_HandSlot.wanted.size());
    const std::string_view wanted=show ? std::string_view(m_HandSlot.wanted) : std::string_view{};
    if (m_HandModels.requests.empty() && !show) return;
    if (m_HandSlot.item.m_entityRef.m_pObj && m_HandSlot.shown!=wanted) {
        if (m_PartnerAudio.playback.active && CurrentHand()) EmitPartnerAudio(false);
        if (!live()) return;
        m_PartnerAudio.playback.active=0;
        m_PartnerAudio.configured=m_PartnerAudio.reported=false;
    }
    m_HandModels.Select(visit,owner,m_Now,wanted);
    if (m_HandModels.Resume(visit,owner,m_Now,wanted)) {
        m_HandSlot.shown.clear();
        m_HandRefreshAt=0;
    }
    m_HandSlot.item={};
    if (!m_HandModels.selected) m_HandSlot.shown.clear();
    const auto inventory=WorldItems();
    if (!inventory.begin) return;
    {
        std::lock_guard lock(m_DeviceMutex);
        m_HandReplies.insert(m_HandReplies.end(),m_HandCompletions.begin(),m_HandCompletions.end());
        m_HandCompletions.clear();
    }
    // A callback can run before the inventory publishes its updated list.
    std::erase_if(m_HandReplies,[&](const auto& reply) {
        if (reply.visit!=visit || std::none_of(m_HandModels.requests.begin(),m_HandModels.requests.end(),
            [&](const auto& r){ return !r.slot && r.ticket==reply.ticket; })) return true;
        size_t index=0;
        const auto* ready=PublishedProp(inventory,reply.slot,index);
        if (!ready) return false;
        m_HandModels.Bind(reply,ready->m_entityRef->GetType()->m_nEntityID,index);
        return true;
    });
    if (m_HandReplies.size()>coop::PropRequests::Capacity*2)
        m_HandReplies.erase(m_HandReplies.begin(),m_HandReplies.end()-coop::PropRequests::Capacity*2);
    // Retire one stale model per tick. The destroy call can invalidate
    // both the inventory range and the actor. Never keep an iterator across it.
    TEntityRef<IItemBase> dispose{},mask{};
    uint64_t remove=0;
    for (auto& r:m_HandModels.requests) {
        if (!r.slot) continue;
        const auto* model=PublishedProp(inventory,r.slot,r.index);
        if (!model) {
            if (r.missing<0) r.missing=m_Now;
            if (!remove && m_Now-r.missing>=.5) remove=r.id;
            continue;
        }
        r.missing=-1;
        const auto ref=model->m_entityRef;
        if (ref->GetType()->m_nEntityID!=r.id) {
            if (!remove) remove=r.id;
            continue;
        }
        if (r.retired || m_HandSlot.shown!=r.repository) {
            auto* item=ref.QueryInterface<ZHM5Item>();
            if (!item || ItemRepository(item)!=r.repository || Owner47().Has(item->m_pOwner)) {
                if (!remove) remove=r.id;
                continue;
            }
        }
        if (r.retired) {
            if (r.hiddenAt<0 || m_Now<r.hiddenAt) {
                if (!mask.m_entityRef && !remove) {
                    mask=*model;
                    r.hiddenAt=m_Now;
                }
            } else if (!remove && !mask.m_entityRef && m_Now-r.hiddenAt>=coop::PropRequests::Grace) {
                remove=r.id;
                dispose=*model;
            }
            continue;
        }
        m_HandSlot.item=TEntityRef<IItem>(ref);
        if (m_HandSlot.shown!=r.repository) {
            m_HandSlot.shown=r.repository;
            m_HandRefreshAt=0;
            m_HandMasked=false;
        }
    }
    if (remove) m_HandModels.Forget(remove);
    if (mask.m_entityRef) {
        if (auto* item=mask.m_entityRef.QueryInterface<ZHM5Item>())
            SetItemVisual(item,mask.m_entityRef,false,false);
        return;
    }
    if (dispose.m_entityRef) {
        Functions::ZWorldInventory_DestroyItem->Call(Globals::WorldInventory,dispose);
        return;
    }
    if (!show || m_HandModels.selected || m_HandModels.requests.size()>=coop::PropRequests::Capacity ||
        !m_PartnerActor->m_pInventoryHandler || !Globals::EntityManager || !Globals::WorldInventory_InvalidTicket ||
        (m_HandSlot.failedFor==wanted && m_Now-m_HandSlot.failedAt<2.)) return;
    const std::string repo(wanted);
    auto actor=m_PartnerActor->m_pInventoryHandler->m_rActor.m_entityRef;
    if (!actor) return;
    const auto id=Functions::ZEntityManager_GenerateDynamicObjectID->Call(Globals::EntityManager,actor,
        EDynamicEntityType::eDET_CharacterInventoryItem,0);
    if (!id || !live() || m_HandModels.Owns(nullptr,id)) return;
    const ZMemberDelegate<SdkWorld,void(uint32_t,TEntityRef<IItemBase>)> callback(this,&SdkWorld::OnHandCreated);
    const auto ticket=Functions::ZWorldInventory_RequestNewItem->Call(Globals::WorldInventory,ZRepositoryID(ZString(repo)),
        callback,id,false,{},actor);
    if (!live()) return;
    if (ticket==*Globals::WorldInventory_InvalidTicket || !m_HandModels.Admit(visit,owner,id,ticket,m_Now,repo)) {
        m_HandSlot.failedAt=m_Now; m_HandSlot.failedFor=repo;
    }
}
