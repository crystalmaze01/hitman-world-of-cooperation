#pragma once
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace coop::story {
// Only mission-local keys and a host revision cross the wire. No actor,
// pin, sound or dialogue resource is selected by name.
struct ReplyCue {
    uint64_t line=0,gate=0;
    uint32_t revision=0;
    static ReplyCue Parse(std::string_view text) {
        ReplyCue cue;
        auto number=[](std::string_view s,auto& out) {
            if (s.empty() || s.front()=='0') return false;
            const auto [end,error]=std::from_chars(s.data(),s.data()+s.size(),out);
            return error==std::errc{} && end==s.data()+s.size() && out!=0;
        };
        const auto first=text.find('/');
        if (text.size()>52 || !number(text.substr(0,first),cue.line)) return {};
        if (first==text.npos) return cue;
        text.remove_prefix(first+1);
        const auto second=text.find('/');
        if (second==text.npos || !number(text.substr(0,second),cue.gate) ||
            !number(text.substr(second+1),cue.revision)) return {};
        return cue;
    }
    std::string Text() const {
        return std::to_string(line)+"/"+std::to_string(gate)+"/"+std::to_string(revision);
    }
};
}
