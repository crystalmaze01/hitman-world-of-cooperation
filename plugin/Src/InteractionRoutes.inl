namespace {
struct InteractionSpec {
    uint64_t root,controller,helper,prior,target;
    std::array<uint64_t,4> members;
    const char* pin;
    const char* inner;
    bool audio;
};
constexpr InteractionSpec kInteractions[]={
#include "InteractionBindings.inc"
};

// A template can have many independent live placements. Cache the topology
// once, never a native address. Reject a modified or ambiguous output graph.
template<class Layouts,class Graph>
void IndexInteractionLayout(Layouts& layouts,const Graph& graph,ZEntityBlueprintFactoryBase* bp,int64_t count) {
    if (graph.rootEntityIndex<0 || graph.rootEntityIndex>=count) return;
    const auto root=bp->GetSubEntityId(graph.rootEntityIndex);
    if (std::none_of(std::begin(kInteractions),std::end(kInteractions),
        [root](const auto& spec){return spec.root==root;})) return;
    std::unordered_map<uint64_t,int> ids;
    for (int i=0;i<count;++i) {
        auto [it,ok]=ids.emplace(bp->GetSubEntityId(i),i);
        if (!ok) it->second=-1;
    }
    const auto index=[&](uint64_t id) {
        const auto it=ids.find(id);
        return it==ids.end() ? -1 : it->second;
    };
    for (const auto& spec:kInteractions) {
        if (spec.root!=root) continue;
        const int helper=index(spec.helper), owner=index(spec.controller), target=index(spec.target);
        if (helper<0 || owner<0 || target<0 || index(spec.prior)<0 ||
            std::any_of(spec.members.begin(),spec.members.end(),[&](uint64_t id){return id && index(id)<0;})) {
            layouts.clear();
            return;
        }
        int matches=0;
        for (const auto& e:graph.pinConnections) {
            if (e.fromID!=helper || e.fromPinName.ToStringView()!=spec.pin || e.toPinName.ToStringView()!="SetTrue") continue;
            if (e.toID!=target || !e.constantPinValue.IsEmpty()) { layouts.clear(); return; }
            ++matches;
        }
        if (matches!=1) { layouts.clear(); return; }
        layouts.push_back({owner,helper,spec.prior,spec.target,spec.members,spec.pin,spec.inner,spec.audio});
    }
}
}

void SdkWorld::IndexSwitches(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,uint64_t parent) {
    for (const auto& s:graph.switches) {
        const auto key=DeviceChild(parent,bp->GetSubEntityId(s.controller));
        auto& group=m_SwitchLayouts[key];
        if (group.members.empty())
            for (auto id:s.members) if (id) group.members.push_back(DeviceChild(parent,id));
        auto* helper=bp->GetSubEntity(object,s.helper);
        auto* wrapper=bp->GetSubEntityBlueprint(s.helper);
        if (!helper || !wrapper || !wrapper->IsTemplateEntityBlueprintFactory()) { group.invalid=true; continue; }
        const auto* g=static_cast<ZTemplateEntityBlueprintFactory*>(wrapper)->m_pTemplateEntityBlueprint;
        if (!g || g->subEntities.size()!=wrapper->GetSubEntitiesCount() ||
            g->rootEntityIndex<0 || g->rootEntityIndex>=wrapper->GetSubEntitiesCount()) { group.invalid=true; continue; }
        const coop::story::SwitchEdge edge{DeviceChild(parent,bp->GetSubEntityId(s.helper)),
            DeviceChild(parent,s.prior),DeviceChild(parent,s.target),s.audio};
        bool found=false;
        for (const auto& out:g->outputPinForwardings) {
            if (out.toID!=g->rootEntityIndex || out.toPinName.ToStringView()!=s.pin) continue;
            if (out.fromID<0 || out.fromID>=wrapper->GetSubEntitiesCount() || out.fromID==out.toID ||
                !out.constantPinValue.IsEmpty() || out.fromPinName.ToStringView()!=s.inner) { group.invalid=true; break; }
            auto* leaf=wrapper->GetSubEntity(helper,out.fromID);
            if (!leaf) { group.invalid=true; break; }
            group.outputs.push_back({leaf,Hash::Crc32(s.inner,strlen(s.inner)),edge});
            found=true;
        }
        if (!found) group.invalid=true;
        group.outputs.push_back({helper,Hash::Crc32(s.pin,strlen(s.pin)),edge});
    }
}

void SdkWorld::BindSwitches(std::unordered_set<uint64_t>& roots) {
    std::map<std::pair<void*,uint32_t>,SwitchSignal> signals;
    for (auto& [key,layout]:m_SwitchLayouts) {
        const auto slot=m_StateControllers.find(key);
        if (layout.invalid || slot==m_StateControllers.end() || slot->second.members!=layout.members ||
            slot->second.parentState || slot->second.teamGate || roots.contains(key) ||
            std::any_of(layout.members.begin(),layout.members.end(),[&](auto id){return m_StateMembers.at(id).conditional;})) {
            layout.invalid=true;
            continue;
        }
        for (const auto& w:layout.outputs) {
            const auto [it,ok]=signals.emplace(std::make_pair(w.object,w.pin),SwitchSignal{key,w.pin,w.edge});
            if (!ok) { layout.invalid=true; m_SwitchLayouts.at(it->second.controller).invalid=true; }
        }
    }
    std::erase_if(m_SwitchLayouts,[](const auto& e){return e.second.invalid;});
    for (const auto& [key,layout]:m_SwitchLayouts) {
        m_StateControllers.at(key).interactive=true;
        roots.insert(key);
    }
    if (!m_SwitchLayouts.empty())
        CoopLog::Fmt(coop::LogLevel::Info,"route","bound %zu interactive state controllers",m_SwitchLayouts.size());
}
