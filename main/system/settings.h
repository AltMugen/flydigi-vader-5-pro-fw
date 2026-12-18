#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "storage/profile.h"

typedef struct {
    uint8_t mode, slot;
    GlobalConfig global;
} Settings;

typedef struct {
    uint8_t operation, slot, source, target;
} LocalEdit;

Settings *settings(void);
void request_slot(uint8_t source, uint8_t slot);
void request_reset(uint8_t mask);
void request_edit(const LocalEdit *edit);
void request_mode(uint8_t mode);
void update_record(uint8_t id, const void *data, uint16_t size, uint16_t delay);

#endif
