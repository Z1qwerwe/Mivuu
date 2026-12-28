#pragma once
#include <stdbool.h>
#include <stdint.h>

// On HOME return neither VRAM buffer is safe to scan out until the new
// renderer has completed a draw and GSP has presented both screens.
typedef struct { bool masked, holding, submitted; unsigned waits; } HomeDisplay;

static inline bool readyToReveal(HomeDisplay *d, bool topPending, bool bottomPending)
{
    if ((!d->masked && !d->holding) || !d->submitted) return false;
    // A live LCD buffer cannot be freed on a timeout.
    if (d->holding && (topPending || bottomPending)) return false;
    // Never leave the console black if a GSP status bit fails to clear.
    if ((topPending || bottomPending) && ++d->waits < 4) return false;
    return true;
}

// APT preparation states 2/3 refer only to closing the previous application.
// Never clear a pending launch, jump, or an unrelated applet transaction.
static inline bool staleClose(uint32_t state, bool exited, bool empty, bool homeActive)
{
    return exited && empty && homeActive && (state == 2 || state == 3);
}
