#ifndef MAIN_INDICATION_H
#define MAIN_INDICATION_H

#include "display/display.h"
#include "display/policy.h"
#include "lighting/animation.h"
#include <stdbool.h>
#include <stdint.h>

/* What the host asked to be done with its display override on the next pass. */
typedef enum { OVERRIDE_NONE, OVERRIDE_SET, OVERRIDE_CLEAR } OverrideCommand;

/* What indication.c keeps, under the name indication, which no other static
 * has. It is declared here for the tests, which read it; nothing else does. */
typedef struct {
    IndicationMode mode; /* last given to set_indication() */
    bool charging;       /* its other argument; tracks the dock only */

    /* The factory test's colours, from test_color() until the next pass sends them. */
    struct {
        bool pending;
        Color colors[LED_COUNT];
    } test;

    bool muted; /* mute_output(): the display stays off */

    /* The transition display. indicate_after() and indicate_now() set
     * pending and ask the board for it; once the board shows it (its frame
     * counter moved on from sequence) it is active for duration ms, until
     * the tick in until. indicate_now() also sets locked, which
     * transition_busy() reports up to the tick in deadline. */
    struct {
        uint32_t sequence, until, deadline;
        bool pending, active;
        uint16_t duration;
        bool locked;
    } transition;

    /* A display mode the host asked for. The request waits in command and
     * requested for the next pass, which sets active. */
    struct {
        bool active;
        OverrideCommand command;
        DisplayMode requested;
    } override;

    /* The profile's animation: loaded says the board has it, reload asks to
     * send it again after the link came up. */
    struct {
        bool reload, loaded;
    } animation;

    bool calibration; /* indicate_calibration() */

    /* The dock's colours go to the board defer passes after they are asked
     * for; pending holds REFRESH_PASSES while they wait. */
    struct {
        uint8_t pending;
        uint16_t defer;
    } refresh;
} Indication;

void indication_init(void);
void indication_update(uint16_t elapsed);
/* The link came up: the profile's animation is sent again. */
void post_link_ready(void);
/* Sends the dock's colours to the board after the usual delay. */
void refresh_indication(void);
void indicate_after(uint16_t delay);
void indicate_now(void);
bool transition_busy(void);
void indicate_calibration(bool active);
void mute_output(bool muted);
void override_indication(DisplayMode mode);
void clear_indication(void);
void test_color(uint8_t color);
#ifdef F5_DYNAMIC_LIGHTING
/* True when the profile animation (or the optional dynamic lighting effect)
 * is allowed to drive the lights now. */
bool indication_profile_lighting_active(void);
#endif

#endif
