// Called on the game thread after the SDK's live brick allocations change.
// Old slots below are compared only as opaque identities. All reads and writes
// to the game use the new index; the session owns the authoritative journal.
void SdkWorld::RefreshSceneIndex() {
    // Consume only value identities before dropping the old slot index.
    // The usual allocation and edge checks below decide which ones survive.
    DrainUseSelections(GetTickCount64(),true);
    // DrainUseSelections retired the epoch while holding m_DeviceMutex.
    // No worker may mutate the retired index. Defer publication until the
    // dependency paths, actor roles and native emitter identities are known.
    auto phaseSignals=std::move(m_PhaseSignals);
    auto attempts=m_UseConflicts.Detach();
    auto switchInputs=std::move(m_SwitchInputs);
    auto layouts=std::move(m_SwitchLayouts);
    auto choices=std::move(m_ChoiceEdges);
    auto talk=std::move(m_TalkButtons);
    auto talkSignals=std::move(m_TalkSignals);
    auto choiceSignals=std::move(m_ChoiceSources);
    auto paired=std::move(m_Coupled);
    auto pairSignals=std::move(m_CoupledSignals);
    auto setters=std::move(m_RouteSetters);
    auto actions=std::move(m_UseActions);
    auto handIns=std::move(m_HandInSelections);
    auto give=std::move(m_GiveActions);
    auto giveSources=std::move(m_GiveSources);
    auto pins=std::move(m_DevicePins);
    auto watched=std::move(m_DeviceWatch);
    const auto debits=m_DebitsKept;
    const auto listening=m_PhaseListening;
    const auto host=m_RouteHost;
    auto tags = std::move(m_KeyBricks);
    auto keywords=std::move(m_KeywordGroups);
    auto variations=std::move(m_Variations);
    auto phases=std::move(m_ActPhases);
    auto approaches=std::move(m_Approaches);
    auto stateGroups=std::move(m_StateControllers);
    auto stateMembers=std::move(m_StateMembers);
    auto devices = std::move(m_Devices);
    auto uses = std::move(m_Uses);
    auto gates = std::move(m_UseGates);
    auto endings = std::move(m_Endings);
    auto doors = std::move(m_Doors);
    auto spots = std::move(m_BlendSpots);
    auto props = std::move(m_BlendProps);
    auto phones = std::move(m_Phones);
    auto lines = std::move(m_Lines);
    auto conversations = std::move(m_Conversations);
    auto dialogue = std::move(m_DialogueFlags);
    const auto visit = m_VisitKey;
    const auto visitFlag = m_VisitFlag.m_pObj;
    m_KeyBricks.clear();
    m_DoorsFound = m_ItemKeysReady = false;
    m_ScriptRefs.clear();
    m_NearItems.clear(); // disappearing with a brick does not imply a pickup
    ClearDevices(false);
    const auto rebuilding=m_DeviceEpoch.Capture();
    BuildSceneIndex(true);
    if (m_DeviceEpoch.Capture()!=rebuilding || !m_InScene || m_SceneClearing || !m_DoorsFound) return;
    const bool continuing=listening && m_PhaseListening && host==m_RouteHost;
    coop::story::RetainedRoutes routes;
    std::unordered_set<uint64_t> retainedPhases,retainedGates,retainedUses,retainedChoices,retainedPairs;

    const auto same = [&](uint64_t key) {
        const auto old=tags.find(key), now=m_KeyBricks.find(key);
        return old!=tags.end() && now!=m_KeyBricks.end() && old->second && old->second==now->second;
    };
    const auto restore = [&](auto& fresh, const auto& previous, auto copy) {
        for (auto& [key,entry]:fresh) {
            const auto prior=previous.find(key);
            if (prior!=previous.end() && same(key)) copy(entry,prior->second);
        }
    };
    // A neighbouring brick can stream while this performer changes state.
    // Keep its publication cursor only for the same live allocation and edges.
    // Restoring an old snapshot onto a retained actor would undo the host event.
    for (auto& [key,fresh]:m_KeywordGroups) {
        const auto prior=keywords.find(key);
        if (prior==keywords.end()) continue;
        const auto& old=prior->second;
        if (!fresh.brick || old.brick!=fresh.brick || old.actor!=fresh.actor || old.actorKey!=fresh.actorKey ||
            old.object.m_pObj!=fresh.object.m_pObj || old.wrapper.m_pObj!=fresh.wrapper.m_pObj ||
            old.token!=fresh.token || std::strcmp(old.label,fresh.label) ||
            !std::equal(old.bindings.begin(),old.bindings.end(),fresh.bindings.begin(),fresh.bindings.end(),
                [](const auto& a,const auto& b){return a.proxy.m_pObj==b.proxy.m_pObj && a.role.m_pObj==b.role.m_pObj;})) continue;
        fresh.published=old.published;
        fresh.wanted=old.wanted;
        fresh.delivery=old.delivery;
    }
    for (const auto& [key,group]:m_StateControllers) {
        const auto previous=stateGroups.find(key);
        if (!same(key) || previous==stateGroups.end()) continue;
        const auto& old=previous->second;
        if (old.native.m_pObj!=group.native.m_pObj || old.members!=group.members || old.parentState!=group.parentState ||
            old.parentController!=group.parentController || old.profession!=group.profession ||
            old.interactive!=group.interactive || old.teamGate.m_pObj!=group.teamGate.m_pObj ||
            old.localGate.m_pObj!=group.localGate.m_pObj) continue;
        const auto retained=[&](uint64_t id) {
            const auto prior=stateMembers.find(id);
            const auto now=m_StateMembers.find(id);
            return same(id) && prior!=stateMembers.end() && now!=m_StateMembers.end() &&
                now->second.native.m_pObj==prior->second.native.m_pObj && now->second.script.m_pObj==prior->second.script.m_pObj;
        };
        if ((group.parentState && !retained(group.parentState)) ||
            !std::all_of(group.members.begin(),group.members.end(),retained)) continue;
        routes.Link(key,group.parentController);
    }
    for (auto& [key,group]:m_StateControllers) {
        if (!routes.Contains(key)) continue;
        const auto& old=stateGroups.at(key);
        group.published=old.published; group.publishedVisit=old.publishedVisit;
        group.selection=old.selection;
        if (!continuing || host || !group.interactive) continue;
        const auto layout=layouts.find(key);
        const auto fresh=m_SwitchLayouts.find(key);
        const auto input=switchInputs.find(key);
        if (layout==layouts.end() || fresh==m_SwitchLayouts.end() || input==switchInputs.end() ||
            layout->second.invalid || fresh->second.invalid || layout->second.members!=fresh->second.members ||
            layout->second.outputs!=fresh->second.outputs || !input->second.revision ||
            input->second.revision!=group.selection.revision) continue;
        m_SwitchInputs.at(key)=input->second;
        m_SwitchListening.store(true,std::memory_order_relaxed);
    }
    const auto resumePhase=[&](uint64_t key,PhaseGroup& g,const PhaseGroup& old) {
        if (!routes.Contains(g.controller) || g.screen!=old.screen || g.terminalTarget!=old.terminalTarget ||
            !same(g.controller) || !same(g.branch) || g.controller!=old.controller || g.branch!=old.branch ||
            g.mode.m_pObj!=old.mode.m_pObj || g.done.m_pObj!=old.done.m_pObj || g.running.m_pObj!=old.running.m_pObj ||
            g.entries.size()!=old.entries.size() || g.effects.size()!=old.effects.size()) return;
        for (size_t i=0;i<g.entries.size();++i) {
            const auto& a=g.entries[i]; const auto& b=old.entries[i];
            if (a.key!=b.key || a.emitter!=b.emitter || a.terminal!=b.terminal ||
                a.relay.m_pObj!=b.relay.m_pObj || a.pending.m_pObj!=b.pending.m_pObj ||
                a.poll.m_pObj!=b.poll.m_pObj || a.target.m_pObj!=b.target.m_pObj) return;
        }
        for (size_t i=0;i<g.effects.size();++i) {
            const auto& a=g.effects[i]; const auto& b=old.effects[i];
            if (a.key!=b.key || a.relay.m_pObj!=b.relay.m_pObj || a.notice.m_pObj!=b.notice.m_pObj ||
                a.poll.m_pObj!=b.poll.m_pObj || a.target.m_pObj!=b.target.m_pObj) return;
        }
        if (g.performer.m_pObj!=old.performer.m_pObj || g.terminalMember!=old.terminalMember || (g.terminalMember && !same(g.terminalMember))) return;
        g.playback=old.playback; g.live=old.live;
        g.receipt=old.receipt; g.armedVisit=old.armedVisit; g.nativeStart=old.nativeStart; g.maskedVisit=old.maskedVisit; g.restore=old.restore;
        retainedPhases.insert(key);
    };
    for (auto& [key,g]:m_ActPhases)
        if (same(key) && phases.contains(key)) resumePhase(key,g,phases.at(key));
    restore(m_Variations,variations,[&](auto& fresh,const auto& old) {
        if (fresh.mode.m_pObj!=old.mode.m_pObj || fresh.actor.m_pObj!=old.actor.m_pObj ||
            fresh.entries.size()!=old.entries.size()) return;
        for (size_t i=0;i<fresh.entries.size();++i) {
            const auto& a=fresh.entries[i]; const auto& b=old.entries[i];
            if (a.key!=b.key || a.relay.m_pObj!=b.relay.m_pObj || a.mark.m_pObj!=b.mark.m_pObj ||
                a.target.m_pObj!=b.target.m_pObj) return;
        }
        fresh.appliedInstance=old.appliedInstance;
        fresh.marker.previous=old.marker.previous;
    });
    restore(m_Approaches,approaches,[&](ApproachGate& g,const ApproachGate& old) {
        if (!routes.Contains(g.controller) || !same(g.branch) || g.controller!=old.controller || g.branch!=old.branch ||
            g.positive!=old.positive || g.negative!=old.negative || g.nativeMode.m_pObj!=old.nativeMode.m_pObj || g.peerValue.m_pObj!=old.peerValue.m_pObj ||
            g.poll.m_pObj!=old.poll.m_pObj || g.yes.m_pObj!=old.yes.m_pObj || g.no.m_pObj!=old.no.m_pObj ||
            g.localGate.m_pObj!=old.localGate.m_pObj || g.result.m_pObj!=old.result.m_pObj) return;
        g.receipt=old.receipt;
        g.applied=old.applied;
    });
    for (auto& [key,u]:m_Uses) {
        if (!continuing || !same(key) || !uses.contains(key) ||
            !m_UseConflicts.SameBinding(attempts,key)) continue;
        const auto& old=uses.at(key);
        if (u.logic.m_pObj!=old.logic.m_pObj || u.applied.m_pObj!=old.applied.m_pObj ||
            u.normal.m_pObj!=old.normal.m_pObj || u.alternate.m_pObj!=old.alternate.m_pObj ||
            u.consumer.m_pObj!=old.consumer.m_pObj || u.interactions.m_pObj!=old.interactions.m_pObj ||
            u.mechanics.m_pObj!=old.mechanics.m_pObj) continue;
        retainedUses.insert(key);
        u.active=old.active; u.observed=old.observed; u.attempted=old.attempted; u.clearing=old.clearing; u.repairDue=old.repairDue;
        u.item=old.item; u.token=old.token; u.selectedAt=old.selectedAt;
        u.ticket=old.ticket; u.kept=old.kept;
        // The inventory hold has its own absolute deadline across rebinds.
    }
    for (auto& [key,g]:m_UseGates) {
        if (!same(key) || !gates.contains(key)) continue;
        const auto& old=gates.at(key);
        const bool samePrompt=g.prompt.m_pObj==old.prompt.m_pObj;
        const bool samePermission=g.allowed.m_pObj==old.allowed.m_pObj;
        const auto unchanged=[&] {
            if (m_Uses.contains(key) || uses.contains(key)) return retainedUses.contains(key);
            if (!devices.contains(key) || !m_Devices.contains(key)) return false;
            const auto& d=devices.at(key);
            const auto& next=m_Devices.at(key);
            return d.kind==DK::TimedAction && next.kind==d.kind && d.ref.m_pObj &&
                d.ref.m_pObj==next.ref.m_pObj && d.feedback.m_pObj==next.feedback.m_pObj &&
                d.linked.m_pObj==next.linked.m_pObj;
        };
        if (continuing && samePrompt && samePermission && g.action.m_pObj==old.action.m_pObj && unchanged()) {
            g=old;
            retainedGates.insert(key);
        } else {
            // Only take responsibility for undoing our own hidden/disabled
            // flags on surviving slots. Never inherit a replaced user's lease.
            g.hidden=samePrompt && old.hidden;
            g.disabled=samePermission && old.disabled;
        }
    }
    for (auto key:retainedUses) if (!retainedGates.contains(key)) {
        auto& u=m_Uses.at(key);
        u.item=u.token=u.selectedAt=u.ticket=0;
        u.kept=false;
    }
    m_UseHolds.RetainSelections([&](uint64_t key) {
        return retainedUses.contains(key) && retainedGates.contains(key);
    });
    restore(m_Devices,devices,[&](Device& d,const Device& old) {
        if (!d.ref.m_pObj || d.ref.m_pObj!=old.ref.m_pObj || d.story!=old.story || d.kind!=old.kind ||
            d.handInResult!=old.handInResult || d.capacity!=old.capacity || d.nonempty.m_pObj!=old.nonempty.m_pObj ||
            d.full.m_pObj!=old.full.m_pObj || d.room.m_pObj!=old.room.m_pObj ||
            d.fullValue.m_pObj!=old.fullValue.m_pObj || d.occupiedValue.m_pObj!=old.occupiedValue.m_pObj ||
            d.feedback.m_pObj!=old.feedback.m_pObj || d.linked.m_pObj!=old.linked.m_pObj) return;
        if (continuing && d.kind==DK::HandIn) d.transfer=old.transfer;
        d.storageStamp=old.storageStamp;
        d.timerAttempt=old.timerAttempt; d.timerObserved=old.timerObserved; d.timerDue=old.timerDue;
        d.delivery=old.delivery; d.repairAt=old.repairAt; d.resetSeen=old.resetSeen;
        d.lastPulse=old.lastPulse; d.lastPulseAt=old.lastPulseAt;
        d.active=old.active; d.occupied=old.occupied; d.known=old.known;
        d.compromised=old.compromised; d.masked=old.masked;
        if (d.kind==DK::TimedAction || same(old.selected)) d.selected=old.selected;
        if (same(old.candidate)) {
            d.candidate=old.candidate; d.candidateAt=old.candidateAt; d.candidatePos=old.candidatePos;
        }
    });
    if (!m_RouteHost) {
        m_RefugeChoices.Retain([&](uint64_t vip,uint64_t room,int32_t faction) {
            const auto v=m_Devices.find(vip),r=m_Devices.find(room);
            return same(vip) && same(room) && v!=m_Devices.end() && r!=m_Devices.end() &&
                v->second.faction==faction && r->second.faction==faction && r->second.safe && r->second.active;
        });
        // Apply masks only once the completed index is visible.
    }
    restore(m_Endings,endings,[](auto& e,const auto& old) {
        if (!e.controller.m_pObj || e.controller.m_pObj!=old.controller.m_pObj) return;
        e.observed=old.observed; e.observedKey=old.observedKey; e.delivery=old.delivery;
    });
    restore(m_Doors,doors,[](auto& d,const auto& old) {
        if (d.ref.m_pObj==old.ref.m_pObj) { d.known=old.known; d.open=old.open; }
    });
    restore(m_BlendSpots,spots,[](auto& s,const auto& old) {
        if (s.zone.m_pObj==old.zone.m_pObj && s.action.m_pObj==old.action.m_pObj) s.masked=old.masked;
    });
    restore(m_BlendProps,props,[](auto& p,const auto& old) {
        if (p.mesh.m_pObj!=old.mesh.m_pObj || p.attachment.m_pObj!=old.attachment.m_pObj) return;
        p.rest=old.rest; p.local=old.local; p.seen=old.seen; p.attached=old.attached;
        p.moved=old.moved; p.visible=old.visible;
    });
    restore(m_Phones,phones,[](auto& p,const auto& old) {
        if (p.mesh.m_pObj==old.mesh.m_pObj) { p.rest=old.rest; p.moved=old.moved; }
    });
    // A surviving availability flag alone does not identify the speaker.
    // Use the same actor, helper and source checks as the physical transfer.
    const auto sameGate=[&](uint64_t key) {
        if (!key) return true;
        if (!continuing || !same(key) || !devices.contains(key) || !m_Devices.contains(key)) return false;
        const auto& d=devices.at(key);
        const auto& current=m_Devices.at(key);
        if (d.kind!=DK::HandIn || current.kind!=DK::HandIn || d.handInResult || current.handInResult ||
            !d.ref.m_pObj || d.ref.m_pObj!=current.ref.m_pObj) return false;
        if (!give.contains(key) && !m_GiveActions.contains(key)) return true;
        if (!give.contains(key) || !m_GiveActions.contains(key)) return false;
        const auto& a=give.at(key);
        const auto& b=m_GiveActions.at(key);
        const auto source=b.source.m_pObj;
        return source && a.source.m_pObj==source && a.permission.m_pObj==b.permission.m_pObj &&
            a.consumer.m_pObj==b.consumer.m_pObj &&
            giveSources.contains(source) && giveSources.at(source).key==key &&
            m_GiveSources.contains(source) && m_GiveSources.at(source).key==key;
    };
    restore(m_Conversations,conversations,[&](auto& c,const auto& old) {
        if (c.hero==old.hero && c.recipientGate==old.recipientGate && sameGate(c.recipientGate)) {
            if (c.choiceController==old.choiceController && (!c.choiceController || routes.Contains(c.choiceController)) &&
                c.lines==old.lines &&
                std::all_of(c.lines.begin(),c.lines.end(),[&](uint64_t id) {
                    const auto previous=lines.find(id), current=m_Lines.find(id);
                    return same(id) && previous!=lines.end() && current!=m_Lines.end() &&
                        previous->second.ref.m_pObj==current->second.ref.m_pObj;
                })) {
                for (auto id:c.lines) m_Lines.at(id).last=lines.at(id).last;
                c.remoteUntil=old.remoteUntil;
                c.localPlayerLineUntil=old.localPlayerLineUntil;
                c.startRevision=old.startRevision;
            }
        }
    });
    restore(m_DialogueFlags,dialogue,[](auto& d,const auto& old) {
        if (d.script.m_pObj==old.script.m_pObj && d.flag.m_pObj==old.flag.m_pObj) d.playing=old.playing;
    });
    if (!same(visit) || m_VisitKey!=visit || m_VisitFlag.m_pObj!=visitFlag) m_Visit={};
    if (!same(m_BlendOwn) || !m_BlendSpots.contains(m_BlendOwn)) { m_BlendOwn=0; m_BlendYield=false; }
    if (!same(m_BlendLocked) || !m_BlendSpots.contains(m_BlendLocked)) m_BlendLocked=0;
    if (!same(m_BlendPeer.spot) || !m_BlendSpots.contains(m_BlendPeer.spot)) m_BlendPeer={};
    if (!same(m_LocalPhone) || !m_Phones.contains(m_LocalPhone)) m_LocalPhone=0;
    if (!same(m_PeerPhone) || !m_Phones.contains(m_PeerPhone)) m_PeerPhone=0;
    // These are all plain receipt fields. Do not query either generation's
    // SDK objects or send a pin until the rebuilt index is published.
    const auto now=GetTickCount64();
    size_t phaseCount=0,attemptCount=0;
    if (continuing) {
        handIns.Retain(now,[&](uint64_t key,const auto& item) {
            if (!give.contains(key) || !sameGate(key) || give.at(key).item!=item) return false;
            auto& b=m_GiveActions.at(key);
            b.item=item; // compare again on the next live scan, never carry over a grant
            return true;
        });
        m_HandInSelections=std::move(handIns);
        phaseCount=m_PhaseSignals.Resume(phaseSignals,[&](const auto& edge) {
            return edge.kind==coop::story::ScreenplaySignal::Member ?
                routes.Contains(edge.group) : retainedPhases.contains(edge.group);
        });
        for (auto key:retainedUses)
            if (retainedGates.contains(key) && m_UseConflicts.Resume(attempts,key,now)) ++attemptCount;
        for (const auto& choice:m_ChoiceEdges) {
            const auto key=choice.conversation;
            if (!same(key) || !routes.Contains(choice.controller) ||
                std::find(choices.begin(),choices.end(),choice)==choices.end()) continue;
            auto& controller=m_StateControllers.at(choice.controller);
            if (choice.button) {
                if (!talk.contains(key) || !m_TalkButtons.contains(key)) continue;
                auto& b=m_TalkButtons.at(key);
                const auto& old=talk.at(key);
                if (b.native.m_pObj!=old.native.m_pObj || b.helper.m_pObj!=old.helper.m_pObj ||
                    b.flag.m_pObj!=old.flag.m_pObj || b.actor.m_pObj!=old.actor.m_pObj) continue;
                if (old.startRevision==controller.selection.revision) {
                    b.use=old.use;
                    b.startRevision=old.startRevision;
                }
            } else {
                if (!conversations.contains(key) || !m_Conversations.contains(key)) continue;
                const auto& current=m_Conversations.at(key);
                const auto& old=conversations.at(key);
                if (current.recipientGate!=old.recipientGate || !sameGate(current.recipientGate) ||
                    current.choiceController!=old.choiceController || current.hero!=old.hero ||
                    current.lines!=old.lines || !std::all_of(current.lines.begin(),current.lines.end(),[&](uint64_t id){
                        return same(id) && lines.contains(id) && m_Lines.contains(id) &&
                            lines.at(id).ref.m_pObj==m_Lines.at(id).ref.m_pObj;
                    })) continue;
            }
            retainedChoices.insert(key);
            const auto& old=stateGroups.at(choice.controller);
            if (!host && old.finishedDialogue==key && old.choiceUntil>m_Now &&
                old.choiceRevision==controller.selection.revision) {
                controller.finishedDialogue=key;
                controller.choiceRevision=old.choiceRevision;
                controller.choiceUntil=old.choiceUntil;
                controller.choiceWear=old.choiceWear;
            }
        }
        for (auto& [key,pair]:m_Coupled) {
            if (!same(key) || !paired.contains(key)) continue;
            const auto& old=paired.at(key);
            const auto& r=pair.route;
            if (r!=old.route || !routes.Contains(r.main) || !routes.Contains(r.root) || !routes.Contains(r.child) ||
                old.setter!=pair.setter || old.nextSetter!=pair.nextSetter) continue;
            const auto identical=[&](uint64_t id){
                return setters.contains(id) && m_RouteSetters.contains(id) &&
                    setters.at(id).m_pObj==m_RouteSetters.at(id).m_pObj;
            };
            if (!identical(pair.setter) || !identical(pair.nextSetter)) continue;
            const auto matches=[&](const auto& from,const auto& to){
                return std::all_of(from.begin(),from.end(),[&](const auto& signal){
                    return signal.source!=key || std::find(to.begin(),to.end(),signal)!=to.end();
                });
            };
            if (!matches(pairSignals,m_CoupledSignals) || !matches(m_CoupledSignals,pairSignals)) continue;
            pair.receipt=old.receipt;
            retainedPairs.insert(key);
        }
    }
    // Preserve dispatch order. Never give a retired address a new purpose.
    // Unclassified pins still require a resample if a root disappeared.
    std::erase_if(pins,[&](const DevicePin& pin) {
        const auto obj=pin.object;
        const auto before=watched.find(obj),after=m_DeviceWatch.find(obj);
        if (before==watched.end() || after==m_DeviceWatch.end() || !before->second ||
            before->second!=after->second || now<pin.time) return true;
        bool proven=false;
        if (actions.contains(obj) || m_UseActions.contains(obj)) {
            if (!continuing || !actions.contains(obj) || !m_UseActions.contains(obj)) return true;
            const auto key=actions.at(obj);
            if (m_UseActions.at(obj)!=key || !retainedGates.contains(key) ||
                ((uses.contains(key) || m_Uses.contains(key)) && !retainedUses.contains(key))) return true;
            proven=true;
        }
        const auto sameChoice=[&](size_t a,size_t b) {
            return a<choices.size() && b<m_ChoiceEdges.size() && choices[a]==m_ChoiceEdges[b] &&
                retainedChoices.contains(choices[a].conversation);
        };
        if (talkSignals.contains(obj) || m_TalkSignals.contains(obj)) {
            if (!talkSignals.contains(obj) || !m_TalkSignals.contains(obj)) return true;
            const auto& a=talkSignals.at(obj); const auto& b=m_TalkSignals.at(obj);
            if (a.native!=b.native || a.flag!=b.flag || !sameChoice(a.edge,b.edge)) return true;
            proven=true;
        }
        if (choiceSignals.contains(obj) || m_ChoiceSources.contains(obj)) {
            if (!choiceSignals.contains(obj) || !m_ChoiceSources.contains(obj)) return true;
            const auto& a=choiceSignals.at(obj); const auto& b=m_ChoiceSources.at(obj);
            if (a.pin!=b.pin || !sameChoice(a.edge,b.edge)) return true;
            proven=true;
        }
        for (const auto& signal:m_CoupledSignals)
            if (signal.object==obj && signal.pin==pin.pin) {
                if (!retainedPairs.contains(signal.source)) return true;
                proven=true;
            }
        for (const auto& signal:pairSignals)
            if (signal.object==obj && signal.pin==pin.pin && !retainedPairs.contains(signal.source)) return true;
        return proven ? now-pin.time>2000 : m_SceneBricks.Retired();
    });
    std::erase_if(m_DoorQuietUntil,[&](const auto& entry){return !same(entry.first);});
    std::erase_if(m_NpcActivities,[&](const auto& entry){return !same(entry.second.action.object);});
    std::erase_if(m_Speaking,[&](const auto& entry){return !same(entry.second.key);});
    std::erase_if(m_DialogueClaims,[&](const auto& claim){return !m_Speaking.contains(claim.id);});
    const auto carried=pins.size();
    {
        std::lock_guard lock(m_DeviceMutex);
        if (!m_InScene || m_SceneClearing || m_DeviceEpoch.Capture()!=rebuilding) return;
        m_DevicePins=std::move(pins);
        m_DebitsKept=debits;
        m_DeviceEpoch.Bind();
    }
    if (phaseCount || attemptCount || carried)
        CoopLog::Fmt(coop::LogLevel::Debug,"rebind","retained phase signals=%zu attempts=%zu pins=%zu",
                     phaseCount,attemptCount,carried);
    if (!m_RouteHost) UpdateRefugeMasks();
}
