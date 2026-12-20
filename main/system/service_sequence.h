#ifndef MAIN_SERVICE_SEQUENCE_H
#define MAIN_SERVICE_SEQUENCE_H

#include <stdbool.h>
#include <stdint.h>

/* A service sequence takes the controller out of normal operation: for an
 * update of the radio chip or of this processor, or to switch off. The
 * scheduler runs it in STAGE_SEQUENCE and restarts the controller when it
 * ends or has taken too long. */

/* What command 0x1f and three button chords ask for. Both update modes end in
 * a restart: the radio's when its chip answers again, Main's when the loader
 * resets the controller or the sequence times out. */
typedef enum {
    SERVICE_MAIN_UPDATE,
    SERVICE_RADIO_UPDATE,
    SERVICE_POWER_OFF,
    SERVICE_WAIT
} ServiceRequest;

/* SEQUENCE_WAIT does nothing until the timeout restarts the controller. Nothing
 * starts SEQUENCE_WAKE. */
typedef enum {
    SEQUENCE_NONE,
    SEQUENCE_WAIT,
    SEQUENCE_RADIO_UPDATE,
    SEQUENCE_MAIN_UPDATE,
    SEQUENCE_WAKE,
    SEQUENCE_OFF
} ServiceSequence;

/* Where a sequence is: about to run its first steps, waiting for its poll or
 * the timeout, or done. Nothing sets SEQ_EXIT. */
typedef enum { SEQ_IDLE, SEQ_BEGIN, SEQ_WAIT, SEQ_COMPLETE, SEQ_EXIT } SequencePhase;

/* Starts the sequence of the request. False for a value that is none, which
 * the host can send. */
bool request_service(ServiceRequest request);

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
