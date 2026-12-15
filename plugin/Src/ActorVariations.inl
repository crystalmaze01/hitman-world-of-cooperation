namespace {
struct VariationSpec { uint64_t root,mode,actor,target,mark,poll,relay; };
constexpr VariationSpec kVariationSpecs[]={
#include "ActorVariationBindings.inc"
};

template<class Slots,class Graph>
void IndexVariationLayout(std::vector<Slots>& layouts,const Graph& graph,ZEntityBlueprintFactoryBase* bp,int64_t count) {
    // Match a generated helper, then resolve only that actor's exact local graph.
    static const auto byRoot=[] {
        std::unordered_map<uint64_t,std::map<uint64_t,std::vector<const VariationSpec*>>> result;
        for (const auto& spec:kVariationSpecs) result[spec.root][spec.mode].push_back(&spec);
        return result;
    }();
    if (graph.rootEntityIndex<0 || graph.rootEntityIndex>=count) return;
    const auto found=byRoot.find(bp->GetSubEntityId(graph.rootEntityIndex));
    if (found==byRoot.end()) return;
    std::unordered_map<uint64_t,int> ids;
    for (int i=0;i<count;++i) {
        auto [it,added]=ids.emplace(bp->GetSubEntityId(i),i);
        if (!added) it->second=-1;
    }
    const auto index=[&](uint64_t id) {
        const auto it=ids.find(id);
        return it==ids.end() ? -1 : it->second;
    };
    for (const auto& [mode,entries]:found->second) {
        Slots s{index(mode),index(entries.front()->actor),{}};
        if (s.mode<0 || s.actor<0) continue;
        for (const auto* e:entries) {
            typename Slots::Entry entry{index(e->target),index(e->mark),index(e->poll),index(e->relay)};
            if (e->actor!=entries.front()->actor || std::min({entry.target,entry.mark,entry.poll,entry.relay})<0) break;
            s.entries.push_back(entry);
        }
        if (s.entries.size()==entries.size()) layouts.push_back(std::move(s));
    }
}

ZEntityRef NativeVariationSetter(ZEntityRef target,ZEntityBlueprintFactoryBase* bp) {
    if (!target || !bp) return {};
    if (bp->IsTemplateEntityBlueprintFactory()) {
        const auto* graph=static_cast<ZTemplateEntityBlueprintFactory*>(bp)->m_pTemplateEntityBlueprint;
        if (!graph || graph->subEntities.size()!=bp->GetSubEntitiesCount() || graph->rootEntityIndex<0 ||
            graph->rootEntityIndex>=bp->GetSubEntitiesCount()) return {};
        int child=-1;
        for (const auto& a:graph->subEntities[graph->rootEntityIndex].propertyAliases) {
            if (a.sAliasName.ToStringView()!="m_rActor") continue;
            if (child>=0 || a.sPropertyName.ToStringView()!="m_rActor" ||
                a.entityID<0 || a.entityID>=bp->GetSubEntitiesCount()) return {};
            child=a.entityID;
        }
        if (child<0) return {};
        target=ZEntityRef(bp->GetSubEntity(target.m_pObj,child));
        bp=bp->GetSubEntityBlueprint(child);
    }
    if (!target || !bp || (!bp->IsCppEntityBlueprintFactory() && !bp->IsExtendedCppEntityBlueprintFactory())) return {};
    const auto* type=(*Globals::TypeRegistry)->GetTypeID(ZString("ZSetAnimVariation"));
    return type && target.QueryInterface(type) ? target : ZEntityRef{};
}

template<class Group>
std::optional<uint64_t> SelectedVariation(const Group& group) {
    uint64_t result=0;
    for (const auto& entry:group.entries) {
        const auto mark=StoryBit(entry.mark);
        if (mark==StoryState::Unknown || (mark==StoryState::Set && result)) return std::nullopt;
        if (mark==StoryState::Set) result=entry.key;
    }
    return result;
}
}

void SdkWorld::BindVariations(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,uint64_t parent) {
    for (const auto& layout:graph.variations) {
        const auto ref=[&](int i){return ZEntityRef(bp->GetSubEntity(object,i));};
        const auto key=[&](int i){return DeviceChild(parent,bp->GetSubEntityId(i));};
        VariationGroup group{};
        group.mode=ref(layout.mode); group.actor=ref(layout.actor); group.actorKey=key(layout.actor);
        if (!group.actor || !group.actor.QueryInterface<ZActor>() || StoryBit(group.mode)==StoryState::Unknown) continue;
        for (const auto& entry:layout.entries) {
            const auto leaf=NativeVariationSetter(ref(entry.target),bp->GetSubEntityBlueprint(entry.target));
            if (!leaf || RouteLink(leaf,"m_rActor").m_pObj!=group.actor.m_pObj || !ref(entry.relay) ||
                RouteLink(ref(entry.poll),"m_rValueEntity").m_pObj!=group.mode.m_pObj ||
                StoryBit(ref(entry.mark))==StoryState::Unknown) break;
            group.entries.push_back({key(entry.relay),leaf,ref(entry.mark),ref(entry.relay),ref(entry.poll)});
        }
        if (group.entries.size()!=layout.entries.size()) continue;
        m_Variations.emplace(key(layout.mode),std::move(group));
        m_KeyBricks[key(layout.mode)]=m_IndexingBrick;
    }
}

void SdkWorld::BindVariationActors() {
    std::unordered_map<uint64_t,ZActor*> owners;
    std::unordered_set<uint64_t> duplicate;
    for (auto& [key,group]:m_Variations) {
        auto* actor=group.actor.QueryInterface<ZActor>();
        if (!actor || actor==m_PartnerActor) continue;
        ZEntityRef actual;
        actor->GetID(actual);
        if (!actual || !actual->GetType()) continue;
        group.actorObject=actual;
        group.actorKey=ActorNetworkId(actual);
        if (!group.actorKey || !coop::ActorVariationKey(group.actorKey)) continue;
        const auto [it,added]=owners.emplace(group.actorKey,actor);
        if (!added && it->second!=actor) duplicate.insert(group.actorKey);
        m_VariationActors[group.actorKey].groups.push_back(key);
    }
    for (auto actor:duplicate) m_VariationActors.erase(actor);
}

void SdkWorld::BindVariationSignals() {
    for (const auto& [actor,slot]:m_VariationActors) {
        for (auto key:slot.groups) {
            const auto& group=m_Variations.at(key);
            m_VariationTargets.emplace(group.actor.m_pObj,actor);
            m_VariationTargets.emplace(group.actorObject.m_pObj,actor);
            for (const auto& entry:group.entries) {
                m_VariationMarks.emplace(entry.mark.m_pObj,VariationSource{actor,entry.key});
                const auto [it,added]=m_VariationNative.emplace(entry.target.m_pObj,VariationSource{actor,entry.key});
                if (!added && it->second.writer!=entry.key) it->second.writer=0;
            }
        }
    }
    for (const auto& [ptr,target]:m_VariationLeaves) {
        const auto owner=m_VariationTargets.find(target.m_pObj);
        m_VariationNative.try_emplace(ptr,VariationSource{owner==m_VariationTargets.end()?0:owner->second,0});
    }
    m_VariationListening.store(!m_VariationActors.empty(),std::memory_order_relaxed);
}

void SdkWorld::RecordVariationLocked(uint64_t actor,uint64_t writer) {
    if (!actor) return;
    if (writer && m_RetargetedVariationWriters.contains(writer)) writer=0;
    m_VariationHistory[actor]=writer;
    m_VariationObserved.insert(actor);
}

void SdkWorld::ObserveVariationInput(void* source,const ZObjectRef& data,bool actorInput) {
    if (!m_VariationListening.load(std::memory_order_relaxed)) return;
    const auto epoch=m_DeviceEpoch.Capture();
    std::lock_guard lock(m_DeviceMutex);
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    const auto it=m_VariationNative.find(source);
    if (it==m_VariationNative.end()) return;
    if (!actorInput) {
        RecordVariationLocked(it->second.actor,it->second.writer);
        return;
    }
    // A dynamic call can supersede an earlier static preset. Release the old
    // selection for the identified actor. Never replay a peer-supplied payload.
    const auto* type=data.GetTypeID() ? data.GetTypeID()->GetTypeInfo() : nullptr;
    void* target=nullptr;
    if (type && type->pszTypeName && data.GetData() &&
        ((type->m_nTypeSize==sizeof(ZEntityRef) && !std::strcmp(type->pszTypeName,"ZEntityRef")) ||
         (type->m_nTypeSize==sizeof(TEntityRef<ZActor>) && !std::strncmp(type->pszTypeName,"TEntityRef<",11))))
        std::memcpy(&target,data.GetData(),sizeof(target));
    const auto actor=m_VariationTargets.find(target);
    if (it->second.writer) m_RetargetedVariationWriters.insert(it->second.writer);
    if (actor!=m_VariationTargets.end()) RecordVariationLocked(actor->second,0);
    RecordVariationLocked(it->second.actor,0);
}

void SdkWorld::ResetVariations() {
    m_VariationReadAt=m_VariationApplyAt=0.;
    const auto epoch=m_DeviceEpoch.Capture();
    for (auto& [actor,slot]:m_VariationActors) {
        slot.wanted.reset(); slot.published.reset();
    }
    for (auto& [key,group]:m_Variations) {
        group.appliedInstance=0;
        if (!m_DeviceEpoch.Accepts(epoch)) return;
        if (StoryBit(group.mode)==StoryState::Clear) group.mode.SignalInputPin(ZString("SetTrue"));
        if (!m_DeviceEpoch.Accepts(epoch)) return;
    }
}

void SdkWorld::CollectVariations(std::vector<State>& out) {
    if (!m_RouteHost || !m_ApproachSession || !WorldScript::Shared() || m_Now<m_VariationReadAt) return;
    m_VariationReadAt=m_Now+.1;
    for (auto& [actor,slot]:m_VariationActors) {
        coop::story::VariationSample sample;
        for (auto key:slot.groups) {
            auto& group=m_Variations.at(key);
            sample.Stage(SelectedVariation(group),group.marker);
        }
        std::optional<uint64_t> choice;
        bool nativeInput=false;
        {
            std::lock_guard lock(m_DeviceMutex);
            const auto seen=m_VariationHistory.find(actor);
            if (seen!=m_VariationHistory.end()) choice=seen->second;
            nativeInput=m_VariationObserved.erase(actor)!=0;
            choice=sample.Resolve(choice,nativeInput);
            if (choice && m_RetargetedVariationWriters.contains(*choice)) choice=0;
            if (choice) m_VariationHistory[actor]=*choice;
        }
        for (auto key:slot.groups) sample.Commit(m_Variations.at(key).marker,nativeInput);
        if (!choice || choice==slot.published) continue;
        slot.published=choice;
        out.push_back({0,0,coop::ActorVariationKey(actor),DK::ActorVariation,*choice!=0,0,*choice,actor});
    }
}

coop::ProjectionResult SdkWorld::ProjectVariation(const State& state,bool host) {
    using R=coop::ProjectionResult;
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(generation) || !WorldScript::Shared()) return R::AwaitingBinding;
    const auto found=m_VariationActors.find(state.second);
    if (found==m_VariationActors.end() || state.key!=coop::ActorVariationKey(state.second)) return R::AwaitingBinding;
    auto& slot=found->second;
    if (!host) slot.wanted=state;
    VariationGroup* owner=nullptr;
    ZEntityRef relay;
    for (const auto key:slot.groups) {
        auto& group=m_Variations.at(key);
        for (const auto& entry:group.entries) if (entry.key==state.first) {
            if (owner) return R::Conflict;
            if (RouteLink(entry.target,"m_rActor").m_pObj!=group.actor.m_pObj) continue;
            owner=&group; relay=entry.relay;
        }
    }
    {
        std::lock_guard lock(m_DeviceMutex);
        if (state.active && m_RetargetedVariationWriters.contains(state.first)) owner=nullptr;
        if (host && m_VariationObserved.contains(state.second) && m_VariationHistory.at(state.second)!=state.first)
            return R::AwaitingFeedback;
    }
    const bool mask=!host && owner && state.active;
    for (const auto key:slot.groups) {
        auto& g=m_Variations.at(key);
        const auto mode=StoryBit(g.mode);
        if (mode==StoryState::Unknown) return R::Unobservable;
        if ((mode==StoryState::Clear)!=mask) {
            g.mode.SignalInputPin(mask ? ZString("SetFalse") : ZString("SetTrue"));
            if (!m_DeviceEpoch.Accepts(generation)) return R::AwaitingBinding;
            if ((StoryBit(g.mode)==StoryState::Clear)!=mask) return R::AwaitingFeedback;
        }
    }
    if (!state.active) {
        std::lock_guard lock(m_DeviceMutex);
        m_VariationHistory[state.second]=0;
        if (host) slot.published=0;
        return R::Confirmed;
    }
    if (!owner) return R::AwaitingBinding;
    auto* actor=owner->actor.QueryInterface<ZActor>();
    if (!actor || actor==m_PartnerActor) return R::AwaitingEntity;
    ReadActorRoster();
    const auto instance=m_ActorRoster.Instance(state.second,actor);
    if (!instance) return R::AwaitingEntity;
    std::optional<uint64_t> observed;
    {
        std::lock_guard lock(m_DeviceMutex);
        const auto seen=m_VariationHistory.find(state.second);
        if (seen!=m_VariationHistory.end()) observed=seen->second;
    }
    const bool selected=(!observed || *observed==state.first) && SelectedVariation(*owner)==state.first;
    if (selected && (owner->appliedInstance==instance || (host && slot.published==state.first))) {
        owner->appliedInstance=instance;
        return R::Confirmed;
    }
    // Reindex or reconnect may discover a later original write while a previous
    // revision is queued for restore. Let that live host write win.
    if (host && observed && observed!=slot.published && !selected) return R::AwaitingFeedback;
    relay.SignalInputPin(ZString("WOCApply"));
    if (!m_DeviceEpoch.Accepts(generation)) return R::AwaitingBinding;
    if (SelectedVariation(*owner)!=state.first) return R::AwaitingFeedback;
    {
        std::lock_guard lock(m_DeviceMutex);
        if (!m_VariationObserved.contains(state.second)) m_VariationHistory[state.second]=state.first;
    }
    owner->appliedInstance=instance;
    if (host) slot.published=state.first;
    return R::Confirmed;
}

void SdkWorld::ReconcileVariations() {
    if (m_Variations.empty() || m_Now<m_VariationApplyAt) return;
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    m_VariationApplyAt=m_Now+.15;
    for (auto& [actor,slot]:m_VariationActors) {
        if (m_ApproachSession && !m_RouteHost && WorldScript::Shared() && slot.wanted) {
            const auto state=*slot.wanted;
            ProjectVariation(state,false);
        } else {
            for (auto key:slot.groups) {
                auto& group=m_Variations.at(key);
                if (StoryBit(group.mode)==StoryState::Clear) group.mode.SignalInputPin(ZString("SetTrue"));
                if (!m_DeviceEpoch.Accepts(epoch)) return;
            }
        }
        if (!m_DeviceEpoch.Accepts(epoch)) return;
    }
}
