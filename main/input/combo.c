#include "shortcuts.h"

typedef struct {
    uint32_t elapsed;
    uint8_t fired, pressed, blocked;
} Press;

struct {
    Press press[SHORTCUT_COUNT];
    uint32_t masks[SHORTCUT_COUNT];
    uint8_t previous_count;
} combos;

static inline uint32_t shortcut_mask(const Shortcut *key)
{
    uint32_t mask = 0;
    uint8_t j = 0;
    while (j < key->count) {
        uint8_t button = key->buttons[j++];
        if (button < 32)
            mask |= 1u << button;
    }
    return mask;
}

void shortcuts_init(void)
{
    for (int i = 0; i < SHORTCUT_COUNT; ++i) {
        const Shortcut *key = &shortcuts[i];
        combos.masks[i] = shortcut_mask(key);
    }
    remap_init();
}
