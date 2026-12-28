#ifndef MAIN_HANDLERS_H
#define MAIN_HANDLERS_H

#include <stdint.h>

/* What answers each command of the host. This header is for command.c, whose
 * table names them all, and for the files that define them; nothing else
 * calls a handler.
 *
 * A handler gets the command, its payload and the payload's length. It fills
 * reply, a frame of REPORT_SIZE bytes, and returns how many bytes to send, or
 * 0 when the answer comes later or not at all. */
typedef int Handler(uint8_t command, const uint8_t *payload, uint8_t size, uint8_t *reply);

/* info_commands.c */
Handler get_versions, get_serial, get_protocol_versions, get_product;

/* control_claim.c */
Handler get_control, set_dinput, set_control;

/* rumble.c */
Handler set_rumble, set_motor, timed_feedback;

/* power_commands.c */
Handler reboot, power_off, service_sequence;

/* option_commands.c */
Handler set_options;
Handler get_stick_options;
Handler set_stick_options;

/* profiles.c */
Handler profile_list, profile_select, profile_read, profile_write, profile_save, profile_reset;

/* factory_commands.c */
Handler factory_command, change_model;

/* key_events.c */
Handler key_command;

#endif
