#pragma once
#include <memory>
#include <map>
#include <atomic>
#include <cstdint>
namespace coop {
// One serialized index owner publishes generations. Workers carry the captured
// token from hook entry to enqueue and validate it under the queue lock.
class ObservationEpoch {
    std::atomic<uint64_t> generation{0};
public:
    uint64_t Capture() const { return generation.load(std::memory_order_acquire); }
    bool Accepts(uint64_t seen) const { return (seen & 1u) && seen==Capture(); }
    void Retire() { generation.store((Capture() | 1ull)+1,std::memory_order_release); }
    void Bind() { generation.store((Capture()+1) | 1ull,std::memory_order_release); }
};
// SDK calls take a reference to their input/output handles. A synchronous
// scene clear can retire the bank while that call is still on the stack.
// Only the request in use survives until the call returns. Other slots close
// normally, and a new scene always allocates its own storage.
template<class T> class SceneRequestSlot {
    std::shared_ptr<T> value;
public:
    std::shared_ptr<T> Acquire() {
        if (!value) value=std::make_shared<T>();
        return value;
    }
};
// A fixed slot for an immutable, module-class-only QuickEntity template.
// The SDK can call back into the plugin in the middle of initialization.
// Never expose partial output handles, and build a fresh pair on failure.
template<class Pair> class ModuleTemplate {
    std::unique_ptr<Pair> ready;
    bool loading=false;
public:
    template<class Load> Pair* Acquire(Load load) {
        if (ready) return ready.get();
        if (loading) return nullptr;
        loading=true;
        struct Reset { bool& busy; ~Reset(){busy=false;} } reset{loading};
        auto pair=std::make_unique<Pair>();
        if (!load(*pair)) return nullptr;
        ready=std::move(pair);
        return ready.get();
    }
};

// Stock handles are requests owned by the mod. Drop them on every clear,
// including ClearScene(false), which also occurs on the way to the menu.
// Generated templates can still back engine-owned entities during a rebuild.
template<class Package, class Generated, class Modules=Generated> class SceneResources {
    bool live = false;
    const void* context = nullptr;
    // A replacement context can become playable before SceneDeleted arrives
    // from the previous one. Only the original context can retire that bank.
    std::map<const void*,std::unique_ptr<Generated>> awaitingDeletion;
    unsigned cleanupDepth = 0;
    bool deletionObserved = false;
    bool nestedClear = false;
    bool releasingGenerated = false;
    // Separate lifetime for static class schemas. Native code can query
    // deactivated helper types during the next scene's activation, even
    // after SceneDeleted. This bank must contain no scene or package refs.
    std::unique_ptr<Modules> modules;
    std::unique_ptr<Package> package;
    std::unique_ptr<Generated> generated;
    enum class Retirement { None, Rebuild, Full };
    Retirement retirement = Retirement::None;

public:
    SceneResources() = default;
    SceneResources(const SceneResources&) = delete;
    SceneResources& operator=(const SceneResources&) = delete;

    bool Bind(const void* owner=nullptr) {
        if (cleanupDepth || releasingGenerated) return false;
        if (owner && owner!=context) {
            // A context cannot be live again while its previous instance is
            // awaiting deletion. Reusing the address carries no generation.
            if (awaitingDeletion.contains(owner)) return false;
            if (context && generated) {
                if (retirement==Retirement::Full) AfterClear();
                else awaitingDeletion.emplace(context,std::move(generated));
            }
            if (context && package) {
                // A direct load can skip the stock clear notification.
                ++cleanupDepth;
                package.reset();
                --cleanupDepth;
                if (deletionObserved) {
                    deletionObserved=false;
                    SceneDeleted(context);
                }
            }
            context=owner;
            retirement=Retirement::None;
        }
        live = true;
        return true;
    }
    void CloseAccess() { live = false; }

    Package* PackageFactories() {
        if (!live || releasingGenerated) return nullptr;
        if (!package) package = std::make_unique<Package>();
        return package.get();
    }

    Modules* ModuleFactories() {
        if (!live || releasingGenerated || cleanupDepth) return nullptr;
        if (!modules) modules=std::make_unique<Modules>();
        return modules.get();
    }

    Generated* GeneratedFactories() {
        if (!live || releasingGenerated) return nullptr;
        // A live scene has resumed. A later duplicate deletion notification
        // for its predecessor must not retire this binding.
        AfterClear();
        if (!live || releasingGenerated) return nullptr;
        retirement = Retirement::None;
        if (!generated) generated = std::make_unique<Generated>();
        return generated.get();
    }

    void BeginClear(bool full) {
        CloseAccess();
        if (cleanupDepth++) nestedClear = true;
        if (generated && retirement != Retirement::Full)
            retirement = full ? Retirement::Full : Retirement::Rebuild;
    }

    bool CanRestoreEntities() const {
        return cleanupDepth == 1 && !nestedClear && !deletionObserved && !releasingGenerated;
    }

    bool EndClear() {
        if (!cleanupDepth) return false;
        if (cleanupDepth > 1) {
            --cleanupDepth;
            return false;
        }
        // SDK owners can announce deletion inside their destructor. Keep
        // access closed until all outstanding cleanup callbacks unwind.
        const bool released = bool(package);
        package.reset();
        --cleanupDepth;
        nestedClear = false;
        if (deletionObserved) {
            deletionObserved = false;
            SceneDeleted();
        }
        return released;
    }

    bool SceneDeleted() {
        if (cleanupDepth) {
            deletionObserved = true;
            return false;
        }
        if (retirement == Retirement::None) return false;
        retirement = Retirement::None;
        // The SDK destructor can call back into the mod before its last
        // blueprint is released. Block factory acquisition for that interval.
        const bool wasReleasing=releasingGenerated;
        releasingGenerated = true;
        generated.reset();
        releasingGenerated = wasReleasing;
        return true;
    }

    bool AcceptsClear(const void* sender,const void* primary) const {
        if (!sender || awaitingDeletion.contains(sender)) return false;
        if (context==sender) return true;
        if (context && (live || cleanupDepth || generated || package)) return false;
        return primary ? sender==primary : !context;
    }

    bool SceneDeleted(const void* sender) {
        if (!sender) return false;
        if (auto old=awaitingDeletion.extract(sender); !old.empty()) {
            const bool wasReleasing=releasingGenerated;
            releasingGenerated=true;
            old.mapped().reset();
            releasingGenerated=wasReleasing;
            return true;
        }
        if (sender!=context) return false;
        // A direct load can close the old context before ClearScene runs.
        // Its own deletion is the last safe boundary for stock requests.
        if (!live && !cleanupDepth && !releasingGenerated &&
            (package || (generated && retirement==Retirement::None))) {
            BeginClear(false);
            EndClear();
            SceneDeleted();
            return true;
        }
        return SceneDeleted();
    }

    bool AfterClear() {
        return !cleanupDepth && retirement == Retirement::Full && SceneDeleted();
    }
};
}
