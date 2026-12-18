#include "shortcuts.h"
#include "protocol/log.h"
#include "protocol/profiles.h"
#include "system/settings.h"
#include "haptics/pulse.h"
#include <string.h>

extern const char log_local_map[];
extern const uint8_t button_to_shortcut[24];
extern const uint8_t shortcut_to_button[24];

uint8_t remap_source = UINT8_MAX;
uint8_t remap_target = UINT8_MAX;
uint8_t remap_candidate = UINT8_MAX;
uint8_t remap_direction = UINT8_MAX;
uint8_t remap_ignored = UINT8_MAX;
uint32_t remap_held_ms;
uint16_t remap_gap_ms;
uint8_t remap_applied;

static inline uint8_t lookup_button(uint8_t button)
{
    return button < 24 ? shortcut_to_button[button] : UINT8_MAX;
}

static inline uint8_t pressed(const Buttons *buttons, uint8_t button)
{
    uint8_t bit = 1u << (button & 7);
    uint8_t index = button >> 3;
    if (index >= 4)
        return 0;
    return bit & buttons->bytes[index];
}

static inline int find_button(const Buttons *buttons, uint8_t begin, uint8_t end, uint8_t *out)
{
    uint8_t selected = UINT8_MAX;
    for (unsigned i = begin; i < end; ++i) {
        uint8_t button = button_to_shortcut[i];
        if (pressed(buttons, button)) {
            if (selected != UINT8_MAX)
                return -1;
            selected = lookup_button(button);
        }
    }
    *out = selected;
    return 0;
}

int extra_button(const Buttons *buttons, uint8_t *out)
{
    uint8_t selected;
    if (find_button(buttons, 16, 24, &selected) || selected < 14 || selected > 21)
        return -1;
    *out = selected;
    return 0;
}

void remap_button(uint8_t from, uint8_t to)
{
    LocalEdit edit;
    memset(&edit, 0, sizeof edit);
    edit.operation = 1;
    edit.slot = settings()->slot;
    edit.source = from;
    edit.target = to;
    if (trace_flags & 8)
        trace_output(log_local_map, edit.slot, from, to);
    request_edit(&edit);
    notify_mapping();
}

uint8_t shortcut_button(uint8_t button)
{
    return lookup_button(button);
}

void remap_init(void)
{
    remap_source = UINT8_MAX;
    remap_target = UINT8_MAX;
    remap_candidate = UINT8_MAX;
    remap_held_ms = 0;
    remap_gap_ms = 0;
    remap_applied = 0;
    remap_direction = UINT8_MAX;
}
