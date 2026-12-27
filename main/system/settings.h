#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "base/frame.h"
#include "profile/global_config.h"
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
/* Changes when the live profile is reloaded or reset. */
uint32_t profile_generation(void);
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

/* What happens to the settings and the profile in use, for the parts of the
 * firmware that follow them. Provided by the app, and called at the point
 * where it happens. */

/* load_settings() runs: what follows the samples starts over. */
void settings_loading(void);
/* The mapping in use, or the global settings, are new ones. */
void settings_mapping_changed(void);
/* The lighting in use is a new one. */
void settings_lighting_changed(void);
/* The stick resolution is a new one. */
void settings_resolution_changed(void);
/* A SELECT_SLOT or a RESET_SETTINGS has been carried out; the arguments are
 * those of the Change. */
void settings_change_done(ChangeOp operation, uint8_t source, uint8_t value);
/* An A2-initiated selection was attempted in the settings task. */
void settings_host_slot_done(uint8_t slot, bool selected);

#endif
