// Compile this fixture twice against the previous and current core/include.
// Send the same deterministic scalar and string sequence to a binary file
// with each executable, then compare the files. No session data is used.
#include "coop/Bytes.h"
#include <bit>
#include <fstream>
#include <random>
#include <string>

int main(int argc,char** argv) {
    if (argc!=2) return 1;
    std::ofstream output(argv[1],std::ios::binary);
    std::mt19937 rng(59);
    coop::ByteWriter writer;
    for (unsigned i=0;i<4096;++i) {
        const auto id=(uint64_t(rng())<<32)|rng();
        const int32_t code=static_cast<int32_t>(rng());
        const int16_t part=static_cast<int16_t>(rng());
        const auto value=static_cast<float>(code)/123.5f;
        const std::string text(i==4095 ? 65538 : i%97,static_cast<char>(i));
        writer.Clear();
        writer.U16(0);
        writer.U8(uint8_t(i)); writer.U32(i); writer.U64(id);
        writer.I32(code); writer.I16(part); writer.F32(value);
        writer.Bool(i%2!=0);
        writer.PatchU16(0,uint16_t(writer.Size()));
        writer.Str(text);
        coop::ByteReader reader(writer.Data());
        uint16_t header; uint8_t tag; uint32_t seq; uint64_t key;
        int32_t signedCode; int16_t low; float measure; bool odd; std::string restored;
        if (!reader.U16(header) || header!=26 || !reader.U8(tag) || tag!=uint8_t(i) ||
            !reader.U32(seq) || seq!=i || !reader.U64(key) || key!=id ||
            !reader.I32(signedCode) || signedCode!=code || !reader.I16(low) || low!=part ||
            !reader.F32(measure) || measure!=value || !reader.Bool(odd) || odd!=(i%2!=0) ||
            !reader.Str(restored,65535) || restored!=text.substr(0,65535) || !reader.AtEnd()) return 2;
        output.write(reinterpret_cast<const char*>(writer.Data().data()),writer.Size());
    }
    output.close();
    return output ? 0 : 3;
}