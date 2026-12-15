namespace {
struct KeywordSpec { uint64_t root,source,proxy,actor,role; const char *label,*action; };
constexpr KeywordSpec kKeywordSpecs[]={
#include "ActorKeywordBindings.inc"
};

template<class Slots,class Graph>
void IndexKeywordLayout(std::vector<Slots>& layouts,const Graph& graph,ZEntityBlueprintFactoryBase* bp,int64_t count) {
    // Mission roots commonly have the same sentinel ID. Match both endpoints,
    // the pin type and the unique actor assignment in this exact blueprint.
    static const auto bySource=[] {
        std::unordered_map<uint64_t,std::vector<const KeywordSpec*>> result;
        for (const auto& spec:kKeywordSpecs) result[spec.source].push_back(&spec);
        return result;
    }();
    if (graph.rootEntityIndex<0 || graph.rootEntityIndex>=count) return;
    std::unordered_map<uint64_t,int> ids;
    std::unordered_map<int,std::vector<int>> assignments;
    const auto index=[&](uint64_t id){
        auto it=ids.find(id);
        return it==ids.end() ? -1 : it->second;
    };
    for (const auto& e:graph.pinConnections) {
        const auto action=e.toPinName.ToStringView();
        if ((action!="AddKeyword" && action!="RemoveKeyword") || e.fromPinName.ToStringView()!="Keyword" ||
            !e.constantPinValue.IsEmpty() || e.fromID<0 || e.fromID>=count || e.toID<0 || e.toID>=count) continue;
        const auto found=bySource.find(bp->GetSubEntityId(e.fromID));
        if (found==bySource.end()) continue;
        if (ids.empty()) {
            for (int i=0;i<count;++i) {
                auto [it,added]=ids.emplace(bp->GetSubEntityId(i),i);
                if (!added) it->second=-1;
            }
            for (const auto& edge:graph.pinConnections) if (edge.toPinName.ToStringView()=="SetIActor")
                assignments[edge.toID].push_back(edge.fromPinName.ToStringView()=="OnIActorChanged" &&
                    edge.constantPinValue.IsEmpty() ? edge.fromID : -1);
            for (const auto& edge:graph.inputPinForwardings) if (edge.toPinName.ToStringView()=="SetIActor")
                assignments[edge.toID].push_back(-1);
        }
        for (auto* spec:found->second) {
            if (action!=spec->action || bp->GetSubEntityId(graph.rootEntityIndex)!=spec->root ||
                index(spec->source)!=e.fromID || index(spec->proxy)!=e.toID) continue;
            const auto actor=index(spec->actor),role=spec->role ? index(spec->role) : -1;
            const auto& owners=assignments[e.toID];
            if (actor<0 || (spec->role ? role<0 || owners.size()!=1 || owners.front()!=role : !owners.empty())) continue;
            layouts.push_back({index(spec->proxy),actor,role,spec->label});
        }
    }
}

bool SampleKeywordManager(const ZGameKeywordManager& manager,coop::story::KeywordSnapshot& snapshot) {
    // Do not assume SDK hash policies are identical to the game's policies.
    // No SDK strings, iterators or pointers to map storage survive this function.
    if (manager.m_KeywordIDtoStringMap.size()>65536 || manager.m_KeywordToHolderMap.size()>65536 ||
        manager.m_HolderToKeywordMap.size()>65536) return false;
    for (const auto& item:manager.m_KeywordIDtoStringMap) {
        auto label=item.second.ToStringView();
        if (label.size()<=96) snapshot.Name(item.first,label);
    }
    if (snapshot.byId.empty()) return false;
    size_t budget=262144;
    for (const auto& item:manager.m_KeywordToHolderMap) {
        if (!snapshot.byId.contains(item.first)) continue;
        if (item.second.size()>budget) return false;
        budget-=item.second.size();
        for (const auto& holder:item.second) snapshot.Member(item.first,holder.m_pObj,false);
    }
    for (const auto& item:manager.m_HolderToKeywordMap) {
        if (item.second.size()>budget) return false;
        budget-=item.second.size();
        for (auto id:item.second) snapshot.Member(id,item.first.m_pObj,true);
    }
    return true;
}
}

void SdkWorld::BindKeywords(const StoryGraph& graph,ZEntityType** object,ZEntityBlueprintFactoryBase* bp) {
    for (const auto& layout:graph.keywords) {
        const auto ref=[&](int i){return ZEntityRef(bp->GetSubEntity(object,i));};
        const auto proxy=ref(layout.proxy),wrapper=ref(layout.actor),role=layout.role<0 ? ZEntityRef{} : ref(layout.role);
        if (!proxy || !wrapper || (layout.role>=0 && !role)) continue;
        m_KeywordCandidates.push_back({wrapper,proxy,role,layout.name,m_IndexingBrick});
    }
}

void SdkWorld::BindKeywordActors() {
    // ActorNetworkId is stable only after the complete brick walk.
    for (const auto& item:m_KeywordCandidates) {
        auto* actor=item.wrapper.QueryInterface<ZActor>();
        if (!actor || actor==m_PartnerActor) continue;
        ZEntityRef object;
        actor->GetID(object);
        if (!object || !object->GetType()) continue;
        const auto actorKey=ActorNetworkId(object), token=coop::story::KeywordToken(item.name);
        const auto key=coop::story::ActorKeywordKey(actorKey,token);
        if (!actorKey || !token || !key || m_KeywordConflicts.contains(key)) continue;
        auto [it,added]=m_KeywordGroups.try_emplace(key);
        auto& g=it->second;
        if (added) {
            g.actor=actor; g.object=object; g.wrapper=item.wrapper; g.actorKey=actorKey;
            g.token=token; g.label=item.name; g.brick=item.brick;
        } else if (g.actor!=actor || g.actorKey!=actorKey || g.object.m_pObj!=object.m_pObj ||
                   g.wrapper.m_pObj!=item.wrapper.m_pObj || std::strcmp(g.label,item.name)) {
            m_KeywordGroups.erase(it); m_KeywordConflicts.insert(key);
            continue;
        }
        if (g.brick!=item.brick) g.brick=0;
        g.bindings.push_back({item.proxy,item.role});
    }
    if (!m_KeywordCandidates.empty())
        CoopLog::Fmt(coop::LogLevel::Info,"keyword","edges=%zu groups=%zu ambiguous=%zu",
                     m_KeywordCandidates.size(),m_KeywordGroups.size(),m_KeywordConflicts.size());
    m_KeywordCandidates.clear();
}

uint64_t SdkWorld::KeywordInstance(const KeywordGroup& g) const {
    ReadActorRoster();
    const auto instance=m_ActorRoster.Instance(g.actorKey,g.actor,g.object.m_pObj);
    if (!instance) return 0;
    for (const auto& binding:g.bindings) {
        const auto proxy=RouteLink(binding.proxy,"m_rActor");
        ZEntityRef assigned;
        if (binding.role) {
            const auto role=m_Roles.find(binding.role.m_pObj);
            if (role==m_Roles.end() || !role->second.drama) continue;
            assigned=RouteLink(role->second.drama,"m_rActor");
        }
        if (coop::story::KeywordOwner(g.wrapper.m_pObj,g.object.m_pObj,proxy.m_pObj,
                                     !!binding.role,assigned.m_pObj)) return instance;
    }
    return 0;
}

void SdkWorld::ResetKeywords() {
    m_KeywordReadAt=0.;
    for (auto& [key,g]:m_KeywordGroups) { g.published.reset(); g.wanted.reset(); g.delivery={}; }
}

coop::ProjectionResult SdkWorld::ProjectKeyword(const State& state,bool host) {
    using R=coop::ProjectionResult;
    if (m_KeywordConflicts.contains(state.key)) return R::Conflict;
    auto it=m_KeywordGroups.find(state.key);
    if (it==m_KeywordGroups.end()) return R::AwaitingBinding;
    auto& g=it->second;
    if (state.first!=g.token || state.second!=g.actorKey || !state.revision) return R::Conflict;
    if (host && g.published.has_value()) return R::Confirmed;
    if (!g.wanted || g.wanted->revision<state.revision) g.wanted=state;
    // The game-thread poll coalesces snapshots and verifies the native result.
    return R::Dispatched;
}

void SdkWorld::CollectKeywords(std::vector<State>& out) {
    if (!m_ApproachSession || m_KeywordGroups.empty() || m_Now<m_KeywordReadAt) return;
    m_KeywordReadAt=m_Now+.125;
    auto* manager=Globals::GameKeywordManager;
    if (!manager) return;
    coop::story::KeywordSnapshot snapshot;
    for (auto& [key,g]:m_KeywordGroups)
        if (m_RouteHost || g.wanted) snapshot.Want(g.token,g.label);
    if (snapshot.byName.empty() || !SampleKeywordManager(*manager,snapshot)) return;
    unsigned baselines=0;
    for (auto& [key,g]:m_KeywordGroups) {
        if (!m_RouteHost && !g.wanted) continue;
        auto current=snapshot.Read(g.token,g.wrapper.m_pObj,g.object.m_pObj);
        if (!current) continue;
        const auto instance=KeywordInstance(g);
        if (!instance) continue;
        if (g.wanted) {
            const auto wanted=*g.wanted;
            const bool match=current->present==wanted.active;
            auto* change=wanted.active ? Functions::ZGameKeywordManager_AddKeyword : Functions::ZGameKeywordManager_RemoveKeyword;
            if (match || !change || !change->Exists()) {
                if (match) g.delivery.Due(instance,wanted.revision,true,m_Now);
                if (!m_RouteHost) continue;
                if (match) g.published=current->present;
                g.wanted.reset();
            } else if (g.delivery.Due(instance,wanted.revision,false,m_Now)) {
                // One native write per sample. Its callbacks can invalidate every
                // entity and both manager indexes. Do not retain references across it.
                const ZEntityRef holder=current->holder==g.wrapper.m_pObj ? g.wrapper : g.object;
                m_ActorRosterReady=false;
                change->Call(manager,holder,current->id);
                return;
            } else if (g.delivery.attempts>=3 && m_Now>=g.delivery.next) {
                if (g.delivery.attempts==3) {
                    CoopLog::Fmt(coop::LogLevel::Warn,"keyword","native mismatch after retries, rev=%u",wanted.revision);
                    ++g.delivery.attempts;
                }
                if (!m_RouteHost) continue;
                g.wanted.reset(); // the host's actual state supersedes an unachievable checkpoint
            } else continue;
        }
        if (m_RouteHost && g.published!=current->present) {
            // Stagger the initial empty baseline, never delay a live transition.
            if (!g.published && !current->present && baselines++>=12) continue;
            out.push_back({0,0,key,DK::ActorKeyword,current->present,0,g.token,g.actorKey});
            g.published=current->present;
        }
    }
}
