#pragma once
#include <cstdint>
#include <unordered_map>

namespace coop {
// Connect a native interaction and its nested prompts to the same device.
// Keys are authored instance paths throughout this table's lifetime.
class SceneActionOwners {
public:
    enum class Role { Dump,FireOn,FireOff };
    struct Binding { uint64_t owner; Role role; };
    void Bind(uint64_t path,uint64_t owner,Role role) { m_ByPath.insert_or_assign(path,Binding{owner,role}); }
    void Inherit(uint64_t parent,uint64_t child) {
        const auto it=m_ByPath.find(parent);
        if (it!=m_ByPath.end()) m_ByPath.try_emplace(child,it->second);
    }
    const Binding* Find(uint64_t path) const {
        const auto it=m_ByPath.find(path);
        return it==m_ByPath.end() ? nullptr : &it->second;
    }
    void Clear() { m_ByPath.clear(); }
private:
    std::unordered_map<uint64_t,Binding> m_ByPath;
};
}
