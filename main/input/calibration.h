#ifndef MAIN_CALIBRATION_H
#define MAIN_CALIBRATION_H

/* Includes the session's header for the files outside input/ that reach
 * calibration_update() and the session's state through this one. */
#include "input/calibration_session.h"
#include "input/gyro.h"
#include "input/inputs.h"
#include "input/stick.h"
#include "input/triggers.h"
#include <stdbool.h>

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

_Static_assert(sizeof(StickRecord) == 60 && sizeof(GyroRecord) == 16, "calibration records");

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

/* How every session ends, whether it was accepted, cancelled or timed out:
 * the pipeline runs again, the indication goes off and the cue plays. For
 * the two calibration sources only. */
void calibration_end_session(void);

/* Fills a gyro record with the current bias and the given revision and hands
 * it over to be kept. The record must outlive the call, because the write
 * to flash may come later and reads it then. For the two calibration sources
 * only. */
void calibration_write_gyro(GyroRecord *record, uint16_t revision);

/* How a request to end a factory run went. The host gets it as the status
 * of the reply, so the values are those of the protocol's reply statuses. */
typedef enum {
    FACTORY_STATUS_OK = 0,
    FACTORY_STATUS_NOT_RUNNING = 5 /* no factory run to end */
} FactoryStatus;

/* Why a factory run was turned down, as bits; zero means it was accepted. */
typedef enum {
    FACTORY_ERROR_NONE = 0,
    FACTORY_ERROR_TRAVEL = 1, /* a stick or a trigger was not moved far enough or not centered */
    FACTORY_ERROR_GYRO = 2    /* the gyro did not settle on a bias */
} FactoryError;

/* What calibration needs from the rest of the firmware and does not do
 * itself: show that it is running, give the cue that marks its start and
 * end, keep a record, and report a factory run to the host. The three
 * functions above that read and publish the records belong here too. */
enum { CALIBRATION_STICKS = 1, CALIBRATION_GYRO = 2 };
void calibration_indicate(uint8_t active);
void calibration_cue(void);
void calibration_save(uint8_t record, const void *data, uint16_t size);
/* status is a FactoryStatus, error holds FactoryError bits and covered holds
 * Coverage bits. */
void calibration_factory_result(uint8_t status, uint8_t error, uint8_t covered,
                                uint8_t centered_axes, uint8_t gyro_ok);

#endif
