// Included from SceneDevices.inl. Observe the stock result, not the
// beginning of the player's animation. Empty hands are not proof of use.
namespace {
constexpr uint64_t kUnknownTimedStep=4;
uint64_t TimedStep(const ZEntityRef& active,const ZEntityRef& done,const ZEntityRef& silent) {
    const auto quiet=StoryBit(silent);
    if (quiet==StoryState::Set) return 3;
    const auto complete=StoryBit(done);
    if (complete==StoryState::Set) return 2;
    const auto running=StoryBit(active);
    if (quiet==StoryState::Unknown || complete==StoryState::Unknown || running==StoryState::Unknown)
        return kUnknownTimedStep;
    return running==StoryState::Set ? 1 : 0;
}
template<class T>
bool CopyUseValue(ZObjectRef& out,T value) {
    if (!Globals::TypeRegistry || !*Globals::TypeRegistry) return false;
    auto* type=(*Globals::TypeRegistry)->GetTypeID(ZHMTypeName<T>);
    auto* info=type ? type->GetTypeInfo() : nullptr;
    if (!info || info->m_nTypeSize!=sizeof(T) || !info->m_pTypeFunctions) return false;
    out.Assign(type,&value);
    return true;
}
template<class T>
bool CopyUseItem(ZObjectRef& out,const ZEntityRef& item) {
    TEntityRef<T> local(item);
    return local && CopyUseValue(out,local);
}
}

void SdkWorld::OnUseReceipt(const State& state) {
    if (state.kind!=DK::AppliedItem || !state.epoch || !state.revision || !state.Valid()) return;
    const auto visit=m_DeviceEpoch.Capture();
    using Receipt=coop::ActionConflict::Receipt;
    auto result=Receipt::None;
    {
        std::lock_guard lock(m_DeviceMutex);
        if (!m_DeviceEpoch.Accepts(visit) || !m_PhaseListening || !WorldScript::Shared()) return;
        if (auto* use=m_UseConflicts.Find(state.key))
            result=use->Accept(state.active ? state.first : 0,state.revision,GetTickCount64());
    }
    if (result!=Receipt::None)
        CoopLog::Fmt(coop::LogLevel::Info,"interaction","competing selection, authoritative result %s completion",
                     result==Receipt::Late ? "after" : "before");
}

bool SdkWorld::SuppressSecondDebit(void* helper) {
    if (!helper || WorldScript::Replaying() || !WorldScript::Shared()) return false;
    const auto visit=m_DeviceEpoch.Capture();
    std::lock_guard lock(m_DeviceMutex);
    if (!m_DeviceEpoch.Accepts(visit) || !m_PhaseListening ||
        !m_UseConflicts.Skip(helper,GetCurrentThreadId(),GetTickCount64())) return false;
    ++m_DebitsKept;
    return true;
}

// A native Start hides the prompt, whereas a remote TurnOn or UseItem
// bypasses this condition. Only release bits this adapter actually closed.
bool SdkWorld::UpdateUseGate(uint64_t key,uint64_t now) {
    const auto it=m_UseGates.find(key);
    if (it==m_UseGates.end()) return true;
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_InScene || !m_DeviceEpoch.Accepts(generation)) return false;
    auto& gate=it->second;
    if (now<gate.nextRead) return true;
    gate.nextRead=now+200;
    if (now>=gate.until) gate.until=0;
    if (now>=gate.pendingUntil) gate.pendingUntil=0;
    if (now>=gate.localUntil) gate.localUntil=0;
    const auto project=[&](ZEntityRef bit,bool close,bool& ours) {
        if (!bit || (!close && !ours)) return true;
        const auto read=StoryBit(bit);
        if (read==StoryState::Unknown) return true;
        if ((read==StoryState::Set)==close) {
            ours=close;
            bit.SignalInputPin(ZString(std::string_view(close ? "SetFalse" : "SetTrue")));
            return m_DeviceEpoch.Accepts(generation);
        }
        if (!close) ours=false;
        return true;
    };
    if (!project(gate.allowed,gate.committed,gate.disabled)) return false;
    if (gate.localUntil && !gate.committed) return true;
    return project(gate.prompt,gate.committed || gate.until || gate.pendingUntil,gate.hidden);
}

bool SdkWorld::SetUseGate(uint64_t key,bool committed) {
    const auto it=m_UseGates.find(key);
    if (it==m_UseGates.end()) return true;
    it->second.committed=committed;
    it->second.until=it->second.nextRead=it->second.pendingUntil=0;
    return UpdateUseGate(key,GetTickCount64());
}

// Hide just the prompt while the model or the stock feedback is pending.
// Do not disable the native logic needed by UseItem. A retry or a late
// Completed window cannot extend or release another revision's lease.
bool SdkWorld::WaitUseGate(uint64_t key,uint32_t revision) {
    const auto it=m_UseGates.find(key);
    if (it==m_UseGates.end()) return true;
    const auto now=GetTickCount64();
    auto& gate=it->second;
    if (gate.pendingRevision!=revision) {
        gate.pendingRevision=revision;
        gate.pendingUntil=now+8000;
        gate.nextRead=0;
    }
    if (gate.committed) gate.nextRead=0;
    gate.committed=false;
    return UpdateUseGate(key,now);
}

void SdkWorld::ReleaseUseWindows() {
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_InScene || !m_DeviceEpoch.Accepts(generation)) return;
    for (auto& [key,gate]:m_UseGates) {
        gate.until=gate.localUntil=gate.nextRead=gate.pendingUntil=0;
        gate.pendingRevision=0;
        // A confirmed effect remains owned by the native world.
        if (!gate.committed && !UpdateUseGate(key,GetTickCount64())) return;
    }
}

// The hook copies only plain values under this lock. No engine call is
// permitted here. On reindex, retire old writers before moving the tables.
void SdkWorld::DrainUseSelections(uint64_t now,bool retiring) {
    std::lock_guard lock(m_DeviceMutex);
    if (retiring) m_DeviceEpoch.Retire();
    for (auto it=m_UseSelections.begin();it!=m_UseSelections.end();) {
        const auto& selection=it->second;
        auto held=selection.captured;
        if (!held.key) {
            const auto prior=m_UseInventory.find(selection.slot);
            if (prior!=m_UseInventory.end()) held=prior->second;
        }
        const auto age=now>=selection.at ? now-selection.at : 0;
        if (!held.key && age<400 && !retiring) { ++it;continue; }
        const auto source=m_Uses.find(it->first);
        if (source!=m_Uses.end() && held.key && held.fingerprint && age<=8000 &&
            !source->second.active && !source->second.clearing) {
            auto& u=source->second;
            if (!selection.ticket || u.ticket!=selection.ticket || u.item!=held.key) {
                u.item=held.key;
                u.token=held.fingerprint|selection.kind;
                u.selectedAt=selection.at;
                u.ticket=selection.ticket;
                u.kept=false;
                m_UseHolds.Reserve(u.item,it->first,u.ticket,u.selectedAt+8000);
            }
        }
        it=m_UseSelections.erase(it);
    }
    m_UseConflicts.DrainRetained([&](uint64_t key,uint64_t item,uint64_t ticket,uint64_t at) {
        using Recovery=coop::ItemUseClaims::Recovery;
        const auto result=m_UseHolds.Keep(item,key,ticket,at);
        if (result==Recovery::None) return;
        // Restore only the sender's previous tracking. Never spawn a model,
        // alter native inventory, overwrite a later drop or claim a peer item.
        if (result==Recovery::RestoreTracking && !m_PeerHeldItems.contains(item))
            m_Items.try_emplace(item,TrackedItem{true,0.,{}});
        const auto source=m_Uses.find(key);
        if (source!=m_Uses.end() && source->second.item==item && source->second.ticket==ticket)
            source->second.kept=true;
    });
}

void SdkWorld::CollectUses(std::vector<State>& out) {
    const auto now=GetTickCount64();
    for (auto& [key,g]:m_UseGates)
        if ((g.until || g.pendingUntil || g.hidden || g.disabled || g.committed) && !UpdateUseGate(key,now)) return;
    for (auto key:m_TimedKeys) {
        auto& d=m_Devices.at(key);
        const auto step=TimedStep(d.feedback,d.full,d.room);
        if (step==kUnknownTimedStep) continue;
        if (d.timerDue && d.selected==step && !SetUseGate(key,step!=0)) return;
        if (d.timerDue && d.selected!=step && step<2) {
            if (now<d.timerDue) continue;
            // Do not reserve a failed native start forever.
            d.timerDue=0;
            if (!SetUseGate(key,step!=0)) return;
            d.selected=step;
        }
        d.timerDue=0;
        if (step==1) d.timerObserved=true;
        if (d.selected==step || d.selected>=2) continue;
        if (!step) {
            // The authored NPC interruption clears the heating bit. A
            // pending write, unloaded bit or guest poll is not cancellation.
            if (!m_RouteHost || !d.timerObserved || StoryBit(d.feedback)!=StoryState::Clear ||
                StoryBit(d.full)!=StoryState::Clear || StoryBit(d.room)!=StoryState::Clear) continue;
            d.timerObserved=false;
        }
        if (!SetUseGate(key,step!=0)) return;
        d.selected=step;
        out.push_back({0,0,key,DK::TimedAction,step!=0,0,step});
    }
    if (m_Uses.empty()) return;
    DrainUseSelections(now,false);
    for (auto& [key,u]:m_Uses) {
        // An authoritative correction clears the old native result first.
        // Never echo its intermediate clear as a new user action.
        if (u.repairDue && now>=u.repairDue) {
            if (StoryBit(u.applied)==StoryState::Unknown) continue;
            u.repairDue=0;
            u.clearing=0;
            if (!u.observed && StoryBit(u.applied)==StoryState::Clear) {
                u.active=false;
                u.item=u.token=0;
                if (!SetUseGate(key,false)) return;
            }
        }
        if (u.clearing) continue;
        if (!u.active && !u.item) {
            // ClearPoison can settle after the journal's last fast check.
            // Avoid an indefinite adapter-owned gate after a late clear.
            if (u.attempted && StoryBit(u.applied)==StoryState::Clear) {
                u.attempted=0;
                if (!SetUseGate(key,false)) return;
            }
            continue;
        }
        const auto bit=StoryBit(u.applied);
        if (bit==StoryState::Unknown) continue;
        if (u.active) {
            if (bit==StoryState::Set) {
                if (!u.observed && !SetUseGate(key,true)) return;
                u.observed=true;
            }
            else if (u.observed) {
                u.active=u.observed=false;
                u.attempted=0;
                u.item=u.token=0;
                if (!SetUseGate(key,false)) return;
                out.push_back({0,0,key,DK::AppliedItem,false});
            }
        } else if (now>=u.selectedAt && now-u.selectedAt>8000) {
            m_UseHolds.Release(u.item,key,u.ticket);
            u.item=u.token=0;
        } else if (bit==StoryState::Set) {
            {
                std::lock_guard lock(m_DeviceMutex);
                const auto* use=m_UseConflicts.Find(key);
                // The authoritative effect is pending. Keep the losing
                // identity for correction but do not publish a second use.
                if (u.kept || (use && use->Lost(u.item,now))) continue;
            }
            if (!SetUseGate(key,true)) return;
            u.observed=u.active=true;
            const auto tracked=m_Items.find(u.item);
            // The stock Completed callback can come after the effect bit.
            m_UseHolds.Publish(u.item,key,u.ticket,tracked!=m_Items.end() && tracked->second.ours,now);
            if (tracked!=m_Items.end()) m_Items.erase(tracked);
            out.push_back({0,0,key,DK::AppliedItem,true,0,u.item,u.token});
        }
    }
}

coop::ProjectionResult SdkWorld::ProjectUse(const State& state) {
    using R=coop::ProjectionResult;
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_InScene || !m_DeviceEpoch.Accepts(generation) || !WorldScript::Shared()) return R::AwaitingBinding;
    if (state.kind==DK::TimedAction) {
        if (std::find(m_TimedKeys.begin(),m_TimedKeys.end(),state.key)==m_TimedKeys.end()) return R::AwaitingBinding;
        auto& d=m_Devices.at(state.key);
        const auto step=TimedStep(d.feedback,d.full,d.room);
        if (step==kUnknownTimedStep) return R::AwaitingFeedback;
        if (!step && state.active) {
            if (!WaitUseGate(state.key,state.revision)) return R::AwaitingBinding;
        } else if (!SetUseGate(state.key,step!=0)) return R::AwaitingBinding;
        if (step>=2 || step==state.first) {
            d.selected=step;
            d.timerObserved=step==1;
            d.timerDue=0;
            return step==state.first || state.first==1 ? R::Confirmed : R::Conflict;
        }
        // Native TurnOn changes the interaction itself and starts its own
        // timer. Do not fast-forward it just because the other player started.
        if (d.timerAttempt==state.revision) return R::AwaitingFeedback;
        d.timerAttempt=state.revision;
        d.timerDue=GetTickCount64()+8000;
        const auto ref=!state.active ? d.feedback : state.first==1 ? d.ref : state.first==2 ? d.full : d.room;
        d.selected=state.first;
        d.timerObserved=false;
        ref.SignalInputPin(ZString(std::string_view(!state.active ? "SetFalse" : state.first==1 ? "TurnOn" : "SetTrue")));
        return m_DeviceEpoch.Accepts(generation) ? R::AwaitingFeedback : R::AwaitingBinding;
    }
    const auto it=m_Uses.find(state.key);
    if (it==m_Uses.end()) return R::AwaitingBinding;
    auto& u=it->second;
    if (state.active) {
        bool defer=false;
        {
            std::lock_guard lock(m_DeviceMutex);
            const auto* use=m_UseConflicts.Find(state.key);
            defer=use && use->Defer(state.revision,state.first,GetTickCount64());
        }
        // Separate native selection from replay. Keep the prompt reserved
        // between Completed and the next retry. No setter under the lock.
        if (defer) return WaitUseGate(state.key,state.revision) ? R::AwaitingFeedback : R::AwaitingBinding;
        // A receipt can run before this frame's regular inventory pass.
        // Consume captured identities before comparing the two effects.
        DrainUseSelections(GetTickCount64(),false);
    }
    const auto bit=StoryBit(u.applied);
    if (bit==StoryState::Unknown) return R::AwaitingFeedback;
    const bool mismatch=state.active && bit==StoryState::Set && u.item &&
        (u.item!=state.first || u.token!=state.second);
    if (state.active && bit==StoryState::Clear) {
        if (!WaitUseGate(state.key,state.revision)) return R::AwaitingBinding;
    } else if (!SetUseGate(state.key,bit==StoryState::Set)) return R::AwaitingBinding;
    if (u.clearing && u.clearing!=state.revision) u.clearing=0;
    if (!mismatch && (bit==StoryState::Set)==state.active) {
        u.clearing=0;
        u.repairDue=0;
        u.active=u.observed=state.active;
        if (!state.active) u.attempted=0;
        u.item=state.first; u.token=state.second;
        return R::Confirmed;
    }
    const auto source=u.logic;
    if (!state.active) {
        if (u.attempted==state.revision) return R::AwaitingFeedback;
        u.attempted=state.revision;
        u.active=u.observed=false; u.item=u.token=0;
        source.SignalInputPin(ZString("ClearPoison"));
        return m_DeviceEpoch.Accepts(generation) ? R::AwaitingFeedback : R::AwaitingBinding;
    }
    if (mismatch && u.clearing==state.revision) return R::AwaitingFeedback;
    if (!mismatch && u.attempted==state.revision && !u.clearing) return R::AwaitingFeedback;
    // Only the matching locally bound item can be supplied. A different
    // item of the same kind in the other player's loadout is not a substitute.
    if (!m_ItemKeysReady || !ItemViewLive(generation)) return R::AwaitingEntity;
    ZEntityRef local;
    const auto* item=FindItem(state.first,local);
    if (item && local) {
        const auto repo=ItemRepository(item);
        if (repo.empty() || UseFingerprint(repo)!=(state.second&~7ULL)) return R::Conflict;
    } else {
        const auto resolved=ResolveUseModel(state,local);
        if (resolved!=R::Confirmed) return resolved;
        if (!m_DeviceEpoch.Accepts(generation) || !local) return R::AwaitingBinding;
    }
    ZObjectRef value;
    bool ok=false;
    switch (state.second&7) {
        case 1: ok=CopyUseValue(value,local);break;
        case 2: ok=CopyUseItem<IItem>(value,local);break;
        case 3: ok=CopyUseItem<IItemBase>(value,local);break;
        case 4: ok=CopyUseItem<ZHM5Item>(value,local);break;
    }
    if (!ok) return R::Unobservable;
    if (!m_DeviceEpoch.Accepts(generation)) return R::AwaitingBinding;
    if (mismatch) {
        // Obtain the winner before touching the loser's stock state. The
        // engine may resolve ClearPoison asynchronously or unload the scene.
        u.clearing=state.revision;
        u.repairDue=GetTickCount64()+8000;
        u.attempted=0;
        source.SignalInputPin(ZString("ClearPoison"));
        return m_DeviceEpoch.Accepts(generation) ? R::AwaitingFeedback : R::AwaitingBinding;
    }
    u.clearing=0;
    u.repairDue=GetTickCount64()+8000;
    u.attempted=state.revision;
    u.active=true; u.observed=false;
    u.item=state.first; u.token=state.second;
    source.SignalInputPin(ZString("UseItem"),value);
    return m_DeviceEpoch.Accepts(generation) ? R::AwaitingFeedback : R::AwaitingBinding;
}
