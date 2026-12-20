#ifndef MAIN_MODES_H
#define MAIN_MODES_H

#include <stdint.h>

typedef struct {
    uint8_t mode;
    uint8_t status;
} ModeChange;

enum { MODE_INVALID, MODE_SAME, MODE_CHANGED };

uint8_t normalize_mode(uint8_t mode);
ModeChange resolve_mode(uint8_t current, uint8_t requested);

/* Position 2 preserves mode 6 when it is already selected. */
static inline int mode_for_switch(uint8_t position, uint8_t current)
{
    int target = current;

    switch (position) {
        case 1:
            target = 1;
            break;
        case 2:
            target = current == 6 ? 6 : 2;
            break;
        case 3:
            target = 5;
            break;
        default:
            break;
    }

    return target;
}

void set_test_mode(uint8_t enabled);
uint8_t test_mode(void);
uint8_t test_command(uint8_t command, const uint8_t *payload, uint8_t size);
void update_link_flags(uint8_t flags);
void set_dry_run(uint8_t enabled);
uint8_t dry_run(void);
void output_command(uint8_t command, const uint8_t *data, uint8_t size);

#endif
