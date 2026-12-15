namespace {
ZEntityRef CurrentProp(void* slot,uint64_t id) {
    size_t index=0;
    const auto* entry=PublishedProp(WorldItems(),slot,index);
    if (!entry || !id || entry->m_entityRef->GetType()->m_nEntityID!=id) return {};
    return entry->m_entityRef;
}
}

void SdkWorld::OnCopyCreated(uint32_t ticket,TEntityRef<IItemBase> item) { PostSpawn(ticket,item,false); }
void SdkWorld::OnStandInItemCreated(uint32_t ticket,TEntityRef<IItemBase> item) { PostSpawn(ticket,item,true); }

void SdkWorld::PostSpawn(uint32_t ticket,TEntityRef<IItemBase> item,bool back) {
    const auto visit=m_MissionEventEpoch.Capture();
    if (!ticket || !item.m_entityRef.m_pObj) return;
    std::lock_guard lock(m_DeviceMutex);
    if (m_MissionEventEpoch.Accepts(visit) && m_SpawnReplies.size()<96 &&
        std::none_of(m_SpawnReplies.begin(),m_SpawnReplies.end(),[&](const auto& reply) {
            const auto& c=reply.completion;
            return reply.back==back && c.visit==visit && c.ticket==ticket && c.slot==item.m_entityRef.m_pObj;
        }))
        m_SpawnReplies.push_back({{visit,ticket,item.m_entityRef.m_pObj},back});
}

void SdkWorld::PublishSpawn() {
    const auto visit=m_MissionEventEpoch.Capture();
    if (!m_MissionEventEpoch.Accepts(visit) || !m_InScene || m_SceneClearing || !m_PartnerActor || !Globals::WorldInventory) return;
    {
        std::lock_guard lock(m_DeviceMutex);
        for (const auto& reply:m_SpawnReplies) {
            if (m_SpawnReady.size()>=96) break;
            const auto& c=reply.completion;
            if (std::none_of(m_SpawnReady.begin(),m_SpawnReady.end(),[&](const auto& queued) {
                const auto& q=queued.completion;
                return queued.back==reply.back && q.visit==c.visit && q.ticket==c.ticket && q.slot==c.slot;
            })) m_SpawnReady.push_back(reply);
        }
        m_SpawnReplies.clear();
    }
    // Consume at most one mutation per tick. No published range, map iterator
    // or SDK reference is used across ReleaseItem, a setter or a scene change.
    for (size_t n=0;n<m_SpawnReady.size();) {
        const auto answer=m_SpawnReady[n];
        const auto c=answer.completion;
        auto consume=[&] { m_SpawnReady.erase(m_SpawnReady.begin()+n); };
        const auto match=[&](const auto& r) {
            return c.visit==visit && r.visit==visit && r.owner==m_HandOwner && r.ticket==c.ticket;
        };
        if (answer.back ? !match(m_BackSlot) : std::none_of(m_Copies.begin(),m_Copies.end(),
            [&](const auto& row){return match(row.second);})) { consume(); continue; }
        size_t index=0;
        const auto* current=PublishedProp(WorldItems(),c.slot,index);
        if (!current) { ++n; continue; }
        const auto id=current->m_entityRef->GetType()->m_nEntityID;
        const auto ref=current->m_entityRef;
        consume();
        if (!id) continue;
        auto* model=ref.QueryInterface<ZHM5Item>();
        if (!model || Owner47().Has(model->m_pOwner)) continue;
        if (answer.back) {
            if (id!=m_BackSlot.dynamic || ItemRepository(model)!=m_BackSlot.shown) continue;
            FinishBack(c.ticket,TEntityRef<IItemBase>(ref));
            return;
        }
        auto it=std::find_if(m_Copies.begin(),m_Copies.end(),[&](const auto& row){
            return match(row.second) && row.second.dynamic==id;
        });
        if (it==m_Copies.end() || ItemRepository(model)!=it->second.repo) continue;
        const auto key=it->first;
        it->second.ticket=0;
        it->second.item=ref;
        m_CopyByItem[ref.m_pObj]=key;
        auto resolve=[&]() -> ZEntityRef {
            if (!m_MissionEventEpoch.Accepts(visit)) return {};
            const auto row=m_Copies.find(key);
            if (row==m_Copies.end() || row->second.dynamic!=id || row->second.owner!=m_HandOwner) return {};
            const auto fresh=CurrentProp(c.slot,id);
            auto* item=fresh ? fresh.QueryInterface<ZHM5Item>() : nullptr;
            if (!item || Owner47().Has(item->m_pOwner)) return {};
            return fresh;
        };
        m_PartnerActor->ReleaseItem(TEntityRef<IItem>(ref),true);
        auto published=resolve();
        if (!published) return;
        const auto xf=m_Copies.at(key).xf;
        if (auto* spatial=published.QueryInterface<ZSpatialEntity>())
            spatial->SetObjectToWorldMatrixFromEditor(ToMatrix(xf));
        published=resolve();
        if (published) SetItemShown(published.QueryInterface<ZHM5Item>(),published,true);
        return;
    }
}
