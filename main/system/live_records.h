#ifndef MAIN_LIVE_RECORDS_H
#define MAIN_LIVE_RECORDS_H

#include "base/side.h"
#include "input/calibration.h"
#include "profile/global_config.h"
#include "profile/save_policy.h"
#include "system/record_reads.h"
#include <stdbool.h>
#include <stdint.h>

/* The stick and gyro calibration and the selected slot's haptic profile as
 * they are in use, and the one place where a changed record is put into use
 * and queued for flash. haptics/required.h and input/calibration.h declare the
 * getters their modules read these through. */

/* Read the record from flash into its live copy, or the default when flash
 * has none. */
void load_calibration(void);
void load_lighting(uint8_t slot);
void load_haptics(uint8_t slot);

const GyroRecord *published_gyro(void);

/* Put a calibration into use and queue its write for the next pass. The sticks
 * are written from the live copy, to the factory's own record while a factory
 * run is on; the gyro is written from `record`, which has to last until then. */
void update_sticks(const StickRecord *record);
void update_gyro(const GyroRecord *record);
/* Changes the trigger preset of the selected slot's haptic profile, saves the
 * profile and loads the triggers again. A type above 5 and the type the side
 * already has are ignored. */
void set_trigger_type(Side side, uint8_t type);
/* Puts the settings every slot shares into use, for the modules that follow
 * them too, and saves them. */
void update_global(const GlobalConfig *config, SavePolicy save);
/* Puts a mapping or a lighting record into use for the selected slot and saves
 * it. False when the kind or the bytes are refused, and then nothing changed
 * but perhaps `data`: a mapping of an old version is upgraded there, so it has
 * room for MAPPING_CAPACITY bytes. */
bool set_snapshot(CurrentRecord kind, uint8_t *data, uint16_t size, SavePolicy save);
/* Hands the cached mapping to the mapping engine. */
void enqueue_mapping(void);

#endif
