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

void set_test_mode(uint8_t enabled);
uint8_t test_mode(void);
uint8_t test_command(uint8_t command, const uint8_t *payload, uint8_t size);
void set_dry_run(uint8_t enabled);
uint8_t dry_run(void);
void output_command(uint8_t command, const uint8_t *payload, uint8_t size);

extern const uint8_t mode_routes[6], mode_lookup[52];

#endif
