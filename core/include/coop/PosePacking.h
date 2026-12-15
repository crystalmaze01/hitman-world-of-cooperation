#pragma once
#include "Protocol.h"
#include <algorithm>
#include <array>

namespace coop::pose_wire {
// Pack the four byte planes of the already quantized words. A plane
// frequently contains a run of equal bytes on idle limbs or hinges.
// No second quantization, cross-packet dictionary or native rig state.
inline constexpr uint8_t Full=1, ShortMask=2, Planes=4, Prop=128;
inline constexpr size_t Capacity=kMaxPoseBones*4;
using Words=std::array<uint32_t,kMaxPoseBones>;

// A header of 0..127 copies 1..128 literal bytes. A header of 128..255
// repeats the following byte 3..130 times. Fall back before expansion.
inline size_t Pack(const Words& words,size_t count,std::array<uint8_t,Capacity>& out) {
    if (count<3 || count>kMaxPoseBones) return 0;
    std::array<uint8_t,Capacity> data;
    for (size_t i=0;i<count;++i) {
        const auto v=words[i];
        for (unsigned j=0;j<4;++j) data[j*count+i]=uint8_t(v>>(8*j));
    }
    size_t n=0;
    const auto size=count*4;
    auto run=[&](size_t i) {
        return i+2<size && data[i]==data[i+1] && data[i]==data[i+2];
    };
    for (size_t i=0;i<size;) {
        const auto start=i;
        if (run(i)) {
            if (n+2>=size) return 0;
            i+=3;
            while (i<size && i-start<130 && data[start]==data[i]) ++i;
            out[n++]=uint8_t(128+i-start-3);
            out[n++]=data[start];
        } else {
            do { ++i; } while (i<size && i-start<128 && !run(i));
            const auto length=i-start;
            if (n+length+1>=size) return 0;
            out[n++]=uint8_t(length-1);
            std::copy_n(data.data()+start,length,out.data()+n);
            n+=length;
        }
    }
    return n;
}

inline bool Unpack(ByteReader& reader,size_t count,Words& words) {
    if (count<3 || count>kMaxPoseBones) return reader.Fail();
    const auto size=count*4;
    std::array<uint8_t,Capacity> data;
    const auto before=reader.Remaining();
    for (size_t i=0;i<size;) {
        uint8_t tag;
        if (!reader.U8(tag)) return false;
        const size_t n=tag<128 ? tag+1 : tag-128+3;
        if (n>size-i) return reader.Fail();
        if (tag<128) {
            if (!reader.Raw(data.data()+i,n)) return false;
        } else {
            uint8_t value;
            if (!reader.U8(value)) return false;
            std::fill_n(data.data()+i,n,value);
        }
        i+=n;
    }
    if (before-reader.Remaining()>=size) return reader.Fail();
    for (size_t i=0;i<count;++i)
        words[i]=uint32_t(data[i]) | (uint32_t(data[i+count])<<8) |
            (uint32_t(data[i+2*count])<<16) | (uint32_t(data[i+3*count])<<24);
    return true;
}
}
