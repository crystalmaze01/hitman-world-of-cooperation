// Terminal stages are read from the native opportunity controller. HUD tracking, reveal,
// dialogue completion and availability alone cannot commit a terminal outcome.
namespace {
using Terminal=coop::story::Terminal;
constexpr uint64_t c_TerminalSlot=0xF41B74C7129E2B51ull;

bool ReadEndingBits(const std::array<ZEntityRef,3>& refs,Terminal& result) {
    std::array<bool,3> values{};
    for (size_t i=0; i<refs.size(); ++i) {
        const auto bit=StoryBit(refs[i]);
        if (bit==StoryState::Unknown) return false;
        values[i]=bit==StoryState::Set;
    }
    result=coop::story::NativeTerminal(values[0],values[1],values[2]);
    return result!=Terminal::None || (!values[0] && !values[1] && !values[2]);
}
Terminal EndingPin(uint32_t pin) {
    static const auto finished=Hash::Crc32("Finished",8);
    static const auto failed=Hash::Crc32("Failed",6);
    static const auto disabled=Hash::Crc32("Disabled",8);
    if (pin==finished) return Terminal::Finished;
    if (pin==failed) return Terminal::Failed;
    if (pin==disabled) return Terminal::Disabled;
    return Terminal::None;
}
}

void SdkWorld::IndexStoryEnding(uint64_t parent,uint64_t id,uint64_t key,const ZEntityRef& ref,void* root) {
    switch (id) {
        case coop::story::MainIntel:            // Opportunity (modern)
        case 0x2A71CFA6AC26BF6Eull: {         // Opportunity_Main (legacy)
            const uint64_t slot=DeviceChild(key,c_TerminalSlot);
            Indexed(m_Endings,slot).controller=ref;
            m_EndControllers[ref.m_pObj]=slot;
            break;
        }
        // Stock Opportunity controller: Finished/Failed/Disabled directly set these
        // three instance-local latches. They are read-only to this adapter.
        case 0xD4545477EECB4FF4ull: case 0x17EB1A78238443CBull: case 0xD5538F5E78371C95ull: {
            auto slot=DeviceChild(DeviceChild(parent,coop::story::MainIntel),c_TerminalSlot);
            size_t index=id==0xD4545477EECB4FF4ull ? 0 : id==0x17EB1A78238443CBull ? 1 : 2;
            m_Endings[slot].terminalBits[index]=ref;
            break;
        }
        // Native intel in the completion, failure and legacy terminal templates.
        case 0x289454CBA36B7704ull: // TargetDead wraps the stock OpportunityBypass.
            m_EndStageAliases.emplace_back(root,ref.m_pObj);
            break;
        case 0x10F725721FEB3E90ull: case 0xE29571488E76F363ull:
        case 0x126065020AA4D8A3ull: case 0x24606238627C9C87ull:
        case 0x7C52EE2E4675ECE1ull: case 0x9F95843A0DB78A48ull:
            m_EndStages[root].intel=ref;
            m_EndStages[root].key=parent;
            break;
        case 0xF5712F65CDF061FFull: case 0x423C3B64491F68DDull:
        case 0x9A62264C9F121817ull: case 0x369DF187288B3651ull:
            m_EndStages[root].unlockInput=ref;
            break;
        // The corresponding stage-local availability latch. A writable gate is
        // accepted only when the intel actually references this exact instance.
        case 0xB1FCD214259C0F2Cull: case 0xC109028EED591E11ull:
        case 0x81620233EDD03C25ull: case 0xE9640EDF29AAE885ull:
        case 0x41E28728769758A3ull: case 0x59F49314C0FD97Cull:
            m_EndStages[root].gate=ref;
            break;
    }
}

void SdkWorld::BindStoryEndings(std::unordered_set<void*>& excluded) {
    std::unordered_map<void*,const EndStage*> resolved;
    for (auto& [root,stage] : m_EndStages) {
        if (!stage.intel) continue;
        const auto flag=[&](const char* name){return ReadItemDisplay(stage.intel,name)==ItemDisplay::Visible;};
        stage.role=coop::story::NativeTerminal(flag("m_bFinishedStage"),flag("m_bFailedStage"),flag("m_bDisabledStage"));
        if (stage.role==Terminal::Failed || stage.role==Terminal::Disabled) {
            excluded.insert(root);
            excluded.insert(stage.intel.m_pObj);
            if (stage.unlockInput) m_StoryInputs.push_back({stage.unlockInput,root});
        }
        if (!stage.gate || !stage.key || StoryBit(stage.gate)==StoryState::Unknown ||
            RouteLink(stage.intel,"m_rAvailableCondition").m_pObj!=stage.gate.m_pObj) stage.gate={};
        resolved[root]=&stage;
        resolved[stage.intel.m_pObj]=&stage;
    }
    for (const auto& [wrapper,child] : m_EndStageAliases) {
        const auto it=resolved.find(child);
        if (it!=resolved.end()) {
            auto* stage=it->second;
            resolved.try_emplace(wrapper,stage);
        }
    }
    m_EndStageAliases.clear();
    for (auto& [key,story] : m_Endings) {
        if (!story.controller) continue;
        if (story.terminalBits[0] && story.terminalBits[1] && story.terminalBits[2]) m_EndScan.push_back(key);
        for (const char* field:{"m_aFinishedStages","m_aFailedStages","m_aDisabledStages"}) {
            VisitStoryLinks(story.controller,field,[&](const ZEntityRef& ref) {
                const auto it=resolved.find(ref.m_pObj);
                if (it==resolved.end() || it->second->role==Terminal::None) {
                    // Legacy finished arrays can contain disabled stages. An opaque
                    // member prevents unique attribution for either native output.
                    story.ambiguous=~0u;
                    return;
                }
                const auto& stage=*it->second;
                if (!stage.gate) { story.ambiguous|=1u<<unsigned(stage.role); return; }
                if (std::none_of(story.stages.begin(),story.stages.end(),[&](const auto& s){return s.key==stage.key;}))
                    story.stages.push_back(stage);
            });
        }
    }
    size_t branches=0;
    for (const auto& [key,story]:m_Endings) branches+=story.stages.size();
    CoopLog::Fmt(coop::LogLevel::Info,"story","terminal index: %zu controllers, %zu latch sets, %zu typed branches",
        m_EndControllers.size(),m_EndScan.size(),branches);
    m_EndStages.clear();
}

void SdkWorld::PollStoryEnding(std::vector<State>& out) {
    if (m_EndScan.empty() || m_Now<m_NextEndScan) return;
    m_NextEndScan=m_Now+.15;
    auto key=m_EndScan[m_EndCursor++];
    if (m_EndCursor==m_EndScan.size()) m_EndCursor=0;
    const auto& story=m_Endings.at(key);
    Terminal role=Terminal::None;
    if (story.observed==Terminal::None && ReadEndingBits(story.terminalBits,role))
        ObserveStoryEnding(key,role,out);
}

void SdkWorld::ObserveStoryEnding(uint64_t key,Terminal role,std::vector<State>& out) {
    if (role==Terminal::None) return;
    auto& story=m_Endings.at(key);
    if (story.observed!=Terminal::None) return;
    story.observed=role;
    // Several failure conditions may be true together. Their reasons and
    // downstream effects can differ. Do not select one by iteration order.
    uint64_t selected=0;
    for (const auto& stage:story.stages) {
        if (stage.role!=role || StoryBit(stage.gate)!=StoryState::Set) continue;
        if (selected) { selected=0; break; }
        selected=stage.key;
    }
    if (story.ambiguous & (1u<<unsigned(role))) selected=0;
    story.observedKey=selected;
    out.push_back({0,0,key,DK::StoryTerminal,true,0,static_cast<uint64_t>(role),selected});
}

// true retires this pending projection. The authoritative fact lives in the journal.
bool SdkWorld::ApplyStoryEnding(const State& state) {
    const auto slot=m_Endings.find(state.key);
    if (slot==m_Endings.end() || !state.Valid()) return true;
    auto& story=slot->second;
    if (story.observed!=Terminal::None) {
        if (story.observed!=static_cast<Terminal>(state.first) || (state.second && story.observedKey && story.observedKey!=state.second))
            CoopLog::Fmt(coop::LogLevel::Warn,"story","native terminal already differs from host, opportunity %016llx",
                static_cast<unsigned long long>(state.key));
        return true;
    }
    if (!state.second || (story.ambiguous & (1u<<unsigned(state.first))) || story.delivery.retired) return true;
    if (m_Now<story.delivery.next) return false;
    Terminal current=Terminal::None;
    if (!ReadEndingBits(story.terminalBits,current) || current!=Terminal::None) return true;
    const auto found=std::find_if(story.stages.begin(),story.stages.end(),[&](const EndStage& s){
        return s.key==state.second && s.role==static_cast<Terminal>(state.first);
    });
    if (found==story.stages.end()) return true;
    const auto before=StoryBit(found->gate);
    if (story.delivery.Write(m_Now,before)) {
        const auto generation=m_DeviceEpoch.Capture();
        found->gate.SignalInputPin(ZString("SetTrue"));
        if (!m_DeviceEpoch.Accepts(generation)) return true;
        if (StoryBit(found->gate)==StoryState::Set) story.delivery.retired=true;
    } else if (before==StoryState::Clear && story.delivery.retired) {
        CoopLog::Fmt(coop::LogLevel::Warn,"story","native gate still clear, opportunity %016llx",
            static_cast<unsigned long long>(state.key));
    }
    return story.delivery.retired;
}
