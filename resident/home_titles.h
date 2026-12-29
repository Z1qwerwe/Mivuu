#pragma once
#include <stdint.h>
#include <stdbool.h>

// Same exact HOME titles as Luma 13.5 loader/patcher.c. Never match a range.
static inline bool mivuuHomeTitle(uint64_t id)
{
    switch (id) {
    case 0x0004003000008202ULL: // Japan
    case 0x0004003000008F02ULL: // USA
    case 0x0004003000009802ULL: // Europe
    case 0x000400300000A102ULL: // China
    case 0x000400300000A902ULL: // Korea
    case 0x000400300000B102ULL: // Taiwan
        return true;
    default:
        return false;
    }
}
