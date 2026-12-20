#ifndef MAIN_CALIBRATION_H
#define MAIN_CALIBRATION_H

#include "gyro.h"
#include "haptics/pulse.h"
#include "stick.h"
#include "triggers.h"

enum { STICK_SIGNATURE = 0xca1c, GYRO_SIGNATURE = 0x1ca1 };

typedef struct {
    uint16_t signature, revision;
    int32_t minimum[4], maximum[4], center[4];
    uint16_t lt_min, lt_max, rt_min, rt_max;
} StickRecord;

typedef struct {
    uint16_t signature, revision;
    int16_t bias[3], accel[3];
} GyroRecord;

typedef struct {
    /* The two calibration contexts have fixed-size slots in the application. */
    union {
        StickCalibration sticks;
        uint8_t stick_storage[384];
    };
    union {
        GyroCalibration gyro;
        uint8_t gyro_storage[256];
    };
    uint16_t lt_min, lt_max, rt_min, rt_max;
    uint8_t active;
    uint32_t remaining_ms;
    int16_t bias[3], accel[3];
    uint8_t coverage, factory, had_bias;
    int16_t saved_bias[3], saved_accel[3];
    uint8_t center_logged[4];
    uint32_t previous_buttons;
    uint8_t buttons_seen;
    TriggerGuard guard;
    TriggerStops stops;
    uint8_t gyro_saved;
} Calibration;

_Static_assert(sizeof(StickRecord) == 60 && sizeof(GyroRecord) == 16, "calibration records");
_Static_assert(sizeof(Calibration) == 708, "calibration context");

extern Calibration calibration;
extern volatile uint8_t cal_begin, cal_end, factory_begin, factory_end, cal_cancel;

const StickRecord *stick_record(void);
const GyroRecord *gyro_record(void);
void publish_gyro(const GyroRecord *record);
int valid_stick_record(const StickRecord *record);
void calibration_begin(void);
void calibration_cancel(void);
void request_calibration(void);
void request_calibration_end(void);
void request_factory_calibration(void);
void request_factory_end(void);
void request_calibration_cancel(void);
void calibration_init(void);
void save_stick_calibration(void);
void save_gyro_calibration(void);
void calibration_finish(void);

/* Both calibration paths load this shared cue with a word-aligned LDM. */
extern const _Alignas(uint32_t) Pulse calibration_pulse;

static inline void signal_calibration(void)
{
    Pulse pulse = calibration_pulse;
    play_pulse(pulse);
}

#endif
