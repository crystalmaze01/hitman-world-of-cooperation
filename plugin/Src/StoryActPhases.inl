namespace {
using ActState=ZActBehaviorEntity_EState;

std::optional<ActState> NativeActState(const ZEntityRef& ref) {
    if (!ref || !ref->GetType() || !ref->GetType()->m_pPropertyData) return {};
    static const auto id=Hash::Crc32("m_eState",8);
    const auto* field=ref->GetType()->FindProperty(id);
    const auto* meta=field ? field->GetPropertyInfo() : nullptr;
    if (!meta || !meta->m_propertyInfo.m_Type) return {};
    const auto& prop=meta->m_propertyInfo;
    const auto* type=prop.m_Type->GetTypeInfo();
    if (!type || type->m_nTypeSize!=sizeof(ActState) || !type->pszTypeName) return {};
    const std::string_view name=type->pszTypeName;
    if (name!="ZActBehaviorEntity.EState" && name!="ZActBehaviorEntity::EState") return {};
    const auto address=reinterpret_cast<uint8_t*>(ref.m_pObj)+field->m_nPropertyOffset;
    ActState value{};
    // Template aliases may have a getter. Follow the SDK getter convention
    // with an exactly typed stack result, without allocating a variant per NPC.
    if (prop.m_Flags & EPropertyInfoFlags::E_HAS_GETTER_SETTER) {
        if (!prop.m_PropertyGetter) return {};
        prop.m_PropertyGetter(address,&value,prop.m_nExtraData);
    } else std::memcpy(&value,address,sizeof(value));
    if (value<ActState::UNDEFINED || value>ActState::COMPLETE) return {};
    return value;
}

bool ActIsLive(ActState state) {
    return state==ActState::PREPARING || state==ActState::MOVING || state==ActState::ENTERING || state==ActState::RUNNING;
}
template<class Group>
uint64_t ActiveNativePhase(const Group& g) {
    return coop::story::UniqueLiveAct(g.entries,[](const auto& entry)->std::optional<bool> {
        const auto state=NativeActState(entry.target);
        if (!state) return {};
        return ActIsLive(*state);
    });
}
// Follow only the single, payload-free public forwarding from the selected
// child's OnStart. The prop wrapper has two such sources; its particular child
// was already resolved at binding. Never listen to both wrapper and leaf.
void* NativeStartSource(ZEntityRef ref,ZEntityBlueprintFactoryBase* blueprint) {
    for (unsigned depth=0;ref && blueprint && depth<8;++depth) {
        if (blueprint->IsCppEntityBlueprintFactory() || blueprint->IsExtendedCppEntityBlueprintFactory())
            return NativeActState(ref) ? ref.m_pObj : nullptr;
        if (!blueprint->IsTemplateEntityBlueprintFactory()) return nullptr;
        const auto* graph=static_cast<ZTemplateEntityBlueprintFactory*>(blueprint)->m_pTemplateEntityBlueprint;
        if (!graph || graph->subEntities.size()!=blueprint->GetSubEntitiesCount()) return nullptr;
        int source=-1;
        for (const auto& pin:graph->outputPinForwardings) {
            if (pin.toID!=graph->rootEntityIndex || pin.toPinName.ToStringView()!="OnStart") continue;
            if (source>=0 || pin.fromPinName.ToStringView()!="OnStart" || !pin.constantPinValue.IsEmpty() ||
                pin.fromID<0 || pin.fromID>=blueprint->GetSubEntitiesCount()) return nullptr;
            source=pin.fromID;
        }
        const int root=graph->rootEntityIndex;
        if (source<0 || root<0 || root>=blueprint->GetSubEntitiesCount()) return nullptr;
        bool linked=false;
        for (const auto& alias:graph->subEntities[root].propertyAliases) {
            if (alias.sAliasName.ToStringView()!="m_eState") continue;
            if (linked || alias.entityID!=source || alias.sPropertyName.ToStringView()!="m_eState") return nullptr;
            linked=true;
        }
        if (!linked) return nullptr;
        ref=ZEntityRef(blueprint->GetSubEntity(ref.m_pObj,source));
        blueprint=blueprint->GetSubEntityBlueprint(source);
    }
    return nullptr;
}
}

void SdkWorld::OnHostRouteCommitted(const State& state,uint32_t visit) {
    const auto it=m_ActPhases.find(state.key);
    if (it==m_ActPhases.end() || state.second!=it->second.branch) return;
    auto& g=it->second;
    g.nativeStart=0;
    if (std::any_of(g.entries.begin(),g.entries.end(),[&](const auto& e){return !e.terminal && e.key==state.first;})) {
        g.armedVisit=visit;
        g.nativeStart=state.revision;
        m_PhaseModeAt=0.;
        CoopLog::Fmt(coop::LogLevel::Debug,"screenplay","commit group=%016llx entry=%016llx visit=%u revision=%u",
            static_cast<unsigned long long>(state.key),static_cast<unsigned long long>(state.first),visit,state.revision);
    }
}

void SdkWorld::BindPhaseSignals() {
    using Signal=coop::story::ScreenplaySignal;
    m_PhaseSignals={};
    std::unordered_set<uint64_t> controllers;
    size_t emitters=0,actions=0;
    for (const auto& [key,g]:m_ActPhases) {
        for (const auto& e:g.entries) {
            if (e.terminal) m_PhaseSignals.Bind(g.done.m_pObj,{Signal::Terminal,key,e.key});
            else {
                ++actions;
                if (e.emitter) ++emitters;
                m_PhaseSignals.Bind(e.emitter,{Signal::Start,key,e.key});
            }
        }
        for (const auto& e:g.effects) m_PhaseSignals.Bind(e.notice.m_pObj,{Signal::Cue,key,e.key});
        for (auto c=g.controller;c && controllers.insert(c).second;c=m_StateControllers.at(c).parentController) {
            for (const auto member:m_StateControllers.at(c).members)
                m_PhaseSignals.Bind(m_StateMembers.at(member).native.m_pObj,{Signal::Member,c,member});
        }
    }
    m_PhaseSignals.Reset(m_RouteHost,m_PhaseListening);
    m_PhaseHooksEnabled.store(m_PhaseListening && !m_ActPhases.empty(),std::memory_order_relaxed);
    if (actions) CoopLog::Fmt(coop::LogLevel::Info,"screenplay","native start sources %zu/%zu, route controllers %zu",
        emitters,actions,controllers.size());
}

void SdkWorld::CollectPhaseSignals(std::vector<State>& out,std::unordered_set<uint64_t>& changedRoutes,
                                   std::unordered_set<uint64_t>& changedPhases) {
    using Signal=coop::story::ScreenplaySignal;
    std::vector<coop::story::ScreenplayEdge> batch;
    bool intact;
    {
        std::lock_guard lock(m_DeviceMutex);
        intact=m_PhaseSignals.Drain(batch);
    }
    if (!intact) {
        m_StatePollAt=m_PhaseReadAt=0.;
        CoopLog::Fmt(coop::LogLevel::Warn,"screenplay","native signal burst exceeded capacity, resampling current state");
        return;
    }
    if (batch.empty()) return;
    coop::story::ScreenplayVisits visits;
    for (const auto& [key,c]:m_StateControllers) {
        if (m_RestoringRoutes.contains(key) || (c.teamGate && StoryBit(c.teamGate)!=StoryState::Set)) continue;
        visits.Seed(key,c.parentController,c.parentState,c.selection.wanted,c.selection.revision);
    }
    std::unordered_map<uint64_t,coop::story::ScreenplayPlacement> placements;
    for (const auto& [key,g]:m_ActPhases) {
        if (!g.restore) placements.emplace(key,coop::story::ScreenplayPlacement{
            g.controller,g.branch,g.entries.back().key,g.terminalMember,g.armedVisit,g.receipt.visit,g.receipt.phase});
    }
    coop::story::ReplayScreenplaySignals(batch,visits,placements,
        [this](uint64_t key){return ActTerminalReached(m_ActPhases.at(key));},
        [&](const coop::story::ScreenplayEdge& edge) {
            const bool member=edge.kind==Signal::Member;
            const auto parent=member ? m_StateControllers.at(edge.group).parentState : m_ActPhases.at(edge.group).branch;
            if (edge.kind==Signal::Cue) {
                out.push_back({0,0,edge.group,DK::StoryCue,true,0,edge.entry,parent});
                return;
            }
            out.push_back({0,0,edge.group,DK::StoryRoute,true,0,edge.entry,parent});
            (member ? changedRoutes : changedPhases).insert(edge.group);
            CoopLog::Fmt(coop::LogLevel::Debug,"screenplay","native %s group=%016llx entry=%016llx",
                member ? "branch" : edge.kind==Signal::Terminal ? "terminal" : "start",
                static_cast<unsigned long long>(edge.group),static_cast<unsigned long long>(edge.entry));
        });
}

bool SdkWorld::NativePhaseBranch(const PhaseGroup& g) const {
    // A native child can remain current after its top-level route was disabled.
    // Even in solo recovery, follow only a path enabled all the way to its root.
    auto member=g.branch, controller=g.controller;
    while (controller) {
        const auto& group=m_StateControllers.at(controller);
        if (ReadItemDisplay(m_StateMembers.at(member).native,"m_bIsCurrent")!=ItemDisplay::Visible ||
            (group.teamGate && StoryBit(group.teamGate)!=StoryState::Set)) return false;
        member=group.parentState; controller=group.parentController;
    }
    return true;
}

bool SdkWorld::ActTerminalReached(const PhaseGroup& g) const {
    if (StoryBit(g.done)!=StoryState::Set) return false;
    if (!g.terminalMember) return StoryBit(g.running)==StoryState::Clear;
    return ReadItemDisplay(m_StateMembers.at(g.terminalMember).native,"m_bIsCurrent")==ItemDisplay::Visible;
}

void SdkWorld::CollectActPhases(std::vector<State>& out) {
    if (!m_ApproachSession || !m_RouteHost || !WorldScript::Shared() || m_ActPhases.empty()) return;
    std::unordered_set<uint64_t> changedRoutes,changedPhases;
    CollectPhaseSignals(out,changedRoutes,changedPhases);
    if (m_Now<m_PhaseReadAt) return;
    m_PhaseReadAt=m_Now+.075;
    for (auto& [key,g]:m_ActPhases) {
        const auto visit=StoryVisit(g.controller,g.branch);
        if (!visit) { g.armedVisit=0; g.nativeStart=0; continue; }
        if (changedPhases.contains(key)) continue;
        bool changed=false;
        for (auto c=g.controller;c && !changedRoutes.empty();c=m_StateControllers.at(c).parentController)
            if (changedRoutes.contains(c)) { changed=true; break; }
        if (changed) continue;
        const bool playing=StoryBit(g.running)==StoryState::Set &&
            NativePhaseBranch(g);
        if (g.restore && g.restore->revision>visit && playing) continue;
        uint64_t phase=0;
        const auto finished=StoryBit(g.done);
        if (finished==StoryState::Set && g.armedVisit==visit && ActTerminalReached(g)) {
            // The authored terminal edge may already have retired the native
            // branch this frame. Publish before the new route selection.
            phase=g.entries.back().key;
        } else if (finished==StoryState::Clear && playing) {
            phase=ActiveNativePhase(g);
            if (phase) g.armedVisit=visit;
        }
        if (phase && (g.receipt.visit!=visit || g.receipt.phase!=phase))
            out.push_back({0,0,key,DK::StoryRoute,true,0,phase,g.branch});
    }
}

coop::ProjectionResult SdkWorld::ApplyActPhase(PhaseGroup& g,uint32_t visit) {
    using R=coop::ProjectionResult;
    auto& receipt=g.receipt;
    if (!visit || receipt.visit!=visit || g.maskedVisit!=visit) return R::AwaitingDependency;
    if (receipt.confirmed) return R::Confirmed;
    const auto slot=std::find_if(g.entries.begin(),g.entries.end(),[&](const auto& e){return e.key==receipt.phase;});
    if (slot==g.entries.end()) return R::Conflict;
    const auto read=[&] {
        if (slot->terminal) return g.armedVisit==visit && ActTerminalReached(g);
        if (slot->emitter && receipt.attempts) {
            std::lock_guard lock(m_DeviceMutex);
            if (m_PhaseSignals.Accepted(slot->emitter,receipt.revision)) return true;
        }
        const auto state=NativeActState(slot->target);
        return state && ActIsLive(*state);
    };
    const bool nativeVisit=NativePhaseBranch(g);
    if ((slot->terminal || nativeVisit) && read()) {
        receipt.confirmed=true;
        g.armedVisit=visit;
        return R::Confirmed;
    }
    if (!nativeVisit) return R::AwaitingDependency;
    if (StoryBit(g.running)!=StoryState::Set) return R::AwaitingEntity;
    // A terminal replay on a fresh instance must not complete a screenplay
    // that never ran here. Its own deferred terminal input is also evidence.
    if (slot->terminal && g.armedVisit!=visit && StoryBit(slot->pending)!=StoryState::Set &&
        std::none_of(g.entries.begin(),slot,[](const auto& e) {
            const auto state=NativeActState(e.target);
            return state && ActIsLive(*state);
        }))
        return R::AwaitingEntity;
    if (slot->terminal && receipt.attempts && StoryBit(g.done)==StoryState::Set)
        return R::AwaitingFeedback;
    if (!receipt.Due(m_Now)) return receipt.attempts>=3 ? R::Unconfirmed : R::AwaitingFeedback;
    const auto generation=m_DeviceEpoch.Capture();
    const auto revision=receipt.revision;
    const auto relay=slot->relay;
    if (!m_DeviceEpoch.Accepts(generation)) return R::AwaitingBinding;
    CoopLog::Fmt(coop::LogLevel::Debug,"screenplay","apply role=%s entry=%zu terminal=%d visit=%u revision=%u attempt=%u",
        m_RouteHost ? "host-restore" : "guest",static_cast<size_t>(slot-g.entries.begin()),int(slot->terminal),visit,
        receipt.revision,receipt.attempts);
    if (!m_RouteHost && slot->emitter) {
        std::lock_guard lock(m_DeviceMutex);
        m_PhaseSignals.Expect(slot->emitter,revision);
    }
    if (slot->terminal) g.armedVisit=visit;
    relay.SignalInputPin(ZString("WOCApply"));
    if (!m_DeviceEpoch.Accepts(generation) || revision!=receipt.revision) return R::AwaitingBinding;
    if (read()) {
        receipt.confirmed=true;
        g.armedVisit=visit;
        return R::Confirmed;
    }
    return R::AwaitingFeedback;
}

void SdkWorld::DeliverPhaseEffects(PhaseGroup& g) {
    if (g.effects.empty() || !g.receipt.visit || g.receipt.visit!=g.maskedVisit) return;
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    while (const auto key=g.live.Take(g.receipt,m_Now)) {
        const auto it=std::find_if(g.effects.begin(),g.effects.end(),[&](const auto& e){return e.key==key;});
        if (it==g.effects.end()) continue;
        const auto relay=it->relay;
        relay.SignalInputPin(ZString("WOCApply"));
        if (!m_DeviceEpoch.Accepts(epoch)) return;
    }
}

coop::ProjectionResult SdkWorld::PlayActPhases(PhaseGroup& g,uint32_t visit) {
    using R=coop::ProjectionResult;
    const auto epoch=m_DeviceEpoch.Capture();
    for (;;) {
        const auto result=ApplyActPhase(g,visit);
        if (!m_DeviceEpoch.Accepts(epoch)) return R::AwaitingBinding;
        DeliverPhaseEffects(g);
        if (!m_DeviceEpoch.Accepts(epoch)) return R::AwaitingBinding;
        if (g.receipt.visit!=visit || StoryVisit(g.controller,g.branch)!=visit) return R::AwaitingDependency;
        if (!g.playback.Advance(g.receipt,m_Now,result==R::Conflict || result==R::Unconfirmed)) return result;
    }
}

coop::ProjectionResult SdkWorld::ProjectActPhase(const State& state,PhaseGroup& g,bool host) {
    using R=coop::ProjectionResult;
    if (state.second!=g.branch || std::none_of(g.entries.begin(),g.entries.end(),
        [&](const auto& e){return e.key==state.first;})) return R::Conflict;
    const auto visit=StoryVisit(g.controller,g.branch);
    if (!visit) return R::AwaitingEntity;
    if (host) return g.receipt.Accept(visit,state.revision,state.first) ? R::Confirmed : R::Conflict;
    m_PhaseModeAt=0.;
    if (!m_ApproachSession || !WorldScript::Shared() ||
        !std::binary_search(m_HostConditionBindings.begin(),m_HostConditionBindings.end(),state.key)) {
        g.playback.Clear(); g.live.Clear();
        return g.receipt.Accept(visit,state.revision,state.first) ? R::AwaitingBinding : R::Conflict;
    }
    if (!g.playback.Receive(g.receipt,visit,state.revision,state.first,m_Now)) return R::Conflict;
    // Reliable revisions can arrive together before the next 75 ms reconcile.
    // Arm the native gate before consuming the first of those revisions.
    if (g.maskedVisit!=visit) {
        const auto epoch=m_DeviceEpoch.Capture();
        ReconcileActPhases();
        if (!m_DeviceEpoch.Accepts(epoch)) return R::AwaitingBinding;
    }
    return PlayActPhases(g,visit);
}

void SdkWorld::ReconcileActPhases() {
    if (m_ActPhases.empty() || m_Now<m_PhaseModeAt) return;
    m_PhaseModeAt=m_Now+.075;
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    m_ScreenplayPerformers.clear();
    const bool follow=m_ApproachSession && !m_RouteHost && WorldScript::Shared();
    for (auto& [key,g]:m_ActPhases) {
        const auto visit=StoryVisit(g.controller,g.branch);
        // A re-streamed host gets its durable fact before accepting a new
        // local default. Keep a legitimately later live phase if the script
        // advanced while the peer was out of this brick.
        if (g.restore && m_RouteHost && visit) {
            const auto prior=*g.restore;
            const auto target=std::find_if(g.entries.begin(),g.entries.end(),[&](const auto& e){return e.key==prior.first;});
            if (!WorldScript::Shared() || prior.revision<=visit || prior.second!=g.branch || target==g.entries.end()) g.restore.reset();
            else if (StoryBit(g.running)==StoryState::Set) {
                const bool ahead=std::any_of(std::next(target),g.entries.end(),[](const auto& e) {
                    const auto state=e.terminal ? std::optional<ActState>{} : NativeActState(e.target);
                    return state && ActIsLive(*state);
                });
                if (ahead || ActTerminalReached(g)) g.restore.reset();
                else g.receipt.Accept(visit,prior.revision,prior.first);
            } else if (ActTerminalReached(g)) g.restore.reset();
        }
        const bool recovering=m_ApproachSession && m_RouteHost && WorldScript::Shared() && g.restore &&
            g.receipt.visit==visit && g.receipt.revision==g.restore->revision && StoryBit(g.running)==StoryState::Set;
        const bool shared=follow && std::binary_search(m_HostConditionBindings.begin(),m_HostConditionBindings.end(),key);
        if (visit && m_ApproachSession && WorldScript::Shared() && (m_RouteHost || shared) &&
            StoryBit(g.running)==StoryState::Set &&
            NativePhaseBranch(g)) {
            // A running group grants normal priority. Replacing a conversation
            // additionally requires the host's own current non-terminal action.
            // Restores, queued feedback and concurrent plays cannot prove this.
            coop::ScreenplayStart start{};
            if (m_RouteHost && !g.restore && g.nativeStart && g.nativeStart==g.receipt.revision &&
                g.receipt.visit==visit && g.armedVisit==visit && StoryBit(g.done)==StoryState::Clear) {
                const auto active=ActiveNativePhase(g);
                if (active && active==g.receipt.phase) start={key,visit,g.nativeStart};
            }
            // A template reference and the activated roster may identify the
            // same actor through different objects. Resolve the actual entity.
            auto object=g.performer;
            if (auto* actor=g.performer.QueryInterface<ZActor>()) {
                ZEntityRef actual;
                actor->GetID(actual);
                if (actual) object=actual;
            }
            auto [it,unique]=m_ScreenplayPerformers.emplace(object.m_pObj,start);
            if (!unique) it->second={};
        }
        const bool hold=(shared || recovering) && visit;
        const auto mode=StoryBit(g.mode);
        if (mode==StoryState::Unknown) continue;
        // Pending inputs belong to the visit which suppressed them. A retired
        // visit cannot leave its final timeout queued for a later entrance.
        if (g.maskedVisit && visit!=g.maskedVisit && shared) {
            for (const auto& e:g.entries) if (StoryBit(e.pending)==StoryState::Set) {
                const auto pending=e.pending;
                pending.SignalInputPin(ZString("SetFalse"));
                if (!m_DeviceEpoch.Accepts(epoch)) return;
            }
            g.maskedVisit=0; g.armedVisit=0; g.live.Clear();
            // A new visit's first receipt may already have arrived.
            if (g.receipt.visit!=visit) g.playback.Clear();
        }
        if (hold) {
            if (mode==StoryState::Set) {
                const auto flag=g.mode;
                flag.SignalInputPin(ZString("SetFalse"));
                if (!m_DeviceEpoch.Accepts(epoch)) return;
                if (StoryBit(flag)!=StoryState::Clear) continue;
            }
            g.maskedVisit=visit;
            if (g.receipt.visit==visit) {
                const auto result=recovering ? ApplyActPhase(g,visit) : PlayActPhases(g,visit);
                if (!m_DeviceEpoch.Accepts(epoch)) return;
                if (recovering && (result==coop::ProjectionResult::Confirmed || result==coop::ProjectionResult::Unconfirmed ||
                    result==coop::ProjectionResult::Conflict)) g.restore.reset();
            }
        } else if (mode==StoryState::Clear) {
            if (!m_RouteHost) {
                g.playback.Release(g.receipt);
                std::lock_guard lock(m_DeviceMutex);
                for (const auto& e:g.entries) if (e.emitter) m_PhaseSignals.Forget(e.emitter);
            }
            const bool resume=!shared && (!visit || visit==g.maskedVisit) &&
                StoryBit(g.running)==StoryState::Set && NativePhaseBranch(g);
            // The patched graph keeps the last actual native request while
            // masked. An older asset or a conflicting observation can leave
            // several flags set. Their positions do not encode chronology.
            ZEntityRef pendingAction;
            bool ambiguous=false;
            for (const auto& e:g.entries) {
                const auto pending=StoryBit(e.pending);
                if (pending==StoryState::Unknown) ambiguous=true;
                if (pending!=StoryState::Set) continue;
                if (pendingAction) ambiguous=true;
                pendingAction=e.relay;
            }
            if (!resume || ambiguous) {
                pendingAction={};
                for (const auto& e:g.entries) if (StoryBit(e.pending)==StoryState::Set) {
                    const auto pending=e.pending;
                    pending.SignalInputPin(ZString("SetFalse"));
                    if (!m_DeviceEpoch.Accepts(epoch)) return;
                }
            }
            const auto flag=g.mode;
            flag.SignalInputPin(ZString("SetTrue"));
            if (!m_DeviceEpoch.Accepts(epoch)) return;
            if (StoryBit(flag)!=StoryState::Set) continue;
            g.maskedVisit=0; g.live.Clear();
            if (pendingAction) {
                pendingAction.SignalInputPin(ZString("WOCApply"));
                if (!m_DeviceEpoch.Accepts(epoch)) return;
            }
        }
    }
}
