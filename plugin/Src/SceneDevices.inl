namespace { ZEntityRef RouteLink(const ZEntityRef& ref, const char* name); }
// Included by SdkWorld.cpp so the adapter shares the existing entity walk and property reader.
// Constants below are blueprint sub-entity ids in the local game assets, never memory addresses.
// Runtime keys include the complete brick/parent chain, separating instances of the same prefab.
namespace {
using DK = coop::DeviceKind;
using StoryBinding=coop::story::Binding;
using StoryState=coop::story::State;
StoryState StoryBit(const ZEntityRef& ref) {
    if (!ref) return StoryState::Unknown;
    const auto value=ReadItemDisplay(ref,"m_bValue");
    return value==ItemDisplay::Visible ? StoryState::Set :
           value==ItemDisplay::Hidden ? StoryState::Clear : StoryState::Unknown;
}
using State = coop::MsgSceneDevice;
const uint8_t* RouteProperty(const ZEntityRef&, const char*, size_t, const char*);
constexpr uint64_t c_LockdownKey = 0x8e03d26a5b0e117bull;
uint64_t DeviceChild(uint64_t parent, uint64_t id) {
    return (parent ^ id) * 0x100000001B3ull + 0x9E3779B97F4A7C15ull;
}
bool CloseInTime(uint64_t a, uint64_t b, uint64_t window) {
    return a && b && (a > b ? a - b : b - a) <= window;
}
}

namespace {
template<class Visit>
size_t VisitStoryLinks(const ZEntityRef& ref,const char* field,Visit visit) {
    using Typed=TArray<TEntityRef<void>>;
    using Plain=TArray<ZEntityRef>;
    if (auto* p=RouteProperty(ref,field,sizeof(Typed),"TArray<TEntityRef<")) {
        const auto& a=*reinterpret_cast<const Typed*>(p);
        if (a.size()<=128) for (const auto& x:a) if (x.m_entityRef) visit(x.m_entityRef);
        return a.size();
    } else if (auto* p=RouteProperty(ref,field,sizeof(Plain),"TArray<ZEntityRef>")) {
        const auto& a=*reinterpret_cast<const Plain*>(p);
        if (a.size()<=128) for (const auto& x:a) if (x) visit(x);
        return a.size();
    }
    return 0;
}
}

void SdkWorld::ClearDevices(bool newScene) {
    std::lock_guard lock(m_DeviceMutex);
    m_DeviceEpoch.Retire();
    m_PhaseHooksEnabled.store(false,std::memory_order_relaxed);
    m_PhaseSignals={};
    m_TalkButtons.clear(); m_TalkSignals.clear(); m_TalkNativeWatch.clear();
    if (newScene) { m_LocalConditionBindings.clear(); m_HostConditionBindings.clear(); }
    m_PhaseCandidates=0; m_ScreenplayPerformers.clear(); m_ActPhases.clear(); m_PhaseModeAt=m_PhaseReadAt=0.;
    m_VariationListening.store(false,std::memory_order_relaxed);
    m_VariationMarks.clear(); m_VariationNative.clear(); m_VariationTargets.clear();
    if (newScene) {
        m_VariationHistory.clear(); m_VariationObserved.clear(); m_RetargetedVariationWriters.clear();
    }
    m_KeywordCandidates.clear(); m_KeywordGroups.clear(); m_KeywordConflicts.clear(); m_KeywordReadAt=0.;
    m_VariationLeaves.clear(); m_VariationActors.clear(); m_Variations.clear(); m_VariationReadAt=m_VariationApplyAt=0.;
    m_Approaches.clear(); m_ApproachModeAt=0.; m_ApproachReadAt=0.;
    m_ProfessionGates.clear(); m_RouteSetters.clear(); m_ProfessionPoll=0.;
    if (newScene) { m_PeerOutfitConditions.clear(); m_LocalProfessionKit.clear(); m_PeerProfessionKit.clear(); m_LocalWearSerial=0; }
    m_SwitchListening.store(false,std::memory_order_relaxed);
    m_SwitchSignals.clear(); m_SwitchInputs.clear(); m_SwitchLayouts.clear();
    m_ChoiceEdges.clear(); m_ChoiceSources.clear(); m_CompletionOutputs.clear();
    m_Coupled.clear(); m_CoupledSignals.clear();
    m_StateMembers.clear(); m_StateControllers.clear(); m_StatePollAt=0.;
    m_ContractPins.clear();
    m_ContractCandidates.clear();
    m_RecipientCandidates.clear();
    m_GiveSources.clear(); m_GiveConsumers.clear(); m_HandInInventory.clear(); m_HandInSelections.Clear();
    m_GiveActions.clear(); m_GiveInventory.clear(); m_NewGiveInventory=false; m_HandInOfflineReset=false;
    if (newScene) m_HandInPlacedTypes.clear();
    // When any root retires we cannot prove the identity of both endpoints
    // of an already queued native pin. Rebuild durable facts from the journal.
    if (!newScene && m_SceneBricks.Retired()) m_DevicePins.clear();
    if (newScene) {
        m_MissionEventEpoch.Retire();
        m_RefugeChoices.Clear();
        m_RouteHost = m_RouteActive = false;
        m_RestoringRoutes.clear();
        m_NpcActivities.clear(); m_Speaking.clear(); m_PeerSpeaking.clear(); m_DialogueClaims.clear();
        m_DevicePins.clear(); m_DeviceEvents.clear(); m_DeviceWatch.clear();
        m_BlendPeer={}; m_BlendOwn=m_BlendLocked=0; m_BlendYield=false;
        m_Visit={}; m_LocalPhone=m_PeerPhone=0; m_PhoneUntil=0;
        m_EndPending.clear();
        m_ContractReceipts={};
        m_Access={}; m_AccessPickups.clear(); m_NextAccess=0.; m_ReshareAccess=false;
        m_PendingHiddenIds.clear();
        m_LastDumpKey = m_LastDumpAt = m_LastFireAction = m_LastFireAt = 0;
        m_FireMetricAt = m_HideMetricAt = m_LastHidden = m_LastHiddenAt = 0;
    }
    m_BlendCursor=0; m_BlendPoll=0;

    m_NextRouteRead = 0;
    m_RouteActors.clear();
    m_RoutePrincipals.clear();
    m_RouteIds.clear();
    m_ActorPaths.clear();
    m_ActivityPins.clear();
    m_Lines.clear(); m_Conversations.clear(); m_LineByPtr.clear();
    m_TalkRoles.clear(); m_TalkActors.clear();
    m_Roles.clear();
    m_RoleParts.clear();
    m_Acts.clear();
    m_Promoters.clear();
    m_CoverKeys.clear();
    m_Investigable.clear();

    m_Screenplays.clear();
    m_FollowBehaviors.clear();
    m_DialogueFlags.clear();
    m_NextDialogueScan = 0;

    m_IntelKeys.clear();
    m_NextIntelRead = 0;
    m_UnlinkedCover = 0;
    m_NextActivityScan = 0;

    // Scene entities have expired here. Forget only, never send a late Enable.
    m_BlendSpots.clear(); m_BlendProps.clear(); m_BlendTokens.clear();
    m_BlendZones.clear(); m_BlendHands.clear();

    m_GraveGuide=m_GraveIntro=m_CourierOpen=m_CourierDone=0;
    m_CourierNativeCondition=false;
    m_VisitFlag={}; m_VisitStarted={}; m_VisitSetter={}; m_VisitActor={}; m_VisitKey=0;
    m_Phones.clear(); m_PhoneActions.clear();

    m_Uses.clear(); m_UseSources.clear(); m_UseSelections.clear(); m_UseInventory.clear();
    m_TimedKeys.clear();
    if (newScene) m_UseHolds.Clear();
    m_UseGates.clear(); m_UseActions.clear();
    m_UseConflicts.Clear(); m_ConsumeChildren.clear(); m_DebitsKept=0;
    m_Devices.clear();
    m_StoryEdges.clear(); m_StoryWriters.clear(); m_StoryInputs.clear();
    m_EndStageAliases.clear(); m_EndStages.clear(); m_Endings.clear(); m_EndControllers.clear();
    m_EndScan.clear(); m_EndCursor=0; m_NextEndScan=0.;
    m_StagePrerequisites.clear(); m_StepOutputs.clear(); m_RevealOutputs.clear();
    m_StoryKeys.clear(); m_HandInKeys.clear(); m_NextStoryPoll=0.;
    m_AlarmHelpers.clear();
    m_DeviceByPtr.clear();
    m_ActionByPtr.clear();
    m_OffActions.clear();

    m_RatingController=m_RatingView=0; m_RatingLogged=false;
    m_DrawnRating=m_LastOwnRating=0;
    m_RatingRefresh=0;

    m_ActionOwners.Clear();
}

void SdkWorld::IndexDevice(uint64_t group,uint64_t parent, uint64_t id, uint64_t key, const ZEntityRef& ref,void* root) {
    // Resolve the stock interaction and its enable bits relative to the
    // exact wrapper instance. Discard candidate gates with no matching owner.
    if (group && parent==DeviceChild(group,0x27c14270e0610b70ULL)) {
        if (id==0x34a40c56ebe47d14ULL) Indexed(m_UseGates,parent).prompt=ref;
        if (id==0x50b8c8f323f42846ULL) Indexed(m_UseGates,parent).action=ref;
    }
    if (group && parent==DeviceChild(group,0xf736cbc06c26e4f6ULL)) {
        if (id==0x55fa7342b513f464ULL) Indexed(m_UseGates,group).prompt=ref;
        if (id==0xe820b0cf22f16a68ULL) Indexed(m_UseGates,group).allowed=ref;
    }
    // Stock timed objective. Require the activator and all three state
    // bits in the same instance before either reading or writing it.
    if (id==0x27c14270e0610b70ULL || id==0xbb7d0c0866e9659dULL ||
        id==0xce81c2d944b3e526ULL || id==0x82f388b8dd858b36ULL) {
        auto& d=Indexed(m_Devices,DeviceChild(parent,0x27c14270e0610b70ULL));
        d.kind=DK::TimedAction;
        if (id==0x27c14270e0610b70ULL) d.ref=ref;
        if (id==0xbb7d0c0866e9659dULL) d.feedback=ref;
        if (id==0xce81c2d944b3e526ULL) d.full=ref;
        if (id==0x82f388b8dd858b36ULL) d.room=ref;
        return;
    }
    // A logical source can appear in many nested, streamed instances.
    // Require the exact relative hierarchy, never just a matching pin name.
    if (id==0xf736cbc06c26e4f6ULL || id==0xafdccb3ff92ae738ULL || id==0x78a345f267f4f818ULL) {
        auto& use=Indexed(m_Uses,parent);
        if (id==0xf736cbc06c26e4f6ULL) use.interactions=ref;
        if (id==0xafdccb3ff92ae738ULL) use.mechanics=ref;
        if (id==0x78a345f267f4f818ULL) use.logic=ref;
    }
    if (group && id==0x82dab4fe32443300ULL && parent==DeviceChild(group,0xafdccb3ff92ae738ULL))
        Indexed(m_Uses,group).applied=ref;
    if (group && (id==0xb3e403dff6a8789eULL || id==0x16a16b3660e2bc3eULL) && parent==DeviceChild(group,0xf736cbc06c26e4f6ULL)) {
        if (id==0xb3e403dff6a8789eULL) Indexed(m_Uses,group).normal=ref;
        if (id==0x16a16b3660e2bc3eULL) Indexed(m_Uses,group).alternate=ref;
    }
    if (group && id==0x4256447be6185720ULL && parent==DeviceChild(group,0xf736cbc06c26e4f6ULL))
        Indexed(m_Uses,group).consumer=ref;
    if (id==0xcecae89ca8ed07f6ULL && parent) {
        auto [it,unique]=m_ConsumeChildren.emplace(parent,ref.m_pObj);
        if (!unique && it->second!=ref.m_pObj) it->second=nullptr;
    }
    if (id==0x59BAF1B21CA83390ull)
        m_RatingController=reinterpret_cast<uintptr_t>(ref.GetEntity());
    // Stock State/StateConditional expose ZStateEntity from this exact child.
    // The member's key is the authored wrapper instance, shared across PCs.
    if (id==0x101c483d6ac6d733ull || id==0xc072441f5d8771fbull) {
        ZEntityRef script(static_cast<ZEntityType**>(root));
        Indexed(m_StateMembers,parent)={parent,script,ref,id==0xc072441f5d8771fbull};
    }
    if (id==0xf7ac3d1bfc1a37a5ull) Indexed(m_StateControllers,parent).native=ref;
    IndexActivity(parent,id,key,ref);
    IndexStoryEnding(parent,id,key,ref,root);
    if (id==coop::story::RevealOutput || id==coop::story::PreviouslyRevealed) {
        auto& reveal=m_RevealOutputs[DeviceChild(parent,coop::story::RevealOutput)];
        reveal.fact=DeviceChild(parent,coop::story::Unlocked);
        if (id==coop::story::RevealOutput) reveal.output=ref;
        else reveal.profile=ref;
    }
    if (id==coop::story::UnlockSource || id==coop::story::CompletionSource ||
        id==coop::story::CompletedOutput || id==coop::story::PermanentPath) {
        auto& step=m_StepOutputs[DeviceChild(parent,coop::story::CompletedOnce)];
        if (id==coop::story::UnlockSource) step.unlock=ref;
        else if (id==coop::story::CompletionSource) step.conditions=ref;
        else if (id==coop::story::CompletedOutput) step.completed=ref;
        else step.permanentPath=ref;
    }
    switch (id) {
        case 0x7CA02802F4029756ull: // OpportunityStep completion inputs
        case 0x4B281F9344171303ull: // OpportunityStep unlock input
        case 0x7A3CF89D6F4FFD61ull: case 0x8F7F67608FD39DC9ull: // OpportunityStage
        case 0x8EB9CE6306A06530ull: case 0x2DD21F9CFE34FAB2ull: // OpportunityStageTemp
            if (coop::story::PositiveStage(group,parent,false)) {
                const auto gate=coop::story::DependentGate(id);
                m_StoryInputs.push_back({ref,root,gate ? DeviceChild(parent,gate) : 0,id==coop::story::UnlockSource});
            }
            break;
    }
    // Both heights of the Haven desk phone. The mesh belongs to the
    // nested landline accessory. Never reparent the setpiece or run its quest.
    if (id==0x8FEFE3978A96D17Full) Indexed(m_Phones,parent).mesh=ref;
    if (id==0x0AAEAACB5B4C1F15ull || id==0xE252206A56340061ull)
        m_PhoneActions[ref.m_pObj]=DeviceChild(parent,id==0x0AAEAACB5B4C1F15ull ?
            0xDBE368534F81B975ull : 0x7ACB79E96688F8E7ull);
    // Modern Opportunity and OpportunityStep are distinct from the older
    // OpportunityStage below. The same template appears under spatial,
    // area and actor wrappers. Parent paths disambiguate their instances.
    if (id==coop::story::Unlocked || id==coop::story::MainIntel || id==coop::story::Opportunity) {
        const auto instance=DeviceChild(parent,coop::story::Unlocked);
        auto& d=Indexed(m_Devices,instance);
        d.kind=DK::Story;
        d.story=StoryBinding::Reveal;
        d.stageRoot=root;
        if (id==coop::story::Unlocked) { d.ref=ref; m_StoryKeys.push_back(instance); }
        else if (id==coop::story::MainIntel) d.feedback=ref;
        else d.linked=ref;
        return;
    }
    if (id==coop::story::CompletedOnce || id==coop::story::ConditionsAndUnlocked ||
        id==coop::story::CompletionPermanent) {
        const auto instance=DeviceChild(parent,coop::story::CompletedOnce);
        auto& d=Indexed(m_Devices,instance);
        d.kind=DK::StoryCompleted;
        d.story=StoryBinding::Milestone;
        d.stageRoot=root;
        if (id==coop::story::CompletedOnce) { d.ref=ref; m_StoryKeys.push_back(instance); }
        else if (id==coop::story::ConditionsAndUnlocked) d.feedback=ref;
        else d.linked=ref;
        return;
    }
    if (id==coop::story::GraveGuide) m_GraveGuide=DeviceChild(key,0x2A71CFA6AC26BF6Eull);
    if (id==coop::story::GraveIntro) m_GraveIntro=key;
    if (id==0xE03979AB2A7BC928ull) m_VisitActor=ref; // Silvio, authored route performer
    if (id==coop::story::GraveRequest) m_VisitFlag=ref;
    if (id==coop::story::GraveStarted) m_VisitStarted=ref;
    if (id==coop::story::GraveSetter) {
        m_VisitSetter=ref;
        m_VisitKey=key;
        auto& request=Indexed(m_Devices,key);
        request.kind=DK::StoryPrerequisite;
        request.ref=ref;
        return;
    }
    if (const auto stage=coop::story::StageOf(id);stage!=coop::story::Stage::None) {
        if (!coop::story::PositiveStage(group,parent,false)) return;
        auto& d=Indexed(m_Devices,key);
        d.stageRoot=root;
        d.kind=stage==coop::story::Stage::Open ? DK::StoryStage : DK::StoryCompleted;
        d.ref=ref; d.story=StoryBinding::Outcome; d.teamStage=true;
        if (parent==DeviceChild(group,coop::story::CourierStage)) {
            if (id==coop::story::TempOpen) m_CourierOpen=key;
            else m_CourierDone=key;
        }
        m_StoryKeys.push_back(key);
        return;
    }
    if (coop::story::Outcome(id)) {
        auto& d=Indexed(m_Devices,key);
        d.kind=DK::StoryCompleted;
        d.stageRoot=root;
        d.story=StoryBinding::Outcome;
        d.ref=ref;
        m_StoryKeys.push_back(key);
        return;
    }
    // Shared Opportunity template. The main entry and its hint are
    // siblings. Keep their instance path so a different note is untouched.
    constexpr uint64_t story=0x2A71CFA6AC26BF6Eull, hint=0x2F63A86497B63B08ull;
    if (id==story || id==hint) {
        const auto instance=DeviceChild(parent,story);
        auto& d=Indexed(m_Devices,instance);
        d.kind=DK::Story;
        if (id==story) { d.stageRoot=root; d.ref=ref; m_IntelKeys.push_back(instance); }
        else d.feedback=ref;
        return;
    }
    // Recorder_A (0057F9CB591C5391). Keep the mission's native erase
    // action, completion signal and persistent flag on the same instance.
    constexpr uint64_t recorder=0xAECC0F00004ED389ull;
    constexpr uint64_t eraseAction=0x92414A5123F8053Cull;
    constexpr uint64_t erased=0x662A75293A480B65ull;
    if (id==recorder || id==eraseAction || id==erased) {
        const auto instance=DeviceChild(parent,recorder);
        auto& d=Indexed(m_Devices,instance);
        d.kind=DK::Recorder;
        if (id==recorder) { d.ref=ref; m_IntelKeys.push_back(instance); }
        else if (id==eraseAction) d.linked=ref;
        else d.feedback=ref;
        return;
    }
    // SetPiece_Surveillance_Camera_A (001E4C444002AC37): the per-instance
    // Intact bool starts true and only Camera_A.OnBroken clears it.
    constexpr uint64_t camera=0x7C78B12939F9BB5Full;
    if (id==camera || id==0x29D257CAC6C5AB6Cull) {
        const auto instance=DeviceChild(parent,camera);
        auto& d=Indexed(m_Devices,instance);
        d.kind=DK::Camera;
        if (id==camera) { d.ref=ref; m_IntelKeys.push_back(instance); }
        else d.feedback=ref;
        return;
    }
    // DataPackage 0022DF5998B2A080. Native Unlock drives the bool
    // referenced by the IntelEntity availability condition.
    constexpr uint64_t unlocked=0xC797D8A68C4535CCull;
    if (id==0xE54E202E6F01B413ull || id==0xFD45593C287E4097ull) {
        auto& intel=Indexed(m_Devices,DeviceChild(parent,unlocked));
        if (id==0xE54E202E6F01B413ull) intel.feedback=ref;
        else intel.linked=ref;
        return;
    }
    if (id == unlocked) {
        auto& intel = Indexed(m_Devices,key);
        intel.kind = DK::Intel;
        intel.ref = ref;
        m_IntelKeys.push_back(key);
        return;
    }
    // Berlin uses the same template for each agent. Its 'Identify Done'
    // input finishes the icon, reveals just that actor and unlocks the intel.
    constexpr uint64_t berlinDone=0xD6DCAFD2D47FBBB8ull;
    if (id==berlinDone || id==0x6BDD33409BC2B61Full) {
        const auto event=DeviceChild(parent,berlinDone);
        auto& d=Indexed(m_Devices,event);
        d.kind=DK::Investigation;
        d.identifyIcon=true; // this template uses In, contract events use Trigger
        if (id==berlinDone) { d.ref=ref; m_IntelKeys.push_back(event); }
        else d.feedback=ref;
        return;
    }
    // Mumbai routes the same listener to a persistent value and a contract
    // event. Recreate both edges, including when the peer joins after the line.
    constexpr uint64_t identify=0xF15F637C472983E2ull;
    if (id==0x4233B32AF0A5057Aull) {
        Indexed(m_Devices,DeviceChild(parent,identify)).feedback=ref;
        return;
    }
    // Whittleton Creek and Dartmoor can be indexed even if the SDK has no reflected event class.
    const bool namedClue = id==identify ||
        id==0xEA498F444DA1B06Eull || id==0x5B89D92C9B978A55ull || id==0x92B607BFFDB5EDE3ull ||
        id==0x55C3803E6BAADAE2ull || id==0x7C7894281BC3F034ull || id==0x2140D85AA3F338B3ull ||
        id==0x69C47FC6BC118BBBull || id==0x7DCEC0B750EEB070ull ||
        id==0xC3ABBC12E091BA38ull || id==0x4902A7BA5ACDF96Full || id==0x0CEF107BDDE4442Cull ||
        id==0xC5E2EA26C636ABE3ull || id==0x35BA9E120292BBB4ull;
    if (namedClue || (m_ContractEventType && ref.QueryInterface(m_ContractEventType))) {
        const auto* name=reinterpret_cast<const ZString*>(RouteProperty(ref,"m_sName",sizeof(ZString),"ZString"));
        if (namedClue || (name && name->size()>0 && name->size()<=100 && name->c_str() &&
            coop::InvestigationEvent(std::string_view(name->c_str(),name->size())))) {
            auto& objective=Indexed(m_Devices,key);
            objective.kind=DK::Investigation;
            objective.ref=ref;
            if (id==identify) m_IntelKeys.push_back(key);
        }
        return;
    }
    // 00CF5C1BD10C43E7: SetPiece_Activator_FireAlarm. Its NoTool helper has a
    // TurnOn input, and its AlarmActive.OnFalse resets that helper.
    switch (id) {
        // 0047A819C062FFB4: one independent value per native crowd map.
        // Both scripted ForceEvacuation and automatic panic flow through it.
        case 0xEF79EFC452FC6835ull:
            Indexed(m_Devices,key).kind = DK::CrowdGroup;
            Indexed(m_Devices,key).ref = ref;
            return;
        case 0x19C8B52EF6AD7B39ull:
            Indexed(m_Devices,parent).kind = DK::Fire;
            Indexed(m_Devices,parent).ref = ref;
            m_AlarmHelpers[key] = parent;
            return;
        case 0xBB57A8C0F769522Full: Indexed(m_Devices,parent).feedback = ref; return;
        // 00CF5C1BD10C43E7: the looping panel sound (not the button click).
        case 0xD5734B70CBD760C0ull:
            Indexed(m_Devices,key).kind = DK::Siren;
            Indexed(m_Devices,key).ref = ref;
            return;
        case 0x4AFF8A075AD4AD2Dull:
            Indexed(m_Devices,DeviceChild(parent, 0xD5734B70CBD760C0ull)).feedback = ref;
            return;
        case 0x971307EDF6D2ADE2ull:
            Indexed(m_Devices,DeviceChild(parent, 0xD5734B70CBD760C0ull)).soundInterrupt = ref;
            return;
        case 0x414239CCCB0F3B43ull:
            Indexed(m_Devices,DeviceChild(parent, 0xD5734B70CBD760C0ull)).soundBroken = ref;
            return;
        // 0056098CF4136A8D has a separate level sound with Break, and a
        // one-shot crowd evacuation transmitter driven by the lighting rig.
        case 0x2C656A91A31B6064ull:
            Indexed(m_Devices,key).kind = DK::Siren;
            Indexed(m_Devices,key).ref = ref;
            Indexed(m_Devices,key).breakSound = true;
            return;
        case 0xA07E560259643B36ull:
            Indexed(m_Devices,DeviceChild(parent, 0x2C656A91A31B6064ull)).feedback = ref;
            return;
        case 0x4A0E6083AA5D8178ull:
            Indexed(m_Devices,key).kind = DK::Crowd;
            Indexed(m_Devices,key).ref = ref;
            return;
        case 0xADB5C3312A1C0475ull:
            Indexed(m_Devices,DeviceChild(parent, 0x4A0E6083AA5D8178ull)).feedback = ref;
            return;
        // 00398A3D046FC377: the two actions underneath this particular NoTool helper.
        case 0x50B8C8F323F42846ull:
        case 0xD1B57683E18EAD24ull:
            if (auto it = m_AlarmHelpers.find(parent); it != m_AlarmHelpers.end()) {
                const auto role=id==0x50B8C8F323F42846ull ? coop::SceneActionOwners::Role::FireOn :
                    coop::SceneActionOwners::Role::FireOff;
                m_ActionOwners.Bind(key,it->second,role);
            }
            break;
        // 00998DF697D29EBD: storage component and the three actual script conditions.
        case 0x082907B703B7EAB2ull:
            Indexed(m_Devices,parent).kind = DK::Container;
            Indexed(m_Devices,parent).ref = ref;
            return;
        case 0x68DDC77227C912F4ull: Indexed(m_Devices,parent).room = ref; return;
        case 0xA444BA01E138FC23ull: Indexed(m_Devices,parent).occupiedValue = ref; return;
        case 0x795DB032C69BD2DFull: Indexed(m_Devices,parent).fullValue = ref; return;
        case 0x314BBAA45FC1CD3Dull: Indexed(m_Devices,parent).full = ref; return;
        case 0x6AB45E6911B44F4Cull: Indexed(m_Devices,parent).nonempty = ref; return;
        // Native sequence players target the two door meshes / single lid.
        // Key them by their sibling storage helper, never by the actor using it.
        case 0xE01CDD6FB094DAD8ull: Indexed(m_Devices,DeviceChild(parent,0x7B621FADD92A4D69ull)).closet = ref; return;
        case 0xEA3971A25E593E52ull: Indexed(m_Devices,DeviceChild(parent,0x7B621FADD92A4D69ull)).dumpTrack = ref; return;
        case 0x877D2A98C70671FDull: Indexed(m_Devices,DeviceChild(parent,0x7B621FADD92A4D69ull)).enterTrack = ref; return;
        case 0xB7B035173C8F91F8ull: Indexed(m_Devices,DeviceChild(parent,0x7B621FADD92A4D69ull)).leaveTrack = ref; return;
        case 0x44B2089F8C39BD03ull: Indexed(m_Devices,DeviceChild(parent,0x2094B5B7DF7899DEull)).closet = ref; return;
        case 0xEB200DE2E581B6F5ull: Indexed(m_Devices,DeviceChild(parent,0x2094B5B7DF7899DEull)).dumpTrack = ref; return;
        case 0x4ECC8A8E92450D9Cull: Indexed(m_Devices,DeviceChild(parent,0x2094B5B7DF7899DEull)).enterTrack = ref; return;
        case 0x54AD9C78A5971161ull: Indexed(m_Devices,DeviceChild(parent,0x2094B5B7DF7899DEull)).leaveTrack = ref; return;
        // 00E9FF12BE38DE4C and 008BABD81AFEC24A: the action and storage are siblings.
        case 0x8B46973C63233CF0ull: m_ActionOwners.Bind(key,DeviceChild(parent,0x7B621FADD92A4D69ull),coop::SceneActionOwners::Role::Dump); break;
        case 0x552D509FD9731D08ull: m_ActionOwners.Bind(key,DeviceChild(parent,0x2094B5B7DF7899DEull),coop::SceneActionOwners::Role::Dump); break;
    }
    m_ActionOwners.Inherit(parent,key);
    // Paris gameplay brick 0056098CF4136A8D uses these controller classes, including
    // two different VIPs. Bind by reflected class in every mission, never by name of an NPC.
    if (m_NodeType && ref.QueryInterface(m_NodeType)) {
        Indexed(m_Devices,key).kind = DK::EvacNode;
        Indexed(m_Devices,key).ref = ref;
    }
    if (m_VipType && ref.QueryInterface(m_VipType)) {
        Indexed(m_Devices,key).kind = DK::VIP;
        Indexed(m_Devices,key).ref = ref;
    }
    if (m_ZoneType && ref.QueryInterface(m_ZoneType)) {
        Indexed(m_Devices,key).kind = DK::Zone;
        Indexed(m_Devices,key).ref = ref;
        Indexed(m_Devices,key ^ c_LockdownKey).kind = DK::Lockdown;
        Indexed(m_Devices,key ^ c_LockdownKey).ref = ref;
    }
}

void SdkWorld::BindDevices(std::vector<WorldScript::Watched>& watch,bool refreshing) {
    std::erase_if(m_Uses,[](const auto& pair) {
        const auto& u=pair.second;
        return !u.logic || !u.interactions || !u.mechanics || !u.applied || !u.normal ||
               StoryBit(u.applied)==StoryState::Unknown;
    });
    for (const auto& [key,d]:m_Devices)
        if (d.kind==DK::TimedAction && d.ref && d.feedback && d.full && d.room &&
            StoryBit(d.feedback)!=StoryState::Unknown && StoryBit(d.full)!=StoryState::Unknown &&
            StoryBit(d.room)!=StoryState::Unknown) m_TimedKeys.push_back(key);
    std::erase_if(m_UseGates,[&](const auto& pair) {
        const auto& g=pair.second;
        if (!g.prompt || StoryBit(g.prompt)==StoryState::Unknown) return true;
        if (m_Uses.contains(pair.first)) return !g.allowed || StoryBit(g.allowed)==StoryState::Unknown;
        return !g.action || std::find(m_TimedKeys.begin(),m_TimedKeys.end(),pair.first)==m_TimedKeys.end();
    });
    if (!m_TimedKeys.empty() || !m_Uses.empty())
        CoopLog::Fmt(coop::LogLevel::Info,"interaction","timed=%zu, item applications=%zu, gates=%zu",
            m_TimedKeys.size(),m_Uses.size(),m_UseGates.size());
    BindBlend(watch);
    BindConversationParticipants();
    BindVariationActors();
    BindKeywordActors();
    for (auto& [object,leaf]:m_VariationLeaves) leaf=RouteLink(leaf,"m_rActor");
    BindStoryRoutes(watch);
    std::unordered_set<void*> localGive;
    size_t permissionCount=0;
    for (const auto& [key,action]:m_GiveActions) {
        localGive.insert(action.source.m_pObj);
        if (action.permission) { localGive.insert(action.permission.m_pObj); ++permissionCount; }
    }
    for (auto& point:watch) if (localGive.contains(point.object)) point.shared=false;
    if (!m_GiveActions.empty())
        CoopLog::Fmt(coop::LogLevel::Info,"hand-in","stock actions=%zu, permission conditions=%zu",m_GiveActions.size(),permissionCount);
    size_t counts[static_cast<size_t>(DK::Count)] {};
    size_t tracks = 0;
    // Some authors put a normal stage in the failure list. Only compare
    // scene-local identities. No remote pointer or template path is accepted.
    std::unordered_set<void*> failed;
    BindStoryEndings(failed);
    for (const auto& [key,d]:m_Devices) if (d.kind==DK::Story) {
        ZEntityRef instance;
        instance.m_pObj=static_cast<ZEntityType**>(d.stageRoot);
        for (const auto& controller:{instance,d.linked,d.feedback,d.ref}) {
            if (!controller) continue;
            const auto exclude=[&](const ZEntityRef& stage){failed.insert(stage.m_pObj);};
            VisitStoryLinks(controller,"m_aFailedStages",exclude);
            VisitStoryLinks(controller,"m_aDisabledStages",exclude);
        }
    }
    // Find the actual completion reader. Wrapped stages can expose Completed
    // through several aliases, and a failure stage can be linked by another brick.
    std::unordered_set<void*> rejectedConditions,acceptedConditions;
    for (const auto& input:m_StoryInputs) {
        if (input.unlockGetter) continue;
        void* sole=nullptr;
        const auto count=VisitStoryLinks(input.predicate,"m_aValues",[&](const auto& r){sole=r.m_pObj;});
        const auto found=m_ProfessionGates.find(sole);
        if (count!=1 || found==m_ProfessionGates.end() || !found->second.stage) continue;
        const auto d=m_Devices.find(input.dependent);
        if (failed.contains(input.root) || failed.contains(found->second.stage.m_pObj) ||
            d==m_Devices.end() || d->second.kind!=DK::StoryCompleted || failed.contains(d->second.ref.m_pObj))
            rejectedConditions.insert(sole);
        else acceptedConditions.insert(sole);
    }
    for (auto& [object,gate]:m_ProfessionGates) if (gate.stage)
        gate.excluded=!acceptedConditions.contains(object) || rejectedConditions.contains(object);
    const auto courier=m_Devices.find(m_CourierDone);
    if (courier!=m_Devices.end()) {
        for (const auto& input:m_StoryInputs) if (input.dependent==m_CourierDone) {
            VisitStoryLinks(input.predicate,"m_aValues",[&](const auto& value) {
                const auto it=m_ProfessionGates.find(value.m_pObj);
                if (it!=m_ProfessionGates.end() && it->second.stage && !it->second.excluded)
                    m_CourierNativeCondition=true;
            });
        }
    }
    if (!acceptedConditions.empty() || !rejectedConditions.empty())
        CoopLog::Fmt(coop::LogLevel::Info,"story","native player conditions: %zu accepted, %zu rejected, courier=%d",
            acceptedConditions.size(),rejectedConditions.size(),int(m_CourierNativeCondition));
    std::erase_if(m_StoryKeys,[&](uint64_t key) {
        const auto it=m_Devices.find(key);
        if (it==m_Devices.end()) return true;
        const auto& d=it->second;
        if (!d.stageRoot || (!failed.contains(d.stageRoot) && !failed.contains(d.ref.m_pObj))) return false;
        m_Devices.erase(it);
        return true;
    });
    // Resolve only after all template instances and existing dedicated adapters are indexed.
    for (const auto& c : m_ContractCandidates) {
        const auto gate=m_Devices.find(c.gate);
        if (gate==m_Devices.end() || gate->second.kind!=DK::HandIn || gate->second.handInResult) continue;
        if (m_Devices.contains(c.key)) continue;
        const auto* name=reinterpret_cast<const ZString*>(RouteProperty(c.target,"m_sName",sizeof(ZString),"ZString"));
        if (!name || name->size()==0 || name->size()>100) continue;
        m_KeyBricks[c.key]=c.brick;
        auto& d=m_Devices[c.key];
        d.kind=DK::Investigation;
        d.ref=c.target;
        d.contractReceipt=true;
    }
    m_ContractCandidates.clear();
    BindStoryInputs(failed);
    size_t sharedSteps=0;
    for (auto& [key,d] : m_Devices) {
        if (!d.ref || d.kind == DK::Count) continue;
        // A complete modern OpportunityStep contains all three children.
        // Partial matches retain the old permanent-only policy.
        if (d.story==StoryBinding::Milestone && d.feedback && d.linked) {
            d.story=StoryBinding::TeamStep;
            d.teamStage=true;
        }
        if (d.teamStage && d.kind==DK::StoryCompleted) ++sharedSteps;
        if (d.kind == DK::Container) {
            if (d.closet && d.dumpTrack && d.enterTrack && d.leaveTrack) {
                m_DeviceByPtr[d.closet.m_pObj] = key;
                m_DeviceByPtr[d.ref.m_pObj] = key;
                ++tracks;
            }
            const auto* mode = PropertyAddress(d.ref, "m_eBodyMode");
            if (!mode || !d.room || !d.full || !d.nonempty) continue;
            int32_t value;
            std::memcpy(&value, mode, sizeof(value));
            if (value < 0 || value > 3) continue;
            d.capacity = value == static_cast<int32_t>(ZHM5BodyContainer_EBCBodyMode::BC_2_VICTIMS) ? 2 : 1;
        }
        if (d.kind != DK::Lockdown) m_DeviceByPtr[d.ref.m_pObj] = key;
        if (d.feedback) m_DeviceByPtr[d.feedback.m_pObj] = key;
        if (d.kind==DK::Intel && d.linked) m_DeviceByPtr[d.linked.m_pObj]=key;
        if (d.soundInterrupt) m_DeviceByPtr[d.soundInterrupt.m_pObj] = key;
        if (d.soundBroken) m_DeviceByPtr[d.soundBroken.m_pObj] = key;
        ++counts[static_cast<unsigned>(d.kind)];
    }
    CoopLog::Fmt(coop::LogLevel::Info,"story","P29.18 supported steps=%zu",sharedSteps);
    CoopLog::Fmt(coop::LogLevel::Info,"story","indexed stories=%zu stages=%zu bindings=%zu",
        counts[static_cast<size_t>(DK::Story)],counts[static_cast<size_t>(DK::StoryStage)]+
        counts[static_cast<size_t>(DK::StoryCompleted)],m_StoryKeys.size());
    CoopLog::Fmt(coop::LogLevel::Info,"clue","indexed intel=%zu investigation=%zu",
        counts[static_cast<size_t>(DK::Intel)],counts[static_cast<size_t>(DK::Investigation)]);
    BindEvacuation();
    for (auto& w : watch) {
        const auto* binding=m_ActionOwners.Find(w.path);
        if (!binding || !m_Devices.contains(binding->owner)) continue;
        if (binding->role==coop::SceneActionOwners::Role::Dump) {
            if (!(w.type & static_cast<int32_t>(EActionType::AT_DUMPBODY))) continue;
        } else {
            if (!(w.type & static_cast<int32_t>(EActionType::AT_USE_HOLD))) continue;
            if (binding->role==coop::SceneActionOwners::Role::FireOff) m_OffActions.insert(w.object);
            w.shared=false;
        }
        m_ActionByPtr[w.object]=binding->owner;
    }
    {
        std::lock_guard lock(m_DeviceMutex);
        for (const auto& [key,use]:m_Uses)
            for (auto object:{use.logic.m_pObj,use.normal.m_pObj,use.alternate.m_pObj,use.interactions.m_pObj})
                if (object) m_UseSources.emplace(object,key);
        for (const auto& [key,gate]:m_UseGates) {
            if (gate.action) m_UseActions.emplace(gate.action.m_pObj,key);
            else if (const auto use=m_Uses.find(key);use!=m_Uses.end()) {
                for (auto obj:{use->second.normal.m_pObj,use->second.alternate.m_pObj})
                    if (obj) m_UseActions.emplace(obj,key);
            }
        }
        for (const auto& [key,use]:m_Uses) {
            if (!use.consumer || !use.normal || !m_UseGates.contains(key)) continue;
            const auto native=m_UseActions.find(use.normal.m_pObj);
            if (native==m_UseActions.end() || native->second!=key) continue;
            const auto path=DeviceChild(DeviceChild(key,0xf736cbc06c26e4f6ULL),0x4256447be6185720ULL);
            const auto child=m_ConsumeChildren.find(path);
            m_UseConflicts.Bind(key,use.normal.m_pObj,use.consumer.m_pObj,
                child==m_ConsumeChildren.end() ? nullptr : child->second);
        }
        m_ConsumeChildren.clear();
        for (auto& action:watch)
            if (m_UseSources.contains(action.object) || m_UseActions.contains(action.object)) action.shared=false;
        auto previous = std::move(m_DeviceWatch);
        m_DeviceWatch.clear();
        const auto watchObject = [&](void* object, uint64_t key) {
            if (!object) return;
            const auto tag=m_KeyBricks.find(key);
            m_DeviceWatch.emplace(object,tag==m_KeyBricks.end() ? 0 : tag->second);
        };
        m_ContractPins.clear();
        for (const auto& [key,action]:m_GiveActions) {
            const auto [it,unique]=m_GiveSources.emplace(action.source.m_pObj,HandInSource{key,action.item});
            if (!unique) it->second={}; // ambiguous helpers cannot identify a recipient
            if (auto* helper=action.consumer.m_pObj) {
                const auto [link,single]=m_GiveConsumers.emplace(helper,key);
                if (!single) link->second=0;
            }
        }
        for (const auto& [key,d]:m_Devices)
            if (d.contractReceipt) m_ContractPins.emplace(d.ref.m_pObj,key);
        m_TalkNativeWatch.clear();
        for (const auto& [object,key]:m_UseActions) {
            watchObject(object,key);
            m_TalkNativeWatch.insert(object);
        }
        for (const auto& [source,signal]:m_TalkSignals) {
            if (signal.native) m_TalkNativeWatch.insert(source);
            watchObject(source,m_ChoiceEdges[signal.edge].controller);
        }
        for (const auto& [source,signal]:m_ChoiceSources) watchObject(source,m_ChoiceEdges[signal.edge].controller);
        for (const auto& signal:m_CoupledSignals) watchObject(signal.object,m_Coupled.at(signal.source).route.main);
        for (const auto& [object,key]:m_EndControllers) watchObject(object,key);
        for (const auto& [object,key]:m_LineByPtr) watchObject(object,key);
        watchObject(m_VisitSetter.m_pObj,m_VisitKey);
        watchObject(m_VisitFlag.m_pObj,m_VisitKey);
        for (const auto& [object,key]:m_BlendZones) watchObject(object,key);
        for (const auto& [object,key]:m_BlendHands) watchObject(object,key);
        for (const auto& [object,key]:m_PhoneActions) watchObject(object,key);
        for (const auto& [object,key]:m_DeviceByPtr) watchObject(object,key);
        for (const auto& [object,key]:m_ActionByPtr) watchObject(object,key);
        std::erase_if(m_DevicePins,[&](const DevicePin& pin) {
            const auto old=previous.find(pin.object), current=m_DeviceWatch.find(pin.object);
            return old==previous.end() || !old->second || current==m_DeviceWatch.end() || old->second!=current->second;
        });
        m_SwitchSignals.clear();
        m_SwitchInputs.clear();
        for (const auto& [key,layout]:m_SwitchLayouts) {
            m_SwitchInputs.try_emplace(key);
            for (const auto& output:layout.outputs)
                m_SwitchSignals[output.object].push_back({key,output.pin,output.edge});
        }
        BindVariationSignals();
        BindPhaseSignals();
        // A refresh publishes only after receipts, inputs and selected
        // routes have been checked against the new native graph.
        if (!refreshing && m_InScene && !m_SceneClearing) m_DeviceEpoch.Bind();
    }
    CoopLog::Fmt(coop::LogLevel::Info,"interaction","bound shared inventory debit guards=%zu",m_UseConflicts.Count());
    CoopLog::Fmt(coop::LogLevel::Info,"device","indexed cameras=%zu recorders=%zu",counts[static_cast<size_t>(DK::Camera)],counts[static_cast<size_t>(DK::Recorder)]);
    CoopLog::Fmt(coop::LogLevel::Info, "device", "indexed fire=%zu zones=%zu VIP=%zu storage=%zu actions=%zu tracks=%zu sirens=%zu crowd=%zu",
        counts[0], counts[1], counts[2], counts[4], m_ActionByPtr.size(), tracks,
        counts[static_cast<size_t>(DK::Siren)], counts[static_cast<size_t>(DK::Crowd)]);
}

namespace {
// Only reflected, plain fields with the SDK size. No offsets or AI service casts.
const uint8_t* RouteProperty(const ZEntityRef& ref, const char* name, size_t size, const char* contains = nullptr) {
    if (!ref || !ref->GetType() || !ref->GetType()->m_pPropertyData) return nullptr;
    const auto* field = ref->GetType()->FindProperty(Hash::Crc32(name, std::strlen(name)));
    const auto* info = field ? field->GetPropertyInfo() : nullptr;
    const auto* type = info && info->m_propertyInfo.m_Type ? info->m_propertyInfo.m_Type->GetTypeInfo() : nullptr;
    if (!type || type->m_nTypeSize != size || (contains && (!type->pszTypeName || !std::strstr(type->pszTypeName,contains)))) return nullptr;
    return PropertyAddress(ref,name);
}

ZEntityRef RouteLink(const ZEntityRef& ref, const char* name) {
    ZEntityRef result;
    auto p = RouteProperty(ref,name,sizeof(TEntityRef<ZActor>),"TEntityRef");
    if (!p) p = RouteProperty(ref,name,sizeof(ZEntityRef),"ZEntityRef");
    if (p) std::memcpy(&result.m_pObj,p,sizeof(result.m_pObj));
    return result;
}
}

namespace {
bool StoryBinaryInputs(const ZEntityRef&,int,const ZEntityRef&,const ZEntityRef&);
struct ProfessionBinding { uint64_t root,flag,team,local,role,observation=0,poll=0,stage=0; };
struct ProfessionKit { uint64_t role; const char* repository; };
#include "ProfessionBindings.inc"
constexpr ProfessionBinding kStageConditionBindings[] = {
#include "StageConditionBindings.inc"
};
enum class ApproachSlot { Root, NativeMode, RemoteValue, Positive, Negative, Query, Source, Act, Role, Actor,
                    Controller, Branch, LocalGate, ResultGate };
using ApproachLayout=std::array<uint64_t,14>;
constexpr ApproachLayout kApproachBindings[] = {
#include "ApproachBindings.inc"
};
struct PhaseSpec {
    uint64_t root,mode,done,owner,branch,screen,actor,relay,poll,pending,target,stateChild,innerPoll;
    int index;
    bool terminal;
};
constexpr PhaseSpec kActPhaseBindings[]={
#include "ActPhaseBindings.inc"
};
struct PhaseEffectSpec { uint64_t root,mode,relay,poll,notice,target; };
constexpr PhaseEffectSpec kPhaseEffects[]={
#include "ActEffectBindings.inc"
};
bool OutfitHasRole(const std::string& id,uint64_t role) {
    return !id.empty() && std::any_of(std::begin(kProfessionKits),std::end(kProfessionKits),
        [&](const auto& kit){return kit.role==role && !_stricmp(id.c_str(),kit.repository);});
}
}

#include "ActorVariations.inl"
#include "ActorKeywords.inl"
#include "StoryApproaches.inl"
#include "StoryActPhases.inl"
#include "InteractionRoutes.inl"
#include "StoryRoutes.inl"
#include "StoryEndings.inl"

// Inspect authored pins once per blueprint, then resolve only matching edges
// per instance. The peer sends a journal key, never a pin name or reference.
void SdkWorld::IndexStoryEdges(ZEntityType** instance,ZEntityBlueprintFactoryBase* bp,uint64_t parent,int64_t count) {
    if (!bp->IsTemplateEntityBlueprintFactory()) return;
    auto [slot,fresh]=m_StoryEdges.try_emplace(bp);
    if (fresh) {
        const auto* graph=static_cast<ZTemplateEntityBlueprintFactory*>(bp)->m_pTemplateEntityBlueprint;
        if (!graph || graph->subEntities.size()!=count) return;
        // The stock give-item template sends ItemGiven at the animation cue
        // and has a separate ItemReset input. Match its actual gate and both
        // directions; a similarly named action in a different graph is local.
        const auto idAt=[&](int i)->uint64_t {return i>=0 && i<count ? bp->GetSubEntityId(i) : 0;};
        const bool talk=idAt(graph->rootEntityIndex)==0x0C164DD05FD7404Dull;
        // A sentinel root is common across unrelated mission bricks. Look for an
        // actual patch marker first. Build the child index only on matching graphs.
        static const auto byFlag=[] {
            std::unordered_map<uint64_t,const ProfessionBinding*> result;
            for (const auto& spec:kProfessionBindings) result.emplace(spec.flag,&spec);
            for (const auto& spec:kStageConditionBindings) result.emplace(spec.flag,&spec);
            return result;
        }();
        static const auto approachMarkers=[] {
            std::unordered_map<uint64_t,const ApproachLayout*> result;
            for (const auto& spec:kApproachBindings) result.emplace(spec[static_cast<size_t>(ApproachSlot::NativeMode)],&spec);
            return result;
        }();
        static const auto phaseMarkers=[] {
            std::unordered_map<uint64_t,std::vector<const PhaseSpec*>> markers;
            for (const auto& spec:kActPhaseBindings) markers[spec.mode].push_back(&spec);
            return markers;
        }();
        IndexInteractionLayout(slot->second.switches,*graph,bp,count);
        IndexKeywordLayout(slot->second.keywords,*graph,bp,count);
        IndexVariationLayout(slot->second.variations,*graph,bp,count);
        std::vector<const std::vector<const PhaseSpec*>*> phases;
        static constexpr CoupledSpec paired[]={
#include "CoupledRoutes.inc"
        };
        std::vector<const ApproachLayout*> approaches;
        std::vector<const ProfessionBinding*> matches;
        for (int i=0;i<count;++i) {
            const auto id=idAt(i);
            for (const auto& pair:paired)
                if (pair.source==id && pair.marker==idAt(graph->rootEntityIndex))
                    slot->second.coupled.push_back(pair);
            const auto phase=phaseMarkers.find(id);
            if (phase!=phaseMarkers.end() && idAt(graph->rootEntityIndex)==phase->second.front()->root)
                phases.push_back(&phase->second);
            const auto marker=approachMarkers.find(id);
            if (marker!=approachMarkers.end() && idAt(graph->rootEntityIndex)==(*marker->second)[static_cast<size_t>(ApproachSlot::Root)])
                approaches.push_back(marker->second);
            const auto found=byFlag.find(id);
            if (found!=byFlag.end() && idAt(graph->rootEntityIndex)==found->second->root)
                matches.push_back(found->second);
        }
        if (!matches.empty() || !approaches.empty() || !phases.empty()) {
            std::unordered_map<uint64_t,int> indices;
            for (int i=0;i<count;++i) indices.emplace(idAt(i),i);
            const auto index=[&](uint64_t id) {
                const auto it=indices.find(id);
                return id && it!=indices.end() ? it->second : -1;
            };
            for (const auto* specs:phases) {
                const auto& g=*specs->front();
                StoryGraph::PhaseSlots layout{index(g.mode),index(g.done),index(g.owner),index(g.branch),index(g.screen),index(g.actor)};
                if (std::min({layout.mode,layout.done,layout.owner,layout.branch,layout.screen,layout.actor})<0) continue;
                for (const auto* s:*specs) {
                    StoryGraph::PhaseSlots::Entry e{index(s->relay),index(s->poll),index(s->pending),index(s->target),s->stateChild,s->innerPoll,s->terminal};
                    if (s->index!=int(layout.entries.size()) || std::min({e.relay,e.poll,e.pending,e.target})<0) break;
                    layout.entries.push_back(e);
                }
                bool complete=true;
                for (const auto& e:kPhaseEffects) if (e.root==g.root && e.mode==g.mode) {
                    StoryGraph::PhaseSlots::Effect effect{index(e.relay),index(e.poll),index(e.notice),index(e.target)};
                    if (std::min({effect.relay,effect.poll,effect.notice,effect.target})<0) { complete=false; break; }
                    layout.effects.push_back(effect);
                }
                if (complete && layout.entries.size()==specs->size() && layout.entries.back().terminal)
                    slot->second.phases.push_back(std::move(layout));
            }
            for (const auto* spec:approaches) {
                std::array<int,14> slots;
                std::transform(spec->begin(),spec->end(),slots.begin(),index);
                if (std::find(slots.begin(),slots.end(),-1)==slots.end()) slot->second.approaches.push_back(slots);
            }
            for (const auto* spec:matches) {
                StoryGraph::ProfessionSlots t{index(spec->flag),index(spec->team),index(spec->local),spec->role,
                    index(spec->observation),index(spec->poll),index(spec->stage)};
                if (t.peer<0 || t.team<0 || t.local<0) continue;
                if (spec->stage && (t.observation<0 || t.poll<0 || t.stage<0)) continue;
                slot->second.professions.push_back(t);
            }
        }
        int gate=-1;
        for (const auto& pin:graph->inputPinForwardings) {
            if (pin.fromID==graph->rootEntityIndex && idAt(pin.fromID)==0xBF8B61958720FA03ull &&
                idAt(pin.toID)==0xD6ED03FEB3794C79ull && pin.fromPinName.ToStringView()=="SetTrue" &&
                pin.toPinName.ToStringView()=="SetCurrent" && pin.constantPinValue.IsEmpty())
                slot->second.setterTarget=pin.toID;
            if (idAt(pin.fromID)==coop::story::GiveItemRoot && idAt(pin.toID)==coop::story::GiveItemAvailable &&
                pin.fromPinName.ToStringView()=="ItemReset" && pin.toPinName.ToStringView()=="SetTrue")
                gate=pin.toID;
        }
        bool taken=false,mayRespond=false;
        for (const auto& pin:graph->pinConnections) {
            if (pin.toID<0 || pin.toID>=count || pin.fromID<0 || pin.fromID>=count) continue;
            const auto to=pin.toPinName.ToStringView();
            const auto from=pin.fromPinName.ToStringView();
            if (pin.toID==gate && to=="SetFalse" && from=="OnInteractionAnimEvent") taken=true;
            if (from=="ItemGiven" && to=="Start" && pin.constantPinValue.IsEmpty()) mayRespond=true;
            if (from=="ItemGiven" && to=="Trigger" && pin.constantPinValue.IsEmpty())
                slot->second.contracts.push_back({pin.fromID,pin.toID});
            if (from=="Started" && to=="SetTrue" && pin.constantPinValue.IsEmpty())
                slot->second.startedSetters.push_back({pin.fromID,pin.toID});
            if (from=="Completed" && to=="SetTrue" && pin.constantPinValue.IsEmpty()) {
                slot->second.buttonChoices.push_back({pin.fromID,pin.toID});
                if (talk && idAt(pin.fromID)==0x96FD541208EEA1EEull && idAt(pin.toID)==0xFEE8CBAC7177EBF1ull) {
                    slot->second.talkHelper=pin.fromID; slot->second.talkFlag=pin.toID;
                    for (int i=0;i<count;++i)
                        if (idAt(i)==0xEF41B0BD1D370294ull) slot->second.talkActor=i;
                }
            }
            if (from=="OnDone" && to=="SetTrue" && pin.constantPinValue.IsEmpty())
                slot->second.dialogueChoices.push_back({pin.fromID,pin.toID});
            const auto kind=coop::story::ClassifyWrite(from,to);
            if (kind!=coop::story::WriteKind::None) slot->second.writers.push_back({pin.toID,kind});
        }
        for (const auto& pin:graph->outputPinForwardings) {
            if (pin.toID!=graph->rootEntityIndex || pin.fromID==pin.toID || pin.fromID<0 || pin.fromID>=count ||
                pin.toPinName.ToStringView()!="OnDone" || !pin.constantPinValue.IsEmpty()) continue;
            const auto from=pin.fromPinName.ToStringView();
            if (from=="OnDone" || from=="OnTrue") slot->second.completionOutputs.emplace_back(pin.fromID,
                from=="OnTrue" ? static_cast<uint32_t>(ZHMPin::OnTrue) : Hash::Crc32("OnDone",6));
        }
        if (mayRespond) {
            coop::story::RecipientGraph responses;
            for (const auto& pin:graph->pinConnections) {
                if (pin.toID<0 || pin.toID>=count || pin.fromID<0 || pin.fromID>=count) continue;
                responses.Observe(pin.fromID,pin.toID,pin.fromPinName.ToStringView(),
                    pin.toPinName.ToStringView(),pin.constantPinValue.IsEmpty());
            }
            for (const auto& pin:graph->outputPinForwardings) {
                if (pin.toID<0 || pin.toID>=count || pin.fromID<0 || pin.fromID>=count) continue;
                responses.Forward(pin.fromID,pin.toID,pin.fromPinName.ToStringView(),
                    pin.toPinName.ToStringView(),pin.constantPinValue.IsEmpty());
            }
            slot->second.recipients=responses.Paths();
            slot->second.recipientJoins=std::move(responses.joins);
        }
        if (taken) slot->second.handInGate=gate;
    }
    if (const int gate=slot->second.handInGate; gate>=0) {
        ZEntityRef available;
        available.m_pObj=bp->GetSubEntity(instance,gate);
        const auto key=DeviceChild(parent,coop::story::GiveItemAvailable);
        if (StoryBit(available)!=StoryState::Unknown && !m_Devices.contains(key)) {
            auto& d=Indexed(m_Devices,key);
            d.kind=DK::HandIn; d.ref=available;
            m_HandInKeys.push_back(key);
            IndexGiveAction(instance,bp,key);
        }
    }
    for (const auto& [child,pin]:slot->second.completionOutputs)
        if (auto* object=bp->GetSubEntity(instance,child)) m_CompletionOutputs[parent].emplace_back(object,pin);
    const auto& layout=slot->second;
    BindKeywords(layout,instance,bp);
    BindVariations(layout,instance,bp,parent);
    IndexSwitches(layout,instance,bp,parent);
    if (layout.setterTarget>=0) {
        const ZEntityRef proxy(bp->GetSubEntity(instance,layout.setterTarget));
        if (const auto state=RouteLink(proxy,"m_rState")) m_RouteSetters.emplace(parent,state);
    }
    m_PhaseCandidates+=layout.phases.size();
    for (const auto& spec:layout.phases) {
        const auto ref=[&](int i){return ZEntityRef(bp->GetSubEntity(instance,i));};
        const auto key=[&](int i){return DeviceChild(parent,bp->GetSubEntityId(i));};
        PhaseGroup g{};
        g.controller=key(spec.owner); g.branch=key(spec.branch); g.screen=key(spec.screen);
        g.mode=ref(spec.mode); g.done=ref(spec.done); g.performer=ref(spec.actor);
        if (!g.performer || StoryBit(g.mode)==StoryState::Unknown || StoryBit(g.done)==StoryState::Unknown) continue;
        for (const auto& s:spec.entries) {
            PhaseGroup::Entry e{key(s.relay),ref(s.relay),ref(s.poll),ref(s.pending),ref(s.target),s.terminal};
            auto* actionBlueprint=bp->GetSubEntityBlueprint(s.target);
            if (s.stateChild && e.target) {
                auto* nested=actionBlueprint;
                if (!nested || !nested->IsTemplateEntityBlueprintFactory()) break;
                const auto child=[&](uint64_t id) {
                    for (int i=0;i<nested->GetSubEntitiesCount();++i)
                        if (nested->GetSubEntityId(i)==id) return ZEntityRef(nested->GetSubEntity(e.target.m_pObj,i));
                    return ZEntityRef{};
                };
                if (s.innerPoll && RouteLink(child(s.innerPoll),"m_rValueEntity").m_pObj!=g.mode.m_pObj) break;
                const auto count=nested->GetSubEntitiesCount();
                int stateIndex=0;
                while (stateIndex<count && nested->GetSubEntityId(stateIndex)!=s.stateChild) ++stateIndex;
                if (stateIndex==count) break;
                actionBlueprint=nested->GetSubEntityBlueprint(stateIndex);
                e.target=ZEntityRef(nested->GetSubEntity(e.target.m_pObj,stateIndex));
            }
            if (!e.relay || !e.target || StoryBit(e.pending)==StoryState::Unknown ||
                RouteLink(e.poll,"m_rValueEntity").m_pObj!=g.mode.m_pObj || (!e.terminal && !NativeActState(e.target))) break;
            if (e.terminal) g.terminalTarget=key(s.target);
            else e.emitter=NativeStartSource(e.target,actionBlueprint);
            g.entries.push_back(e);
        }
        if (g.entries.size()!=spec.entries.size()) continue;
        for (const auto& e:spec.effects) {
            PhaseGroup::Effect effect{key(e.relay),ref(e.relay),ref(e.poll),ref(e.notice),ref(e.target)};
            if (!effect.relay || !effect.target || StoryBit(effect.notice)==StoryState::Unknown ||
                RouteLink(effect.poll,"m_rValueEntity").m_pObj!=g.mode.m_pObj) break;
            g.effects.push_back(effect);
        }
        if (g.effects.size()!=spec.effects.size()) continue;
        m_ActPhases.emplace(key(spec.mode),std::move(g));
        m_KeyBricks[key(spec.mode)]=m_IndexingBrick;
    }
    for (const auto& slots:layout.approaches) {
        const auto ref=[&](ApproachSlot s) { return ZEntityRef(bp->GetSubEntity(instance,slots[static_cast<size_t>(s)])); };
        const auto key=[&](ApproachSlot s) { return DeviceChild(parent,bp->GetSubEntityId(slots[static_cast<size_t>(s)])); };
        const auto mode=ref(ApproachSlot::NativeMode),peer=ref(ApproachSlot::RemoteValue),yes=ref(ApproachSlot::Positive),no=ref(ApproachSlot::Negative),poll=ref(ApproachSlot::Query);
        const auto source=ref(ApproachSlot::Source),local=ref(ApproachSlot::LocalGate),result=ref(ApproachSlot::ResultGate);
        if (!source || !ref(ApproachSlot::Act) || !ref(ApproachSlot::Role) || !ref(ApproachSlot::Actor) || !poll ||
            StoryBit(mode)==StoryState::Unknown || StoryBit(peer)==StoryState::Unknown ||
            StoryBit(yes)==StoryState::Unknown || StoryBit(no)==StoryState::Unknown ||
            !StoryBinaryInputs(local,0,mode,source) || !StoryBinaryInputs(result,2,local,peer) ||
            RouteLink(poll,"m_rValueEntity").m_pObj!=source.m_pObj) continue;
        // The generator verifies the original act, its role, performer and
        // owning branch against the native TEMP and TBLU. Resolve the real
        // state controller below, after every linked brick has been indexed.
        m_Approaches.emplace(key(ApproachSlot::ResultGate),ApproachGate{mode,peer,yes,no,poll,local,result,
            key(ApproachSlot::Controller),key(ApproachSlot::Branch),key(ApproachSlot::Positive),key(ApproachSlot::Negative)});
        m_KeyBricks[key(ApproachSlot::ResultGate)]=m_IndexingBrick;
    }
    for (const auto& t:layout.professions) {
        const ZEntityRef flag(bp->GetSubEntity(instance,t.peer)), team(bp->GetSubEntity(instance,t.team));
        const ZEntityRef local(bp->GetSubEntity(instance,t.local));
        if (StoryBit(flag)==StoryState::Unknown || !StoryBinaryInputs(team,2,local,flag)) continue;
        ProfessionGate binding{flag,team,local,t.role,DeviceChild(parent,bp->GetSubEntityId(t.local))};
        if (t.stage>=0) {
            binding.observation=ZEntityRef(bp->GetSubEntity(instance,t.observation));
            binding.poll=ZEntityRef(bp->GetSubEntity(instance,t.poll));
            binding.stage=ZEntityRef(bp->GetSubEntity(instance,t.stage));
            if (!binding.stage || !binding.poll || StoryBit(binding.observation)==StoryState::Unknown ||
                RouteLink(binding.poll,"m_rValueEntity").m_pObj!=local.m_pObj) continue;
            binding.excluded=true; // enabled after the real stage reader is bound
        }
        m_ProfessionGates.emplace(team.m_pObj,binding);
    }
    for (const auto& spec:layout.coupled) {
        const auto key=[&](uint64_t id){return DeviceChild(parent,id);};
        const coop::story::CoupledRoute route{key(spec.source),key(spec.main),key(spec.prior),key(spec.target),
            key(spec.root),key(spec.idle),key(spec.parent),key(spec.child),key(spec.ready),key(spec.step)};
        m_KeyBricks[route.source]=m_IndexingBrick;
        m_Coupled.emplace(route.source,CoupledBinding{route,key(spec.setter),key(spec.nextSetter)});
    }
    for (const auto& edge:layout.startedSetters)
        m_ChoiceEdges.push_back({DeviceChild(parent,bp->GetSubEntityId(edge.source)),
            DeviceChild(parent,bp->GetSubEntityId(edge.target)),0,bp->GetSubEntity(instance,edge.source),true,true});
    if (layout.talkHelper>=0 && layout.talkFlag>=0 && layout.talkActor>=0)
        IndexTalkButton(parent,instance,bp,layout.talkHelper,layout.talkFlag,layout.talkActor);
    for (const auto& edge:layout.buttonChoices)
        m_ChoiceEdges.push_back({DeviceChild(parent,bp->GetSubEntityId(edge.source)),
            DeviceChild(parent,bp->GetSubEntityId(edge.target)),0,bp->GetSubEntity(instance,edge.source),true});
    for (const auto& edge:slot->second.dialogueChoices)
        m_ChoiceEdges.push_back({DeviceChild(parent,bp->GetSubEntityId(edge.source)),
            DeviceChild(parent,bp->GetSubEntityId(edge.target)),0,bp->GetSubEntity(instance,edge.source)});
    for (const auto& path:layout.recipients) {
        const auto key=[&](int i){ return DeviceChild(parent,bp->GetSubEntityId(i)); };
        RecipientCandidate c{};
        c.gate=DeviceChild(key(path.giver),coop::story::GiveItemAvailable);
        c.receipt=key(path.receipt); c.conversation=key(path.conversation); c.brick=m_IndexingBrick;
        c.received.m_pObj=bp->GetSubEntity(instance,path.receipt);
        if (!c.received) continue;
        if (path.response>=0) {
            c.reply=key(path.response);
            c.finished.m_pObj=bp->GetSubEntity(instance,path.response);
            if (!c.finished || c.received.m_pObj==c.finished.m_pObj) continue;
        }
        if (path.proxy>=0 && path.drama>=0) {
            c.proxy.m_pObj=bp->GetSubEntity(instance,path.proxy);
            c.drama.m_pObj=bp->GetSubEntity(instance,path.drama);
            if (!c.proxy || !c.drama) continue;
        } else {
            for (int i:layout.recipientJoins) {
                ZEntityRef r;
                r.m_pObj=bp->GetSubEntity(instance,i);
                if (r) c.joins.push_back(r);
            }
            if (c.joins.empty()) continue;
        }
        m_RecipientCandidates.push_back(std::move(c));
    }
    for (const auto& edge:slot->second.contracts) {
        ZEntityRef target;
        target.m_pObj=bp->GetSubEntity(instance,edge.target);
        if (!target || !m_ContractEventType || !target.QueryInterface(m_ContractEventType)) continue;
        const auto source=DeviceChild(parent,bp->GetSubEntityId(edge.source));
        m_ContractCandidates.push_back({DeviceChild(source,coop::story::GiveItemAvailable),
            DeviceChild(parent,bp->GetSubEntityId(edge.target)),m_IndexingBrick,target});
    }
    for (const auto& edge:slot->second.writers) {
        ZEntityRef dest;
        dest.m_pObj=bp->GetSubEntity(instance,edge.target);
        if (dest) m_StoryWriters.push_back({DeviceChild(parent,bp->GetSubEntityId(edge.target)),dest,edge.kind,m_IndexingBrick});
    }
}


namespace {
bool StoryEvaluation(const ZEntityRef& ref,int expected) {
    if (!ref || !ref->GetType() || !ref->GetType()->m_pPropertyData) return false;
    const auto* field=ref->GetType()->FindProperty(Hash::Crc32("m_eEvaluation",13));
    const auto* info=field ? field->GetPropertyInfo() : nullptr;
    const auto* type=info && info->m_propertyInfo.m_Type ? info->m_propertyInfo.m_Type->GetTypeInfo() : nullptr;
    if (!type || !type->pszTypeName || type->m_nTypeSize!=sizeof(int32_t)) return false;
    const auto* p=PropertyAddress(ref,"m_eEvaluation");
    if (!p) return false;
    int32_t evaluation;
    std::memcpy(&evaluation,p,sizeof(evaluation));
    return coop::story::BooleanEvaluation(type->pszTypeName,evaluation,expected);
}

bool StoryBinaryInputs(const ZEntityRef& operation,int expected,const ZEntityRef& a,const ZEntityRef& b) {
    if (!a || !b || a.m_pObj==b.m_pObj || !StoryEvaluation(operation,expected)) return false;
    bool foundA=false,foundB=false;
    const auto count=VisitStoryLinks(operation,"m_aValues",[&](const auto& input) {
        foundA|=input.m_pObj==a.m_pObj;
        foundB|=input.m_pObj==b.m_pObj;
    });
    return count==2 && foundA && foundB;
}
}

void SdkWorld::BindStoryInputs(const std::unordered_set<void*>& failed) {
    // Match actual authored success -> bool writes against the dependencies of
    // this scene's stages. Setting a destination never grants its AND siblings.
    std::unordered_set<void*> inputs,excluded;
    for (bool reject:{false,true}) {
        auto& seen=reject ? excluded : inputs;
        std::vector<ZEntityRef> todo;
        for (const auto& input:m_StoryInputs)
            if (failed.contains(input.root)==reject) todo.push_back(input.predicate);
        while (!todo.empty()) {
            auto ref=todo.back(); todo.pop_back();
            if (!ref || !seen.insert(ref.m_pObj).second) continue;
            if (auto next=RouteLink(ref,"m_rValueEntity")) todo.push_back(next);
            VisitStoryLinks(ref,"m_aValues",[&](const auto& next){todo.push_back(next);});
        }
    }
    std::unordered_map<void*,StoryWriter> candidates;
    std::unordered_set<void*> resettable;
    for (const auto& edge:m_StoryWriters) {
        using K=coop::story::WriteKind;
        const bool receipt=edge.kind==K::Receipt;
        const bool positive=receipt || edge.kind==K::Success;
        ZEntityRef leaf=edge.writer;
        const auto single=RouteLink(edge.writer,"m_rValueEntity");
        if (single) leaf=single;
        const auto targets=VisitStoryLinks(edge.writer,"m_aValueEntities",[&](const auto& r){leaf=r;});
        if (targets>1 || (single && targets && single.m_pObj!=leaf.m_pObj)) {
            // A multi-target reset invalidates each leaf; a multi-target
            // positive setter cannot be replayed as one independent fact.
            if (!positive) {
                if (single) excluded.insert(single.m_pObj);
                VisitStoryLinks(edge.writer,"m_aValueEntities",[&](const auto& r){excluded.insert(r.m_pObj);});
            }
            continue;
        }
        if (!positive) {
            (edge.kind==K::Reset ? resettable : excluded).insert(leaf.m_pObj);
            continue;
        }
        if (!receipt && !inputs.contains(leaf.m_pObj)) continue;
        auto [it,inserted]=candidates.emplace(leaf.m_pObj,edge);
        if (!inserted && (receipt!=(it->second.kind==K::Receipt) ?
                receipt : edge.key<it->second.key)) it->second=edge;
    }
    // Preserve dedicated adapters and their watches.
    for (const auto& [key,d]:m_Devices) {
        excluded.insert(d.ref.m_pObj); excluded.insert(d.feedback.m_pObj);
        excluded.insert(d.linked.m_pObj);
    }
    std::unordered_map<void*,uint64_t> prerequisites;
    size_t added=0;
    for (const auto& [ptr,w]:candidates) {
        if (excluded.contains(ptr) || excluded.contains(w.writer.m_pObj) || m_Devices.contains(w.key)) continue;
        ZEntityRef leaf; leaf.m_pObj=static_cast<ZEntityType**>(ptr);
        if (StoryBit(leaf)==StoryState::Unknown) continue;
        const bool canReset=resettable.contains(ptr);
        if (canReset && w.kind!=coop::story::WriteKind::Receipt) continue;
        m_KeyBricks[w.key]=w.brick;
        auto& d=m_Devices[w.key];
        d.ref=leaf;
        if (canReset) {
            // A reversible hand-in result cannot serve as a permanently
            // satisfied prerequisite. Let the stock stage read its value.
            d.handInResult=true; d.kind=DK::HandIn;
            m_HandInKeys.push_back(w.key);
            continue;
        }
        d.linked=w.writer; d.kind=DK::StoryPrerequisite; d.story=StoryBinding::ScriptResult;
        d.known=StoryBit(leaf)==StoryState::Clear;
        m_StoryKeys.push_back(w.key);
        prerequisites.emplace(ptr,w.key);
        ++added;
    }
    // Resolve exported predecessor conditions by local component identity. If
    // two different keys claim an export, it cannot identify either instance.
    const auto bindExport=[&](const ZEntityRef& ref,uint64_t key) {
        if (!ref) return;
        auto [it,inserted]=prerequisites.emplace(ref.m_pObj,key);
        if (!inserted && it->second!=key) it->second=0;
    };
    for (const auto& [key,device]:m_Devices)
        if (device.story==StoryBinding::Reveal) bindExport(device.ref,key);
    std::unordered_map<void*,ZEntityRef> stockGetters;
    for (auto& [observation,reveal]:m_RevealOutputs) {
        const auto it=m_Devices.find(reveal.fact);
        reveal.verified=it!=m_Devices.end() && it->second.story==StoryBinding::Reveal &&
            !m_Devices.contains(observation) && StoryBinaryInputs(reveal.output,2,it->second.ref,reveal.profile);
        if (reveal.verified) bindExport(reveal.output,observation);
    }
    for (auto& [key,step]:m_StepOutputs) {
        step.verifiedJoin=step.verifiedOutput=false;
        const auto it=m_Devices.find(key);
        if (it==m_Devices.end() || it->second.story!=StoryBinding::Milestone) continue;
        const auto& device=it->second;
        step.verifiedJoin=StoryBinaryInputs(device.feedback,0,step.unlock,step.conditions);
        if (step.verifiedJoin) {
            const auto target=RouteLink(step.unlock,"m_rValueEntity");
            if (target) {
                auto [g,inserted]=stockGetters.emplace(step.unlock.m_pObj,target);
                if (!inserted && g->second.m_pObj!=target.m_pObj) g->second={};
            }
        }
        step.verifiedOutput=StoryBinaryInputs(step.completed,2,step.conditions,step.permanentPath) &&
            StoryBinaryInputs(step.permanentPath,0,device.ref,device.linked);
        if (step.verifiedOutput) bindExport(step.completed,key);
    }
    m_StagePrerequisites.clear();
    // A native situation can wait on a receipt AND the recipient's reply
    // without exporting either as a mission stage. Bind the real leaves,
    // never the composite condition or the situation's Done input.
    size_t recipients=0,replies=0;
    for (const auto& c:m_RecipientCandidates) {
        const auto gate=m_Devices.find(c.gate);
        const auto target=RouteLink(c.received,"m_rValueEntity");
        const auto received=prerequisites.find(target ? target.m_pObj : c.received.m_pObj);
        if (gate==m_Devices.end() || gate->second.kind!=DK::HandIn || gate->second.handInResult ||
            received==prerequisites.end() || received->second!=c.receipt || !c.receipt) continue;
        if (c.proxy) {
            if (RouteLink(c.proxy,"m_rOriginalDrama").m_pObj!=c.drama.m_pObj) continue;
        } else if (!c.finished || !std::any_of(c.joins.begin(),c.joins.end(),[&](const auto& ref) {
            return StoryBinaryInputs(ref,0,c.received,c.finished);
        })) continue;
        // A proxy can also finish on timeout. Bind only the live speech
        // here. A durable result needs its own positive boolean below.
        auto talk=m_Conversations.find(c.conversation);
        if (talk!=m_Conversations.end() && !talk->second.lines.empty() && !talk->second.recipientGate) {
            talk->second.recipientGate=c.gate;
            ++replies;
        }
        if (!c.reply || !c.finished || failed.contains(c.finished.m_pObj) || excluded.contains(c.finished.m_pObj) ||
            resettable.contains(c.finished.m_pObj) || StoryBit(c.finished)==StoryState::Unknown) continue;
        const auto existing=prerequisites.find(c.finished.m_pObj);
        if (existing==prerequisites.end()) {
            if (m_Devices.contains(c.reply)) continue;
            m_KeyBricks[c.reply]=c.brick;
            auto& d=m_Devices[c.reply];
            d.ref=c.finished; d.linked=c.finished;
            d.kind=DK::StoryPrerequisite; d.story=StoryBinding::ScriptResult;
            d.known=StoryBit(c.finished)==StoryState::Clear;
            m_StoryKeys.push_back(c.reply);
            prerequisites.emplace(c.finished.m_pObj,c.reply);
            ++added;
        } else if (existing->second!=c.reply) continue;
        m_StagePrerequisites[c.reply]={c.receipt};
        ++recipients;
    }
    m_RecipientCandidates.clear();
    if (replies) CoopLog::Fmt(coop::LogLevel::Info,"story","bound %zu recipient conversations",replies);
    if (recipients) CoopLog::Fmt(coop::LogLevel::Info,"story","bound %zu recipient follow-ups",recipients);
    size_t links=0;
    for (const auto& input:m_StoryInputs) {
        if (!input.dependent || !m_Devices.contains(input.dependent) || failed.contains(input.root)) continue;
        auto first=input.predicate;
        const auto step=m_StepOutputs.find(input.dependent);
        if (step!=m_StepOutputs.end()) {
            if (!step->second.verifiedJoin) continue;
            if (input.unlockGetter) {
                if (first.m_pObj!=step->second.unlock.m_pObj) continue;
                first=RouteLink(first,"m_rValueEntity");
            }
        } else if (input.unlockGetter) continue;
        std::vector<ZEntityRef> todo{first};
        std::unordered_set<void*> seen;
        std::vector<uint64_t> required;
        while (!todo.empty() && seen.size()<256) {
            const auto ref=todo.back(); todo.pop_back();
            if (!ref || !seen.insert(ref.m_pObj).second) continue;
            if (const auto leaf=prerequisites.find(ref.m_pObj);leaf!=prerequisites.end()) {
                if (leaf->second) required.push_back(leaf->second);
            } else if (const auto getter=stockGetters.find(ref.m_pObj);getter!=stockGetters.end()) {
                // A public Completed export is Unlock AND internal completion.
                // Its verified stock getter preserves the unlock arm, including
                // when this predecessor is wrapped by a spatial opportunity.
                if (getter->second) todo.push_back(getter->second);
            } else if (StoryEvaluation(ref,0)) {
                VisitStoryLinks(ref,"m_aValues",[&](const auto& child){todo.push_back(child);});
            }
        }
        if (required.empty()) continue;
        auto& dependencies=m_StagePrerequisites[input.dependent];
        dependencies.insert(dependencies.end(),required.begin(),required.end());
        std::sort(dependencies.begin(),dependencies.end());
        dependencies.erase(std::unique(dependencies.begin(),dependencies.end()),dependencies.end());
    }
    const auto cyclic=coop::story::RemoveCyclicWaits(m_StagePrerequisites);
    for (const auto& [stage,dependencies]:m_StagePrerequisites) links+=dependencies.size();
    if (cyclic) CoopLog::Fmt(coop::LogLevel::Info,"story","left %zu cyclic waits to native story logic",cyclic);
    CoopLog::Fmt(coop::LogLevel::Info,"story","bound %zu mandatory prerequisites across %zu stage gates",
        links,m_StagePrerequisites.size());
    CoopLog::Fmt(coop::LogLevel::Info,"story","bound %zu native prerequisite results from %zu stage inputs",added,m_StoryInputs.size());
    m_StoryEdges.clear(); m_StoryWriters.clear(); m_StoryInputs.clear();
}

void SdkWorld::BindEvacuation() {
    size_t nodes = 0, rooms = 0, groups = 0, linked = 0;
    for (auto& [key,d] : m_Devices) {
        if (!d.ref) continue;
        if (d.kind == DK::CrowdGroup) ++groups;
        if (d.kind != DK::VIP && d.kind != DK::EvacNode) continue;
        const bool vip = d.kind == DK::VIP;
        if (auto p = RouteProperty(d.ref,vip ? "m_eFaction" : "m_eActorFaction",sizeof(int32_t)))
            std::memcpy(&d.faction,p,sizeof(d.faction));
        d.linked = RouteLink(d.ref,vip ? "m_rVIP" : "m_rPoint");
        if (vip) {
            if (d.linked) {
                m_RouteActors.insert(d.linked.m_pObj);
                m_RoutePrincipals.insert(d.linked.m_pObj);
                ++linked;
            }
            using Actors = TArray<TEntityRef<ZActor>>;
            if (auto p = RouteProperty(d.ref,"m_aPreferredEntourage",sizeof(Actors),"TArray<TEntityRef<ZActor")) {
                const auto& team = *reinterpret_cast<const Actors*>(p);
                if (team.size() <= 128)
                    for (const auto& member : team) if (member.m_entityRef) m_RouteActors.insert(member.m_entityRef.m_pObj);
            }
        } else {
            ++nodes;
            if (const auto* v = RouteProperty(d.ref,"m_bIsSafeRoom",sizeof(bool),"bool")) d.safe = *v != 0;
            if (d.safe && d.linked && d.faction > 0) ++rooms;
        }
    }
    CoopLog::Fmt(coop::LogLevel::Info,"route","groups=%zu nodes=%zu rooms=%zu linkedVIP=%zu team=%zu repeatedActors=%zu",
        groups,nodes,rooms,linked,m_RouteActors.size(),static_cast<size_t>(std::count_if(m_ActorPaths.begin(),m_ActorPaths.end(),
            [](const auto& pair) { return pair.second.key != 0; })));
}

void SdkWorld::SetRouteMode(bool host, bool active, bool synced) {
    const bool listen=synced && WorldScript::Shared();
    if ((!listen && m_PhaseListening) || host!=m_RouteHost) ReleaseUseWindows();
    if (listen!=m_PhaseListening || host!=m_RouteHost) {
        std::lock_guard lock(m_DeviceMutex);
        m_PhaseListening=listen;
        for (auto key:m_HandInKeys) {
            const auto it=m_Devices.find(key);
            if (it!=m_Devices.end()) it->second.transfer={};
        }
        m_HandInSelections.Clear();
        m_HandInInventory.clear();
        for (auto& [source,link]:m_GiveSources) link.permitted=false;
        m_UseConflicts.Release();
        m_PhaseSignals.Reset(host,listen);
        m_PhaseHooksEnabled.store(listen && !m_ActPhases.empty(),std::memory_order_relaxed);
    }
    if (m_ApproachSession!=synced || host!=m_RouteHost) {
        m_ApproachModeAt=m_ApproachReadAt=0.;
        m_ScreenplayPerformers.clear(); m_PhaseModeAt=m_PhaseReadAt=0.;
        for (auto& [key,g]:m_ActPhases) { g.receipt={}; g.armedVisit=0; g.nativeStart=0; g.playback.Clear(); g.live.Clear(); g.restore.reset(); }
        for (auto& [key,gate]:m_Approaches) gate.receipt={};
    }
    if (m_ApproachSession!=synced || host!=m_RouteHost) {
        ResetVariations();
        if (!synced || m_ApproachSession) ResetKeywords();
    }
    m_ApproachSession=synced;
    if (m_InScene && !m_RouteHost && (host || (m_RouteActive && !active)) && !m_RefugeChoices.Empty()) {
        m_RefugeChoices.Clear();
        UpdateRefugeMasks();
    }
    if (host != m_RouteHost) m_NextRouteRead = 0;
    m_RouteHost = host;
    m_RouteActive = active;
}

void SdkWorld::UpdateRefugeMasks() {
    const auto generation=m_DeviceEpoch.Capture();
    if (!(generation&1) || !m_InScene) return;
    for (auto& [key,d] : m_Devices) {
        if (d.kind!=DK::EvacNode || !d.ref || !d.safe || !d.known) continue;
        const bool mask=m_RefugeChoices.Masks(d.faction,key);
        if (d.masked==mask) continue;
        d.masked=mask;
        if (d.active) {
            d.ref.SignalInputPin(ZString(std::string_view(mask ? "Disable" : "Enable")));
            if (!m_InScene || !m_DeviceEpoch.Accepts(generation)) return;
        }
    }
}

coop::ProjectionResult SdkWorld::ApplyEvacNode(const State& state,Device& node) {
    using Result=coop::ProjectionResult;
    const auto* current=RouteProperty(node.ref,"m_bIsEnabled",sizeof(bool),"bool");
    if (!current) return Result::Unobservable;
    node.active=state.active;
    node.known=true;
    node.masked=node.safe && m_RefugeChoices.Masks(node.faction,state.key);
    const bool allowed=node.active && !node.masked;
    if ((*current!=0)==allowed) return Result::Confirmed;
    node.ref.SignalInputPin(ZString(std::string_view(allowed ? "Enable" : "Disable")));
    return Result::Dispatched;
}

coop::ProjectionResult SdkWorld::ApplyRefuge(const State& state) {
    const auto controller=coop::RefugeKey(state.key);
    std::optional<coop::RefugeChoices::Vip> vip;
    std::optional<coop::RefugeChoices::Room> room;
    const auto v=m_Devices.find(controller), n=m_Devices.find(state.first);
    if (v!=m_Devices.end() && v->second.ref && v->second.kind==DK::VIP)
        vip=coop::RefugeChoices::Vip{v->second.faction,v->second.active};
    if (n!=m_Devices.end() && n->second.ref && n->second.kind==DK::EvacNode)
        room=coop::RefugeChoices::Room{n->second.faction,n->second.safe,n->second.known,n->second.active};
    const auto selection=m_RefugeChoices.Select(controller,state.first,vip,room);
    if (selection.changed) UpdateRefugeMasks();
    // A room choice can change native inputs. Only the local node's enable
    // flag is observable here; the NPC's physical arrival is a separate event.
    return selection.status==coop::ProjectionResult::Confirmed ? coop::ProjectionResult::Dispatched : selection.status;
}

void SdkWorld::CollectEvacuation(std::vector<State>& out) {
    if (m_Now < m_NextRouteRead) return;
    m_NextRouteRead = m_Now + .20;
    const auto generation=m_DeviceEpoch.Capture();
    for (auto& [key,d] : m_Devices) {
        if (!d.ref) continue;
        if (d.kind == DK::CrowdGroup && !d.active) {
            const auto* value = RouteProperty(d.ref,"m_bValue",sizeof(bool),"bool");
            if (value && *value) {
                d.active = true;
                out.push_back({0,0,key,DK::CrowdGroup,true});
            }
        }
        if (d.kind != DK::EvacNode) continue;
        const auto* enabled = RouteProperty(d.ref,"m_bIsEnabled",sizeof(bool),"bool");
        if (!enabled) continue;
        const bool observed = *enabled != 0;
        if (!m_RouteHost) {
            if (d.known && observed != (d.active && !d.masked) && m_RouteActive) {
                d.ref.SignalInputPin(ZString(std::string_view(d.active && !d.masked ? "Enable" : "Disable")));
                if (!m_DeviceEpoch.Accepts(generation)) return;
            }
            continue;
        }
        const bool available = observed && !d.compromised;
        if (d.known && d.active == available) continue;
        d.known = true;
        d.active = available;
        out.push_back({0,0,key,DK::EvacNode,available});
    }
    if (!m_RouteHost) return;
    for (auto& [key,vip] : m_Devices) {
        if (vip.kind != DK::VIP || !vip.linked || vip.faction <= 0) continue;
        // Confirm arrival at the designated point, not the nearest arbitrary
        // building. An ambiguous point or faction never locks another room.
        uint64_t match = 0;
        auto* actor = vip.linked.QueryInterface<ZActor>();
        coop::Transform pos;
        if (vip.active && actor && actor->m_bEnabled && !ActorDown(actor) && ActorTransform(actor,pos)) {
            for (const auto& [nodeKey,n] : m_Devices) {
                if (n.kind == DK::VIP && nodeKey != key && n.faction == vip.faction) { match = 0; break; }
                if (n.kind != DK::EvacNode || !n.safe || !n.active || !n.linked || n.faction != vip.faction) continue;
                auto* marker = n.linked.QueryInterface<ZSpatialEntity>();
                if (!marker || coop::Distance(pos.pos,ToTransform(marker->GetObjectToWorldMatrix()).pos)>1.5f) continue;
                if (match) { match = 0; break; }
                match = nodeKey;
            }
        }
        // Passing the marker on the way to another room isn't a selection.
        if (match != vip.candidate || (match && coop::Distance(pos.pos,vip.candidatePos) > .18f)) {
            vip.candidate = match;
            vip.candidateAt = m_Now;
            vip.candidatePos = pos.pos;
        }
        if (vip.selected == match || (match && m_Now - vip.candidateAt < .6)) continue;
        vip.selected = match;
        out.push_back({0,0,coop::RefugeKey(key),DK::Refuge,match != 0,0,match});
        CoopLog::Fmt(coop::LogLevel::Info,"route","host faction=%d refuge=%016llx",vip.faction,static_cast<unsigned long long>(match));
    }
}

void SdkWorld::BeginReceiptAuthority(bool host) {
    std::lock_guard lock(m_DeviceMutex);
    m_ContractReceipts.BeginAuthority(host);
}

std::vector<uint64_t> SdkWorld::NativeReceipts() const {
    std::lock_guard lock(m_DeviceMutex);
    return {m_ContractReceipts.delivered.begin(),m_ContractReceipts.delivered.end()};
}

void SdkWorld::RestoreNativeReceipts(const std::vector<uint64_t>& keys) {
    std::lock_guard lock(m_DeviceMutex);
    m_ContractReceipts.Restore(keys);
}

void SdkWorld::ObserveDevicePin(void* object, uint32_t pin, bool input, bool payload) {
    // Hooks can run on engine workers. Only copy opaque identity and time here.
    const auto epoch=m_DeviceEpoch.Capture();
    if (!(epoch & 1u) || !object) return;
    using Signal=coop::story::ScreenplaySignal;
    static const auto onStart=Hash::Crc32("OnStart",7),onCurrent=Hash::Crc32("OnCurrent",9);
    if (!input && (pin==onStart || pin==onCurrent)) {
        if (!payload && m_PhaseHooksEnabled.load(std::memory_order_relaxed)) {
            std::lock_guard lock(m_DeviceMutex);
            if (m_DeviceEpoch.Accepts(epoch))
                m_PhaseSignals.Observe(object,pin==onStart ? Signal::Start : Signal::Member);
        }
        // Existing mission hooks can also recognize an authored ending on this output.
        if (EndingPin(pin)==coop::story::Terminal::None) return;
    }
    // Only the exact registered helper and its verified output forwarders
    // can originate an interaction. Do not feed generic Out pins to the queue.
    if (!input && !payload && m_SwitchListening.load(std::memory_order_relaxed) &&
        (pin==static_cast<uint32_t>(ZHMPin::OnTurnOn) ||
        pin==static_cast<uint32_t>(ZHMPin::OnTurnOff) || pin==Hash::Crc32("Out",3) ||
        pin==Hash::Crc32("OnInteractionAnimEvent",sizeof("OnInteractionAnimEvent")-1) ||
        pin==Hash::Crc32("RH_Place",8) || pin==Hash::Crc32("AnimEvent_Generic00",sizeof("AnimEvent_Generic00")-1))) {
        if (!WorldScript::Replaying()) {
            std::lock_guard lock(m_DeviceMutex);
            if (!m_DeviceEpoch.Accepts(epoch)) return;
            if (const auto slot=m_SwitchSignals.find(object);slot!=m_SwitchSignals.end())
                for (const auto& signal:slot->second) if (signal.pin==pin)
                    m_SwitchInputs.at(signal.controller).Observe(signal.edge,GetTickCount64());
        }
    }
    if (!input) {
        switch (static_cast<ZHMPin>(pin)) {
            case ZHMPin::OnTurnOn: case ZHMPin::OnTurnOff: case ZHMPin::OnFalse:
            case ZHMPin::OnAlarm: case ZHMPin::OnLockdownEnd:
            case ZHMPin::OnEvacuationStarted: case ZHMPin::OnEvacuationStandDown:
            case ZHMPin::OnCompromised: case ZHMPin::OnSafeRoomEnd:
            case ZHMPin::OnSafeRoomBegin: case ZHMPin::OnSafeRoomCompromised:
            case ZHMPin::OnStartDumpingBody: case ZHMPin::OnEndDumpingBody:
            case ZHMPin::OnFlushBodyEnd: case ZHMPin::ContainerFull:
            case ZHMPin::OnEntered: case ZHMPin::OnLeft:
            case ZHMPin::OnTrue: case ZHMPin::OnEntering: case ZHMPin::OnLeaving:
            case ZHMPin::OnShot: case ZHMPin::OnBroken:
            case ZHMPin::OnErased: case ZHMPin::OnDestroyed:
            case ZHMPin::OnUnlocked: case ZHMPin::Completed:
            case ZHMPin::Started: case ZHMPin::Executed: case ZHMPin::Interrupted: break;
            default: if (pin!=Hash::Crc32("OnDone",6) && pin!=Hash::Crc32("Unlocked",8) && EndingPin(pin)==coop::story::Terminal::None) return;
        }
    }
    std::lock_guard lock(m_DeviceMutex);
    if (!m_DeviceEpoch.Accepts(epoch)) return;
    if (input && !payload && pin==Hash::Crc32("SetTrue",7)) {
        m_PhaseSignals.Observe(object,Signal::Terminal);
        const auto mark=m_VariationMarks.find(object);
        if (mark!=m_VariationMarks.end()) RecordVariationLocked(mark->second.actor,mark->second.writer);
    }
    if (input && pin==static_cast<uint32_t>(ZHMPin::Trigger)) {
        const auto it=m_ContractPins.find(object);
        if (it!=m_ContractPins.end()) {
            if (!payload) m_ContractReceipts.Observe(it->second);
            return;
        }
    }
    // Observe before enqueueing. Completed can synchronously trigger a
    // debit before the game thread next drains the generic pin queue.
    if (!input && m_PhaseListening && !WorldScript::Replaying() &&
        (pin==uint32_t(ZHMPin::Started) || pin==uint32_t(ZHMPin::Completed) ||
         pin==uint32_t(ZHMPin::Interrupted))) {
        if (const auto action=m_UseActions.find(object);action!=m_UseActions.end()) {
            if (auto* use=m_UseConflicts.Find(action->second,object)) {
                if (pin==uint32_t(ZHMPin::Started)) use->Start(GetTickCount64());
                else if (pin==uint32_t(ZHMPin::Interrupted))
                    m_UseConflicts.Interrupt(action->second,object,GetTickCount64());
                else use->Complete(GetCurrentThreadId(),GetTickCount64());
            }
        }
    }
    if (m_DevicePins.size() < 1024 && m_DeviceWatch.contains(object)) {
        const auto kind=static_cast<ZHMPin>(pin);
        if (!input && (kind==ZHMPin::Started || kind==ZHMPin::Executed || kind==ZHMPin::Interrupted) &&
            !m_TalkNativeWatch.contains(object)) return;
        m_DevicePins.push_back({ object, pin, input, GetTickCount64(),WorldScript::Replaying(),m_LocalWearSerial.load() });
    }
}

void SdkWorld::ObserveDeviceEvent(const std::string& name, const std::string& json) {
    const auto epoch=m_MissionEventEpoch.Capture();
    if (!(epoch & 1u)) return;
    if (name=="ItemPickedUp") {
        if (WorldScript::Shared()) if (const auto* entry=coop::access::Pickup(json)) {
            std::lock_guard lock(m_DeviceMutex);
            if (m_MissionEventEpoch.Accepts(epoch)) m_AccessPickups.insert(entry->key);
        }
        return;
    }
    std::string value;
    if (name == "setpieces") {
        if (json.find("\"name_metricvalue\":\"FireAlarm\"") != std::string::npos) value = "fire";
        else if (json.find("\"name_metricvalue\":\"HideBody\"") != std::string::npos &&
                 json.find("\"setpieceType_metricvalue\":\"BodyContainer\"") != std::string::npos) value = "hide";
    } else if (name == "BodyHidden") {
        const auto pos = json.find("\"RepositoryId\":\"");
        if (pos != std::string::npos && pos + 53 <= json.size() && json[pos + 52] == '"') {
            value = json.substr(pos + 16, 36);
            for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    if (value.empty()) return;
    std::lock_guard lock(m_DeviceMutex);
    if (m_MissionEventEpoch.Accepts(epoch) && m_DeviceEvents.size() < 128) m_DeviceEvents.push_back({ value, GetTickCount64() });
}

#include "SharedUses.inl"

void SdkWorld::CollectDevices(std::vector<State>& out) {
    CollectAccess(out);
    if (!m_InScene || !m_DoorsFound) return;
    const auto generation=m_DeviceEpoch.Capture();
    const auto currentIndex=[&]{return m_DeviceEpoch.Accepts(generation);};
    CollectActivities();
    if (!currentIndex()) return;
    std::vector<DevicePin> pins;
    std::vector<DeviceEvent> events;
    uint32_t kept=0;
    {
        std::lock_guard lock(m_DeviceMutex);
        pins.swap(m_DevicePins);
        events.swap(m_DeviceEvents);
        kept=std::exchange(m_DebitsKept,0);
    }
    if (kept) CoopLog::Fmt(coop::LogLevel::Info,"interaction","duplicate inventory debits skipped=%u",kept);
    if (!WorldScript::Shared()) return;
    const auto windowNow=GetTickCount64();
    for (const auto& p:pins) {
        if (p.input || p.replayed || windowNow-p.time>2000) continue;
        const auto action=m_UseActions.find(p.object);
        if (action==m_UseActions.end()) continue;
        const auto kind=static_cast<ZHMPin>(p.pin);
        const bool begin=kind==ZHMPin::Started;
        if (!begin && kind!=ZHMPin::Interrupted && kind!=ZHMPin::Completed) continue;
        auto& gate=m_UseGates.at(action->second);
        gate.localUntil=begin?windowNow+8000:0;
        gate.nextRead=0;
        out.push_back({0,0,action->second,DK::UseWindow,begin});
    }
    CollectUses(out);
    if (!currentIndex()) return;
    CollectKeywords(out);
    if (!currentIndex()) return;
    CollectVariations(out);
    {
        std::lock_guard lock(m_DeviceMutex);
        for (auto key:m_ContractReceipts.pending) out.push_back({0,0,key,DK::Investigation,true});
        m_ContractReceipts.pending.clear();
    }
    const auto now = GetTickCount64();
    const auto report = [&](uint64_t key, bool active) {
        auto it = m_Devices.find(key);
        if (it == m_Devices.end()) return;
        auto& d = it->second;
        if (d.kind==DK::Fire || d.kind==DK::Siren || d.kind==DK::VIP || d.kind==DK::Zone ||
            d.kind==DK::Lockdown || (active && (d.kind==DK::Camera || d.kind==DK::Recorder))) d.known=true;
        if (d.active == active || d.kind == DK::Container) return;
        d.active = active;
        out.push_back({0, 0, key, d.kind, active});
    };
    const auto storyChange=[&](uint64_t key,Device& d,bool confirmed) {
        if (d.active || d.delivery.pending) return;
        const auto current=StoryBit(d.ref);
        if (d.story==StoryBinding::ScriptResult && !confirmed) {
            if (current==StoryState::Clear) d.known=true;
            if (!d.known) return; // a true default on first bind is not evidence of an action
        }
        const auto permanent=d.story==StoryBinding::Milestone ? StoryBit(d.linked) : StoryState::Unknown;
        if (!coop::story::Publish(d.story,permanent,current,confirmed,d.active)) return;
        report(key,true);
        if (d.story==StoryBinding::TeamStep) { d.delivery.Begin(); DeliverStory(d); }
        if (!currentIndex()) return;
        CoopLog::Fmt(coop::LogLevel::Info,"story","shared result type=%u key=%016llx",
            unsigned(d.story),static_cast<unsigned long long>(key));
    };
    const auto pulse = [&](uint64_t key, DK kind, uint64_t at) {
        auto& d = m_Devices.at(key);
        // Completed and OnStartDumpingBody can describe the same deposit.
        if (now - at > 1200 || (d.lastPulse == kind && CloseInTime(at,d.lastPulseAt,1400))) return;
        d.lastPulse = kind;
        d.lastPulseAt = at;
        out.push_back({0,0,key,kind,true});
        CoopLog::Fmt(coop::LogLevel::Info, "device", "local pulse=%u key=%016llx",
            static_cast<unsigned>(kind), static_cast<unsigned long long>(key));
    };
    for (const auto& e : pins) {
        const auto pin = static_cast<ZHMPin>(e.pin);
        if (!e.input) {
            const auto story=m_EndControllers.find(e.object);
            if (story!=m_EndControllers.end()) ObserveStoryEnding(story->second,EndingPin(e.pin),out);
        }
        if (!e.input && !e.replayed && now-e.time<=2000 && !m_CoupledSignals.empty()) ObserveCoupled(e);
        if (!m_RouteHost && now-e.time<=2000 && !e.replayed && !m_TalkSignals.empty())
            ObserveTalkSignal(e);
        if (!m_RouteHost && !e.input && !e.replayed && now-e.time<=2000 && (e.pin==Hash::Crc32("OnDone",6) || pin==ZHMPin::OnTrue)) {
            const auto edge=m_ChoiceSources.find(e.object);
            if (edge!=m_ChoiceSources.end() && edge->second.pin==e.pin) {
                const auto& choice=m_ChoiceEdges[edge->second.edge];
                const auto& dialogue=m_Conversations.at(choice.conversation);
                if (dialogue.localPlayerLineUntil>m_Now && dialogue.remoteUntil<=m_Now) {
                    auto& controller=m_StateControllers.at(choice.controller);
                    if (controller.selection.revision==dialogue.startRevision) {
                        controller.choiceRevision=dialogue.startRevision;
                        controller.finishedDialogue=choice.conversation;
                        controller.choiceUntil=m_Now+2.;
                        m_StatePollAt=0.;
                    }
                }
            }
        }
        if (now-e.time>10000) {
            // Recover only positive, indexed mission facts that happened while
            // the other level was loading. Never replay a stale interaction.
            const auto mapped=m_DeviceByPtr.find(e.object);
            if (mapped==m_DeviceByPtr.end()) continue;
            const auto& device=m_Devices.at(mapped->second);
            if (device.kind!=DK::Story && device.kind!=DK::StoryCompleted && device.kind!=DK::StoryStage && device.kind!=DK::StoryPrerequisite) continue;
            if (e.input ? e.pin!=Hash::Crc32("SetTrue",7) :
                (pin!=ZHMPin::OnTrue && pin!=ZHMPin::OnUnlocked && e.pin!=Hash::Crc32("Unlocked",8))) continue;
        }
        if (m_VisitKey && (e.object==m_VisitSetter.m_pObj || e.object==m_VisitFlag.m_pObj ||
                e.object==m_VisitStarted.m_pObj) &&
                (e.input ? e.pin==Hash::Crc32("SetTrue",7) : pin==ZHMPin::OnTrue)) {
            // A setter invocation proves intent. Only the flag or native route entry proves receipt.
            if (e.input && e.object==m_VisitSetter.m_pObj && !m_Visit.wanted &&
                    !m_Devices.at(m_VisitKey).active && m_VisitActor) {
                const auto actor=ActorNetworkId(m_VisitActor);
                if (actor) {
                    ReadActorRoster();
                    if (auto* npc=FindNpc(actor))
                        if (const auto instance=m_ActorRoster.Instance(actor,npc))
                            m_DialogueClaims.push_back({actor,instance,0});
                }
            }
            if ((!e.input && e.object!=m_VisitSetter.m_pObj) || e.object==m_VisitStarted.m_pObj)
                m_Visit.Observe();
            report(m_VisitKey,true);
            if (e.object!=m_VisitStarted.m_pObj) continue;
        }
        if (BlendSignal(e.object,e.pin,e.input)) continue;
        if (e.input && pin==ZHMPin::Start) {
            const auto line=m_LineByPtr.find(e.object);
            if (line==m_LineByPtr.end() || now-e.time>1200) continue;
            auto& item=m_Lines.at(line->second);
            auto& group=m_Conversations.at(item.group);
            if ((!group.hero && !group.recipientGate) || m_Now-item.last<2.) continue;
            item.last=m_Now;
            if (m_Now<group.remoteUntil) continue; // engine advanced a received line itself
            Tell("Coop_DialogLine",std::to_string(line->second));
            // Claim the conversation partner at the first line, even if
            // the first speaker is 47. Actor resolution is on the game thread.
            std::lock_guard lock(m_DeviceMutex);
            if (m_ActivityPins.size()<2048)
                m_ActivityPins.push_back({e.object,nullptr,static_cast<uint32_t>(ZHMPin::Start),now});
            continue;
        }
        if (auto phone=m_PhoneActions.find(e.object); e.input && phone!=m_PhoneActions.end()) {
            if (e.pin==Hash::Crc32("AttachLeftHand",14) && m_Phones.contains(phone->second)) {
                m_LocalPhone=phone->second;
                m_PhoneUntil=m_Now+120.;
                m_Phones.at(m_LocalPhone).moved=false; // native attachment now owns it
            } else if (phone->second==m_LocalPhone && (e.pin==Hash::Crc32("Detach",6) ||
                    e.pin==Hash::Crc32("ResetToDetachPoint",18))) m_LocalPhone=0;
            continue;
        }
        if (pin == ZHMPin::Completed && !e.input) {
            const auto action = m_ActionByPtr.find(e.object);
            if (action == m_ActionByPtr.end()) continue;
            if (m_Devices.at(action->second).kind == DK::Fire) {
                m_LastFireAction = action->second;
                m_LastFireAt = e.time;
                m_LastFireOff = m_OffActions.contains(e.object);
            } else {
                m_LastDumpKey = action->second;
                m_LastDumpAt = e.time;
                if (m_Devices.at(m_LastDumpKey).dumpTrack) pulse(m_LastDumpKey, DK::Dump, e.time);
            }
            continue;
        }
        auto where = m_DeviceByPtr.find(e.object);
        if (where == m_DeviceByPtr.end()) continue;
        const auto key = where->second;
        auto& d = m_Devices.at(key);
        if (d.story!=StoryBinding::None) {
            const bool direct=e.object==d.ref.m_pObj &&
                (e.input ? e.pin==Hash::Crc32("SetTrue",7) : pin==ZHMPin::OnTrue);
            const bool feedback=!e.input && e.object==d.feedback.m_pObj &&
                ((d.story==StoryBinding::Reveal && pin==ZHMPin::OnUnlocked) ||
                 ((d.story==StoryBinding::Milestone || d.story==StoryBinding::TeamStep) && pin==ZHMPin::OnTrue));
            if (d.teamStage && d.active && e.object==d.ref.m_pObj &&
                (e.input ? e.pin==Hash::Crc32("SetFalse",8) : pin==ZHMPin::OnFalse)) {
                d.resetSeen=true;
                d.repairAt=0.;
            }
            if (d.teamStage && direct) d.resetSeen=false;
            if (d.teamStage && (direct || feedback) && !d.active && !d.delivery.pending) {
                report(key,true);
                if (d.story==StoryBinding::TeamStep) { d.delivery.Begin(); DeliverStory(d); }
                if (!currentIndex()) return;
                CoopLog::Fmt(coop::LogLevel::Info,"story","team stage %016llx kind=%u",
                    static_cast<unsigned long long>(key),unsigned(d.kind));
            } else if (direct || feedback) storyChange(key,d,true);
            if (!currentIndex()) return;
            continue;
        }
        if (d.kind==DK::Story) {
            if (!e.input && e.object==d.ref.m_pObj &&
                (e.pin==Hash::Crc32("Unlocked",8) || pin==ZHMPin::OnUnlocked)) report(key,true);
            continue;
        }
        if (d.kind==DK::StoryStage || d.kind==DK::StoryCompleted) {
            if (!e.input && pin==ZHMPin::OnTrue) report(key,true);
            continue;
        }
        if (d.kind==DK::Recorder) {
            if (!e.input && ((e.object==d.ref.m_pObj &&
                    (pin==ZHMPin::OnErased || pin==ZHMPin::OnDestroyed)) ||
                    (e.object==d.feedback.m_pObj && pin==ZHMPin::OnTrue)))
                report(key,true);
            continue;
        }
        if (d.kind==DK::Camera) {
            if (!e.input && ((pin==ZHMPin::OnBroken && e.object==d.ref.m_pObj) ||
                (pin==ZHMPin::OnFalse && e.object==d.feedback.m_pObj))) report(key,true);
            continue;
        }
        if (d.kind == DK::Intel || d.kind==DK::Investigation) {
            const bool intel=d.kind==DK::Intel;
            const bool learned=intel ?
                ((!e.input && (pin==ZHMPin::OnUnlocked || (pin==ZHMPin::OnTrue && e.object==d.ref.m_pObj))) ||
                 (e.input && ((e.pin==Hash::Crc32("SetTrue",7) && e.object==d.ref.m_pObj) ||
                              (e.pin==Hash::Crc32("Unlock",6) && e.object==d.linked.m_pObj)))) :
                ((e.input && pin==ZHMPin::Trigger && e.object==d.ref.m_pObj) ||
                 (e.object==d.feedback.m_pObj && ((!e.input && pin==ZHMPin::OnTrue) ||
                    (e.input && e.pin==Hash::Crc32("SetTrue",7)))));
            if (learned) report(key,true);
            continue;
        }
        if (e.input && e.pin!=Hash::Crc32("StartLockdownEvacuation",23)) continue;
        if (d.kind == DK::Fire) {
            if (pin == ZHMPin::OnTurnOn) report(key, true);
            if (pin == ZHMPin::OnTurnOff || (pin == ZHMPin::OnFalse && e.object == d.feedback.m_pObj))
                report(key, false);
        } else if (d.kind == DK::Zone) {
            if (e.input) report(key ^ c_LockdownKey, true);
            else if (pin == ZHMPin::OnAlarm) report(key, true);
            else if (pin == ZHMPin::OnLockdownEnd) {
                report(key, false);
                report(key ^ c_LockdownKey, false);
            }
        } else if (d.kind == DK::VIP) {
            if (pin == ZHMPin::OnEvacuationStarted) {
                if (!d.active) for (auto& [other,node] : m_Devices)
                    if (node.kind == DK::EvacNode && node.faction == d.faction) node.compromised = false;
                report(key, true);
            }
            if (pin == ZHMPin::OnEvacuationStandDown) report(key, false);
            if (pin == ZHMPin::OnSafeRoomBegin) m_NextRouteRead = 0;
            if ((pin == ZHMPin::OnSafeRoomCompromised || pin == ZHMPin::OnSafeRoomEnd) && d.selected && m_RouteHost) {
                auto node = m_Devices.find(d.selected);
                if (node != m_Devices.end()) node->second.compromised = true;
                m_NextRouteRead = 0;
            }
        } else if (d.kind == DK::EvacNode && pin == ZHMPin::OnCompromised && m_RouteHost) {
            d.compromised = true;
            m_NextRouteRead = 0;
        } else if (d.kind == DK::CrowdGroup && pin == ZHMPin::OnTrue) {
            report(key,true);
        } else if (d.kind == DK::Siren) {
            if (e.object == d.feedback.m_pObj && (pin == ZHMPin::OnTrue || pin == ZHMPin::OnFalse))
                report(key, pin == ZHMPin::OnTrue);
            if ((e.object == d.soundInterrupt.m_pObj && pin == ZHMPin::OnShot) ||
                (e.object == d.soundBroken.m_pObj && pin == ZHMPin::OnBroken)) report(key,false);
        } else if (d.kind == DK::Crowd && e.object == d.feedback.m_pObj && pin == ZHMPin::OnTrue) {
            pulse(key, DK::Crowd, e.time);
        } else if (d.kind == DK::Container) {
            if (e.object == d.closet.m_pObj) {
                if (pin == ZHMPin::OnEntering) pulse(key, DK::Enter, e.time);
                if (pin == ZHMPin::OnLeaving) pulse(key, DK::Leave, e.time);
                continue;
            }
            if (pin == ZHMPin::OnStartDumpingBody && d.dumpTrack) pulse(key, DK::Dump, e.time);
            if (!d.capacity) continue;
            if (pin == ZHMPin::OnEndDumpingBody || pin == ZHMPin::OnStartDumpingBody) {
                m_LastDumpKey = key;
                m_LastDumpAt = e.time;
            }
            if (pin == ZHMPin::ContainerFull) {
                d.active = true;
                out.push_back({0,0,key,DK::Container,true,d.capacity});
            }
            if (pin == ZHMPin::OnFlushBodyEnd) {
                d.active = d.occupied = false;
                out.push_back({0,0,key,DK::Container,false,d.capacity,0,0,true});
            }
        }
    }
    CollectActPhases(out);
    CollectStoryRoutes(out);
    if (!currentIndex()) return;
    CollectApproaches(out);
    if (!currentIndex()) return;
    // Primary path is the native pin on this tick. Bounded polling also
    // covers restored saves, interaction bursts and joins after discovery.
    if (m_Now>=m_NextStoryPoll) {
        m_NextStoryPoll=m_Now+.15;
        if (m_VisitKey && !m_Visit.accepted && m_VisitStarted && m_VisitFlag && m_VisitSetter) {
            if (m_Visit.ShouldSend(m_Now,StoryBit(m_VisitFlag),StoryBit(m_VisitStarted))) {
                m_VisitSetter.SignalInputPin(ZString("SetTrue"));
                if (!currentIndex()) return;
                if (StoryBit(m_VisitFlag)==StoryState::Set) m_Visit.Observe();
            }
            if (m_Visit.accepted) report(m_VisitKey,true);
        }
        if (!m_CourierNativeCondition && m_CourierOpen && m_CourierDone && m_Devices.contains(m_CourierOpen) && m_Devices.contains(m_CourierDone)) {
            auto& done=m_Devices.at(m_CourierDone);
            const auto& open=m_Devices.at(m_CourierOpen);
            if (open.active && !done.active && !done.delivery.pending && done.ref) {
                const auto player=SDK()->GetLocalPlayer();
                const auto* kit=player && player.m_pInterfaceRef ? player.m_pInterfaceRef->m_rOutfitKit.m_pInterfaceRef : nullptr;
                if (kit && !kit->m_bIsHitmanSuit && kit->m_sCommonName.size() &&
                    coop::story::CourierReady(open.active,done.active,
                        std::string_view(kit->m_sCommonName.c_str(),kit->m_sCommonName.size()))) {
                    report(m_CourierDone,true);
                    done.delivery.Begin();
                    DeliverStory(done);
                    if (!currentIndex()) return;
                    CoopLog::Fmt(coop::LogLevel::Info,"story","courier outfit already equipped at reveal");
                }
            }
        }
        // A reset is visible only after a previously observed hand-in. An
        // available gate on first bind is just the stock scene default.
        for (auto key:m_HandInKeys) {
            auto& d=m_Devices.at(key);
            const auto open=StoryBit(d.ref);
            if (open==StoryState::Unknown) continue;
            const bool spent=open==coop::story::HandInValue(true,d.handInResult);
            if (d.transfer.Baseline(spent,d.active,GetTickCount64())) continue;
            if (!d.handInResult) {
                std::lock_guard lock(m_DeviceMutex);
                if (!m_DeviceEpoch.Accepts(generation)) return;
                const auto [item,grant]=m_HandInSelections.Result(key,spent,d.active && !spent,GetTickCount64());
                if (item) {
                    d.active=true;
                    out.push_back({0,0,key,d.kind,true,0,item,grant});
                    continue;
                }
            }
            report(key,spent);
        }
        for (auto key:m_StoryKeys) {
            auto& d=m_Devices.at(key);
            if (d.delivery.Due(m_Now)) DeliverStory(d);
            else if (!d.active) storyChange(key,d,false);
            else if (d.teamStage && m_Now>=d.repairAt) {
                // Older templates can expose only the reset edge, without a readable value.
                const auto bit=StoryBit(d.ref);
                const bool reset=std::exchange(d.resetSeen,false);
                d.repairAt=m_Now+1.;
                if (bit!=StoryState::Clear && !(reset && bit==StoryState::Unknown)) continue;
                d.ref.SignalInputPin(ZString("SetTrue"));
            }
            if (!currentIndex()) return;
        }
    }
    if (m_Now >= m_NextIntelRead) {
        m_NextIntelRead = m_Now + .4;
        for (auto key : m_IntelKeys) {
            const auto& d = m_Devices.at(key);
            if (d.kind==DK::Story) {
                if (!d.active && ReadItemDisplay(d.ref,"m_bUnlocked")==ItemDisplay::Visible)
                    report(key,true);
                continue;
            }
            if (d.kind==DK::Recorder) {
                // Already erased on load, or the hook missed its output.
                if (d.ref && d.feedback && !d.active) {
                    const auto* bit=RouteProperty(d.feedback,"m_bValue",sizeof(bool),"bool");
                    if (bit && *bit!=0) report(key,true);
                }
                continue;
            }
            if (d.kind==DK::Camera) {
                if (d.ref && d.feedback && !d.active) {
                    const auto* intact=RouteProperty(d.feedback,"m_bValue",sizeof(bool),"bool");
                    if (intact && *intact==0) report(key,true);
                }
                continue;
            }
            const auto& flag=d.kind==DK::Investigation ? d.feedback : d.ref;
            if (d.active || !flag) continue;
            const auto* plain=RouteProperty(flag,"m_bValue",sizeof(bool),"bool");
            if (plain ? (*plain!=0) : ReadItemDisplay(flag,"m_bValue")==ItemDisplay::Visible)
                report(key,true);
        }
    }
    CollectEvacuation(out);
    if (!currentIndex()) return;
    PollStoryEnding(out);
    for (auto it=m_EndPending.begin(); it!=m_EndPending.end();) {
        const auto terminal=it->second;
        const bool finished=ApplyStoryEnding(terminal);
        if (!currentIndex()) return;
        if (finished) it=m_EndPending.erase(it);
        else ++it;
    }
    for (const auto& event : events) {
        if (now - event.time > 10000) continue;
        if (event.value == "fire") m_FireMetricAt = event.time;
        else if (event.value == "hide") m_HideMetricAt = event.time;
        else {
            // The game's BodyHidden event identifies the NPC by repository id, even
            // when that actor was already disabled. Consult the previous scan first.
            if (!m_NpcByRepo.contains(event.value)) RefreshNpcRepoIds();
            const auto named = m_NpcByRepo.find(event.value);
            if (named == m_NpcByRepo.end()) {
                CoopLog::Fmt(coop::LogLevel::Info, "device", "BodyHidden: no unique NPC in scene index");
                continue;
            }
            m_LastHidden = named->second;
            m_LastHiddenAt = event.time;
            m_PendingHiddenIds[m_LastHidden] = now;
        }
    }
    // A positionless hold is only corroborated by this panel's own action and
    // the FireAlarm metric. The metric can fire twice for a single operation.
    if (m_LastFireAction && CloseInTime(m_LastFireAt, m_FireMetricAt, 900)) {
        report(m_LastFireAction, !m_LastFireOff);
        m_LastFireAction = m_FireMetricAt = 0;
    }
    // Some missions disable the actor before the event can be resolved.
    // Only use an actor explicitly observed in the native dumping animation.
    if (!m_LastHidden && m_LastDumpKey && m_DumpActor && CloseInTime(m_DumpActorAt,m_HideMetricAt,2500) &&
        CloseInTime(m_LastDumpAt,m_HideMetricAt,6500)) {
        m_LastHidden = m_DumpActor;
        m_LastHiddenAt = m_HideMetricAt;
        m_PendingHiddenIds[m_LastHidden] = now;
    }
    if (m_LastHidden && m_LastDumpKey && CloseInTime(m_HideMetricAt, m_LastHiddenAt, 1000) &&
        CloseInTime(m_LastDumpAt, m_LastHiddenAt, 6500)) {
        auto it = m_Devices.find(m_LastDumpKey);
        if (it != m_Devices.end() && it->second.capacity)
            out.push_back({0,0,m_LastDumpKey,DK::Container,false,it->second.capacity,m_LastHidden});
        m_LastHidden = m_LastDumpKey = m_HideMetricAt = 0;
    }
}

void SdkWorld::DeliverStory(Device& d) {
    const auto generation=m_DeviceEpoch.Capture();
    if (!d.ref || !d.delivery.Due(m_Now)) return;
    const auto permanent=d.story==StoryBinding::Milestone ? StoryBit(d.linked) : StoryState::Unknown;
    if (!coop::story::Eligible(d.story,permanent) || (d.story==StoryBinding::Reveal && !d.linked)) {
        d.delivery.pending=false;
        return;
    }
    // Pending delivery suppresses echo while the local engine evaluates the step.
    // Native Completed = current conditions OR (CompletionPermanent AND
    // HasBeenCompleted). Only retain a positive unlocked completion, per
    // scene instance. Never set the unlock predicate, tracker or failure flag.
    if (d.story==StoryBinding::TeamStep && StoryBit(d.linked)==StoryState::Clear)
        WriteItemDisplay(d.linked,"m_bValue",true);
    if (!m_DeviceEpoch.Accepts(generation)) return;
    const auto before=StoryBit(d.ref);
    if (before!=StoryState::Set) {
        // Unlock follows the game's quiet-reveal path, which disables the hint.
        // SetTrue is restricted to the completed latch or a verified story fact.
        // Never start a conversation or a call to manufacture its completion.
        if (d.story==StoryBinding::Reveal) d.linked.SignalInputPin(ZString("Unlock"));
        else if (d.story==StoryBinding::ScriptResult && d.linked) d.linked.SignalInputPin(ZString("SetTrue"));
        else d.ref.SignalInputPin(ZString("SetTrue"));
    }
    if (!m_DeviceEpoch.Accepts(generation)) return;
    const auto after=StoryBit(d.ref);
    d.delivery.Sent(m_Now,after);
    // A readable false stays pending. Opaque native setters are issued once.
    d.active=after!=StoryState::Clear;
    if (d.delivery.attempts<=3 || !d.delivery.pending)
        CoopLog::Fmt(coop::LogLevel::Info,"story","peer result type=%u attempt=%u status=%s",
        unsigned(d.story),d.delivery.attempts,after==StoryState::Set?"verified":
        after==StoryState::Unknown?"signal only":d.delivery.pending?"retry":"unconfirmed");
}

std::optional<uint64_t> SdkWorld::DeviceView() const {
    const auto generation=m_DeviceEpoch.Capture();
    return m_InScene && m_DoorsFound && WorldScript::Shared() && (generation&1) ? generation : 0;
}

uint64_t SdkWorld::RecipientGate(uint64_t line) const {
    if (m_SceneClearing || !DeviceView().value_or(0)) return 0;
    const auto item=m_Lines.find(line);
    if (item==m_Lines.end()) return 0;
    const auto talk=m_Conversations.find(item->second.group);
    return talk==m_Conversations.end() ? 0 : talk->second.recipientGate;
}

bool SdkWorld::RecipientReady(uint64_t gate) const {
    if (m_SceneClearing || !DeviceView().value_or(0)) return false;
    const auto it=m_Devices.find(gate);
    return it!=m_Devices.end() && it->second.kind==DK::HandIn && !it->second.handInResult &&
        it->second.ref && StoryBit(it->second.ref)==coop::story::HandInValue(true,false);
}

std::span<const uint64_t> SdkWorld::StagePrerequisites(uint64_t stage) const {
    const auto it=m_StagePrerequisites.find(stage);
    if (it==m_StagePrerequisites.end()) return {};
    return it->second;
}

uint64_t SdkWorld::PrerequisiteFact(uint64_t observation) const {
    const auto it=m_RevealOutputs.find(observation);
    return it!=m_RevealOutputs.end() && it->second.verified ? it->second.fact : observation;
}

coop::story::State SdkWorld::ReadPrerequisite(uint64_t key) const {
    const auto reveal=m_RevealOutputs.find(key);
    if (reveal!=m_RevealOutputs.end() && reveal->second.verified) {
        const auto& state=reveal->second;
        const auto fact=m_Devices.find(state.fact);
        if (fact==m_Devices.end()) return StoryState::Unknown;
        const auto direct=StoryBit(state.output);
        if (direct!=StoryState::Unknown) return direct;
        const auto mission=StoryBit(fact->second.ref);
        if (mission==StoryState::Set) return mission;
        // The profile is a read-only alternative in this stock OR expression.
        return coop::story::RevealValue(mission,StoryBit(state.profile));
    }
    const auto it=m_Devices.find(key);
    if (it==m_Devices.end()) return StoryState::Unknown;
    const auto& d=it->second;
    if (d.kind==DK::StoryPrerequisite || d.story==StoryBinding::Reveal) return StoryBit(d.ref);
    const auto step=m_StepOutputs.find(key);
    if (step==m_StepOutputs.end() || !step->second.verifiedOutput) return StoryState::Unknown;
    const auto direct=StoryBit(step->second.completed);
    if (direct!=StoryState::Unknown) return direct;
    return coop::story::CompletedValue(StoryBit(step->second.conditions),StoryBit(d.linked),StoryBit(d.ref));
}

bool SdkWorld::CanApplyBeforeIndex(const State& state) const {
    // Repository-backed permissions are independent of scene device discovery.
    return state.kind==DK::Intel && m_InScene && WorldScript::Shared() && coop::access::Find(state.key);
}

coop::ProjectionResult SdkWorld::ProjectDevice(const State& state,bool host) {
    using Result=coop::ProjectionResult;
    // Route observations originate in the host's own native simulation. An
    // offline restore can reach here before the next SetRouteMode callback.
    if (host && (state.kind==DK::Refuge || state.kind==DK::EvacNode)) return Result::Dispatched;
    if (state.kind==DK::TimedAction || state.kind==DK::AppliedItem) return ProjectUse(state);
    if (state.kind==DK::ActorKeyword) return ProjectKeyword(state,host);
    if (state.kind==DK::ActorVariation) return ProjectVariation(state,host);
    if (state.kind==DK::Refuge) return ApplyRefuge(state);
    if (state.kind==DK::StoryRoute) return ProjectStoryRoute(state,host);
    if (state.kind==DK::StoryTerminal) {
        const auto slot=m_Endings.find(state.key);
        if (slot==m_Endings.end() || !slot->second.controller) return Result::AwaitingEntity;
        const auto& local=slot->second;
        const auto expected=static_cast<Terminal>(state.first);
        if (local.observed!=Terminal::None)
            return coop::story::CompareTerminal(expected,state.second,local.observed,local.observedKey);
        Terminal native=Terminal::None;
        if (!ReadEndingBits(local.terminalBits,native)) return Result::Unobservable;
        if (native!=Terminal::None) return coop::story::CompareTerminal(expected,state.second,native,0);
        if (!state.second || (local.ambiguous & (1u<<unsigned(state.first)))) return Result::Unobservable;
        const auto branch=std::find_if(local.stages.begin(),local.stages.end(),[&](const EndStage& s){
            return s.key==state.second && unsigned(s.role)==state.first;
        });
        if (branch==local.stages.end()) return Result::AwaitingEntity;
        ApplyDevice(state);
        return Result::Dispatched;
    }
    if (state.kind==DK::Intel && coop::access::Find(state.key)) {
        ApplyDevice(state);
        return Result::Dispatched;
    }
    const auto slot=m_Devices.find(state.key);
    if (slot==m_Devices.end() || !slot->second.ref)
        return state.EnvironmentState() ? Result::AwaitingBinding : Result::AwaitingEntity;
    if (slot->second.kind!=state.kind) return Result::Conflict;
    if (slot->second.contractReceipt) {
        if (!state.active) return Result::Conflict;
        auto ref=slot->second.ref;
        const auto generation=m_DeviceEpoch.Capture();
        {
            std::lock_guard lock(m_DeviceMutex);
            if (!m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
            if (!m_ContractReceipts.Reserve(state.key)) return Result::Dispatched;
        }
        // Native input can synchronously re-enter the observation hook or unload the scene.
        ref.SignalInputPin(ZString("Trigger"));
        return m_DeviceEpoch.Accepts(generation) ? Result::Dispatched : Result::AwaitingBinding;
    }
    if (state.kind==DK::HandIn) {
        auto& gate=slot->second;
        const auto generation=m_DeviceEpoch.Capture();
        const auto ref=gate.ref;
        if (!gate.handInResult && (!state.active || state.first)) {
            std::lock_guard lock(m_DeviceMutex);
            if (!m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
            m_HandInSelections.Cancel(state.key);
        }
        const auto target=coop::story::HandInValue(state.active,gate.handInResult);
        const auto current=StoryBit(ref);
        if (current==StoryState::Unknown) return Result::Unobservable;
        const uint64_t stamp=(uint64_t(state.epoch)<<32) | state.revision;
        using Step=coop::HandInFeedback::Step;
        const auto step=gate.transfer.Project(stamp,current==target,GetTickCount64());
        if (step==Step::Timeout) return Result::Unconfirmed;
        gate.active=state.active;
        if (step==Step::Confirmed) return Result::Confirmed;
        if (step==Step::Wait) return Result::AwaitingFeedback;
        ref.SignalInputPin(ZString(std::string_view(target==StoryState::Set ? "SetTrue" : "SetFalse")));
        if (!m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
        if (StoryBit(ref)!=target) return Result::AwaitingFeedback;
        gate.transfer={};
        return Result::Confirmed;
    }
    if (state.SecurityFact()) return ApplySecurityDevice(slot->second);
    if (state.kind==DK::EvacNode) return ApplyEvacNode(state,slot->second);
    if (state.kind==DK::Container) return ProjectStorage(state,slot->second);
    const auto generation=m_DeviceEpoch.Capture();
    ApplyDevice(state);
    if (!m_InScene || !m_DeviceEpoch.Accepts(generation)) return Result::AwaitingBinding;
    // A queued setter or an unobservable input is not a native acknowledgment.
    const auto& d=slot->second;
    if (!state.active && (d.kind==DK::Zone || d.kind==DK::VIP || d.kind==DK::Lockdown))
        return Result::Unobservable; // stand-down is a native notification
    if (d.story!=StoryBinding::None && StoryBit(d.ref)==StoryState::Set) return Result::Confirmed;
    return Result::Dispatched;
}

coop::ProjectionResult SdkWorld::ApplySecurityDevice(Device& device) {
    using Result=coop::ProjectionResult;
    const bool recorder=device.kind==DK::Recorder;
    const auto* bit=RouteProperty(device.feedback,"m_bValue",sizeof(bool),"bool");
    const std::optional<bool> feedback=bit ? std::optional<bool>(*bit!=0) : std::nullopt;
    const auto decision=coop::SecurityProjection(recorder,device.active,device.known,feedback);
    if (decision==Result::Confirmed) {
        device.active=device.known=true;
        return decision;
    }
    {
        std::lock_guard lock(m_DeviceMutex);
        for (const auto& event:m_DevicePins) {
            if (event.input) continue;
            const auto pin=static_cast<ZHMPin>(event.pin);
            const bool output=recorder ? (pin==ZHMPin::OnErased || pin==ZHMPin::OnDestroyed) : pin==ZHMPin::OnBroken;
            if ((event.object==device.ref.m_pObj && output) ||
                (device.feedback && event.object==device.feedback.m_pObj &&
                 pin==(recorder ? ZHMPin::OnTrue : ZHMPin::OnFalse))) {
                device.active=device.known=true;
                return Result::Confirmed;
            }
        }
    }
    // Never reissue a destructive input while waiting for its local feedback.
    if (decision!=Result::Dispatched) return decision;
    device.active=true;
    if (recorder && device.linked) device.linked.SignalInputPin(ZString("In"));
    else device.ref.SignalInputPin(ZString(std::string_view(recorder ? "Erase" : "Break")));
    return feedback ? Result::AwaitingFeedback : Result::Dispatched;
}

coop::ProjectionResult SdkWorld::ProjectStorage(const State& state,Device& d) {
    using Result=coop::ProjectionResult;
    const auto generation=m_DeviceEpoch.Capture();
    const auto bound=[&]{return m_InScene && m_DeviceEpoch.Accepts(generation);};
    if (!bound()) return Result::AwaitingBinding;
    if (!d.capacity || !d.nonempty || !d.full || !d.room) return Result::Unobservable;
    if (d.capacity!=state.capacity) return Result::Conflict;
    const auto value=[](const ZEntityRef& ref)->std::optional<bool> {
        const auto bit=StoryBit(ref);
        if (bit==StoryState::Unknown) return std::nullopt;
        return bit==StoryState::Set;
    };
    const auto read=[&]{return coop::StorageConditions{value(d.occupiedValue),value(d.fullValue),value(d.room)};};
    const bool occupied=state.first || state.active;
    const uint64_t stamp=(uint64_t(state.epoch)<<32) | state.revision;
    auto observed=read();
    if (stamp && d.storageStamp==stamp && d.active==state.active && d.occupied==occupied)
        return observed.Result(occupied,state.active);

    for (auto it=m_StorageFor.begin();it!=m_StorageFor.end();) {
        if (it->second==state.key && it->first!=state.first && it->first!=state.second) {
            ClearDeposit(it->first,FindNpc(it->first));
            if (!bound()) return Result::AwaitingBinding;
            it=m_StorageFor.erase(it);
        } else ++it;
    }
    if (state.first) m_StorageFor[state.first]=state.key;
    if (state.second) m_StorageFor[state.second]=state.key;
    // Unreadable variants can still use their verified setters. On a
    // surviving binding remember the last desired bit to avoid duplicate inputs.
    if (d.known) {
        if (!observed.occupied) observed.occupied=d.occupied;
        if (!observed.full) observed.full=d.active;
        if (!observed.room) observed.room=!d.active;
    }
    const auto writes=observed.Changes(occupied,state.active);
    d.active=state.active; d.occupied=occupied; d.known=true; d.storageStamp=stamp;
    if (writes.occupied) {
        d.nonempty.SignalInputPin(ZString("SetValue"), ZVariant<bool>(occupied));
        if (!bound()) return Result::AwaitingBinding;
    }
    if (writes.full) {
        d.full.SignalInputPin(ZString(std::string_view(state.active ? "SetTrue" : "SetFalse")));
        if (!bound()) return Result::AwaitingBinding;
    }
    if (writes.room) {
        d.room.SignalInputPin(ZString(std::string_view(state.active ? "SetFalse" : "SetTrue")));
        if (!bound()) return Result::AwaitingBinding;
    }
    return read().Result(occupied,state.active);
}

void SdkWorld::ApplyDevice(const State& state) {
    if (!m_InScene || !WorldScript::Shared()) return;
    if (state.kind==DK::Intel && state.active && state.Valid() && m_Access.Accept(state.key)) return;
    // Indexed states already live in the session journal. A missed one-shot
    // must not be replayed after its source brick appears.
    if (!m_DoorsFound) return;
    const auto generation=m_DeviceEpoch.Capture();
    if (state.kind==DK::UseWindow) {
        if (!m_DeviceEpoch.Accepts(generation)) return;
        const auto gate=m_UseGates.find(state.key);
        if (gate==m_UseGates.end()) return;
        const auto now=GetTickCount64();
        gate->second.until=state.active ? now+8000 : 0;
        gate->second.nextRead=0;
        UpdateUseGate(state.key,now);
        return;
    }
    if (state.kind==DK::StoryCue) {
        const auto it=m_ActPhases.find(state.key);
        if (m_RouteHost || !m_ApproachSession || !m_DeviceEpoch.Accepts(generation) || it==m_ActPhases.end()) return;
        auto& g=it->second;
        if (state.second!=g.branch || !g.maskedVisit || g.maskedVisit>=state.cueAnchor ||
            StoryBit(g.mode)!=StoryState::Clear ||
            !std::binary_search(m_HostConditionBindings.begin(),m_HostConditionBindings.end(),state.key)) return;
        const auto visit=StoryVisit(g.controller,g.branch);
        if ((visit && visit!=g.maskedVisit) || std::none_of(g.effects.begin(),g.effects.end(),
            [&](const auto& e){return e.key==state.first;})) return;
        g.live.Receive(g.maskedVisit,state.cueAnchor,state.first,m_Now);
        DeliverPhaseEffects(g);
        return;
    }
    if (state.kind == DK::Refuge) { if (!m_RouteHost) ApplyRefuge(state); return; }
    if (state.kind == DK::StoryTerminal) {
        // Drain locally emitted terminal pins before writing the received branch.
        if (m_Endings.contains(state.key) && state.Valid()) m_EndPending[state.key]=state;
        return;
    }
    const auto it = m_Devices.find(state.key);
    const auto expected = state.Pulse() && state.kind != DK::Crowd ? DK::Container : state.kind;
    if (it == m_Devices.end() || it->second.kind != expected || !it->second.ref) {
        CoopLog::Fmt(coop::LogLevel::Warn, "device", "unmatched device %016llx", static_cast<unsigned long long>(state.key));
        return;
    }
    auto& d = it->second;
    if (state.key==m_VisitKey) {
        if (state.active) { d.active=true; m_Visit.wanted=true; }
        return;
    }
    if (d.story!=StoryBinding::None) {
        if (m_VisitStarted && d.ref.m_pObj==m_VisitStarted.m_pObj) {
            // A journal restore can arrive before the transient visit request.
            // Ask the native loop to walk. Only the local loop may say it has started.
            if (state.active) m_Visit.wanted=true;
            return;
        }
        if (state.active && !d.active && !d.delivery.pending) {
            d.delivery.Begin();
            DeliverStory(d);
        }
        return;
    }
    if (d.kind==DK::StoryStage || d.kind==DK::StoryCompleted) {
        if (!state.active || d.active) return;
        d.active=true;
        if (ReadItemDisplay(d.ref,"m_bValue")!=ItemDisplay::Visible)
            d.ref.SignalInputPin(ZString("SetTrue"));
        return;
    }
    if (d.kind==DK::Story) {
        if (!state.active || d.active) return;
        d.active=true;
        if (state.key==m_GraveGuide && m_GraveIntro && m_Devices.contains(m_GraveIntro)) {
            // Sapienza's actual reveal path feeds the courier unlock condition.
            // Never write the profile's PersistentBool or force quest tracking.
            auto& intro=m_Devices.at(m_GraveIntro);
            if (!intro.active && !intro.delivery.pending && intro.ref) {
                intro.delivery.Begin();
                DeliverStory(intro);
                if (!m_DeviceEpoch.Accepts(generation)) return;
            }
        }
        if (ReadItemDisplay(d.ref,"m_bUnlocked")==ItemDisplay::Hidden)
            WriteItemDisplay(d.ref,"m_bUnlocked",true);
        if (!m_DeviceEpoch.Accepts(generation)) return;
        // Only retire the discovery icon after the game confirms the
        // unlock. Never select guidance, finish a story or consume a note.
        const bool ok=ReadItemDisplay(d.ref,"m_bUnlocked")==ItemDisplay::Visible;
        if (!ok) d.active=false;
        if (ok && d.feedback) d.feedback.SignalInputPin(ZString("DisableHint"));
        CoopLog::Fmt(coop::LogLevel::Info,"story","remote unlock verified=%d",int(ok));
        return;
    }
    if (state.SecurityFact()) {
        ApplySecurityDevice(d);
        return;
    }
    if (d.kind==DK::Intel || d.kind==DK::Investigation) {
        if (!state.active || d.active) return;
        d.active=true; // mark before input: the engine emits feedback synchronously
        if (d.kind==DK::Intel) {
            if (ReadItemDisplay(d.ref,"m_bValue")!=ItemDisplay::Visible)
                d.ref.SignalInputPin(ZString("SetTrue"));
        } else {
            // A delivered intel package may have synchronously completed this
            // very objective already. Never run its completion callback twice.
            {
                std::lock_guard lock(m_DeviceMutex);
                for (const auto& e : m_DevicePins)
                    if ((e.object==d.ref.m_pObj && e.input && e.pin==static_cast<uint32_t>(ZHMPin::Trigger)) ||
                        (e.object==d.feedback.m_pObj && !e.input && e.pin==static_cast<uint32_t>(ZHMPin::OnTrue))) return;
            }
            if (d.feedback && ReadItemDisplay(d.feedback,"m_bValue")==ItemDisplay::Visible) return;
            if (d.identifyIcon) d.ref.SignalInputPin(ZString("In"));
            else {
                d.ref.SignalInputPin(ZString("Trigger"));
                if (!m_DeviceEpoch.Accepts(generation)) return;
                if (d.feedback) d.feedback.SignalInputPin(ZString("SetTrue"));
            }
        }
        CoopLog::Fmt(coop::LogLevel::Info,"clue","applied %s %016llx",state.kind==DK::Intel?"intel":"objective",
            static_cast<unsigned long long>(state.key));
        return;
    }
    if (d.kind == DK::EvacNode) {
        if (!m_RouteHost) ApplyEvacNode(state,d);
        return;
    }
    if (state.Pulse()) {
        const auto at = GetTickCount64();
        if (d.lastPulse == state.kind && CloseInTime(at, d.lastPulseAt, 1400)) return;
        auto track = state.kind == DK::Dump ? d.dumpTrack : state.kind == DK::Enter ? d.enterTrack :
                     state.kind == DK::Leave ? d.leaveTrack : d.ref;
        if (!track) return;
        {
            std::lock_guard lock(m_DeviceMutex);
            for (const auto& e : m_DevicePins) {
                const auto pin = static_cast<ZHMPin>(e.pin);
                if ((state.kind == DK::Crowd && e.object == d.feedback.m_pObj && pin == ZHMPin::OnTrue) ||
                    (e.object == d.closet.m_pObj && (pin == ZHMPin::OnEntering || pin == ZHMPin::OnLeaving)) ||
                    (e.object == d.ref.m_pObj && pin == ZHMPin::OnStartDumpingBody)) return;
            }
        }
        d.lastPulseAt = at;
        d.lastPulse = state.kind;
        // Never invoke EnterCloset, ExitCloset or a body action on the other player.
        if (state.kind == DK::Crowd) track.SignalInputPin(ZString("TransmitEvent"));
        else track.SignalInputPin(ZString("Start"));
        CoopLog::Fmt(coop::LogLevel::Info, "device", "remote pulse=%u key=%016llx",
            static_cast<unsigned>(state.kind), static_cast<unsigned long long>(state.key));
        return;
    }
    if (d.kind == DK::Container) {
        ProjectStorage(state,d);
    } else {
        if (!d.known && (d.kind==DK::Fire || d.kind==DK::Siren)) {
            const auto feedback=StoryBit(d.feedback);
            if (feedback!=StoryState::Unknown) d.active=(feedback==StoryState::Set);
            d.known=true;
        }
        if (d.active == state.active) return;
        d.active = state.active;
        if (d.kind == DK::CrowdGroup) {
            const auto* value = PropertyAddress(d.ref, "m_bValue");
            if (state.active && (!value || !*value)) d.ref.SignalInputPin(ZString("SetTrue"));
        }
        else if (d.kind == DK::Siren) {
            // The level may already have played the sound as a consequence of TurnOn.
            // Do not restart the loop when its own condition changed in this tick.
            bool alreadyPlayed = false;
            {
                std::lock_guard lock(m_DeviceMutex);
                for (auto e = m_DevicePins.rbegin(); e != m_DevicePins.rend(); ++e) {
                    if (e->object != d.feedback.m_pObj) continue;
                    const auto pin = static_cast<ZHMPin>(e->pin);
                    if (pin != ZHMPin::OnTrue && pin != ZHMPin::OnFalse) continue;
                    alreadyPlayed = (pin == ZHMPin::OnTrue) == state.active;
                    break;
                }
            }
            if (!alreadyPlayed) {
                if (state.active) d.ref.SignalInputPin(ZString("Send"));
                else if (d.breakSound) d.ref.SignalInputPin(ZString("Break"));
                else d.ref.SignalInputPin(ZString("Stop"));
            }
        }
        if (!m_DeviceEpoch.Accepts(generation)) return;
        // A panel can already have activated its zone and the VIP during this
        // same network tick. Consume no pins here: CollectDevices still needs
        // to observe any subsequent transitions. Never call Glacier under lock.
        if (state.active) {
            std::lock_guard lock(m_DeviceMutex);
            for (auto p = m_DevicePins.rbegin(); p != m_DevicePins.rend(); ++p) {
                if (p->object != d.ref.m_pObj) continue;
                const auto pin = static_cast<ZHMPin>(p->pin);
                if (d.kind == DK::Lockdown && p->input) return;
                if (p->input) continue;
                if ((d.kind == DK::Zone && pin == ZHMPin::OnAlarm) ||
                    (d.kind == DK::VIP && pin == ZHMPin::OnEvacuationStarted) ||
                    (d.kind == DK::Fire && pin == ZHMPin::OnTurnOn)) return;
                if (pin == ZHMPin::OnLockdownEnd || pin == ZHMPin::OnEvacuationStandDown ||
                    pin == ZHMPin::OnTurnOff) break;
            }
        }
        if (d.kind == DK::Fire) {
            // Use the helper's wired signal pipes, including its off path and re-arm.
            if (state.active)
                d.ref.SignalInputPin(ZString("TurnOn"));
            else {
                d.ref.SignalInputPin(ZString("TurnOff"));
                if (!m_InScene || !m_DeviceEpoch.Accepts(generation)) return;
                d.ref.SignalInputPin(ZString("Reset"));
            }
        }
        else if (state.active && d.kind == DK::Zone)
            d.ref.SignalInputPin(ZString("TriggerAlarm"));
        else if (state.active && d.kind == DK::Lockdown)
            d.ref.SignalInputPin(ZString("StartLockdownEvacuation"));
        else if (state.active && d.kind == DK::VIP)
            d.ref.SignalInputPin(ZString("Evacuate"));
        // The controllers' stand-down outputs are notifications. Their native
        // timers and the mission script end the evacuation on each machine.
    }
    CoopLog::Fmt(coop::LogLevel::Info, "device", "applied kind=%u key=%016llx active=%d slots=%u/%u",
        static_cast<unsigned>(state.kind), static_cast<unsigned long long>(state.key), state.active ? 1 : 0,
        static_cast<unsigned>((state.first != 0) + (state.second != 0)), static_cast<unsigned>(state.capacity));
}
