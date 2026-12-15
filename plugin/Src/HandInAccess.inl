// The optional content patch adds this bool only to the stock give interaction.
// Its authored default is true. Both the visibility and usability conditions
// include the bool through the original SingleTool condition list.
void SdkWorld::IndexGiveAction(ZEntityType** instance,ZEntityBlueprintFactoryBase* bp,uint64_t key) {
    constexpr uint64_t permissionId=0xc470003600000001ull;
    const ZEntityRef root(instance);
    ZEntityBlueprintFactoryBase* childFactory=nullptr;
    auto child=AudioChild(root,0x996B9A0ECC3397AEull,bp,&childFactory);
    for (const uint64_t id:{0x612734C54B707F46ull,0x94EFBDB3D72B0FB9ull,0x8D3F75D05C8A615Bull}) {
        if (!child || !childFactory) return;
        auto* current=childFactory;
        childFactory=nullptr;
        child=AudioChild(child,id,current,&childFactory);
    }
    const auto* sub=child ? child.QueryInterface<ZSubaction>() : nullptr;
    if (!sub) return;
    auto permission=AudioChild(root,permissionId,bp);
    if (permission && StoryBit(permission)==StoryState::Unknown) permission={};
    auto consumer=AudioChild(root,0x6C410044EF6FD2CAull,bp);
    m_GiveActions.emplace(key,GiveAction{permission,child,{},-1,consumer});
    if (permission) m_HandInOfflineReset=true;
}

void SdkWorld::PrepareGiveInventory(HandInScan& scan) {
    if (m_GiveActions.empty()) return;
    for (auto& [key,action]:m_GiveActions) {
        ItemGuid guid{};
        const auto* sub=action.source.QueryInterface<ZSubaction>();
        if (sub && sub->m_RequiredItem) {
            const auto& id=sub->m_RequiredItem.m_pInterfaceRef->m_RepositoryId;
            guid={id.m_nHigh,id.m_nLow};
        }
        if (guid!=action.item) action.lastPermit=-1;
        action.item=guid;
        scan.groups.try_emplace(guid);
    }
    std::lock_guard lock(m_DeviceMutex);
    m_HandInSelections.Retain(GetTickCount64(),[&](uint64_t key,const auto& item) {
        const auto it=m_GiveActions.find(key);
        return it!=m_GiveActions.end() && it->second.item==item;
    });
    m_HandInSelections.VisitSlots([&](uint64_t,void* slot,const auto&) { scan.watched.insert(slot); });
}

void SdkWorld::ResetHandInAccess() {
    if (!m_HandInSession && !m_HandInOfflineReset) return;
    m_HandInSession=false;
    m_HandInOfflineReset=false;
    m_GiveInventory.clear(); m_NewGiveInventory=false;
    {
        std::lock_guard lock(m_DeviceMutex);
        m_HandInInventory.clear();
        m_HandInSelections.Clear();
        for (auto& [source,link]:m_GiveSources) link.permitted=false;
    }
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_InScene || m_SceneClearing || !m_DeviceEpoch.Accepts(generation)) return;
    for (const auto& [key,action]:m_GiveActions) {
        const auto gate=action.permission;
        if (gate && StoryBit(gate)==StoryState::Clear) {
            gate.SignalInputPin(ZString("SetTrue"));
            if (!m_DeviceEpoch.Accepts(generation)) return;
        }
    }
}

static void* GiveSlot(const ZObjectRef& value,const char*& name) {
    const auto* type=value.GetTypeID() ? value.GetTypeID()->GetTypeInfo() : nullptr;
    name=type ? type->pszTypeName : nullptr;
    // Match only the last fully sampled grant. Never dereference a payload slot
    // on a hook worker or accept a pointer-shaped value of some other type.
    void* selected=nullptr;
    static_assert(offsetof(TEntityRef<IItem>,m_entityRef)==0);
    static_assert(sizeof(ZEntityRef)==sizeof(selected));
    if (name && value.GetData() &&
        ((!std::strcmp(name,"ZEntityRef") && type->m_nTypeSize==sizeof(ZEntityRef)) ||
         ((!std::strcmp(name,"TEntityRef<IItem>") || !std::strcmp(name,"TEntityRef<IItemBase>") ||
           !std::strcmp(name,"TEntityRef<ZHM5Item>")) && type->m_nTypeSize==sizeof(TEntityRef<IItem>))))
        std::memcpy(&selected,value.GetData(),sizeof(selected));
    return selected;
}

// ConsumeFromInventory is an input, not a result. Wait for the next
// inventory samples and the recipient bit before telling the host.
void SdkWorld::ObserveGiveInput(void* helper,const ZObjectRef* assignment) {
    const auto epoch=m_DeviceEpoch.Capture();
    if (!(epoch&1u) || !helper || WorldScript::Replaying() || !WorldScript::Shared()) return;
    std::lock_guard lock(m_DeviceMutex);
    if (!m_DeviceEpoch.Accepts(epoch) || !m_PhaseListening) return;
    const auto it=m_GiveConsumers.find(helper);
    if (it==m_GiveConsumers.end() || !it->second) return;
    const char* type=nullptr;
    if (assignment) m_HandInSelections.Assign(it->second,GiveSlot(*assignment,type),GetTickCount64());
    else m_HandInSelections.Debit(it->second,GetTickCount64());
}

void SdkWorld::ObserveHandInSelection(void* source,const ZObjectRef& value) {
    const auto epoch=m_DeviceEpoch.Capture();
    if (!(epoch&1u)) return;
    std::lock_guard lock(m_DeviceMutex);
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    const auto it=m_GiveSources.find(source);
    const auto use=m_UseSources.find(source);
    if (it==m_GiveSources.end() && use==m_UseSources.end()) return;
    const char* name=nullptr;
    auto* selected=GiveSlot(value,name);
    if (use!=m_UseSources.end() && selected && !WorldScript::Replaying() && WorldScript::Shared()) {
        const uint8_t kind=!std::strcmp(name,"ZEntityRef") ? 1 :
            !std::strcmp(name,"TEntityRef<IItem>") ? 2 : !std::strcmp(name,"TEntityRef<IItemBase>") ? 3 : 4;
        // The slot may already have another occupant at the next inventory
        // poll. Bind the last known identity under the same observation lock.
        auto& pending=m_UseSelections[use->second];
        const auto held=m_UseInventory.find(selected);
        const auto now=GetTickCount64();
        if (held!=m_UseInventory.end()) pending={selected,now,kind,held->second};
        else if (pending.slot!=selected || !pending.captured.key || now-pending.at>8000)
            pending={selected,now,kind};
        pending.ticket=m_UseConflicts.Observe(use->second,m_PhaseListening ? source : nullptr,
                                               pending.captured.key,now);
    }
    if (it==m_GiveSources.end() || !it->second.key || !selected || !m_PhaseListening ||
        WorldScript::Replaying() || !WorldScript::Shared()) return;
    const auto item=m_HandInInventory.find(selected);
    if (item!=m_HandInInventory.end() && item->second.grant && item->second.item==it->second.item)
        m_HandInSelections.Select(it->second.key,selected,item->second,it->second.permitted,GetTickCount64());
}

void SdkWorld::SampleGiveItem(HandInScan& scan,GiveInventory& group,const ZEntityRef& ref,const ZHM5Item& item,bool held) const {
    const auto identity=PlacementOf(ref,item);
    if (identity.id) {
        group.placed=true;
        const auto instance=m_Placed.items.Instance(identity.id);
        const bool bound=instance && !m_Placed.items.Ambiguous(identity.id) &&
            !m_CopyByItem.contains(ref.m_pObj) && ItemKeyOf(ref)==identity.id;
        if (held) group.held.push_back(bound ? identity.id : 0);
        const auto& guid=item.m_pItemConfigDescriptor->m_ItemID;
        const bool loose=!item.m_pOwner || item.m_pOwner.m_pObj==item.m_rSpawner.m_pObj;
        if (bound) scan.physical.insert_or_assign(ref.m_pObj,HandInItem{identity.id,instance,{guid.m_nHigh,guid.m_nLow},held,loose});
    } else if (held) {
        if (!m_Access.records.empty() && m_Access.Replica(ItemRepository(&item),false)) group.mirrored=true;
        else group.other=true;
    }
}

void SdkWorld::PublishGiveInventory(HandInScan scan,uint64_t generation) {
    {
        std::lock_guard lock(m_DeviceMutex);
        if (!m_DeviceEpoch.Accepts(generation)) return;
        // A slot that became ambiguous or changed generation cannot be
        // counted as destroyed, even when it disappeared from this scan.
        m_HandInSelections.VisitSlots([&](uint64_t,void* slot,const auto& item) {
            const auto instance=m_Placed.items.Instance(item.id);
            if (m_Placed.items.Ambiguous(item.id) || (instance && instance!=item.instance))
                scan.physical[slot]={};
        });
        m_HandInInventory.swap(scan.physical);
        for (const auto& [key,action]:m_GiveActions) {
            const auto it=m_GiveSources.find(action.source.m_pObj);
            if (it!=m_GiveSources.end() && it->second.key==key)
                it->second={key,action.item,false}; // wait for the fresh ownership decision
        }
        m_HandInSelections.Observe(m_HandInInventory,GetTickCount64(),[&](uint64_t key,const auto& item) {
            const auto a=m_GiveActions.find(key);
            return a!=m_GiveActions.end() && a->second.item==item;
        });
    }
    for (const auto& [guid,inventory]:scan.groups)
        if (inventory.placed) m_HandInPlacedTypes.insert(guid);
    m_GiveInventory=std::move(scan.groups);
    m_NewGiveInventory=true;
}

void SdkWorld::UpdateHandInAccess(const std::function<uint32_t(uint64_t)>& owns) {
    m_HandInSession=true;
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_InScene || m_SceneClearing || !m_DeviceEpoch.Accepts(generation)) return;
    if (m_GiveActions.empty()) return;
    // The main-thread ownership lookup may enter other systems. Never
    // invoke it from the hook or while holding the observation mutex.
    std::vector<uint64_t> selected;
    {
        std::lock_guard lock(m_DeviceMutex);
        m_HandInSelections.VisitItems([&](uint64_t id){ selected.push_back(id); });
    }
    const bool readback=std::exchange(m_NewGiveInventory,false);
    std::map<uint64_t,uint32_t> grants;
    for (auto id:selected) grants.emplace(id,owns(id));
    for (const auto& [guid,group]:m_GiveInventory)
        for (auto id:group.held) if (id && !grants.contains(id)) grants.emplace(id,owns(id));
    if (!grants.empty() || !selected.empty()) {
        std::lock_guard lock(m_DeviceMutex);
        if (!m_DeviceEpoch.Accepts(generation)) return;
        for (auto id:selected) m_HandInSelections.CheckGrant(id,grants.at(id));
        for (auto& [slot,item]:m_HandInInventory) {
            const auto award=grants.find(item.id);
            item.grant=item.held && award!=grants.end() ? award->second : 0;
        }
    }
    for (auto& [key,action]:m_GiveActions) {
        const auto it=m_GiveInventory.find(action.item);
        const auto gate=action.permission;
        const GiveInventory empty{};
        const auto& group=it==m_GiveInventory.end() ? empty : it->second;
        coop::HandInCandidates candidates;
        candidates.managed=m_HandInPlacedTypes.contains(action.item);
        if (group.other) candidates.Unplaced(false);
        if (group.mirrored) candidates.Unplaced(true);
        for (auto id:group.held) candidates.Placed(true,id && grants.at(id));
        // Wait for the first complete inventory view. A stock interaction
        // without a physical requirement falls back to its own conditions.
        const bool permit=it!=m_GiveInventory.end() && candidates.Allow();
        if (!readback && action.lastPermit==int(permit)) continue;
        {
            std::lock_guard lock(m_DeviceMutex);
            if (!m_DeviceEpoch.Accepts(generation)) return;
            const auto src=m_GiveSources.find(action.source.m_pObj);
            if (src!=m_GiveSources.end() && src->second.key==key)
                src->second.permitted=permit && m_PhaseListening;
        }
        if (!gate) { action.lastPermit=int(permit); continue; }
        const auto value=StoryBit(gate);
        if (value==StoryState::Unknown) continue;
        action.lastPermit=int(permit);
        if ((value==StoryState::Set)==permit) continue;
        gate.SignalInputPin(ZString(std::string_view(permit ? "SetTrue" : "SetFalse")));
        if (!m_DeviceEpoch.Accepts(generation) || !m_HandInSession) return;
    }
}
