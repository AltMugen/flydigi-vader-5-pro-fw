#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "input/calibration.h"
#include "input/inputs.h"
#include "input/shortcuts.h"
#include "profile/global_config.h"
/* The requests that change the settings, until the files that make them
 * include this header themselves. */
#include "system/change_queue.h"
#include "system/modes.h"
#include <stdbool.h>
#include <stdint.h>

/* The host reads it whole as CURRENT_SETTINGS, so the layout stays. */
typedef struct {
    uint8_t mode; /* a ConnectionMode */
    uint8_t slot;
    GlobalConfig global;
} Settings;

void load_settings(void);
const Settings *settings(void);
/* For update_global() in live_records.h, which the rest calls instead. */
void settings_set_global(const GlobalConfig *config);
/* An out-of-range selected slot becomes the first one. */
void settings_clamp_slot(void);
/* One pass of the settings: queued changes, delayed writes, deferred requests. */
void settings_update(Inputs *inputs);
/* Done on the next pass of settings_update(): every waiting record is
 * written, or the records a ResetMask names are deleted. request_reset() in
 * change_queue.h asks for more: it also puts back the mode, the slot and the
 * pairings, and restarts. */
void request_save(uint8_t type, uint8_t key);
void request_record_reset(ResetMask mask);
bool settings_busy(void);
void reset_records(ResetMask mask);

#endif
