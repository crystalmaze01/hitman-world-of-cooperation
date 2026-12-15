#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace coop {

enum class LogLevel : uint8_t { Error, Warn, Info, Debug, Trace };

inline constexpr std::array<std::string_view,5> levelNames{"ERROR","WARN","INFO","DEBUG","TRACE"};

inline const char* LogLevelName(LogLevel level) {
    const auto index=static_cast<uint8_t>(level);
    return index<levelNames.size() ? levelNames[index].data() : "?";
}

// Read existing numeric and text settings without allocating a temporary
// string or changing behavior when the game's current locale changes.
inline bool ParseLogLevel(std::string_view text,LogLevel& value) {
    char token[7];
    std::size_t used=0;
    for (char c:text) {
        if (c==' ' || (c>='\t' && c<='\r')) continue;
        if (used==sizeof(token)) return false;
        token[used++]=c>='a' && c<='z' ? char(c-'a'+'A') : c;
    }
    const std::string_view name(token,used);
    if (name=="WARNING") value=LogLevel::Warn;
    else if (name=="VERBOSE") value=LogLevel::Debug;
    else {
        for (std::size_t n=0;n<levelNames.size();++n) {
            if (name==levelNames[n] || (used==1 && token[0]==char('0'+n))) {
                value=static_cast<LogLevel>(n);
                return true;
            }
        }
        return false;
    }
    return true;
}
}