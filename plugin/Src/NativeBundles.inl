// The stock general cloth bundle setpiece uses this exact spawn entity with
// m_bSpawnOnStart false, a repository GUID and the void Spawn input.
// The resulting ClothBundle_Basic owns the action, prompt, animation and swap.
namespace {
constexpr const char* c_BundleSpawner=R"qn({
 "tempHash":"00C0FFEE4A0D0009","tbluHash":"00C0FFEE4A0D000A","rootEntity":"feedc00f00000009",
 "entities":{"feedc00f00000009":{"parent":null,"name":"CoopClothBundleSpawn",
 "factory":"[modules:/zclothbundlespawnentity.class].pc_entitytype",
 "blueprint":"[modules:/zclothbundlespawnentity.class].pc_entityblueprint",
 "properties":{"m_bSpawnOnStart":{"type":"bool","value":false},
 "m_bEnableOutfitModifiers":{"type":"bool","value":true}}}},
 "propertyOverrides":[],"overrideDeletes":[],"pinConnectionOverrides":[],"pinConnectionOverrideDeletes":[],
 "externalScenes":[],"subType":"template","quickEntityVersion":3.1,
 "extraFactoryDependencies":[],"extraBlueprintDependencies":[],"comments":[]})qn";
bool ClothAction(const ZHM5Action* a) {
    return a && a->m_Object && a->m_sActionName.size()==11 &&
        a->m_sActionName.c_str() && !_stricmp(a->m_sActionName.c_str(),"clothbundle");
}
}

bool SdkWorld::SpawnBundle(const coop::MsgWardrobe& drop) {
    if (!m_InScene || !Globals::ContentKitManager || !Globals::EntityManager ||
        !Globals::Hitman5Module || !Globals::Hitman5Module->m_pEntitySceneContext ||
        !ValidSuitId(drop.outfit.repositoryId)) return false;
    const auto scene=Globals::Hitman5Module->m_pEntitySceneContext->m_pScene;
    if (!scene || !FindOutfitKit(drop.outfit.repositoryId)) return false;
    const auto name="HitmanCoopBundle"+std::to_string(drop.id);
    const auto visit=m_MissionEventEpoch.Capture();
    auto spawner=SpawnQn(c_BundleSpawner,name.c_str(),scene.m_entityRef,&ModuleFactories::bundle);
    if (!spawner) return false;
    auto* spatial=spawner.QueryInterface<ZSpatialEntity>();
    if (!spatial || !spawner.SetProperty("m_RepositoryId",ZGuid(ZString(drop.outfit.repositoryId)))) return false;
    if (!m_MissionEventEpoch.Accepts(visit)) return false;
    spatial->SetObjectToWorldMatrixFromEditor(ToMatrix(drop.xf));
    if (!m_MissionEventEpoch.Accepts(visit)) return false;
    spawner.GetEntity()->Activate(0);
    if (!m_MissionEventEpoch.Accepts(visit)) return false;
    spawner.SignalInputPin(Hash::Crc32("Spawn",5));
    return m_MissionEventEpoch.Accepts(visit);
}

void SdkWorld::TrackBundle(const coop::MsgWardrobe& drop,bool fromPeer) {
    if (!m_InScene || !drop.id || !ValidSuitId(drop.outfit.repositoryId)) return;
    if (auto it=m_Bundles.find(drop.id); it!=m_Bundles.end()) {
        if (it->second.drop.outfit==drop.outfit && coop::Distance(it->second.drop.xf.pos,drop.xf.pos)<.1f) return;
        ForgetBundle(drop.id,true);
    }
    if (m_Bundles.size()>=128) return;
    m_Bundles.emplace(drop.id,Bundle{drop,m_Now,-1.,fromPeer});
    m_CheckBundles=0;
}

// Compare the two identities against live actions. Never follow a cached
// entity pointer: a native swap can remove or recycle it before the next tick.
void SdkWorld::ForgetBundle(uint32_t id,bool takenByPeer) {
    auto it=m_Bundles.find(id);
    if (it==m_Bundles.end()) return;
    const auto pile=it->second;
    m_Bundles.erase(it);
    if (!takenByPeer || !pile.action || !m_InScene || !Globals::HM5ActionManager) return;
    ZHM5Action* action=nullptr;
    for (auto* a : Globals::HM5ActionManager->m_Actions) {
        if (a==pile.action && ClothAction(a) && a->m_Object.m_pObj==pile.object) { action=a; break; }
    }
    if (!action) return;
    auto object=action->m_Object;
    auto* spatial=object.QueryInterface<ZSpatialEntity>();
    if (!spatial || !(coop::Distance(ToTransform(spatial->GetObjectToWorldMatrix()).pos,pile.drop.xf.pos)<2.7f)) return;
    object.SetProperty("m_bVisible",false);
    action->Deactivate(0);
    CoopLog::Fmt(coop::LogLevel::Info,"bundle","retired native action %u",id);
}

bool SdkWorld::BundleReady(uint32_t id) const {
    const auto it=m_Bundles.find(id);
    return m_InScene && Globals::HM5ActionManager && it!=m_Bundles.end() && it->second.action;
}

void SdkWorld::TickBundles() {
    if (!m_InScene || !Globals::HM5ActionManager || m_Now<m_CheckBundles) return;
    m_CheckBundles=m_Now+(m_Bundles.empty()?.4:.18);
    std::unordered_map<const void*,const void*> live;
    std::unordered_set<const void*> used;
    for (const auto& [id,b] : m_Bundles) if (b.action) used.insert(b.action);
    struct Candidate { ZHM5Action* action; coop::Vec3 pos; double appeared; };
    std::vector<Candidate> candidates;
    for (auto* a : Globals::HM5ActionManager->m_Actions) {
        if (!ClothAction(a)) continue;
        live.emplace(a,a->m_Object.m_pObj);
        const auto seen=m_BundleFirstSeen.try_emplace(a,m_Now).first->second;
        if (used.contains(a) || m_Bundles.empty()) continue;
        auto* spatial=a->m_Object.QueryInterface<ZSpatialEntity>();
        if (spatial) candidates.push_back({a,ToTransform(spatial->GetObjectToWorldMatrix()).pos,seen});
    }
    std::erase_if(m_BundleFirstSeen,[&](const auto& p){return !live.contains(p.first);});
    for (auto& [id,b] : m_Bundles) {
        if (b.action) {
            const auto found=live.find(b.action);
            if (found==live.end() || found->second!=b.object) {
                b.action=nullptr; b.object=nullptr; b.issued=-2.;
            }
            continue;
        }
        if (b.issued==-2.) continue;
        const Candidate* best=nullptr;
        float range=2.1f;
        for (const auto& c : candidates) {
            if (used.contains(c.action) || c.appeared < (b.issued>=0 ? b.issued : b.since-1.35)) continue;
            // A peer's drop must have appeared after its spawn request.
            if (b.fromPeer && b.issued<0) continue;
            const float d=coop::Distance(c.pos,b.drop.xf.pos);
            if (d<range) { range=d; best=&c; }
        }
        if (best) {
            b.action=best->action; b.object=best->action->m_Object.m_pObj;
            used.insert(b.action);
            CoopLog::Fmt(coop::LogLevel::Info,"bundle","bound clothbundle action %u (%.2f m)",id,range);
        } else if (b.fromPeer && b.issued<0 && m_Now-m_SceneReadyAt>.85) {
            b.issued=SpawnBundle(b.drop) ? m_Now : -2.;
            CoopLog::Fmt(coop::LogLevel::Info,"bundle","%s %u kit=%s",b.issued>=0?"requested":"unavailable",id,b.drop.outfit.repositoryId.c_str());
            break; // new action registry on the next frame
        } else if (m_Now-(b.issued<0?b.since:b.issued)>6.) {
            b.issued=-2.;
            CoopLog::Fmt(coop::LogLevel::Warn,"bundle","no matching native action %u",id);
        }
    }
}
