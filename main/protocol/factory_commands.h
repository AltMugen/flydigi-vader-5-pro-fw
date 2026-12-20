#ifndef MAIN_FACTORY_COMMANDS_H
#define MAIN_FACTORY_COMMANDS_H

#include <stdbool.h>

/* Whether the factory test asked for reports with the axes as measured. */
bool raw_axes_enabled(void);
void set_raw_axes(bool enabled);
/* Answers the command that asked for a model change once the change is
 * saved or has failed. Called every pass. */
void send_model_result(void);

#endif
