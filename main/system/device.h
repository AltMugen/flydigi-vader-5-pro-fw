#ifndef MAIN_DEVICE_H
#define MAIN_DEVICE_H

#include <stdint.h>
#include "input/inputs.h"

extern const char product_name[3];

/* Device identity record shared with the radio. Version pairs are packed BCD. */
typedef struct {
    uint8_t model;
    uint8_t uid[12];
    uint8_t main_version[2], versions[2][2], radio_version[2];
    uint8_t hardware;
    uint8_t revision[4];
    char name[20];
    struct {
        uint8_t prefix;
        uint8_t id[12];
    } serial;
} DeviceInfo;

_Static_assert(sizeof(DeviceInfo) == 59, "identity record size");

enum { ID_QUEUED = 1, ID_WRITING, ID_SAVED, ID_FAILED };

typedef struct {
    uint8_t state, requested, model;
} ModelChange;

void request_model(uint8_t model);
const ModelChange *model_change(void);
uint8_t model_pending(void);

DeviceInfo *device_info(void);
void device_init(void);
void device_update(Inputs *inputs);

#endif
