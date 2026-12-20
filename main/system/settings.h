#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "input/calibration.h"
#include "input/inputs.h"
#include "input/shortcuts.h"
#include "profile/global_config.h"
/* The requests that change the settings, until the files that make them
 * include this header themselves. */
#include "system/change_queue.h"
/* update_record(), on the same terms. */
#include "system/live_records.h"

typedef struct {
    uint8_t mode, slot;
    GlobalConfig global;
} Settings;

void load_settings(void);
const Settings *settings(void);
/* For live_records.c, which puts a changed record into use. A global record
 * may be shorter than GlobalConfig and then replaces its beginning. */
void settings_set_mode(uint8_t mode);
void settings_set_slot(uint8_t slot);
void settings_set_global(const void *data, uint16_t size);
/* An out-of-range selected slot becomes the first one. */
void settings_clamp_slot(void);
/* One pass of the settings: queued changes, delayed writes, deferred requests. */
void settings_update(Inputs *inputs);
void request_save(uint8_t type, uint8_t key);
void request_config_reset(uint8_t mask);
uint8_t settings_busy(void);
void reset_config(uint8_t mask);

#endif
