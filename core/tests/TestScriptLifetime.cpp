#include "TestFramework.h"
#include "../../plugin/Src/WorldScript.h"
#include <atomic>
#include <chrono>
#include <thread>

// The same WorldScript.cpp as the plugin is linked into this Windows test.
// Its only external side effect apart from the queue is the diagnostic sink.
namespace BlackBox { void Note(const char*,const char*,...) {} }

TEST(ScriptIndex_WorkerCannotPublishAnOldSceneAfterClear) {
    using namespace WorldScript;
    int a=0, b=0;
    Watched watch;
    watch.object=&a;
    watch.key=123;
    watch.shared=watch.hasPos=true;
    SetShared(true);
    SetHero(0,0,0,true);
    SetWatched({watch});
    std::atomic<bool> stop=false;
    std::atomic<unsigned> observed=0;
    std::thread worker([&]{
        while (!stop.load()) {
            OnOutputPin(&a,1,Value_None,0,nullptr);
            observed.fetch_add(1);
        }
    });
    while (!observed.load()) std::this_thread::yield();
    for (unsigned i=0;i<100;++i) {
        Clear();
        SetWatched({watch});
    }
    watch.object=&b;
    watch.key=456;
    SetWatched({watch});
    stop.store(true);
    worker.join();
    OnOutputPin(&b,2,Value_None,0,nullptr);
    std::this_thread::sleep_for(std::chrono::milliseconds(830));
    std::vector<Fired> events;
    CHECK(Take(events));
    CHECK(events.size()==1 && events[0].key==456 && events[0].pin==2);
    Clear();
}

TEST(ScriptIndex_KeepIndependentActionButRejectARecycledSlot) {
    using namespace WorldScript;
    int a{}, b{};
    Watched original{};
    original.object=&a; original.key=111; original.brick=1;
    original.shared=original.hasPos=true;
    Watched added=original;
    added.object=&b; added.key=222; added.brick=2;
    SetShared(true); SetHero(0,0,0,true);
    SetWatched({original});
    OnOutputPin(&a,13,Value_Bool,1,"bool");
    SetWatched({added,original},true);
    std::string name;
    // The local action is pending. Consuming the matching peer event prevents
    // a duplicate native completion even though another root finished loading.
    CHECK(BeginReplay(111,13,name,Value_Bool,1)==nullptr);
    OnOutputPin(&a,14,Value_Bool,1,"bool");
    OnOutputPin(&b,15,Value_None,0,nullptr);
    original.brick=3; // same address, same wire key, new allocation
    SetWatched({original,added},true);
    CHECK(BeginReplay(111,14,name,Value_Bool,1)==&a);
    EndReplay();
    CHECK(BeginReplay(222,15,name,Value_None,0)==nullptr);
    Clear();
}
