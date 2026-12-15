#pragma once
#include <cstdint>
#include <cstring>
namespace coop {
inline const char* AccessOperation(uintptr_t op) noexcept {
    switch (op) {
        case 0: return "reading";
        case 1: return "writing";
        case 8: return "executing";
        default: return "unknown operation at";
    }
}

// In the observed fault a queued handle pointed into two adjacent
// TEntityRef<ZClothSphere> pairs. Calling GetID on the preceding interface
// then dispatched through a transform component. A real entity handle
// (including a real sphere) has its own vtable before the type field.
struct ClothRefPair {
    uintptr_t entity, object;
    bool valid() const noexcept {
        return object>=0x10000 && object<0x0000800000000000ULL &&
            !(object&7) && entity==object+8;
    }
};
struct ClothRefWindow { ClothRefPair previous, current; };
static_assert(sizeof(ClothRefWindow)==32);
template<class Read>
bool StaleClothReference(uintptr_t slot, uintptr_t sphereTable, Read read) noexcept {
    if (!sphereTable || slot<0x10010 || (slot&7)) return false;
    ClothRefWindow w{};
    if (!read(slot-sizeof(ClothRefPair),&w,sizeof(w)) ||
        !w.previous.valid() || !w.current.valid() || w.previous.object==w.current.object) return false;
    uintptr_t a=0,b=0;
    return read(w.previous.object,&a,sizeof(a)) && a==sphereTable &&
           read(w.current.object,&b,sizeof(b)) && b==sphereTable;
}

// Ambrose, 3.300.0: the resolver received a slot in the middle of
// repeated mask data instead of a typed entity. Check three consecutive
// records. A tagged type offset of 0xffff by itself can be legitimate.
inline constexpr uintptr_t kMaskType=0xffff, kMaskWord=0xaaaaaaaaffffffffULL;
template<class Read>
bool MaskInsteadOfEntity(uintptr_t slot,Read read) noexcept {
    if (slot<0x10020 || slot>=0x0000800000000000ULL || (slot&7)) return false;
    uintptr_t words[6]{};
    if (!read(slot-32,words,sizeof(words))) return false;
    for (unsigned i=0;i<6;i+=2)
        if (words[i]!=kMaskType || words[i+1]!=kMaskWord) return false;
    return true;
}

// This is the queued entity lookup on the verified 3.300.0 layout only.
// Its native empty sentinel is nonzero. A queued null handle must also take
// the normal empty-result path before the resolver reads the entity type.
// A valid slot containing zero data is not a null handle.
// Two adjacent 64-byte records. The queue points to the last word of
// the first, not an entity. Its preceding word points back into the same
// record and the virtual dispatch reads a scalar. Require both complete
// pairs of self-links and both table identities on the exact build.
template<class Read>
bool InteriorRecord(uintptr_t slot,uintptr_t base,Read read) noexcept {
    if (!base || slot<0x10038 || slot>=0x0000800000000000ULL || (slot&7)) return false;
    uintptr_t words[16]{};
    if (!read(slot-56,words,sizeof(words))) return false;
    for (unsigned i=0;i<16;i+=8) {
        const auto start=slot-56+i*8;
        if (words[i]!=base+0x1b7df50 || words[i+1]!=1 || words[i+2]!=base+0x1b7dee8 ||
            words[i+6]!=start || words[i+7]!=start+16) return false;
    }
    return true;
}
// The queued resolver reads a type word at slot. Odd words encode a signed
// displacement in bits 1..63. An out-of-range address cannot denote storage
// in this user process. No probe through a computed pointer is necessary.
inline bool ImpossibleTypeStorage(uintptr_t slot,uintptr_t word) noexcept {
    constexpr uintptr_t limit=0x0000800000000000ULL;
    if (!(word&1)) return word>=limit;
    const auto offset=static_cast<int64_t>(word)>>1;
    const auto storage=slot+static_cast<uintptr_t>(offset);
    return storage<0x10000 || storage>limit-sizeof(uintptr_t);
}
enum class ResolverIssue { None, NullHandle, RepeatedMask, ClothArray, InteriorRecord, InvalidType };
template<class Probe, class Read>
ResolverIssue CheckResolverSlot(uintptr_t slot,uintptr_t table,Probe probe,Read read,uintptr_t image=0) noexcept {
    if (!slot) return ResolverIssue::NullHandle;
    if (slot<0x10010 || slot>=0x0000800000000000ULL || (slot&7)) return ResolverIssue::None;
    if ((slot&0xfff)<=4096-sizeof(ClothRefPair)) {
        ClothRefPair pair{};
        if (!probe(slot,&pair,sizeof(pair))) return ResolverIssue::None;
        if (pair.entity==kMaskType && pair.object==kMaskWord)
            return MaskInsteadOfEntity(slot,read) ? ResolverIssue::RepeatedMask : ResolverIssue::None;
        if (image && pair.entity==slot-40 && pair.object==image+0x1b7df50)
            return InteriorRecord(slot,image,read) ? ResolverIssue::InteriorRecord : ResolverIssue::None;
        if (image && ImpossibleTypeStorage(slot,pair.entity)) return ResolverIssue::InvalidType;
        if (!pair.valid()) return ResolverIssue::None;
    } else if (image) {
        if (InteriorRecord(slot,image,read)) return ResolverIssue::InteriorRecord;
        uintptr_t word{};
        if (read(slot,&word,sizeof(word)) && ImpossibleTypeStorage(slot,word)) return ResolverIssue::InvalidType;
    }
    return StaleClothReference(slot,table,read) ? ResolverIssue::ClothArray : ResolverIssue::None;
}

// Two observed 3.300.0 loading faults. Only emulate a zero-result MOVZX.
// The original test/branch then takes the game's own empty-entry path.
// No matching other builds, non-null invalid pointers or gameplay faults.
enum class LoadRead { None, EmptyActor, EmptyEntry };

// 3.300.0 scene activation: an entry marked active can lack its backing
// object. The game's own disabled branch skips this record at +0x16dc65.
// Check the entire branch, load, calls and loop suffix, not just a MOV.
inline constexpr uintptr_t kRestoreFault=0x16dc48, kRestoreNext=0x16dc65;
inline constexpr unsigned char kRestoreBlock[]={
    0x74,0x2b,0x49,0x8b,0x86,0xa0,1,0,0,0x48,0x8d,0x55,0x77,0x49,0x8b,0xce,
    0x48,0x8b,0x58,0x18,0x49,0x8b,0x06,0xff,0x50,0x28,0x4c,0x8b,0xc0,
    0x49,0x8d,0x8e,0x40,1,0,0,0x48,0x8d,0x53,0x50,0xe8,0xfb,0xef,0xe3,0,
    0x41,0xff,0xc7,0x44,0x3b,0xbe,0xc8,0x65,0,0,0x72,0xaf};
static_assert(kRestoreFault-16+2+kRestoreBlock[1]==kRestoreNext);
inline bool MissingRestoreObject(int phase,uintptr_t rva,uintptr_t address,uintptr_t object,
        uintptr_t entry,uintptr_t argument,uintptr_t index,const unsigned char* block) noexcept {
    return phase==7 && rva==kRestoreFault && address==0x18 && !object && entry && entry==argument &&
           index<512 && block && !std::memcmp(block,kRestoreBlock,sizeof(kRestoreBlock));
}
// 3.300.0, activation after a full restart. The ordinary disabled-record
// branch still writes to rcx. Only the loop increment accepts a missing slot.
// A full pass has its own budget. Restore/actor faults earlier in the
// same activation must not consume it. A repeated pass begins again at
// index zero. Limit retries to four passes and a hard total of 1024.
inline bool RestartBudget(unsigned used,unsigned count) noexcept {
    return count>0 && count<=65536 && used<4u*count && used<1024;
}
inline bool MissingRestartSlot(int phase,uintptr_t rva,uintptr_t address,uintptr_t object,
    uintptr_t index,uintptr_t count,const unsigned char* fault,const unsigned char* next) noexcept {
    constexpr unsigned char load[]={0x48,0x8b,0x81,0xa8,0,0,0,0x80,0x78,0x30,0,0x0f,0x84,0x86,1,0,0};
    constexpr unsigned char step[]={0xff,0xc5,0x48,0x8d,0x0d,0xa3,0x54,0xca,2,0x41,0x3b,0xef,0x0f,0x82,0xda,0xfd,0xff,0xff};
    return phase==7 && rva==0x43d823 && address==0xa8 && !object && index<count && count<=65536 &&
        !std::memcmp(fault,load,sizeof(load)) && !std::memcmp(next,step,sizeof(step));
}
inline LoadRead MissingLoadRecord(int phase, uintptr_t rva, uintptr_t address,
    uintptr_t r14, uintptr_t rbx, const unsigned char* pc) noexcept {
    constexpr unsigned char actor[]={0x41,0x0f,0xb6,0x86,0x78,0x11,0,0,0x24,3,0x3c,3,0x0f,0x85,0xc2,3,0,0};
    constexpr unsigned char entry[]={0x0f,0xb7,0x53,0x62,0x66,0x85,0xd2,0x0f,0x84,0xcf,0,0,0,0x48,0x8b,0xce};
    if (phase==7 && rva==0x306e4e && address==0x1178 && !r14 && !std::memcmp(pc,actor,sizeof(actor)))
        return LoadRead::EmptyActor;
    if (phase==5 && rva==0x13009e1 && address==0x62 && !rbx && !std::memcmp(pc,entry,sizeof(entry)))
        return LoadRead::EmptyEntry;
    return LoadRead::None;
}
}
