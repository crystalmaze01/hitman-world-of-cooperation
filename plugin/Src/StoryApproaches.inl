// Called on the game thread. Each observation uses its actual actor's native
// approach condition and the visit to the state that enabled that drama.
std::span<const uint64_t> SdkWorld::SharedConditionBindings() const {
    if (!m_InScene || m_SceneClearing || !WorldScript::Shared()) return {};
    return m_LocalConditionBindings;
}

void SdkWorld::SetHostConditionBindings(const std::vector<uint64_t>& keys) {
    if (keys==m_HostConditionBindings) return;
    m_HostConditionBindings=keys;
    m_ApproachModeAt=m_PhaseModeAt=0.;
}

uint32_t SdkWorld::StoryVisit(uint64_t controller,uint64_t member) const {
    uint32_t visit=0;
    while (controller) {
        const auto group=m_StateControllers.find(controller);
        if (group==m_StateControllers.end()) return 0;
        const auto& route=group->second;
        if (!route.selection.revision || route.selection.wanted!=member) return 0;
        if (!visit) visit=route.selection.revision;
        if (route.parentController) {
            const auto parent=m_StateControllers.find(route.parentController);
            if (parent==m_StateControllers.end() || parent->second.selection.revision>=route.selection.revision) return 0;
        }
        member=route.parentState;
        controller=route.parentController;
    }
    return visit;
}

bool SdkWorld::SetApproachMode(ApproachGate& gate,StoryState value) {
    if (gate.applied && *gate.applied==value) return true;
    gate.applied.reset();
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return false;
    const auto mode=gate.nativeMode, peer=gate.peerValue;
    const auto set=[&](const ZEntityRef& ref,bool required) {
        const auto current=StoryBit(ref);
        if (current==StoryState::Unknown) return false;
        if ((current==StoryState::Set)==required) return true;
        ref.SignalInputPin(required ? ZString("SetTrue") : ZString("SetFalse"));
        return m_DeviceEpoch.Accepts(epoch) && StoryBit(ref)==(required ? StoryState::Set : StoryState::Clear);
    };
    // Hand over a true predicate without pulsing its ANY gate false.
    const bool applied=value==StoryState::Unknown ? set(mode,true) && set(peer,false)
                                                 : set(peer,value==StoryState::Set) && set(mode,false);
    if (applied) gate.applied=value;
    return applied;
}

coop::ProjectionResult SdkWorld::ProjectApproach(const State& state,ApproachGate& gate,bool host) {
    using R=coop::ProjectionResult;
    if (state.second!=gate.branch || (state.first!=gate.positive && state.first!=gate.negative)) return R::Conflict;
    const auto visit=StoryVisit(gate.controller,gate.branch);
    if (!visit) return R::AwaitingEntity;
    const auto value=state.first==gate.positive ? StoryState::Set : StoryState::Clear;
    if (!gate.receipt.Accept(visit,state.revision,value)) return R::Conflict;
    if (host) return R::Confirmed;
    if (!m_ApproachSession || !WorldScript::Shared() ||
        !std::binary_search(m_HostConditionBindings.begin(),m_HostConditionBindings.end(),state.key))
        return R::AwaitingFeedback;
    return SetApproachMode(gate,value) ? R::Confirmed : R::AwaitingFeedback;
}

void SdkWorld::ReconcileApproaches() {
    if (m_Approaches.empty() || m_Now<m_ApproachModeAt) return;
    m_ApproachModeAt=m_Now+.1;
    const bool follow=m_ApproachSession && !m_RouteHost && WorldScript::Shared();
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    for (auto& [key,gate]:m_Approaches) {
        StoryState mode=StoryState::Unknown;
        if (follow && std::binary_search(m_HostConditionBindings.begin(),m_HostConditionBindings.end(),key)) {
            const auto visit=StoryVisit(gate.controller,gate.branch);
            mode=gate.receipt.ForVisit(visit);
            if (mode==StoryState::Unknown &&
                (visit || ReadItemDisplay(m_StateMembers.at(gate.branch).native,"m_bIsCurrent")==ItemDisplay::Visible))
                mode=StoryState::Clear;
        }
        SetApproachMode(gate,mode);
        if (!m_DeviceEpoch.Accepts(epoch)) return;
    }
}

void SdkWorld::CollectApproaches(std::vector<State>& out) {
    if (!m_ApproachSession || !m_RouteHost || !WorldScript::Shared() || m_Approaches.empty() || m_Now<m_ApproachReadAt) return;
    m_ApproachReadAt=m_Now+.075;
    const auto epoch=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    for (const auto& [key,gate]:m_Approaches) {
        const auto visit=StoryVisit(gate.controller,gate.branch);
        if (!visit || ReadItemDisplay(m_StateMembers.at(gate.branch).native,"m_bIsCurrent")!=ItemDisplay::Visible) continue;
        const auto yes=gate.yes,no=gate.no,poll=gate.poll;
        for (const auto& latch:{yes,no}) {
            if (StoryBit(latch)!=StoryState::Set) continue;
            latch.SignalInputPin(ZString("SetFalse"));
            if (!m_DeviceEpoch.Accepts(epoch)) return;
        }
        poll.SignalInputPin(ZString("Poll"));
        if (!m_DeviceEpoch.Accepts(epoch)) return;
        const auto positive=StoryBit(yes),negative=StoryBit(no);
        if (positive==negative || positive==StoryState::Unknown || negative==StoryState::Unknown) continue;
        if (gate.receipt.ForVisit(visit)==positive) continue;
        out.push_back({0,0,key,DK::StoryRoute,true,0,positive==StoryState::Set ? gate.positive : gate.negative,gate.branch});
    }
}
