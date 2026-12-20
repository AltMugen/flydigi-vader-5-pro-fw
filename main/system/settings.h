#ifndef MAIN_SETTINGS_H
#define MAIN_SETTINGS_H

#include "input/calibration.h"
#include "input/inputs.h"
#include "input/shortcuts.h"
#include "profile/global_config.h"
/* The requests that change the settings, until the files that make them
 * include this header themselves. */
#include "system/change_queue.h"

typedef struct {
    uint8_t mode, slot;
    GlobalConfig global;
} Settings;

void load_settings(void);
const Settings *settings(void);
/* An out-of-range selected slot becomes the first one. */
void settings_clamp_slot(void);
/* One pass of the settings: queued changes, delayed writes, deferred requests. */
void settings_update(Inputs *inputs);
void request_save(uint8_t type, uint8_t key);
void request_config_reset(uint8_t mask);
uint8_t settings_busy(void);
void update_record(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void schedule_write(uint8_t key, const void *data, uint16_t size, uint16_t delay);
void reset_config(uint8_t mask);
void enqueue_mapping(void);
const GyroRecord *published_gyro(void);

#endif
