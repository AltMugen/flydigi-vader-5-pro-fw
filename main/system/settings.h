#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "storage/profile.h"

typedef struct {
    uint8_t mode, slot;
    GlobalConfig global;
} Settings;

enum { LOCAL_EDIT_BUTTON = 1, LOCAL_EDIT_TURBO, LOCAL_EDIT_GRIP, LOCAL_EDIT_STICK };
enum { STANDARD_KEYS = 14, LOCAL_KEYS = 22 };

typedef struct {
    uint8_t operation, slot, source, target;
} LocalEdit;

enum { UPDATE_LINK = 0x80, UPDATE_DEVICE = 0x82 };

void load_settings(void);
Settings *settings(void);
void request_slot(uint8_t source, uint8_t slot);
void request_reset(uint8_t mask);
void request_edit(const LocalEdit *edit);
void request_mode(uint8_t mode);
void request_pairing(uint8_t radio, uint8_t state);
void queue_mode_switch(uint8_t mode);
void request_save(uint8_t type, uint8_t key);
void request_config_reset(uint8_t mask);
uint8_t settings_busy(void);
void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay);

#endif
