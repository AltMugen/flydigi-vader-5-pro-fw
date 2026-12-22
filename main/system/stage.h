#ifndef MAIN_STAGE_H
#define MAIN_STAGE_H

#include "system/modes.h"
#include <stdbool.h>

/* The startup stage says what the scheduler runs: normal operation, a service
 * sequence or the factory test. A request changes it at once; what belongs to
 * leaving the old stage and entering the new one is done by stage_update() of
 * stage_change.h at the start of the next pass. */

/* What command 0x1f and three button chords ask for. Both update modes end in
 * a restart: the radio's when its chip answers again, Main's when the loader
 * resets the controller or the sequence times out.
 *
 * SERVICE_POWER_OFF is probably misnamed, and SEQUENCE_OFF and OUTPUT_SHUTDOWN
 * with it. Its sequence powers the display board, sends it a request of its
 * own, waits until the board answers a version request again and restarts the
 * controller. Switching off needs none of that and is command 0x1e. It looks
 * like an update of the display board's chip. It was not tried. */
typedef enum {
    SERVICE_MAIN_UPDATE,
    SERVICE_RADIO_UPDATE,
    SERVICE_POWER_OFF,
    SERVICE_WAIT
} ServiceRequest;

/* What STAGE_SEQUENCE runs, see service_sequence.h. SEQUENCE_WAIT does nothing
 * until the timeout restarts the controller. */
typedef enum {
    SEQUENCE_NONE,
    SEQUENCE_WAIT,
    SEQUENCE_RADIO_UPDATE,
    SEQUENCE_MAIN_UPDATE,
    SEQUENCE_OFF
} ServiceSequence;

/* Selects a stage with no service sequence. */
void set_startup_stage(StartupStage next);
/* Selects STAGE_SEQUENCE with the sequence of the request. False for a value
 * that is none, which the host can send. */
bool request_service(ServiceRequest request);
StartupStage startup_stage(void);
/* The sequence selected with the stage. */
ServiceSequence selected_sequence(void);

#endif
