// Included after SceneDevices.inl. All dereferences happen on the game thread,
// on scene-owned entities or the current activated actor list. The worker hook
// copies only an opaque identity. Network object keys never become pointers.
void SdkWorld::IndexActivity(uint64_t parent, uint64_t id, uint64_t key, const ZEntityRef& ref) {
    // ActBehavior 008026AE7F8E3D62 and Role 00FC16EEDE5FCBD2.
    // The promoter owns m_pActor. The behavior emits the phase notifications.
    switch (id) {
        // DramaHelper_TalkTo exposes its Role and hero separately.
        case 0x285F6567E9F4BDDEull: m_TalkRoles[ref.m_pObj]=parent; break;
        case 0x0761002B1D1CB4DDull: m_TalkActors[parent]=ref; break;
        // Common Screenplay, FollowHitmanBehavior and Role templates.
        // No mission keys, actor names or character-specific identifiers.
        case 0x82AC4A26F1C60970ull:
            m_KeyBricks[key]=m_IndexingBrick;
            m_Screenplays[ref.m_pObj] = {parent,key};
            Indexed(m_DialogueFlags,parent).script = ref;
            break;
        case 0x4124481900CCC2D6ull: Indexed(m_DialogueFlags,parent).flag = ref; break;
        case 0x483639BCC2EAA059ull: case 0x2E02786AE4589D7Eull: m_Promoters[parent] = ref; break;
        case 0xFA1C4027BD00E5FFull: case 0x46C148DB23014D0Eull:
            m_KeyBricks[key]=m_IndexingBrick;
            m_FollowBehaviors[ref.m_pObj] = {parent,key}; break;
        case 0xFFFD5842A9EB9109ull: m_Promoters[parent] = ref; break;
        case 0x74CDEAE6A49EF419ull: m_RoleParts[parent].direct = ref; break;
        case 0x8CEC3FE1AF9B7887ull: // DramaSystem2 ScreenplayRole2
        case 0xCFAADF473EDC3453ull: m_RoleParts[parent].drama = ref; break;
        case 0xA8444DDE47911A25ull:
        case 0x209E93F890EB597Eull: m_RoleParts[parent].role = ref.m_pObj; break;
    }
    if (m_CoverType && ref.QueryInterface(m_CoverType)) {
        const auto* enabled = RouteProperty(ref,"m_bNPCUseCover",sizeof(bool),"bool");
        if (enabled && *enabled) {
            m_KeyBricks[key]=m_IndexingBrick;
            m_CoverKeys.try_emplace(ref.m_pObj,key);
        }
    }
    if (m_ActType && ref.QueryInterface(m_ActType)) {
        m_KeyBricks[key]=m_IndexingBrick;
        if (id == 0x016E3EF113DB3672ull) m_Acts[ref.m_pObj] = {parent,key};
        else m_Acts.try_emplace(ref.m_pObj,ActBinding{parent,key});
    }
}

void SdkWorld::BindConversationParticipants() {
    const auto* heroType=(*Globals::TypeRegistry)->GetTypeID(ZString("ZHeroStandIn"));
    size_t heroGroups=0;
    for (auto& [key,group]:m_Conversations) {
        for (auto k:group.lines) {
            auto& line=m_Lines.at(k);
            line.character=RouteLink(line.ref,"m_rCharacter");
            if (line.character && (m_TalkRoles.contains(line.character.m_pObj) ||
                (heroType && line.character.QueryInterface(heroType)))) group.hero=true;
        }
        if (group.hero) ++heroGroups;
    }
    CoopLog::Fmt(coop::LogLevel::Info,"dialog","player conversations=%zu lines=%zu phones=%zu",
        heroGroups,m_Lines.size(),m_PhoneActions.size());
}

void SdkWorld::BindActivities() {
    for (const auto& [key,parts] : m_RoleParts) {
        if (parts.role) m_Roles[parts.role] = parts;
        if (parts.drama) m_Roles[parts.drama.m_pObj] = parts;
        if (parts.direct) m_Roles[parts.direct.m_pObj] = parts;
    }
    m_RoleParts.clear();
    CoopLog::Fmt(coop::LogLevel::Info,"dialog","screenplays=%zu follow=%zu intel=%zu",
        m_Screenplays.size(),m_FollowBehaviors.size(),m_IntelKeys.size());
    for (const auto& [key,ref] : m_ScriptRefs)
        if (ref) m_Investigable.emplace(ref.m_pObj,key);
    for (const auto& [ptr,key] : m_DeviceByPtr) m_Investigable.emplace(ptr,key);
    CoopLog::Fmt(coop::LogLevel::Info,"decision","indexed cover=%zu acts=%zu promoters=%zu roleRefs=%zu",
        m_CoverKeys.size(),m_Acts.size(),m_Promoters.size(),m_Roles.size());
}

void SdkWorld::PlayPeerLine(const std::string& text) {
    if (!m_InScene || !m_DoorsFound || !WorldScript::Shared() || text.empty() || text.size()>20) return;
    uint64_t key=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),key);
    if (parsed.ec!=std::errc{} || parsed.ptr!=text.data()+text.size() || !key) return;
    auto i=m_Lines.find(key);
    if (i==m_Lines.end()) return;
    auto& line=i->second;
    auto& group=m_Conversations.at(line.group);
    if ((!group.hero && !group.recipientGate) || !line.ref || m_Now-line.last<2.) return;
    if (group.recipientGate && !RecipientReady(group.recipientGate)) return;
    // Local script and remote peer can start the same line in one frame.
    {
        std::lock_guard lock(m_DeviceMutex);
        for (const auto& e:m_DevicePins) {
            if (!e.input || e.pin!=static_cast<uint32_t>(ZHMPin::Start)) continue;
            const auto match=m_LineByPtr.find(e.object);
            if (match!=m_LineByPtr.end() && match->second==key) return;
        }
    }
    line.last=m_Now;
    group.remoteUntil=m_Now+16.;
    const auto generation=m_DeviceEpoch.Capture();
    if (!m_DeviceEpoch.Accepts(generation)) return;
    const auto ref=line.ref;
    const auto force=ReadItemDisplay(ref,"m_bForceSubtitles");
    if (force==ItemDisplay::Hidden) {
        WriteItemDisplay(ref,"m_bForceSubtitles",true);
        if (!m_DeviceEpoch.Accepts(generation)) return;
    }
    // The local game resolves its own voice and subtitle resources.
    // Never invoke the parent interaction, supply pin ids or send free text.
    ref.SignalInputPin(ZString("Start"));
    if (!m_DeviceEpoch.Accepts(generation)) return;
    if (force==ItemDisplay::Hidden) WriteItemDisplay(ref,"m_bForceSubtitles",false);
    CoopLog::Fmt(coop::LogLevel::Debug,"dialog","requested native peer line");
}

void SdkWorld::ObserveNpcAction(void* object, uint32_t pin, const ZObjectRef& data) {
    const auto epoch=m_DeviceEpoch.Capture();
    if (!(epoch & 1u) || !object) return;
    switch (static_cast<ZHMPin>(pin)) {
        case ZHMPin::OnBodyBagged: case ZHMPin::OnActorBodybagged:
        case ZHMPin::IdleStart: case ZHMPin::IdleEnd: case ZHMPin::TimeOut:
        case ZHMPin::IdleTimeOut: case ZHMPin::OutOfSight: case ZHMPin::DisguiseBroken:
        case ZHMPin::OnDone: case ZHMPin::OnFail: case ZHMPin::OnTerminate:
        case ZHMPin::OnStart: case ZHMPin::OnReached: case ZHMPin::OnEnd:
        case ZHMPin::OnActDone: case ZHMPin::OnActTimeout:
        case ZHMPin::OnActorInvestigating: case ZHMPin::OnActorInvestigated:
        case ZHMPin::OnActorInvestigationTerminated:
        case ZHMPin::CoverUsed: case ZHMPin::EnterCover:
        case ZHMPin::ExitCover: case ZHMPin::CoverDisabled: break;
        default: return;
    }
    void* link = nullptr;
    const auto* type = !data.IsEmpty() && data.GetTypeID() ? data.GetTypeID()->GetTypeInfo() : nullptr;
    if (type && type->pszTypeName && data.GetData() &&
        ((type->m_nTypeSize == sizeof(ZEntityRef) && !std::strcmp(type->pszTypeName,"ZEntityRef")) ||
         (type->m_nTypeSize == sizeof(TEntityRef<ZActor>) && !std::strncmp(type->pszTypeName,"TEntityRef<",11))))
        std::memcpy(&link,data.GetData(),sizeof(link));
    const auto kind=static_cast<ZHMPin>(pin);
    if ((kind==ZHMPin::OnBodyBagged || kind==ZHMPin::OnActorBodybagged) && link &&
        std::strcmp(type->pszTypeName,"ZEntityRef") && std::strcmp(type->pszTypeName,"TEntityRef<ZActor>"))
        link=nullptr;
    std::lock_guard lock(m_DeviceMutex);
    if (m_DeviceEpoch.Accepts(epoch) && m_ActivityPins.size() < 2048) m_ActivityPins.push_back({object,link,pin,GetTickCount64()});
}

void SdkWorld::CollectActivities() {
    using Task = coop::NpcTask;
    if (m_Now < m_NextActivityScan) return;
    m_NextActivityScan = m_Now + 0.05;
    std::vector<ActivityPin> pins;
    {
        std::lock_guard lock(m_DeviceMutex);
        pins.swap(m_ActivityPins);
    }
    if (!Globals::ActorManager) return;
    const uint64_t now = GetTickCount64();
    // Recover missed starts/ends, including a join in mid-conversation.
    if (m_Now >= m_NextDialogueScan) {
        m_NextDialogueScan = m_Now + .35;
        for (auto& [key,d] : m_DialogueFlags) {
            if (!d.script || !d.flag) continue;
            auto* value = RouteProperty(d.flag,"m_bValue",sizeof(bool),"bool");
            if (!value || d.playing == (*value != 0)) continue;
            d.playing = *value != 0;
            pins.push_back({d.script.m_pObj,nullptr,static_cast<uint32_t>(d.playing ? ZHMPin::OnStart : ZHMPin::OnDone),now});
        }
    }
    if (pins.empty()) return;
    // OnStart and OnEnd are generic engine pins. Reject unrelated ones
    // before building the actor lookup, including during large cutscenes.
    std::erase_if(pins,[&](const auto& e) {
        const auto pin = static_cast<ZHMPin>(e.pin);
        return now - e.time > 1500 ||
            ((pin == ZHMPin::OnStart || pin == ZHMPin::OnEnd || pin == ZHMPin::OnReached ||
              pin == ZHMPin::OnActDone || pin == ZHMPin::OnActTimeout ||
              pin == ZHMPin::OnDone || pin == ZHMPin::OnTerminate) &&
              !m_Acts.contains(e.source) && !m_Screenplays.contains(e.source) && !m_FollowBehaviors.contains(e.source));
    });
    if (pins.empty()) return;
    ReadActorRoster();
    std::unordered_map<void*,uint64_t> actors;
    std::unordered_map<uint64_t,ZActor*> active;
    std::unordered_set<uint64_t> duplicate;
    for (const auto& a : Globals::ActorManager->m_activatedActors) {
        if (!a.m_pInterfaceRef || a.m_pInterfaceRef == m_PartnerActor || !a.m_entityRef || !a.m_entityRef->GetType()) continue;
        const auto id = ActorNetworkId(a.m_entityRef);
        if (!id || !active.emplace(id,a.m_pInterfaceRef).second) duplicate.insert(id);
        if (a.m_pInterfaceRef->m_bEnabled) actors[a.m_entityRef.m_pObj] = id;
    }
    auto actorOf = [&](void* ptr) -> uint64_t {
        const auto i = actors.find(ptr);
        return i == actors.end() || duplicate.contains(i->second) ? 0 : i->second;
    };
    const auto links = [](const ZEntityRef& ref,const char* name,auto visit) {
        // Serialised template references become either plain or typed entity
        // refs at runtime. Accept only the reflected array representations.
        using Plain = TArray<ZEntityRef>;
        using Typed = TArray<TEntityRef<ZActor>>;
        if (const auto* p = RouteProperty(ref,name,sizeof(Plain),"TArray<ZEntityRef>")) {
            const auto& v = *reinterpret_cast<const Plain*>(p);
            if (v.size() <= 32) for (const auto& r : v) visit(r);
        } else if (const auto* typed = RouteProperty(ref,name,sizeof(Typed),"TArray<TEntityRef<")) {
            const auto& v = *reinterpret_cast<const Typed*>(typed);
            if (v.size() <= 32) for (const auto& r : v) visit(r.m_entityRef);
        }
    };
    auto performer = [&](const ZEntityRef& actor) -> uint64_t {
        if (const auto id = actorOf(actor.m_pObj)) return id;
        if (const auto helper=m_TalkRoles.find(actor.m_pObj); helper!=m_TalkRoles.end()) {
            const auto source=m_TalkActors.find(helper->second);
            if (source!=m_TalkActors.end()) {
                const auto ref=RouteLink(source->second,"m_pActor");
                if (const auto id=actorOf(ref.m_pObj)) return id;
            }
        }
        const auto role = m_Roles.find(actor.m_pObj);
        if (role == m_Roles.end()) return 0;
        const auto assigned = RouteLink(role->second.drama,"m_rActor");
        if (assigned) return actorOf(assigned.m_pObj);
        size_t count = 0;
        uint64_t result = 0;
        links(role->second.direct,"m_aActors",[&](const auto& r) { ++count; result = actorOf(r.m_pObj); });
        return count == 1 ? result : 0;
    };
    for (const auto& event : pins) {
        const auto pin = static_cast<ZHMPin>(event.pin);
        uint64_t actor = actorOf(event.linked), key = 0;
        if (pin==ZHMPin::OnBodyBagged || pin==ZHMPin::OnActorBodybagged) {
            // The notifier may be a live guard. Resolve only the typed
            // subject, or an exact dead source for a parameterless output.
            const auto slot=event.linked ? event.linked : event.source;
            const auto id=actorOf(slot);
            auto* subject=id ? FindNpc(id) : nullptr;
            if (!subject || subject!=active.at(id) || subject==m_RemoteVictim || subject==m_LocalVictim ||
                !m_ActorRoster.MarkBagged(id,subject,slot,Dead(subject))) continue;
            CrashGuards::SetPuppet(subject,false);
            RetireNpcPresentation(id);
            ForgetNpcAction(id);
            m_PendingHiddenIds[id]=now;
            CoopLog::Fmt(coop::LogLevel::Info,"interaction","retired confirmed bagged actor");
            continue;
        }
        bool end = false;
        Task task = Task::None;
        if (pin==ZHMPin::Start) {
            const auto line=m_LineByPtr.find(event.source);
            if (line==m_LineByPtr.end()) continue;
            const auto group=m_Lines.at(line->second).group;
            coop::Transform player;
            if (!GetLocalAvatar(player)) continue;
            for (const auto k:m_Conversations.at(group).lines) {
                const auto id=performer(m_Lines.at(k).character);
                if (!id) continue;
                auto* npc=active.at(id);
                coop::Transform at;
                if (!npc || ActorDown(npc) || !ActorTransform(npc,at) ||
                    coop::Distance(at.pos,player.pos)>12.f) continue;
                auto& conversation=m_Conversations.at(group);
                const bool personal=conversation.hero || conversation.recipientGate;
                if (m_Now<conversation.remoteUntil || (!personal && m_PeerSpeaking.contains(id))) continue;
                if (conversation.recipientGate && !RecipientReady(conversation.recipientGate)) continue;
                if (conversation.hero) {
                    if (conversation.choiceController && conversation.localPlayerLineUntil<=m_Now)
                        conversation.startRevision=m_StateControllers.at(conversation.choiceController).selection.revision;
                    conversation.localPlayerLineUntil=m_Now+12.;
                }
                const auto instance=m_ActorRoster.Instance(id,npc);
                if (instance && m_Speaking[id].Observe(group,m_Now,12.,personal))
                    m_DialogueClaims.push_back({id,instance,group});
            }
            continue;
        }
        const auto scene = m_Screenplays.find(event.source);
        const auto follower = m_FollowBehaviors.find(event.source);
        if (scene != m_Screenplays.end() || follower != m_FollowBehaviors.end()) {
            const bool follow = follower != m_FollowBehaviors.end();
            key = follow ? follower->second.key : scene->second.key;
            if (pin == ZHMPin::OnDone || pin == ZHMPin::OnFail || pin == ZHMPin::OnTerminate || pin == ZHMPin::OnEnd ||
                pin == ZHMPin::OutOfSight || pin == ZHMPin::IdleEnd || pin == ZHMPin::TimeOut ||
                pin == ZHMPin::IdleTimeOut || pin == ZHMPin::DisguiseBroken) {
                std::erase_if(m_Speaking,[&](const auto& s) { return s.second.key == key; });
                continue;
            }
            if (pin != ZHMPin::OnStart && pin != ZHMPin::IdleStart) continue;
            const auto start = [&](uint64_t id) {
                if (!id || (!follow && m_PeerSpeaking.contains(id))) return;
                auto* npc = active.at(id);
                coop::Transform at, player;
                if (!npc || ActorDown(npc) || !ActorTransform(npc,at) || !GetLocalAvatar(player) ||
                    coop::Distance(at.pos,player.pos) > 8.f) return;
                // A screenplay may play as the local hero walks past it or when a
                // previously running scene gets indexed. Neither identifies our
                // player as its initiator. FollowHitman has an explicit hero role.
                const auto instance=m_ActorRoster.Instance(id,npc);
                if (!instance || !m_Speaking[id].Observe(key,m_Now,follow ? 15. : 90.,follow)) return;
                m_DialogueClaims.push_back({id,instance,key});
                CoopLog::Fmt(coop::LogLevel::Info,"dialog","local speaker=%016llx script=%016llx",
                    static_cast<unsigned long long>(id),static_cast<unsigned long long>(key));
            };
            if (follow) {
                if (auto src = m_Promoters.find(follower->second.parent); src != m_Promoters.end())
                    start(performer(RouteLink(src->second,"m_pActor")));
            } else {
                const auto& script = m_DialogueFlags.at(scene->second.parent).script;
                auto add = [&](const auto& role) { start(performer(role)); };
                links(script,"Roles",add);
                links(script,"m_aActors",add);
                if (actor) start(actor);
            }
            continue;
        }
        if (pin == ZHMPin::CoverUsed || pin == ZHMPin::EnterCover || pin == ZHMPin::ExitCover || pin == ZHMPin::CoverDisabled) {
            auto plane = m_CoverKeys.find(event.source);
            if (plane == m_CoverKeys.end()) {
                actor = actorOf(event.source);
                plane = m_CoverKeys.find(event.linked);
            }
            if (plane == m_CoverKeys.end()) continue;
            task = Task::Cover;
            key = plane->second;
            if (pin == ZHMPin::CoverDisabled) {
                std::erase_if(m_NpcActivities,[&](const auto& v) {
                    return v.second.action.task == task && v.second.action.object == key;
                });
                continue;
            }
            end = pin == ZHMPin::ExitCover;
            if (!actor && m_UnlinkedCover++ < 4)
                CoopLog::Fmt(coop::LogLevel::Info,"decision","cover event without unique actor, ignored key=%016llx",static_cast<unsigned long long>(key));
        } else if (pin == ZHMPin::OnActorInvestigating || pin == ZHMPin::OnActorInvestigated ||
                   pin == ZHMPin::OnActorInvestigationTerminated) {
            if (auto i = m_Investigable.find(event.source); i != m_Investigable.end()) key = i->second;
            else if (auto item = m_ItemKeys.find(event.source); item != m_ItemKeys.end()) key = item->second.key.id;
            task = Task::Investigate;
            end = pin != ZHMPin::OnActorInvestigating;
        } else {
            const auto act = m_Acts.find(event.source);
            if (act == m_Acts.end()) continue;
            key = act->second.key;
            if (!actor) {
                const auto promoter = m_Promoters.find(act->second.parent);
                if (promoter != m_Promoters.end()) actor = performer(RouteLink(promoter->second,"m_pActor"));
            }
            task = pin == ZHMPin::OnReached ? Task::Acting : Task::Approach;
            end = pin != ZHMPin::OnStart && pin != ZHMPin::OnReached;
            if (end && !actor) {
                // The role may already have detached on OnEnd.
                std::erase_if(m_NpcActivities,[&](const auto& v) {
                    return coop::NpcActivity::Script(v.second.action.task) && v.second.action.object == key;
                });
                continue;
            }
        }
        if (!actor || !key || (m_SessionPuppets.contains(actor) &&
            (!m_LocalObservers.contains(actor) || (task!=Task::Investigate && task!=Task::Cover)))) continue;
        if (end && !m_NpcActivities.contains(actor)) continue;
        auto* npc = active.at(actor);
        coop::Transform xf;
        if (!npc || ActorDown(npc) || !ActorTransform(npc,xf)) continue;
        auto& state = m_NpcActivities[actor];
        if (!state.Apply(task,key,end,xf.pos,m_Now)) continue;
        if (end) m_NpcActivities.erase(actor);
        if (task == Task::Cover)
            CoopLog::Fmt(coop::LogLevel::Info,"decision","local actor=%016llx cover=%016llx end=%d",
                static_cast<unsigned long long>(actor),static_cast<unsigned long long>(key),end ? 1 : 0);
    }
}

void SdkWorld::PeerDecision(uint64_t id, const coop::NpcAction& a) {
    if (a.task == coop::NpcTask::Dialogue) {
        m_PeerSpeaking.insert(id);
        m_Speaking.erase(id);
        if (m_LocalObservers.erase(id)) {
            if (auto* npc = FindNpc(id); npc && !ActorDown(npc) && npc != m_LocalVictim)
                CrashGuards::SetPuppet(npc,true);
        }
    } else m_PeerSpeaking.erase(id);
    // Session plays the owner's motion and skeleton, including the actual
    // position along a long plane. Do not fire the mission script twice.
    CoopLog::Fmt(a.task == coop::NpcTask::Cover ? coop::LogLevel::Info : coop::LogLevel::Debug,"decision",
        "peer actor=%016llx task=%u key=%016llx tension=%u",static_cast<unsigned long long>(id),
        static_cast<unsigned>(a.task),static_cast<unsigned long long>(a.object),static_cast<unsigned>(a.tension));
}
