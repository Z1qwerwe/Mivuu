#pragma once
#include <stdbool.h>
#include <stdint.h>

// New 3DS HOME passes a fixed launch block even for an empty inbox/browser request.
enum { SYSTEM_APPLET_ARGS = 0x300, SYSTEM_RETRIES = 100 };

static inline bool retrySystemApplet(uint32_t rc, unsigned retries)
{
    // Only retry the transient statuses handled by HOME's APT client.
    return retries < SYSTEM_RETRIES &&
        (rc == 0xC8A0CFF0u || rc == 0xE0A0CC08u || rc == 0xC8A0CC02u);
}

typedef struct { unsigned missing, idle; } AppletWait;

// Each sample represents a quarter second without a wake event. Never reclaim
// GSP from an active applet, including one waiting for user input indefinitely.
static inline bool systemAppletReturned(AppletWait *wait, bool homeActive,
                                       bool registered, bool requestPending)
{
    if (!homeActive) {
        *wait = (AppletWait){0};
        return false;
    }
    if (registered) wait->missing = 0;
    else if (wait->missing < 24) ++wait->missing;
    if (requestPending) wait->idle = 0;
    else if (wait->idle < 24) ++wait->idle;
    // A failed start can leave a stale requested ID. Give registration a
    // longer grace period, but do not wait forever on an empty slot.
    return wait->missing >= (requestPending ? 24u : 4u) || wait->idle >= 24;
}
