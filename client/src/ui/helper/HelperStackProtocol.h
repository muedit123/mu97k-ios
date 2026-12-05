#pragma once
#include <cstddef>

namespace HelperStack
{
    constexpr unsigned char OptionsCode = 0xE8;
    // Empty E7 handshake advertises stack options from GS.
    inline bool IsCapability(const unsigned char* packet, size_t size)
    {
        return packet && size >= 8 && packet[0] == 0xC2 &&
            ((static_cast<size_t>(packet[1]) << 8) | packet[2]) == size &&
            packet[3] == 0xF3 && packet[4] == 0xE7 && packet[5] == 1 &&
            size == 8 + (((static_cast<size_t>(packet[6]) << 8) | packet[7]) * 4);
    }
}
