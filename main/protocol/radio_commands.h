#ifndef MAIN_RADIO_COMMANDS_H
#define MAIN_RADIO_COMMANDS_H

#include <stdbool.h>
#include <stdint.h>

/* What radio_commands.c keeps between commands. It is declared here for the
 * tests, which read the version; nothing else reads it. */
typedef struct {
    /* The version from the last RADIO_CMD_VERSION report of kind 1. Nothing
     * in the firmware reads it. */
    uint8_t version[2];
    /* The link flags last acted on, and the RADIO_CMD_LINK_FLAGS commands
     * counted since then. */
    uint8_t link_flags, flag_commands;
    /* Commands that would change the mode, the trigger type or the saved
     * records are traced and not carried out. Set by set_dry_run(). */
    bool dry;
    /* The last mode and reset command of the dry run, to trace a repeated one
     * once. The values count only while their flag is set; set_dry_run()
     * clears the flags. */
    bool mode_seen, reset_seen;
    uint8_t last_mode, last_reset;
} RadioCommands;

void set_dry_run(uint8_t enabled);
bool dry_run(void);
/* Carries out a RadioCommand with its payload. */
void output_command(uint8_t command, const uint8_t *data, uint8_t size);

#endif
