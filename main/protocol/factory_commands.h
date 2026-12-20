#ifndef MAIN_FACTORY_COMMANDS_H
#define MAIN_FACTORY_COMMANDS_H

/* The value of FACTORY_CALIBRATE. */
enum { CALIBRATION_BEGIN = 1, CALIBRATION_END = 2 };

/* Answers the command that asked for a model change once the change is
 * saved or has failed. Called every pass. */
void send_model_result(void);

#endif
