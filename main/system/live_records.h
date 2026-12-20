#ifndef MAIN_LIVE_RECORDS_H
#define MAIN_LIVE_RECORDS_H

#include "input/calibration.h"
#include "profile/global_config.h"
#include "profile/save_policy.h"
#include <stdint.h>

/* The stick and gyro calibration and the selected slot's haptic profile as
 * they are in use, and the one place where a changed record is put into use
 * and queued for flash. haptics/profile.h and input/calibration.h declare the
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
/* Puts the settings every slot shares into use, for the modules that follow
 * them too, and saves them. */
void update_global(const GlobalConfig *config, SavePolicy save);
/* Puts a record into use and queues its write to flash after `delay` passes
 * of the device task; UINT16_MAX means it is not written. `key` is a
 * RecordId. */
void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay);
/* Hands the cached mapping to the mapping engine. */
void enqueue_mapping(void);

#endif
