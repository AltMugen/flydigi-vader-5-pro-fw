#ifndef MAIN_PROFILE_COMMANDS_H
#define MAIN_PROFILE_COMMANDS_H
#include <stdbool.h>
#include <stdint.h>

void notify_mapping(void);
void send_mapping_notice(void);
/* A2 reply follows the actual queued selection attempt. */
bool profile_selection_pending(void);
void profile_select_done(uint8_t slot, bool selected);
void send_profile_select_result(void);

#endif
