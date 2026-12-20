#ifndef MAIN_DEVICE_H
#define MAIN_DEVICE_H

#include "input/inputs.h"
#include <stdbool.h>
#include <stdint.h>

/* The name the device information and the product reply carry. */
extern const char product_name[3];

/* Capability bits in the GPA6 device information reply (command 0x01). */
enum {
    FEATURE_IMU = 1 << 0,
    FEATURE_LED = 1 << 1,
    FEATURE_SWITCH = 1 << 2,
    FEATURE_TRIGGER_VIBRATION = 1 << 5
};

/* Device identity record shared with the radio. Version pairs are packed BCD. */
typedef struct {
    uint8_t model;
    uint8_t uid[12];
    uint8_t main_version[2], board_version[2], aux_version[2], radio_version[2];
    uint8_t hardware;
    uint8_t revision[3];
    uint8_t features;
    char name[20];
    struct {
        uint8_t prefix;
        uint8_t id[12];
    } serial;
} DeviceInfo;

_Static_assert(sizeof(DeviceInfo) == 59, "identity record size");

typedef enum { ID_NONE, ID_QUEUED, ID_WRITING, ID_SAVED, ID_FAILED } ModelChangeState;

typedef struct {
    ModelChangeState state;
    uint8_t requested; /* the model asked for */
    uint8_t model;     /* the model in use when the change began or ended */
} ModelChange;

void request_model(uint8_t model);
const ModelChange *model_change(void);
bool model_pending(void);

const DeviceInfo *device_info(void);
/* The versions the display board and the radio report about themselves. */
void set_board_version(const uint8_t version[2]);
void set_radio_version(const uint8_t version[2]);
void device_init(void);
void device_update(Inputs *inputs);

#endif
