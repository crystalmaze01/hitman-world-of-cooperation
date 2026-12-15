#pragma once

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace coop::story {
using Dependencies=std::unordered_map<uint64_t,std::vector<uint64_t>>;

// A host-accepted stage may already be true inside a native feedback loop.
// Suppress only intra-cycle waits. Other prerequisites of the same stage and
// downstream consumers keep their normal checks. Iterative SCC passes keep
// large authored graphs off the game thread's call stack.
inline size_t RemoveCyclicWaits(Dependencies& graph) {
    Dependencies reverse;
    for (const auto& [stage,inputs]:graph)
        for (auto input:inputs)
            if (graph.contains(input)) reverse[input].push_back(stage);
    std::unordered_set<uint64_t> seen;
    std::vector<uint64_t> finish;
    struct Cursor { uint64_t stage; size_t next; };
    std::vector<Cursor> stack;
    for (const auto& [root,unused]:graph) {
        if (!seen.insert(root).second) continue;
        stack.push_back({root,0});
        while (!stack.empty()) {
            auto& at=stack.back();
            const auto& inputs=graph.at(at.stage);
            if (at.next==inputs.size()) {
                finish.push_back(at.stage);
                stack.pop_back();
                continue;
            }
            const auto input=inputs[at.next++];
            if (graph.contains(input) && seen.insert(input).second) stack.push_back({input,0});
        }
    }
    std::unordered_map<uint64_t,uint64_t> component;
    std::vector<uint64_t> todo;
    for (auto it=finish.rbegin();it!=finish.rend();++it) {
        const auto root=*it;
        if (!component.emplace(root,root).second) continue;
        todo.push_back(root);
        while (!todo.empty()) {
            const auto stage=todo.back();
            todo.pop_back();
            const auto parents=reverse.find(stage);
            if (parents==reverse.end()) continue;
            for (auto parent:parents->second)
                if (component.emplace(parent,root).second) todo.push_back(parent);
        }
    }
    size_t removed=0;
    for (auto& [stage,inputs]:graph) {
        const auto group=component.at(stage);
        removed+=std::erase_if(inputs,[&](uint64_t input) {
            const auto it=component.find(input);
            return it!=component.end() && it->second==group;
        });
    }
    return removed;
}
}
