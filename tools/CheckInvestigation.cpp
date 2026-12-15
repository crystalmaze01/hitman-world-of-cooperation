// Offline x64 layout check. Only inspects the generated buffer and branch
// targets. No game process, executable allocation or hook installation.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../plugin/Src/CrashGuards.cpp"
#include <cassert>
#include <cstdio>
int main() {
    const auto it=std::find_if(std::begin(g_Patches),std::end(g_Patches),[](const Patch& p){return p.kind==Kind::InvestigationMember;});
    assert(it!=std::end(g_Patches));
    const auto& patch=*it;
    assert(patch.kind==Kind::InvestigationMember);
    std::vector<uint8_t> region;
    for (auto p=patch.pattern;*p;) {
        if(*p==' ') { ++p;continue; }
        region.push_back(uint8_t(std::strtoul(std::string(p,2).c_str(),nullptr,16)));
        p+=2;
    }
    const auto begin=reinterpret_cast<uintptr_t>(region.data());
    assert(FindUnique(patch.pattern,begin,begin+region.size())==begin);
    region[0]^=1; assert(!FindUnique(patch.pattern,begin,begin+region.size())); region[0]^=1;
    auto first=region.begin()+0x36;
    std::vector<uint8_t> code;
    EmitInvestigationCleanup(code,{first,first+patch.length},0x5db3bf,0x5db41b);
    const unsigned char expected[]={0x41,0x8b,0x8f,0,0x10,0,0,0x48,0x8d,0x46,8,0x49,0x8d,0x2c,0xcf,
               0x48,0x3b,0xf5,0x75,14};
    assert(code.size()==48 && !memcmp(code.data(),expected,sizeof(expected)));
    auto jump=[&](size_t pos) {
        const unsigned char op[]={255,37,0,0,0,0};
        assert(!memcmp(code.data()+pos,op,sizeof(op)));
        uintptr_t target; memcpy(&target,code.data()+pos+6,8);return target;
    };
    int cases=0;
    for (size_t count=0;count<=512;++count) {
        for(size_t index=0;index<=count;++index) {
            uintptr_t r15=0x100000, rsi=r15+index*8, rbp=r15+count*8;
            auto next=jump(sizeof(expected)+(rsi!=rbp?code[19]:0));
            assert(next==(index<count?0x5db3bf:0x5db41b)); ++cases;
        }
    }
    printf("Verified guard encoding and branch targets across %d member/index combinations, including an empty list.\n",cases);
}
