#ifndef MAIN_COMPANION_H
#define MAIN_COMPANION_H

#include "base/frame.h"
#include "base/wire.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { CMD_INPUT = 0xee, CMD_DINPUT = 0xef };
enum { INPUT_FORGET_PEER = 4, INPUT_STICK_BITS = 6, INPUT_FULL = 0x10, INPUT_LINK_STATUS = 0xf0 };

/* A CMD_INPUT frame that is not a report: a request, its answer or the link
 * status of the radio chip. */
typedef struct __attribute__((packed)) {
    uint8_t sync[2], command;
    uint8_t type; /* INPUT_FORGET_PEER, INPUT_STICK_BITS or INPUT_LINK_STATUS */
    union {
        uint8_t payload[REPORT_SIZE - 5];
        uint8_t value; /* INPUT_ASK from the radio chip; the stick resolution from here */
        struct {
            uint8_t transport; /* LINK_OVER_USB or LINK_OVER_RADIO */
            uint8_t peer;      /* a RadioPeer, for LINK_OVER_RADIO */
            uint8_t version[2];
        } link;
    };
    uint8_t checksum;
} InputFrame;

_Static_assert(sizeof(InputFrame) == REPORT_SIZE, "input link frame");
_Static_assert(offsetof(InputFrame, value) == 4 && offsetof(InputFrame, link.version) == 6,
               "input link fields");

/* InputFrame.value in a frame that asks for an answer. */
enum { INPUT_ASK = 1 };

/* InputFrame.link.transport and .peer, by the radio chip's names. What the
 * peer states mean is the radio chip's send_link_status() in
 * controller/cycle.c. */
enum { LINK_OVER_USB = 1, LINK_OVER_RADIO = 2 };
typedef enum {
    PEER_UNSYNCED,   /* paired with a receiver, but not in step with it */
    PEER_SYNCED,     /* paired and in step: the link is up */
    PEER_UNAVAILABLE /* no receiver paired, so pairing; also in the USB mode */
} RadioPeer;

void companion_reports_update(Inputs *inputs);
void send_pairing_request(void);
void send_resolution(void);
bool handle_companion(uint8_t *bytes);

#endif
