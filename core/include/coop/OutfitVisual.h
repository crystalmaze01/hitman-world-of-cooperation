#pragma once
#include <cstdint>
#include <cstddef>
#include "Math.h"

namespace coop {
// Inventory scans run more slowly than avatar packets. One missed sample,
// or several duplicate packets from that sample, must not destroy the model.
struct HandContinuity {
    double emptySince=-1;
    bool Keep(double now,double seen,bool previous,bool plainEmpty) {
        if (!previous || !plainEmpty || now<seen || now-seen>=.55) {
            emptySince=-1;
            return false;
        }
        if (emptySince<0 || now<emptySince) emptySince=now;
        return now-emptySince<.24;
    }
};
inline bool PlausibleHand(Vec3 p) {
    return p.z>.14f && p.z<2.25f && std::fabs(p.x)<1.05f && p.y<.08f &&
           (p.y<-.09f || std::fabs(p.x)>.19f) && Length(p)<2.55f;
}
// Guard the SDK's descriptor traversal before it performs pointer subtraction.
// In 3.300 a non-null item field can lead to code bytes instead of a property list.
inline bool ItemPropertySpan(uintptr_t first, uintptr_t last, size_t stride) {
    constexpr uintptr_t top=0x00007fffffffffffULL;
    return first>=0x10000 && first<=top && last<=top && first%alignof(uintptr_t)==0 &&
        last>first && stride && (last-first)%stride==0 && (last-first)/stride<=4096;
}
enum class ItemDisplay { Unknown, Hidden, Visible };
inline bool DrawHeldModel(ItemDisplay mesh,ItemDisplay visible,Vec3 local) {
    if (mesh==ItemDisplay::Hidden) return false;
    if (mesh==ItemDisplay::Unknown) return visible==ItemDisplay::Visible && PlausibleHand(local);
    return visible!=ItemDisplay::Hidden || PlausibleHand(local);
}
// Both the engine kit and the unit test model expose charset -> character -> variation.
// A missing selected variation may use the first one, never an arbitrary other character.
template<class Kit>
auto* OutfitSlot(Kit* kit, int charset, size_t character, int variation, bool fallback) {
    using Slot = decltype(kit->m_aCharSets[0].m_pInterfaceRef->m_aCharacters[0].m_pInterfaceRef->m_aVariations[0].m_pInterfaceRef);
    if (!kit || charset < 0 || variation < 0 || static_cast<size_t>(charset) >= kit->m_aCharSets.size()) return Slot{};
    auto* set = kit->m_aCharSets[charset].m_pInterfaceRef;
    if (!set || character >= set->m_aCharacters.size()) return Slot{};
    auto* type = set->m_aCharacters[character].m_pInterfaceRef;
    if (!type || !type->m_aVariations.size()) return Slot{};
    if (static_cast<size_t>(variation) >= type->m_aVariations.size() || !type->m_aVariations[variation].m_pInterfaceRef)
        return fallback ? type->m_aVariations[0].m_pInterfaceRef : Slot{};
    return type->m_aVariations[variation].m_pInterfaceRef;
}

template<class Slot, class Equip>
bool EquipVisual(Slot* actor, const Slot* visual, Equip equip) {
    if (!actor) return false;
    if (!visual || visual == actor || !visual->m_Outfit.GetID() || visual->m_Outfit.GetID() == UINT64_MAX) {
        equip();
        return false;
    }
    struct Restore {
        Slot* slot;
        decltype(actor->m_Outfit) original;
        ~Restore() { slot->m_Outfit = original; }
    } restore{actor,actor->m_Outfit};
    actor->m_Outfit = visual->m_Outfit;
    equip();
    return true;
}
}

