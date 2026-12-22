#ifndef MAIN_SERVICE_SEQUENCE_H
#define MAIN_SERVICE_SEQUENCE_H

#include "system/stage.h"
#include <stdint.h>

/* A service sequence takes the controller out of normal operation: for an
 * update of the radio chip or of this processor, or for SERVICE_POWER_OFF. The
 * scheduler runs it in STAGE_SEQUENCE and restarts the controller when it
 * ends or has taken too long. stage.h names the sequences and takes the
 * requests for them. */

/* Where a sequence is: about to run its first steps, waiting for its poll or
 * the timeout, or done. Nothing sets SEQ_EXIT. */
typedef enum { SEQ_IDLE, SEQ_BEGIN, SEQ_WAIT, SEQ_COMPLETE, SEQ_EXIT } SequencePhase;

void sequence_init(void);
void sequence_begin(ServiceSequence sequence);
void sequence_end(void);
void sequence_update(void);

/* Bits of sequence_outputs(): what the scheduler keeps running beside the
 * sequence itself. */
enum {
    SEQUENCE_RUNS = 1,            /* the scheduler does not read this one */
    SEQUENCE_KEEPS_PROTOCOL = 2,  /* protocol_update() and transport_update() */
    SEQUENCE_KEEPS_COMPANION = 4, /* companion_reports_update(); no sequence asks for it */
    SEQUENCE_KEEPS_REPORTS = 8,   /* transport_update() alone */
};
uint8_t sequence_outputs(void);

#endif
