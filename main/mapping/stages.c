#include "runtime.h"

/* Stage timing hooks are empty in the retail build. */
void profile_begin(uint8_t stage)
{
}

void profile_end(uint8_t stage)
{
}

void sample_keys(const MappingInput *input)
{
    uint32_t mask = button_mask(input);
    uint32_t changed = runtime.buttons ^ mask;
    runtime.buttons = mask;
    runtime.changed = changed;
    while (changed) {
        unsigned i = __builtin_ctz(changed);
        runtime.keys[i].down = (mask >> i) & 1;
        changed &= changed - 1;
    }
}

void apply_curves(const MappingInput *input, MappingResult *out, uint32_t elapsed)
{
    process_curves(input, out, elapsed);
}
