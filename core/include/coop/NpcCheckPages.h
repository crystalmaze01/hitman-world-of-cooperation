#pragma once
#include "Protocol.h"

#include <bitset>

namespace coop {
// One report covers one peer sample. Page order is irrelevant within it.
struct NpcCheckPages {
    uint16_t round=0;
    uint16_t total=0;
    uint8_t parts=0;
    std::bitset<256> received;

    static bool Newer(uint16_t next, uint16_t previous) {
        const auto delta=static_cast<uint16_t>(next-previous);
        return delta!=0 && delta<0x8000;
    }

    bool Accept(const MsgNpcCheck& page) {
        if (!page.parts || page.part>=page.parts || received.test(page.part)) return false;
        if (parts && (round!=page.round || parts!=page.parts || total!=page.total)) return false;
        round=page.round;
        parts=page.parts;
        total=page.total;
        received.set(page.part);
        return true;
    }

    bool AllPages() const { return parts && received.count()==parts; }
};
}
