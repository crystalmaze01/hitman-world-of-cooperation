// This build stores native saves in Steam's per-slot layout. Keep co-op
// data in our own folder and never open the original files for writing.
void HitmanCoop::UpdateCoopSaves(double now, bool entered, const std::string& manual) {
    namespace fs = std::filesystem;
    if (!m_Session) return;
    if (entered) {
        m_SaveLookupStarted=now;
        m_LastCoopFrame.clear();
        m_PendingSaves.clear();
        m_SlotsScanned = false;
        m_NextSlotScan = 0;
    }
    if (!m_World.IsInScene() || (manual.empty() && now < m_NextSlotScan)) return;
    m_NextSlotScan = now + .35;
    if (m_Session->Status().role != coop::SessionRole::Host) {
        if (!manual.empty()) m_World.Notify("Only the host can load a co-op snapshot.");
        return;
    }
    const bool load=manual.empty() && m_Session->ResolvingSave();
    const double elapsed=now-m_SaveLookupStarted;
    if (m_LevelState!=static_cast<int>(ZLevelManager::EGameState::EGS_Playing)) return;
    if (load && elapsed<.5) return;
    FILETIME wall{};
    GetSystemTimeAsFileTime(&wall);
    const auto ticks=[](FILETIME t) { return (uint64_t(t.dwHighDateTime)<<32) | t.dwLowDateTime; };
    coop::SaveSelection reads;
    std::map<std::string,uint64_t> access;
    struct Snapshot { std::string name,stamp; fs::path file; };
    std::vector<Snapshot> snapshots;
    const fs::path root = L"C:/Users/Public/Documents/Steam/RUNE/1659040/remote";
    const fs::path dir = fs::path(ModsFolder()) / "HitmanCoop-saves";
    std::error_code ec;
    if (!fs::is_directory(root,ec)) {
        if (load && elapsed>=8.) {
            m_Session->FinishSaveLookup();
            m_World.Notify("Native save folder not found. No co-op snapshot applied.");
        } else if (!manual.empty()) m_World.Notify("Native save folder not found.");
        return;
    }
    auto frame = m_Session->CaptureSave();
    std::vector<uint8_t> candidate;
    std::string names;
    size_t matches = 0;
    std::map<std::string,std::string> current;
    fs::directory_iterator end;
    for (fs::directory_iterator it(root,ec); !ec && it != end; it.increment(ec)) {
        const auto slot = it->path().filename().string();
        if (slot.size() > 28 || slot.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos ||
            slot.find("save") == std::string::npos) continue;
        std::error_code err;
        const auto data = it->path() / "data.save", index = it->path() / "index.save";
        if (!fs::is_regular_file(data,err) || !fs::is_regular_file(index,err)) continue;
        const auto bytes = fs::file_size(data,err);
        if (err || !bytes) continue;
        const auto time = fs::last_write_time(data,err);
        if (err) continue;
        const auto meta = fs::last_write_time(index,err);
        if (err) continue;
        const auto stamp = std::to_string(time.time_since_epoch().count()) + "_" +
            std::to_string(meta.time_since_epoch().count()) + "_" + std::to_string(bytes);
        current[slot] = stamp;
        WIN32_FILE_ATTRIBUTE_DATA attrs{};
        if (GetFileAttributesExW(data.c_str(),GetFileExInfoStandard,&attrs)) {
            const auto observed=ticks(attrs.ftLastAccessTime);
            access[slot]=observed;
            const auto last=m_SaveAccess.find(slot);
            if (load) reads.Observe(slot,observed,ticks(attrs.ftLastWriteTime),
                last==m_SaveAccess.end()?0:last->second,m_LoadFileTime,ticks(wall));
        }
        const auto path = dir / (slot + ".coop");
        const auto before = m_SaveStamps.find(slot);
        if (m_SlotsScanned && (before == m_SaveStamps.end() || before->second != stamp)) {
            // Preserve the first observation while data and thumbnail finish writing.
            if (!load && manual.empty() && m_Session->Synced()) {
                if (now - m_LastCoopFrameAt < .8 && !m_LastCoopFrame.empty())
                    m_PendingSaves.try_emplace(slot,m_LastCoopFrame);
                else if (!frame.empty()) m_PendingSaves.try_emplace(slot,frame);
            }
            continue;
        }
        if (auto pending = m_PendingSaves.find(slot); pending != m_PendingSaves.end()) {
            fs::create_directories(dir,err);
            auto tmp = path;
            tmp += ".tmp";
            std::ofstream output(tmp,std::ios::binary | std::ios::trunc);
            output << stamp << '\n';
            output.write(reinterpret_cast<const char*>(pending->second.data()),pending->second.size());
            output.close();
            if (output && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                CoopLog::Fmt(coop::LogLevel::Info,"save","captured %s (%zu bytes)",slot.c_str(),pending->second.size());
            } else m_World.Notify("Could not write co-op save " + slot);
            m_PendingSaves.erase(pending);
        }
        if (!load && manual.empty()) continue;
        if (!manual.empty() && manual != "?" && manual != slot) continue;
        if (!fs::is_regular_file(path,err) || fs::file_size(path,err) > 1024*1024 + 128 || err) continue;
        snapshots.push_back({slot,stamp,path});
    }
    if (!ec && !load) m_SaveAccess.swap(access);
    if (!ec) { m_SaveStamps.swap(current); m_SlotsScanned = true; }
    if (!frame.empty()) { m_LastCoopFrame = std::move(frame); m_LastCoopFrameAt = now; }
    if (!load && manual.empty()) return;
    if (load && (!m_Session->ResolvingSave() || !m_World.IsInScene())) return;
    bool exact=false;
    size_t stamped=0;
    for (const auto& [slot,stamp,path]:snapshots) {
        const bool observed=load && reads.Exact(slot);
        if (load && !observed && !reads.CanUsePosition()) continue;
        std::ifstream input(path,std::ios::binary);
        std::string header;
        if (!std::getline(input,header) || header!=stamp) continue;
        ++stamped;
        std::vector<uint8_t> bytesIn((std::istreambuf_iterator<char>(input)),std::istreambuf_iterator<char>());
        if (!m_Session->LoadSave(bytesIn,false,observed || !manual.empty())) continue;
        exact=observed;
        ++matches;
        names += (names.empty() ? "" : ", ") + slot;
        candidate = std::move(bytesIn);
    }
    // Never choose a different checkpoint just because its host happened
    // to stand near the spawn. A known missing or ambiguous read fails closed.
    if (load && elapsed<8. && (ec || matches!=1 || (!exact && elapsed<2.))) return;
    if (load) {
        m_SaveAccess.swap(access);
        CoopLog::Fmt(coop::LogLevel::Info,"save","lookup: stamps=%zu matches=%zu method=%s elapsed=%.2f",
            stamped,matches,reads.ambiguous?"ambiguous":exact?"recent slot read":
            reads.CanUsePosition()?"position":"missing sidecar",elapsed);
    }
    if (!ec && matches==1 && manual!="?" && m_Session->LoadSave(candidate,true,exact || !manual.empty())) {
        m_World.Notify("Loaded co-op snapshot " + names);
        m_LastCoopFrame.clear();
        return;
    }
    if (load) m_Session->FinishSaveLookup();
    if (matches) m_World.Notify("Use /coopload <slot> for your native save. Slots: " + names);
    else m_World.Notify("No matching co-op snapshot. Check /coopsaves.");
}
