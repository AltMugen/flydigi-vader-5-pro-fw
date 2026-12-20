#ifndef MAIN_INDICATION_H
#define MAIN_INDICATION_H

#include "lighting/animation.h"
#include <stdint.h>

/* What the dock last reported: whether it is there, what sits in it, and
 * the colours it asked for. read_dock_events() fills it. */
typedef struct {
    uint8_t active, connected, second, first;
    uint16_t debounce; /* ms left of DOCK_DEBOUNCE_MS; indication_update() counts it down */
    uint8_t frame[36]; /* twelve colours, of which the controller shows the last ten */
} DockState;

/* What indication.c keeps. It is declared here for the tests, which read
 * it; nothing else does. */
typedef struct {
    uint8_t mode;     /* IndicationMode last given to set_indication() */
    uint8_t charging; /* its other argument; tracks the dock only */
    DockState dock;

    /* The factory test's colours, from test_color() until the next pass sends them. */
    struct {
        uint8_t pending;
        Color colors[LED_COUNT];
    } test;

    uint8_t muted; /* mute_output(): the display stays off */

    /* The transition display. indicate_after() and indicate_now() set
     * pending and ask the board for it; once the board shows it (its frame
     * counter moved on from sequence) it is active for duration ms, until
     * the tick in until. indicate_now() also sets locked, which
     * transition_busy() reports up to the tick in deadline. */
    struct {
        uint32_t sequence, until, deadline;
        uint8_t pending, active;
        uint16_t duration;
        uint8_t locked;
    } transition;

    /* A display mode the host asked for. The request waits in command
     * (OverrideCommand) and requested for the next pass, which sets active. */
    struct {
        uint8_t active, command, requested;
    } override;

    /* The profile's animation: loaded says the board has it, reload asks to
     * send it again after the link came up. */
    struct {
        uint8_t reload, loaded;
    } animation;

    uint8_t calibration; /* indicate_calibration() */
    uint8_t reserved;    /* kept from the factory image, never set */

    /* The dock's colours go to the board defer passes after they are asked
     * for; pending holds REFRESH_PASSES while they wait. */
    struct {
        uint8_t pending;
        uint16_t defer;
    } refresh;
} Indication;

void indication_init(void);
void indication_update(uint16_t elapsed);
void indicate_scan(void);
void indicate_pairing(void);
void indicate_disconnected(void);
void indicate_connected(void);
void post_link_ready(void);
void indicate_link(void);
void refresh_indication(void);
void indicate_after(uint16_t delay);
void indicate_now(void);
int transition_busy(void);
void indicate_calibration(uint8_t active);
void mute_output(uint8_t muted);
void override_indication(uint8_t mode);
void clear_indication(void);
void test_color(uint8_t color);

#endif
