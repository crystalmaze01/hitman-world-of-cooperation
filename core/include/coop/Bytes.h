#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace coop {

// Wire 45 stores scalars least significant byte first. Reverse bytes only
// on a big-endian build. No pointer casts to potentially unaligned scalars.
namespace wire {
template<class T>
using Octets=std::array<uint8_t,sizeof(T)>;
template<class T>
Octets<T> EncodeWord(T value) {
    auto raw=std::bit_cast<Octets<T>>(value);
    if constexpr (std::endian::native==std::endian::big) std::reverse(raw.begin(),raw.end());
    return raw;
}
template<class T>
T DecodeWord(const uint8_t* data) {
    Octets<T> raw;
    std::memcpy(raw.data(),data,sizeof(T));
    if constexpr (std::endian::native==std::endian::big) std::reverse(raw.begin(),raw.end());
    return std::bit_cast<T>(raw);
}
}

class ByteWriter {
    std::vector<uint8_t> bytes;
    template<class T>
    void Append(T value) {
        const auto start=bytes.size();
        bytes.resize(start+sizeof(T));
        const auto raw=wire::EncodeWord(value);
        std::memcpy(bytes.data()+start,raw.data(),sizeof(T));
    }
public:
    void U8(uint8_t v) { bytes.push_back(v); }
    void U16(uint16_t v) { Append(v); }
    void U32(uint32_t v) { Append(v); }
    void U64(uint64_t v) { Append(v); }
    void I16(int16_t v) { Append(v); }
    void I32(int32_t v) { Append(v); }
    void F32(float v) { Append(std::bit_cast<uint32_t>(v)); }
    void Bool(bool v) { U8(static_cast<uint8_t>(v)); }
    void Str(const std::string& text) {
        const auto count=std::min<std::size_t>(text.size(),UINT16_MAX);
        U16(static_cast<uint16_t>(count));
        Raw(text.data(),count);
    }
    bool Raw(const void* data,std::size_t size) {
        if (!size) return true;
        if (!data || size>bytes.max_size()-bytes.size()) return false;
        const auto begin=static_cast<const uint8_t*>(data);
        // Keep a self-append valid when vector growth relocates storage.
        const auto offset=reinterpret_cast<uintptr_t>(begin)-reinterpret_cast<uintptr_t>(bytes.data());
        if (offset<bytes.size()) {
            const auto prior=bytes.size();
            if (size>prior-offset) return false;
            bytes.resize(prior+size);
            std::memcpy(bytes.data()+prior,bytes.data()+offset,size);
        } else bytes.insert(bytes.end(),begin,begin+size);
        return true;
    }
    bool PatchU16(std::size_t pos,uint16_t v) {
        if (pos>bytes.size() || bytes.size()-pos<sizeof(v)) return false;
        const auto raw=wire::EncodeWord(v);
        std::memcpy(bytes.data()+pos,raw.data(),raw.size());
        return true;
    }
    const auto& Data() const { return bytes; }
    auto& Data() { return bytes; }
    std::size_t Size() const { return bytes.size(); }
    void Clear() { bytes.clear(); }
};

class ByteReader {
    const uint8_t* cursor;
    std::size_t left;
    bool valid;
    bool Have(std::size_t n) { return (valid && n<=left) || Fail(); }
    template<class T>
    bool Extract(T& output) {
        if (!Have(sizeof(T))) return false;
        output=wire::DecodeWord<T>(cursor);
        cursor+=sizeof(T);
        left-=sizeof(T);
        return true;
    }
public:
    ByteReader(const uint8_t* data,std::size_t size)
        : cursor(data),left(size),valid(data!=nullptr || !size) {}
    explicit ByteReader(const std::vector<uint8_t>& input) : ByteReader(input.data(),input.size()) {}
    bool U8(uint8_t& v) { return Extract(v); }
    bool U16(uint16_t& v) { return Extract(v); }
    bool U32(uint32_t& v) { return Extract(v); }
    bool U64(uint64_t& v) { return Extract(v); }
    bool I16(int16_t& v) { return Extract(v); }
    bool I32(int32_t& v) { return Extract(v); }
    bool F32(float& v) {
        uint32_t bits;
        if (!U32(bits) || ((bits>>23)&255u)==255u) return Fail();
        v=std::bit_cast<float>(bits);
        return true;
    }
    bool Bool(bool& v) {
        uint8_t b;
        if (!U8(b) || b>1) return Fail();
        v=b!=0;
        return true;
    }
    bool Str(std::string& output,std::size_t limit) {
        uint16_t n;
        if (!U16(n) || n>limit || !Have(n)) return Fail();
        output.assign(reinterpret_cast<const char*>(cursor),n);
        return Skip(n);
    }
    bool Raw(void* dest,std::size_t n) {
        if (!Have(n) || (!dest && n)) return Fail();
        if (n) std::memmove(dest,cursor,n);
        return Skip(n);
    }
    bool Skip(std::size_t n) {
        if (!Have(n)) return false;
        if (n) cursor+=n;
        left-=n;
        return true;
    }
    const uint8_t* Cursor() const { return cursor; }
    std::size_t Remaining() const { return valid ? left : 0; }
    bool Ok() const { return valid; }
    bool AtEnd() const { return valid && !left; }
    bool Fail() { valid=false; return false; }
};
}