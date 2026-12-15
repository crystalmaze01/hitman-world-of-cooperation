void SdkWorld::SetLocalProfessionOutfit(const std::string& exact,uint64_t serial) {
    m_LocalProfessionKit=exact;
    m_LocalWearSerial=serial;
}
void SdkWorld::SetPeerProfessionOutfit(const std::string& exact) {
    if (m_PeerProfessionKit!=exact) { m_PeerProfessionKit=exact; m_ProfessionPoll=0.; }
}
void SdkWorld::ReadOutfitConditions(std::vector<uint64_t>& out) const {
    const auto epoch=m_DeviceEpoch.Capture();
    if (!WorldScript::Shared() || !m_InScene || m_SceneClearing || !m_DeviceEpoch.Accepts(epoch)) return;
    for (const auto& [slot,gate]:m_ProfessionGates) {
        if (gate.role || gate.excluded) continue;
        if (gate.poll) {
            const auto poll=gate.poll;
            const auto latch=gate.observation;
            // A disabled or missing source cannot carry the previous positive
            // forward. Only PollTrue from this sample may grant the condition.
            if (StoryBit(latch)==StoryState::Set) {
                latch.SignalInputPin(ZString("SetFalse"));
                if (!m_DeviceEpoch.Accepts(epoch)) { out.clear(); return; }
            }
            poll.SignalInputPin(ZString("Poll"));
            if (!m_DeviceEpoch.Accepts(epoch)) { out.clear(); return; }
        }
        if (StoryBit(gate.poll ? gate.observation : gate.local)==StoryState::Set) out.push_back(gate.key);
    }
}
void SdkWorld::SetPeerOutfitConditions(const std::vector<uint64_t>& keys) {
    if (m_PeerOutfitConditions!=keys) { m_PeerOutfitConditions=keys; m_ProfessionPoll=0.; }
}
void SdkWorld::ReconcileProfessionGates() {
    if (m_ProfessionGates.empty() || m_Now<m_ProfessionPoll || !m_InScene || m_SceneClearing) return;
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    m_ProfessionPoll=m_Now+.15;
    for (const auto& [slot,gate]:m_ProfessionGates) {
        const bool active=!gate.excluded && WorldScript::Shared() && !m_PeerProfessionKit.empty() &&
            (gate.role ? OutfitHasRole(m_PeerProfessionKit,gate.role) :
            std::binary_search(m_PeerOutfitConditions.begin(),m_PeerOutfitConditions.end(),gate.key));
        const auto value=StoryBit(gate.peer);
        if (value==StoryState::Unknown || (value==StoryState::Set)==active) continue;
        const auto peer=gate.peer;
        peer.SignalInputPin(active ? ZString("SetTrue") : ZString("SetFalse"));
        if (!m_DeviceEpoch.Accepts(epoch)) return;
    }
}

// Resolve the particular native subaction underneath the stock dialogue
// activator. Ordinary NPC screenplays need no player action and have no receipt.
void SdkWorld::IndexTalkButton(uint64_t key,ZEntityType** object,ZEntityBlueprintFactoryBase* bp,int helper,int flag,int glow) {
    auto helperObject=bp->GetSubEntity(object,helper);
    auto* helperBlueprint=bp->GetSubEntityBlueprint(helper);
    if (!helperObject || !helperBlueprint) return;
    const auto child=[](auto* blueprint,uint64_t id) {
        const auto count=blueprint->GetSubEntitiesCount();
        for (int i=0;i<count;++i) if (blueprint->GetSubEntityId(i)==id) return i;
        return -1;
    };
    const int sub=child(helperBlueprint,0xB6DBA39A251BFEF1ull);
    if (sub<0) return;
    auto* subObject=helperBlueprint->GetSubEntity(helperObject,sub);
    auto* subBlueprint=helperBlueprint->GetSubEntityBlueprint(sub);
    if (!subObject || !subBlueprint) return;
    const int native=child(subBlueprint,0x8D3F75D05C8A615Bull);
    if (native<0) return;
    TalkButton button{};
    button.native.m_pObj=subBlueprint->GetSubEntity(subObject,native);
    button.helper.m_pObj=helperObject;
    button.flag.m_pObj=bp->GetSubEntity(object,flag);
    ZEntityRef actorLink; actorLink.m_pObj=bp->GetSubEntity(object,glow);
    button.actor=RouteLink(actorLink,"m_pActor");
    if (button.native && button.flag && button.actor) {
        m_KeyBricks[key]=m_IndexingBrick;
        m_TalkButtons.emplace(key,button);
    }
}

void SdkWorld::ObserveTalkSignal(const DevicePin& e) {
    const auto slot=m_TalkSignals.find(e.object);
    if (slot==m_TalkSignals.end()) return;
    const auto& signal=slot->second;
    const auto& choice=m_ChoiceEdges[signal.edge];
    auto& button=m_TalkButtons.at(choice.conversation);
    const auto pin=static_cast<ZHMPin>(e.pin);
    if (signal.native && !e.input && pin==ZHMPin::Started) {
        bool inRange=false;
        coop::Transform hero,at;
        if (Globals::ActorManager && GetLocalAvatar(hero)) {
            for (const auto& entry:Globals::ActorManager->m_activatedActors) {
                if (entry.m_entityRef.m_pObj!=button.actor.m_pObj) continue;
                auto* actor=entry.m_pInterfaceRef;
                inRange=actor && actor!=m_PartnerActor && actor->m_bEnabled && !ActorDown(actor) &&
                    ActorTransform(actor,at) && coop::Distance(hero.pos,at.pos)<=5.f;
                break;
            }
        }
        button.startRevision=m_StateControllers.at(choice.controller).selection.revision;
        if (choice.onStart) {
            auto& group=m_StateControllers.at(choice.controller);
            if (inRange && e.wear && e.wear==m_LocalWearSerial && OutfitHasRole(m_LocalProfessionKit,group.profession) &&
                StoryBit(group.localGate)==StoryState::Set) {
                group.choiceRevision=button.startRevision;
                group.choiceWear=e.wear;
                group.finishedDialogue=choice.conversation;
                group.choiceUntil=m_Now+2.;
                m_StatePollAt=0.;
            }
        } else button.use.Begin(e.time,inRange);
        return;
    }
    if (signal.native && !e.input && pin==ZHMPin::Interrupted) { button.use={}; return; }
    if (choice.onStart) return;
    const bool executed=signal.native && !e.input && pin==ZHMPin::Executed;
    const bool accepted=signal.flag ? ((e.input && e.pin==Hash::Crc32("SetTrue",7)) || (!e.input && pin==ZHMPin::OnTrue))
                                    : !signal.native && !e.input && pin==ZHMPin::Completed;
    if ((executed || accepted) && button.use.Finish(e.time,executed)) {
        auto& group=m_StateControllers.at(choice.controller);
        if (group.selection.revision!=button.startRevision) return;
        group.choiceRevision=button.startRevision;
        group.finishedDialogue=choice.conversation;
        group.choiceUntil=m_Now+2.;
        m_StatePollAt=0.;
    }
}

// Called on the game thread after the scene walk. Resolve the real reference
// array on each controller. An authored ordinal alone cannot identify a branch.
void SdkWorld::BindStoryRoutes(std::vector<WorldScript::Watched>& watch) {
    std::unordered_map<void*,uint64_t> refs;
    const auto alias=[&](void* slot,uint64_t key) {
        if (!slot) return;
        auto [it,inserted]=refs.emplace(slot,key);
        if (!inserted && it->second!=key) it->second=0;
    };
    for (const auto& [key,member]:m_StateMembers) {
        alias(member.script.m_pObj,key);
        alias(member.native.m_pObj,key);
    }
    const auto resolve=[&](const ZEntityRef& ref) {
        const auto it=refs.find(ref.m_pObj);
        return it==refs.end() ? uint64_t{} : it->second;
    };
    std::unordered_set<uint64_t> mixed,ambiguous;
    std::unordered_map<uint64_t,uint64_t> owners;
    for (auto& [key,group]:m_StateControllers) {
        bool simple=false,conditional=false;
        const auto count=VisitStoryLinks(group.native,"m_States",[&](const ZEntityRef& state) {
            const auto member=resolve(state);
            if (!member || std::find(group.members.begin(),group.members.end(),member)!=group.members.end()) return;
            group.members.push_back(member);
            if (m_StateMembers.at(member).conditional) conditional=true;
            else simple=true;
        });
        if (count<2 || group.members.size()!=count) { group.members.clear(); continue; }
        for (auto member:group.members)
            if (!owners.emplace(member,key).second) ambiguous.insert(member);
        const auto enabled=RouteLink(group.native,"m_rEnableCondition");
        if (enabled && !(group.parentState=resolve(enabled))) {
            const auto gate=m_ProfessionGates.find(enabled.m_pObj);
            if (gate==m_ProfessionGates.end() || !gate->second.role) { group.members.clear(); continue; }
            group.teamGate=gate->second.team; group.localGate=gate->second.local;
            group.profession=gate->second.role;
        }
        if (simple && conditional && !group.parentState) mixed.insert(key);
    }
    // A native call can select a subordinate journey and a different
    // top-level conditional route in one OnDone. Require both live setters,
    // their common output and unique ownership of every branch.
    const auto candidates=m_Coupled.size();
    std::erase_if(m_Coupled,[&](const auto& entry) {
        const auto& b=entry.second;
        const auto& r=b.route;
        const auto member=[&](uint64_t group,uint64_t id) {
            const auto groupIt=m_StateControllers.find(group);
            if (groupIt==m_StateControllers.end() || groupIt->second.members.empty() ||
                groupIt->second.teamGate || !owners.contains(id) || owners.at(id)!=group) return false;
            for (auto k:groupIt->second.members) if (ambiguous.contains(k)) return false;
            return true;
        };
        if (!member(r.main,r.prior) || !member(r.main,r.target) ||
            !member(r.root,r.idle) || !member(r.root,r.parent) ||
            !member(r.child,r.ready) || !member(r.child,r.step) ||
            m_StateControllers.at(r.child).parentState!=r.parent ||
            m_StateControllers.at(r.root).parentState || m_StateControllers.at(r.main).parentState ||
            !m_StateMembers.at(r.target).conditional || m_StateMembers.at(r.prior).conditional ||
            !m_RouteSetters.contains(b.setter) || !m_RouteSetters.contains(b.nextSetter) ||
            resolve(m_RouteSetters.at(b.setter))!=r.target || resolve(m_RouteSetters.at(b.nextSetter))!=r.step)
            return true;
        void* source=nullptr;
        int target=0,step=0;
        for (const auto& e:m_ChoiceEdges) if (e.conversation==r.source && !e.button) {
            if (!e.source || (source && source!=e.source)) return true;
            source=e.source;
            if (e.branch==b.setter) ++target;
            else if (e.branch==b.nextSetter) ++step;
            else if (m_RouteSetters.contains(e.branch) || owners.contains(e.branch)) return true;
        }
        if (target!=1 || step!=1) return true;
        mixed.insert(r.main);
        mixed.insert(r.root);
        m_CoupledSignals.push_back({source,Hash::Crc32("OnDone",6),r.source,false});
        m_CoupledSignals.push_back({m_StateMembers.at(r.parent).script.m_pObj,
            static_cast<uint32_t>(ZHMPin::OnTrue),r.source,true});
        if (const auto outputs=m_CompletionOutputs.find(r.source);outputs!=m_CompletionOutputs.end())
            for (const auto& [slot,pin]:outputs->second) m_CoupledSignals.push_back({slot,pin,r.source,false});
        return false;
    });
    if (candidates) CoopLog::Fmt(coop::LogLevel::Info,"route","bound %zu of %zu coupled journeys",m_Coupled.size(),candidates);
    // A player's completed conversation can also select an ordinary-only
    // branch set (the accusation in Dartmoor is one instance). AI-only
    // dialogue and ambiguous fan-out are excluded from guest proposals.
    std::erase_if(m_ChoiceEdges,[&](auto& choice) {
        if (m_Coupled.contains(choice.conversation)) return true;
        const auto dialogue=m_Conversations.find(choice.conversation);
        if (choice.onStart) {
            const auto setter=m_RouteSetters.find(choice.branch);
            if (setter==m_RouteSetters.end()) return true;
            choice.branch=resolve(setter->second);
        }
        const auto owner=owners.find(choice.branch);
        const bool admitted=choice.button ? m_TalkButtons.contains(choice.conversation) :
            dialogue!=m_Conversations.end() && dialogue->second.hero && !dialogue->second.lines.empty();
        if (!choice.source || !admitted || owner==owners.end() || ambiguous.contains(choice.branch)) return true;
        if (choice.onStart && !m_StateControllers.at(owner->second).profession) return true;
        choice.controller=owner->second;
        return false;
    });
    std::unordered_set<void*> unique,fanout;
    for (const auto& choice:m_ChoiceEdges)
        if (!unique.insert(choice.source).second) fanout.insert(choice.source);
    std::erase_if(m_ChoiceEdges,[&](const auto& choice){return fanout.contains(choice.source);});
    for (const auto& choice:m_ChoiceEdges)
        if (!m_StateControllers.at(choice.controller).parentState) mixed.insert(choice.controller);
    // Top-level routes contain ordinary and conditional branches. Also include
    // subcontrollers explicitly enabled by an admitted member (e.g. the walk
    // to the grave and the return). Cycles have no admitted root.
    std::erase_if(m_StateControllers,[&](const auto& entry) {
        return entry.second.members.empty() ||
            std::any_of(entry.second.members.begin(),entry.second.members.end(),[&](uint64_t id){return ambiguous.contains(id);});
    });
    BindSwitches(mixed);
    // A verified, performer-bound approach is a second kind of authored
    // entry point. Follow unique native enable links up to a valid root.
    const auto admit=[&](const auto& gate) {
        const auto owner=owners.find(gate.branch);
        if (owner==owners.end() || owner->second!=gate.controller) return;
        auto controller=gate.controller;
        std::unordered_set<uint64_t> seen;
        while (seen.insert(controller).second) {
            const auto node=m_StateControllers.find(controller);
            if (node==m_StateControllers.end()) break;
            const auto parent=node->second.parentState;
            if (!parent) { mixed.insert(controller); break; }
            const auto next=owners.find(parent);
            if (next==owners.end() || ambiguous.contains(parent)) break;
            controller=next->second;
        }
    };
    for (const auto& [key,gate]:m_Approaches) admit(gate);
    for (const auto& [key,g]:m_ActPhases) if (m_DialogueFlags.contains(g.screen)) admit(g);
    std::erase_if(mixed,[&](uint64_t key){return !m_StateControllers.contains(key);});
    size_t before;
    do {
        before=mixed.size();
        for (const auto& [key,group]:m_StateControllers) {
            const auto parent=owners.find(group.parentState);
            if (parent!=owners.end() && !ambiguous.contains(group.parentState) && mixed.contains(parent->second))
                mixed.insert(key);
        }
    } while (mixed.size()!=before);
    std::erase_if(m_StateControllers,[&](const auto& entry){return !mixed.contains(entry.first);});
    for (auto& [key,group]:m_StateControllers)
        if (group.parentState) group.parentController=owners.at(group.parentState);
    std::erase_if(m_ChoiceEdges,[&](const auto& choice){return !mixed.contains(choice.controller);});
    std::unordered_set<void*> conflictingSignals;
    const auto observe=[&](void* slot,size_t edge,uint32_t pin) {
        auto [it,inserted]=m_ChoiceSources.emplace(slot,ChoiceSignal{edge,pin});
        if (!inserted && (it->second.edge!=edge || it->second.pin!=pin)) conflictingSignals.insert(slot);
    };
    for (size_t i=0;i<m_ChoiceEdges.size();++i) {
        const auto& choice=m_ChoiceEdges[i];
        if (choice.button) {
            const auto& button=m_TalkButtons.at(choice.conversation);
            const auto bind=[&](void* object,bool native,bool flag) {
                auto [it,ok]=m_TalkSignals.emplace(object,TalkSignal{i,native,flag});
                if (!ok && (it->second.edge!=i || it->second.native!=native || it->second.flag!=flag))
                    conflictingSignals.insert(object);
            };
            bind(button.native.m_pObj,true,false);
            bind(button.flag.m_pObj,false,true);
            bind(button.helper.m_pObj,false,false);
            bind(choice.source,false,false);
            continue;
        }
        m_Conversations.at(choice.conversation).choiceController=choice.controller;
        observe(choice.source,i,Hash::Crc32("OnDone",6));
        if (const auto found=m_CompletionOutputs.find(choice.conversation);found!=m_CompletionOutputs.end())
            for (const auto& [slot,pin]:found->second) observe(slot,i,pin);
    }
    for (auto slot:conflictingSignals) { m_ChoiceSources.erase(slot); m_TalkSignals.erase(slot); }
    std::unordered_set<uint64_t> admittedButtons;
    for (const auto& edge:m_ChoiceEdges) if (edge.button) admittedButtons.insert(edge.conversation);
    std::erase_if(m_TalkButtons,[&](const auto& entry){return !admittedButtons.contains(entry.first);});
    m_CompletionOutputs.clear();
    // A terminal action can finish this screenplay or select a specific
    // sibling state. The original setter's reflected target proves which one.
    for (auto& [key,g]:m_ActPhases) if (g.terminalTarget!=g.screen) {
        const auto setter=m_RouteSetters.find(g.terminalTarget);
        if (setter!=m_RouteSetters.end()) g.terminalMember=resolve(setter->second);
    }
    m_RouteSetters.clear();
    std::unordered_set<void*> nativePins;
    for (const auto& signal:m_CoupledSignals) nativePins.insert(signal.object);
    for (const auto& [key,group]:m_Variations) {
        nativePins.insert(group.mode.m_pObj);
        for (const auto& entry:group.entries)
            for (const auto& ref:{entry.target,entry.mark,entry.poll,entry.relay}) nativePins.insert(ref.m_pObj);
    }
    std::erase_if(m_Approaches,[&](const auto& entry) {
        const auto& g=entry.second;
        const auto owner=owners.find(g.branch);
        return !mixed.contains(g.controller) || owner==owners.end() || owner->second!=g.controller;
    });
    for (const auto& [key,g]:m_Approaches) {
        for (const auto& ref:{g.nativeMode,g.peerValue,g.yes,g.no,g.poll,g.localGate,g.result})
            nativePins.insert(ref.m_pObj);
    }
    std::erase_if(m_ActPhases,[&](const auto& entry) {
        const auto& g=entry.second;
        const auto owner=owners.find(g.branch);
        const auto screen=m_DialogueFlags.find(g.screen);
        return !mixed.contains(g.controller) || owner==owners.end() || owner->second!=g.controller ||
            (g.terminalTarget!=g.screen && (!owners.contains(g.terminalMember) || owners.at(g.terminalMember)!=g.controller)) ||
            screen==m_DialogueFlags.end() || !screen->second.script || StoryBit(screen->second.flag)==StoryState::Unknown;
    });
    for (auto& [key,g]:m_ActPhases) {
        g.running=m_DialogueFlags.at(g.screen).flag;
        m_LocalConditionBindings.push_back(key);
        nativePins.insert(g.mode.m_pObj); nativePins.insert(g.done.m_pObj);
        for (const auto& e:g.effects)
            for (const auto& ref:{e.relay,e.poll,e.notice}) nativePins.insert(ref.m_pObj);
        for (const auto& e:g.entries)
            for (const auto& ref:{e.relay,e.poll,e.pending}) nativePins.insert(ref.m_pObj);
    }
    // Stable keys outlive a streamed native instance. The other player can
    // remain in this brick and must retain the last host-owned visit.
    for (const auto& entry:m_Approaches) m_LocalConditionBindings.push_back(entry.first);
    std::sort(m_LocalConditionBindings.begin(),m_LocalConditionBindings.end());
    m_LocalConditionBindings.erase(std::unique(m_LocalConditionBindings.begin(),m_LocalConditionBindings.end()),
                                  m_LocalConditionBindings.end());
    if (m_PhaseCandidates) CoopLog::Fmt(coop::LogLevel::Info,"screenplay","bound %zu of %zu loaded native sequences",m_ActPhases.size(),m_PhaseCandidates);
    if (!m_Approaches.empty()) CoopLog::Fmt(coop::LogLevel::Info,"route","bound %zu authored approach conditions",m_Approaches.size());
    for (const auto& [slot,gate]:m_ProfessionGates) {
        nativePins.insert(slot); nativePins.insert(gate.peer.m_pObj); nativePins.insert(gate.local.m_pObj);
        if (gate.poll) { nativePins.insert(gate.poll.m_pObj); nativePins.insert(gate.observation.m_pObj); }
    }
    for (const auto& [key,group]:m_StateControllers) {
        nativePins.insert(group.native.m_pObj);
        for (auto id:group.members) {
            const auto& member=m_StateMembers.at(id);
            nativePins.insert(member.script.m_pObj);
            nativePins.insert(member.native.m_pObj);
        }
    }
    std::erase_if(m_StateMembers,[&](const auto& entry){return !nativePins.contains(entry.second.native.m_pObj);});
    for (auto& point:watch) if (nativePins.contains(point.object)) point.shared=false;
    if (!mixed.empty()) CoopLog::Fmt(coop::LogLevel::Info,"route","bound %zu authored state controllers and %zu player dialogue choices",mixed.size(),m_ChoiceEdges.size());
}

void SdkWorld::RestoreStoryRoute(const State& state) {
    if (state.kind==DK::ActorKeyword) {
        ProjectKeyword(state,true);
        return;
    }
    if (m_Approaches.contains(state.key)) return;
    if (const auto i=m_ActPhases.find(state.key);i!=m_ActPhases.end()) {
        auto& g=i->second;
        if (!g.receipt.revision && state.second==g.branch) g.restore=state;
        m_RestoringRoutes.erase(state.key);
        return;
    }
    const auto it=m_StateControllers.find(state.key);
    if (it==m_StateControllers.end() || !it->second.published)
        m_RestoringRoutes[state.key]=state;
}

void SdkWorld::ResetStoryRoutes() {
    ResetKeywords();
    m_RestoringRoutes.clear();
    m_ApproachSession=false;
    {
        std::lock_guard lock(m_DeviceMutex);
        m_SwitchListening.store(false,std::memory_order_relaxed);
        for (auto& [key,input]:m_SwitchInputs) input={};
        m_PhaseListening=false;
        m_PhaseHooksEnabled.store(false,std::memory_order_relaxed);
        m_PhaseSignals.Reset(false,false);
    }
    m_ScreenplayPerformers.clear(); m_PhaseReadAt=m_PhaseModeAt=0.;
    for (auto& [key,g]:m_ActPhases) { g.receipt={}; g.armedVisit=0; g.nativeStart=0; g.playback.Clear(); g.live.Clear(); g.restore.reset(); }
    for (auto& [key,g]:m_Approaches) g.receipt={};
    m_ApproachModeAt=m_ApproachReadAt=0.;
    for (auto& [key,button]:m_TalkButtons) button.use={};
    for (auto& [key,pair]:m_Coupled) pair.receipt={};
    for (auto& [key,c]:m_Conversations) { c.startRevision=0; c.localPlayerLineUntil=0.; }
    for (auto& [key,group]:m_StateControllers) { group.selection={}; group.published=0; group.publishedVisit=0; group.finishedDialogue=0; group.choiceUntil=0.; }
    m_StatePollAt=0.;
}

uint64_t SdkWorld::CurrentStoryBranch(const StateController& group) const {
    // All members are retained only for this native index generation.
    if (group.teamGate && StoryBit(group.teamGate)!=StoryState::Set) return 0;
    if (group.parentState && ReadItemDisplay(m_StateMembers.at(group.parentState).native,"m_bIsCurrent")!=ItemDisplay::Visible)
        return 0;
    return coop::story::CurrentMember(group.members,[this](uint64_t id) {
        const auto value=ReadItemDisplay(m_StateMembers.at(id).native,"m_bIsCurrent");
        return value==ItemDisplay::Visible ? StoryState::Set :
               value==ItemDisplay::Hidden ? StoryState::Clear : StoryState::Unknown;
    });
}

coop::ProjectionResult SdkWorld::ProjectStoryRoute(const State& state,bool host) {
    using Result=coop::ProjectionResult;
    if (auto phase=m_ActPhases.find(state.key);phase!=m_ActPhases.end())
        return ProjectActPhase(state,phase->second,host);
    if (auto approach=m_Approaches.find(state.key);approach!=m_Approaches.end())
        return ProjectApproach(state,approach->second,host);
    const auto slot=m_StateControllers.find(state.key);
    if (slot==m_StateControllers.end()) return Result::AwaitingBinding;
    auto& group=slot->second;
    if (group.parentState!=state.second || std::find(group.members.begin(),group.members.end(),state.first)==group.members.end())
        return Result::Conflict;
    uint32_t visit=0, younger=state.revision;
    for (const auto* child=&group;child->parentController;) {
        const auto& parent=m_StateControllers.at(child->parentController);
        if (!parent.selection.revision) return Result::AwaitingDependency;
        if (parent.selection.wanted!=child->parentState || parent.selection.revision>=younger)
            return Result::Conflict;
        younger=parent.selection.revision;
        if (child==&group) visit=younger;
        child=&parent;
    }
    const auto current=CurrentStoryBranch(group);
    if (host && !m_RestoringRoutes.contains(state.key)) {
        group.selection.Select(state.first,state.revision,m_Now);
        group.published=state.first; group.publishedVisit=visit;
        return current==state.first ? Result::Confirmed : Result::Dispatched;
    }
    auto& delivery=group.selection;
    if (!host && group.choiceUntil>m_Now && delivery.revision==state.revision) return Result::AwaitingFeedback;
    delivery.Select(state.first,state.revision,m_Now);
    if (group.interactive && !host) {
        {
            std::lock_guard lock(m_DeviceMutex);
            auto& input=m_SwitchInputs.at(state.key);
            if (input.revision!=state.revision) input={};
            if (current==state.first) {
                input.Arm(current,state.revision);
                m_SwitchListening.store(true,std::memory_order_relaxed);
            }
            if (input.Waiting(state.revision,GetTickCount64())) return Result::AwaitingFeedback;
        }
        // Native playback can finish first on this client. Re-entering the
        // already heard branch would emit a second line and another start cue.
        if (delivery.matched) for (const auto& w:m_SwitchLayouts.at(state.key).outputs)
            if (w.edge.FinishedPlayback(state.first,current,delivery.matched)) return Result::Confirmed;
    }
    const bool due=delivery.Due(current,m_Now);
    if (!current) return Result::AwaitingDependency;
    if (current==state.first) {
        if (host) { m_RestoringRoutes.erase(state.key); group.published=current; group.publishedVisit=visit; }
        return Result::Confirmed;
    }
    if (!due) return delivery.attempts>=3 ? Result::Unconfirmed : Result::AwaitingFeedback;
    const auto generation=m_DeviceEpoch.Capture();
    const auto target=m_StateMembers.at(state.first).script;
    // The conditional wrapper polls the game's own predicate. The underlying
    // SetCurrent bypasses that check and must not be used here.
    target.SignalInputPin(ZString("SetTrue"));
    if (!m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
    if (delivery.wanted!=state.first || delivery.revision!=state.revision) return Result::AwaitingBinding;
    const auto after=CurrentStoryBranch(group);
    if (after==state.first) {
        delivery.Due(after,m_Now);
        if (group.interactive && !host) {
            std::lock_guard lock(m_DeviceMutex);
            m_SwitchInputs.at(state.key).Arm(after,state.revision);
            m_SwitchListening.store(true,std::memory_order_relaxed);
        }
        if (host) { m_RestoringRoutes.erase(state.key); group.published=after; group.publishedVisit=visit; }
        return Result::Confirmed;
    }
    return Result::AwaitingFeedback;
}

void SdkWorld::ObserveCoupled(const DevicePin& pin) {
    for (const auto& signal:m_CoupledSignals) {
        if (signal.object!=pin.object || signal.pin!=pin.pin) continue;
        auto& pair=m_Coupled.at(signal.source);
        const auto& r=pair.route;
        const auto& root=m_StateControllers.at(r.root).selection;
        const auto& main=m_StateControllers.at(r.main).selection;
        const auto& child=m_StateControllers.at(r.child).selection;
        if (!m_RouteHost && signal.entry && root.wanted==r.idle) pair.receipt.Enter(m_Now,root.revision);
        if (!signal.entry && main.wanted==r.prior && root.wanted==r.parent &&
            child.wanted==r.ready && child.revision>root.revision)
            pair.receipt.Finish(m_Now,main.revision,child.revision);
        m_StatePollAt=0.;
        CoopLog::Fmt(coop::LogLevel::Info,"route","native paired %s source=%016llx bases=%u/%u/%u",
            signal.entry?"entry":"completion",static_cast<unsigned long long>(r.source),
            root.revision,child.revision,main.revision);
    }
}

void SdkWorld::CollectCoupled(std::vector<State>& out) {
    for (auto& [key,pair]:m_Coupled) {
        const auto& r=pair.route;
        auto& root=m_StateControllers.at(r.root);
        auto& main=m_StateControllers.at(r.main);
        auto& child=m_StateControllers.at(r.child);
        auto& receipt=pair.receipt;
        const auto base=root.selection.revision;
        if (!base) continue;
        // A wrapper output may be forwarded only internally. A transition
        // away from a previously confirmed idle state is also an entry.
        if (!m_RouteHost && root.selection.wanted==r.idle && root.selection.matched && CurrentStoryBranch(root)==r.parent &&
            CurrentStoryBranch(child)==r.ready) receipt.Enter(m_Now,base);
        if (!m_RouteHost && receipt.TakeEntry(m_Now,base,root.selection.wanted==r.idle &&
                CurrentStoryBranch(root)==r.parent && CurrentStoryBranch(child)==r.ready)) {
            out.push_back({0,base,r.root,DK::StoryChoice,true,0,r.parent,r.source});
            root.choiceUntil=m_Now+2.;
            CoopLog::Fmt(coop::LogLevel::Info,"route","guest proposed paired entry revision=%u",base);
        }
        if (m_Now>=receipt.doneUntil || receipt.doneSent) continue;
        const auto first=CurrentStoryBranch(main),second=CurrentStoryBranch(child);
        // A guest has to witness both consequences. On the host the
        // original drama may have dispatched just one by this tick.
        const bool reached=root.selection.wanted==r.parent && child.selection.wanted==r.ready &&
            child.selection.revision>base && main.selection.wanted==r.prior &&
            CurrentStoryBranch(root)==r.parent && (m_RouteHost ?
                ((first==r.target && (second==r.ready || second==r.step)) ||
                 (first==r.prior && second==r.step)) : first==r.target && second==r.step);
        if (!receipt.TakeDone(m_Now,main.selection.revision,child.selection.revision,reached)) continue;
        State request{0,main.selection.revision,r.main,DK::StoryChoice,true,0,r.target,r.source};
        request.companionRevision=child.selection.revision;
        out.push_back(request);
        if (!m_RouteHost) main.choiceUntil=child.choiceUntil=m_Now+5.;
        CoopLog::Fmt(coop::LogLevel::Info,"route","%s witnessed paired completion bases=%u/%u",
            m_RouteHost?"host":"guest",request.revision,request.companionRevision);
    }
}

std::optional<coop::story::CoupledRoute> SdkWorld::CoupledFor(uint64_t source) const {
    if (!m_InScene || !m_DoorsFound || !m_RouteHost || !WorldScript::Shared()) return {};
    const auto slot=m_Coupled.find(source);
    if (slot==m_Coupled.end()) return {};
    return slot->second.route;
}

coop::ProjectionResult SdkWorld::AdvanceCoupled(coop::story::CoupledProgress& pair,const State& request) {
    using Result=coop::ProjectionResult;
    const auto route=CoupledFor(request.second);
    if (!route || *route!=pair.route) return Result::Conflict;
    const auto r=*route;
    const auto epoch=m_DeviceEpoch.Capture();
    const auto current=[&] {
        if (!m_DeviceEpoch.Accepts(epoch) || !m_InScene || !m_RouteHost) return false;
        const auto matches=[&](uint64_t id,uint64_t member,uint32_t revision) {
            const auto group=m_StateControllers.find(id);
            return group!=m_StateControllers.end() && group->second.selection.revision==revision &&
                group->second.selection.wanted==member;
        };
        return matches(r.main,r.prior,request.revision) && matches(r.child,r.ready,request.companionRevision) &&
               matches(r.root,r.parent,pair.parentVisit);
    };
    if (m_RestoringRoutes.contains(r.main) || m_RestoringRoutes.contains(r.root) ||
        m_RestoringRoutes.contains(r.child)) return Result::AwaitingDependency;
    if (!current()) return Result::Conflict;
    const auto result=pair.Advance([&](uint64_t id)->uint64_t {
        return current() ? CurrentStoryBranch(m_StateControllers.at(id)) : 0;
    },[&](uint64_t member) {
        if (!current() || !m_StateMembers.contains(member)) return false;
        const auto wrapper=m_StateMembers.at(member).script;
        if (!wrapper) return false;
        wrapper.SignalInputPin(ZString("SetTrue"));
        return current();
    });
    if (!current()) return Result::Conflict;
    if (result==Result::Confirmed) m_StatePollAt=0.;
    return result;
}

// Only the opening of a paired journey is a single-controller choice.
coop::ProjectionResult SdkWorld::TryCoupled(const State& request,uint64_t previous,State& selected) {
    using Result=coop::ProjectionResult;
    const auto r=m_Coupled.at(request.second).route;
    if (request.wearRevision || request.companionRevision || request.key!=r.root ||
        !request.revision) return Result::Conflict;
    if (m_RestoringRoutes.contains(r.main) || m_RestoringRoutes.contains(r.root) ||
        m_RestoringRoutes.contains(r.child)) return Result::AwaitingDependency;
    const auto epoch=m_DeviceEpoch.Capture();
    const auto& root=m_StateControllers.at(r.root);
    const auto gate=CurrentStoryBranch(root);
    if (!gate) return Result::AwaitingDependency;
    if (root.selection.revision!=request.revision || !r.Entry(previous,gate,request.first,request.revision))
        return Result::Conflict;
    if (gate!=r.parent) {
        const auto wrapper=m_StateMembers.at(r.parent).script;
        wrapper.SignalInputPin(ZString("SetTrue"));
        if (!m_DeviceEpoch.Accepts(epoch)) return Result::AwaitingBinding;
        if (CurrentStoryBranch(m_StateControllers.at(r.root))!=r.parent) return Result::AwaitingFeedback;
    }
    selected={0,0,request.key,DK::StoryRoute,true,0,request.first};
    CoopLog::Fmt(coop::LogLevel::Info,"route","host confirmed paired entry base=%u",request.revision);
    return Result::Confirmed;
}

void SdkWorld::CollectStoryRoutes(std::vector<State>& out) {
    if (m_Now<m_StatePollAt || m_StateControllers.empty()) return;
    m_StatePollAt=m_Now+.15;
    const auto epoch=m_DeviceEpoch.Capture();
    CollectCoupled(out);
    for (auto& [key,group]:m_StateControllers) {
        if (m_RouteHost) {
            if (const auto pending=m_RestoringRoutes.find(key);pending!=m_RestoringRoutes.end()) {
                const auto saved=pending->second;
                const auto result=ProjectStoryRoute(saved,true);
                if (!m_DeviceEpoch.Accepts(epoch)) return;
                if (result==coop::ProjectionResult::Unconfirmed || result==coop::ProjectionResult::Conflict)
                    m_RestoringRoutes.erase(key);
                else continue;
            }
            const auto current=CurrentStoryBranch(group);
            const auto visit=group.parentController ? m_StateControllers.at(group.parentController).selection.revision : 0;
            if (!current || (current==group.published && visit==group.publishedVisit)) continue;
            out.push_back({0,0,key,DK::StoryRoute,true,0,current,group.parentState});
        } else if (group.finishedDialogue && group.choiceUntil>m_Now) {
            const auto current=CurrentStoryBranch(group);
            const auto source=std::find_if(m_ChoiceEdges.begin(),m_ChoiceEdges.end(),[&](const auto& edge) {
                return edge.conversation==group.finishedDialogue && edge.controller==key && edge.branch==current;
            });
            if (source!=m_ChoiceEdges.end()) {
                if (group.selection.wanted!=current && group.selection.revision==group.choiceRevision) {
                    if (source->onStart && (group.choiceWear!=m_LocalWearSerial ||
                        !OutfitHasRole(m_LocalProfessionKit,group.profession) || StoryBit(group.localGate)!=StoryState::Set)) {
                        group.finishedDialogue=0;
                        continue;
                    }
                    State request{0,group.choiceRevision,key,DK::StoryChoice,true,0,current,source->conversation};
                    if (source->onStart) request.wearRevision=group.choiceWear;
                    out.push_back(request);
                    CoopLog::Fmt(coop::LogLevel::Debug,"route","guest completed source=%016llx controller=%016llx base=%u",
                        static_cast<unsigned long long>(source->conversation),static_cast<unsigned long long>(key),group.choiceRevision);
                }
                group.finishedDialogue=0;
            }
        } else if (group.selection.wanted) {
            if (group.interactive) {
                const auto current=CurrentStoryBranch(group);
                std::lock_guard lock(m_DeviceMutex);
                auto& input=m_SwitchInputs.at(key);
                if (input.Consume(group.selection.revision,current,GetTickCount64()))
                    out.push_back({0,input.revision,key,DK::StoryChoice,true,0,current,input.edge.source});
            }
            State committed{0,group.selection.revision,key,DK::StoryRoute,true,0,group.selection.wanted,group.parentState};
            ProjectStoryRoute(committed,false);
            if (!m_DeviceEpoch.Accepts(epoch)) return;
        }
    }
}

coop::ProjectionResult SdkWorld::TryStoryChoice(const State& request,uint64_t previous,State& selected) {
    using Result=coop::ProjectionResult;
    if (!WorldScript::Shared() || !m_InScene || !m_DoorsFound) return Result::AwaitingBinding;
    if (m_Coupled.contains(request.second)) return TryCoupled(request,previous,selected);
    if (request.companionRevision) return Result::Conflict;
    const auto slot=m_StateControllers.find(request.key);
    if (slot==m_StateControllers.end()) return Result::AwaitingBinding;
    auto& group=slot->second;
    if (m_RestoringRoutes.contains(request.key)) return Result::AwaitingDependency;
    // A nested choice must refer to a host-published visit. Without that
    // baseline a delayed conversation cannot identify which visit it used.
    if (group.parentState && !request.revision) return Result::Conflict;
    if (group.interactive) {
        const auto& outputs=m_SwitchLayouts.at(request.key).outputs;
        if (request.wearRevision || std::none_of(outputs.begin(),outputs.end(),[&](const auto& w){
            return w.edge.Matches(request.second,request.first,request.revision,previous);
        })) return Result::Conflict;
    } else {
        const auto source=std::find_if(m_ChoiceEdges.begin(),m_ChoiceEdges.end(),[&](const auto& choice) {
            return choice.controller==request.key && choice.branch==request.first && choice.conversation==request.second;
        });
        if (source==m_ChoiceEdges.end() || source->onStart!=(request.wearRevision!=0)) return Result::Conflict;
        if (source->onStart && !OutfitHasRole(m_PeerProfessionKit,group.profession)) return Result::Conflict;
    }
    auto current=CurrentStoryBranch(group);
    if (!current) return Result::AwaitingDependency;
    if (current!=request.first) {
        // The native host may have taken another branch since its last poll.
        if (!coop::story::CanChangeBranch(previous,current,request.first)) return Result::Conflict;
        const auto generation=m_DeviceEpoch.Capture();
        m_StateMembers.at(request.first).script.SignalInputPin(ZString("SetTrue"));
        if (!m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
        current=CurrentStoryBranch(group);
        if (current!=request.first) return Result::AwaitingFeedback;
    }
    selected={0,0,request.key,DK::StoryRoute,true,0,current,group.parentState};
    return Result::Confirmed;
}
