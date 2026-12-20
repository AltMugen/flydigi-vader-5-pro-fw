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
#include <stdbool.h>
#include <stdint.h>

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
/* Done on the next pass of settings_update(): every waiting record is
 * written, or the records a ResetMask names are deleted. request_reset() in
 * change_queue.h asks for more: it also puts back the mode, the slot and the
 * pairings, and restarts. */
void request_save(uint8_t type, uint8_t key);
void request_record_reset(uint8_t mask);
bool settings_busy(void);
void reset_records(uint8_t mask);

#endif
