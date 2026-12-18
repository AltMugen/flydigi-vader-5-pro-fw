#include "modes.h"

uint8_t normalize_mode(uint8_t mode)
{
    if (mode < 1 || mode > 6)
        return 1;
    if (mode == 3)
        return 1;
    if (mode == 4)
        return 2;
    return mode;
}

ModeChange resolve_mode(uint8_t current, uint8_t requested)
{
    if (requested < 1 || requested > 6)
        return (ModeChange){0, MODE_INVALID};
    uint8_t mode = normalize_mode(requested);
    return (ModeChange){mode, mode == current ? MODE_SAME : MODE_CHANGED};
}
