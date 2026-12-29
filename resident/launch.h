#pragma once
#include <3ds.h>

// APT:S command 0x1B uses static slots 0 (parameter) and 2 (HMAC).
// Both descriptors are required even when launching with no arguments.
static inline void residentStartRequest(u32 request[16])
{
    request[0] = IPC_MakeHeader(0x1B,3,4);
    request[1] = request[2] = request[3] = 0;
    request[4] = IPC_Desc_StaticBuffer(0,0);
    request[5] = 0;
    request[6] = IPC_Desc_StaticBuffer(0,2);
    request[7] = 0;
}
